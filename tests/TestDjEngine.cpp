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
    std::unique_ptr<dj::DjEngine> engineWithTone (double seconds = 30.0)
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
    e->setPadFx (0, dj::DjEngine::FxType::echo, true, 1.0, 0.2);          // sin rejilla, un pulso son 500 ms
    o = run (*e, 2, 10);
    const double echoOn = rms (o[0], 4096, 5120);
    CHECK (echoOn > dry * 0.9 && echoOn < dry * 3.5);

    // Al quitar la cantidad y parar el plato, la cola sigue un rato y luego se apaga
    e->setPadFx (0, dj::DjEngine::FxType::echo, false, 1.0, 0.2);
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
    e->setFxAssign (0, 0, true);
    e->setFxUnit (0, dj::DjEngine::FxType::flanger, true, 0.0, 1.0);
    o = run (*e, 2, 20);
    CHECK_NEAR (rms (o[0], 5000, 9000), dry, 0.02);         // cantidad 0 = señal intacta
    for (int t = 0; t < dsp::DjBeatFx::numTypes; ++t)
    {
        const auto type = static_cast<dj::DjEngine::FxType> (t);
        e->player (0).seek (0.5);
        e->setFxUnit (0, type, true, 1.0, 0.5);
        o = run (*e, 2, 60);
        CHECK (allFinite (o[0]));
        // Todos se notan, y al apagarlos la canción vuelve a sonar intacta (los de cola, cuando acaba la cola)
        if (type != dj::DjEngine::FxType::none)
        {
            const double wet = rms (o[0], 8192, o[0].size());
            double diff = 0.0;
            for (size_t i = 8192; i < o[0].size(); ++i)
                diff = std::max (diff, std::abs (static_cast<double> (std::abs (o[0][i])) - 0.5));
            CHECK (std::abs (wet - dry) > 0.003 || diff > 0.01);
        }
        e->setFxUnit (0, type, false, 1.0, 0.5);
        run (*e, 2, 1500);
        e->player (0).seek (0.5);
        o = run (*e, 2, 60);
        CHECK_NEAR (rms (o[0], 8192, 20000), dry, 0.01);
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
        e->setPadFx (0, dj::DjEngine::FxType::echo, true, 0.85, 0.474);
        run (*e, 2, 60);
        e->setPerformanceGain (0, 0.0);
        e->setPadFx (0, dj::DjEngine::FxType::echo, false, 0.85, 0.474);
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

namespace
{
    /** Pulsos cada 'interval' segundos desde 'first'. */
    std::vector<double> beatsEvery (double interval, double first, double seconds)
    {
        std::vector<double> b;
        for (double t = first; t < seconds; t += interval)
            b.push_back (t);
        return b;
    }

    double phaseError (dj::DjEngine& e, int a, int b)
    {
        const double d = e.getBeat (a) - e.getBeat (b);
        return d - std::round (d);
    }
}

TEST_CASE ("DjEngine: cuatro platos y el lado del crossfader de cada uno")
{
    dj::DjEngine e;
    e.prepare (sr, blockSize);
    e.setLimiter (false);
    for (int i = 0; i < dj::DjEngine::numDecks; ++i)
        e.player (i).setTrack (makeTone (5.0, 440.0, 0.1f));
    const double one = 0.1 / std::sqrt (2.0);
    auto level = [&]
    {
        const auto o = run (e, 2, 20);
        return rms (o[0], 4096, o[0].size());
    };
    e.player (2).play();                                 // C, a la izquierda
    e.setCrossfader (-1.0);
    CHECK_NEAR (level(), one, 0.003);
    e.setCrossfader (1.0);
    CHECK_NEAR (level(), 0.0, 0.0005);
    e.setSide (2, dj::DjEngine::Side::thru);             // directo: el crossfader no le afecta
    CHECK_NEAR (level(), one, 0.003);
    e.setSide (2, dj::DjEngine::Side::right);
    CHECK_NEAR (level(), one, 0.003);
    e.setCrossfader (-1.0);
    CHECK_NEAR (level(), 0.0, 0.0005);
}

TEST_CASE ("DjEngine: SYNC iguala el tempo, corrige la fase y la mantiene")
{
    dj::DjEngine e;
    e.prepare (sr, blockSize);
    e.player (0).setTrack (makeTone (60.0, 440.0, 0.2f));
    e.player (1).setTrack (makeTone (60.0, 330.0, 0.2f));
    e.setGrid (0, beatsEvery (0.5, 0.1, 60.0), 120.0);                    // 120 BPM
    e.setGrid (1, beatsEvery (60.0 / 125.0, 0.23, 60.0), 125.0);         // 125 BPM, desplazada
    e.setSyncMaster (0);
    e.player (0).seek (4.0);
    e.player (1).seek (6.0);
    e.player (0).play();
    e.player (1).play();
    run (e, 2, 40);
    const double loose = std::abs (phaseError (e, 0, 1));
    e.setSync (1, true);
    run (e, 2, 1200);                                                    // unos 13 s
    CHECK (loose > 0.05);
    CHECK_NEAR (e.getEffectiveTempo (1), 120.0 / 125.0, 0.002);
    CHECK (std::abs (phaseError (e, 0, 1)) < 0.025);                     // menos de 12 ms
    run (e, 2, 1200);
    CHECK (std::abs (phaseError (e, 0, 1)) < 0.025);
    // Si el maestro cambia de tempo, el otro le sigue
    e.setTempo (0, 1.05, true);
    run (e, 2, 600);
    CHECK_NEAR (e.getEffectiveTempo (1), 1.05 * 120.0 / 125.0, 0.004);
    CHECK (std::abs (phaseError (e, 0, 1)) < 0.03);
    // Al soltar SYNC vuelve a mandar el mando del plato
    e.setTempo (1, 1.0, true);
    e.setSync (1, false);
    run (e, 2, 4);
    CHECK_NEAR (e.getEffectiveTempo (1), 1.0, 1e-9);
}

TEST_CASE ("DjEngine: SYNC con un tema a la mitad de pulsos usa la relación más cercana")
{
    dj::DjEngine e;
    e.prepare (sr, blockSize);
    e.player (0).setTrack (makeTone (40.0, 440.0, 0.2f));
    e.player (1).setTrack (makeTone (40.0, 330.0, 0.2f));
    e.setGrid (0, beatsEvery (60.0 / 174.0, 0.0, 40.0), 174.0);
    e.setGrid (1, beatsEvery (60.0 / 88.0, 0.1, 40.0), 88.0);
    e.setSyncMaster (0);
    e.setSync (1, true);
    e.player (0).play();
    e.player (1).play();
    run (e, 2, 1500);
    CHECK_NEAR (e.getEffectiveTempo (1), 87.0 / 88.0, 0.002);
    const double d = e.getBeat (0) - 2.0 * e.getBeat (1);               // dos pulsos del maestro por cada uno
    CHECK (std::abs (d - 2.0 * std::round (d / 2.0)) < 0.05);
}

TEST_CASE ("Deslizamiento: tras un bucle o una marcha atrás vuelve a donde estaría")
{
    auto e = engineWithTone();
    auto& p = e->player (0);
    p.seek (2.0);
    p.play();
    run (*e, 2, 40);
    const double start = p.getPosition();
    p.slipBegin();
    p.setLoop (start, start + 0.25, true);
    run (*e, 2, 94);                                                      // un segundo
    CHECK (p.isSlipping());
    CHECK (p.getPosition() < start + 0.3);
    p.slipReturn();
    run (*e, 2, 10);
    CHECK (! p.isSlipping());
    CHECK_NEAR (p.getPosition(), start + 104.0 * blockSize / sr, 0.02);

    const double before = p.getPosition();
    p.slipBegin();
    p.vinylRamp (-1.0, -1.0, 0.0);
    run (*e, 2, 47);
    CHECK (p.getPosition() < before);
    p.slipReturn();
    run (*e, 2, 10);
    CHECK (! p.isVinyl());
    CHECK_NEAR (p.getPosition(), before + 57.0 * blockSize / sr, 0.02);
}

TEST_CASE ("Pistas: quitar una deja las demás, y con todas suena el archivo tal cual")
{
    // La canción es la suma de dos tonos; la pista 0 es uno y la 1 el otro
    for (const double tempo : { 1.0, 1.06 })
    {
        dj::DjEngine e;
        e.prepare (sr, blockSize);
        e.setLimiter (false);
        e.setCrossfader (-1.0);
        const int n = static_cast<int> (sr * 10.0);
        auto t = std::make_unique<practice::Track>();
        t->sampleRate = sr;
        t->audio.setSize (2, n);
        auto stems = std::make_unique<practice::StemSet>();
        stems->samples[0].resize (static_cast<size_t> (2 * n));
        stems->samples[1].resize (static_cast<size_t> (2 * n));
        for (int i = 0; i < n; ++i)
        {
            const double a = 0.2 * std::sin (2.0 * std::numbers::pi * 200.0 * i / sr), b = 0.3 * std::sin (2.0 * std::numbers::pi * 3000.0 * i / sr);
            for (int c = 0; c < 2; ++c)
            {
                t->audio.setSample (c, i, static_cast<float> (a + b));
                stems->samples[0][static_cast<size_t> (2 * i + c)] = static_cast<std::int16_t> (std::lround (a * 32768.0));
                stems->samples[1][static_cast<size_t> (2 * i + c)] = static_cast<std::int16_t> (std::lround (b * 32768.0));
            }
        }
        e.player (0).setTrack (std::move (t));
        e.setTempo (0, tempo, true);
        e.player (0).setStems (std::move (stems));
        e.player (0).play();
        auto o = run (e, 2, 60);
        CHECK_NEAR (rms (o[0], 15000, 30000), std::sqrt (0.5 * (0.04 + 0.09)), 0.015);
        e.player (0).setStemGain (1, 0.0f);
        run (e, 2, 40);                                                   // rampa y lo que ya estaba en el estirador
        o = run (e, 2, 60);
        CHECK_NEAR (rms (o[0], 0, o[0].size()), 0.2 / std::sqrt (2.0), 0.01);
        e.player (0).setStemGain (0, 0.0f);
        run (e, 2, 40);
        o = run (e, 2, 40);
        CHECK (rms (o[0], 0, o[0].size()) < 0.003);
        e.player (0).setStemGain (0, 1.0f);
        e.player (0).setStemGain (1, 1.0f);
        run (e, 2, 40);
        o = run (e, 2, 60);
        CHECK_NEAR (rms (o[0], 0, o[0].size()), std::sqrt (0.5 * (0.04 + 0.09)), 0.015);
    }
}

TEST_CASE ("Muestras: una vez, en bucle y mientras se aprieta")
{
    dj::DjEngine e;
    e.prepare (sr, blockSize);
    e.setLimiter (false);
    auto& s = e.getSampler();
    s.setSample (0, makeTone (0.2, 440.0, 0.5f));
    s.trigger (0);
    auto o = run (e, 2, 10);
    CHECK (s.isPlaying (0));
    CHECK_NEAR (rms (o[0], 1000, 5000), 0.5 / std::sqrt (2.0), 0.03);
    run (e, 2, 20);
    CHECK (! s.isPlaying (0));                                            // se acabó sola
    s.setMode (0, dj::DjSampler::Mode::loop);
    s.trigger (0);
    run (e, 2, 60);
    CHECK (s.isPlaying (0));
    s.stop (0);
    o = run (e, 2, 5);
    CHECK (! s.isPlaying (0));
    CHECK (rms (o[0], 2 * blockSize, o[0].size()) < 1e-6);
    // Vaciar un hueco que suena no deja nada
    s.trigger (0);
    run (e, 2, 2);
    s.setSample (0, nullptr);
    o = run (e, 2, 4);
    CHECK (rms (o[0], 0, o[0].size()) < 1e-6);
}

TEST_CASE ("Micrófono: sale por el máster, baja la música al hablar y no va a la cabina")
{
    dj::DjEngine e;
    e.prepare (sr, blockSize);
    e.setLimiter (false);
    e.setBooth (true, 0.0);
    e.setMicInput (0);
    e.setTalkover (20.0);
    e.player (0).setTrack (makeTone (20.0, 440.0, 0.4f));
    e.setSide (0, dj::DjEngine::Side::thru);
    e.player (0).play();
    std::vector<float> voice (blockSize), quiet (blockSize, 0.0f);
    for (int i = 0; i < blockSize; ++i)
        voice[static_cast<size_t> (i)] = 0.3f * static_cast<float> (std::sin (2.0 * std::numbers::pi * 937.5 * i / sr));      // ciclo entero por bloque
    std::vector<std::vector<float>> buf (6, std::vector<float> (blockSize));
    auto block = [&] (const std::vector<float>& in)
    {
        float* ptr[6];
        for (size_t c = 0; c < 6; ++c)
        {
            std::fill (buf[c].begin(), buf[c].end(), 0.0f);
            ptr[c] = buf[c].data();
        }
        const float* ins[1] = { in.data() };
        e.process (ptr, 6, blockSize, ins, 1);
    };
    for (int i = 0; i < 60; ++i) block (quiet);
    CHECK_NEAR (rms (buf[0], 0, blockSize), 0.4 / std::sqrt (2.0), 0.03);
    CHECK_NEAR (rms (buf[4], 0, blockSize), 0.4 / std::sqrt (2.0), 0.03);
    for (int i = 0; i < 60; ++i) block (voice);
    CHECK_NEAR (rms (buf[4], 0, blockSize), 0.04 / std::sqrt (2.0), 0.01);        // cabina: solo la música, 20 dB más baja
    CHECK (rms (buf[0], 0, blockSize) > 0.3 / std::sqrt (2.0) * 0.9);             // máster: música y voz
    CHECK (e.consumeMicPeak() > 0.25f);
    for (int i = 0; i < 400; ++i) block (quiet);
    CHECK_NEAR (rms (buf[0], 0, blockSize), 0.4 / std::sqrt (2.0), 0.03);         // y vuelve
}

TEST_CASE ("Preescucha de la lista: solo por los auriculares")
{
    dj::DjEngine e;
    e.prepare (sr, blockSize);
    e.setLimiter (false);
    e.setCueMix (0.0);
    e.previewPlayer().setTrack (makeTone (5.0, 440.0, 0.4f));
    e.previewPlayer().play();
    const auto o = run (e, 4, 40);
    CHECK (rms (o[0], 0, o[0].size()) < 1e-6);
    CHECK (rms (o[2], 8000, o[2].size()) > 0.2);
}

TEST_CASE ("Mando de color: en el centro no toca nada y a los lados sí, sin desbocarse")
{
    auto e = engineWithTone();
    e->player (0).play();
    auto o = run (*e, 2, 40);
    const double dry = rms (o[0], 20000, 20480);
    for (int t = 0; t < dsp::DjColorFx::numTypes; ++t)
    {
        e->setColorType (static_cast<dj::DjEngine::ColorType> (t));
        e->setFilter (0, 0.0);
        e->player (0).seek (0.5);
        run (*e, 2, 300);
        o = run (*e, 2, 40);
        CHECK_NEAR (rms (o[0], 0, o[0].size()), dry, 0.01);
        for (const double side : { -1.0, 1.0 })
        {
            e->setFilter (0, side);
            o = run (*e, 2, 200);
            CHECK (allFinite (o[0]));
            CHECK (std::abs (rms (o[0], 40000, o[0].size()) - dry) > 0.003);
        }
    }
}
