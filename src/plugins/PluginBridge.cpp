#include "plugins/PluginBridge.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <new>

#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
#else
 #include <fcntl.h>
 #include <semaphore.h>
 #include <sys/mman.h>
 #include <sys/stat.h>
 #include <time.h>
 #include <unistd.h>
#endif

namespace amt::plugins
{
   #if JUCE_WINDOWS
    struct Bridge::System
    {
        HANDLE memory = nullptr, work = nullptr, done = nullptr;
    };

    bool Bridge::attach (const juce::String& wanted, bool isNew)
    {
        name = wanted;
        system = std::make_unique<System>();
        const auto full = "Local\\" + name;
        const auto bytes = static_cast<DWORD> (sizeof (SharedData));
        const auto workName = full + "-w", doneName = full + "-d";
        if (isNew)
        {
            system->memory = CreateFileMappingW (INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, bytes, full.toWideCharPointer());
            if (system->memory == nullptr || GetLastError() == ERROR_ALREADY_EXISTS)
                return false;
            system->work = CreateEventW (nullptr, FALSE, FALSE, workName.toWideCharPointer());
            system->done = CreateEventW (nullptr, FALSE, FALSE, doneName.toWideCharPointer());
        }
        else
        {
            system->memory = OpenFileMappingW (FILE_MAP_ALL_ACCESS, FALSE, full.toWideCharPointer());
            system->work = OpenEventW (EVENT_ALL_ACCESS, FALSE, workName.toWideCharPointer());
            system->done = OpenEventW (EVENT_ALL_ACCESS, FALSE, doneName.toWideCharPointer());
        }
        if (system->memory == nullptr || system->work == nullptr || system->done == nullptr)
            return false;
        auto* view = MapViewOfFile (system->memory, FILE_MAP_ALL_ACCESS, 0, 0, bytes);
        if (view == nullptr)
            return false;
        shared = isNew ? new (view) SharedData : static_cast<SharedData*> (view);
        return true;
    }

    Bridge::~Bridge()
    {
        if (shared != nullptr)
            UnmapViewOfFile (shared);
        if (system != nullptr)
            for (auto handle : { system->memory, system->work, system->done })
                if (handle != nullptr)
                    CloseHandle (handle);
    }

    void Bridge::postWork() noexcept { SetEvent (system->work); }
    void Bridge::postDone() noexcept { SetEvent (system->done); }
    void Bridge::waitForWork (double ms) noexcept { WaitForSingleObject (system->work, static_cast<DWORD> (std::ceil (std::max (0.0, ms)))); }
    void Bridge::waitForDone (double ms) noexcept { WaitForSingleObject (system->done, static_cast<DWORD> (std::ceil (std::max (0.0, ms)))); }

   #else
    struct Bridge::System
    {
        struct Signals { sem_t work, done; };
        Signals* signals = nullptr;
        bool owner = false;
        void* view = nullptr;
        // Los avisos, delante, en su propia página
        static constexpr std::size_t offset = 4096, total = offset + sizeof (SharedData);
        static_assert (sizeof (Signals) <= offset);

        static void wait (sem_t& s, double ms) noexcept
        {
            timespec until {};
            clock_gettime (CLOCK_REALTIME, &until);
            const auto nanos = static_cast<long long> (std::max (0.0, ms) * 1.0e6) + until.tv_nsec;
            until.tv_sec += static_cast<time_t> (nanos / 1000000000LL);
            until.tv_nsec = static_cast<long> (nanos % 1000000000LL);
            sem_timedwait (&s, &until);
        }
    };

    bool Bridge::attach (const juce::String& wanted, bool isNew)
    {
        name = wanted;
        system = std::make_unique<System>();
        const auto path = "/" + name.toStdString();
        const int file = shm_open (path.c_str(), isNew ? O_RDWR | O_CREAT | O_EXCL : O_RDWR, 0600);
        if (file < 0)
            return false;
        system->owner = isNew;
        if (isNew && ftruncate (file, static_cast<off_t> (System::total)) != 0)
        {
            close (file);
            return false;
        }
        auto* view = mmap (nullptr, System::total, PROT_READ | PROT_WRITE, MAP_SHARED, file, 0);
        close (file);
        if (view == MAP_FAILED)
            return false;
        system->view = view;
        system->signals = static_cast<System::Signals*> (view);
        auto* place = static_cast<char*> (view) + System::offset;
        if (isNew)
        {
            if (sem_init (&system->signals->work, 1, 0) != 0 || sem_init (&system->signals->done, 1, 0) != 0)
                return false;
            shared = new (place) SharedData;
        }
        else
            shared = reinterpret_cast<SharedData*> (place);
        return true;
    }

    Bridge::~Bridge()
    {
        if (system == nullptr)
            return;
        if (system->owner)
            shm_unlink (("/" + name.toStdString()).c_str());
        if (system->view != nullptr)
            munmap (system->view, System::total);
    }

    void Bridge::postWork() noexcept { sem_post (&system->signals->work); }
    void Bridge::postDone() noexcept { sem_post (&system->signals->done); }
    void Bridge::waitForWork (double ms) noexcept { System::wait (system->signals->work, ms); }
    void Bridge::waitForDone (double ms) noexcept { System::wait (system->signals->done, ms); }
   #endif

   #if JUCE_WINDOWS
    void leaveNow() noexcept
    {
        TerminateProcess (GetCurrentProcess(), 0);
        std::_Exit (0);
    }
    void allowOthersInFront() noexcept { AllowSetForegroundWindow (ASFW_ANY); }
    void hideCrashDialogs() noexcept { SetErrorMode (SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX); }
   #else
    void leaveNow() noexcept { std::_Exit (0); }
    void allowOthersInFront() noexcept {}
    void hideCrashDialogs() noexcept {}
   #endif

    std::unique_ptr<Bridge> Bridge::create()
    {
        std::unique_ptr<Bridge> b (new Bridge());
        if (! b->attach ("amt-" + juce::Uuid().toString().substring (0, 24), true))
            return nullptr;
        b->shared->bytes = static_cast<std::uint32_t> (sizeof (SharedData));
        return b;
    }

    std::unique_ptr<Bridge> Bridge::open (const juce::String& wanted)
    {
        std::unique_ptr<Bridge> b (new Bridge());
        // El tamaño también tiene que cuadrar: si no, son dos versiones distintas del programa
        if (! b->attach (wanted, false) || b->shared->magic != SharedData::signature || b->shared->bytes != sizeof (SharedData))
            return nullptr;
        return b;
    }

    // =====================================================================================
    juce::MemoryBlock packMessage (Message type, int id, const juce::MemoryBlock& content)
    {
        juce::MemoryOutputStream out;
        out.writeInt (static_cast<int> (type));
        out.writeInt (id);
        out.write (content.getData(), content.getSize());
        return out.getMemoryBlock();
    }

    juce::MemoryBlock packMessage (Message type, int id, const juce::XmlElement& content)
    {
        return packMessage (type, id, blockOf (content.toString (juce::XmlElement::TextFormat().singleLine())));
    }

    bool readMessage (const juce::MemoryBlock& message, Message& type, int& id, juce::MemoryBlock& content)
    {
        if (message.getSize() < 8)
            return false;
        juce::MemoryInputStream in (message, false);
        type = static_cast<Message> (in.readInt());
        id = in.readInt();
        content.reset();
        content.append (static_cast<const char*> (message.getData()) + 8, message.getSize() - 8);
        return true;
    }

    // Sin el cero del final (getNumBytesAsUTF8 no lo cuenta)
    juce::MemoryBlock blockOf (const juce::String& text) { return { text.toRawUTF8(), text.getNumBytesAsUTF8() }; }

    std::unique_ptr<juce::XmlElement> xmlIn (const juce::MemoryBlock& content) { return juce::parseXML (content.toString()); }
}
