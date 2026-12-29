// Pruebas del motor del estudio que necesitan JUCE: que arrancar, parar, saltar, dar la vuelta
// al bucle o puentear un pedal sonando no produzca saltos en la onda (chasquidos).
#include "TestFramework.h"
#include "fx/EffectChain.h"
#include "studio/StudioEngine.h"

#include "media/WavRepair.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <limits>
#include <thread>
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
            const auto file = folder.getChildFile ("seno.wav").getNonexistentSibling();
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
            return studio.getTrack (t).clips.empty() ? -1 : t;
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
        rig.studio.completeRecording (true);
        const auto& clips = rig.studio.getTrack (t).clips;
        REQUIRE (! clips.empty());
        const auto data = rig.studio.getClip (clips.back().clipId);
        REQUIRE (data != nullptr);
        const float peak = data->memory->getMagnitude (0, 0, data->memory->getNumSamples());
        if (floating)
            CHECK (std::abs (peak - 1.5f) < 1.0e-3f);
        else
            CHECK (peak <= 1.0f);
    }
}

namespace
{
    /** Graba 'blocks' bloques de una entrada mono que vale (índice global de muestra) / 1e6. */
    void recordRamp (studio::StudioEngine& st, int blocks, std::int64_t& counter)
    {
        std::vector<float> in (block), l (block), r (block);
        const float* inputs[1] = { in.data() };
        float* outputs[2] = { l.data(), r.data() };
        for (int b = 0; b < blocks; ++b)
        {
            for (auto& v : in)
                v = static_cast<float> (static_cast<double> (counter++) * 1.0e-6);
            st.beginBlock();
            const studio::StudioEngine::LiveSources live {};
            st.process (inputs, 1, live, outputs, 2, block);
        }
    }

    std::uint32_t dataSizeOf (const juce::File& wav)
    {
        juce::MemoryBlock mb;
        wav.loadFileAsData (mb);
        const auto* d = static_cast<const unsigned char*> (mb.getData());
        for (size_t pos = 12; pos + 8 <= mb.getSize();)
        {
            const std::uint32_t size = d[pos + 4] | (d[pos + 5] << 8) | (d[pos + 6] << 16) | (static_cast<std::uint32_t> (d[pos + 7]) << 24);
            if (std::memcmp (d + pos, "data", 4) == 0)
                return size;
            pos += 8 + size + (size & 1);
        }
        return 0;
    }
}

TEST_CASE ("Estudio: grabar desde el principio con latencia deja el archivo ya recortado y en su sitio")
{
    Rig rig (0.5f);
    REQUIRE (rig.ok);
    rig.studio.prepare (rate, block, 100, 50);             // latencia de entrada + salida = 150 muestras
    const int t = rig.studio.addTrack ("entrada", studio::TrackSource::input, 0, false);
    REQUIRE (t >= 0);
    rig.studio.getControls (t).armed.store (true);
    rig.studio.locate (0);
    REQUIRE (rig.studio.record().isEmpty());

    std::int64_t counter = 0;
    recordRamp (rig.studio, 100, counter);
    rig.studio.stop();
    CHECK (rig.studio.isRecording());                      // las tomas se cargan en segundo plano
    rig.studio.completeRecording (true);
    CHECK (! rig.studio.isRecording());

    const auto& clips = rig.studio.getTrack (t).clips;
    REQUIRE (clips.size() == 1);
    CHECK (clips[0].start == 0);
    const auto data = rig.studio.getClip (clips[0].clipId);
    REQUIRE (data != nullptr);
    CHECK (data->memory->getNumSamples() == 100 * block - 150);
    // La primera muestra de la toma es lo que entró 150 muestras después de empezar (lo que se tocó en el 0)
    CHECK (std::abs (data->memory->getSample (0, 0) - 150.0e-6f) < 1.0e-7f);

    // El archivo tiene exactamente lo mismo (no se reescribe al parar) y no queda su ficha
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (data->file));
    REQUIRE (reader != nullptr);
    CHECK (reader->lengthInSamples == 100 * block - 150);
    CHECK (! data->file.getSiblingFile (data->file.getFileName() + ".amttoma").exists());
}

TEST_CASE ("Estudio: la cabecera de la toma se actualiza mientras se graba")
{
    Rig rig (0.5f);
    REQUIRE (rig.ok);
    const int t = rig.studio.addTrack ("entrada", studio::TrackSource::input, 0, false);
    REQUIRE (t >= 0);
    rig.studio.getControls (t).armed.store (true);
    REQUIRE (rig.studio.record().isEmpty());

    std::int64_t counter = 0;
    recordRamp (rig.studio, static_cast<int> (3.0 * rate / block), counter);   // 3 s

    // Sin parar: el WAV ya dice tener audio (si el programa se cerrase ahora, se podría abrir)
    const auto audio = rig.folder.getChildFile ("Audio");
    juce::File take;
    for (const auto& e : juce::RangedDirectoryIterator (audio, false, "*.wav", juce::File::findFiles))
        if (e.getFile().getFileName().startsWith ("entrada"))
            take = e.getFile();
    REQUIRE (take.existsAsFile());
    CHECK (take.getSiblingFile (take.getFileName() + ".amttoma").existsAsFile());
    std::uint32_t declared = 0;
    for (int tries = 0; tries < 100 && declared == 0; ++tries)
    {
        std::this_thread::sleep_for (std::chrono::milliseconds (20));
        declared = dataSizeOf (take);
    }
    CHECK (declared >= static_cast<std::uint32_t> (rate) * 4u);      // al menos un segundo (mono, 32 bits)

    rig.studio.stop();
    rig.studio.completeRecording (true);
    CHECK (! rig.studio.getTrack (t).clips.empty());
}

TEST_CASE ("Estudio: una toma de una grabación cortada se recupera al abrir el proyecto")
{
    Rig rig (0.5f);
    REQUIRE (rig.ok);
    const int t = rig.studio.addTrack ("voz", studio::TrackSource::input, 0, false);
    REQUIRE (t >= 0);
    const int trackId = rig.studio.getTrack (t).id;
    REQUIRE (rig.studio.saveProject().isEmpty());

    // Toma «cortada»: WAV con la cabecera a cero (como la deja un cierre inesperado) y su ficha
    const auto wav = rig.folder.getChildFile ("Audio").getChildFile ("voz cortada.wav");
    {
        juce::AudioBuffer<float> b (1, 4800);
        for (int i = 0; i < b.getNumSamples(); ++i)
            b.setSample (0, i, 0.25f);
        juce::WavAudioFormat format;
        std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (wav);
        auto writer = format.createWriterFor (stream, juce::AudioFormatWriterOptions{}.withSampleRate (rate)
                                                          .withNumChannels (1).withBitsPerSample (32)
                                                          .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
        REQUIRE (writer != nullptr);
        writer->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
    }
    {
        juce::MemoryBlock mb;
        wav.loadFileAsData (mb);
        auto* d = static_cast<unsigned char*> (mb.getData());
        for (size_t pos = 12; pos + 8 <= mb.getSize();)
        {
            const std::uint32_t size = d[pos + 4] | (d[pos + 5] << 8) | (d[pos + 6] << 16) | (static_cast<std::uint32_t> (d[pos + 7]) << 24);
            if (std::memcmp (d + pos, "data", 4) == 0)
            {
                std::memset (d + pos + 4, 0, 4);
                break;
            }
            pos += 8 + size + (size & 1);
        }
        std::memset (d + 4, 0, 4);
        wav.replaceWithData (mb.getData(), mb.getSize());
    }
    juce::XmlElement side ("AMTTAKE");
    side.setAttribute ("track", trackId);
    side.setAttribute ("name", "voz");
    side.setAttribute ("start", "96000");
    side.setAttribute ("rate", rate);
    const auto sidecar = wav.getSiblingFile (wav.getFileName() + ".amttoma");
    REQUIRE (side.writeTo (sidecar));
    // Una grabación en marcha (archivo recién tocado) no se toca
    CHECK (rig.studio.recoverInterruptedTakes() == 0);
    wav.setLastModificationTime (juce::Time::getCurrentTime() - juce::RelativeTime::minutes (5));

    REQUIRE (rig.studio.openProject (rig.folder).isEmpty());
    CHECK (rig.studio.recoverInterruptedTakes() == 1);
    CHECK (! sidecar.exists());
    int index = -1;
    for (int i = 0; i < rig.studio.getNumTracks(); ++i)
        if (rig.studio.getTrack (i).id == trackId)
            index = i;
    REQUIRE (index >= 0);
    const auto& clips = rig.studio.getTrack (index).clips;
    REQUIRE (clips.size() == 1);
    CHECK (clips[0].start == 96000);
    CHECK (clips[0].length == 4800);
    CHECK (! rig.studio.isDirty());                         // se guarda en el acto
    CHECK (! rig.studio.takeWarnings().isEmpty());          // y se avisa
}

TEST_CASE ("Estudio: si el dispositivo se para grabando, se avisa y la toma se guarda")
{
    Rig rig (0.5f);
    REQUIRE (rig.ok);
    const int t = rig.studio.addTrack ("entrada", studio::TrackSource::input, 0, false);
    REQUIRE (t >= 0);
    rig.studio.getControls (t).armed.store (true);
    REQUIRE (rig.studio.record().isEmpty());
    CHECK (! rig.studio.takeRecordingInterrupted());
    std::int64_t counter = 0;
    recordRamp (rig.studio, 50, counter);

    rig.studio.deviceStopped();                             // la interfaz se desconecta
    rig.studio.prepare (rate, block, 0, 0);                 // y vuelve (o se cambian sus ajustes)
    recordRamp (rig.studio, 50, counter);                   // el audio sigue, pero ya no graba (está parado)
    CHECK (rig.studio.takeRecordingInterrupted());
    CHECK (! rig.studio.takeRecordingInterrupted());        // se avisa una vez
    rig.studio.stop();
    rig.studio.completeRecording (true);
    const auto& clips = rig.studio.getTrack (t).clips;
    REQUIRE (clips.size() == 1);
    CHECK (clips[0].length == 50 * block);
}

TEST_CASE ("Estudio: exportar pistas por separado da un WAV por pista, alineados y de la misma duración")
{
    Rig rig (0.5f);
    REQUIRE (rig.ok && rig.track >= 0);
    // Segunda pista: el mismo seno más corto (2 s) y a la izquierda; una tercera silenciada no se exporta
    const int second = rig.addSine (100.0, 2.0, 0.25f);
    REQUIRE (second >= 0);
    rig.studio.setPanLaw (studio::PanLaw::constantPowerCentre);
    for (int i = 0; i < rig.studio.getNumTracks(); ++i)
        rig.studio.getControls (i).volume.store (1.0f);
    const int last = rig.studio.getNumTracks() - 1;
    rig.studio.getControls (last).pan.store (-1.0f);
    const int muted = rig.addSine (100.0, 1.0, 0.5f);
    REQUIRE (muted >= 0);
    rig.studio.getControls (rig.studio.getNumTracks() - 1).mute.store (true);

    const auto out = rig.folder.getChildFile ("Stems");
    juce::Array<juce::File> files;
    REQUIRE (rig.studio.exportStems (out, {}, false, &files).isEmpty());
    REQUIRE (files.size() == 2);

    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> a (fm.createReaderFor (files[0])), b (fm.createReaderFor (files[1]));
    REQUIRE (a != nullptr && b != nullptr);
    CHECK (a->lengthInSamples == b->lengthInSamples);
    CHECK (a->lengthInSamples >= static_cast<juce::int64> (4.0 * rate));
    CHECK (a->usesFloatingPointData);

    juce::AudioBuffer<float> bb (2, static_cast<int> (b->lengthInSamples));
    b->read (&bb, 0, bb.getNumSamples(), 0, true, true);
    // A la izquierda con potencia constante compensada: +3 dB en la izquierda, nada en la derecha
    CHECK (std::abs (bb.getMagnitude (0, 0, static_cast<int> (rate)) - 0.25f * std::sqrt (2.0f)) < 0.01f);
    CHECK (bb.getMagnitude (1, 0, bb.getNumSamples()) < 1.0e-6f);
    // Pasados sus 2 s, silencio hasta el final (relleno para igualar)
    CHECK (bb.getMagnitude (0, static_cast<int> (2.1 * rate), static_cast<int> (b->lengthInSamples) - static_cast<int> (2.1 * rate)) < 1.0e-6f);
}

TEST_CASE ("Estudio: leyes de panorama")
{
    using studio::PanLaw;
    auto g = studio::panGains (PanLaw::balance, 1.0f, 0.0f);
    CHECK (std::abs (g.first - 1.0f) < 1e-6f && std::abs (g.second - 1.0f) < 1e-6f);
    g = studio::panGains (PanLaw::balance, 1.0f, 0.5f);
    CHECK (std::abs (g.first - 0.5f) < 1e-6f && std::abs (g.second - 1.0f) < 1e-6f);
    g = studio::panGains (PanLaw::constantPower, 1.0f, 0.0f);
    CHECK (std::abs (g.first - 0.70710678f) < 1e-6f && std::abs (g.second - 0.70710678f) < 1e-6f);
    g = studio::panGains (PanLaw::constantPowerCentre, 1.0f, 0.0f);
    CHECK (std::abs (g.first - 1.0f) < 1e-6f && std::abs (g.second - 1.0f) < 1e-6f);
    // La potencia (L² + R²) no cambia al mover el panorama
    for (const float pan : { -1.0f, -0.3f, 0.4f, 1.0f })
    {
        g = studio::panGains (PanLaw::constantPowerCentre, 0.8f, pan);
        CHECK (std::abs (g.first * g.first + g.second * g.second - 2.0f * 0.64f) < 1e-4f);
    }
}

TEST_CASE ("Estudio: copias de seguridad al guardar y proyecto dañado que se abre desde la copia")
{
    Rig rig (0.5f);
    REQUIRE (rig.ok);
    const auto backups = rig.folder.getChildFile ("Copias de seguridad");
    for (int i = 0; i < 3; ++i)
    {
        rig.studio.setTempo (90.0 + i);
        REQUIRE (rig.studio.saveProject().isEmpty());
        juce::Thread::sleep (1100);      // la copia lleva la hora en el nombre
    }
    const auto list = backups.findChildFiles (juce::File::findFiles, false, "project *.xml");
    CHECK (list.size() >= 2);
    CHECK (list.size() <= studio::StudioEngine::maxProjectBackups);

    // project.xml roto (a medias): se abre la última copia buena y queda para guardar
    rig.folder.getChildFile ("project.xml").replaceWithText ("<AMTPROJECT version=\"1\" tempo=");
    const auto result = rig.studio.openProject (rig.folder);
    CHECK (rig.studio.hasProject());
    CHECK (result.contains ("project.xml"));
    CHECK (rig.studio.isDirty());
    REQUIRE (rig.studio.saveProject().isEmpty());
    CHECK (juce::XmlDocument::parse (rig.folder.getChildFile ("project.xml")) != nullptr);
}

TEST_CASE ("Estudio: el autoguardado recupera los cambios que no se guardaron")
{
    Rig rig (0.5f);
    REQUIRE (rig.ok);
    REQUIRE (rig.studio.saveProject().isEmpty());
    CHECK (rig.studio.autosave().isEmpty());                 // sin cambios no escribe nada
    CHECK (! rig.folder.getChildFile ("project.autosave.xml").exists());

    rig.studio.setTempo (133.0);                              // cambio sin guardar
    juce::Thread::sleep (1100);
    REQUIRE (rig.studio.autosave().isEmpty());
    CHECK (rig.studio.hasAutosave());

    // «Se cierra el programa» sin guardar y se vuelve a abrir
    REQUIRE (rig.studio.openProject (rig.folder).isEmpty());
    CHECK (std::abs (rig.studio.getTempo() - 133.0) > 0.5);
    CHECK (rig.studio.hasAutosave());
    REQUIRE (rig.studio.restoreAutosave().isEmpty());
    CHECK (std::abs (rig.studio.getTempo() - 133.0) < 1e-6);
    CHECK (rig.studio.isDirty());
    REQUIRE (rig.studio.saveProject().isEmpty());
    CHECK (! rig.studio.hasAutosave());                       // guardar lo deja sin autoguardado
}

TEST_CASE ("Estudio: exportar a 16 bits con tramado, 32 bits y a otra frecuencia")
{
    Rig rig (0.5f);
    REQUIRE (rig.ok && rig.track >= 0);
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();

    struct Case { int bits; double rate; };
    for (const auto c : { Case { 16, 0.0 }, Case { 32, 0.0 }, Case { 24, 44100.0 }, Case { 16, 44100.0 } })
    {
        const auto file = rig.folder.getChildFile ("mezcla-" + juce::String (c.bits) + "-" + juce::String (c.rate, 0) + ".wav");
        studio::StudioEngine::ExportOptions options;
        options.bitDepth = c.bits;
        options.outputRate = c.rate;
        REQUIRE (rig.studio.exportMix (file, {}, options, nullptr).isEmpty());
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (file));
        REQUIRE (r != nullptr);
        CHECK (static_cast<int> (r->bitsPerSample) == c.bits);
        CHECK (r->usesFloatingPointData == (c.bits == 32));
        const double expectedRate = c.rate > 0.0 ? c.rate : rate;
        CHECK (std::abs (r->sampleRate - expectedRate) < 0.5);
        // 4 s de seno (más la cola) a la frecuencia del archivo, con su nivel
        CHECK (r->lengthInSamples >= static_cast<juce::int64> (3.99 * expectedRate));
        juce::AudioBuffer<float> b (2, static_cast<int> (r->lengthInSamples));
        r->read (&b, 0, b.getNumSamples(), 0, true, true);
        CHECK (std::abs (b.getMagnitude (0, static_cast<int> (expectedRate), static_cast<int> (expectedRate)) - 0.5f) < 0.01f);
    }
}

TEST_CASE ("Estudio: el metrónomo puede ir solo por las salidas 3-4")
{
    Rig rig (0.5f);
    REQUIRE (rig.ok);
    rig.studio.getControls (rig.track).mute.store (true);
    rig.studio.setClickEnabled (true);
    rig.studio.setClickVolume (1.0f);

    auto runFour = [&rig] (int blocks)
    {
        std::array<std::vector<float>, 4> out;
        std::vector<float> a (block), b (block), c (block), d (block);
        float* outputs[4] = { a.data(), b.data(), c.data(), d.data() };
        for (int i = 0; i < blocks; ++i)
        {
            for (auto* o : outputs)
                std::fill (o, o + block, 0.0f);
            rig.studio.beginBlock();
            const studio::StudioEngine::LiveSources live {};
            rig.studio.process (nullptr, 0, live, outputs, 4, block);
            for (size_t ch = 0; ch < 4; ++ch)
                out[ch].insert (out[ch].end(), outputs[ch], outputs[ch] + block);
        }
        std::array<float, 4> peaks {};
        for (size_t ch = 0; ch < 4; ++ch)
            for (const float v : out[ch])
                peaks[ch] = std::max (peaks[ch], std::abs (v));
        return peaks;
    };

    rig.studio.setClickOutputPair (1);
    rig.studio.locate (0);
    rig.studio.play();
    auto p = runFour (200);
    rig.studio.stop();
    CHECK (p[0] < 1.0e-6f && p[1] < 1.0e-6f);
    CHECK (p[2] > 0.05f && p[3] > 0.05f);

    // Con solo dos salidas, la elección se ignora y suena por la 1-2
    rig.studio.locate (0);
    rig.studio.play();
    std::vector<float> l (block), r (block);
    float* two[2] = { l.data(), r.data() };
    float peak = 0.0f;
    for (int i = 0; i < 200; ++i)
    {
        std::fill (l.begin(), l.end(), 0.0f);
        std::fill (r.begin(), r.end(), 0.0f);
        rig.studio.beginBlock();
        const studio::StudioEngine::LiveSources live {};
        rig.studio.process (nullptr, 0, live, two, 2, block);
        for (const float v : l)
            peak = std::max (peak, std::abs (v));
    }
    CHECK (peak > 0.05f);
}

// =====================================================================================
// Sidechain: una pista baja con la señal de otra
// =====================================================================================
namespace
{
    fx::ChainSlot* addSidechain (studio::StudioEngine& studio, int track, int sourceId)
    {
        auto slot = fx::createBuiltinSlot (juce::String ("sidechain"));
        if (slot == nullptr)
            return nullptr;
        auto& effect = slot->getEffect();
        effect.setParam (effect.paramIndex ("threshold"), -40.0f);
        effect.setParam (effect.paramIndex ("ratio"), 20.0f);
        effect.setParam (effect.paramIndex ("range"), 20.0f);
        slot->setKeyTrack (sourceId);
        auto* raw = slot.get();
        auto& chain = studio.getChain (track);
        chain.insert (chain.size(), std::move (slot));
        return raw;
    }
}

TEST_CASE ("Sidechain: sigue a otra pista aunque esté después y en silencio")
{
    Rig rig (0.5f);
    REQUIRE (rig.ok && rig.track >= 0);
    const int key = rig.addSine (60.0, 4.0, 0.5f);      // después de la que baja: hay que procesarla antes
    REQUIRE (key > rig.track);
    rig.studio.getControls (key).mute.store (true);
    auto* slot = addSidechain (rig.studio, rig.track, fx::ChainSlot::noKeyTrack);
    REQUIRE (slot != nullptr);

    rig.studio.play();
    rig.run (100);
    CHECK (std::abs (rig.peak (50 * block) - 0.5f) < 0.01f);          // sin elegir pista no actúa

    slot->setKeyTrack (rig.studio.getTrack (key).id);
    rig.run (200);
    CHECK (std::abs (rig.peak (250 * block) - 0.05f) < 0.005f);       // -20 dB (el tope)

    rig.studio.removeTrack (key);                                      // sin la que manda, vuelve
    rig.run (300);
    CHECK (std::abs (rig.peak (550 * block) - 0.5f) < 0.02f);
}

TEST_CASE ("Sidechain: detecta los círculos y, si llegan en un proyecto, no se cuelga")
{
    Rig rig (0.5f);
    REQUIRE (rig.ok && rig.track >= 0);
    const int b = rig.addSine (60.0, 4.0, 0.5f);
    const int c = rig.addSine (80.0, 4.0, 0.5f);
    REQUIRE (b > 0 && c > b);
    auto& s = rig.studio;
    const auto id = [&s] (int t) { return s.getTrack (t).id; };
    addSidechain (s, b, id (rig.track));
    addSidechain (s, c, id (b));
    CHECK (s.sidechainWouldLoop (rig.track, id (b)));
    CHECK (s.sidechainWouldLoop (rig.track, id (c)));
    CHECK (s.sidechainWouldLoop (b, id (b)));
    CHECK (! s.sidechainWouldLoop (c, id (rig.track)));
    addSidechain (s, rig.track, id (c));                               // forzado
    s.play();
    rig.run (100);
    CHECK (std::isfinite (rig.peak (0)));
    CHECK (rig.peak (50 * block) > 0.0f);
}

TEST_CASE ("Sidechain: se guarda, se reabre con la misma pista y un preset no la lleva")
{
    Rig rig (0.5f);
    REQUIRE (rig.ok && rig.track >= 0);
    const int key = rig.addSine (60.0, 4.0, 0.5f);
    REQUIRE (key > rig.track);
    rig.studio.setTrackName (key, "Bombo");
    addSidechain (rig.studio, rig.track, rig.studio.getTrack (key).id);
    const auto preset = rig.studio.getChain (rig.track).savePreset();
    REQUIRE (preset->getChildByName ("PEDAL") != nullptr);
    CHECK (! preset->getChildByName ("PEDAL")->hasAttribute ("keyTrack"));

    rig.studio.moveTrack (key, 0);
    const int count = rig.studio.getNumTracks(), follower = rig.track + 1;     // la que manda pasa delante
    CHECK (rig.studio.saveProject().isEmpty());
    const auto error = rig.studio.openProject (rig.folder);
    CHECK (error.isEmpty());
    REQUIRE (rig.studio.getNumTracks() == count);
    CHECK (rig.studio.getTrack (0).name == "Bombo");
    auto* slot = rig.studio.getChain (follower).getSlot (0);
    REQUIRE (slot != nullptr);
    CHECK (slot->getKeyTrack() == rig.studio.getTrack (0).id);
}

TEST_CASE ("Sidechain: la mezcla y las pistas por separado exportan lo mismo que suena")
{
    Rig rig (0.5f);
    REQUIRE (rig.ok && rig.track >= 0);
    const int key = rig.addSine (60.0, 4.0, 0.5f);
    REQUIRE (key > rig.track);
    rig.studio.getControls (key).mute.store (true);                     // solo manda: no se oye ni se exporta
    addSidechain (rig.studio, rig.track, rig.studio.getTrack (key).id);

    const auto levelOf = [&rig] (const juce::File& file)
    {
        std::unique_ptr<juce::AudioFormatReader> reader (rig.studio.getFormatManager().createReaderFor (file));
        if (reader == nullptr)
            return -1.0f;
        juce::AudioBuffer<float> b (2, static_cast<int> (rate));
        reader->read (&b, 0, b.getNumSamples(), static_cast<juce::int64> (rate * 2.0), true, true);
        return b.getMagnitude (0, b.getNumSamples());
    };

    const auto mix = rig.folder.getChildFile ("mezcla.wav");
    CHECK (rig.studio.exportMix (mix, {}).isEmpty());
    CHECK (std::abs (levelOf (mix) - 0.05f) < 0.005f);

    juce::Array<juce::File> stems;
    CHECK (rig.studio.exportStems (rig.folder.getChildFile ("Pistas"), {}, false, &stems).isEmpty());
    REQUIRE (stems.size() == 1);
    CHECK (std::abs (levelOf (stems[0]) - 0.05f) < 0.005f);
}

// =====================================================================================
// Nada se pierde ni se desplaza: retardos al exportar, plugins y archivos que faltan
// =====================================================================================
namespace
{
    /** WAV mono de un segundo con un impulso en la muestra 0 y otro en 'second'. */
    juce::File writeImpulses (const juce::File& file, int second, float amplitude)
    {
        juce::AudioBuffer<float> b (1, static_cast<int> (rate));
        b.clear();
        b.setSample (0, 0, amplitude);
        b.setSample (0, second, amplitude);
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (file);
        auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions{}.withSampleRate (rate)
                                                        .withNumChannels (1).withBitsPerSample (24));
        if (writer != nullptr)
            writer->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        return file;
    }

    juce::AudioBuffer<float> readAll (studio::StudioEngine& studio, const juce::File& file)
    {
        juce::AudioBuffer<float> b;
        std::unique_ptr<juce::AudioFormatReader> reader (studio.getFormatManager().createReaderFor (file));
        if (reader != nullptr)
        {
            b.setSize (2, static_cast<int> (reader->lengthInSamples));
            reader->read (&b, 0, b.getNumSamples(), 0, true, true);
        }
        return b;
    }

    /** Plugin que no existe, tal como queda guardado en un proyecto. */
    std::unique_ptr<juce::XmlElement> chainWithPlugin()
    {
        return juce::parseXML ("<CHAIN><PEDAL type=\"eq\"/><PLUGIN id=\"VST3-fantasma\" name=\"Fantasma\" bypass=\"1\" state=\"3.abc\"/><PEDAL type=\"reverb\"/></CHAIN>");
    }
}

TEST_CASE ("Exportar: los pedales con retardo no mueven la mezcla ni se comen el principio")
{
    Rig rig (0.0f);
    REQUIRE (rig.ok);
    const auto file = writeImpulses (rig.folder.getChildFile ("golpes.wav"), 24000, 0.5f);
    const int t = rig.studio.addTrack ("golpes", studio::TrackSource::none, 0, false);
    REQUIRE (rig.studio.importAudio (t, file, 0).isEmpty());
    rig.studio.setPanLaw (studio::PanLaw::balance);
    rig.studio.getControls (t).volume.store (1.0f);
    rig.studio.getChain (t).insert (0, fx::createBuiltinSlot (juce::String ("limiter")));       // retardo en la pista
    rig.studio.getMasterChain().insert (0, fx::createBuiltinSlot (juce::String ("limiter")));   // y en el máster
    REQUIRE (rig.studio.getChain (t).latencySamples() > 0);

    const auto mix = rig.folder.getChildFile ("mezcla.wav");
    CHECK (rig.studio.exportMix (mix, {}).isEmpty());
    const auto m = readAll (rig.studio, mix);
    REQUIRE (m.getNumSamples() > 24010);
    CHECK (std::abs (m.getSample (0, 0)) > 0.4f);             // el golpe del principio está
    CHECK (std::abs (m.getSample (0, 24000)) > 0.4f);         // y el segundo, en su muestra

    for (const bool throughMaster : { false, true })
    {
        juce::Array<juce::File> stems;
        CHECK (rig.studio.exportStems (rig.folder.getChildFile (throughMaster ? "pistas con master" : "pistas sin master"), {}, throughMaster, &stems).isEmpty());
        REQUIRE (! stems.isEmpty());
        const auto s = readAll (rig.studio, stems.getLast());
        REQUIRE (s.getNumSamples() > 24010);
        CHECK (std::abs (s.getSample (0, 0)) > 0.4f);
        CHECK (std::abs (s.getSample (0, 24000)) > 0.4f);
    }
}

TEST_CASE ("Proyecto: un plugin que no carga (o aún no ha cargado) no se pierde al guardar")
{
    for (const bool answers : { true, false })     // el cargador dice que no, o todavía no ha contestado
    {
        Rig rig (0.5f);
        REQUIRE (rig.ok && rig.track >= 0);
        rig.studio.setPluginLoader ([answers] (const juce::String&, double, int, auto callback)
        {
            if (answers)
                callback (nullptr, "no instalado");
        });
        rig.studio.loadChainPreset (rig.track, *chainWithPlugin());
        rig.studio.loadMasterPreset (*chainWithPlugin());
        CHECK (rig.studio.saveProject().isEmpty());
        const auto saved = juce::parseXML (rig.folder.getChildFile ("project.xml"));
        REQUIRE (saved != nullptr);
        const auto* track = saved->getChildByAttribute ("name", "seno");
        REQUIRE (track != nullptr);
        for (const auto* parent : { track, static_cast<const juce::XmlElement*> (saved->getChildByName ("MASTER")) })
        {
            const auto* chain = parent->getChildByName ("CHAIN");
            REQUIRE (chain != nullptr && chain->getNumChildElements() == 3);
            const auto* plugin = chain->getChildElement (1);            // en su sitio, entre los otros dos
            CHECK (plugin->hasTagName ("PLUGIN"));
            CHECK (plugin->getStringAttribute ("state") == "3.abc");
            CHECK (plugin->getBoolAttribute ("bypass"));
        }
    }
}

TEST_CASE ("Proyecto: una toma cuyo archivo falta no se borra del proyecto al guardar")
{
    Rig rig (0.5f);
    REQUIRE (rig.ok && rig.track >= 0);
    CHECK (rig.studio.saveProject().isEmpty());
    const auto audio = rig.studio.getClip (rig.studio.getTrack (rig.track).clips[0].clipId)->file;
    const auto away = rig.folder.getChildFile ("fuera.wav");
    REQUIRE (audio.moveFileTo (away));
    CHECK (rig.studio.openProject (rig.folder).isNotEmpty());          // avisa
    CHECK (rig.studio.getTrack (rig.track).clips.empty());
    rig.studio.setTrackName (rig.track, "otro nombre");
    CHECK (rig.studio.saveProject().isEmpty());
    REQUIRE (away.moveFileTo (audio));
    CHECK (rig.studio.openProject (rig.folder).isEmpty());
    CHECK (rig.studio.getTrack (rig.track).clips.size() == 1);
}

TEST_CASE ("Proyecto: las pistas conservan su identificador al reabrir (las tomas recuperadas van a la suya)")
{
    Rig rig (0.5f);
    REQUIRE (rig.ok && rig.track >= 1);
    rig.studio.removeTrack (0);
    const int id = rig.studio.getTrack (0).id;
    CHECK (rig.studio.saveProject().isEmpty());
    CHECK (rig.studio.openProject (rig.folder).isEmpty());
    CHECK (rig.studio.getTrack (0).id == id);
    const int added = rig.studio.addTrack ("nueva", studio::TrackSource::none, 0, false);
    for (int i = 0; i < added; ++i)
        CHECK (rig.studio.getTrack (i).id != rig.studio.getTrack (added).id);
}

TEST_CASE ("Grabar: mover el cursor mientras se graba no descoloca la toma")
{
    Rig rig (0.5f);
    REQUIRE (rig.ok);
    const int t = rig.studio.addTrack ("entrada", studio::TrackSource::input, 0, false);
    rig.studio.getControls (t).armed.store (true);
    REQUIRE (rig.studio.record().isEmpty());
    rig.run (20);
    const auto before = rig.studio.getPosition();
    rig.studio.locate (0);
    rig.run (1);
    CHECK (rig.studio.getPosition() == before + block);
    rig.studio.stop();
    rig.studio.completeRecording (true);
}

// =====================================================================================
// Grabar un tramo o por tomas
// =====================================================================================
namespace
{
    /** Graba 'blocks' bloques con una entrada que lleva la cuenta de las muestras (valor = muestra / 2^20). */
    void recordCounting (Rig& rig, int blocks)
    {
        std::vector<float> in (block), l (block), r (block);
        const float* inputs[1] = { in.data() };
        float* outputs[2] = { l.data(), r.data() };
        std::int64_t t = 0;
        for (int b = 0; b < blocks; ++b)
        {
            for (auto& v : in)
                v = static_cast<float> (t++) / 1048576.0f;
            std::fill (l.begin(), l.end(), 0.0f);
            std::fill (r.begin(), r.end(), 0.0f);
            rig.studio.beginBlock();
            const studio::StudioEngine::LiveSources live {};
            rig.studio.process (inputs, 1, live, outputs, 2, block);
            rig.out.insert (rig.out.end(), l.begin(), l.end());
        }
        rig.studio.stop();
        rig.studio.completeRecording (true);
    }

    /** Muestra de la cuenta que suena en la posición 'at' del proyecto, según una toma. */
    std::int64_t countAt (const studio::StudioEngine& studio, const studio::TrackClip& c, std::int64_t at)
    {
        const auto clip = studio.getClip (c.clipId);
        return std::llround (static_cast<double> (clip->memory->getSample (0, static_cast<int> (c.offset + at - c.start))) * 1048576.0);
    }

    constexpr std::int64_t latency = 500;      // entrada 300 + salida 200

    int armedInput (Rig& rig)
    {
        rig.studio.prepare (rate, block, 300, 200);
        const int t = rig.studio.addTrack ("entrada", studio::TrackSource::input, 0, false);
        rig.studio.getControls (t).armed.store (true);
        rig.studio.getControls (t).monitor.store (false);
        return t;
    }
}

TEST_CASE ("Grabar solo un tramo: queda justo el tramo, en su sitio, y lo de fuera sigue sonando")
{
    Rig rig (0.0f);
    REQUIRE (rig.ok);
    const int t = armedInput (rig);
    // Lo que había en la pista: un tono de 1 s
    const int sineTrack = rig.addSine (100.0, 1.0, 0.5f);
    REQUIRE (rig.studio.moveClipToTrack (sineTrack, 0, t, 0));
    rig.studio.getControls (t).volume.store (1.0f);

    rig.studio.setRecordMode (studio::RecordMode::punch);
    CHECK (rig.studio.record().isNotEmpty());                  // sin tramo marcado, avisa
    constexpr std::int64_t from = 12000, to = 24000;
    rig.studio.setLoopRange (from, to);
    rig.studio.locate (0);
    REQUIRE (rig.studio.record().isEmpty());
    rig.out.clear();
    recordCounting (rig, 160);

    const auto& clips = rig.studio.getTrack (t).clips;
    REQUIRE (clips.size() == 2);
    const auto& take = clips.back();
    CHECK (take.start == from);
    CHECK (take.end() == to);
    CHECK (countAt (rig.studio, take, from) == from + latency);
    CHECK (countAt (rig.studio, take, to - 1) == to - 1 + latency);
    CHECK (take.offset > 0);                                    // queda margen grabado por delante
    // Mientras se grababa: antes y después del tramo se oye lo que había; dentro, no
    const auto loudest = [&rig] (std::int64_t a, std::int64_t b)
    {
        float m = 0.0f;
        for (auto i = a; i < b; ++i)
            m = std::max (m, std::abs (rig.out[static_cast<size_t> (i)]));
        return m;
    };
    CHECK (loudest (6000, 11000) > 0.4f);
    CHECK (loudest (13000, 23000) < 0.001f);
    CHECK (loudest (26000, 40000) > 0.4f);
    CHECK (rig.studio.undo());
    CHECK (rig.studio.getTrack (t).clips.size() == 1);
}

TEST_CASE ("Grabar por tomas: cada vuelta es una toma alineada y suena la última entera")
{
    Rig rig (0.0f);
    REQUIRE (rig.ok);
    const int t = armedInput (rig);
    constexpr std::int64_t from = 10000, to = 20000, length = to - from;
    rig.studio.setLoopRange (from, to);
    rig.studio.setRecordMode (studio::RecordMode::loopTakes);
    rig.studio.locate (0);                                      // fuera del tramo: empieza en él
    REQUIRE (rig.studio.record().isEmpty());
    recordCounting (rig, 137);                                  // 35072 muestras: 3 vueltas y media

    const auto& clips = rig.studio.getTrack (t).clips;
    REQUIRE (clips.size() == 4);
    const auto& partial = clips[0];
    CHECK (partial.start == from);
    CHECK (partial.length == 137 * block - latency - 3 * length);
    CHECK (countAt (rig.studio, partial, from) == 3 * length + latency);
    for (int k = 0; k < 3; ++k)
    {
        const auto& c = clips[static_cast<size_t> (k + 1)];
        CHECK (c.start == from);
        CHECK (c.length == length);
        CHECK (countAt (rig.studio, c, from) == k * length + latency);
        CHECK (countAt (rig.studio, c, to - 1) == (k + 1) * length - 1 + latency);
        CHECK (c.clipId == partial.clipId);                     // un solo archivo
    }

    // Se guarda y se reabre igual
    CHECK (rig.studio.openProject (rig.folder).isEmpty());
    CHECK (rig.studio.getRecordMode() == studio::RecordMode::loopTakes);
    REQUIRE (rig.studio.getTrack (t).clips.size() == 4);
    CHECK (rig.studio.getTrack (t).clips.back().offset == 2 * length + latency);
}

TEST_CASE ("Grabar por tomas en una pista MIDI: las notas de cada vuelta van a su toma")
{
    Rig rig (0.0f);
    REQUIRE (rig.ok);
    const int t = rig.studio.addTrack ("teclas", studio::TrackSource::midi, 0, false);
    REQUIRE (t >= 0);
    rig.studio.getControls (t).armed.store (true);
    constexpr std::int64_t length = 40 * block;
    rig.studio.setLoopRange (0, length);
    rig.studio.setRecordMode (studio::RecordMode::loopTakes);
    REQUIRE (rig.studio.record().isEmpty());
    std::vector<float> l (block), r (block);
    float* outputs[2] = { l.data(), r.data() };
    for (int b = 0; b < 100; ++b)
    {
        juce::MidiBuffer midi;
        const int inPass = b % 40, pass = b / 40;
        if (inPass == 10)
            midi.addEvent (juce::MidiMessage::noteOn (1, 60 + pass, 0.8f), 0);
        if (inPass == 14)
            midi.addEvent (juce::MidiMessage::noteOff (1, 60 + pass), 0);
        rig.studio.beginBlock();
        studio::StudioEngine::LiveSources live;
        live.midi = &midi;
        rig.studio.process (nullptr, 0, live, outputs, 2, block);
    }
    rig.studio.stop();
    rig.studio.completeRecording (true);
    const auto& clips = rig.studio.getTrack (t).clips;
    REQUIRE (clips.size() == 3);
    const int expected[] = { 62, 60, 61 };                      // la vuelta a medias, debajo
    for (size_t k = 0; k < 3; ++k)
    {
        const auto clip = rig.studio.getClip (clips[k].clipId);
        REQUIRE (clip->midi != nullptr && clip->midi->notes.size() == 1);
        CHECK (clip->midi->notes[0].pitch == expected[k]);
        CHECK (std::abs (clip->midi->notes[0].start - 10.0 * block / rate) < 1.0e-6);
        CHECK (clips[k].start == 0);
    }
}

TEST_CASE ("Marcadores: se ordenan, se deshacen, siguen al tiempo y se guardan")
{
    Rig rig (0.5f);
    REQUIRE (rig.ok);
    auto& s = rig.studio;
    s.addMarker (96000, "Estribillo");
    s.addMarker (0);
    s.addMarker (48000, "Estrofa");
    REQUIRE (s.getMarkers().size() == 3);
    CHECK (s.getMarkers()[0].name == "1");
    CHECK (s.getMarkers()[1].name == "Estrofa");
    CHECK (s.markerAfter (0) == 48000);
    CHECK (s.markerBefore (48000) == 0);
    CHECK (s.markerAfter (96000) == -1);
    s.addMarker (48100, "Verso");                   // casi en el mismo sitio: cambia el nombre
    CHECK (s.getMarkers().size() == 3);
    CHECK (s.getMarkers()[1].name == "Verso");
    CHECK (s.undo());
    CHECK (s.getMarkers()[1].name == "Estrofa");
    CHECK (s.insertTime (24000, 1000));
    CHECK (s.getMarkers()[1].position == 49000);
    CHECK (s.removeTime (40000, 50000));
    REQUIRE (s.getMarkers().size() == 2);
    CHECK (s.getMarkers()[1].position == 87000);
    CHECK (s.saveProject().isEmpty());
    CHECK (s.openProject (rig.folder).isEmpty());
    REQUIRE (s.getMarkers().size() == 2);
    CHECK (s.getMarkers()[1].position == 87000);
    CHECK (s.getMarkers()[1].name == "Estribillo");
}

TEST_CASE ("Escucha: mono, atenuación y correlación, sin tocar los medidores")
{
    Rig rig (0.5f);
    REQUIRE (rig.ok && rig.track >= 0);
    auto slot = fx::createBuiltinSlot (juce::String ("utility"));
    REQUIRE (slot != nullptr);
    auto& effect = slot->getEffect();
    effect.setParam (effect.paramIndex ("invertRight"), 1.0f);       // lados en contrafase
    rig.studio.getChain (rig.track).insert (0, std::move (slot));
    rig.studio.play();
    rig.run (200);
    CHECK (rig.studio.getCorrelation() < -0.95f);
    CHECK (rig.peak (150 * block) > 0.45f);
    rig.studio.setMonitorMono (true);
    rig.run (20);
    CHECK (rig.peak (210 * block) < 0.001f);                          // se cancela al sumar
    rig.studio.consumeMasterPeak (0);
    rig.run (20);
    CHECK (rig.studio.consumeMasterPeak (0) > 0.45f);
    rig.studio.setMonitorMono (false);
    rig.studio.setMonitorDim (true);
    rig.run (40);
    CHECK (std::abs (rig.peak (270 * block) - 0.05f) < 0.005f);
    CHECK (rig.maxStep (10 * block) < naturalStep (0.5f) * 1.6f);
}

// =====================================================================================
// Plugins
// =====================================================================================
namespace
{
    /** Plugin mínimo: multiplica por 'gain' (NaN incluido) y guarda ese número como estado. */
    class FakePlugin final : public juce::AudioPluginInstance
    {
    public:
        FakePlugin() : juce::AudioPluginInstance (BusesProperties().withInput ("In", juce::AudioChannelSet::stereo())
                                                                   .withOutput ("Out", juce::AudioChannelSet::stereo())) {}
        float gain = 1.0f;
        void fillInPluginDescription (juce::PluginDescription& d) const override { d.name = "Falso"; }
        const juce::String getName() const override { return "Falso"; }
        void prepareToPlay (double, int) override {}
        void releaseResources() override {}
        using juce::AudioPluginInstance::processBlock;
        void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer&) override { b.applyGain (gain); }
        double getTailLengthSeconds() const override { return 0.0; }
        bool acceptsMidi() const override { return false; }
        bool producesMidi() const override { return false; }
        juce::AudioProcessorEditor* createEditor() override { return nullptr; }
        bool hasEditor() const override { return false; }
        int getNumPrograms() override { return 1; }
        int getCurrentProgram() override { return 0; }
        void setCurrentProgram (int) override {}
        const juce::String getProgramName (int) override { return {}; }
        void changeProgramName (int, const juce::String&) override {}
        void getStateInformation (juce::MemoryBlock& m) override { m.replaceAll (&gain, sizeof (gain)); }
        void setStateInformation (const void* d, int size) override { if (size == static_cast<int> (sizeof (gain))) std::memcpy (&gain, d, sizeof (gain)); }
    };
}

TEST_CASE ("Plugins: al cargar ocupan su sitio con su estado")
{
    FakePlugin original;
    original.gain = 0.25f;
    juce::MemoryBlock state;
    original.getStateInformation (state);
    juce::XmlElement chainXml ("CHAIN");
    chainXml.createNewChildElement ("PEDAL")->setAttribute ("type", "eq");
    auto* px = chainXml.createNewChildElement ("PLUGIN");
    px->setAttribute ("id", "falso");
    px->setAttribute ("name", "Falso");
    px->setAttribute ("state", state.toBase64Encoding());
    chainXml.createNewChildElement ("PEDAL")->setAttribute ("type", "reverb");

    fx::EffectChain chain;
    chain.prepare (rate, block);
    const auto pending = chain.restoreBuiltins (chainXml);
    REQUIRE (pending.size() == 1);
    REQUIRE (chain.size() == 3);
    CHECK (dynamic_cast<fx::MissingPluginSlot*> (chain.getSlot (1)) != nullptr);
    CHECK (chain.resolvePlugin (pending[0].token, std::make_unique<fx::PluginSlot> (std::make_unique<FakePlugin>(), "falso")));
    REQUIRE (chain.size() == 3);
    auto* slot = dynamic_cast<fx::PluginSlot*> (chain.getSlot (1));
    REQUIRE (slot != nullptr);
    CHECK (std::abs (dynamic_cast<FakePlugin&> (slot->getPlugin()).gain - 0.25f) < 1.0e-6f);
    CHECK (! chain.resolvePlugin (pending[0].token, std::make_unique<fx::PluginSlot> (std::make_unique<FakePlugin>(), "falso")));
}

TEST_CASE ("Plugins: uno que devuelve NaN no deja mudo lo que va detrás")
{
    fx::EffectChain chain;
    chain.prepare (rate, block);
    auto plugin = std::make_unique<FakePlugin>();
    auto* fake = plugin.get();
    chain.insert (0, std::make_unique<fx::PluginSlot> (std::move (plugin), "falso"));
    chain.insert (1, fx::createBuiltinSlot (juce::String ("reverb")));
    std::vector<float> l (block, 0.2f), r (block, 0.2f);
    fake->gain = std::numeric_limits<float>::quiet_NaN();
    chain.process (l.data(), r.data(), block);
    for (const float v : l)
        CHECK (std::isfinite (v));
    fake->gain = 1.0f;
    std::fill (l.begin(), l.end(), 0.2f);
    std::fill (r.begin(), r.end(), 0.2f);
    chain.process (l.data(), r.data(), block);
    CHECK (std::isfinite (l.back()) && std::abs (l.back()) > 0.05f);
}
