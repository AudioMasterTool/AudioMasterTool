#include "TestFramework.h"
#include "dsp/BeatTracker.h"
#include "dsp/TempoEstimator.h"
#include "dsp/Fft.h"
#include "score/MidiFile.h"
#include "transcription/BeatModel.h"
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
    CHECK (estimateKey (std::vector<NoteEvent> {}).confidence == 0.0);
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

TEST_CASE ("Transcripcion: varias pistas a la vez (bajo, voz y batería)")
{
    std::vector<SourceNotes> sources (3);
    sources[0].name = "Bajo";
    sources[0].instrument = Instrument::bass;
    sources[0].notes = { note (0.6, 1.2, 40), note (1.2, 1.8, 43) };
    sources[1].name = "Voz";
    sources[1].instrument = Instrument::voice;
    sources[1].notes = { note (0.6, 1.8, 69) };
    sources[2].name = "Batería";
    sources[2].drums = true;
    sources[2].hits = { { 0.6, DrumClass::kick, 0.9f }, { 0.6, DrumClass::hatClosed, 0.6f }, { 1.2, DrumClass::snare, 0.8f } };

    CHECK_NEAR (earliestSound (sources), 0.6, 1e-9);
    ScoreOptions o;
    o.bpm = 100.0;           // negra = 0,6 s
    o.firstBeat = 0.0;
    int skipped = -1;
    const auto s = sourcesToScore (sources, o, &skipped);
    CHECK (skipped == 0);
    REQUIRE (s.parts.size() == 3);
    CHECK (s.parts[0].transpose == -12);
    CHECK (s.parts[2].kind == score::StaffKind::percussion);
    const auto played = score::playNotes (s);
    int kicks = 0, snares = 0, hats = 0, bass = 0;
    for (const auto& p : played)
    {
        if (p.part == 2 && p.midi == 36) { CHECK (p.start == 480); ++kicks; }
        if (p.part == 2 && p.midi == 38) { CHECK (p.start == 960); ++snares; }
        if (p.part == 2 && p.midi == 42) ++hats;
        if (p.part == 0) ++bass;
    }
    CHECK (kicks == 1 && snares == 1 && hats == 1 && bass == 2);

    // Sin sitio: el piano ocupa dos partes y no cabe si solo queda una
    std::vector<SourceNotes> pianos (9);
    for (auto& p : pianos)
        p.notes = { note (0.0, 0.5, 40), note (0.0, 0.5, 76) };
    const auto mapper = makeTickMapper (0.0, o);
    const auto built = partsForSources (pianos, mapper, 60);
    CHECK (built.parts.size() == 16 && built.skippedSources == 1);

    // MIDI tipo 1: pista de tempo + una por fuente; la batería en el canal 10
    const auto bytes = writeSourcesMidi (sources, 100.0, true);
    score::MidiImport imported;
    std::string error;
    REQUIRE (score::readMidiFile (bytes.data(), bytes.size(), imported, error));
    int drumTracks = 0, noteTracks = 0;
    for (const auto& t : imported.tracks)
    {
        if (t.notes.empty())
            continue;
        if (t.channel == 9) { ++drumTracks; CHECK (t.notes.size() == 3); }
        else ++noteTracks;
    }
    CHECK (drumTracks == 1 && noteTracks == 2);
    REQUIRE (! imported.tempos.empty());
    CHECK_NEAR (imported.tempos[0].bpm, 100.0, 0.01);

    // La batería no cuenta para la tonalidad
    CHECK (estimateKey (sources).tonic == estimateKey (std::vector<NoteEvent> { note (0.6, 1.2, 40), note (1.2, 1.8, 43), note (0.6, 1.8, 69) }).tonic);
}


TEST_CASE ("Transcripcion: con un tempo que acelera, las notas siguen los pulsos reales")
{
    // Clics que aceleran de 90 a 104 BPM en 40 s, con notas justo en cada pulso
    const double sr = 22050.0;
    std::vector<double> beats;
    for (double t = 0.4, bpm = 90.0; t < 40.0; t += 60.0 / bpm, bpm += 0.25)
        beats.push_back (t);
    std::vector<float> audio (static_cast<size_t> (41.0 * sr), 0.0f);
    std::mt19937 rng (3);
    std::normal_distribution<float> noise (0.0f, 0.005f);
    for (auto& v : audio) v = noise (rng);
    for (size_t k = 0; k < beats.size(); ++k)
    {
        const auto start = static_cast<size_t> (beats[k] * sr);
        const float level = k % 4 == 0 ? 0.8f : 0.5f;
        for (size_t i = 0; i < static_cast<size_t> (0.03 * sr) && start + i < audio.size(); ++i)
            audio[start + i] += static_cast<float> (level * std::exp (-static_cast<double> (i) / (0.006 * sr))
                                                    * std::sin (2.0 * 3.141592653589793 * 1500.0 * static_cast<double> (i) / sr));
    }

    const auto grid = dsp::detectBeats (audio.data(), audio.size(), sr);
    std::cout << "    acelerando 90 -> " << 90.0 + 0.25 * static_cast<double> (beats.size()) << ": " << grid.bpm
              << " BPM, " << grid.beats.size() << " pulsos\n";
    CHECK (grid.bpm > 88.0 && grid.bpm < 106.0);

    std::vector<NoteEvent> notes;
    for (double b : beats)
        notes.push_back (note (b, b + 0.2, 60));
    ScoreOptions o;
    o.bpm = grid.bpm;
    o.firstBeat = beats.front();
    o.beatTimes = alignBeats (grid.beats, o.bpm, o.firstBeat);
    CHECK (o.beatTimes.size() > beats.size() / 2);
    const auto real = makeTickMapper (notes, o);
    ScoreOptions constant = o;
    constant.beatTimes.clear();
    const auto linear = makeTickMapper (notes, constant);

    // Con los pulsos reales cada nota cae en su negra (±1/16); con tempo constante se desplazan
    int onBeat = 0, linearOnBeat = 0;
    for (size_t k = 0; k < notes.size(); ++k)
    {
        const int want = static_cast<int> (k) * 480 + static_cast<int> (std::lround (real.leadQuarters * 480.0));
        onBeat += std::abs (real.ticks (notes[k].start) - want) <= 120 ? 1 : 0;
        const int wantLinear = static_cast<int> (k) * 480 + static_cast<int> (std::lround (linear.leadQuarters * 480.0));
        linearOnBeat += std::abs (linear.ticks (notes[k].start) - wantLinear) <= 120 ? 1 : 0;
    }
    std::cout << "    notas en su negra: con los pulsos " << onBeat << " de " << notes.size() << ", con tempo constante "
              << linearOnBeat << "\n";
    CHECK (onBeat >= static_cast<int> (notes.size()) - 1);
    CHECK (linearOnBeat < static_cast<int> (notes.size()) * 3 / 4);

    // Doble y mitad: la rejilla se adapta; otro tempo cualquiera: tempo constante
    CHECK (alignBeats (grid.beats, 2.0 * grid.bpm, o.firstBeat).size() >= 2 * grid.beats.size() - 2);
    const auto half = alignBeats (grid.beats, 0.5 * grid.bpm, o.firstBeat);
    CHECK (half.size() >= grid.beats.size() / 2 - 1 && half.size() <= grid.beats.size() / 2 + 1);
    CHECK (alignBeats (grid.beats, 1.3 * grid.bpm, o.firstBeat).empty());
    CHECK (alignBeats ({}, 100.0, 0.0).empty());
    // Con rejilla regular, lo mismo que con tempo constante
    std::vector<double> regular;
    for (int k = 0; k < 40; ++k)
        regular.push_back (0.25 + 0.5 * k);
    ScoreOptions r;
    r.bpm = 120.0;
    r.firstBeat = 0.25;
    r.beatTimes = alignBeats (regular, 120.0, 0.25);
    const auto withGrid = makeTickMapper (0.0, r);
    r.beatTimes.clear();
    const auto plain = makeTickMapper (0.0, r);
    for (double t : { 0.0, 0.25, 1.1, 7.3, 19.9, 25.0 })
        CHECK (withGrid.ticks (t) == plain.ticks (t));
    CHECK_NEAR (withGrid.leadQuarters, plain.leadQuarters, 1e-9);
}

TEST_CASE ("Transcripcion: limpieza une notas partidas y quita armonicos fantasma")
{
    using namespace amt::transcription;
    std::vector<NoteEvent> notes;
    auto add = [&notes] (double s, double e, int p, float a) { NoteEvent n; n.start = s; n.end = e; n.pitch = p; n.amplitude = a; notes.push_back (n); };
    add (0.00, 0.40, 60, 0.8f);      // Do partido en dos por un bajón
    add (0.42, 0.90, 60, 0.7f);
    add (0.05, 0.80, 72, 0.2f);      // armónico: octava encima, débil y dentro → fuera
    add (0.10, 0.70, 79, 0.15f);     // octava y quinta encima, débil → fuera
    add (1.00, 1.20, 64, 0.6f);      // Mi repetido de verdad: segundo ataque más fuerte
    add (1.22, 1.40, 64, 0.9f);
    add (2.00, 2.50, 48, 0.7f);      // octava tocada de verdad (fuerza parecida) → se queda
    add (2.00, 2.50, 60, 0.6f);

    const auto clean = cleanNotes (notes);
    REQUIRE (clean.size() == 5);
    CHECK (clean[0].pitch == 60 && clean[0].start == 0.0 && clean[0].end == 0.90 && clean[0].amplitude == 0.8f);
    CHECK (clean[1].pitch == 64 && clean[1].end == 1.20);
    CHECK (clean[2].pitch == 64 && clean[2].start == 1.22);
    CHECK (clean[3].pitch == 48 && clean[4].pitch == 60 && clean[4].start == 2.0);
}

TEST_CASE ("Transcripcion: las manos del piano se reparten segun lo que se toca")
{
    // Melodía de la derecha que baja de Do4, con un bajo claramente aparte: sigue en la derecha
    std::vector<NoteEvent> notes;
    const int melody[] { 64, 62, 60, 59, 57, 59, 60, 62 };
    for (int i = 0; i < 32; ++i)
        notes.push_back (note (0.25 * i, 0.25 * i + 0.24, melody[i % 8]));
    for (int i = 0; i < 8; ++i)
        for (int p : { 36, 43 })
            notes.push_back (note (1.0 * i, 1.0 * i + 0.95, p));
    const auto automatic = assignHands (notes, automaticSplit);
    int wrong = 0;
    for (size_t i = 0; i < notes.size(); ++i)
        wrong += automatic[i] != (i < 32) ? 1 : 0;
    CHECK (wrong == 0);

    // Con un corte fijo, por la altura
    const auto fixed = assignHands (notes, 60);
    for (size_t i = 0; i < notes.size(); ++i)
        CHECK (fixed[i] == (notes[i].pitch >= 60));
    CHECK (assignHands ({}, automaticSplit).empty());

    // Un acorde con las notas algo separadas no se parte en dos sitios de la rejilla
    ScoreOptions o;
    o.bpm = 120.0;
    o.instrument = Instrument::other;
    const auto s = notesToScore ({ note (0.055, 0.5, 60), note (0.061, 0.5, 64), note (0.069, 0.5, 67) }, o);
    const auto played = score::playNotes (s);
    CHECK (played.size() == 3 && played[0].start == played[2].start);
}

TEST_CASE ("Transcripcion: en compas compuesto la rejilla pasa de negras con puntillo a negras")
{
    std::vector<double> beats;
    for (int i = 0; i < 40; ++i)
        beats.push_back (0.2 + 0.75 * i);                 // 80 negras con puntillo = 120 negras por minuto
    ScoreOptions o;
    o.bpm = 120.0;
    o.beats = 6;
    o.beatType = 8;
    o.firstBeat = beats[2];
    o.beatTimes = alignBeats (beats, o.bpm, o.firstBeat);
    REQUIRE (o.beatTimes.size() > 50);
    const auto mapper = makeTickMapper (beats[2], o);
    CHECK (mapper.ticks (beats[2]) == 0);
    CHECK (mapper.ticks (beats[3]) == 720);
    CHECK (mapper.ticks (beats[4]) == 1440);              // principio del segundo compás
}

TEST_CASE ("Pulsos: espectrograma de Beat This")
{
    // Valores de la implementación original (torchaudio) con esta misma señal
    std::vector<float> x (22050);
    for (size_t i = 0; i < x.size(); ++i)
    {
        const double t = static_cast<double> (i) / 22050.0;
        x[i] = static_cast<float> (0.5 * std::sin (2.0 * 3.141592653589793 * 440.0 * t) + 0.25 * std::sin (2.0 * 3.141592653589793 * 3000.0 * t));
    }
    const auto s = beatmodel::spectrogram (x.data(), x.size());
    REQUIRE (s.size() == 51u * beatmodel::bands);
    CHECK_NEAR (s[0 * beatmodel::bands + 0], 5.74940, 1e-3);
    CHECK_NEAR (s[0 * beatmodel::bands + 18], 6.80150, 1e-3);
    CHECK_NEAR (s[25 * beatmodel::bands + 18], 3.89380, 1e-3);
    CHECK_NEAR (s[25 * beatmodel::bands + 19], 2.83361, 1e-3);
    CHECK_NEAR (s[25 * beatmodel::bands + 75], 0.64625, 1e-3);
    CHECK_NEAR (s[25 * beatmodel::bands + 127], 0.00013, 1e-3);
    CHECK_NEAR (s[50 * beatmodel::bands + 18], 6.80083, 1e-3);
    CHECK_NEAR (s[50 * beatmodel::bands + 40], 3.83775, 1e-3);
    CHECK (beatmodel::spectrogram (x.data(), 1000).empty());
    CHECK (beatmodel::spectrogram (nullptr, 0).empty());
}

TEST_CASE ("Pulsos: los trozos se unen sin huecos ni desplazamientos")
{
    // Un «modelo» que devuelve el número de trama escrito en el espectrograma
    for (int frames : { 1, 40, 1488, 1489, 1500, 3000, 9001 })
    {
        std::vector<float> spec (static_cast<size_t> (frames) * beatmodel::bands, 0.0f);
        for (int t = 0; t < frames; ++t)
            spec[static_cast<size_t> (t) * beatmodel::bands] = static_cast<float> (t + 1);
        int longest = 0;
        beatmodel::Activations a;
        const bool ok = beatmodel::predict (spec, [&longest] (const std::vector<float>& in, int n, std::vector<float>& beat, std::vector<float>& down)
        {
            longest = std::max (longest, n);
            beat.clear();
            for (int t = 0; t < n; ++t)
                beat.push_back (in[static_cast<size_t> (t) * beatmodel::bands]);
            down = beat;
            return true;
        }, a);
        CHECK (ok && longest <= beatmodel::chunkFrames);
        REQUIRE (a.beat.size() == static_cast<size_t> (frames));
        int wrong = 0;
        for (int t = 0; t < frames; ++t)
            wrong += a.beat[static_cast<size_t> (t)] != static_cast<float> (t + 1) || a.downbeat[static_cast<size_t> (t)] != static_cast<float> (t + 1) ? 1 : 0;
        CHECK (wrong == 0);
        CHECK (! beatmodel::predict (spec, [] (const auto&, int, auto&, auto&) { return false; }, a));
    }
}

TEST_CASE ("Pulsos: rejilla, compas y primer tiempo a partir de los picos")
{
    // Vals a 150, empieza con dos pulsos de anacrusa; faltan pulsos, sobra uno y falla un primer tiempo
    beatmodel::Peaks peaks;
    for (int i = 0; i < 90; ++i)
    {
        const double t = std::round ((0.5 + 0.4 * i) * 50.0) / 50.0;
        if (i == 20 || i == 41 || i == 42)
            continue;
        peaks.beats.push_back (t);
        if (i == 60)
            peaks.beats.push_back (t + 0.18);
        if (i % 3 == 2 && i != 50)
            peaks.downbeats.push_back (t);
    }
    auto g = buildMeterGrid (peaks, 37.0);
    CHECK_NEAR (g.bpm, 150.0, 1.0);
    CHECK (g.beatsPerBar == 3 && g.meterConfidence > 0.9 && g.confidence > 0.9);
    CHECK_NEAR (std::fmod (g.firstDownbeat - 0.1 + 1.2, 1.2), 0.0, 0.03);      // los primeros tiempos caen en 0,1 + 1,2k
    for (size_t i = 1; i < g.beats.size(); ++i)
        CHECK (std::abs (g.beats[i] - g.beats[i - 1] - 0.4) < 0.05);

    // 4/4 no se confunde con 2/4, ni con primeros tiempos sueltos equivocados
    peaks = {};
    for (int i = 0; i < 80; ++i)
    {
        peaks.beats.push_back (0.5 * i);
        if (i % 4 == 1 || i == 38)
            peaks.downbeats.push_back (0.5 * i);
    }
    g = buildMeterGrid (peaks, 40.0);
    CHECK (g.beatsPerBar == 4);
    CHECK_NEAR (g.firstDownbeat, 0.5, 0.02);

    // Dos pulsos por compás: a 60 es un 4/4 a 120; a 120, un 2/4
    for (const double period : { 1.0, 0.5 })
    {
        beatmodel::Peaks two;
        for (int i = 0; i < 40; ++i)
        {
            two.beats.push_back (period * i);
            if (i % 2 == 1)
                two.downbeats.push_back (period * i);
        }
        const auto t = buildMeterGrid (two, period * 40.0);
        CHECK (t.beatsPerBar == (period > 0.8 ? 4 : 2));
        CHECK_NEAR (t.bpm, 120.0, 0.5);
        CHECK_NEAR (t.firstDownbeat, period, 0.02);
    }

    // Sin pulsos, o sin primeros tiempos
    CHECK (buildMeterGrid ({}, 10.0).bpm == 0.0);
    peaks.downbeats.clear();
    g = buildMeterGrid (peaks, 40.0);
    CHECK (g.bpm > 0.0 && g.beatsPerBar == 0);
}
