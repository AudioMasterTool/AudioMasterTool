#include "transcription/Transcriber.h"
#include "i18n/I18n.h"

#include "core/ErrorText.h"
#include "dsp/BeatTracker.h"

#include "AmtBinaryData.h"
#include "ml/OrtRuntime.h"
#include "separation/StemSeparator.h"

#include <array>
#include <cmath>

namespace amt::transcription
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }
        constexpr int batchSize = 8;   // ventanas por llamada al modelo
    }

    std::vector<float> toModelInput (const juce::AudioBuffer<float>& audio, double rate)
    {
        const int channels = audio.getNumChannels();
        const int length = audio.getNumSamples();
        if (channels <= 0 || length <= 0 || rate <= 0.0)
            return {};
        juce::AudioBuffer<float> mono (1, length);
        mono.clear();
        for (int c = 0; c < channels; ++c)
            mono.addFrom (0, 0, audio, c, 0, length, 1.0f / static_cast<float> (channels));
        const auto resampled = separation::resample (mono, rate, static_cast<double> (sampleRate));
        return std::vector<float> (resampled.getReadPointer (0), resampled.getReadPointer (0) + resampled.getNumSamples());
    }

#if AMT_HAS_ONNXRUNTIME
    struct Transcriber::Impl
    {
        std::unique_ptr<Ort::Session> session;
        std::string inputName;
        std::array<std::string, 3> outputNames;   // notas, inicios, contornos
    };

    Transcriber::Transcriber() : impl (std::make_unique<Impl>()) {}
    Transcriber::~Transcriber() = default;

    bool Transcriber::isLoaded() const noexcept { return impl->session != nullptr; }

    juce::String Transcriber::load()
    {
        if (impl->session != nullptr)
            return {};
        const auto& rt = ml::runtime();
        if (rt.api == nullptr)
            return rt.error;
        try
        {
            Ort::SessionOptions so;
            so.SetGraphOptimizationLevel (GraphOptimizationLevel::ORT_ENABLE_ALL);
            impl->session = std::make_unique<Ort::Session> (ml::environment(), AmtBinary::basicpitchnmp_onnx,
                                                            static_cast<size_t> (AmtBinary::basicpitchnmp_onnxSize), so);
            Ort::AllocatorWithDefaultOptions allocator;
            if (impl->session->GetInputCount() != 1 || impl->session->GetOutputCount() != 3)
                throw std::runtime_error ("entradas o salidas inesperadas");
            impl->inputName = impl->session->GetInputNameAllocated (0, allocator).get();
            const auto inShape = impl->session->GetInputTypeInfo (0).GetTensorTypeAndShapeInfo().GetShape();
            if (inShape.size() != 3 || inShape[1] != windowSamples || inShape[2] != 1)
                throw std::runtime_error ("la entrada no es la de Basic Pitch");

            // Mismas salidas que basic_pitch/inference.py: :1 notas, :2 inicios, :0 contornos
            const std::array<const char*, 3> wanted { "StatefulPartitionedCall:1", "StatefulPartitionedCall:2", "StatefulPartitionedCall:0" };
            const std::array<int64_t, 3> bins { numPitches, numPitches, contourBins };
            for (size_t k = 0; k < wanted.size(); ++k)
            {
                bool found = false;
                for (size_t o = 0; o < impl->session->GetOutputCount(); ++o)
                {
                    const std::string name = impl->session->GetOutputNameAllocated (o, allocator).get();
                    if (name != wanted[k])
                        continue;
                    const auto shape = impl->session->GetOutputTypeInfo (o).GetTensorTypeAndShapeInfo().GetShape();
                    if (shape.size() != 3 || shape[1] != framesPerWindow || shape[2] != bins[k])
                        throw std::runtime_error ("una salida no tiene la forma esperada");
                    found = true;
                }
                if (! found)
                    throw std::runtime_error ("falta una salida del modelo");
                impl->outputNames[k] = wanted[k];
            }
        }
        catch (const std::exception& e)
        {
            impl->session.reset();
            return u ("No se pudo cargar el modelo de transcripción: ") + errorText (e);
        }
        return {};
    }

    juce::String Transcriber::run (const std::vector<float>& mono, Activations& out, const std::function<bool (double)>& keepGoing)
    {
        if (impl->session == nullptr)
            return u ("El modelo no está cargado.");
        if (mono.empty())
            return u ("No hay audio que transcribir.");
        const auto length = static_cast<std::int64_t> (mono.size());
        const auto windows = numWindows (length);
        Unwrapper unwrapper (length);
        const auto memory = Ort::MemoryInfo::CreateCpu (OrtArenaAllocator, OrtMemTypeDefault);
        const char* inputNames[] = { impl->inputName.c_str() };
        const char* outputNames[] = { impl->outputNames[0].c_str(), impl->outputNames[1].c_str(), impl->outputNames[2].c_str() };
        std::vector<float> input;
        try
        {
            for (std::int64_t first = 0; first < windows; first += batchSize)
            {
                const auto count = std::min<std::int64_t> (batchSize, windows - first);
                input.assign (static_cast<size_t> (count) * windowSamples, 0.0f);
                for (std::int64_t w = 0; w < count; ++w)
                    fillWindow (mono.data(), length, first + w, input.data() + w * windowSamples);
                const std::array<int64_t, 3> shape { count, windowSamples, 1 };
                auto tensor = Ort::Value::CreateTensor<float> (memory, input.data(), input.size(), shape.data(), shape.size());
                auto result = impl->session->Run (Ort::RunOptions { nullptr }, inputNames, &tensor, 1, outputNames, 3);
                const float* note = result[0].GetTensorData<float>();
                const float* onset = result[1].GetTensorData<float>();
                const float* contour = result[2].GetTensorData<float>();
                for (std::int64_t w = 0; w < count; ++w)
                    unwrapper.add (note + w * framesPerWindow * numPitches, onset + w * framesPerWindow * numPitches,
                                   contour + w * framesPerWindow * contourBins);
                if (keepGoing && ! keepGoing (static_cast<double> (first + count) / static_cast<double> (windows)))
                    return u ("Cancelado.");
            }
        }
        catch (const std::exception& e)
        {
            return u ("Error al transcribir: ") + errorText (e);
        }
        out = unwrapper.finish();
        return {};
    }
#else
    struct Transcriber::Impl {};
    Transcriber::Transcriber() : impl (std::make_unique<Impl>()) {}
    Transcriber::~Transcriber() = default;
    bool Transcriber::isLoaded() const noexcept { return false; }
    juce::String Transcriber::load()
    {
        return u ("La transcripción no está disponible en este sistema (falta ONNX Runtime).");
    }
    juce::String Transcriber::run (const std::vector<float>&, Activations&, const std::function<bool (double)>&)
    {
        return u ("La transcripción no está disponible en este sistema.");
    }
#endif

    void detectTempo (const std::vector<float>& mono, dsp::TempoEstimate& tempo, std::vector<double>& beats)
    {
        tempo = {};
        beats.clear();
        if (mono.empty())
            return;
        const auto grid = dsp::detectBeats (mono.data(), mono.size(), transcription::sampleRate);
        if (grid.bpm > 0.0 && ! grid.beats.empty())
        {
            tempo.bpm = grid.bpm;
            tempo.confidence = grid.confidence;
            tempo.firstBeat = std::fmod (grid.beats.front(), 60.0 / grid.bpm);
            beats = grid.beats;
        }
        else
            tempo = dsp::estimateTempo (mono.data(), mono.size(), transcription::sampleRate);
    }

    juce::String analyse (const juce::AudioBuffer<float>& audio, double rate, Transcriber& transcriber, Analysis& out,
                          const std::function<bool (double)>& keepGoing)
    {
        const auto mono = toModelInput (audio, rate);
        if (mono.empty())
            return u ("No hay audio que transcribir.");
        out.seconds = static_cast<double> (mono.size()) / transcription::sampleRate;
        detectTempo (mono, out.tempo, out.beats);
        if (keepGoing && ! keepGoing (0.05))
            return u ("Cancelado.");
        if (auto error = transcriber.load(); error.isNotEmpty())
            return error;
        return transcriber.run (mono, out.activations, [&keepGoing] (double p) { return ! keepGoing || keepGoing (0.05 + 0.95 * p); });
    }
}
