#include "core/SystemAudio.h"

#include "i18n/I18n.h"

#include <algorithm>
#include <cmath>
#include <vector>

#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
 #include <mmdeviceapi.h>
 #include <audioclient.h>
 #include <objidl.h>
#endif

namespace amt
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

       #if JUCE_WINDOWS
        // Lo mismo que <audioclientactivationparams.h>, que no traen todos los SDK
        struct ProcessLoopbackParams { DWORD targetProcessId; int mode; };
        struct ActivationParams { int type; ProcessLoopbackParams loopback; };
        constexpr int activationProcessLoopback = 1, excludeProcessTree = 1;
        constexpr const wchar_t* processLoopbackDevice = L"VAD\\Process_Loopback";

        using ActivateFunction = HRESULT (STDAPICALLTYPE*) (LPCWSTR, REFIID, PROPVARIANT*, IActivateAudioInterfaceCompletionHandler*,
                                                            IActivateAudioInterfaceAsyncOperation**);

        DWORD windowsBuild()
        {
            using VersionFunction = LONG (WINAPI*) (OSVERSIONINFOW*);
            OSVERSIONINFOW info {};
            info.dwOSVersionInfoSize = sizeof (info);
            if (const auto module = GetModuleHandleW (L"ntdll.dll"))
                if (const auto get = reinterpret_cast<VersionFunction> (reinterpret_cast<void*> (GetProcAddress (module, "RtlGetVersion"))))
                    if (get (&info) == 0)
                        return info.dwBuildNumber;
            return 0;
        }

        /** Avisa con un evento cuando Windows ha preparado la captura. Vive mientras alguien lo use. */
        class ActivationHandler final : public IActivateAudioInterfaceCompletionHandler, public IAgileObject
        {
        public:
            ActivationHandler() : done (CreateEventW (nullptr, TRUE, FALSE, nullptr)) {}

            HRESULT STDMETHODCALLTYPE QueryInterface (REFIID id, void** result) override
            {
                if (result == nullptr)
                    return E_POINTER;
                if (id == __uuidof (IUnknown) || id == __uuidof (IActivateAudioInterfaceCompletionHandler))
                    *result = static_cast<IActivateAudioInterfaceCompletionHandler*> (this);
                else if (id == __uuidof (IAgileObject))
                    *result = static_cast<IAgileObject*> (this);
                else
                {
                    *result = nullptr;
                    return E_NOINTERFACE;
                }
                AddRef();
                return S_OK;
            }
            ULONG STDMETHODCALLTYPE AddRef() override { return static_cast<ULONG> (InterlockedIncrement (&references)); }
            ULONG STDMETHODCALLTYPE Release() override
            {
                const auto left = InterlockedDecrement (&references);
                if (left == 0)
                    delete this;
                return static_cast<ULONG> (left);
            }
            HRESULT STDMETHODCALLTYPE ActivateCompleted (IActivateAudioInterfaceAsyncOperation*) override
            {
                SetEvent (done);
                return S_OK;
            }

            HANDLE done;

        private:
            virtual ~ActivationHandler() { CloseHandle (done); }
            LONG references = 1;
        };

        template <typename T>
        struct ComHolder
        {
            T* object = nullptr;
            ~ComHolder() { if (object != nullptr) object->Release(); }
            T* operator->() const { return object; }
        };
       #endif
    }

    // =====================================================================================
    class SystemAudio::Worker final : public juce::Thread
    {
    public:
        Worker (SystemAudio& o, double sampleRate) : juce::Thread ("Audio del ordenador"), owner (o), rate (sampleRate) {}
        ~Worker() override { stopThread (6000); }

        void run() override
        {
           #if JUCE_WINDOWS
            const auto com = CoInitializeEx (nullptr, COINIT_MULTITHREADED);
            capture();
            owner.running.store (false);
            if (SUCCEEDED (com))
                CoUninitialize();
           #else
            juce::ignoreUnused (rate);
            owner.setError (u ("Solo se puede en Windows."));
           #endif
        }

    private:
       #if JUCE_WINDOWS
        void fail (const char* where, HRESULT code)
        {
            owner.setError (u ("Windows no deja capturar el audio del ordenador") + " (" + where + ", 0x" + juce::String::toHexString (static_cast<int> (code)) + ").");
        }

        void capture()
        {
            const auto module = LoadLibraryW (L"Mmdevapi.dll");
            const auto activate = module != nullptr ? reinterpret_cast<ActivateFunction> (reinterpret_cast<void*> (GetProcAddress (module, "ActivateAudioInterfaceAsync"))) : nullptr;
            if (activate == nullptr)
            {
                fail ("ActivateAudioInterfaceAsync", E_NOTIMPL);
                return;
            }

            ActivationParams params { activationProcessLoopback, { GetCurrentProcessId(), excludeProcessTree } };
            PROPVARIANT variant {};
            variant.vt = VT_BLOB;
            variant.blob.cbSize = sizeof (params);
            variant.blob.pBlobData = reinterpret_cast<BYTE*> (&params);

            ComHolder<ActivationHandler> handler { new ActivationHandler() };
            ComHolder<IActivateAudioInterfaceAsyncOperation> operation;
            auto result = activate (processLoopbackDevice, __uuidof (IAudioClient), &variant, handler.object, &operation.object);
            if (FAILED (result))
            {
                fail ("activar", result);
                return;
            }
            if (WaitForSingleObject (handler->done, 4000) != WAIT_OBJECT_0)
            {
                fail ("espera", HRESULT_FROM_WIN32 (ERROR_TIMEOUT));
                return;
            }
            HRESULT activated = E_FAIL;
            ComHolder<IUnknown> unknown;
            result = operation->GetActivateResult (&activated, &unknown.object);
            if (FAILED (result) || FAILED (activated) || unknown.object == nullptr)
            {
                fail ("activar", FAILED (result) ? result : activated);
                return;
            }
            ComHolder<IAudioClient> client;
            if (result = unknown->QueryInterface (__uuidof (IAudioClient), reinterpret_cast<void**> (&client.object)); FAILED (result))
            {
                fail ("cliente", result);
                return;
            }

            // El formato lo elige quien captura: Windows convierte
            WAVEFORMATEX format {};
            format.wFormatTag = 3;                      // coma flotante de 32 bits
            format.nChannels = 2;
            format.nSamplesPerSec = static_cast<DWORD> (std::lround (rate));
            format.wBitsPerSample = 32;
            format.nBlockAlign = 8;
            format.nAvgBytesPerSec = format.nSamplesPerSec * format.nBlockAlign;
            constexpr DWORD loopback = 0x00020000, eventCallback = 0x00040000, convert = 0x80000000, goodQuality = 0x08000000;
            result = client->Initialize (AUDCLNT_SHAREMODE_SHARED, loopback | eventCallback | convert | goodQuality, 2000000, 0, &format, nullptr);
            if (FAILED (result))
            {
                fail ("formato", result);
                return;
            }
            const auto ready = CreateEventW (nullptr, FALSE, FALSE, nullptr);
            ComHolder<IAudioCaptureClient> source;
            result = client->SetEventHandle (ready);
            if (SUCCEEDED (result))
                result = client->GetService (__uuidof (IAudioCaptureClient), reinterpret_cast<void**> (&source.object));
            if (SUCCEEDED (result))
                result = client->Start();
            if (FAILED (result))
            {
                fail ("empezar", result);
                CloseHandle (ready);
                return;
            }

            owner.setError ({});
            owner.bridge.reset();
            owner.running.store (true);
            std::vector<float> left, right;
            while (! threadShouldExit())
            {
                WaitForSingleObject (ready, 100);
                UINT32 size = 0;
                while (! threadShouldExit() && SUCCEEDED (result = source->GetNextPacketSize (&size)) && size > 0)
                {
                    BYTE* bytes = nullptr;
                    UINT32 frames = 0;
                    DWORD flags = 0;
                    if (FAILED (result = source->GetBuffer (&bytes, &frames, &flags, nullptr, nullptr)))
                        break;
                    left.assign (frames, 0.0f);
                    right.assign (frames, 0.0f);
                    if ((flags & 2) == 0 && bytes != nullptr)          // 2: es silencio
                    {
                        const auto* samples = reinterpret_cast<const float*> (bytes);
                        for (UINT32 i = 0; i < frames; ++i)
                        {
                            left[i] = samples[2 * i];
                            right[i] = samples[2 * i + 1];
                        }
                    }
                    source->ReleaseBuffer (frames);
                    owner.bridge.push (left.data(), right.data(), static_cast<int> (frames));
                    owner.captured.fetch_add (frames);
                }
                if (FAILED (result))
                {
                    fail ("leer", result);
                    break;
                }
            }
            client->Stop();
            CloseHandle (ready);
        }
       #endif

        SystemAudio& owner;
        double rate;
    };

    // =====================================================================================
    SystemAudio::SystemAudio() = default;
    SystemAudio::~SystemAudio() { stop(); }

    bool SystemAudio::isSupported()
    {
       #if JUCE_WINDOWS
        static const bool supported = windowsBuild() >= 19041;
        return supported;
       #else
        return false;
       #endif
    }

    void SystemAudio::start (double sampleRate, int blockSize)
    {
        if (sampleRate <= 0.0)
        {
            stop();
            return;
        }
        if (worker != nullptr && std::abs (rate - sampleRate) < 0.5 && block == blockSize)
            return;             // ya va (o ya se ha intentado y no se puede: getError lo dice)
        stop();
        rate = sampleRate;
        block = blockSize;
        // Los paquetes llegan cada 10 ms: dos de margen, y lo que se lleva de golpe un bloque del dispositivo
        bridge.setTarget (static_cast<int> (std::lround (sampleRate * 0.02)) + std::max (0, blockSize));
        setError ({});
        captured.store (0);
        worker = std::make_unique<Worker> (*this, sampleRate);
        worker->startThread (juce::Thread::Priority::high);
    }

    void SystemAudio::stop()
    {
        worker.reset();
        running.store (false);
        rate = 0.0;
    }

    juce::String SystemAudio::getError() const
    {
        const juce::ScopedLock sl (errorLock);
        return error;
    }

    void SystemAudio::setError (const juce::String& text)
    {
        const juce::ScopedLock sl (errorLock);
        error = text;
    }

    void SystemAudio::read (float* left, float* right, int n) noexcept
    {
        if (running.load())
        {
            bridge.pull (left, right, n);
            return;
        }
        std::fill_n (left, n, 0.0f);
        std::fill_n (right, n, 0.0f);
    }
}
