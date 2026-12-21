#include "separation/StemSeparator.h"
#include "i18n/I18n.h"

#include "core/ErrorText.h"
#include "dsp/Resampler.h"
#include "ml/OrtRuntime.h"

#include <algorithm>
#include <cmath>

namespace amt::separation
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

        constexpr int overlapSamples = segmentSamples / 4;
    }

    const char* stemName (int stem, int totalStems) noexcept
    {
        switch (stem)
        {
            case drums:  return "Batería";
            case bass:   return "Bajo";
            case other:  return totalStems > numStems ? "Otros" : "Otros (guitarras, teclados...)";
            case vocals: return "Voz";
            case guitar: return "Guitarra";
            case piano:  return "Piano";
            default:     return "?";
        }
    }

    const char* stemFileName (int stem) noexcept
    {
        switch (stem)
        {
            case drums:  return "bateria";
            case bass:   return "bajo";
            case other:  return "otros";
            case vocals: return "voz";
            case guitar: return "guitarra";
            case piano:  return "piano";
            default:     return "pista";
        }
    }

    std::vector<Chunk> planChunks (std::int64_t length)
    {
        std::vector<Chunk> chunks;
        const int stride = segmentSamples - overlapSamples;
        for (std::int64_t start = 0; start < length; start += stride)
        {
            chunks.push_back ({ start, static_cast<int> (std::min<std::int64_t> (segmentSamples, length - start)) });
            if (start + segmentSamples >= length)
                break;
        }
        return chunks;
    }

    float chunkWeight (int index, int length, int overlap, bool first, bool last) noexcept
    {
        float w = 1.0f;
        if (! first && index < overlap)
            w = static_cast<float> (index + 1) / static_cast<float> (overlap + 1);
        if (! last && index >= length - overlap)
            w = std::min (w, static_cast<float> (length - index) / static_cast<float> (overlap + 1));
        return w;
    }

    juce::AudioBuffer<float> resample (const juce::AudioBuffer<float>& in, double fromRate, double toRate)
    {
        if (std::abs (fromRate - toRate) < 0.01)
            return in;
        // Con filtro antialias: al bajar a 44,1 kHz (separador) o a 22,05 kHz (transcripción)
        // lo que no cabe se quita en vez de plegarse en tonos falsos.
        const dsp::Resampler resampler (fromRate, toRate);
        const auto outLength = static_cast<int> (resampler.outputLength (in.getNumSamples()));
        juce::AudioBuffer<float> out (in.getNumChannels(), outLength);
        for (int c = 0; c < in.getNumChannels(); ++c)
            resampler.process (in.getReadPointer (c), in.getNumSamples(), out.getWritePointer (c), outLength);
        return out;
    }

#if AMT_HAS_ONNXRUNTIME
    juce::String runtimeStatus (bool& available)
    {
        return ml::runtimeStatus (available);
    }

    // =====================================================================================
    struct StemSeparator::Impl
    {
        std::vector<std::unique_ptr<Ort::Session>> sessions;   // una por archivo (especialistas: una por pista)
        std::string inputName, outputName;
        std::vector<juce::File> models;
        int stems = numStems;
        Options options;
       #if AMT_TESTING
        int failingRuns = 0;
       #endif

        bool loaded() const noexcept { return ! sessions.empty(); }
        void reset() { sessions.clear(); }

        /** Crea las sesiones en la tarjeta (DirectML) o en el procesador y comprueba los modelos. */
        void open (bool gpu)
        {
            sessions.clear();
            for (const auto& model : models)
                sessions.push_back (openOne (model, gpu));
        }

        std::unique_ptr<Ort::Session> openOne (const juce::File& model, bool gpu)
        {
            Ort::SessionOptions so;
            so.SetGraphOptimizationLevel (GraphOptimizationLevel::ORT_ENABLE_ALL);
            if (options.threads > 0)
                so.SetIntraOpNumThreads (options.threads);
            if (gpu)
            {
                // Requisitos de DirectML: sin patrones de memoria y en secuencia
                so.DisableMemPattern();
                so.SetExecutionMode (ExecutionMode::ORT_SEQUENTIAL);
                if (OrtStatus* status = ml::runtime().appendDml (so, 0))
                {
                    const juce::String message = errorText (Ort::GetApi().GetErrorMessage (status));
                    Ort::GetApi().ReleaseStatus (status);
                    throw std::runtime_error (message.toStdString());
                }
            }
           #if JUCE_WINDOWS
            const std::wstring path = model.getFullPathName().toWideCharPointer();
           #else
            const std::string path = model.getFullPathName().toStdString();
           #endif
            auto session = std::make_unique<Ort::Session> (ml::environment(), path.c_str(), so);

            Ort::AllocatorWithDefaultOptions allocator;
            if (session->GetInputCount() != 1 || session->GetOutputCount() != 1)
                throw std::runtime_error ("modelo con entradas o salidas inesperadas");
            inputName = session->GetInputNameAllocated (0, allocator).get();
            outputName = session->GetOutputNameAllocated (0, allocator).get();
            const auto inShape = session->GetInputTypeInfo (0).GetTensorTypeAndShapeInfo().GetShape();
            const auto outShape = session->GetOutputTypeInfo (0).GetTensorTypeAndShapeInfo().GetShape();
            const bool okIn = inShape.size() == 3 && inShape[1] == 2 && (inShape[2] == segmentSamples || inShape[2] < 0);
            const bool okOut = outShape.size() == 4 && outShape[1] == stems && outShape[2] == 2;
            if (! okIn || ! okOut)
                throw std::runtime_error ("el modelo no es HT-Demucs con el número de pistas esperado");
            return session;
        }
    };

    StemSeparator::StemSeparator() : impl (std::make_unique<Impl>()) {}
    StemSeparator::~StemSeparator() = default;

    bool StemSeparator::isLoaded() const noexcept { return impl->loaded(); }

    juce::String StemSeparator::load (const std::vector<juce::File>& models, int stems, const Options& options)
    {
        impl->reset();
        usingGpu = false;
        fellBack = false;
        const auto& rt = ml::runtime();
        if (rt.api == nullptr)
            return rt.error;
        if (models.empty() || std::any_of (models.begin(), models.end(), [] (const juce::File& f) { return ! f.existsAsFile(); }))
            return u ("No se encuentra el modelo de separación. Descárgalo primero.");
        if (stems != numStems && stems != maxStems)
            return u ("Modelo de separación no válido.");
        // Especialistas: un archivo por pista, cada uno con las 4 pistas (se toma la suya)
        if (models.size() > 1 && static_cast<int> (models.size()) != stems)
            return u ("Modelo de separación no válido.");
        impl->models = models;
        impl->stems = stems;
        impl->options = options;
        loadedStems = stems;

        if (options.useGpu && rt.appendDml != nullptr)
        {
            try
            {
                impl->open (true);
                usingGpu = true;
                return {};
            }
            catch (const std::exception& e)
            {
                // La tarjeta no sirve (o no tiene memoria): se usa el procesador
                DBG ("DirectML no disponible: " << errorText (e));
                juce::ignoreUnused (e);   // DBG no existe en Release
                impl->reset();
                fellBack = true;
            }
        }
        try
        {
            impl->open (false);
        }
        catch (const std::exception& e)
        {
            impl->reset();
            return u ("No se pudo cargar el modelo: ") + errorText (e);
        }
        return {};
    }

   #if AMT_TESTING
    void StemSeparator::failNextRunsForTesting (int count, bool pretendGpu)
    {
        impl->failingRuns = count;
        if (pretendGpu)
            usingGpu = true;
    }
   #endif

    juce::String StemSeparator::separate (const juce::AudioBuffer<float>& mix, Stems& out,
                                          const std::function<bool (double)>& keepGoing)
    {
        if (numPasses <= 1)
            return separateOnce (mix, out, keepGoing);
        if (! impl->loaded())
            return u ("El modelo no está cargado.");

        const int length = mix.getNumSamples();
        if (length <= 0 || mix.getNumChannels() < 1)
            return u ("No hay audio que separar.");
        out.assign (static_cast<size_t> (impl->stems), {});
        for (auto& s : out)
        {
            s.setSize (2, length);
            s.clear();
        }

        // Cada pasada con la canción desplazada (silencio delante) entre 0 y 0,5 s
        constexpr int maxShift = modelSampleRate / 2;
        for (int pass = 0; pass < numPasses; ++pass)
        {
            const int shift = pass * maxShift / numPasses;
            juce::AudioBuffer<float> padded (2, length + shift);
            padded.clear();
            for (int c = 0; c < 2; ++c)
                padded.copyFrom (c, shift, mix, std::min (c, mix.getNumChannels() - 1), 0, length);

            Stems part;
            const auto error = separateOnce (padded, part, [&] (double p)
            {
                return ! keepGoing || keepGoing ((pass + p) / numPasses);
            });
            if (error.isNotEmpty())
                return error;
            for (size_t s = 0; s < out.size(); ++s)
                for (int c = 0; c < 2; ++c)
                    out[s].addFrom (c, 0, part[s], c, shift, length, 1.0f / static_cast<float> (numPasses));
        }
        return {};
    }

    juce::String StemSeparator::separateOnce (const juce::AudioBuffer<float>& mix, Stems& out,
                                              const std::function<bool (double)>& keepGoing)
    {
        if (! impl->loaded())
            return u ("El modelo no está cargado.");
        const auto length = static_cast<std::int64_t> (mix.getNumSamples());
        if (length <= 0 || mix.getNumChannels() < 1)
            return u ("No hay audio que separar.");

        const int stems = impl->stems;
        const bool specialists = impl->models.size() > 1;
        out.assign (static_cast<size_t> (stems), {});
        for (auto& s : out)
        {
            s.setSize (2, static_cast<int> (length));
            s.clear();
        }
        std::vector<float> weightSum (static_cast<size_t> (length), 0.0f);
        std::vector<float> input (static_cast<size_t> (2 * segmentSamples));
        const auto chunks = planChunks (length);
        const std::array<std::int64_t, 3> inShape { 1, 2, segmentSamples };
        const auto memory = Ort::MemoryInfo::CreateCpu (OrtArenaAllocator, OrtMemTypeDefault);
        const auto runs = static_cast<double> (chunks.size() * impl->models.size());
        double done = 0.0;

        for (size_t k = 0; k < chunks.size(); ++k)
        {
            const auto& chunk = chunks[k];
            std::fill (input.begin(), input.end(), 0.0f);
            for (int c = 0; c < 2; ++c)
            {
                const float* src = mix.getReadPointer (std::min (c, mix.getNumChannels() - 1));
                std::copy (src + chunk.start, src + chunk.start + chunk.length, input.begin() + c * segmentSamples);
            }

            const bool first = k == 0;
            const bool last = k + 1 == chunks.size();
            for (int i = 0; i < chunk.length; ++i)
                weightSum[static_cast<size_t> (chunk.start + i)] += chunkWeight (i, chunk.length, overlapSamples, first, last);

            // Un modelo, o un especialista por pista (el especialista k da la pista k)
            for (size_t m = 0; m < impl->sessions.size(); ++m)
            {
                std::vector<Ort::Value> result;
                for (int attempt = 0; result.empty(); ++attempt)
                {
                    try
                    {
                        auto tensor = Ort::Value::CreateTensor<float> (memory, input.data(), input.size(), inShape.data(), inShape.size());
                        const char* inputNames[] = { impl->inputName.c_str() };
                        const char* outputNames[] = { impl->outputName.c_str() };
                       #if AMT_TESTING
                        if (impl->failingRuns > 0)
                        {
                            --impl->failingRuns;
                            throw std::runtime_error ("fallo simulado");
                        }
                       #endif
                        result = impl->sessions[m]->Run (Ort::RunOptions { nullptr }, inputNames, &tensor, 1, outputNames, 1);
                    }
                    catch (const std::exception& e)
                    {
                        if (! usingGpu || attempt > 0)
                            return u ("Error al separar: ") + errorText (e);
                        // La tarjeta ha fallado a mitad (por ejemplo, sin memoria): se sigue con el
                        // procesador desde este mismo trozo, sin perder lo ya separado.
                        DBG ("DirectML ha fallado al separar: " << errorText (e));
                        try
                        {
                            impl->open (false);
                        }
                        catch (const std::exception& e2)
                        {
                            impl->reset();
                            usingGpu = false;
                            return u ("Error al separar: ") + errorText (e2);
                        }
                        usingGpu = false;
                        fellBack = true;
                    }
                }

                const float* data = result.front().GetTensorData<float>();
                const auto shape = result.front().GetTensorTypeAndShapeInfo().GetShape();
                const auto outLength = shape.size() == 4 ? shape[3] : 0;
                if (outLength < chunk.length || shape[1] != stems)
                    return u ("El modelo devolvió un resultado de tamaño inesperado.");

                for (int s = 0; s < stems; ++s)
                {
                    if (specialists && s != static_cast<int> (m))
                        continue;
                    for (int c = 0; c < 2; ++c)
                    {
                        float* dest = out[static_cast<size_t> (s)].getWritePointer (c, static_cast<int> (chunk.start));
                        const float* src = data + (static_cast<std::int64_t> (s) * 2 + c) * outLength;
                        for (int i = 0; i < chunk.length; ++i)
                            dest[i] += src[i] * chunkWeight (i, chunk.length, overlapSamples, first, last);
                    }
                }

                done += 1.0;
                if (keepGoing && ! keepGoing (done / runs))
                    return u ("Cancelado.");
            }
        }

        for (auto& s : out)
            for (int c = 0; c < 2; ++c)
            {
                float* d = s.getWritePointer (c);
                for (std::int64_t i = 0; i < length; ++i)
                {
                    const float w = weightSum[static_cast<size_t> (i)];
                    if (w > 0.0f)
                        d[i] /= w;
                }
            }
        return {};
    }
#else
    juce::String runtimeStatus (bool& available)
    {
        return ml::runtimeStatus (available);
    }

    struct StemSeparator::Impl {};
    StemSeparator::StemSeparator() : impl (std::make_unique<Impl>()) {}
    StemSeparator::~StemSeparator() = default;
    bool StemSeparator::isLoaded() const noexcept { return false; }
    juce::String StemSeparator::load (const std::vector<juce::File>&, int, const Options&)
    {
        return u ("El separador no está disponible en este sistema (falta ONNX Runtime).");
    }
    juce::String StemSeparator::separate (const juce::AudioBuffer<float>&, Stems&, const std::function<bool (double)>&)
    {
        return u ("El separador no está disponible en este sistema.");
    }
    juce::String StemSeparator::separateOnce (const juce::AudioBuffer<float>&, Stems&, const std::function<bool (double)>&)
    {
        return u ("El separador no está disponible en este sistema.");
    }
#endif
}
