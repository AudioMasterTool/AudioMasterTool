#include "TestFramework.h"
#include "dsp/TempoEstimator.h"
#include "dsp/Fft.h"
#include "score/MidiFile.h"
#include "transcription/Transcription.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>

using namespace amt;
using namespace amt::transcription;

namespace
{
    /** Mismo generador y mismas matrices que la referencia en Python (tests/transcripcion_referencia.md). */
    struct Lcg
    {
        std::uint32_t state = 12345;
        double next()
        {
            state = 1664525u * state + 1013904223u;
            return static_cast<double> (state >> 8) / 16777216.0;
        }
    };

    Activations syntheticActivations()
    {
        constexpr int T = 400;
        std::vector<double> frames (T * 88), onsets (T * 88), contours (T * 264);
        Lcg r;
        for (auto& v : frames) v = 0.25 * r.next();
        for (auto& v : onsets) v = 0.2 * r.next();
        for (auto& v : contours) v = 0.15 * r.next();
        struct N { int p, s, l; double lev; };
        const N notes[] { { 39, 20, 60, 0.8 }, { 43, 20, 60, 0.7 }, { 46, 50, 30, 0.6 }, { 20, 100, 120, 0.9 }, { 60, 150, 15, 0.85 },
                          { 39, 250, 40, 0.75 }, { 70, 300, 8, 0.9 }, { 87, 200, 30, 0.8 }, { 0, 360, 30, 0.8 } };
        for (const auto& n : notes)
        {
            for (int t = n.s; t < n.s + n.l; ++t)
            {
                frames[static_cast<size_t> (t * 88 + n.p)] = n.lev * (0.9 + 0.1 * r.next());
                const int c = 3 * n.p + 1 + (t % 7 == 0 ? 1 : 0) - (t % 11 == 0 ? 1 : 0);
                if (c >= 0 && c < 264)
                    contours[static_cast<size_t> (t * 264 + c)] = 0.9;
            }
            onsets[static_cast<size_t> (n.s * 88 + n.p)] = 0.95;
            if (n.s + 1 < T)
                onsets[static_cast<size_t> ((n.s + 1) * 88 + n.p)] = 0.6;
        }
        const N loose[] { { 30, 330, 50, 0.7 }, { 10, 5, 35, 0.5 } };
        for (const auto& n : loose)
            for (int t = n.s; t < n.s + n.l; ++t)
                frames[static_cast<size_t> (t * 88 + n.p)] = n.lev * (0.9 + 0.1 * r.next());
        Activations a;
        a.frames = T;
        for (double v : frames) a.note.push_back (static_cast<float> (v));
        for (double v : onsets) a.onset.push_back (static_cast<float> (v));
        for (double v : contours) a.contour.push_back (static_cast<float> (v));
        return a;
    }

    struct Expected { double start, end; int pitch; double amplitude; std::vector<int> bends; };

    const std::vector<Expected> golden0 = {
    { 4.158939682539683, 4.507239002267574, 21, 0.7633413076400757, { 1,1,1,0,2,1,1,1,1,1,1,2,1,1,0,1,1,1,2,1,1,1,1,1,1,1,1,1,1,1 } },
    { 3.820966439909297, 4.391139229024943, 51, 0.6658675670623779, { -2,1,-1,-1,-3,1,-2,-2,-1,1,-1,0,-1,-1,2,-2,1,0,-1,1,1,0,3,3,-5,0,-2,0,2,-2,1,0,-3,-1,2,1,0,-2,0,0,0,-1,-3,0,0,-2,-5,0,0,0 } },
    { 2.892168253968254, 3.3565673469387756, 60, 0.7140610814094543, { 1,1,2,0,1,1,1,1,1,2,1,1,1,1,0,1,2,1,1,1,1,1,1,2,1,0,1,1,1,1,2,1,1,1,1,1,0,2,1,1 } },
    { 2.311669387755102, 2.659968707482993, 108, 0.7594922780990601, { 1,1,1,2,1,1,1,1,1,0,2,1,1,1,1,1,1,2,1,1,0,1,1,1,2,1,1,1,1,1 } },
    { 1.7414965986394557, 1.9156462585034013, 81, 0.8092870712280273, { 1,1,1,1,1,1,1,1,1,1,1,2,1,1,1 } },
    { 1.1609977324263039, 2.5438689342403626, 41, 0.8540357947349548, { 1,1,1,1,1,2,1,1,1,1,0,1,2,1,1,1,1,1,1,2,1,0,1,1,1,1,2,1,1,1,1,1,0,2,1,1,1,1,1,1,2,1,1,0,1,1,1,2,1,1,1,1,1,1,1,1,1,1,1,1,1,2,1,1,1,0,1,1,2,1,1,1,1,1,1,2,0,1,1,1,1,1,2,1,1,1,1,0,1,2,1,1,1,1,1,1,2,1,0,1,1,1,1,2,1,1,1,1,1,0,2,1,1,1,1,1,1,2,1,1 } },
    { 0.5804988662131519, 0.9287981859410431, 67, 0.5684681534767151, { 1,1,1,1,1,0,2,1,1,1,1,1,1,2,1,1,0,1,1,1,2,1,1,1,1,1,1,1,1,1 } },
    { 0.23219954648526078, 0.9287981859410431, 64, 0.6660246253013611, { 1,2,0,1,1,1,1,1,2,1,1,1,1,0,1,2,1,1,1,1,1,1,2,1,0,1,1,1,1,2,1,1,1,1,1,0,2,1,1,1,1,1,1,2,1,1,0,1,1,1,2,1,1,1,1,1,1,1,1,1 } },
    { 0.23219954648526078, 0.9287981859410431, 60, 0.7638267874717712, { 1,2,0,1,1,1,1,1,2,1,1,1,1,0,1,2,1,1,1,1,1,1,2,1,0,1,1,1,1,2,1,1,1,1,1,0,2,1,1,1,1,1,1,2,1,1,0,1,1,1,2,1,1,1,1,1,1,1,1,1 } },
    { 0.058049886621315196, 0.4527891156462585, 31, 0.4753159284591675, { 0,0,2,0,0,0,-1,0,0,1,-2,1,0,-1,2,2,1,-2,1,0,-1,2,-1,0,-2,1,-1,-3,2,-3,-1,-3,0,0 } },
};
    const std::vector<Expected> golden1 = {
    { 2.892168253968254, 3.3565673469387756, 60, 0.7140610814094543, { 1,1,2,0,1,1,1,1,1,2,1,1,1,1,0,1,2,1,1,1,1,1,1,2,1,0,1,1,1,1,2,1,1,1,1,1,0,2,1,1 } },
    { 1.7414965986394557, 1.9156462585034013, 81, 0.8092870712280273, { 1,1,1,1,1,1,1,1,1,1,1,2,1,1,1 } },
    { 0.5804988662131519, 0.9287981859410431, 67, 0.5684681534767151, { 1,1,1,1,1,0,2,1,1,1,1,1,1,2,1,1,0,1,1,1,2,1,1,1,1,1,1,1,1,1 } },
    { 0.23219954648526078, 0.9287981859410431, 64, 0.6660246253013611, { 1,2,0,1,1,1,1,1,2,1,1,1,1,0,1,2,1,1,1,1,1,1,2,1,0,1,1,1,1,2,1,1,1,1,1,0,2,1,1,1,1,1,1,2,1,1,0,1,1,1,2,1,1,1,1,1,1,1,1,1 } },
    { 0.23219954648526078, 0.9287981859410431, 60, 0.7638267874717712, { 1,2,0,1,1,1,1,1,2,1,1,1,1,0,1,2,1,1,1,1,1,1,2,1,0,1,1,1,1,2,1,1,1,1,1,0,2,1,1,1,1,1,1,2,1,1,0,1,1,1,2,1,1,1,1,1,1,1,1,1 } },
};

    void compare (const std::vector<NoteEvent>& got, const std::vector<Expected>& want)
    {
        CHECK (got.size() == want.size());
        for (size_t i = 0; i < std::min (got.size(), want.size()); ++i)
        {
            CHECK_NEAR (got[i].start, want[i].start, 1e-9);
            CHECK_NEAR (got[i].end, want[i].end, 1e-9);
            CHECK (got[i].pitch == want[i].pitch);
            CHECK_NEAR (got[i].amplitude, want[i].amplitude, 2e-6);
            CHECK (got[i].bends == want[i].bends);
        }
    }

    NoteEvent note (double s, double e, int p, float a = 0.8f) { NoteEvent n; n.start = s; n.end = e; n.pitch = p; n.amplitude = a; return n; }
}

TEST_CASE ("Transcripcion: decodificacion igual que la referencia (con truco melodia e inicios inferidos)")
{
    const auto acts = syntheticActivations();
    compare (decodeNotes (acts, {}), golden0);
}

TEST_CASE ("Transcripcion: decodificacion igual que la referencia (rango 100-1000 Hz, sin extras)")
{
    const auto acts = syntheticActivations();
    DecodeOptions o;
    o.minFrequency = 100.0;
    o.maxFrequency = 1000.0;
    o.inferOnsets = false;
    o.melodiaTrick = false;
    compare (decodeNotes (acts, o), golden1);
}

TEST_CASE ("Transcripcion: ventanas, union de salidas y tiempos")
{
    CHECK (numWindows (0) == 1);
    CHECK (numWindows (hopSamples - overlapSamples / 2) == 1);
    CHECK (numWindows (hopSamples - overlapSamples / 2 + 1) == 2);
    CHECK (minNoteFrames (127.7) == 11);
    CHECK_NEAR (frameTime (0), 0.0, 1e-12);
    CHECK_NEAR (frameTime (171), 171.0 * 256 / 22050, 1e-12);
    CHECK (frameTime (172) < 172.0 * 256 / 22050);

    // La ventana 0 empieza con overlap/2 ceros; la 1 empieza hop muestras después
    std::vector<float> signal (100000);
    for (size_t i = 0; i < signal.size(); ++i) signal[i] = static_cast<float> (i % 1000) / 1000.0f;
    std::vector<float> w (windowSamples);
    fillWindow (signal.data(), static_cast<std::int64_t> (signal.size()), 0, w.data());
    CHECK (w[0] == 0.0f && w[overlapSamples / 2 - 1] == 0.0f && w[overlapSamples / 2 + 5] == signal[5]);
    fillWindow (signal.data(), static_cast<std::int64_t> (signal.size()), 1, w.data());
    CHECK (w[0] == signal[static_cast<size_t> (hopSamples - overlapSamples / 2)]);
    fillWindow (signal.data(), static_cast<std::int64_t> (signal.size()), 2, w.data());
    CHECK (w[windowSamples - 1] == 0.0f);   // más allá del final: ceros

    // Unión: se quitan 15 tramas por lado y se recorta a la duración real
    const std::int64_t length = 3 * hopSamples;
    Unwrapper u (length);
    for (int k = 0; k < 4; ++k)
    {
        std::vector<float> n (framesPerWindow * numPitches), o (framesPerWindow * numPitches), c (framesPerWindow * contourBins);
        for (int t = 0; t < framesPerWindow; ++t)
            n[static_cast<size_t> (t * numPitches)] = static_cast<float> (k * 1000 + t);
        u.add (n.data(), o.data(), c.data());
    }
    const auto acts = u.finish();
    CHECK (acts.frames == 3 * 142);
    CHECK (acts.note[0] == 15.0f);
    CHECK (acts.note[static_cast<size_t> (142 * numPitches)] == 1015.0f);
    CHECK (acts.contour.size() == static_cast<size_t> (3 * 142 * contourBins));
}

TEST_CASE ("Transcripcion: linea mas aguda (melodia)")
{
    std::vector<NoteEvent> n { note (0.0, 2.0, 48), note (0.5, 1.0, 72), note (1.5, 3.0, 76), note (2.5, 2.55, 40), note (3.5, 4.0, 60) };
    n[0].bends.assign (10, 1);
    const auto line = keepHighestLine (n, 0.1);
    CHECK (line.size() == 4);
    // El grave sigue sonando hasta que entra el agudo y no se repite al terminar este
    CHECK (line[0].pitch == 48 && std::abs (line[0].end - 0.5) < 1e-9 && line[0].bends.size() == 2);
    CHECK (line[1].pitch == 72 && std::abs (line[1].end - 1.0) < 1e-9);
    CHECK (line.size() == 4 && line[2].pitch == 76 && line[3].pitch == 60);
    // La de 60 empieza cuando ya no suena nada: se perdería si fuese más corta que el mínimo
    const auto line2 = keepHighestLine (n, 0.6);
    CHECK (line2.size() == 1 && line2[0].pitch == 76);
}

TEST_CASE ("Transcripcion: tonalidad (Krumhansl)")
{
    std::vector<NoteEvent> cMajor;
    double t = 0.0;
    for (int p : { 60, 62, 64, 65, 67, 69, 71, 72, 67, 64, 60, 67 })
    {
        cMajor.push_back (note (t, t + 0.5, p));
        t += 0.5;
    }
    auto k = estimateKey (cMajor);
    CHECK (k.tonic == 0 && ! k.minor && k.fifths == 0);
    CHECK (keyName (k) == "Do mayor");

    std::vector<NoteEvent> aMinor;
    t = 0.0;
    for (int p : { 57, 60, 64, 57, 59, 60, 62, 64, 65, 64, 62, 60, 59, 57, 64, 57, 56, 57 })
    {
        aMinor.push_back (note (t, t + (p == 57 ? 1.0 : 0.4), p));
        t += 0.5;
    }
    k = estimateKey (aMinor);
    CHECK (k.tonic == 9 && k.minor && k.fifths == 0);
    CHECK (keyName (k) == "La menor");

    // Transportado a Mi bemol mayor: 3 bemoles
    for (auto& n : cMajor) n.pitch += 3;
    k = estimateKey (cMajor);
    CHECK (k.tonic == 3 && ! k.minor && k.fifths == -3 && keyName (k) == "Mib mayor");
    CHECK (estimateKey ({}).confidence == 0.0);
}

TEST_CASE ("Transcripcion: a partitura con tempo, primer tiempo y manos del piano")
{
    // 100 BPM: negra = 0,6 s. Primer tiempo a 0,3 s; una anacrusa a 0,0 s (media negra antes)
    std::vector<NoteEvent> n { note (0.0, 0.3, 67), note (0.3, 0.9, 72), note (0.3, 1.5, 48), note (0.9, 1.5, 74), note (1.5, 2.7, 76) };
    ScoreOptions o;
    o.bpm = 100.0;
    o.firstBeat = 0.3;
    o.keyFifths = 0;
    const auto mapper = makeTickMapper (n, o);
    CHECK_NEAR (mapper.leadQuarters, 4.0, 1e-9);           // un compás de entrada
    CHECK (mapper.ticks (0.3) == 4 * 480);
    CHECK (mapper.ticks (0.9) == 5 * 480);
    CHECK (mapper.ticks (0.0) == 4 * 480 - 240);
    auto s = notesToScore (n, o);
    CHECK (s.parts.size() == 2);
    CHECK (s.parts[0].name == "Piano (mano derecha)" && s.parts[1].clef == score::Clef::bass);
    CHECK_NEAR (s.tempo, 100.0, 1e-9);
    const auto played = score::playNotes (s);
    int found = 0;
    for (const auto& p : played)
    {
        if (p.midi == 72) { CHECK (p.start == 4 * 480); ++found; }
        if (p.midi == 48) { CHECK (p.start == 4 * 480 && p.length == 2 * 480); ++found; }
        if (p.midi == 76) { CHECK (p.start == 6 * 480 && p.length == 2 * 480); ++found; }
        if (p.midi == 67) { CHECK (p.start == 4 * 480 - 240); ++found; }
    }
    CHECK (found == 4);

    // Bajo: se escribe una octava más alta de lo que suena
    o.instrument = Instrument::bass;
    o.firstBeat = 0.0;
    std::vector<NoteEvent> b { note (0.0, 0.6, 40), note (0.6, 1.2, 43) };
    s = notesToScore (b, o);
    CHECK (s.parts.size() == 1 && s.parts[0].transpose == -12);
    const auto pb = score::playNotes (s);
    CHECK (pb.size() == 2 && pb[0].midi == 40 && pb[1].midi == 43);
}

TEST_CASE ("Transcripcion: MIDI sin cuantizar con tempo e inflexiones")
{
    std::vector<NoteEvent> n { note (0.5, 1.0, 60, 0.5f), note (1.0, 1.5, 64, 1.0f), note (1.2, 1.4, 67, 0.0f) };
    n[0].bends = { 0, 3, 3 };   // un semitono arriba
    n[1].bends = { 1, 1 };      // se solapa con la de 67: sin inflexiones
    const auto bytes = writeNotesMidi (n, 120.0, 0, true);
    score::MidiImport midi;
    std::string error;
    CHECK (score::readMidiFile (bytes.data(), bytes.size(), midi, error));
    CHECK (midi.ppq == 480);
    CHECK (! midi.tempos.empty() && std::abs (midi.tempos.front().bpm - 120.0) < 0.01);
    size_t total = 0;
    for (const auto& t : midi.tracks) total += t.notes.size();
    CHECK (total == 3);
    if (! midi.tracks.empty() && midi.tracks.front().notes.size() == 3)
    {
        auto t = midi.tracks.front().notes;   // el lector las da en orden de final
        std::sort (t.begin(), t.end(), [] (const score::RawNote& a, const score::RawNote& b) { return a.start < b.start; });
        CHECK (t[0].start == 480 && t[0].length == 480 && t[0].midi == 60 && t[0].velocity == 64);
        CHECK (t[1].start == 960 && t[1].velocity == 127);
        CHECK (t[2].velocity == 1);   // amplitud 0: velocidad mínima, no un note-off
    }
    // Inflexión: 3 tercios = 4096 sobre el centro (8192) → 0x3000 = LSB 0x00, MSB 0x60
    bool bendFound = false;
    // (desde la pista: en la cabecera, 480 PPQ = 0x01E0)
    for (size_t i = 22; i + 2 < bytes.size(); ++i)
        if (bytes[i] == 0xE0 && bytes[i + 1] == 0x00 && bytes[i + 2] == 0x60)
            bendFound = true;
    CHECK (bendFound);
    const auto noBends = writeNotesMidi (n, 120.0, 0, false);
    bool anyBend = false;
    for (size_t i = 22; i + 2 < noBends.size(); ++i)
        if (noBends[i] == 0xE0)
            anyBend = true;
    std::cout << "    MIDI: " << bytes.size() << " bytes con inflexiones, " << noBends.size() << " sin ellas\n";
    CHECK (! anyBend);
    CHECK (noBends.size() < bytes.size());
}

// =====================================================================================
namespace
{
    std::vector<float> clickTrack (double sr, double seconds, double bpm, double firstBeat, int subdivision, unsigned seed)
    {
        std::vector<float> out (static_cast<size_t> (sr * seconds), 0.0f);
        std::mt19937 rng (seed);
        std::normal_distribution<float> noise (0.0f, 0.01f);
        for (auto& v : out) v = noise (rng);
        const double step = 60.0 / bpm / subdivision;
        int index = 0;
        for (double t = firstBeat; t < seconds; t += step, ++index)
        {
            const float level = index % subdivision == 0 ? 0.8f : 0.3f;
            const auto start = static_cast<size_t> (t * sr);
            for (size_t i = 0; i < static_cast<size_t> (0.03 * sr) && start + i < out.size(); ++i)
            {
                const double env = std::exp (-static_cast<double> (i) / (0.006 * sr));
                out[start + i] += static_cast<float> (level * env * std::sin (2.0 * 3.141592653589793 * 1800.0 * static_cast<double> (i) / sr));
            }
        }
        return out;
    }

    double phaseError (double got, double want, double period)
    {
        double d = std::fmod (std::abs (got - want), period);
        return std::min (d, period - d);
    }
}

TEST_CASE ("FFT: tono puro y potencia de dos")
{
    dsp::Fft fft (1024);
    std::vector<double> x (1024), mag;
    for (int i = 0; i < 1024; ++i) x[static_cast<size_t> (i)] = std::cos (2.0 * 3.141592653589793 * 37.0 * i / 1024.0);
    fft.magnitudes (x, mag);
    CHECK (mag.size() == 513);
    CHECK_NEAR (mag[37], 512.0, 1e-6);
    CHECK (mag[36] < 1e-6 && mag[100] < 1e-6);
    CHECK (dsp::Fft::nextPowerOfTwo (1000) == 1024 && dsp::Fft::nextPowerOfTwo (1024) == 1024);
    bool threw = false;
    try { dsp::Fft bad (1000); } catch (const std::exception&) { threw = true; }
    CHECK (threw);
}

TEST_CASE ("Tempo: clics a 100, 137 y 90 BPM (con corcheas) y su primer pulso")
{
    struct Case { double sr, bpm, first; int sub; };
    for (const auto& c : { Case { 44100.0, 100.0, 0.37, 1 }, Case { 22050.0, 137.0, 0.12, 1 }, Case { 48000.0, 90.0, 0.55, 2 } })
    {
        const auto audio = clickTrack (c.sr, 30.0, c.bpm, c.first, c.sub, 7);
        const auto est = dsp::estimateTempo (audio.data(), audio.size(), c.sr);
        std::cout << "    " << c.bpm << " BPM -> " << est.bpm << " (primer pulso " << est.firstBeat << " s, confianza " << est.confidence << ")\n";
        CHECK (std::abs (est.bpm - c.bpm) < c.bpm * 0.01);
        CHECK (phaseError (est.firstBeat, c.first, 60.0 / c.bpm) < 0.02);
        CHECK (est.confidence > 0.2);
    }
    // Silencio o demasiado corto: sin estimación
    std::vector<float> silence (44100 * 5, 0.0f);
    CHECK (dsp::estimateTempo (silence.data(), silence.size(), 44100.0).bpm == 0.0);
    CHECK (dsp::estimateTempo (silence.data(), 1000, 44100.0).bpm == 0.0);
}

TEST_CASE ("Tempo: la octava es ambigua (semicorcheas a 72 BPM dan 72 o 144) pero la rejilla es la misma")
{
    // Con la preferencia centrada en 120 sale 144: el panel ofrece ÷2 y ×2 para estos casos.
    const auto audio = clickTrack (44100.0, 30.0, 72.0, 0.2, 4, 7);
    const auto est = dsp::estimateTempo (audio.data(), audio.size(), 44100.0);
    std::cout << "    72 BPM (semicorcheas) -> " << est.bpm << " (primer pulso " << est.firstBeat << " s)\n";
    const bool same = std::abs (est.bpm - 72.0) < 0.72;
    const bool twice = std::abs (est.bpm - 144.0) < 1.44;
    CHECK (same || twice);
    CHECK (phaseError (est.firstBeat, 0.2, 60.0 / est.bpm) < 0.02);
}
