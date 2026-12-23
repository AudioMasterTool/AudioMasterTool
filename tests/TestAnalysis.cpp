#include "TestFramework.h"
#include "dsp/BeatTracker.h"
#include "dsp/Harmony.h"
#include "dsp/Loudness.h"
#include "dsp/SongAnalysis.h"
#include "score/LeadSheet.h"

#include <array>
#include <chrono>
#include <cmath>
#include <numbers>
#include <random>
#include <string>
#include <vector>

using namespace amt::dsp;

namespace
{
    /** Acorde de la canción de prueba (bass >= 0: inversión, esa nota en el bajo). */
    struct TestChord { int root; ChordQuality quality; int bass = -1; };

    enum class Accompaniment { block, arpeggio, pad, power };

    struct SongSpec
    {
        std::vector<std::vector<TestChord>> bars;   // uno o dos acordes por compás
        int beatsPerBar = 4;
        double bpm = 120.0;
        double sampleRate = 44100.0;
        double tuningCents = 0.0;
        double leadIn = 0.5;                         // silencio inicial
        std::vector<int> melodyScale { 0, 2, 4, 5, 7, 9, 11 };
        int melodyTonic = 0;
        unsigned seed = 1;
        // Casos difíciles
        bool drums = true;
        int barsWithoutDrums = 0;                    // introducción sin batería
        double melodyGain = 1.0;                     // voz más fuerte que el acompañamiento
        double drift = 0.0;                          // tempo que respira: ±drift (fracción) en ciclos de 8 compases
        double swing = 0.5;                          // posición de la corchea par (0,5 recto, 0,66 ternario)
        Accompaniment accompaniment = Accompaniment::block;
    };

    struct Song
    {
        std::vector<float> left, right;
        std::vector<double> beats, downbeats;
        std::vector<ChordSpan> truth;
    };

    double hz (double midi, double cents) { return 440.0 * std::pow (2.0, (midi - 69.0) / 12.0 + cents / 1200.0); }

    void addTone (std::vector<float>& out, double sr, double start, double length, double frequency, double amplitude,
                  int harmonics, double decay)
    {
        const auto from = static_cast<size_t> (start * sr);
        const auto to = std::min (out.size(), static_cast<size_t> ((start + length) * sr));
        for (size_t i = from; i < to; ++i)
        {
            const double t = static_cast<double> (i - from) / sr;
            const double env = std::min (1.0, t / 0.005) * std::exp (-t * decay) * std::min (1.0, (start + length - static_cast<double> (i) / sr) / 0.01);
            double v = 0.0;
            for (int h = 1; h <= harmonics; ++h)
            {
                if (frequency * h > 0.45 * sr)
                    break;
                v += std::sin (2.0 * std::numbers::pi * frequency * h * t) / h;
            }
            out[i] += static_cast<float> (amplitude * env * v);
        }
    }

    /** Nota "distorsionada": diente de sierra recortado (rica en armónicos, como una guitarra saturada). */
    void addDistorted (std::vector<float>& out, double sr, double start, double length, double frequency, double amplitude)
    {
        const auto from = static_cast<size_t> (start * sr);
        const auto to = std::min (out.size(), static_cast<size_t> ((start + length) * sr));
        double phase = 0.0;
        for (size_t i = from; i < to; ++i)
        {
            const double t = static_cast<double> (i - from) / sr;
            const double env = std::min (1.0, t / 0.003) * std::min (1.0, (start + length - static_cast<double> (i) / sr) / 0.01);
            phase += frequency / sr;
            phase -= std::floor (phase);
            const double saw = 2.0 * phase - 1.0;
            out[i] += static_cast<float> (amplitude * env * std::tanh (3.0 * saw));
        }
    }

    Song makeSong (const SongSpec& spec)
    {
        Song song;
        const double sr = spec.sampleRate;
        const double nominal = 60.0 / spec.bpm;
        const auto totalBeats = spec.bars.size() * static_cast<size_t> (spec.beatsPerBar);

        // Pulsos (con el tempo que respira, si se pide)
        std::vector<double> beatTimes;
        double t0 = spec.leadIn;
        for (size_t k = 0; k <= totalBeats; ++k)
        {
            beatTimes.push_back (t0);
            const double cycle = 8.0 * spec.beatsPerBar;
            t0 += nominal * (1.0 + spec.drift * std::sin (2.0 * std::numbers::pi * static_cast<double> (k) / cycle));
        }
        song.left.assign (static_cast<size_t> ((beatTimes.back() + 1.5) * sr), 0.0f);

        std::mt19937 rng (spec.seed);
        std::uniform_real_distribution<double> noise (-1.0, 1.0);
        std::uniform_int_distribution<int> pick (0, static_cast<int> (spec.melodyScale.size()) - 1);

        for (size_t bar = 0; bar < spec.bars.size(); ++bar)
        {
            const size_t barBeat = bar * static_cast<size_t> (spec.beatsPerBar);
            song.downbeats.push_back (beatTimes[barBeat]);
            const auto& chords = spec.bars[bar];
            const int beatsPerChord = spec.beatsPerBar / static_cast<int> (chords.size());
            const bool drumsHere = spec.drums && static_cast<int> (bar) >= spec.barsWithoutDrums;
            for (int b = 0; b < spec.beatsPerBar; ++b)
            {
                const size_t k = barBeat + static_cast<size_t> (b);
                const double t = beatTimes[k];
                const double beat = beatTimes[k + 1] - t;
                song.beats.push_back (t);
                const auto& c = chords[static_cast<size_t> (std::min<int> (b / beatsPerChord, static_cast<int> (chords.size()) - 1))];
                const int bassNote = c.bass >= 0 ? c.bass : c.root;
                if (b % beatsPerChord == 0)
                {
                    ChordSpan span;
                    span.start = t;
                    span.end = beatTimes[k + static_cast<size_t> (beatsPerChord)];
                    span.chord.none = false;
                    span.chord.root = c.root;
                    span.chord.quality = c.quality;
                    span.chord.bass = c.bass;
                    song.truth.push_back (span);
                }
                const double eighth = spec.swing * beat;            // dónde cae la corchea par
                // Acompañamiento (Do4..Si4)
                switch (spec.accompaniment)
                {
                    case Accompaniment::block:
                        for (int interval : chordIntervals (c.quality))
                            addTone (song.left, sr, t, beat, hz (60 + (c.root + interval) % 12, spec.tuningCents), 0.06, 6, 3.0);
                        break;
                    case Accompaniment::arpeggio:
                    {
                        const auto& iv = chordIntervals (c.quality);
                        for (int e = 0; e < 2; ++e)
                        {
                            const int interval = iv[static_cast<size_t> ((2 * b + e) % static_cast<int> (iv.size()))];
                            addTone (song.left, sr, t + e * eighth, e == 0 ? eighth : beat - eighth,
                                     hz (60 + (c.root + interval) % 12, spec.tuningCents), 0.09, 6, 2.0);
                        }
                        break;
                    }
                    case Accompaniment::pad:
                        if (b % beatsPerChord == 0)
                            for (int interval : chordIntervals (c.quality))
                                addTone (song.left, sr, t, beatsPerChord * beat, hz (60 + (c.root + interval) % 12, spec.tuningCents), 0.05, 5, 0.3);
                        break;
                    case Accompaniment::power:
                        // Quinta sin tercera, distorsionada, en corcheas; la tercera la da un teclado suave
                        for (int e = 0; e < 2; ++e)
                        {
                            const double at = t + e * eighth;
                            const double len = e == 0 ? eighth : beat - eighth;
                            addDistorted (song.left, sr, at, len, hz (48 + c.root, spec.tuningCents), 0.05);
                            addDistorted (song.left, sr, at, len, hz (55 + c.root, spec.tuningCents), 0.04);
                        }
                        if (b % beatsPerChord == 0)
                            for (int interval : chordIntervals (c.quality))
                                addTone (song.left, sr, t, beatsPerChord * beat, hz (72 + (c.root + interval) % 12, spec.tuningCents), 0.015, 4, 0.5);
                        break;
                }
                // Bajo en el 1 y el 3 (o en el 1 en 3/4)
                if (b == 0 || (spec.beatsPerBar == 4 && b == 2))
                    addTone (song.left, sr, t, 2.0 * beat, hz (36 + bassNote, spec.tuningCents), 0.18, 8, 2.0);
                // Melodía: notas de la escala (no siempre del acorde) en corcheas
                for (int e = 0; e < 2; ++e)
                {
                    const int degree = spec.melodyScale[static_cast<size_t> (pick (rng))];
                    addTone (song.left, sr, t + e * eighth, e == 0 ? eighth : beat - eighth,
                             hz (72 + (spec.melodyTonic + degree) % 12, spec.tuningCents), 0.04 * spec.melodyGain, 4, 4.0);
                }
                if (! drumsHere)
                    continue;
                // Batería: bombo en el 1 (y 3), caja en 2 y 4, charles en corcheas
                const auto at = static_cast<size_t> (t * sr);
                const bool kick = b == 0 || (spec.beatsPerBar == 4 && b == 2);
                for (size_t i = 0; i < static_cast<size_t> (0.25 * sr) && at + i < song.left.size(); ++i)
                {
                    const double s = static_cast<double> (i) / sr;
                    if (kick)
                        song.left[at + i] += static_cast<float> (0.5 * std::exp (-s * 18.0) * std::sin (2.0 * std::numbers::pi * (55.0 * s + 40.0 * (1.0 - std::exp (-s * 30.0)) / 30.0)));
                    else
                        song.left[at + i] += static_cast<float> (0.15 * std::exp (-s * 25.0) * noise (rng));
                }
                for (int e = 0; e < 2; ++e)
                {
                    const auto h = static_cast<size_t> ((t + e * eighth) * sr);
                    for (size_t i = 0; i < static_cast<size_t> (0.04 * sr) && h + i < song.left.size(); ++i)
                    {
                        const double s = static_cast<double> (i) / sr;
                        const double x = noise (rng);
                        song.left[h + i] += static_cast<float> (0.02 * std::exp (-s * 120.0) * x);
                    }
                }
            }
        }
        song.right = song.left;
        return song;
    }

    SongAnalysis analyse (const Song& song, double sr, ChordDetail detail = ChordDetail::full)
    {
        const float* channels[2] = { song.left.data(), song.right.data() };
        SongAnalysisOptions options;
        options.detail = detail;
        return analyseSong (channels, 2, song.left.size(), sr, options);
    }

    /** Fracción del tiempo con acorde de referencia en la que acierta fundamental y tipo. */
    double chordAccuracy (const std::vector<ChordSpan>& truth, const std::vector<ChordSpan>& estimate, bool majMinOnly)
    {
        double total = 0.0, right = 0.0;
        for (const auto& span : truth)
            for (double t = span.start + 0.01; t < span.end; t += 0.02)
            {
                total += 1.0;
                const Chord e = chordAt (estimate, t);
                if (e.none || e.root != span.chord.root)
                    continue;
                if (majMinOnly)
                {
                    const auto isMinor = [] (ChordQuality q) { return q == ChordQuality::minor || q == ChordQuality::minor7 || q == ChordQuality::diminished; };
                    if (isMinor (e.quality) == isMinor (span.chord.quality))
                        right += 1.0;
                }
                else if (e.quality == span.chord.quality)
                    right += 1.0;
            }
        return total > 0.0 ? right / total : 0.0;
    }

    /** Fracción de los pulsos de referencia con un pulso estimado a menos de 70 ms. */
    double beatHitRate (const std::vector<double>& truth, const std::vector<double>& estimate)
    {
        int hits = 0;
        for (double t : truth)
            for (double e : estimate)
                if (std::abs (e - t) < 0.07)
                {
                    ++hits;
                    break;
                }
        return truth.empty() ? 0.0 : static_cast<double> (hits) / static_cast<double> (truth.size());
    }

    /** Fracción de los "1" de referencia que el análisis marca como "1". */
    double downbeatHitRate (const Song& song, const SongAnalysis& a)
    {
        std::vector<double> marked;
        for (size_t i = static_cast<size_t> (a.meter.downbeat); i < a.beats.size(); i += static_cast<size_t> (a.meter.beatsPerBar))
            marked.push_back (a.beats[i]);
        return beatHitRate (song.downbeats, marked);
    }

    std::vector<std::vector<TestChord>> repeat (const std::vector<std::vector<TestChord>>& bars, int times)
    {
        std::vector<std::vector<TestChord>> out;
        for (int i = 0; i < times; ++i)
            out.insert (out.end(), bars.begin(), bars.end());
        return out;
    }

    using Q = ChordQuality;
}

TEST_CASE ("Armonía: nombres de acordes, tonalidades y etiquetas .lab")
{
    Chord am { false, 9, Q::minor, -1 };
    CHECK (chordName (am, NoteNaming::English, false) == "Am");
    CHECK (chordName (am, NoteNaming::Solfege, false) == "Lam");
    Chord bb7 { false, 10, Q::dominant7, -1 };
    CHECK (chordName (bb7, NoteNaming::English, true) == "Bb7");
    CHECK (chordName (bb7, NoteNaming::Solfege, true) == "Sib7");
    CHECK (chordName (bb7, NoteNaming::English, false) == "A#7");
    Chord ce { false, 0, Q::major, 4 };
    CHECK (chordName (ce, NoteNaming::English, false) == "C/E");
    CHECK (chordLabel (ce) == "C:maj/3");
    CHECK (chordLabel (Chord {}) == "N");
    CHECK (chordName (Chord {}, NoteNaming::English, false) == "N.C.");
    CHECK (chordLabel (Chord { false, 6, Q::minor7, -1 }) == "F#:min7");

    CHECK (keyName ({ 9, true }) == "La menor");
    CHECK (keyName ({ 10, false }) == "Sib mayor");
    CHECK (keyName ({ 6, true }) == "Fa# menor");
    CHECK (keyName ({ 3, false }) == "Mib mayor");
    CHECK ((Key { 5, false }.fifths() == -1));
    CHECK ((Key { 4, true }.fifths() == 1));
    CHECK ((Key { 0, false }.relative() == (Key { 9, true })));
    CHECK ((Key { 9, true }.relative() == (Key { 0, false })));
    CHECK ((Key { 2, true }.usesFlats()));
    CHECK ((! Key { 4, false }.usesFlats()));
}

TEST_CASE ("Armonía: cejilla para posturas abiertas, hoja de acordes y .lab")
{
    // Sib - Mib - Fa - Solm (en Sib mayor): con cejilla en el 3 se toca Sol - Do - Re - Mim
    std::vector<ChordSpan> capoSong;
    const TestChord capoProg[] = { { 10, Q::major }, { 3, Q::major }, { 5, Q::major }, { 7, Q::minor } };
    for (int i = 0; i < 4; ++i)
    {
        ChordSpan s;
        s.start = 2.0 * i;
        s.end = s.start + 2.0;
        s.chord = { false, capoProg[i].root, capoProg[i].quality, -1 };
        capoSong.push_back (s);
    }
    const auto capo = suggestCapo (capoSong);
    CHECK (capo.fret == 3);
    CHECK_NEAR (capo.easyShare, 1.0, 1e-9);
    CHECK_NEAR (capo.easyShareWithout, 0.25, 1e-9);
    // Do - Sol - Lam - Fa: sin cejilla (Fa cuenta como fácil)
    for (int i = 0; i < 4; ++i)
        capoSong[static_cast<size_t> (i)].chord = Chord { false, std::array<int, 4> { 0, 7, 9, 5 }[static_cast<size_t> (i)], i == 2 ? Q::minor : Q::major, -1 };
    CHECK (suggestCapo (capoSong).fret == 0);

    // Fa - Sib - Do - Rem: hoja de acordes, partitura y .lab
    std::vector<ChordSpan> song;
    const TestChord prog[] = { { 5, Q::major }, { 10, Q::major }, { 0, Q::major }, { 2, Q::minor } };
    double t = 0.0;
    for (const auto& c : prog)
    {
        ChordSpan s;
        s.start = t;
        s.end = t + 2.0;
        s.chord = { false, c.root, c.quality, -1 };
        song.push_back (s);
        t += 2.0;
    }

    // 4 pulsos por acorde a 120 BPM (0,5 s), anacrusa de 1 pulso sin acorde
    std::vector<double> beats;
    for (int i = 0; i < 17; ++i)
        beats.push_back (0.5 * i);
    for (auto& s : song)
    {
        s.start += 0.5;
        s.end += 0.5;
    }
    SheetOptions options;
    options.flats = true;
    const auto sheet = chordSheet (song, beats, 4, 1, options);
    std::cout << sheet;
    CHECK (sheet.find ("     | N.C.  |\n") == 0);    // la anacrusa, en su línea
    CHECK (sheet.find ("   1 | F     .     .     .     | Bb    .     .     .     | C     .     .     .     | Dm    .     .     .     |\n") != std::string::npos);
    CHECK (sheet.find ("   5 |") == std::string::npos);   // el pulso 16 cierra el compás 4
    {
        auto longer = beats;
        for (int i = 17; i < 30; ++i)
            longer.push_back (0.5 * i);                     // silencio al final: no se escribe
        CHECK (chordSheet (song, longer, 4, 1, options) == sheet);
    }

    options.transpose = 2;
    options.naming = NoteNaming::Solfege;
    const auto up = chordSheet (song, beats, 4, 1, options);
    CHECK (up.find ("Sol ") != std::string::npos);
    CHECK (up.find ("Mim") != std::string::npos);

    // Partitura de acordes: cifrado, piano y bajo; la anacrusa al final del compás 1
    amt::score::LeadSheetOptions lead;
    lead.bpm = 120.0;
    lead.downbeat = 1;
    lead.key = { 5, false };
    const auto score = amt::score::makeLeadSheet (song, beats, lead);
    CHECK (score.parts.size() == 2);
    CHECK (score.numMeasures() == 5);
    CHECK (score.measures[0].keyFifths == -1);
    const auto& m1 = score.parts[0].measures[1];
    CHECK (m1.chords.size() == 1 && m1.chords[0].text == "F" && m1.chords[0].tick == 0);
    CHECK (score.parts[0].measures[2].chords.size() == 1 && score.parts[0].measures[2].chords[0].text == "Bb");
    CHECK (m1.voices[0].size() == 1 && ! m1.voices[0][0].rest && m1.voices[0][0].notes.size() == 3);
    CHECK (m1.voices[0][0].notes[0].midi == 53 && m1.voices[0][0].notes[2].midi == 60);
    const auto& bass1 = score.parts[1].measures[1].voices[0];
    CHECK (bass1.size() == 1 && bass1[0].notes.size() == 1 && bass1[0].notes[0].midi == 53);   // Fa2 suena, se escribe una 8.ª arriba
    for (const auto& e : score.parts[0].measures[0].voices[0])
        CHECK (e.rest);
    const auto notes = amt::score::playNotes (score);
    int pianoNotes = 0, bassNotes = 0;
    for (const auto& n : notes)
        (n.part == 0 ? pianoNotes : bassNotes) += 1;
    CHECK (bassNotes == 4);
    CHECK (pianoNotes == 12);
    for (const auto& n : notes)
        if (n.part == 1)
            CHECK (n.midi >= 40 && n.midi < 52);
    lead.transpose = -5;     // a Do mayor
    const auto inC = amt::score::makeLeadSheet (song, beats, lead);
    CHECK (inC.measures[0].keyFifths == 0);
    CHECK (inC.parts[0].measures[1].chords[0].text == "C");

    const auto lab = chordLab (song);
    CHECK (lab.find ("0.500 2.500 F:maj\n") == 0);
    CHECK (lab.find ("6.500 8.500 D:min\n") != std::string::npos);
}

TEST_CASE ("Sonoridad: rango de sonoridad (LRA, EBU 3342)")
{
    CHECK_NEAR (loudnessRange ({}), 0.0, 1e-12);
    std::vector<double> flat (100, -20.0);
    CHECK_NEAR (loudnessRange (flat), 0.0, 1e-9);
    // Rampa de -30 a -10: P95 - P10 = 0,85 · 20
    std::vector<double> ramp;
    for (int i = 0; i <= 200; ++i)
        ramp.push_back (-30.0 + 0.1 * i);
    CHECK_NEAR (loudnessRange (ramp), 17.0, 1e-6);
    // Lo que queda 20 LU por debajo de la media (silencios, colas) no cuenta
    auto withTails = ramp;
    for (int i = 0; i < 100; ++i)
        withTails.push_back (-65.0);
    CHECK_NEAR (loudnessRange (withTails), 17.0, 1e-6);
}

TEST_CASE ("Pulsos: rejilla, doble y mitad de tempo")
{
    std::vector<double> beats { 1.0, 1.5, 2.0, 2.5, 3.0 };
    CHECK_NEAR (beatsTempo (beats), 120.0, 1e-9);
    const auto ext = extendBeatGrid (beats, 4.2);
    CHECK (ext.size() == 9);
    CHECK_NEAR (ext.front(), 0.0, 1e-9);
    CHECK_NEAR (ext.back(), 4.0, 1e-9);
    const auto twice = rescaleBeats (beats, 2.0);
    CHECK (twice.size() == 9);
    CHECK_NEAR (beatsTempo (twice), 240.0, 1e-9);
    const auto half = rescaleBeats (beats, 0.5, 1);
    CHECK (half.size() == 2);
    CHECK_NEAR (half.front(), 1.5, 1e-12);
}

TEST_CASE ("Análisis: pop en Do mayor (Do Sol Lam Fa) a 120 BPM")
{
    SongSpec spec;
    spec.bars = repeat ({ { { 0, Q::major } }, { { 7, Q::major } }, { { 9, Q::minor } }, { { 5, Q::major } } }, 4);
    const auto song = makeSong (spec);
    const auto start = std::chrono::steady_clock::now();
    const auto a = analyse (song, spec.sampleRate);
    const double ms = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - start).count();
    const double accuracy = chordAccuracy (song.truth, a.chords, false);
    std::cout << "    " << song.left.size() / spec.sampleRate << " s analizados en " << ms << " ms; tempo " << a.bpm
              << ", tonalidad " << keyName (a.key.key) << " (" << a.key.confidence << "), compás " << a.meter.beatsPerBar
              << " (1 en el pulso " << a.meter.downbeat << "), acordes " << accuracy * 100.0 << " %, pulsos "
              << beatHitRate (song.beats, a.beats) * 100.0 << " %, afinación " << a.tuningCents << " c\n";
    CHECK (a.valid);
    CHECK_NEAR (a.bpm, 120.0, 2.0);
    CHECK (beatHitRate (song.beats, a.beats) > 0.95);
    CHECK (a.key.key == (Key { 0, false }));
    CHECK (accuracy > 0.9);
    CHECK (a.meter.beatsPerBar == 4);
    CHECK (downbeatHitRate (song, a) > 0.9);
    CHECK_NEAR (a.tuningCents, 0.0, 5.0);
    CHECK (a.integratedLufs < -5.0 && a.integratedLufs > -40.0);
    CHECK (a.chords.front().chord.none);         // el silencio inicial
}

TEST_CASE ("Análisis: La menor con dominante (Lam Rem Mi7 Lam) a 96 BPM, también en modo básico")
{
    SongSpec spec;
    spec.bpm = 96.0;
    spec.melodyScale = { 0, 2, 3, 5, 7, 8, 11 };   // menor armónica
    spec.melodyTonic = 9;
    spec.bars = repeat ({ { { 9, Q::minor } }, { { 2, Q::minor } }, { { 4, Q::dominant7 } }, { { 9, Q::minor } } }, 4);
    spec.seed = 7;
    const auto song = makeSong (spec);
    const auto a = analyse (song, spec.sampleRate);
    const double accuracy = chordAccuracy (song.truth, a.chords, false);
    std::cout << "    tempo " << a.bpm << ", tonalidad " << keyName (a.key.key) << ", acordes " << accuracy * 100.0 << " %\n";
    CHECK_NEAR (a.bpm, 96.0, 2.0);
    CHECK (a.key.key == (Key { 9, true }));
    CHECK (accuracy > 0.85);

    auto basic = a;
    reanalyseChords (basic, ChordDetail::basic);
    const double basicAccuracy = chordAccuracy (song.truth, basic.chords, true);
    std::cout << "    modo básico (mayor/menor): " << basicAccuracy * 100.0 << " %\n";
    CHECK (basicAccuracy > 0.9);
    for (const auto& s : basic.chords)
        CHECK (s.chord.none || s.chord.quality == Q::major || s.chord.quality == Q::minor);
}

TEST_CASE ("Análisis: séptimas en Mib mayor (Mibmaj7 Dom7 Fam7 Sib7) a 100 BPM, desafinada +35 cents")
{
    SongSpec spec;
    spec.bpm = 100.0;
    spec.tuningCents = 35.0;
    spec.melodyTonic = 3;
    spec.bars = repeat ({ { { 3, Q::major7 } }, { { 0, Q::minor7 } }, { { 5, Q::minor7 } }, { { 10, Q::dominant7 } } }, 4);
    spec.seed = 3;
    const auto song = makeSong (spec);
    const auto a = analyse (song, spec.sampleRate);
    const double accuracy = chordAccuracy (song.truth, a.chords, false);
    const double rootsAndMode = chordAccuracy (song.truth, a.chords, true);
    std::cout << "    afinación " << a.tuningCents << " c (La4 = " << a.referenceA4() << " Hz), tonalidad " << keyName (a.key.key)
              << ", acordes " << accuracy * 100.0 << " % (fundamental y modo " << rootsAndMode * 100.0 << " %)\n";
    CHECK_NEAR (a.tuningCents, 35.0, 5.0);
    CHECK (a.key.key == (Key { 3, false }));
    CHECK (rootsAndMode > 0.9);
    CHECK (accuracy > 0.8);
    const auto sheet = chordSheet (a.chords, a.beats, a.meter.beatsPerBar, a.meter.downbeat, { NoteNaming::English, a.key.key.usesFlats(), 0, 4 });
    CHECK (sheet.find ("Ebmaj7") != std::string::npos);
    CHECK (sheet.find ("Bb7") != std::string::npos);
}

TEST_CASE ("Análisis: vals en 3/4 (Sol Do Re Sol) a 150 BPM, dos acordes por compás en 4/4")
{
    SongSpec waltz;
    waltz.bpm = 150.0;
    waltz.beatsPerBar = 3;
    waltz.melodyTonic = 7;
    waltz.melodyScale = { 0, 2, 4, 5, 7, 9, 11 };
    waltz.bars = repeat ({ { { 7, Q::major } }, { { 0, Q::major } }, { { 2, Q::major } }, { { 7, Q::major } } }, 5);
    const auto song = makeSong (waltz);
    const auto a = analyse (song, waltz.sampleRate);
    std::cout << "    vals: tempo " << a.bpm << ", compás " << a.meter.beatsPerBar << ", 1 acertados "
              << downbeatHitRate (song, a) * 100.0 << " %, tonalidad " << keyName (a.key.key) << ", acordes "
              << chordAccuracy (song.truth, a.chords, false) * 100.0 << " %\n";
    CHECK_NEAR (a.bpm, 150.0, 3.0);
    CHECK (a.meter.beatsPerBar == 3);
    CHECK (downbeatHitRate (song, a) > 0.9);
    CHECK (a.key.key == (Key { 7, false }));
    CHECK (chordAccuracy (song.truth, a.chords, false) > 0.85);

    SongSpec halves;
    halves.bpm = 110.0;
    halves.bars = repeat ({ { { 2, Q::major }, { 9, Q::major } }, { { 11, Q::minor }, { 7, Q::major } } }, 6);
    halves.melodyTonic = 2;
    halves.seed = 11;
    const auto song2 = makeSong (halves);
    const auto b = analyse (song2, halves.sampleRate);
    std::cout << "    cambios cada 2 pulsos: tonalidad " << keyName (b.key.key) << ", acordes "
              << chordAccuracy (song2.truth, b.chords, false) * 100.0 << " %, compás " << b.meter.beatsPerBar << "\n";
    CHECK (b.key.key == (Key { 2, false }));
    CHECK (chordAccuracy (song2.truth, b.chords, false) > 0.85);
    CHECK (b.meter.beatsPerBar == 4);

    // Doble y mitad de tempo: los acordes siguen en su sitio
    auto doubled = b;
    rescaleTempo (doubled, 2.0);
    CHECK_NEAR (doubled.bpm, 220.0, 4.0);
    CHECK (chordAccuracy (song2.truth, doubled.chords, false) > 0.85);
    rescaleTempo (doubled, 0.5);
    CHECK_NEAR (doubled.bpm, 110.0, 2.0);
}

TEST_CASE ("Análisis: silencio, ruido, audio muy corto y cancelación")
{
    const double sr = 48000.0;
    std::vector<float> silence (static_cast<size_t> (sr * 5.0), 0.0f);
    const float* ch[1] = { silence.data() };
    const auto a = analyseSong (ch, 1, silence.size(), sr);
    CHECK (a.valid);
    for (const auto& s : a.chords)
        CHECK (s.chord.none);

    std::mt19937 rng (5);
    std::normal_distribution<float> n (0.0f, 0.1f);
    std::vector<float> noise (static_cast<size_t> (sr * 6.0));
    for (auto& v : noise)
        v = n (rng);
    const float* nc[1] = { noise.data() };
    const auto b = analyseSong (nc, 1, noise.size(), sr);
    double chordTime = 0.0;
    for (const auto& s : b.chords)
        if (! s.chord.none)
            chordTime += s.duration();
    std::cout << "    ruido blanco: " << chordTime << " s con acorde de " << b.duration << " s\n";
    CHECK (chordTime < 0.2 * b.duration);

    std::vector<float> tiny (2000, 0.1f);
    const float* tc[1] = { tiny.data() };
    const auto c = analyseSong (tc, 1, tiny.size(), sr);
    CHECK (c.duration > 0.0);

    int calls = 0;
    const auto d = analyseSong (nc, 1, noise.size(), sr, {}, [&calls] (double) { return ++calls < 3; });
    CHECK (! d.valid);
}


TEST_CASE ("Análisis: casos difíciles (sin batería, tempo que respira, quintas distorsionadas, blues, inversiones)")
{
    struct Case
    {
        const char* name;
        SongSpec spec;
        Key key;
        double minChords;          // fundamental y tipo
        bool tempoOrOctave;        // tempo correcto o al doble (las baladas lentas son ambiguas)
    };
    std::vector<Case> cases;
    auto base = [] (double bpm, unsigned seed) { SongSpec s; s.bpm = bpm; s.seed = seed; return s; };
    {
        auto s = base (72.0, 21);
        s.drums = false;
        s.accompaniment = Accompaniment::arpeggio;
        s.bars = repeat ({ { { 0, Q::major } }, { { 9, Q::minor } }, { { 5, Q::major } }, { { 7, Q::major } } }, 4);
        cases.push_back ({ "balada sin batería, arpegios, 72 BPM", s, { 0, false }, 0.9, true });
    }
    {
        auto s = base (84.0, 22);
        s.drums = false;
        s.accompaniment = Accompaniment::pad;
        s.melodyGain = 3.0;
        s.melodyTonic = 9;
        s.melodyScale = { 0, 2, 3, 5, 7, 8, 11 };
        s.bars = repeat ({ { { 9, Q::minor } }, { { 2, Q::minor } }, { { 4, Q::dominant7 } }, { { 9, Q::minor } } }, 4);
        cases.push_back ({ "acordes tenidos y voz tres veces más fuerte, Lam", s, { 9, true }, 0.9, true });
    }
    {
        auto s = base (118.0, 23);
        s.drift = 0.04;
        s.melodyTonic = 2;
        s.bars = repeat ({ { { 2, Q::major } }, { { 7, Q::major } }, { { 11, Q::minor } }, { { 9, Q::major } } }, 6);
        cases.push_back ({ "tempo que respira ±4 %, Re mayor", s, { 2, false }, 0.95, false });
    }
    {
        auto s = base (128.0, 24);
        s.accompaniment = Accompaniment::power;
        s.melodyTonic = 4;
        s.melodyScale = { 0, 2, 3, 5, 7, 8, 10 };
        s.bars = repeat ({ { { 4, Q::minor } }, { { 0, Q::major } }, { { 9, Q::minor } }, { { 11, Q::dominant7 } } }, 4);
        cases.push_back ({ "rock con quintas distorsionadas, Mim", s, { 4, true }, 0.7, false });   // la saturación pone terceras mayores
    }
    {
        auto s = base (96.0, 25);
        s.swing = 0.66;
        s.melodyTonic = 7;
        s.melodyScale = { 0, 3, 5, 6, 7, 10 };
        s.bars = repeat ({ { { 7, Q::dominant7 } }, { { 0, Q::dominant7 } }, { { 7, Q::dominant7 } }, { { 2, Q::dominant7 } } }, 4);
        cases.push_back ({ "shuffle de blues con séptimas, Sol", s, { 7, false }, 0.95, false });
    }
    {
        auto s = base (100.0, 26);
        s.barsWithoutDrums = 4;
        s.bars = repeat ({ { { 0, Q::major } }, { { 7, Q::major, 11 } }, { { 9, Q::minor } }, { { 5, Q::major, 9 } } }, 4);
        cases.push_back ({ "introducción sin batería e inversiones (Sol/Si, Fa/La)", s, { 0, false }, 0.9, false });
    }
    {
        auto s = base (140.0, 27);
        s.melodyTonic = 7;
        s.melodyScale = { 0, 2, 4, 5, 7, 9, 10 };
        s.bars = repeat ({ { { 7, Q::major } }, { { 5, Q::major } }, { { 0, Q::major } }, { { 7, Q::major } } }, 4);
        cases.push_back ({ "mixolidio (Sol Fa Do Sol), 140 BPM", s, { 7, false }, 0.95, false });
    }

    for (const auto& c : cases)
    {
        const auto song = makeSong (c.spec);
        const auto a = analyse (song, c.spec.sampleRate);
        const double ratio = a.bpm / c.spec.bpm;
        const double chords = chordAccuracy (song.truth, a.chords, false);
        std::cout << "    " << c.name << ": tempo " << a.bpm << ", pulsos " << beatHitRate (song.beats, a.beats) * 100.0
                  << " %, tonalidad " << keyName (a.key.key) << ", acordes " << chords * 100.0 << " %\n";
        CHECK (a.valid);
        if (c.tempoOrOctave)
            CHECK (std::abs (ratio - 1.0) < 0.02 || std::abs (ratio - 2.0) < 0.04);
        else
            CHECK (std::abs (ratio - 1.0) < 0.02);
        CHECK (beatHitRate (song.beats, a.beats) > 0.95);
        CHECK (a.key.key == c.key);
        CHECK (chords > c.minChords);
    }

    // Las inversiones se nombran con su bajo
    SongSpec inv;
    inv.bpm = 100.0;
    inv.seed = 26;
    inv.bars = repeat ({ { { 0, Q::major } }, { { 7, Q::major, 11 } }, { { 9, Q::minor } }, { { 5, Q::major, 9 } } }, 4);
    const auto invSong = makeSong (inv);
    const auto ia = analyse (invSong, inv.sampleRate);
    int slashG = 0, slashF = 0;
    for (const auto& span : ia.chords)
    {
        slashG += span.chord.root == 7 && span.chord.bass == 11 ? 1 : 0;
        slashF += span.chord.root == 5 && span.chord.bass == 9 ? 1 : 0;
    }
    CHECK (slashG >= 3);
    CHECK (slashF >= 3);
}


TEST_CASE ("Pulsos: posición en pulsos y alinear dos canciones (también al doble o a la mitad)")
{
    std::vector<double> other, own, half;
    for (int k = 0; k < 64; ++k)
    {
        other.push_back (0.3 + 0.5 * k);       // 120 BPM
        own.push_back (0.1 + 0.5 * k);         // 120 BPM, otra fase
        half.push_back (0.2 + 1.0 * k);        // 60 BPM: un pulso cada dos de la otra
    }
    CHECK_NEAR (beatIndexAt (other, 0.3), 0.0, 1e-12);
    CHECK_NEAR (beatIndexAt (other, 1.55), 2.5, 1e-12);
    CHECK_NEAR (beatIndexAt (other, 0.05), -0.5, 1e-12);       // antes de la rejilla, con su periodo
    CHECK_NEAR (beatTimeAt (other, 2.5), 1.55, 1e-12);
    CHECK_NEAR (beatTimeAt (other, beatIndexAt (other, 40.0)), 40.0, 1e-9);

    // Misma velocidad: la otra va a un cuarto de pulso (10,425 s); la propia se mueve lo mínimo
    const double aligned = phaseAlignedPosition (other, 10.425, own, 5.0, 1.0);
    CHECK_NEAR (beatIndexAt (own, aligned) - std::floor (beatIndexAt (own, aligned)), 0.25, 1e-9);
    CHECK (std::abs (aligned - 5.0) <= 0.25 + 1e-9);

    // La propia a la mitad: un pulso suyo son dos de la otra. La fase sale de los pulsos de la otra
    // contados de dos en dos (pulso 20,25 de la otra -> 10,125 propios)
    const double h = phaseAlignedPosition (other, beatTimeAt (other, 20.25), half, 7.0, 0.5);
    const double hi = beatIndexAt (half, h);
    CHECK_NEAR (hi - std::floor (hi), 0.125, 1e-9);
    CHECK (std::abs (h - 7.0) <= 0.5 + 1e-9);
    // Y al revés: la propia al doble (dos pulsos por cada uno de la otra)
    const double d = phaseAlignedPosition (half, beatTimeAt (half, 3.3), other, 12.0, 2.0);
    const double di = beatIndexAt (other, d);
    CHECK_NEAR (di - std::floor (di), 0.6, 1e-9);

    // Sin rejilla: no se mueve
    CHECK_NEAR (phaseAlignedPosition ({}, 1.0, own, 3.0, 1.0), 3.0, 1e-12);
}

TEST_CASE ("Análisis: con el tempo esperado no sale la mitad, y los candidatos traen los dos")
{
    // Trap: bombo y caja a medio tiempo (142 BPM que suenan a 71), con charles a corcheas
    constexpr double sampleRate = 44100.0, bpm = 142.0;
    std::vector<float> audio (static_cast<size_t> (sampleRate * 24.0));
    const auto hit = [&] (double beat, float level, double hz, float decay)
    {
        const auto at = static_cast<size_t> (beat * 60.0 / bpm * sampleRate);
        for (size_t k = 0; k < 6000 && at + k < audio.size(); ++k)
            audio[at + k] += level * std::exp (-static_cast<float> (k) / decay) * static_cast<float> (std::sin (2.0 * std::numbers::pi * hz * static_cast<double> (k) / sampleRate));
    };
    for (int bar = 0; bar < 14; ++bar)
    {
        hit (bar * 4.0, 0.8f, 55.0, 2500.0f);
        hit (bar * 4.0 + 2.0, 0.7f, 900.0, 900.0f);
        for (int e = 0; e < 8; ++e)
            hit (bar * 4.0 + e * 0.5, 0.12f, 7000.0, 250.0f);
    }
    const float* ch[1] = { audio.data() };
    const auto free = analyseSong (ch, 1, audio.size(), sampleRate);
    CHECK (free.tempoCandidates.size() >= 2);
    bool fast = false;
    for (const auto& c : free.tempoCandidates)
        fast = fast || std::abs (c.bpm - bpm) < 2.0;
    CHECK (fast);
    SongAnalysisOptions options;
    options.expectedBpm = 140.0;
    options.expectedKey = Key { 9, true };
    const auto guided = analyseSong (ch, 1, audio.size(), sampleRate, options);
    CHECK_NEAR (guided.bpm, bpm, 0.1);
    CHECK (guided.key.key == options.expectedKey);
}
