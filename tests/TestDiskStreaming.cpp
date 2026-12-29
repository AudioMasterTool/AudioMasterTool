// Tomas largas leídas del disco y proyectos con muchas pistas.
#include "TestFramework.h"
#include "fx/EffectChain.h"
#include "studio/ClipCache.h"
#include "studio/StudioEngine.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <memory>
#include <thread>
#include <vector>

using namespace amt;

namespace
{
    constexpr double rate = 48000.0;
    constexpr int block = 512;

    /** Ruido repetible: cualquier muestra fuera de su sitio se nota. */
    float noiseAt (std::int64_t i)
    {
        auto x = static_cast<std::uint32_t> (i) * 2654435761u;
        x ^= x >> 15;
        x *= 2246822519u;
        x ^= x >> 13;
        return static_cast<float> (x % 20001u) / 10000.0f - 1.0f;
    }

    juce::AudioBuffer<float> noise (int channels, int samples, float level = 0.4f)
    {
        juce::AudioBuffer<float> b (channels, samples);
        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < samples; ++i)
                b.setSample (c, i, level * noiseAt (i + 7919 * c));
        return b;
    }

    struct Rig
    {
        juce::File folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("amt-pruebas-disco").getNonexistentSibling();
        studio::StudioEngine st;
        explicit Rig (bool fromDisk = true)
        {
            folder.createDirectory();
            studio::ClipCache::setFolder (folder.getChildFile ("cache"));
            st.setStreamFromDisk (fromDisk);
            st.prepare (rate, block, 0, 0);
            CHECK (st.newProject (folder.getChildFile ("Proyecto")).isEmpty());
            while (st.getNumTracks() > 0)
                st.removeTrack (0);
            st.setClickEnabled (false);
            st.setPanLaw (studio::PanLaw::balance);
        }
        ~Rig()
        {
            st.closeProject();
            studio::ClipCache::setFolder ({});
            CHECK (folder.deleteRecursively());
        }
        juce::File wav (const char* name, const juce::AudioBuffer<float>& b, double sr = rate)
        {
            const auto f = folder.getChildFile (name);
            CHECK (studio::writeWav (f, b, sr, true).isEmpty());
            return f;
        }
        int add (const juce::File& file, std::int64_t at = 0)
        {
            const int t = st.addTrack ("pista", studio::TrackSource::none, 0, false);
            CHECK (t >= 0);
            const auto error = st.importAudio (t, file, at);
            CHECK (error.isEmpty());
            st.getControls (t).volume.store (1.0f);
            return t;
        }
        std::shared_ptr<const studio::ClipData> data (int track) { return st.getClip (st.getTrack (track).clips.back().clipId); }

        /** Reproduce 'blocks' bloques; espera al disco como lo haría el tiempo real. */
        std::vector<float> run (int blocks, bool wait = true)
        {
            std::vector<float> out, l (block), r (block);
            float* outputs[2] = { l.data(), r.data() };
            for (int b = 0; b < blocks; ++b)
            {
                if (wait && b % 8 == 0)
                    CHECK (st.waitForDisk (5000));
                std::fill (l.begin(), l.end(), 0.0f);
                std::fill (r.begin(), r.end(), 0.0f);
                st.beginBlock (block);
                st.process (nullptr, 0, {}, outputs, 2, block);
                out.insert (out.end(), l.begin(), l.end());
                out.insert (out.end(), r.begin(), r.end());
            }
            return out;
        }
        std::vector<float> mixdown()
        {
            const auto file = folder.getChildFile ("mezcla.wav");
            file.deleteFile();
            studio::StudioEngine::ExportOptions options;
            options.bitDepth = 32;
            CHECK (st.exportMix (file, {}, options, nullptr).isEmpty());
            juce::AudioFormatManager formats;
            formats.registerBasicFormats();
            const std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
            if (reader == nullptr)
                return {};
            juce::AudioBuffer<float> b (2, static_cast<int> (reader->lengthInSamples));
            reader->read (&b, 0, b.getNumSamples(), 0, true, true);
            std::vector<float> all (b.getReadPointer (0), b.getReadPointer (0) + b.getNumSamples());
            all.insert (all.end(), b.getReadPointer (1), b.getReadPointer (1) + b.getNumSamples());
            return all;
        }
    };

    /** La misma canción: una toma larga dos veces, recortada, con ganancia, fundidos y otra que la tapa. */
    void song (Rig& rig)
    {
        const auto file = rig.wav ("larga.wav", noise (2, static_cast<int> (40 * rate)));
        const int a = rig.add (file);
        auto edited = rig.st.getTrack (a).clips[0];
        edited.offset = 12345;
        edited.length = static_cast<std::int64_t> (30 * rate) + 77;
        edited.fadeIn = 50000;
        edited.fadeOut = 70001;
        edited.gainDb = -3.5f;
        rig.st.setClipEdit (a, 0, edited, "x");
        const int b = rig.add (rig.wav ("mono.wav", noise (1, static_cast<int> (35 * rate), 0.2f)), 100001);
        CHECK (rig.st.importAudio (b, file, static_cast<std::int64_t> (20 * rate)).isEmpty());
        rig.st.getControls (b).pan.store (-0.3f);
    }

    bool same (const std::vector<float>& a, const std::vector<float>& b, float tolerance = 0.0f)
    {
        if (a.size() != b.size() || a.empty())
            return false;
        for (size_t i = 0; i < a.size(); ++i)
            if (std::abs (a[i] - b[i]) > tolerance)
                return false;
        return true;
    }
}

TEST_CASE ("Disco: una toma larga no se carga en memoria y una corta sí")
{
    Rig rig;
    const int a = rig.add (rig.wav ("larga.wav", noise (2, static_cast<int> (40 * rate))));
    const int b = rig.add (rig.wav ("corta.wav", noise (2, static_cast<int> (5 * rate))));
    REQUIRE (rig.data (a)->stream != nullptr);
    CHECK (rig.data (a)->memory == nullptr);
    CHECK (rig.data (b)->stream == nullptr && rig.data (b)->memory != nullptr);
    CHECK (rig.data (a)->length() == static_cast<std::int64_t> (40 * rate) && rig.data (a)->numChannels() == 2);
    // El audio entero y un trozo, tal cual
    const auto all = rig.data (a)->samples();
    REQUIRE (all != nullptr);
    juce::AudioBuffer<float> part;
    CHECK (rig.data (a)->read (part, 700000, 1000));
    CHECK (juce::exactlyEqual (part.getSample (1, 10), all->getSample (1, 700010)) && juce::exactlyEqual (part.getSample (1, 10), 0.4f * noiseAt (700010 + 7919)));
    CHECK (! rig.data (a)->read (part, static_cast<std::int64_t> (40 * rate) - 10, 11));
    CHECK (rig.data (a)->peakMax.size() == rig.data (a)->peakMin.size() && rig.data (a)->peakMax.size() == (40 * 48000 + 255) / 256);
}

TEST_CASE ("Disco: exportar y reproducir dan las mismas muestras que en memoria")
{
    std::vector<float> mix[2], live[2], jumped[2], looped[2];
    for (const bool fromDisk : { false, true })
    {
        Rig rig (fromDisk);
        song (rig);
        CHECK ((rig.data (0)->stream != nullptr) == fromDisk);
        const auto k = static_cast<size_t> (fromDisk);
        rig.st.setRenderThreads (3);
        mix[k] = rig.mixdown();
        rig.st.locate (0);
        rig.run (2);
        rig.st.play();
        live[k] = rig.run (900);
        rig.st.locate (static_cast<std::int64_t> (25.3 * rate));     // saltar mientras suena
        jumped[k] = rig.run (300);
        rig.st.stop();
        rig.run (2);
        rig.st.setLoopRange (static_cast<std::int64_t> (21 * rate), static_cast<std::int64_t> (22.1 * rate));
        rig.st.setLoopEnabled (true);
        rig.st.locate (static_cast<std::int64_t> (21.5 * rate));
        rig.run (2);
        rig.st.play();
        looped[k] = rig.run (400);
        rig.st.stop();
        CHECK (rig.st.getDiskMisses() == 0);
    }
    CHECK (same (mix[0], mix[1]));
    CHECK (same (live[0], live[1], 1.0e-6f));
    CHECK (same (jumped[0], jumped[1], 1.0e-6f));
    CHECK (same (looped[0], looped[1], 1.0e-6f));
}

TEST_CASE ("Disco: si no llega a tiempo suena silencio, se avisa, y la memoria no crece con la canción")
{
    Rig rig;
    const int a = rig.add (rig.wav ("larga.wav", noise (2, static_cast<int> (120 * rate))));
    juce::ignoreUnused (a);
    CHECK (rig.st.takeDiskWarning().isEmpty());
    rig.st.play();
    rig.run (4);
    // Un bucle que se pone justo antes de su final: la vuelta cae donde no hay nada leído. Se repite por si el disco
    // llega a tiempo de casualidad
    std::vector<float> fast;
    for (int i = 0; i < 20 && rig.st.getDiskMisses() == 0; ++i)
    {
        rig.st.setLoopEnabled (false);
        rig.st.locate (static_cast<std::int64_t> (100 * rate));
        rig.run (4);
        rig.st.setLoopRange (static_cast<std::int64_t> ((10 + 4 * i) * rate), static_cast<std::int64_t> (100 * rate) + 6 * block);
        rig.st.setLoopEnabled (true);
        fast = rig.run (6, false);
    }
    rig.st.setLoopEnabled (false);
    CHECK (rig.st.getDiskMisses() > 0);
    CHECK (rig.st.takeDiskWarning().isNotEmpty());
    CHECK (rig.st.takeDiskWarning().isEmpty());
    for (const auto v : fast)
        CHECK (std::isfinite (v));
    rig.st.stop();
    rig.run (2);
    for (int i = 0; i < 100 && rig.st.getDiskBufferBytes() > 4 * 1024 * 1024; ++i)
        std::this_thread::sleep_for (std::chrono::milliseconds (100));
    CHECK (rig.st.getDiskBufferBytes() > 0 && rig.st.getDiskBufferBytes() <= 4 * 1024 * 1024);
}

TEST_CASE ("Disco: el archivo se puede borrar al quitar la toma, y si falta, la exportación lo dice")
{
    Rig rig;
    const int a = rig.add (rig.wav ("larga.wav", noise (2, static_cast<int> (40 * rate))));
    CHECK (rig.st.waitForDisk (5000));
    const auto file = rig.data (a)->file;
    CHECK (file.existsAsFile());
    const auto away = file.getSiblingFile ("fuera.wav");
    rig.st.deleteClip (a, 0);                       // fuera de la canción: cerrado
    CHECK (file.moveFileTo (away));
    CHECK (rig.st.undo());                          // vuelve la toma, sin su archivo
    const auto out = rig.folder.getChildFile ("mezcla.wav");
    const auto error = rig.st.exportMix (out, {}, {}, nullptr);
    CHECK (error.contains (file.getFileName()));
    CHECK (! out.existsAsFile());
    juce::Array<juce::File> stems;
    CHECK (rig.st.exportStems (rig.folder.getChildFile ("pistas"), {}, false, &stems).contains (file.getFileName()) && stems.isEmpty());
    CHECK (rig.data (a)->samples() == nullptr);
    CHECK (rig.st.reverseClip (a, 0).isNotEmpty());
    // Y cuando vuelve, suena
    CHECK (away.moveFileTo (file));
    CHECK (rig.st.exportMix (out, {}, {}, nullptr).isEmpty());
}

TEST_CASE ("Disco: editar una toma larga (normalizar, dar la vuelta, buscar silencios)")
{
    Rig rig;
    auto audio = noise (2, static_cast<int> (40 * rate), 0.25f);
    audio.clear (static_cast<int> (10 * rate), static_cast<int> (5 * rate));
    audio.setSample (1, static_cast<int> (33 * rate), 0.5f);
    const int a = rig.add (rig.wav ("larga.wav", audio));
    CHECK (rig.st.normalizeClip (a, 0, -1.0f));
    CHECK (std::abs (rig.st.getTrack (a).clips[0].gainDb - (-1.0f + 6.0206f)) < 0.01f);
    const auto sounds = studio::StudioEngine::findSounds (*rig.data (a), rig.st.getTrack (a).clips[0], {});
    CHECK (sounds.size() == 2);
    CHECK (rig.st.reverseClip (a, 0).isEmpty());
    REQUIRE (rig.data (a)->stream != nullptr);      // el resultado también se queda en el disco
    juce::AudioBuffer<float> part;
    CHECK (rig.data (a)->read (part, 0, 4));
    CHECK (juce::exactlyEqual (part.getSample (0, 0), audio.getSample (0, audio.getNumSamples() - 1)));
    CHECK (rig.data (a)->peakMax.size() == (40 * 48000 + 255) / 256);
}

TEST_CASE ("Disco: un archivo a otra frecuencia se convierte igual que en memoria, y su copia se reutiliza")
{
    Rig rig;
    const auto file = rig.wav ("a441.wav", noise (2, static_cast<int> (33 * 44100)), 44100.0);
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    juce::String error;
    const auto whole = studio::openClip (formats, file, rate, false, error);
    const auto streamed = studio::openClip (formats, file, rate, true, error);
    REQUIRE (whole != nullptr && streamed != nullptr && whole->memory != nullptr && streamed->stream != nullptr);
    CHECK (whole->length() == streamed->length());
    const auto back = streamed->samples();
    REQUIRE (back != nullptr);
    bool equal = true;
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < back->getNumSamples(); ++i)
            equal = equal && juce::exactlyEqual (back->getSample (c, i), whole->memory->getSample (c, i));
    CHECK (equal);
    CHECK (whole->peakMin == streamed->peakMin && whole->peakMax == streamed->peakMax);

    // Otra vez: la copia y el dibujo ya están
    const auto cache = studio::ClipCache::folder();
    CHECK (cache.getNumberOfChildFiles (juce::File::findFiles) == 2);
    const auto again = studio::openClip (formats, file, rate, true, error);
    REQUIRE (again != nullptr);
    CHECK (again->peakMax == whole->peakMax && cache.getNumberOfChildFiles (juce::File::findFiles) == 2);
    // Un dibujo estropeado no se usa
    for (const auto& f : cache.findChildFiles (juce::File::findFiles, false, "*.picos"))
        CHECK (f.replaceWithText ("nada"));
    const auto repaired = studio::openClip (formats, file, rate, true, error);
    CHECK (repaired != nullptr && repaired->peakMax == whole->peakMax);
    // Si el archivo cambia, no vale lo de antes
    CHECK (studio::writeWav (file, noise (2, static_cast<int> (34 * 44100), 0.1f), 44100.0, true).isEmpty());
    const auto changed = studio::openClip (formats, file, rate, true, error);
    CHECK (changed != nullptr && changed->length() == static_cast<std::int64_t> (34 * rate));
    // Lo viejo se borra; lo reciente, no
    studio::ClipCache::clean (30);
    CHECK (cache.getNumberOfChildFiles (juce::File::findFiles) == 4);
    for (const auto& f : cache.findChildFiles (juce::File::findFiles, false))
        f.setLastModificationTime (juce::Time::getCurrentTime() - juce::RelativeTime::days (31));
    studio::ClipCache::clean (30);
    CHECK (cache.getNumberOfChildFiles (juce::File::findFiles) == 0);
}

TEST_CASE ("Disco: importar se puede cancelar a medias y no deja restos")
{
    Rig rig;
    const auto file = rig.wav ("larga.wav", noise (2, static_cast<int> (40 * rate)));
    const int t = rig.st.addTrack ("pista", studio::TrackSource::none, 0, false);
    const auto audio = rig.st.getProjectFolder().getChildFile ("Audio");
    studio::StudioEngine::AudioImport incoming;
    CHECK (rig.st.startAudioImport (t, file, incoming).isEmpty());
    int calls = 0;
    CHECK (studio::StudioEngine::convertAudioImport (incoming, [&calls] (double) { return ++calls < 3; }).isNotEmpty());
    CHECK (calls == 3 && incoming.clip == nullptr && audio.getNumberOfChildFiles (juce::File::findFiles) == 0);
    CHECK (rig.st.finishAudioImport (t, incoming, 0).isNotEmpty());
    // Si la pista ya no está al acabar, el archivo tampoco se queda
    CHECK (rig.st.startAudioImport (t, file, incoming).isEmpty());
    CHECK (studio::StudioEngine::convertAudioImport (incoming, {}).isEmpty());
    CHECK (audio.getNumberOfChildFiles (juce::File::findFiles) == 1);
    CHECK (rig.st.finishAudioImport (-1, incoming, 0).isNotEmpty());
    CHECK (audio.getNumberOfChildFiles (juce::File::findFiles) == 0);
}

TEST_CASE ("Disco: guardar, cerrar y volver a abrir")
{
    Rig rig;
    song (rig);
    const auto before = rig.mixdown();
    const auto project = rig.st.getProjectFolder();
    CHECK (rig.st.saveProject().isEmpty());
    rig.st.closeProject();
    CHECK (juce::XmlDocument::parse (project.getChildFile ("project.xml"))->getIntAttribute ("version") < 6);
    CHECK (rig.st.openProject (project).isEmpty());
    CHECK (rig.data (0)->stream != nullptr);
    CHECK (same (rig.mixdown(), before));
}

TEST_CASE ("Disco: tocar, saltar y editar a la vez desde varios hilos")
{
    Rig rig;
    song (rig);
    std::atomic<bool> stop { false };
    std::thread audio ([&]
    {
        std::vector<float> l (block), r (block);
        float* outputs[2] = { l.data(), r.data() };
        while (! stop.load())
        {
            std::fill (l.begin(), l.end(), 0.0f);
            std::fill (r.begin(), r.end(), 0.0f);
            rig.st.beginBlock (block);
            rig.st.process (nullptr, 0, {}, outputs, 2, block);
            std::this_thread::sleep_for (std::chrono::microseconds (300));
        }
    });
    rig.st.play();
    for (int i = 0; i < 60; ++i)
    {
        rig.st.locate (static_cast<std::int64_t> ((i * 7) % 33 * rate));
        if (i % 6 == 0)
            rig.st.deleteClip (1, 0);
        if (i % 6 == 3)
            CHECK (rig.st.undo());
        std::this_thread::sleep_for (std::chrono::milliseconds (70));
    }
    rig.st.stop();
    stop.store (true);
    audio.join();
    CHECK (rig.st.getNumTracks() == 2);
}

TEST_CASE ("Muchas pistas: 256 con buses, solos y sidechain por encima de la 32")
{
    Rig rig;
    const int length = 9000;
    std::vector<int> tracks;
    for (int t = 0; t < 250; ++t)
    {
        juce::AudioBuffer<float> b (1, length);
        for (int i = 0; i < length; ++i)
            b.setSample (0, i, 0.004f * noiseAt (i + 100003 * t));
        CHECK (rig.st.addRenderedClip ("p" + juce::String (t), b, 0).isEmpty());
        const int index = rig.st.getNumTracks() - 1;
        REQUIRE (index == t);
        rig.st.getControls (index).volume.store (1.0f);
        tracks.push_back (index);
    }
    const int low = rig.st.addBus ("bajo"), high = rig.st.addBus ("alto");
    REQUIRE (low == 250 && high == 251);
    for (const int bus : { low, high })
        rig.st.getControls (bus).volume.store (1.0f);
    const auto id = [&rig] (int t) { return rig.st.getTrack (t).id; };
    CHECK (rig.st.setTrackOutput (low, id (high)));
    CHECK (rig.st.setTrackOutput (40, id (low)));
    CHECK (rig.st.setTrackOutput (200, id (low)));
    CHECK (rig.st.setTrackOutput (249, id (high)));
    for (int t = 252; t < 256; ++t)
        CHECK (rig.st.addTrack ("más", studio::TrackSource::none, 0, false) == t);
    CHECK (rig.st.addTrack ("no cabe", studio::TrackSource::none, 0, false) == -1);
    CHECK (rig.st.getNumTracks() == studio::StudioEngine::maxTracks);

    const auto sumOf = [&] (const std::vector<int>& which, const std::vector<float>& mix)
    {
        float worst = 0.0f;
        for (int i = 0; i < length; ++i)
        {
            double sum = 0.0;
            for (const int t : which)
                sum += 0.004 * noiseAt (i + 100003 * t);
            worst = std::max (worst, std::abs (mix[static_cast<size_t> (i)] - rig.st.getMasterVolume() * static_cast<float> (sum)));
        }
        return worst;
    };
    rig.st.setRenderThreads (1);
    const auto all = rig.mixdown();
    REQUIRE (all.size() >= static_cast<size_t> (length));
    CHECK (sumOf (tracks, all) < 1.0e-5f);
    rig.st.setRenderThreads (4);
    CHECK (same (rig.mixdown(), all));
    // Solo en una pista normal, en el bus que va a otro bus y en una que pasa por los dos
    rig.st.getControls (130).solo.store (true);
    CHECK (sumOf ({ 130 }, rig.mixdown()) < 1.0e-6f);
    rig.st.getControls (low).solo.store (true);
    CHECK (sumOf ({ 40, 130, 200 }, rig.mixdown()) < 1.0e-6f);
    rig.st.getControls (low).solo.store (false);
    rig.st.getControls (130).solo.store (false);
    rig.st.getControls (200).solo.store (true);
    CHECK (sumOf ({ 200 }, rig.mixdown()) < 1.0e-6f);
    rig.st.getControls (200).solo.store (false);

    // Por separado: una por pista que sale al máster, y la suma es la mezcla
    juce::Array<juce::File> files;
    CHECK (rig.st.exportStems (rig.folder.getChildFile ("pistas"), {}, false, &files).isEmpty());
    CHECK (files.size() == 248);                    // 250 menos las tres de los buses, más el bus de arriba

    // Una de arriba manda en el sidechain de una de abajo: se calcula antes
    auto& chain = rig.st.getChain (3);
    chain.insert (chain.size(), fx::createBuiltinSlot ("sidechain"));
    auto* side = chain.getSlot (chain.size() - 1);
    side->setKeyTrack (id (240));
    rig.st.chainStructureChanged (3);
    const auto ducked = rig.mixdown();
    CHECK (ducked.size() >= static_cast<size_t> (length));
    rig.st.setRenderThreads (1);
    CHECK (same (rig.mixdown(), ducked));

    // Y se guarda y se abre entero
    const auto project = rig.st.getProjectFolder();
    CHECK (rig.st.saveProject().isEmpty());
    // Una versión anterior perdería las pistas de más: que no lo abra
    CHECK (juce::XmlDocument::parse (project.getChildFile ("project.xml"))->getIntAttribute ("version") == 6);
    rig.st.closeProject();
    CHECK (rig.st.openProject (project).isEmpty());
    CHECK (rig.st.getNumTracks() == 256);
    CHECK (same (rig.mixdown(), ducked));
}
