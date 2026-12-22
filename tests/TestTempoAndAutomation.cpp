#include "TestFramework.h"
#include "dsp/DelayLine.h"
#include "studio/Automation.h"
#include "studio/MidiSequence.h"
#include "studio/TempoMap.h"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace amt::studio;

namespace
{
    constexpr auto linear = AutomationShape::linear, stepped = AutomationShape::stepped;
}

TEST_CASE ("Tempo: con un solo tempo, compases y tiempos como siempre")
{
    const double sr = 48000.0;   // 120 bpm -> 24000 muestras por tiempo
    const TempoMap map (120.0, 4);
    auto is = [&] (std::int64_t sample, std::int64_t bar, int beat)
    {
        const auto bb = map.barBeatAt (sample, sr);
        return bb.bar == bar && bb.beat == beat;
    };
    CHECK (is (0, 1, 1));
    CHECK (is (24000 * 5, 2, 2));
    CHECK (is (24000 * 5 - 1, 2, 1));
    CHECK (is (-1, 0, 4));              // cuenta previa
    CHECK (is (-24000 * 4, 0, 1));
    CHECK (map.barStartAt (24000 * 6 + 10, sr) == 24000 * 4);
    CHECK (map.isConstant() && ! map.hasMeterChanges());
}

TEST_CASE ("Tempo: cambios de tempo y de compas dentro de la cancion")
{
    // 2 compases de 4/4 a 120 (4 s), 2 de 3/4 a 60 (6 s) y el resto de 4/4 a 240
    const TempoMap map (120.0, 4, { { 5, 240.0, 4 }, { 3, 60.0, 3 } });
    CHECK (map.getChanges().size() == 2 && map.getChanges()[0].bar == 3);
    CHECK (map.hasMeterChanges());
    CHECK_NEAR (map.beatOfBar (3), 8.0, 1e-12);
    CHECK_NEAR (map.beatOfBar (5), 14.0, 1e-12);
    CHECK_NEAR (map.secondsOfBar (3), 4.0, 1e-12);
    CHECK_NEAR (map.secondsOfBar (5), 10.0, 1e-12);
    CHECK_NEAR (map.secondsOfBar (6), 11.0, 1e-12);
    CHECK_NEAR (map.bpmAtSeconds (3.999), 120.0, 1e-12);
    CHECK_NEAR (map.bpmAtSeconds (4.0), 60.0, 1e-12);
    CHECK (map.beatsPerBarOfBar (4) == 3 && map.beatsPerBarOfBar (5) == 4);
    // Ida y vuelta en toda la canción, y antes del principio
    for (double beat = -6.0; beat < 40.0; beat += 0.37)
    {
        CHECK_NEAR (map.beatAtSeconds (map.secondsAtBeat (beat)), beat, 1e-9);
        CHECK_NEAR (map.beatOfFractionalBar (map.fractionalBar (beat)), beat, 1e-9);
    }
    const auto bb = map.barBeatAt (static_cast<std::int64_t> (48000 * 9.0), 48000.0);   // 5 pulsos de 3/4 dentro
    CHECK (bb.bar == 4 && bb.beat == 3);

    // Rejilla: cada compás empieza de nuevo
    CHECK_NEAR (map.snapBeat (10.8, 2.0), 11.0, 1e-9);       // el 3/4 termina antes que la rejilla de 2
    CHECK_NEAR (map.snapBeat (9.2, 0.5), 9.0, 1e-9);
    CHECK_NEAR (map.snapBeat (12.9, 0.0), 14.0, 1e-9);       // compases enteros

    // Los que no valen o no cambian nada se quitan
    const TempoMap clean (100.0, 4, { { 1, 50.0, 4 }, { 4, 100.0, 4 }, { 6, 9000.0, 99 }, { 8, std::nan (""), 4 }, { 8, 90.0, 4 } });
    CHECK (clean.getChanges().size() == 2);
    CHECK (clean.getChanges()[0] == (TempoChange { 6, 300.0, 12 }));
    CHECK (clean.getChanges()[1] == (TempoChange { 8, 90.0, 4 }));
}

TEST_CASE ("Tempo: el metronomo da cada pulso una vez, tambien al cruzar un cambio")
{
    const double sr = 44100.0;
    const TempoMap map (97.0, 4, { { 2, 133.7, 3 }, { 4, 61.3, 5 } });
    for (const int block : { 64, 441, 512, 2048 })
    {
        std::vector<std::int64_t> beats;
        std::vector<bool> accents;
        const auto start = map.sampleAtBeat (-6.0, sr);
        const auto end = map.sampleAtBeat (20.0, sr);
        for (auto pos = start; pos < end; pos += block)
            map.forEachBeat (pos, block, sr, [&] (int offset, bool bar)
            {
                if (pos + offset < end)
                {
                    beats.push_back (pos + offset);
                    accents.push_back (bar);
                }
            });
        CHECK (beats.size() == 26);
        for (size_t i = 0; i < beats.size() && i < 26; ++i)
        {
            const int beat = static_cast<int> (i) - 6;
            CHECK (beats[i] == map.sampleAtBeat (beat, sr));
            const bool bar = beat == -4 || beat == 0 || beat == 4 || beat == 7 || beat == 10 || beat == 15;
            CHECK (accents[i] == bar);
        }
    }
}

TEST_CASE ("Tempo: el tramo de cada bloque encaja con el siguiente")
{
    const double sr = 48000.0;
    const TempoMap map (90.0, 4, { { 2, 141.0, 4 } });
    const auto change = map.sampleAtBeat (4.0, sr);
    int found = 0;
    for (std::int64_t pos = 0; pos < change + 4096; pos += 480)
    {
        const auto span = map.spanAt (pos, 480, sr);
        CHECK_NEAR (span.beat, map.beatAt (pos, sr), 0.0);
        if (span.changeOffset >= 0)
        {
            ++found;
            CHECK (std::abs (pos + span.changeOffset - change) <= 1);
            CHECK_NEAR (span.changeBeat, 4.0, 1e-12);
            CHECK_NEAR (span.samplesPerBeatAfter, sr * 60.0 / 141.0, 1e-9);
        }
    }
    CHECK (found == 1);
}

TEST_CASE ("MIDI: exportar una toma lleva los cambios de tempo y al leerla suena igual")
{
    const TempoMap map (120.0, 4, { { 2, 60.0, 3 } });
    MidiSequence seq;
    seq.length = 6.0;
    seq.notes = { { 0.0, 0.5, 60, 100 }, { 0.75, 0.5, 62, 90 }, { 3.5, 1.0, 64, 80 } };
    // La toma empieza en el segundo 1: el cambio (segundo 2) cae en su segundo 1
    const auto bytes = writeSequenceMidi (seq, map, 1.0, 0);
    int tempos = 0, meters = 0;
    for (size_t i = 0; i + 2 < bytes.size(); ++i)
    {
        tempos += bytes[i] == 0xff && bytes[i + 1] == 0x51 && bytes[i + 2] == 3 ? 1 : 0;
        meters += bytes[i] == 0xff && bytes[i + 1] == 0x58 && bytes[i + 2] == 4 ? 1 : 0;
    }
    CHECK (tempos == 2 && meters == 2);
    MidiSequence back;
    std::string error;
    CHECK (readSequenceMidi (bytes.data(), bytes.size(), back, error));
    CHECK (back.notes.size() == 3);
    for (size_t i = 0; i < back.notes.size() && i < 3; ++i)
    {
        CHECK_NEAR (back.notes[i].start, seq.notes[i].start, 1e-3);
        CHECK_NEAR (back.notes[i].length, seq.notes[i].length, 2e-3);
    }
    CHECK_NEAR (back.length, 6.0, 2e-3);
}

TEST_CASE ("Automatizacion: valor de la curva, con rampa y a saltos")
{
    const std::vector<AutomationPoint> p { { 100, 0.0f }, { 200, 1.0f }, { 400, 0.5f } };
    CHECK_NEAR (automationValueAt (p, linear, 0), 0.0, 1e-7);
    CHECK_NEAR (automationValueAt (p, linear, 150), 0.5, 1e-7);
    CHECK_NEAR (automationValueAt (p, linear, 300), 0.75, 1e-7);
    CHECK_NEAR (automationValueAt (p, linear, 9999), 0.5, 1e-7);
    CHECK_NEAR (automationValueAt (p, stepped, 199), 0.0, 1e-7);
    CHECK_NEAR (automationValueAt (p, stepped, 200), 1.0, 1e-7);
}

TEST_CASE ("Automatizacion: las frecuencias van en octavas, y con la recta exacta sobran los puntos")
{
    constexpr auto logarithmic = AutomationShape::logarithmic;
    std::vector<AutomationPoint> p { { 0, 100.0f }, { 1000, 6400.0f } };
    CHECK_NEAR (automationValueAt (p, logarithmic, 500), 800.0, 0.01);
    std::vector<AutomationPoint> dense;
    for (int i = 0; i <= 50; ++i)
        dense.push_back ({ i * 20, automationValueAt (p, logarithmic, i * 20) });
    thinAutomation (dense, logarithmic, 0.001f);
    CHECK (dense.size() == 2);
    CHECK_NEAR (automationToUnit (logarithmic, 20.0f, 20000.0f, 632.4555f), 0.5, 1e-5);
    CHECK_NEAR (automationFromUnit (logarithmic, 20.0f, 20000.0f, 0.5), 632.4555, 0.01);
    CHECK_NEAR (automationFromUnit (stepped, 0.0f, 3.0f, 0.6), 2.0, 1e-6);
    CHECK_NEAR (automationToUnit (linear, -1.0f, 1.0f, 0.5f), 0.75, 1e-6);
}

TEST_CASE ("Automatizacion: escribir encima solo cambia el tramo escrito")
{
    std::vector<AutomationPoint> p { { 0, 0.0f }, { 1000, 1.0f } };
    std::vector<AutomationPoint> written;
    for (int i = 0; i <= 100; ++i)
        written.push_back ({ 400 + i, 0.9f });
    writeAutomation (p, linear, 400, 500, written, 0.001f);
    CHECK_NEAR (automationValueAt (p, linear, 200), 0.2, 1e-6);
    CHECK_NEAR (automationValueAt (p, linear, 399), 0.399, 1e-6);
    CHECK_NEAR (automationValueAt (p, linear, 400), 0.9, 1e-6);
    CHECK_NEAR (automationValueAt (p, linear, 500), 0.9, 1e-6);
    CHECK_NEAR (automationValueAt (p, linear, 1000), 1.0, 1e-6);
    CHECK_NEAR (automationValueAt (p, linear, 750), 0.75, 1e-6);      // al soltar, sigue la curva que había
    CHECK (p.size() == 6);           // los cien puntos iguales sobran

    // Si después no había nada, el mando se queda donde se dejó
    std::vector<AutomationPoint> last { { 0, 0.2f } };
    writeAutomation (last, linear, 400, 500, { { 400, 0.8f }, { 500, 0.6f } }, 0.001f);
    CHECK_NEAR (automationValueAt (last, linear, 300), 0.2, 1e-6);
    CHECK_NEAR (automationValueAt (last, linear, 9000), 0.6, 1e-6);

    // En una curva a saltos, lo de antes también se conserva
    std::vector<AutomationPoint> mute { { 800, 1.0f } };
    writeAutomation (mute, stepped, 100, 200, { { 100, 0.0f }, { 200, 0.0f } }, 0.0f);
    CHECK_NEAR (automationValueAt (mute, stepped, 50), 1.0, 1e-7);
    CHECK_NEAR (automationValueAt (mute, stepped, 150), 0.0, 1e-7);
    CHECK_NEAR (automationValueAt (mute, stepped, 800), 1.0, 1e-7);

    // La primera vez no inventa nada antes
    std::vector<AutomationPoint> fresh;
    writeAutomation (fresh, linear, 300, 300, { { 300, 0.7f } }, 0.001f);
    CHECK (fresh.size() == 1 && fresh[0].position == 300);
}

TEST_CASE ("Automatizacion: quitar e insertar tiempo la mueve con las tomas")
{
    const std::vector<AutomationPoint> ramp { { 0, 0.0f }, { 1000, 1.0f } };
    auto cut = ramp;
    removeAutomationTime (cut, linear, 200, 600);
    CHECK_NEAR (automationValueAt (cut, linear, 100), 0.1, 1e-3);
    CHECK_NEAR (automationValueAt (cut, linear, 200), 0.6, 1e-6);
    CHECK_NEAR (automationValueAt (cut, linear, 400), 0.8, 1e-6);
    CHECK (cut.back().position == 600);

    auto wide = ramp;
    insertAutomationTime (wide, linear, 500, 300);
    CHECK_NEAR (automationValueAt (wide, linear, 250), 0.25, 1e-6);
    CHECK_NEAR (automationValueAt (wide, linear, 650), 0.5, 1e-6);
    CHECK_NEAR (automationValueAt (wide, linear, 1050), 0.75, 1e-6);

    // Quitar hasta más allá del final deja el último valor
    auto all = ramp;
    removeAutomationTime (all, linear, 0, 5000);
    CHECK (all.size() == 1 && all[0].position == 0 && std::abs (all[0].value - 1.0f) < 1e-6f);
    // Quitar después de todos los puntos no cambia nada
    auto after = ramp;
    removeAutomationTime (after, linear, 2000, 3000);
    CHECK (after == ramp);
}

TEST_CASE ("Automatizacion: puntos sueltos, limites y limpieza")
{
    std::vector<AutomationPoint> p;
    CHECK (setAutomationPoint (p, 500, 0.5f) == 0);
    CHECK (setAutomationPoint (p, 100, 0.1f) == 0);
    CHECK (setAutomationPoint (p, 500, 0.6f) == 1);
    CHECK (p.size() == 2);
    moveAutomationPoint (p, 0, 9000, 0.2f);        // no pasa del siguiente
    CHECK (p[0].position == 499);

    AutomationLane lane;
    lane.min = -1.0f;
    lane.points = { { 50, 5.0f }, { 10, std::nanf ("") }, { -3, 0.0f }, { 20, -9.0f }, { 50, 0.25f } };
    cleanAutomation (lane);
    CHECK (lane.points.size() == 2);
    CHECK (lane.points[0] == (AutomationPoint { 20, -1.0f }));
    CHECK (lane.points[1] == (AutomationPoint { 50, 0.25f }));
}

TEST_CASE ("Linea de retardo: retrasa lo pedido y no corta entre bloques")
{
    amt::dsp::DelayLine line (1000);
    std::vector<float> out;
    int sample = 0;
    for (int block = 0; block < 20; ++block)
    {
        std::vector<float> l (97), r (97);
        for (size_t i = 0; i < l.size(); ++i, ++sample)
        {
            l[i] = static_cast<float> (sample);
            r[i] = -static_cast<float> (sample);
        }
        line.process (l.data(), r.data(), 97, 137);
        out.insert (out.end(), l.begin(), l.end());
        CHECK (r.back() == -l.back());
    }
    for (size_t i = 0; i < out.size(); ++i)
        CHECK (out[i] == (i < 137 ? 0.0f : static_cast<float> (i - 137)));
}

namespace
{
    /** La misma curva en [from, to) (menos en el hueco [skipFrom, skipTo)), con 'shift' de diferencia de posición. */
    double curveDifference (const std::vector<AutomationPoint>& a, const std::vector<AutomationPoint>& b, AutomationShape shape,
                            std::int64_t from, std::int64_t to, std::int64_t shift = 0)
    {
        double worst = 0.0;
        for (auto p = from; p < to; ++p)
            worst = std::max (worst, std::abs (static_cast<double> (automationValueAt (a, shape, p)) - automationValueAt (b, shape, p + shift)));
        return worst;
    }

    const std::vector<AutomationPoint> mixedCurve {
        { 100, 0.1f, AutomationSegment::curve, 0.6f }, { 1100, 0.9f, AutomationSegment::step, 0.0f },
        { 1500, 0.4f }, { 2000, 0.7f, AutomationSegment::curve, -0.8f }, { 3000, 0.2f } };
}

TEST_CASE ("Automatizacion: tramos rectos, doblados y en escalon")
{
    const std::vector<AutomationPoint> step { { 0, 0.2f, AutomationSegment::step, 0.0f }, { 100, 0.8f } };
    CHECK_NEAR (automationValueAt (step, linear, 99), 0.2, 1e-7);
    CHECK_NEAR (automationValueAt (step, linear, 100), 0.8, 1e-7);

    // De 0 a -20 dB doblada con ln(0,1): recta en decibelios
    const std::vector<AutomationPoint> decibels { { 0, 1.0f, AutomationSegment::curve, static_cast<float> (std::log (0.1) / automationMaxBend) }, { 1000, 0.1f } };
    for (const int i : { 0, 250, 500, 750, 1000 })
        CHECK_NEAR (20.0 * std::log10 (automationValueAt (decibels, linear, i)), -20.0 * i / 1000.0, 1e-3);

    for (const float bend : { -1.0f, -0.3f, 0.5f, 1.0f })
    {
        const std::vector<AutomationPoint> p { { 0, 0.0f, AutomationSegment::curve, bend }, { 1000, 1.0f } };
        CHECK ((automationValueAt (p, linear, 500) < 0.5f) == (bend > 0.0f));
        CHECK_NEAR (automationValueAt (p, linear, 999), 1.0, 0.01);
    }
}

TEST_CASE ("Automatizacion: partir, copiar, pegar y borrar tramos no cambia lo de fuera")
{
    for (const auto shape : { linear, AutomationShape::logarithmic })
    {
        auto split = mixedCurve;
        for (const int at : { 50, 600, 1300, 2500, 2700, 4000 })
            splitAutomation (split, shape, at);
        CHECK (split.size() == mixedCurve.size() + 6);
        CHECK (curveDifference (mixedCurve, split, shape, 0, 4500) < 2.0e-6);

        const auto part = copyAutomationRange (mixedCurve, shape, 600, 2600);
        REQUIRE (part.size() >= 4);
        CHECK (part.front().position == 0 && part.back().position == 1999);
        auto pasted = mixedCurve;
        pasteAutomationRange (pasted, shape, 5000, 2000, part);
        CHECK (curveDifference (mixedCurve, pasted, shape, 0, 5000) < 2.0e-6);
        CHECK (curveDifference (mixedCurve, pasted, shape, 600, 2600, 4400) < 2.0e-6);
        CHECK (curveDifference (mixedCurve, pasted, shape, 7000, 8000) < 2.0e-6);
        // Encima de lo que ya había
        auto over = mixedCurve;
        pasteAutomationRange (over, shape, 1000, 500, copyAutomationRange (mixedCurve, shape, 2000, 2500));
        CHECK (curveDifference (mixedCurve, over, shape, 0, 1000) < 2.0e-6);
        CHECK (curveDifference (mixedCurve, over, shape, 2000, 2500, -1000) < 2.0e-6);
        CHECK (curveDifference (mixedCurve, over, shape, 1500, 3500) < 2.0e-6);

        auto erased = mixedCurve;
        eraseAutomationRange (erased, shape, 900, 2500);
        CHECK (curveDifference (mixedCurve, erased, shape, 0, 900) < 2.0e-6);
        CHECK (curveDifference (mixedCurve, erased, shape, 2500, 3500) < 2.0e-6);
        CHECK (std::none_of (erased.begin(), erased.end(), [] (const auto& p) { return p.position > 900 && p.position < 2500; }));
        eraseAutomationRange (erased, shape, 0, 9000);
        CHECK (erased.empty());

        // Insertar y quitar el mismo tiempo deja la curva como estaba, también en medio de un tramo doblado
        auto moved = mixedCurve;
        insertAutomationTime (moved, shape, 2500, 700);
        CHECK (curveDifference (mixedCurve, moved, shape, 0, 2500) < 2.0e-6);
        CHECK (curveDifference (mixedCurve, moved, shape, 2500, 3500, 700) < 2.0e-6);
        removeAutomationTime (moved, shape, 2500, 3200);
        CHECK (curveDifference (mixedCurve, moved, shape, 0, 3500) < 2.0e-6);

        auto written = mixedCurve;
        writeAutomation (written, shape, 2300, 2400, { { 2300, 0.5f }, { 2400, 0.5f } }, 0.0f);
        CHECK (curveDifference (mixedCurve, written, shape, 0, 2300) < 2.0e-6);
        CHECK (curveDifference (mixedCurve, written, shape, 2401, 3500) < 2.0e-6);
        CHECK_NEAR (automationValueAt (written, shape, 2350), 0.5, 1e-6);
    }
}
