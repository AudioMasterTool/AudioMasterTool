// La mesa del estudio: buses, envíos, compensación de caminos, automatización, tempo, congelar y deshacer.
#include "TestFramework.h"
#include "fx/EffectChain.h"
#include "studio/ProjectPackage.h"
#include "studio/StudioEngine.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

using namespace amt;
using studio::AutomationId;
using studio::AutomationTarget;

namespace
{
    constexpr double rate = 48000.0;
    constexpr int block = 512;
    constexpr auto linear = studio::AutomationShape::linear;
    constexpr int master = studio::StudioEngine::masterIndex;

    const AutomationId volumeId { AutomationTarget::volume, 0, {} };
    const AutomationId panId { AutomationTarget::pan, 0, {} };
    const AutomationId muteId { AutomationTarget::mute, 0, {} };

    struct Desk
    {
        studio::StudioEngine st;
        juce::File folder = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                .getChildFile ("amt-pruebas-mesa").getNonexistentSibling();
        std::vector<float> left, right;

        Desk()
        {
            st.prepare (rate, block, 0, 0);
            CHECK (st.newProject (folder).isEmpty());
            while (st.getNumTracks() > 0)
                st.removeTrack (0);
            st.setClickEnabled (false);
            st.setCountInBars (0);
            st.setPanLaw (studio::PanLaw::balance);
        }
        ~Desk() { folder.deleteRecursively(); }

        /** Pista con el audio de 'fn' (igual en los dos canales), a 0 dB. */
        int add (const juce::String& name, int samples, const std::function<float (int)>& fn)
        {
            juce::AudioBuffer<float> b (2, samples);
            for (int i = 0; i < samples; ++i)
                for (int ch = 0; ch < 2; ++ch)
                    b.setSample (ch, i, fn (i));
            const auto file = folder.getChildFile (name + ".wav").getNonexistentSibling();
            CHECK (studio::writeWav (file, b, rate, true).isEmpty());
            const int t = st.addTrack (name, studio::TrackSource::none, 0, false);
            CHECK (t >= 0 && st.importAudio (t, file, 0).isEmpty());
            st.getControls (t).volume.store (1.0f);
            return t;
        }
        int addConstant (const juce::String& name, float value, double seconds = 2.0)
        {
            return add (name, static_cast<int> (seconds * rate), [value] (int) { return value; });
        }
        int addBus (const juce::String& name)
        {
            const int t = st.addBus (name);
            CHECK (t >= 0);
            st.getControls (t).volume.store (1.0f);
            return t;
        }
        int id (int track) const { return st.getTrack (track).id; }

        void run (int blocks)
        {
            std::vector<float> l (block), r (block);
            float* outputs[2] = { l.data(), r.data() };
            for (int b = 0; b < blocks; ++b)
            {
                std::fill (l.begin(), l.end(), 0.0f);
                std::fill (r.begin(), r.end(), 0.0f);
                st.beginBlock (block);
                st.process (nullptr, 0, {}, outputs, 2, block);
                left.insert (left.end(), l.begin(), l.end());
                right.insert (right.end(), r.begin(), r.end());
            }
        }
        /** Lo que suena al reproducir desde el principio. */
        const std::vector<float>& playFromStart (int blocks)
        {
            st.stop();
            st.locate (0);
            run (4);
            left.clear();
            right.clear();
            st.play();
            run (blocks);
            st.stop();
            return left;
        }
        std::vector<float> read (const juce::File& file, int channel = 0) const
        {
            juce::AudioFormatManager formats;
            formats.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
            if (reader == nullptr)
                return {};
            juce::AudioBuffer<float> b (2, static_cast<int> (reader->lengthInSamples));
            reader->read (&b, 0, b.getNumSamples(), 0, true, true);
            return { b.getReadPointer (channel), b.getReadPointer (channel) + b.getNumSamples() };
        }
        std::vector<float> mixdown (int channel = 0)
        {
            const auto file = folder.getChildFile ("mezcla.wav");
            file.deleteFile();
            studio::StudioEngine::ExportOptions options;
            options.bitDepth = 32;
            CHECK (st.exportMix (file, {}, options, nullptr).isEmpty());
            return read (file, channel);
        }
        fx::ChainSlot* pedal (fx::EffectChain& chain, const char* type)
        {
            chain.insert (chain.size(), fx::createBuiltinSlot (juce::String (type)));
            return chain.getSlot (chain.size() - 1);
        }
        void set (fx::ChainSlot* slot, const char* param, float value) { slot->setAutomatable (slot->automatableIndex (param), value); }
    };

    bool close (float a, float b, float tolerance = 1.0e-4f) { return std::abs (a - b) <= tolerance; }

    float worstDifference (const std::vector<float>& a, const std::vector<float>& b)
    {
        float worst = 0.0f;
        for (size_t i = 0; i < std::max (a.size(), b.size()); ++i)
            worst = std::max (worst, std::abs ((i < a.size() ? a[i] : 0.0f) - (i < b.size() ? b[i] : 0.0f)));
        return worst;
    }

    float noise (int i)
    {
        auto x = static_cast<std::uint32_t> (i) * 2654435761u;
        x ^= x >> 15;
        x *= 2246822519u;
        x ^= x >> 13;
        return static_cast<float> (x & 0xffff) / 65536.0f - 0.5f;
    }
}

TEST_CASE ("Buses: la salida por un bus, los envíos antes y después del volumen, y el silencio")
{
    Desk d;
    const int a = d.addConstant ("a", 0.4f), bus = d.addBus ("grupo");
    d.st.getControls (a).volume.store (0.5f);
    REQUIRE (d.st.setTrackOutput (a, d.id (bus)));
    CHECK (close (d.playFromStart (40).back(), 0.2f));
    d.st.getControls (bus).volume.store (0.25f);
    CHECK (close (d.playFromStart (40).back(), 0.05f));

    // Directa al máster y, además, un envío después del volumen: 0,2 + 0,2 * 0,5 * 0,25
    REQUIRE (d.st.setTrackOutput (a, 0));
    REQUIRE (d.st.addSend (a, d.id (bus)) == 0);
    CHECK (close (d.playFromStart (40).back(), 0.225f));
    d.st.setSendPreFader (a, d.id (bus), true);           // antes del volumen: 0,2 + 0,4 * 0,5 * 0,25
    CHECK (close (d.playFromStart (40).back(), 0.25f));
    d.st.getControls (a).mute.store (true);               // el silencio calla también sus envíos
    CHECK (close (d.playFromStart (40).back(), 0.0f));
    d.st.getControls (a).mute.store (false);
    d.st.getControls (bus).mute.store (true);
    CHECK (close (d.playFromStart (40).back(), 0.2f));

    // Quitar el bus deja la pista en el máster, y deshacer lo devuelve todo
    d.st.getControls (bus).mute.store (false);
    REQUIRE (d.st.setTrackOutput (a, d.id (bus)));
    const int busId = d.id (bus);
    d.st.removeTrack (bus);
    CHECK (d.st.getTrack (a).outputBus == 0 && d.st.getTrack (a).sends.empty());
    CHECK (close (d.playFromStart (40).back(), 0.2f));
    REQUIRE (d.st.undo());
    CHECK (d.st.getTrack (a).outputBus == busId && d.st.getTrack (a).sends.size() == 1);
}

TEST_CASE ("Buses: el solo deja pasar el camino entero y nada más")
{
    Desk d;
    const int a = d.addConstant ("a", 0.1f), b = d.addConstant ("b", 0.2f);
    const int group = d.addBus ("grupo"), wet = d.addBus ("reverb");
    REQUIRE (d.st.setTrackOutput (a, d.id (group)));
    REQUIRE (d.st.addSend (a, d.id (wet)) >= 0 && d.st.addSend (b, d.id (wet)) >= 0);     // a 0,5
    auto level = [&d] { return d.playFromStart (40).back(); };
    CHECK (close (level(), 0.1f + 0.2f + 0.05f + 0.1f));

    auto solo = [&d] (int t, bool on) { d.st.getControls (t).solo.store (on); };
    solo (a, true);                    // a por su grupo, y su parte de la reverb
    CHECK (close (level(), 0.1f + 0.05f));
    solo (a, false);
    solo (group, true);                // el grupo con lo que lleva dentro (la reverb no)
    CHECK (close (level(), 0.1f));
    solo (group, false);
    solo (wet, true);                  // solo la reverb, con lo que le mandan todas
    CHECK (close (level(), 0.05f + 0.1f));
    solo (b, true);
    CHECK (close (level(), 0.2f + 0.05f + 0.1f));
}

TEST_CASE ("Buses: no se pueden cerrar círculos, tampoco pasando por un sidechain")
{
    Desk d;
    const int a = d.addConstant ("a", 0.1f), x = d.addBus ("x"), y = d.addBus ("y"), z = d.addBus ("z");
    REQUIRE (d.st.setTrackOutput (x, d.id (y)));
    CHECK (! d.st.setTrackOutput (y, d.id (x)));
    CHECK (! d.st.setTrackOutput (y, d.id (y)));
    REQUIRE (d.st.addSend (y, d.id (z)) >= 0);
    CHECK (d.st.addSend (z, d.id (x)) < 0);
    CHECK (! d.st.setTrackOutput (x, d.id (a)));             // no es un bus
    auto* slot = d.pedal (d.st.getChain (x), "sidechain");
    slot->setKeyTrack (d.id (a));
    CHECK (d.st.sidechainWouldLoop (x, d.id (y)) && d.st.sidechainWouldLoop (x, d.id (z)));
    CHECK (! d.st.sidechainWouldLoop (z, d.id (a)));
    CHECK (d.st.clipsLocked (x).isNotEmpty() && d.st.clipsLocked (a).isEmpty());

    // En un proyecto editado a mano se quitan al abrirlo
    REQUIRE (d.st.saveProject().isEmpty());
    const auto file = d.folder.getChildFile ("project.xml");
    auto xml = juce::XmlDocument::parse (file);
    REQUIRE (xml != nullptr);
    CHECK (xml->getIntAttribute ("version") == 2);
    for (auto* tx : xml->getChildWithTagNameIterator ("TRACK"))
        if (tx->getStringAttribute ("name") == "y")
            tx->setAttribute ("output", d.id (x));
    REQUIRE (xml->writeTo (file));
    REQUIRE (d.st.openProject (d.folder).isEmpty());
    int links = 0;
    for (int t = 0; t < d.st.getNumTracks(); ++t)
        links += d.st.getTrack (t).outputBus != 0 ? 1 : 0;
    CHECK (links == 1);
    d.playFromStart (10);
}

TEST_CASE ("Buses: con pedales que retrasan, todos los caminos llegan a la vez")
{
    for (const bool live : { true, false })
    {
        Desk d;
        auto impulse = [] (int i) { return i == 24000 ? 0.1f : 0.0f; };
        const int plain = d.add ("directa", 48000, impulse), through = d.add ("por bus", 48000, impulse), own = d.add ("con pedal", 48000, impulse);
        const int bus = d.addBus ("bus"), second = d.addBus ("bus 2");
        d.pedal (d.st.getChain (bus), "limiter");
        d.pedal (d.st.getChain (second), "limiter");
        d.pedal (d.st.getChain (own), "limiter");
        REQUIRE (d.st.getChain (bus).latencySamples() > 10);
        REQUIRE (d.st.setTrackOutput (through, d.id (bus)));
        REQUIRE (d.st.setTrackOutput (bus, d.id (second)));
        REQUIRE (d.st.addSend (plain, d.id (bus)) >= 0);
        d.st.getControls (plain).volume.store (1.0f);
        const auto out = live ? d.playFromStart (120) : d.mixdown();
        REQUIRE (out.size() > 24100);
        // directa 0,1 + su envío 0,05 + por bus 0,1 + con pedal 0,1, en la misma muestra
        CHECK (close (out[24000], 0.35f, 0.002f));
        float elsewhere = 0.0f;
        for (size_t i = 0; i < out.size(); ++i)
            if (i != 24000)
                elsewhere = std::max (elsewhere, std::abs (out[i]));
        CHECK (elsewhere < 0.002f);
    }
}

TEST_CASE ("Buses: las pistas por separado sumadas son la mezcla")
{
    Desk d;
    const int a = d.add ("a", 40000, [] (int i) { return 0.3f * noise (i); });
    const int b = d.add ("b", 30000, [] (int i) { return 0.3f * noise (i + 77777); });
    const int c = d.add ("c", 20000, [] (int i) { return 0.3f * noise (i + 555555); });
    const int group = d.addBus ("grupo"), wet = d.addBus ("reverb");
    d.pedal (d.st.getChain (wet), "reverb");
    d.pedal (d.st.getChain (group), "limiter");
    REQUIRE (d.st.setTrackOutput (a, d.id (group)) && d.st.setTrackOutput (b, d.id (group)));
    REQUIRE (d.st.addSend (b, d.id (wet)) >= 0 && d.st.addSend (c, d.id (wet)) >= 0);
    const auto mix = d.mixdown();
    juce::Array<juce::File> files;
    REQUIRE (d.st.exportStems (d.folder.getChildFile ("pistas"), {}, false, &files).isEmpty());
    CHECK (files.size() == 3);                 // grupo (a y b), c y la reverb
    std::vector<float> sum;
    for (const auto& f : files)
    {
        const auto part = d.read (f);
        sum.resize (std::max (sum.size(), part.size()), 0.0f);
        for (size_t i = 0; i < part.size(); ++i)
            sum[i] += part[i];
    }
    CHECK (worstDifference (sum, mix) < 2.0e-4f);
}

TEST_CASE ("Automatización: el volumen sigue la recta, igual en directo que al exportar")
{
    Desk d;
    const int a = d.addConstant ("a", 0.5f);
    REQUIRE (d.st.setAutomationPoints (a, volumeId, { { 0, 0.0f }, { 48000, 1.0f }, { 72000, 0.5f } }, "prueba"));
    CHECK (d.st.isAutomated (a, volumeId));
    const auto live = d.playFromStart (180);
    const auto file = d.mixdown();
    REQUIRE (live.size() > 90000 && file.size() > 90000);
    for (const auto* out : { &live, &file })
    {
        CHECK (close ((*out)[12000], 0.125f, 0.003f));
        CHECK (close ((*out)[36000], 0.375f, 0.003f));
        CHECK (close ((*out)[60000], 0.375f, 0.003f));
        CHECK (close ((*out)[90000], 0.25f, 0.001f));
        float step = 0.0f;
        for (size_t i = 2000; i < 90000; ++i)
            step = std::max (step, std::abs ((*out)[i] - (*out)[i - 1]));
        CHECK (step < 5.0e-5f);                // recta, sin escalones
    }

    // Parado, el mando enseña el valor del cursor
    d.st.locate (24000);
    d.run (2);
    CHECK (close (d.st.getControlValue (a, volumeId), 0.5f, 1.0e-3f));
    // Con la curva encendida, moverlo a mano no hace nada; apagada, sí
    d.st.moveControl (a, volumeId, 1.2f);
    d.run (1);
    CHECK (close (d.st.getControlValue (a, volumeId), 0.5f, 1.0e-3f));
    d.st.setAutomationEnabled (a, volumeId, false);
    d.st.moveControl (a, volumeId, 1.2f);
    d.run (1);
    CHECK (close (d.st.getControlValue (a, volumeId), 1.2f, 1.0e-3f));
}

TEST_CASE ("Automatización: silencio, panorama, envíos, máster y mandos de pedales")
{
    Desk d;
    const int a = d.addConstant ("a", 0.2f, 3.0), bus = d.addBus ("bus");
    REQUIRE (d.st.setAutomationPoints (a, muteId, { { 0, 0.0f }, { 24000, 1.0f }, { 48000, 0.0f } }, "prueba"));
    auto out = d.mixdown();
    CHECK (close (out[20000], 0.2f) && close (out[36000], 0.0f) && close (out[60000], 0.2f));

    REQUIRE (d.st.setAutomationPoints (a, muteId, {}, "quitar"));
    CHECK (! d.st.isAutomated (a, muteId));
    REQUIRE (d.st.setAutomationPoints (a, panId, { { 0, -1.0f }, { 60000, -1.0f }, { 60001, 1.0f } }, "prueba"));
    CHECK (close (d.mixdown (1)[30000], 0.0f) && close (d.mixdown (0)[90000], 0.0f));
    REQUIRE (d.st.setAutomationPoints (a, panId, {}, "quitar"));
    d.st.moveControl (a, panId, 0.0f);

    REQUIRE (d.st.addSend (a, d.id (bus)) >= 0);
    REQUIRE (d.st.setAutomationPoints (a, { AutomationTarget::send, d.id (bus), {} }, { { 0, 0.0f }, { 48000, 1.0f } }, "prueba"));
    out = d.mixdown();
    CHECK (close (out[24000], 0.3f, 0.002f) && close (out[80000], 0.4f));
    d.st.removeSend (a, d.id (bus));
    CHECK (d.st.getAutomation (a).empty());

    REQUIRE (d.st.setAutomationPoints (master, volumeId, { { 48000, 1.0f }, { 96000, 0.0f } }, "fundido"));
    out = d.mixdown();
    CHECK (close (out[40000], 0.2f) && close (out[72000], 0.1f, 0.002f) && close (out[100000], 0.0f));
    REQUIRE (d.st.setAutomationPoints (master, volumeId, {}, "quitar"));
    d.st.moveControl (master, volumeId, 1.0f);

    // Mando de un pedal, con otro detrás que retrasa: el cambio cae en su sitio de la canción
    auto& chain = d.st.getChain (a);
    auto* gain = d.pedal (chain, "utility");
    d.pedal (chain, "limiter");
    d.st.chainStructureChanged (a);
    const AutomationId gainId { AutomationTarget::pedal, gain->getUid(), "gain" };
    REQUIRE (d.st.describeAutomation (a, gainId).has_value());
    REQUIRE (d.st.setAutomationPoints (a, gainId, { { 48000, 0.0f }, { 48001, -20.0f } }, "prueba"));
    out = d.mixdown();
    CHECK (close (out[47000], 0.2f, 0.002f) && close (out[52000], 0.02f, 0.002f));

    // Quitar el pedal quita su curva; deshacerlo la devuelve
    d.st.beginMixerChange ({}, "Quitar pedal");
    chain.remove (0);
    d.st.chainStructureChanged (a);
    CHECK (d.st.getAutomation (a).empty());
    REQUIRE (d.st.undo());
    CHECK (d.st.getAutomation (a).size() == 1 && chain.size() == 2);
}

TEST_CASE ("Automatización: escribir moviendo el mando mientras suena, y parado")
{
    Desk d;
    const int a = d.addConstant ("a", 0.5f, 4.0);
    d.st.setAutomationWrite (true);
    d.st.locate (0);
    d.st.play();
    d.run (20);                                       // 10240 muestras
    d.st.beginControlGesture (a, volumeId);
    for (int i = 1; i <= 40; ++i)
    {
        d.st.moveControl (a, volumeId, 1.0f - 0.02f * static_cast<float> (i));
        CHECK (close (d.st.getControlValue (a, volumeId), 1.0f - 0.02f * static_cast<float> (i)));
        d.run (1);
    }
    d.run (20);                                       // quieto, con el ratón pulsado
    d.st.endControlGesture (a, volumeId);
    d.run (5);
    d.st.stop();
    const auto* lane = d.st.findAutomation (a, volumeId);
    REQUIRE (lane != nullptr);
    CHECK (lane->points.size() < 12);                 // una recta no necesita 40 puntos
    const auto at = [&lane] (int sample) { return studio::automationValueAt (lane->points, linear, sample); };
    CHECK (close (at (10240 + 20 * block), 0.6f, 0.03f));
    CHECK (close (at (10240 + 55 * block), 0.2f, 0.01f));
    const auto out = d.playFromStart (100);
    CHECK (close (out[10240 + 20 * block], 0.3f, 0.02f) && close (out[45000], 0.1f, 0.01f));

    // Parado: un punto en el cursor
    d.st.locate (150000);
    d.run (1);
    const auto before = d.st.findAutomation (a, volumeId)->points.size();
    d.st.beginControlGesture (a, volumeId);
    d.st.moveControl (a, volumeId, 0.9f);
    d.st.moveControl (a, volumeId, 0.8f);
    d.st.endControlGesture (a, volumeId);
    const auto& points = d.st.findAutomation (a, volumeId)->points;
    CHECK (points.back().position == 150000 && close (points.back().value, 0.8f));
    CHECK (points.size() <= before + 2);
    REQUIRE (d.st.undo());
    CHECK (d.st.findAutomation (a, volumeId)->points.size() == before);
    REQUIRE (d.st.undo());
    CHECK (d.st.findAutomation (a, volumeId) == nullptr);
    CHECK (close (d.st.getControlValue (a, volumeId), 1.0f));      // y el mando, donde estaba
}

TEST_CASE ("Automatización: escribir con el bucle dando vueltas no estropea lo de fuera")
{
    Desk d;
    const int a = d.addConstant ("a", 0.5f, 4.0);
    REQUIRE (d.st.setAutomationPoints (a, volumeId, { { 0, 0.3f }, { 100000, 0.3f } }, "prueba"));
    d.st.setLoopRange (block * 20, block * 40);
    d.st.setLoopEnabled (true);
    d.st.setAutomationWrite (true);
    d.st.locate (block * 20);
    d.st.play();
    d.run (15);
    d.st.beginControlGesture (a, volumeId);
    for (int i = 0; i < 12; ++i)                      // cruza la vuelta del bucle
    {
        d.st.moveControl (a, volumeId, 0.8f + 0.001f * static_cast<float> (i));
        d.run (1);
    }
    d.st.endControlGesture (a, volumeId);
    d.st.stop();
    const auto& p = d.st.findAutomation (a, volumeId)->points;
    const auto at = [&p] (int sample) { return studio::automationValueAt (p, linear, sample); };
    CHECK (close (at (block * 10), 0.3f) && close (at (block * 30), 0.3f));
    CHECK (at (block * 37) > 0.75f && at (block * 23) > 0.75f);
    CHECK (std::is_sorted (p.begin(), p.end(), [] (const auto& x, const auto& y) { return x.position < y.position; }));
}

TEST_CASE ("Proyecto nuevo: no hereda el volumen general ni la mezcla del anterior")
{
    Desk d;
    d.addConstant ("a", 0.1f);
    d.st.moveControl (master, volumeId, 0.3f);
    d.st.setTempoMap (studio::TempoMap (90.0, 3, { { 4, 120.0, 4 } }), "tempo");
    const auto other = d.folder.getSiblingFile (d.folder.getFileName() + "-otro");
    REQUIRE (d.st.newProject (other).isEmpty());
    CHECK (close (d.st.getMasterVolume(), 1.0f) && d.st.getTempoMap().isConstant() && d.st.getAutomation (master).empty());
    CHECK (! d.st.canUndo());
    d.st.closeProject();
    other.deleteRecursively();
}

TEST_CASE ("Deshacer: volúmenes, mandos y pedales, un paso por gesto")
{
    Desk d;
    const int a = d.addConstant ("a", 0.5f);
    auto& chain = d.st.getChain (a);
    auto* gain = d.pedal (chain, "utility");
    const AutomationId gainId { AutomationTarget::pedal, gain->getUid(), "gain" };

    d.st.beginControlGesture (a, volumeId);
    for (const float v : { 0.9f, 0.7f, 0.4f })
        d.st.moveControl (a, volumeId, v);
    d.st.endControlGesture (a, volumeId);
    d.st.beginControlGesture (a, volumeId);           // otro gesto con el mismo mando
    d.st.moveControl (a, volumeId, 0.2f);
    d.st.endControlGesture (a, volumeId);
    d.st.moveControl (a, gainId, -6.0f);
    d.st.moveControl (master, volumeId, 0.5f);
    d.st.beginMixerChange ({}, "Quitar pedal");
    chain.remove (0);
    d.st.chainStructureChanged (a);

    REQUIRE (d.st.undo());
    REQUIRE (chain.size() == 1);
    CHECK (chain.getSlot (0) == gain && close (d.st.getControlValue (a, gainId), -6.0f));
    REQUIRE (d.st.undo());
    CHECK (close (d.st.getMasterVolume(), 1.0f));
    REQUIRE (d.st.undo());
    CHECK (close (d.st.getControlValue (a, gainId), 0.0f));
    REQUIRE (d.st.undo());
    CHECK (close (d.st.getControlValue (a, volumeId), 0.4f));
    REQUIRE (d.st.undo());
    CHECK (close (d.st.getControlValue (a, volumeId), 1.0f));
    for (int i = 0; i < 5; ++i)
        REQUIRE (d.st.redo());
    CHECK (chain.size() == 0 && close (d.st.getMasterVolume(), 0.5f) && close (d.st.getControlValue (a, volumeId), 0.2f));
    d.playFromStart (10);
}

TEST_CASE ("Deshacer: cambiar la pedalera entera y volver, sonando")
{
    Desk d;
    const int a = d.addConstant ("a", 0.5f);
    auto& chain = d.st.getChain (a);
    d.set (d.pedal (chain, "utility"), "gain", -6.0206f);
    juce::XmlElement preset ("CHAIN");
    preset.addChildElement (fx::createBuiltinSlot (juce::String ("reverb"))->saveState().release());
    preset.addChildElement (fx::createBuiltinSlot (juce::String ("chorus"))->saveState().release());
    d.st.play();
    d.run (10);
    d.st.loadChainPreset (a, preset);
    CHECK (chain.size() == 2);
    d.run (10);
    REQUIRE (d.st.undo());
    d.run (10);
    CHECK (chain.size() == 1);
    d.st.stop();
    CHECK (close (d.playFromStart (40).back(), 0.25f, 0.001f));
}

TEST_CASE ("Congelar: suena lo mismo, sin pedales, y se puede volver atrás")
{
    Desk d;
    const int a = d.add ("a", 40000, [] (int i) { return 0.3f * noise (i); });
    const int bus = d.addBus ("bus");
    auto& chain = d.st.getChain (a);
    auto* gain = d.pedal (chain, "utility");
    d.pedal (chain, "limiter");
    d.pedal (chain, "reverb");
    d.pedal (d.st.getChain (bus), "limiter");
    d.st.chainStructureChanged (a);
    REQUIRE (d.st.setTrackOutput (a, d.id (bus)));
    REQUIRE (d.st.setAutomationPoints (a, { AutomationTarget::pedal, gain->getUid(), "gain" }, { { 0, -12.0f }, { 30000, 0.0f } }, "prueba"));
    REQUIRE (d.st.setAutomationPoints (a, volumeId, { { 0, 1.0f }, { 40000, 0.5f } }, "prueba"));
    const auto before = d.mixdown();

    studio::StudioEngine::FrozenRender render;
    REQUIRE (d.st.renderFrozen (a, {}, render).isEmpty());
    REQUIRE (d.st.applyFrozen (render).isEmpty());
    CHECK (d.st.getTrack (a).isFrozen());
    CHECK (d.st.canFreeze (a).isNotEmpty() && d.st.canFreeze (bus).isNotEmpty());
    const auto frozen = d.mixdown();
    CHECK (worstDifference (before, frozen) < 2.0e-4f);

    // Las tomas y los pedales no se tocan
    CHECK (! d.st.splitClip (a, 0, 20000));
    d.st.deleteClip (a, 0);
    CHECK (d.st.getTrack (a).clips.size() == 1);
    CHECK (! d.st.eraseRange (a, a, 0, 1000, "borrar"));

    // Se guarda y se abre congelada
    REQUIRE (d.st.saveProject().isEmpty());
    REQUIRE (d.st.openProject (d.folder).isEmpty());
    CHECK (d.st.getTrack (a).isFrozen());
    CHECK (worstDifference (before, d.mixdown()) < 2.0e-4f);

    // Quitar tiempo mueve también lo congelado
    REQUIRE (d.st.removeTime (0, 10000));
    CHECK (d.st.getTrack (a).frozenClips.front().offset == 10000);
    REQUIRE (d.st.undo());

    REQUIRE (d.st.unfreeze (a));
    CHECK (worstDifference (before, d.mixdown()) < 2.0e-4f);

    // Si falta el audio congelado, se abre descongelada y avisa
    REQUIRE (d.st.undo());
    REQUIRE (d.st.saveProject().isEmpty());
    d.st.getClip (d.st.getTrack (a).frozenClips.front().clipId)->file.deleteFile();
    CHECK (d.st.openProject (d.folder).isNotEmpty());
    CHECK (! d.st.getTrack (a).isFrozen() && d.st.getTrack (a).clips.size() == 1);
    CHECK (worstDifference (before, d.mixdown()) < 2.0e-4f);
}

TEST_CASE ("Congelar: una pista MIDI y cancelar a medias")
{
    Desk d;
    const int m = d.st.addTrack ("midi", studio::TrackSource::midi, 0, false);
    REQUIRE (m >= 0 && d.st.addMidiClip (m, 4800, 48000) == 0);
    studio::MidiSequence seq;
    seq.length = 1.0;
    seq.notes = { { 0.0, 0.4, 60, 100 }, { 0.5, 0.3, 67, 90 } };
    REQUIRE (d.st.replaceClipMidi (m, d.st.getTrack (m).clips[0].clipId, seq, "notas").isEmpty());
    const auto before = d.mixdown();

    const auto audioFiles = [&d] { return d.folder.getChildFile ("Audio").findChildFiles (juce::File::findFiles, false, "*.wav").size(); };
    const int files = audioFiles();
    studio::StudioEngine::FrozenRender render;
    CHECK (d.st.renderFrozen (m, [] (double x) { return x < 0.3; }, render).isNotEmpty());
    CHECK (render.clip == nullptr && audioFiles() == files && ! d.st.isExporting());

    REQUIRE (d.st.renderFrozen (m, {}, render).isEmpty());
    REQUIRE (d.st.applyFrozen (render).isEmpty());
    CHECK (worstDifference (before, d.mixdown()) < 2.0e-4f);
    // Con las notas siguiendo al tempo, congelada no se puede cambiar: lo dice y no cambia nada
    CHECK (d.st.getMidiFollowsTempo());
    CHECK (d.st.setTempoMap (studio::TempoMap (150.0, 4), "tempo").isNotEmpty());
    CHECK_NEAR (d.st.getTempo(), 100.0, 1e-9);
}

TEST_CASE ("Tempo: las notas, los marcadores y el bucle siguen al tempo; el audio no")
{
    Desk d;
    const int audio = d.addConstant ("audio", 0.1f, 6.0);
    const int m = d.st.addTrack ("midi", studio::TrackSource::midi, 0, false);
    d.st.setTempo (120.0);
    // Compás 3 (segundo 4), un compás, con una nota en el segundo pulso
    REQUIRE (d.st.addMidiClip (m, 4 * 48000, 2 * 48000) == 0);
    studio::MidiSequence seq;
    seq.length = 2.0;
    seq.notes = { { 0.5, 0.25, 60, 100 } };
    REQUIRE (d.st.replaceClipMidi (m, d.st.getTrack (m).clips[0].clipId, seq, "notas").isEmpty());
    REQUIRE (d.st.splitClip (m, 0, 4 * 48000 + 12000));      // con la segunda parte recortada
    d.st.addMarker (4 * 48000, "estribillo");
    d.st.setLoopRange (4 * 48000, 6 * 48000);

    // El compás 2 va a la mitad (4 s en vez de 2): el 3 empieza en el segundo 6
    REQUIRE (d.st.setTempoMap (studio::TempoMap (120.0, 4, { { 2, 60.0, 4 }, { 3, 240.0, 4 } }), "tempo").isEmpty());
    const auto& clips = d.st.getTrack (m).clips;
    REQUIRE (clips.size() == 2);
    CHECK (clips[0].start == 6 * 48000 && clips[0].length == 6000);
    CHECK (clips[1].start == 6 * 48000 + 6000 && clips[1].offset == 6000 && clips[1].length == 42000);
    const auto data = d.st.getClip (clips[1].clipId);
    REQUIRE (data != nullptr && data->midi->notes.size() == 1);
    CHECK_NEAR (data->midi->notes[0].start, 0.25, 1e-9);
    CHECK_NEAR (data->midi->notes[0].length, 0.125, 1e-9);
    CHECK (d.st.getMarkers().front().position == 6 * 48000);
    CHECK (d.st.getLoopStart() == 6 * 48000 && d.st.getLoopEnd() == 7 * 48000);
    CHECK (d.st.getTrack (audio).clips[0].start == 0 && d.st.getTrack (audio).clips[0].length == 6 * 48000);

    // Se guarda y vuelve igual
    REQUIRE (d.st.saveProject().isEmpty());
    REQUIRE (d.st.openProject (d.folder).isEmpty());
    CHECK (d.st.getTempoMap() == studio::TempoMap (120.0, 4, { { 2, 60.0, 4 }, { 3, 240.0, 4 } }));
    CHECK (d.st.getTrack (m).clips[0].start == 6 * 48000);

    // Ida y vuelta muchas veces: no se va moviendo
    d.st.setTempoMap (studio::TempoMap (120.0, 4), "tempo");
    for (int i = 0; i < 20; ++i)
    {
        d.st.setTempo (97.3 + i);
        d.st.setTempo (120.0);
    }
    CHECK (d.st.getTrack (m).clips[0].start == 4 * 48000);
    CHECK (d.st.getMarkers().front().position == 4 * 48000);

    // Sin seguir al tempo, nada se mueve
    d.st.setMidiFollowsTempo (false);
    d.st.setTempo (60.0);
    CHECK (d.st.getTrack (m).clips[0].start == 4 * 48000);
    REQUIRE (d.st.undo());
    CHECK_NEAR (d.st.getTempo(), 120.0, 1e-9);
}

TEST_CASE ("Tempo: quitar o insertar compases enteros mueve los cambios de después")
{
    Desk d;
    d.addConstant ("a", 0.1f, 20.0);
    d.st.setMidiFollowsTempo (false);
    const studio::TempoMap map (120.0, 4, { { 4, 60.0, 4 }, { 6, 120.0, 3 } });       // compases: 2 s, 2, 2, 4, 4, 1,5...
    REQUIRE (d.st.setTempoMap (map, "tempo").isEmpty());
    REQUIRE (d.st.removeTime (2 * 48000, 4 * 48000));             // el compás 2
    CHECK (d.st.getTempoMap() == studio::TempoMap (120.0, 4, { { 3, 60.0, 4 }, { 5, 120.0, 3 } }));
    REQUIRE (d.st.insertTime (0, 4 * 48000));                     // dos compases delante
    CHECK (d.st.getTempoMap() == studio::TempoMap (120.0, 4, { { 5, 60.0, 4 }, { 7, 120.0, 3 } }));
    REQUIRE (d.st.undo() && d.st.undo());
    CHECK (d.st.getTempoMap() == map);
    REQUIRE (d.st.removeTime (4 * 48000, 14 * 48000));            // del 3 al 5: el 6 pasa a ser el 3
    CHECK (d.st.getTempoMap() == studio::TempoMap (120.0, 4, { { 3, 120.0, 3 } }));
    REQUIRE (d.st.undo());
    REQUIRE (d.st.removeTime (1000, 5000));                       // un trozo cualquiera: los cambios se quedan
    CHECK (d.st.getTempoMap() == map);
}

TEST_CASE ("Proyecto: buses, envíos y automatización se guardan y vuelven; sin ellos sigue abriéndose en versiones anteriores")
{
    Desk d;
    const int a = d.addConstant ("a", 0.4f), wet = d.addBus ("reverb");
    REQUIRE (d.st.saveProject().isEmpty());
    auto version = [&d]
    {
        const auto xml = juce::XmlDocument::parse (d.folder.getChildFile ("project.xml"));
        return xml != nullptr ? xml->getIntAttribute ("version") : -1;
    };
    CHECK (version() == 2);
    REQUIRE (d.st.addSend (a, d.id (wet)) >= 0);
    d.st.setSendPreFader (a, d.id (wet), true);
    d.st.moveControl (a, { AutomationTarget::send, d.id (wet), {} }, 0.33f);
    auto* gain = d.pedal (d.st.getChain (a), "utility");
    const AutomationId gainId { AutomationTarget::pedal, gain->getUid(), "gain" };
    REQUIRE (d.st.setAutomationPoints (a, gainId, { { 0, -12.0f }, { 30000, 0.0f } }, "prueba"));
    REQUIRE (d.st.setAutomationPoints (master, volumeId, { { 0, 0.5f }, { 48000, 1.0f } }, "prueba"));
    d.st.setAutomationEnabled (master, volumeId, false);
    const auto before = d.mixdown();
    const int busId = d.id (wet);

    REQUIRE (d.st.saveProject().isEmpty());
    REQUIRE (d.st.openProject (d.folder).isEmpty());
    REQUIRE (d.st.findSend (a, busId) != nullptr);
    CHECK (d.st.findSend (a, busId)->controls->preFader.load() && close (d.st.findSend (a, busId)->controls->level.load(), 0.33f));
    REQUIRE (d.st.findAutomation (a, gainId) != nullptr);
    CHECK (d.st.findAutomation (a, gainId)->points.size() == 2 && d.st.findAutomation (a, gainId)->points[1].position == 30000);
    REQUIRE (d.st.findAutomation (master, volumeId) != nullptr);
    CHECK (! d.st.findAutomation (master, volumeId)->enabled);
    CHECK (worstDifference (before, d.mixdown()) < 1.0e-4f);

    d.st.removeTrack (wet);
    d.st.setAutomationPoints (a, gainId, {}, "quitar");
    d.st.setAutomationPoints (master, volumeId, {}, "quitar");
    REQUIRE (d.st.saveProject().isEmpty());
    CHECK (version() == 1);
}

TEST_CASE ("Automatización: el teclado en directo conserva su sitio dentro del bloque")
{
    Desk d;
    const int m = d.st.addTrack ("midi", studio::TrackSource::midi, 0, false);
    REQUIRE (d.st.addMidiClip (m, 0, 48000) == 0);
    d.st.getControls (m).armed.store (true);
    auto firstSound = [&d] (int at)
    {
        for (int i = 0; i < 200; ++i)
            d.run (1);
        juce::MidiBuffer keys;
        keys.addEvent (juce::MidiMessage::noteOn (1, 60, 1.0f), at);
        std::vector<float> l (block, 0.0f), r (block, 0.0f);
        float* outputs[2] = { l.data(), r.data() };
        studio::StudioEngine::LiveSources live;
        live.midi = &keys;
        d.st.beginBlock (block);
        d.st.process (nullptr, 0, live, outputs, 2, block);
        juce::MidiBuffer off;
        off.addEvent (juce::MidiMessage::noteOff (1, 60), 0);
        live.midi = &off;
        std::vector<float> l2 (block, 0.0f);
        float* rest[2] = { l2.data(), r.data() };
        d.st.beginBlock (block);
        d.st.process (nullptr, 0, live, rest, 2, block);
        for (int i = 0; i < block; ++i)
            if (std::abs (l[static_cast<size_t> (i)]) > 1.0e-7f)
                return i;
        return -1;
    };
    const int plain = firstSound (400);
    REQUIRE (d.st.setAutomationPoints (m, volumeId, { { 0, 0.8f } }, "prueba"));
    CHECK (plain >= 400 && firstSound (400) == plain);
}

TEST_CASE ("Automatización: una bajada de 0 a -20 dB en 4 compases mide lo mismo en el estudio y al exportar")
{
    Desk d;
    d.st.setTempo (120.0);                              // 4 compases de 4/4 = 8 s
    const int a = d.addConstant ("a", 0.5f, 10.0);
    const auto bend = static_cast<float> (std::log (0.1) / studio::automationMaxBend);
    REQUIRE (d.st.setAutomationPoints (a, volumeId, { { 0, 1.0f, studio::AutomationSegment::curve, bend }, { 384000, 0.1f } }, "bajada"));
    const auto file = d.mixdown();
    const auto live = d.playFromStart (900);
    REQUIRE (live.size() > 440000 && file.size() > 440000);
    for (const size_t at : { 48000u, 96000u, 192000u, 288000u, 383000u, 430000u })
    {
        const double expected = -20.0 * std::min (1.0, static_cast<double> (at) / 384000.0);
        CHECK (std::abs (20.0 * std::log10 (live[at] / 0.5) - expected) < 0.05);
        CHECK (std::abs (20.0 * std::log10 (file[at] / 0.5) - expected) < 0.05);
        CHECK (std::abs (live[at] - file[at]) < 2.0e-4f);
    }

    // Los tramos se guardan con el proyecto
    REQUIRE (d.st.setAutomationPoints (master, volumeId, { { 0, 1.0f, studio::AutomationSegment::step, 0.0f }, { 48000, 0.8f } }, "salto"));
    CHECK (d.st.saveProject().isEmpty());
    studio::StudioEngine other;
    other.prepare (rate, block, 0, 0);
    other.openProject (d.folder);
    REQUIRE (other.getNumTracks() == 1 && other.findAutomation (0, volumeId) != nullptr && other.findAutomation (master, volumeId) != nullptr);
    const auto& points = other.findAutomation (0, volumeId)->points;
    REQUIRE (points.size() == 2);
    CHECK (points[0].segment == studio::AutomationSegment::curve && std::abs (points[0].bend - bend) < 1.0e-4f);
    CHECK (other.findAutomation (master, volumeId)->points[0].segment == studio::AutomationSegment::step);
}

TEST_CASE ("Automatización: barrer un paso bajos no hace clics")
{
    Desk d;
    const auto tone = [] (int i) { return 0.4f * static_cast<float> (std::sin (2.0 * 3.14159265358979 * 110.0 * i / rate)); };
    const int a = d.add ("a", 192000, tone);
    auto* eq = d.pedal (d.st.getChain (a), "peq");
    auto& effect = dynamic_cast<fx::BuiltinSlot*> (eq)->getEffect();
    effect.setParam (effect.paramIndex ("lpSlope"), 2.0f);
    d.st.chainStructureChanged (a);
    const AutomationId cutoff { AutomationTarget::pedal, eq->getUid(), "lpFreq" };
    REQUIRE (d.st.setAutomationPoints (a, cutoff, { { 24000, 20000.0f }, { 72000, 1000.0f }, { 120000, 20000.0f } }, "barrido"));
    for (const auto& out : { d.mixdown(), d.playFromStart (370) })
    {
        // Un seno de 110 Hz no tiene nada por encima: un clic se vería en la segunda diferencia
        float worst = 0.0f;
        for (size_t i = 3000; i < 180000; ++i)
            worst = std::max (worst, std::abs (out[i] - 2.0f * out[i - 1] + out[i - 2]));
        CHECK (worst < 1.5e-4f);                    // el seno, por sí solo, da 0,83e-4
    }
}

TEST_CASE ("Automatización: al cambiar los pedales, las curvas siguen a su pedal y se avisa de las que se pierden")
{
    Desk d;
    const int a = d.addConstant ("a", 0.2f);
    auto& chain = d.st.getChain (a);
    auto* first = d.pedal (chain, "utility");
    auto* second = d.pedal (chain, "utility");
    auto* echo = d.pedal (chain, "delay");
    d.st.chainStructureChanged (a);
    const auto id = [] (const fx::ChainSlot* slot, const char* param) { return AutomationId { AutomationTarget::pedal, slot->getUid(), param }; };
    REQUIRE (d.st.setAutomationPoints (a, id (first, "gain"), { { 0, -1.0f } }, "1"));
    REQUIRE (d.st.setAutomationPoints (a, id (second, "gain"), { { 0, -2.0f } }, "2"));
    REQUIRE (d.st.setAutomationPoints (a, id (echo, "mix"), { { 0, 0.5f } }, "3"));
    REQUIRE (d.st.setAutomationPoints (a, volumeId, { { 0, 0.7f } }, "4"));

    const auto xml = juce::parseXML ("<CHAIN><PEDAL type=\"chorus\"/><PEDAL type=\"utility\"/><PEDAL type=\"utility\"/></CHAIN>");
    const auto lost = d.st.loadChainPreset (a, *xml);
    CHECK (lost.size() == 1 && lost[0].contains (d.st.describeAutomation (a, volumeId)->name) == false);
    CHECK (d.st.getAutomation (a).size() == 3);
    const auto* one = d.st.findAutomation (a, id (chain.getSlot (1), "gain"));
    const auto* two = d.st.findAutomation (a, id (chain.getSlot (2), "gain"));
    REQUIRE (one != nullptr && two != nullptr);
    CHECK (close (one->points[0].value, -1.0f) && close (two->points[0].value, -2.0f));
    CHECK (d.st.undo());
    CHECK (d.st.getAutomation (a).size() == 4);
}

namespace
{
    std::vector<float> readFile (const juce::File& file, int channel = 0)
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        const std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
        if (reader == nullptr)
            return {};
        juce::AudioBuffer<float> b (static_cast<int> (reader->numChannels), static_cast<int> (reader->lengthInSamples));
        reader->read (&b, 0, b.getNumSamples(), 0, true, true);
        return { b.getReadPointer (channel), b.getReadPointer (channel) + b.getNumSamples() };
    }

    /** Mesa con de todo: pistas MIDI y de audio, pedales con retardo, bus, envío, sidechain y automatización. */
    struct FullDesk : Desk
    {
        int synth, drums, tone, bass, group, room;
        FullDesk()
        {
            studio::MidiSequence notes;
            for (int i = 0; i < 16; ++i)
                notes.notes.push_back ({ i * 0.25, 0.2, 48 + (i * 5) % 24, 60 + i * 4 });
            notes.length = 4.0;
            CHECK (st.addMidiSequence ("sinte", notes, 0).isEmpty());
            CHECK (st.addMidiSequence ("otro", notes, 4800).isEmpty());
            synth = 0;
            drums = 1;
            const auto sine = [] (double hz, float level) { return [=] (int i) { return level * static_cast<float> (std::sin (6.283185307 * hz * i / rate)); }; };
            tone = add ("tono", 180000, sine (330.0, 0.3f));
            bass = add ("bajo", 180000, sine (55.0, 0.4f));
            group = st.addBus ("grupo");
            room = st.addBus ("sala");
            pedal (st.getChain (synth), "saturation");
            pedal (st.getChain (drums), "reverb");
            pedal (st.getChain (room), "reverb");
            pedal (st.getChain (group), "utility");
            auto* side = pedal (st.getChain (bass), "sidechain");
            side->setKeyTrack (id (drums));
            for (int t = 0; t < 6; ++t)
                st.chainStructureChanged (t);
            CHECK (st.setTrackOutput (synth, id (group)));
            CHECK (st.setTrackOutput (drums, id (group)));
            CHECK (st.addSend (tone, id (room)) >= 0);
            CHECK (st.setAutomationPoints (tone, volumeId, { { 0, 0.2f }, { 100000, 1.0f } }, "a"));
        }
    };
}

TEST_CASE ("Exportar: calcular varias pistas a la vez da exactamente las mismas muestras")
{
    FullDesk d;
    d.st.setRenderThreads (1);
    const auto one = d.mixdown (0);
    d.st.setRenderThreads (4);
    for (int i = 0; i < 3; ++i)
        CHECK (d.mixdown (0) == one);
    CHECK (one.size() > 180000);
}

TEST_CASE ("Exportar por separado: todo desde el 0, con la misma duración, y la suma es la mezcla")
{
    FullDesk d;
    d.st.getControls (d.tone).solo.store (true);            // los solos no cuentan
    const auto folder = d.folder.getChildFile ("Pistas");
    juce::Array<juce::File> files;
    REQUIRE (d.st.exportStems (folder, {}, false, &files).isEmpty());
    REQUIRE (files.size() == 4);                            // tono, bajo y los dos buses
    d.st.getControls (d.tone).solo.store (false);
    const auto mix = d.mixdown (0);
    std::vector<float> sum;
    size_t length = 0;
    for (const auto& f : files)
    {
        const auto part = readFile (f);
        CHECK (length == 0 || part.size() == length);
        length = part.size();
        sum.resize (length);
        for (size_t i = 0; i < length; ++i)
            sum[i] += part[i];
    }
    float worst = 0.0f;
    for (size_t i = 0; i < std::min (sum.size(), mix.size()); ++i)
        worst = std::max (worst, std::abs (sum[i] - mix[i] / d.st.getMasterVolume()));
    CHECK (worst < 2.0e-4f);
}

TEST_CASE ("Exportar por grupos: suena lo mismo que dejando esas pistas en solo")
{
    FullDesk d;
    d.st.setMasterVolume (1.0f);
    const auto folder = d.folder.getChildFile ("Grupos");
    juce::Array<juce::File> files;
    const std::vector<studio::StudioEngine::StemGroup> groups { { "Uno del bus", { d.synth } }, { "Tono y bajo", { d.tone, d.bass } }, { "El bus", { d.group } } };
    REQUIRE (d.st.exportStems (folder, {}, false, &files, groups).isEmpty());
    REQUIRE (files.size() == 3);
    CHECK (files[0].getFileName() == "01 - Uno del bus.wav");
    size_t length = readFile (files[0]).size();
    for (size_t g = 0; g < groups.size(); ++g)
    {
        for (const int t : groups[g].tracks)
            d.st.getControls (t).solo.store (true);
        const auto solo = d.mixdown (0);
        for (const int t : groups[g].tracks)
            d.st.getControls (t).solo.store (false);
        const auto part = readFile (files[static_cast<int> (g)]);
        CHECK (part.size() == length);
        float worst = 0.0f, peak = 0.0f;
        for (size_t i = 0; i < std::min (part.size(), solo.size()); ++i)
        {
            worst = std::max (worst, std::abs (part[i] - solo[i]));
            peak = std::max (peak, std::abs (part[i]));
        }
        CHECK (worst < 2.0e-4f);
        CHECK (peak > 0.02f);
    }
    d.st.getControls (d.synth).mute.store (true);
    CHECK (d.st.exportStems (folder, {}, false, nullptr, { { "Nada", { d.synth } } }).isNotEmpty());
}

TEST_CASE ("Masterizar una pista: suena el resultado y descongelar la deja como estaba")
{
    Desk d;
    const int a = d.add ("a", 40000, [] (int i) { return 0.3f * noise (i); });
    d.pedal (d.st.getChain (a), "utility");
    d.st.chainStructureChanged (a);
    const auto before = d.mixdown();

    studio::StudioEngine::FrozenRender render;
    REQUIRE (d.st.renderFrozen (a, {}, render).isEmpty());
    juce::AudioBuffer<float> louder;
    louder.makeCopyOf (*render.clip->memory);
    louder.applyGain (2.0f);
    render.clip->file.deleteFile();
    // El doble de fuerte, devuelto a su volumen: la mezcla no cambia
    REQUIRE (d.st.applyMastered (d.id (a), louder, juce::Decibels::gainToDecibels (0.5)).isEmpty());
    CHECK (d.st.getTrack (a).isMastered());
    CHECK (worstDifference (before, d.mixdown()) < 2.0e-4f);
    CHECK (d.st.applyMastered (d.id (a), louder, 0.0).isNotEmpty());        // ya está masterizada

    REQUIRE (d.st.saveProject().isEmpty());
    REQUIRE (d.st.openProject (d.folder).isEmpty());
    CHECK (d.st.getTrack (a).isMastered());
    REQUIRE (d.st.unfreeze (a));
    CHECK (! d.st.getTrack (a).isMastered() && ! d.st.getTrack (a).isFrozen());
    CHECK (worstDifference (before, d.mixdown()) < 2.0e-4f);
    REQUIRE (d.st.undo());
    CHECK (d.st.getTrack (a).isMastered());
    CHECK (d.st.applyMastered (12345, louder, 0.0).isNotEmpty());
}

TEST_CASE ("Respuesta al impulso propia: suena, se deshace, se guarda con ruta portátil y viaja en el zip")
{
    Desk d;
    const int a = d.addConstant ("a", 0.5f, 1.0);
    // Una «pantalla» que solo retrasa y baja: fácil de reconocer
    const auto outside = d.folder.getSiblingFile (d.folder.getFileName() + "-ir").getChildFile ("mi pantalla.wav");
    outside.getParentDirectory().createDirectory();
    juce::AudioBuffer<float> ir (1, 64);
    ir.clear();
    ir.setSample (0, 0, 0.5f);
    ir.setSample (0, 40, -0.5f);
    REQUIRE (studio::writeWav (outside, ir, rate, true).isEmpty());

    auto& chain = d.st.getChain (a);
    auto* cab = d.pedal (chain, "cabinet");
    REQUIRE (cab->usesFile());
    const AutomationId model { AutomationTarget::pedal, cab->getUid(), "model" };
    d.st.beginMixerChange ({}, "Abrir IR");
    cab->setFile (outside.getFullPathName());
    cab->setAutomatable (0, cab->getAutomatableParams().front().max);
    CHECK (cab->getFileError().isEmpty());
    const auto mixed = d.mixdown();
    REQUIRE (mixed.size() > 1000);
    CHECK (std::abs (mixed[10]) > 0.2f);                  // entra sin retardo...
    CHECK (std::abs (mixed[500]) < 0.01f);                // ...y a las 40 muestras se anula
    CHECK (worstDifference (mixed, d.mixdown()) < 1.0e-6f);

    REQUIRE (d.st.undo());
    CHECK (cab->getFile().isEmpty());
    REQUIRE (d.st.redo());
    CHECK (cab->getFile() == outside.getFullPathName());

    // Elegir la respuesta no admite curva; el nivel, sí
    const auto list = d.st.getAutomatable (a);
    CHECK (std::none_of (list.begin(), list.end(), [] (const auto& i) { return i.id.param == "model"; }));
    CHECK (std::any_of (list.begin(), list.end(), [] (const auto& i) { return i.id.param == "level"; }));
    CHECK (! d.st.setAutomationPoints (a, model, { { 0, 0.0f } }, "x"));
    d.st.moveControl (a, model, 1.0f);
    CHECK (close (d.st.getControlValue (a, model), 1.0f));
    REQUIRE (d.st.undo());

    REQUIRE (d.st.saveProject().isEmpty());
    const auto text = d.folder.getChildFile ("project.xml").loadFileAsString();
    CHECK (text.contains ("version=\"5\""));

    const auto zip = outside.getSiblingFile ("cancion.zip");
    studio::PackageReport report;
    REQUIRE (studio::packProject (d.folder, zip, {}, {}, report).isEmpty());
    CHECK (report.missing.isEmpty());
    juce::File opened;
    const auto parent = outside.getSiblingFile ("abiertos");
    parent.createDirectory();
    REQUIRE (studio::unpackProject (zip, parent, {}, opened).isEmpty());
    outside.deleteFile();                                 // en el otro ordenador no está
    REQUIRE (d.st.openProject (opened).isEmpty());
    auto* back = d.st.getChain (0).getSlot (0);
    REQUIRE (back != nullptr);
    CHECK (back->getFile() == opened.getChildFile ("Respuestas/mi pantalla.wav").getFullPathName());
    CHECK (back->getFileError().isEmpty());
    CHECK (worstDifference (mixed, d.mixdown()) < 1.0e-5f);
    REQUIRE (d.st.saveProject().isEmpty());
    CHECK (opened.getChildFile ("project.xml").loadFileAsString().contains ("file=\"project:Respuestas/mi pantalla.wav\""));

    // Si falta el archivo, el sonido pasa, se dice por qué y no se pierde la ruta
    opened.getChildFile ("Respuestas").deleteRecursively();
    REQUIRE (d.st.openProject (opened).isEmpty());
    back = d.st.getChain (0).getSlot (0);
    CHECK (back->getFileError().isNotEmpty());
    CHECK (close (d.mixdown()[500], 0.5f, 0.001f));
    REQUIRE (d.st.saveProject().isEmpty());
    CHECK (opened.getChildFile ("project.xml").loadFileAsString().contains ("project:Respuestas/mi pantalla.wav"));
    d.st.closeProject();
    outside.getParentDirectory().deleteRecursively();
}

TEST_CASE ("Efectos MIDI en una pista: suenan igual en directo, al exportar y escritos en las notas; se guardan y se deshacen")
{
    Desk d;
    studio::MidiSequence seq;
    seq.notes = { { 0.0, 1.9, 60, 100 }, { 0.0, 1.9, 67, 100 } };
    seq.length = 2.0;
    d.st.setTempo (120.0);
    REQUIRE (d.st.addMidiSequence ("arpegio", seq, 0).isEmpty());
    const int t = d.st.getNumTracks() - 1;
    const auto plain = d.mixdown();
    studio::MidiEffectSettings fx;
    fx.arpOn = true;
    fx.rate = 3;
    fx.octaves = 2;
    d.st.setMidiEffects (t, fx);
    CHECK (d.st.getTrack (t).midiEffects == fx);
    const auto arp = d.mixdown();
    CHECK (worstDifference (plain, arp) > 0.01f);
    CHECK (worstDifference (arp, d.mixdown()) < 1.0e-6f);
    // En directo suena lo mismo que al exportar
    const auto live = d.playFromStart (160);
    float worst = 0.0f;
    for (size_t i = 0; i < 70000; ++i)
        worst = std::max (worst, std::abs (live[i] - arp[i]));
    CHECK (worst < 1.0e-4f);

    REQUIRE (d.st.undo());
    CHECK (! d.st.getTrack (t).midiEffects.active());
    CHECK (worstDifference (plain, d.mixdown()) < 1.0e-6f);
    REQUIRE (d.st.redo());

    REQUIRE (d.st.saveProject().isEmpty());
    REQUIRE (d.st.openProject (d.folder).isEmpty());
    CHECK (d.st.getTrack (t).midiEffects == fx);
    CHECK (worstDifference (arp, d.mixdown()) < 1.0e-6f);

    REQUIRE (d.st.writeMidiEffects (t).isEmpty());
    CHECK (! d.st.getTrack (t).midiEffects.active());
    const auto clip = d.st.getClip (d.st.getTrack (t).clips[0].clipId);
    REQUIRE (clip != nullptr && clip->isMidi());
    CHECK (clip->midi->notes.size() == 8);
    CHECK (worstDifference (arp, d.mixdown()) < 0.02f);         // las notas se guardan en segundos: puede bailar una muestra
    CHECK (! d.st.writeMidiEffects (t).isEmpty());
    REQUIRE (d.st.undo());
    CHECK (d.st.getTrack (t).midiEffects == fx);

    // Parar con el arpegio sonando no deja nada colgado
    fx.latch = true;
    d.st.setMidiEffects (t, fx);
    d.st.locate (0);
    d.st.play();
    d.run (30);
    d.st.stop();
    d.run (400);
    d.left.clear();
    d.run (20);
    CHECK (worstDifference (d.left, std::vector<float> (d.left.size(), 0.0f)) < 1.0e-3f);
}
