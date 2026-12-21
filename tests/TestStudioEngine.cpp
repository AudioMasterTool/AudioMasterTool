// Pruebas del motor del estudio que necesitan JUCE: que arrancar, parar, saltar, dar la vuelta
// al bucle o puentear un pedal sonando no produzca saltos en la onda (chasquidos).
#include "TestFramework.h"
#include "fx/EffectChain.h"
#include "studio/StudioEngine.h"

#include <algorithm>
#include <cmath>
#include <numbers>

using namespace amt;

namespace
{
    constexpr double rate = 48000.0;
    constexpr int block = 256;

    /** Estudio con un proyecto temporal y una pista con un seno, procesado como en el callback de audio. */
    struct Rig
    {
        studio::StudioEngine studio;
        juce::File folder = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                .getChildFile ("amt-pruebas-estudio").getNonexistentSibling();
        std::vector<float> out;
        int track = -1;

        explicit Rig (float amplitude)
        {
            studio.prepare (rate, block, 0, 0);
            ok = studio.newProject (folder).isEmpty();
            studio.setClickEnabled (false);
            studio.setCountInBars (0);
            studio.setMasterVolume (1.0f);
            track = addSine (100.0, 4.0, amplitude);
            if (track >= 0)
                studio.getControls (track).volume.store (1.0f);
        }

        ~Rig() { folder.deleteRecursively(); }

        int addSine (double hz, double seconds, float amplitude)
        {
            juce::AudioBuffer<float> b (2, static_cast<int> (seconds * rate));
            for (int i = 0; i < b.getNumSamples(); ++i)
            {
                const auto v = amplitude * static_cast<float> (std::sin (2.0 * std::numbers::pi * hz * i / rate));
                b.setSample (0, i, v);
                b.setSample (1, i, v);
            }
            const auto file = folder.getChildFile ("seno.wav");
            {
                juce::WavAudioFormat wav;
                std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (file);
                auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions{}.withSampleRate (rate)
                                                                .withNumChannels (2).withBitsPerSample (24));
                if (writer == nullptr)
                    return -1;
                writer->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
            }
            const int t = studio.addTrack ("seno", studio::TrackSource::none, 0, false);
            if (t < 0 || studio.importAudio (t, file, 0).isNotEmpty())
                return -1;
            for (int i = 0; i < studio.getNumTracks(); ++i)
                if (! studio.getTrack (i).clips.empty())
                    return i;
            return -1;
        }

        void run (int blocks)
        {
            std::vector<float> l (block), r (block);
            float* outputs[2] = { l.data(), r.data() };
            for (int b = 0; b < blocks; ++b)
            {
                std::fill (l.begin(), l.end(), 0.0f);
                std::fill (r.begin(), r.end(), 0.0f);
                studio.beginBlock();
                const studio::StudioEngine::LiveSources live {};
                studio.process (nullptr, 0, live, outputs, 2, block);
                out.insert (out.end(), l.begin(), l.end());
            }
        }

        /** Mayor diferencia entre dos muestras seguidas desde 'from'. */
        float maxStep (size_t from) const
        {
            float m = 0.0f;
            for (size_t i = std::max<size_t> (1, from); i < out.size(); ++i)
                m = std::max (m, std::abs (out[i] - out[i - 1]));
            return m;
        }

        float peak (size_t from) const
        {
            float m = 0.0f;
            for (size_t i = from; i < out.size(); ++i)
                m = std::max (m, std::abs (out[i]));
            return m;
        }

        bool ok = false;
    };

    /** Mayor paso entre muestras de un seno de 100 Hz con esa amplitud (con un 5 % de margen). */
    float naturalStep (float amplitude)
    {
        return static_cast<float> (2.0 * std::numbers::pi * 100.0 / rate * amplitude) * 1.05f;
    }
}

TEST_CASE ("Estudio: arrancar y parar en mitad de la onda no chasquea")
{
    Rig rig (0.5f);
    REQUIRE (rig.ok && rig.track >= 0);
    rig.run (20);
    rig.studio.locate (static_cast<std::int64_t> (rate * 0.5) + 37);
    rig.studio.play();
    rig.run (40);
    CHECK (rig.peak (20 * block) > 0.45f);      // suena
    rig.studio.stop();
    rig.run (20);
    CHECK (rig.maxStep (0) < naturalStep (0.5f) * 1.6f);
}

TEST_CASE ("Estudio: saltar a otro punto sonando no chasquea")
{
    Rig rig (0.5f);
    REQUIRE (rig.ok && rig.track >= 0);
    rig.studio.play();
    rig.run (40);
    rig.studio.locate (static_cast<std::int64_t> (rate * 2.0) + 123);
    rig.run (40);
    CHECK (rig.maxStep (0) < naturalStep (0.5f) * 1.6f);
}

TEST_CASE ("Estudio: la vuelta del bucle se cruza sin chasquido")
{
    Rig rig (0.5f);
    REQUIRE (rig.ok && rig.track >= 0);
    rig.studio.setLoopRange (static_cast<std::int64_t> (rate * 0.1), static_cast<std::int64_t> (rate * 0.1 + 7777));
    rig.studio.setLoopEnabled (true);
    rig.studio.locate (static_cast<std::int64_t> (rate * 0.1));
    rig.studio.play();
    rig.run (200);      // seis vueltas
    CHECK (rig.maxStep (2000) < naturalStep (0.5f) * 1.6f);
}

TEST_CASE ("Estudio: puentear un pedal con retardo sonando no salta ni chasquea")
{
    for (const float gainDb : { 0.0f, 12.0f })   // sin cambiar el sonido y aplastándolo contra el techo
    {
        Rig rig (0.2f);
        REQUIRE (rig.ok && rig.track >= 0);
        auto slot = fx::createBuiltinSlot (juce::String ("limiter"));
        REQUIRE (slot != nullptr);
        auto* limiter = slot.get();
        limiter->getEffect().setParam (0, gainDb);
        rig.studio.getChain (rig.track).insert (0, std::move (slot));
        CHECK (limiter->latencySamples() > 0);
        rig.studio.play();
        rig.run (40);
        const float loud = rig.peak (20 * block);
        limiter->setBypassed (true);
        rig.run (40);
        CHECK (rig.studio.getChain (rig.track).latencySamples() == limiter->latencySamples());   // el retardo se mantiene
        limiter->setBypassed (false);
        rig.run (40);
        CHECK (rig.maxStep (4000) < naturalStep (std::max (loud, 0.2f)) * 1.6f);
    }
}

TEST_CASE ("Estudio: volver a puentear un pedal mientras arranca acaba sonando sin él")
{
    Rig rig (0.2f);
    REQUIRE (rig.ok && rig.track >= 0);
    auto slot = fx::createBuiltinSlot (juce::String ("limiter"));
    REQUIRE (slot != nullptr);
    auto* limiter = slot.get();
    limiter->getEffect().setParam (0, 12.0f);     // aplasta: con el pedal el nivel cambia mucho
    rig.studio.getChain (rig.track).insert (0, std::move (slot));
    limiter->setBypassed (true);
    rig.studio.play();
    rig.run (20);
    const auto dryPeak = rig.peak (10 * block);
    limiter->setBypassed (false);
    rig.run (1);                                   // en pleno calentamiento del pedal
    limiter->setBypassed (true);
    rig.run (40);
    const auto from = rig.out.size() - 10 * block;
    CHECK (std::abs (rig.peak (from) - dryPeak) < 0.01f);   // suena la señal sin procesar
    CHECK (rig.maxStep (10 * block) < naturalStep (0.2f) * 1.6f);
}

TEST_CASE ("Estudio: grabar en 32 bits coma flotante no recorta lo que pasa de 0 dBFS")
{
    for (const bool floating : { false, true })
    {
        Rig rig (0.5f);
        REQUIRE (rig.ok);
        rig.studio.setRecordFloat (floating);
        const int t = rig.studio.addTrack ("entrada", studio::TrackSource::input, 0, false);
        REQUIRE (t >= 0);
        rig.studio.getControls (t).armed.store (true);
        REQUIRE (rig.studio.record().isEmpty());

        // Entrada a 1,5 (por encima de 0 dBFS: un plugin de entrada o una suma pueden dar esto)
        std::vector<float> in (block, 1.5f), l (block), r (block);
        const float* inputs[1] = { in.data() };
        float* outputs[2] = { l.data(), r.data() };
        for (int b = 0; b < 200; ++b)
        {
            rig.studio.beginBlock();
            const studio::StudioEngine::LiveSources live {};
            rig.studio.process (inputs, 1, live, outputs, 2, block);
        }
        rig.studio.stop();
        const auto& clips = rig.studio.getTrack (t).clips;
        REQUIRE (! clips.empty());
        const auto data = rig.studio.getClip (clips.back().clipId);
        REQUIRE (data != nullptr);
        const float peak = data->audio.getMagnitude (0, 0, data->audio.getNumSamples());
        if (floating)
            CHECK (std::abs (peak - 1.5f) < 1.0e-3f);
        else
            CHECK (peak <= 1.0f);
    }
}
