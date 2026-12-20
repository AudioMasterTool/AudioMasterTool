#include "separation/StemSeparator.h"
#include "i18n/I18n.h"

#include "core/ErrorText.h"
#include "ml/OrtRuntime.h"

#include <cmath>

namespace amt::separation
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

        constexpr int overlapSamples = segmentSamples / 4;
    }

    const char* stemName (int stem) noexcept
    {
        switch (stem)
        {
            case drums:  return "Batería";
            case bass:   return "Bajo";
            case other:  return "Otros (guitarras, teclados...)";
            case vocals: return "Voz";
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
        const double ratio = fromRate / toRate;
        const int outLength = static_cast<int> (std::ceil (in.getNumSamples() / ratio));
        juce::AudioBuffer<float> out (in.getNumChannels(), outLength);
        for (int c = 0; c < in.getNumChannels(); ++c)
        {
            juce::WindowedSincInterpolator interpolator;
            // El filtro retrasa la salida 100 muestras de entrada: se generan unas muestras de más
            // y se descartan las primeras, y se añaden ceros al final para vaciar su cola.
            const double latency = juce::WindowedSincInterpolator::getBaseLatency();
            const int skip = static_cast<int> (std::lround (latency / ratio));
            std::vector<float> source (static_cast<size_t> (in.getNumSamples()) + 2 * static_cast<size_t> (latency) + 64, 0.0f);
            std::copy (in.getReadPointer (c), in.getReadPointer (c) + in.getNumSamples(), source.begin());
            std::vector<float> temp (static_cast<size_t> (outLength + skip));
            interpolator.process (ratio, source.data(), temp.data(), outLength + skip,
                                  static_cast<int> (source.size()), 0);
            std::copy (temp.begin() + skip, temp.end(), out.getWritePointer (c));
        }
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
        std::unique_ptr<Ort::Session> session;
        std::string inputName, outputName;
        juce::File model;
        Options options;
       #if AMT_TESTING
        int failingRuns = 0;
       #endif

        /** Crea la sesión en la tarjeta (DirectML) o en el procesador y comprueba el modelo. */
        void open (bool gpu)
        {
            session.reset();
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
            session = std::make_unique<Ort::Session> (ml::environment(), path.c_str(), so);

            Ort::AllocatorWithDefaultOptions allocator;
            if (session->GetInputCount() != 1 || session->GetOutputCount() != 1)
                throw std::runtime_error ("modelo con entradas o salidas inesperadas");
            inputName = session->GetInputNameAllocated (0, allocator).get();
            outputName = session->GetOutputNameAllocated (0, allocator).get();
            const auto inShape = session->GetInputTypeInfo (0).GetTensorTypeAndShapeInfo().GetShape();
            const auto outShape = session->GetOutputTypeInfo (0).GetTensorTypeAndShapeInfo().GetShape();
            const bool okIn = inShape.size() == 3 && inShape[1] == 2 && (inShape[2] == segmentSamples || inShape[2] < 0);
            const bool okOut = outShape.size() == 4 && outShape[1] == numStems && outShape[2] == 2;
            if (! okIn || ! okOut)
                throw std::runtime_error ("el modelo no es HT-Demucs de 4 pistas");
        }
    };

    StemSeparator::StemSeparator() : impl (std::make_unique<Impl>()) {}
    StemSeparator::~StemSeparator() = default;

    bool StemSeparator::isLoaded() const noexcept { return impl->session != nullptr; }

    juce::String StemSeparator::load (const juce::File& model, const Options& options)
    {
        impl->session.reset();
        usingGpu = false;
        fellBack = false;
        const auto& rt = ml::runtime();
        if (rt.api == nullptr)
            return rt.error;
        if (! model.existsAsFile())
            return u ("No se encuentra el modelo de separación. Descárgalo primero.");
        impl->model = model;
        impl->options = options;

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
                impl->session.reset();
                fellBack = true;
            }
        }
        try
        {
            impl->open (false);
        }
        catch (const std::exception& e)
        {
            impl->session.reset();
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
        if (impl->session == nullptr)
            return u ("El modelo no está cargado.");

        const int length = mix.getNumSamples();
        if (length <= 0 || mix.getNumChannels() < 1)
            return u ("No hay audio que separar.");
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
            for (int s = 0; s < numStems; ++s)
                for (int c = 0; c < 2; ++c)
                    out[static_cast<size_t> (s)].addFrom (c, 0, part[static_cast<size_t> (s)], c, shift, length, 1.0f / static_cast<float> (numPasses));
        }
        return {};
    }

    juce::String StemSeparator::separateOnce (const juce::AudioBuffer<float>& mix, Stems& out,
                                              const std::function<bool (double)>& keepGoing)
    {
        if (impl->session == nullptr)
            return u ("El modelo no está cargado.");
        const auto length = static_cast<std::int64_t> (mix.getNumSamples());
        if (length <= 0 || mix.getNumChannels() < 1)
            return u ("No hay audio que separar.");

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

        for (size_t k = 0; k < chunks.size(); ++k)
        {
            const auto& chunk = chunks[k];
            std::fill (input.begin(), input.end(), 0.0f);
            for (int c = 0; c < 2; ++c)
            {
                const float* src = mix.getReadPointer (std::min (c, mix.getNumChannels() - 1));
                std::copy (src + chunk.start, src + chunk.start + chunk.length, input.begin() + c * segmentSamples);
            }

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
                    result = impl->session->Run (Ort::RunOptions { nullptr }, inputNames, &tensor, 1, outputNames, 1);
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
                        impl->session.reset();
                        usingGpu = false;
                        return u ("Error al separar: ") + errorText (e2);
                    }
                    usingGpu = false;
                    fellBack = true;
                }
            }

            const float* stems = result.front().GetTensorData<float>();
            const auto shape = result.front().GetTensorTypeAndShapeInfo().GetShape();
            const auto outLength = shape.size() == 4 ? shape[3] : 0;
            if (outLength < chunk.length)
                return u ("El modelo devolvió un resultado de tamaño inesperado.");

            const bool first = k == 0;
            const bool last = k + 1 == chunks.size();
            for (int i = 0; i < chunk.length; ++i)
                weightSum[static_cast<size_t> (chunk.start + i)] += chunkWeight (i, chunk.length, overlapSamples, first, last);
            for (int s = 0; s < numStems; ++s)
                for (int c = 0; c < 2; ++c)
                {
                    float* dest = out[static_cast<size_t> (s)].getWritePointer (c, static_cast<int> (chunk.start));
                    const float* src = stems + (static_cast<std::int64_t> (s) * 2 + c) * outLength;
                    for (int i = 0; i < chunk.length; ++i)
                        dest[i] += src[i] * chunkWeight (i, chunk.length, overlapSamples, first, last);
                }

            if (keepGoing && ! keepGoing (static_cast<double> (k + 1) / static_cast<double> (chunks.size())))
                return u ("Cancelado.");
        }

        for (auto& s : out)
            for (int c = 0; c < 2; ++c)
            {
                float* d = s.getWritePointer (c);
                for (std::int64_t i = 0; i < length; ++i)
                    d[i] /= std::max (1.0e-6f, weightSum[static_cast<size_t> (i)]);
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
    juce::String StemSeparator::load (const juce::File&, const Options&)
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
