#include "singing/Singer.h"
#include "i18n/I18n.h"

#include "ml/OrtRuntime.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <numeric>

namespace amt::singing
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }
    }

    bool canSing (juce::String& reason)
    {
        bool available = false;
        const auto status = ml::runtimeStatus (available);
        reason = available ? juce::String() : status;
        return available;
    }

#if AMT_HAS_ONNXRUNTIME
    namespace
    {
        constexpr double frameMs = 1000.0 * 512.0 / 44100.0;
        constexpr int hop = 512;
        constexpr int embedSize = 384;
        constexpr int melBins = 128;
        constexpr int edgeFrames = 8;           // silencio que se da a los modelos antes y después de la frase

        using Floats = std::vector<float>;
        using Ints = std::vector<std::int64_t>;

        juce::String errorText (const std::exception& e) { return juce::String::fromUTF8 (e.what()); }

        /** Entradas de un modelo, por nombre. Guarda los datos mientras se ejecuta. */
        class Inputs
        {
        public:
            void ints (const char* name, Ints v)
            {
                const std::array<std::int64_t, 2> shape { 1, static_cast<std::int64_t> (v.size()) };
                auto& data = intData.emplace_back (std::make_unique<Ints> (std::move (v)));
                add (name, Ort::Value::CreateTensor<std::int64_t> (memory, data->data(), data->size(), shape.data(), shape.size()));
            }
            void floats (const char* name, Floats v, std::int64_t width = 0)
            {
                std::vector<std::int64_t> shape { 1, static_cast<std::int64_t> (v.size()) };
                if (width > 0)
                    shape = { 1, static_cast<std::int64_t> (v.size()) / width, width };
                auto& data = floatData.emplace_back (std::make_unique<Floats> (std::move (v)));
                add (name, Ort::Value::CreateTensor<float> (memory, data->data(), data->size(), shape.data(), shape.size()));
            }
            /** Todo a true: que el modelo lo prediga todo. */
            void retakeAll (const char* name, std::int64_t frames, std::int64_t channels)
            {
                std::vector<std::int64_t> shape { 1, frames };
                if (channels > 0)
                    shape.push_back (channels);
                const auto count = static_cast<std::size_t> (frames * std::max<std::int64_t> (1, channels));
                auto& data = boolData.emplace_back (std::make_unique<bool[]> (count));
                std::fill (data.get(), data.get() + count, true);
                add (name, Ort::Value::CreateTensor<bool> (memory, data.get(), count, shape.data(), shape.size()));
            }
            void scalar (const char* name, std::int64_t v)
            {
                auto& data = intData.emplace_back (std::make_unique<Ints> (Ints { v }));
                add (name, Ort::Value::CreateTensor<std::int64_t> (memory, data->data(), 1, nullptr, 0));
            }
            void scalar (const char* name, float v)
            {
                auto& data = floatData.emplace_back (std::make_unique<Floats> (Floats { v }));
                add (name, Ort::Value::CreateTensor<float> (memory, data->data(), 1, nullptr, 0));
            }
            /** La salida de otro modelo, tal cual. */
            void value (const char* name, Ort::Value&& v) { add (name, std::move (v)); }

            std::vector<Ort::Value> run (Ort::Session& session, std::initializer_list<const char*> outputs)
            {
                const std::vector<const char*> outputNames (outputs);
                auto result = session.Run (Ort::RunOptions { nullptr }, names.data(), values.data(), values.size(), outputNames.data(), outputNames.size());
                if (result.size() != outputNames.size())
                    throw std::runtime_error ("resultado incompleto");
                return result;
            }

        private:
            void add (const char* name, Ort::Value&& v)
            {
                names.push_back (name);
                values.push_back (std::move (v));
            }

            Ort::MemoryInfo memory { Ort::MemoryInfo::CreateCpu (OrtArenaAllocator, OrtMemTypeDefault) };
            std::vector<const char*> names;
            std::vector<Ort::Value> values;
            std::vector<std::unique_ptr<Ints>> intData;
            std::vector<std::unique_ptr<Floats>> floatData;
            std::vector<std::unique_ptr<bool[]>> boolData;
        };

        Floats read (const Ort::Value& v, std::size_t expected)
        {
            const auto count = v.GetTensorTypeAndShapeInfo().GetElementCount();
            if (count != expected)
                throw std::runtime_error ("tamaño inesperado");
            const auto* data = v.GetTensorData<float>();
            Floats out (data, data + count);
            if (! std::all_of (out.begin(), out.end(), [] (float x) { return std::isfinite (x); }))
                throw std::runtime_error ("valores no válidos");
            return out;
        }

        /** El timbre de la voz, repetido en cada trama (o fonema). */
        Floats repeated (const Floats& embed, std::size_t times)
        {
            Floats out;
            out.reserve (embed.size() * times);
            for (std::size_t i = 0; i < times; ++i)
                out.insert (out.end(), embed.begin(), embed.end());
            return out;
        }
    }

    struct Singer::Impl
    {
        enum Model { durationEncoder, duration, pitchEncoder, pitch, varianceEncoder, variance, acoustic, vocoder, numModels };
        std::shared_ptr<const VoiceBank> bank;
        std::array<std::unique_ptr<Ort::Session>, numModels> sessions;
        std::array<Floats, 4> embeds;           // duración, tono, expresión y timbre

        bool loaded() const noexcept { return sessions.back() != nullptr; }

        void reset()
        {
            for (auto& s : sessions)
                s.reset();
            bank.reset();
        }

        void open (std::shared_ptr<const VoiceBank> wanted)
        {
            const char* const names[] = { "files/linguistic-dur.onnx", "files/dur.onnx", "files/linguistic-pitch.onnx", "files/pitch.onnx",
                                          "files/linguistic-variance.onnx", "files/variance.onnx", "files/acoustic.onnx" };
            for (std::size_t i = 0; i < sessions.size(); ++i)
            {
                // ONNX Runtime 1.22 se cierra de golpe al optimizar del todo los modelos de difusión (tono, expresión y
                // timbre): uno de sus pases lee fuera de una lista. Con las optimizaciones básicas no pasa por ahí.
                const bool diffusion = i == pitch || i == variance || i == acoustic;
                Ort::SessionOptions options;
                options.SetGraphOptimizationLevel (diffusion ? GraphOptimizationLevel::ORT_ENABLE_BASIC : GraphOptimizationLevel::ORT_ENABLE_ALL);
                // Cada frase mide distinto, así que la memoria que ONNX Runtime guarda para la siguiente apenas se
                // reutiliza y solo se acumula: medido con frases largas, 2,3 GB de pico con ella y 1,4 GB sin ella.
                options.DisableCpuMemArena();
                options.DisableMemPattern();
                const auto file = i < std::size (names) ? wanted->folder.getChildFile (names[i]) : wanted->vocoder;
               #if JUCE_WINDOWS
                sessions[i] = std::make_unique<Ort::Session> (ml::environment(), file.getFullPathName().toWideCharPointer(), options);
               #else
                sessions[i] = std::make_unique<Ort::Session> (ml::environment(), file.getFullPathName().toRawUTF8(), options);
               #endif
            }
            const char* const embedNames[] = { "dsdur/embeds/chiaki.emb", "dspitch/embeds/chiaki.emb", "dsvariance/embeds/chiaki.emb", "embeds/chiaki.emb" };
            for (std::size_t i = 0; i < embeds.size(); ++i)
            {
                juce::MemoryBlock data;
                if (! wanted->folder.getChildFile (embedNames[i]).loadFileAsData (data) || data.getSize() != embedSize * sizeof (float))
                    throw std::runtime_error (embedNames[i]);
                embeds[i].resize (embedSize);
                std::memcpy (embeds[i].data(), data.getData(), data.getSize());      // float32 en orden bajo, como el procesador
            }
            bank = std::move (wanted);
        }

        std::int64_t token (const std::string& p) const
        {
            const auto it = bank->tokens.find (p);
            if (it == bank->tokens.end())
                throw std::runtime_error ("fonema desconocido: " + p);
            return it->second;
        }

        std::int64_t language (const std::string& p) const
        {
            const auto it = bank->languages.find (phonemeLanguage (p));
            return it != bank->languages.end() ? it->second : 0;
        }

        std::vector<TimedPhoneme> durations (const Phrase& phrase)
        {
            Ints tokens, languages, divisions, pitches;
            std::vector<double> lengths;
            for (std::size_t g = 0; g < phrase.groups.size(); ++g)
            {
                const auto& group = phrase.groups[g];
                for (const auto& p : group.phonemes)
                {
                    tokens.push_back (token (p));
                    languages.push_back (language (p));
                    pitches.push_back (group.pitch);
                }
                divisions.push_back (static_cast<std::int64_t> (group.phonemes.size()));
                lengths.push_back ((g + 1 < phrase.groups.size() ? phrase.groups[g + 1].startMs : phrase.endMs) - group.startMs);
            }
            const auto count = tokens.size();
            Inputs encoder;
            encoder.ints ("tokens", tokens);
            encoder.ints ("languages", languages);
            encoder.ints ("word_div", divisions);
            encoder.ints ("word_dur", framesFor (lengths, frameMs));
            auto encoded = encoder.run (*sessions[durationEncoder], { "encoder_out", "x_masks" });
            Inputs in;
            in.value ("encoder_out", std::move (encoded[0]));
            in.value ("x_masks", std::move (encoded[1]));
            in.ints ("ph_midi", pitches);
            in.floats ("spk_embed", repeated (embeds[0], count), embedSize);
            const auto predicted = read (in.run (*sessions[duration], { "ph_dur_pred" })[0], count);
            auto placed = alignPhonemes (phrase, predicted, frameMs);
            if (placed.empty())
                throw std::runtime_error ("duraciones");
            return placed;
        }

        /** Canta una frase. 'step' recibe lo hecho de la frase (0..1) y devuelve false para cancelar. */
        bool phrase (const Phrase& phrase, const SingOptions& options, Floats& wave, double& startMs, const std::function<bool (double)>& step)
        {
            const auto placed = durations (phrase);
            if (! step (0.03))
                return false;
            Ints tokens { token ("SP") }, languages { 0 };
            std::vector<double> lengths { edgeFrames * frameMs };
            for (const auto& p : placed)
            {
                tokens.push_back (token (p.phoneme));
                languages.push_back (language (p.phoneme));
                lengths.push_back (p.endMs - p.startMs);
            }
            tokens.push_back (token ("SP"));
            languages.push_back (0);
            lengths.push_back (edgeFrames * frameMs);
            const auto phonemeFrames = framesFor (lengths, frameMs);
            const auto total = std::accumulate (phonemeFrames.begin(), phonemeFrames.end(), std::int64_t { 0 });
            const auto frames = static_cast<std::size_t> (total);
            startMs = placed.front().startMs - edgeFrames * frameMs;

            const auto encode = [&] (Model model)
            {
                Inputs in;
                in.ints ("tokens", tokens);
                in.ints ("languages", languages);
                in.ints ("ph_dur", phonemeFrames);
                return std::move (in.run (*sessions[model], { "encoder_out" })[0]);
            };

            // --- Tono ---
            std::vector<double> noteLengths { std::max (0.0, phrase.startMs - startMs) };
            Floats notePitches { static_cast<float> (phrase.notes.front().pitch) };
            for (const auto& n : phrase.notes)
            {
                noteLengths.push_back (n.durationMs);
                notePitches.push_back (static_cast<float> (n.pitch));
            }
            noteLengths.push_back (edgeFrames * frameMs);
            notePitches.push_back (static_cast<float> (phrase.notes.back().pitch));
            auto noteFrames = framesFor (noteLengths, frameMs);
            fitFrames (noteFrames, total);
            Floats tone;
            {
                Inputs in;
                in.value ("encoder_out", encode (pitchEncoder));
                in.ints ("ph_dur", phonemeFrames);
                in.floats ("note_midi", notePitches);
                in.ints ("note_dur", noteFrames);
                in.floats ("pitch", Floats (frames, 60.0f));
                in.floats ("expr", Floats (frames, static_cast<float> (juce::jlimit (0.0, 1.0, options.expression / 100.0))));
                in.retakeAll ("retake", total, 0);
                in.floats ("spk_embed", repeated (embeds[1], frames), embedSize);
                in.scalar ("steps", static_cast<std::int64_t> (10));
                tone = read (in.run (*sessions[pitch], { "pitch_pred" })[0], frames);
            }
            if (! step (0.12))
                return false;

            // --- Aire y tensión ---
            Floats breath, tension;
            {
                Inputs in;
                in.value ("encoder_out", encode (varianceEncoder));
                in.ints ("ph_dur", phonemeFrames);
                in.floats ("pitch", tone);
                in.floats ("breathiness", Floats (frames, 0.0f));
                in.floats ("tension", Floats (frames, 0.0f));
                in.retakeAll ("retake", total, 2);
                in.floats ("spk_embed", repeated (embeds[2], frames), embedSize);
                in.scalar ("steps", static_cast<std::int64_t> (options.draft ? 10 : 40));
                const auto result = in.run (*sessions[variance], { "breathiness_pred", "tension_pred" });
                breath = read (result[0], frames);
                tension = read (result[1], frames);
            }
            for (std::size_t f = 0; f < frames; ++f)
            {
                const double at = (startMs + static_cast<double> (f) * frameMs) / 1000.0;
                breath[f] = juce::jlimit (-96.0f, 0.0f, breath[f] + static_cast<float> (juce::jlimit (-100.0, 100.0, options.breath + SingOptions::curveAt (options.breathCurve, at)) * 0.12));
                tension[f] = juce::jlimit (-10.0f, 10.0f, tension[f] + static_cast<float> (juce::jlimit (-100.0, 100.0, options.tension + SingOptions::curveAt (options.tensionCurve, at)) / 20.0));
            }
            if (! step (0.35))
                return false;

            // --- Timbre ---
            Floats f0 (frames);
            std::transform (tone.begin(), tone.end(), f0.begin(), [] (float t)
                            { return 440.0f * std::pow (2.0f, (juce::jlimit (24.0f, 108.0f, t) - 69.0f) / 12.0f); });
            const auto gender = static_cast<float> (juce::jlimit (-100.0, 100.0, options.gender));
            Ort::Value mel { nullptr };
            {
                Inputs in;
                in.ints ("tokens", tokens);
                in.ints ("languages", languages);
                in.ints ("durations", phonemeFrames);
                in.floats ("f0", f0);
                in.floats ("tension", tension);
                in.floats ("breathiness", breath);
                in.floats ("gender", Floats (frames, -gender * (gender < 0.0f ? bank->genderUp : bank->genderDown)));
                in.floats ("velocity", Floats (frames, 1.0f));
                in.floats ("spk_embed", repeated (embeds[3], frames), embedSize);
                in.scalar ("depth", 0.3f);
                in.scalar ("steps", static_cast<std::int64_t> (options.draft ? 6 : 20));
                mel = std::move (in.run (*sessions[acoustic], { "mel" })[0]);
                if (mel.GetTensorTypeAndShapeInfo().GetElementCount() != frames * melBins)
                    throw std::runtime_error ("tamaño inesperado");
            }
            if (! step (0.85))
                return false;

            Inputs in;
            in.value ("mel", std::move (mel));
            in.floats ("f0", f0);
            wave = read (in.run (*sessions[vocoder], { "waveform" })[0], frames * hop);
            return step (1.0);
        }
    };

    Singer::Singer() : impl (std::make_unique<Impl>()) {}
    Singer::~Singer() = default;
    bool Singer::isLoaded() const noexcept { return impl->loaded(); }
    std::shared_ptr<const VoiceBank> Singer::getBank() const noexcept { return impl->bank; }

    juce::String Singer::load (std::shared_ptr<const VoiceBank> bank)
    {
        juce::String reason;
        if (! canSing (reason))
            return reason;
        if (bank == nullptr)
            return u ("La voz no está instalada.");
        impl->reset();
        try
        {
            impl->open (std::move (bank));
        }
        catch (const std::exception& e)
        {
            impl->reset();
            return u ("No se pudo cargar la voz: ") + errorText (e);
        }
        return {};
    }

    juce::String Singer::sing (const std::vector<Phrase>& phrases, const SingOptions& options, SungAudio& out,
                               const std::function<bool (double)>& keepGoing)
    {
        if (! impl->loaded())
            return u ("La voz no está instalada.");
        double totalMs = 0.0, doneMs = 0.0;
        for (const auto& p : phrases)
            totalMs += p.endMs - p.startMs;
        if (phrases.empty() || totalMs <= 0.0)
            return u ("No hay notas con letra que cantar.");

        struct Part { double startMs; Floats wave; };
        std::vector<Part> parts;
        try
        {
            for (const auto& p : phrases)
            {
                const double length = p.endMs - p.startMs;
                Part part { 0.0, {} };
                if (! impl->phrase (p, options, part.wave, part.startMs,
                                    [&] (double x) { return ! keepGoing || keepGoing ((doneMs + x * length) / totalMs); }))
                    return u ("Cancelado.");
                doneMs += length;
                parts.push_back (std::move (part));
            }
        }
        catch (const std::exception& e)
        {
            return u ("Error al cantar: ") + errorText (e);
        }

        const auto toSamples = [] (double ms) { return static_cast<std::int64_t> (std::llround (ms * voiceSampleRate / 1000.0)); };
        std::int64_t first = toSamples (parts.front().startMs), last = first;
        for (const auto& p : parts)
        {
            first = std::min (first, toSamples (p.startMs));
            last = std::max (last, toSamples (p.startMs) + static_cast<std::int64_t> (p.wave.size()));
        }
        if (last - first > static_cast<std::int64_t> (voiceSampleRate) * 3600)
            return u ("Es demasiado largo para cantarlo de una vez.");
        out.audio.setSize (1, static_cast<int> (last - first));
        out.audio.clear();
        out.startSeconds = static_cast<double> (first) / voiceSampleRate;
        for (auto& p : parts)
        {
            const int n = static_cast<int> (p.wave.size()), fade = std::min (n / 2, 256);
            for (int i = 0; i < fade; ++i)
            {
                const float g = static_cast<float> (i) / static_cast<float> (fade);
                p.wave[static_cast<std::size_t> (i)] *= g;
                p.wave[static_cast<std::size_t> (n - 1 - i)] *= g;
            }
            out.audio.addFrom (0, static_cast<int> (toSamples (p.startMs) - first), p.wave.data(), n);
        }
        return {};
    }
#else
    struct Singer::Impl {};
    Singer::Singer() : impl (std::make_unique<Impl>()) {}
    Singer::~Singer() = default;
    bool Singer::isLoaded() const noexcept { return false; }
    std::shared_ptr<const VoiceBank> Singer::getBank() const noexcept { return nullptr; }
    juce::String Singer::load (std::shared_ptr<const VoiceBank>)
    {
        juce::String reason;
        canSing (reason);
        return reason;
    }
    juce::String Singer::sing (const std::vector<Phrase>&, const SingOptions&, SungAudio&, const std::function<bool (double)>&)
    {
        return u ("La voz no está instalada.");
    }
#endif
}
