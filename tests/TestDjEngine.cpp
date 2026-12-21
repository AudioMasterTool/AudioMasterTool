// Pruebas del motor de la mesa de DJ: efectos, auriculares, grabación, modo vinilo (scratch,
// freno, rebobinado) y ganancia de actuación (eco de salida). Se compilan aparte (amt_dj_tests)
// porque necesitan JUCE y Signalsmith Stretch.
#include "TestFramework.h"
#include "dj/DjEngine.h"

#include <cmath>
#include <cstring>
#include <numbers>
#include <vector>

using namespace amt;

namespace
{
    constexpr double sr = 48000.0;
    constexpr int blockSize = 512;

    std::unique_ptr<practice::Track> makeTone (double seconds, double hz, float amp)
    {
        auto t = std::make_unique<practice::Track>();
        t->sampleRate = sr;
        const int n = static_cast<int> (sr * seconds);
        t->audio.setSize (2, n);
        for (int i = 0; i < n; ++i)
        {
            const auto v = amp * static_cast<float> (std::sin (2.0 * std::numbers::pi * hz * i / sr));
            t->audio.setSample (0, i, v);
            t->audio.setSample (1, i, v);
        }
        return t;
    }

    /** Procesa 'blocks' bloques y devuelve lo que sale por cada salida. */
    std::vector<std::vector<float>> run (dj::DjEngine& e, int numOut, int blocks)
    {
        std::vector<std::vector<float>> outs (static_cast<size_t> (numOut));
        std::vector<std::vector<float>> buf (static_cast<size_t> (numOut), std::vector<float> (blockSize));
        for (int b = 0; b < blocks; ++b)
        {
            std::vector<float*> ptr;
            for (auto& v : buf)
            {
                std::fill (v.begin(), v.end(), 0.0f);
                ptr.push_back (v.data());
            }
            e.process (ptr.data(), numOut, blockSize);
            for (size_t c = 0; c < outs.size(); ++c)
                outs[c].insert (outs[c].end(), buf[c].begin(), buf[c].end());
        }
        return outs;
    }

    double rms (const std::vector<float>& v, size_t from, size_t to)
    {
        to = std::min (to, v.size());
        double s = 0.0;
        for (size_t i = from; i < to; ++i)
            s += static_cast<double> (v[i]) * v[i];
        return std::sqrt (s / static_cast<double> (std::max<size_t> (1, to - from)));
    }

    bool allFinite (const std::vector<float>& v, float limit = 8.0f)
    {
        for (float x : v)
            if (! std::isfinite (x) || std::abs (x) > limit)
                return false;
        return true;
    }

    /** Motor con un tono de 440 Hz a 0,5 en el plato A, el crossfader en A y sin limitador. */
    std::unique_ptr<dj::DjEngine> engineWithTone (double seconds = 5.0)
    {
        auto e = std::make_unique<dj::DjEngine>();
        e->prepare (sr, blockSize);
        e->player (0).setTrack (makeTone (seconds, 440.0, 0.5f));
        e->setLimiter (false);
        e->setCrossfader (-1.0);
        return e;
    }
}

TEST_CASE ("DjEngine: el plato suena a su nivel y los efectos de envío dejan cola")
{
    auto e = engineWithTone();
    e->player (0).play();
    auto o = run (*e, 2, 40);
    const double dry = rms (o[0], 20000, 20480);
    CHECK_NEAR (dry, 0.5 / std::sqrt (2.0), 0.02);

    // Eco con cantidad 1: sube el nivel (seco + eco) sin doblar lo seco
    e->setFx (0, dj::DjEngine::FxType::echo);
    e->setFxTime (0, 100.0);
    e->setFxAmount (0, 1.0);
    o = run (*e, 2, 10);
    const double echoOn = rms (o[0], 4096, 5120);
    CHECK (echoOn > dry * 0.9 && echoOn < dry * 3.5);

    // Al quitar la cantidad y parar el plato, la cola sigue un rato y luego se apaga
    e->setFxAmount (0, 0.0);
    e->player (0).pause();
    o = run (*e, 2, 20);
    CHECK (rms (o[0], blockSize * 4, blockSize * 8) > 0.005);
    o = run (*e, 2, 300);
    CHECK (rms (o[0], o[0].size() - 4096, o[0].size()) < 0.002);
}

TEST_CASE ("DjEngine: efectos de inserción y valores sanos con todos los efectos a tope")
{
    auto e = engineWithTone();
    e->player (0).play();
    auto o = run (*e, 2, 40);
    const double dry = rms (o[0], 20000, 20480);
    e->setFx (0, dj::DjEngine::FxType::flanger);
    e->setFxAmount (0, 0.0);
    o = run (*e, 2, 20);
    CHECK_NEAR (rms (o[0], 5000, 9000), dry, 0.02);         // cantidad 0 = señal intacta
    for (int t = 0; t < dj::DjEngine::numFxTypes; ++t)
    {
        e->setFx (0, static_cast<dj::DjEngine::FxType> (t));
        e->setFxAmount (0, 1.0);
        o = run (*e, 2, 8);
        CHECK (allFinite (o[0]));
    }
}

TEST_CASE ("DjEngine: los auriculares van alineados con el máster (retardo del limitador)")
{
    dj::DjEngine e;
    e.prepare (sr, blockSize);
    auto t = std::make_unique<practice::Track>();
    t->sampleRate = sr;
    t->audio.setSize (2, static_cast<int> (sr * 2));
    t->audio.clear();
    t->audio.setSample (0, 24000, 0.5f);
    t->audio.setSample (1, 24000, 0.5f);
    e.player (0).setTrack (std::move (t));
    e.setCrossfader (-1.0);
    e.setCue (0, true);
    e.setCueMix (0.0);
    e.setLimiter (true);
    e.player (0).play();
    const auto o = run (e, 4, 100);
    auto peakAt = [] (const std::vector<float>& v)
    {
        size_t best = 0;
        for (size_t i = 0; i < v.size(); ++i)
            if (std::abs (v[i]) > std::abs (v[best]))
                best = i;
        return best;
    };
    CHECK (peakAt (o[0]) == peakAt (o[2]));
}

TEST_CASE ("DjEngine: la grabación tiene exactamente lo que sonó")
{
    dj::DjEngine e;
    e.prepare (sr, blockSize);
    e.player (0).setTrack (makeTone (3.0, 220.0, 0.3f));
    e.player (0).play();
    const auto file = juce::File::createTempFile (".wav");
    CHECK (e.startRecording (file).isEmpty());
    run (e, 2, 94);
    e.stopRecording();
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (file));
    CHECK (r != nullptr);
    if (r != nullptr)
        CHECK_NEAR (static_cast<double> (r->lengthInSamples), 94.0 * blockSize, 0.5);
    r.reset();
    file.deleteFile();
}

TEST_CASE ("Modo vinilo: el freno para el disco en el tiempo pedido")
{
    auto e = engineWithTone();
    auto& p = e->player (0);
    p.play();
    run (*e, 2, 20);
    const double before = p.getPosition();
    p.vinylRamp (1.0, 0.0, 0.5);
    run (*e, 2, static_cast<int> (0.3 * sr / blockSize));
    CHECK (! p.isVinylRampDone());
    run (*e, 2, static_cast<int> (0.3 * sr / blockSize));
    CHECK (p.isVinylRampDone());
    // De 1 a 0 en 0,5 s recorre unos 0,25 s de canción (más el suavizado de 8 ms)
    CHECK_NEAR (p.getPosition() - before, 0.25, 0.03);
    const double stopped = p.getPosition();
    const auto o = run (*e, 2, 10);
    CHECK_NEAR (p.getPosition(), stopped, 1e-6);
    CHECK (rms (o[0], 0, o[0].size()) < 1e-4);               // parado no suena
}

TEST_CASE ("Modo vinilo: rebobinar va hacia atrás y no pasa del principio")
{
    auto e = engineWithTone();
    auto& p = e->player (0);
    p.seek (2.0);
    p.play();
    run (*e, 2, 4);
    const double start = p.getPosition();
    p.vinylRamp (-4.0, 0.0, 1.0);
    run (*e, 2, static_cast<int> (1.2 * sr / blockSize));
    CHECK (p.isVinylRampDone());
    CHECK (p.getPosition() < start - 1.5);
    CHECK (p.getPosition() >= 0.0);
    p.vinylRamp (-8.0, -8.0, 2.0);                           // más allá del principio: se queda en 0
    const auto o = run (*e, 2, static_cast<int> (1.0 * sr / blockSize));
    CHECK_NEAR (p.getPosition(), 0.0, 1e-3);
    CHECK (allFinite (o[0]));
}

TEST_CASE ("Modo vinilo: el scratch sigue a la mano y al soltar sigue sonando")
{
    auto e = engineWithTone();
    auto& p = e->player (0);
    p.seek (1.0);
    p.play();
    run (*e, 2, 10);
    const double touched = p.getPosition();
    p.vinylFollow (touched);                                  // mano quieta: el disco se para
    run (*e, 2, 20);
    CHECK_NEAR (p.getPosition(), touched, 0.01);
    p.vinylFollow (touched + 0.5);                            // media vuelta adelante
    run (*e, 2, 30);
    CHECK_NEAR (p.getPosition(), touched + 0.5, 0.01);
    p.vinylFollow (touched - 0.3);                            // y atrás
    auto o = run (*e, 2, 30);
    CHECK_NEAR (p.getPosition(), touched - 0.3, 0.01);
    CHECK (allFinite (o[0]));

    // Al soltar, sigue sonando desde donde está el disco, a su velocidad
    const double released = p.getPosition();
    p.vinylEnd();
    CHECK (p.isPlaying());
    o = run (*e, 2, 40);
    CHECK_NEAR (p.getPosition() - released, 40.0 * blockSize / sr, 0.03);
    CHECK (rms (o[0], o[0].size() / 2, o[0].size()) > 0.3);
}

TEST_CASE ("Modo vinilo: parado, el disco sirve para buscar y no arranca al soltarlo")
{
    auto e = engineWithTone();
    auto& p = e->player (0);
    p.seek (1.0);
    run (*e, 2, 2);
    p.vinylFollow (2.0);
    run (*e, 2, 40);
    CHECK_NEAR (p.getPosition(), 2.0, 0.01);
    p.vinylEnd();
    CHECK (! p.isPlaying());
    run (*e, 2, 10);
    CHECK_NEAR (p.getPosition(), 2.0, 0.01);
}

TEST_CASE ("DjEngine: la ganancia de actuación corta el plato pero deja la cola del eco")
{
    {
        // Sin efecto: corta del todo (con una rampa de un bloque) y vuelve
        auto e = engineWithTone();
        e->player (0).play();
        run (*e, 2, 10);
        e->setPerformanceGain (0, 0.0);
        auto o = run (*e, 2, 12);
        CHECK (rms (o[0], 2 * blockSize, o[0].size()) < 1e-5);
        e->setPerformanceGain (0, 1.0);
        o = run (*e, 2, 12);
        CHECK_NEAR (rms (o[0], 2 * blockSize, o[0].size()), 0.5 / std::sqrt (2.0), 0.02);
    }
    {
        // Con eco: al cortar, la cola sigue (más fuerte al principio que al final) y se apaga
        auto e = engineWithTone();
        e->player (0).play();
        e->setFx (0, dj::DjEngine::FxType::echo);
        e->setFxTime (0, 237.0);
        e->setFxAmount (0, 0.85);
        run (*e, 2, 60);
        e->setPerformanceGain (0, 0.0);
        e->setFxAmount (0, 0.0);
        e->player (0).pause();
        const auto o = run (*e, 2, 500);
        const double early = rms (o[0], 0, 24000), late = rms (o[0], o[0].size() - 4096, o[0].size());
        CHECK (early > 0.01);
        CHECK (late < 0.002);
        CHECK (allFinite (o[0]));
    }
}

TEST_CASE ("DjEngine: grabando, si el dispositivo se para no se escribe más y se avisa una vez")
{
    dj::DjEngine e;
    e.prepare (sr, blockSize);
    e.player (0).setTrack (makeTone (3.0, 220.0, 0.3f));
    e.player (0).play();
    const auto file = juce::File::createTempFile (".wav");
    const auto marker = file.getSiblingFile (file.getFileName() + ".amtgrabando");
    CHECK (e.startRecording (file).isEmpty());
    CHECK (marker.existsAsFile());                 // marca de «grabando» mientras dura
    run (e, 2, 20);
    CHECK (! e.takeRecordingInterrupted());
    e.deviceStopped();
    e.prepare (sr, blockSize);                     // vuelve el dispositivo
    run (e, 2, 20);                                // ya no se graba
    CHECK (e.takeRecordingInterrupted());
    CHECK (! e.takeRecordingInterrupted());
    CHECK_NEAR (e.recordedSeconds() * sr, 20.0 * blockSize, 0.5);
    e.stopRecording();
    CHECK (! marker.exists());
    file.deleteFile();
}

TEST_CASE ("DjEngine: una sesión cortada se repara al volver a abrir la mesa")
{
    const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory)
                            .getChildFile ("amt-pruebas-dj").getNonexistentSibling();
    REQUIRE (folder.createDirectory());
    const auto wav = folder.getChildFile ("Sesion.wav");
    {
        dj::DjEngine e;
        e.prepare (sr, blockSize);
        e.player (0).setTrack (makeTone (3.0, 220.0, 0.3f));
        e.player (0).play();
        REQUIRE (e.startRecording (wav).isEmpty());
        run (e, 2, 40);
        e.stopRecording();
    }
    // Se simula el cierre inesperado: cabecera a cero y la marca de «grabando» sin borrar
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
        wav.replaceWithData (mb.getData(), mb.getSize());
    }
    const auto marker = wav.getSiblingFile (wav.getFileName() + ".amtgrabando");
    REQUIRE (marker.replaceWithText ("x"));
    wav.setLastModificationTime (juce::Time::getCurrentTime() - juce::RelativeTime::minutes (5));

    const auto names = dj::DjEngine::recoverInterruptedRecordings (folder);
    CHECK (names.size() == 1);
    CHECK (! marker.exists());
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (wav));
    REQUIRE (r != nullptr);
    CHECK_NEAR (static_cast<double> (r->lengthInSamples), 40.0 * blockSize, 0.5);
    r.reset();
    folder.deleteRecursively();
}
