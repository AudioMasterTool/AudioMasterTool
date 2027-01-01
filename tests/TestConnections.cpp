// Lo que conecta el estudio con lo de fuera: plugins (tempo, sidechain, varias salidas), teclados y equipos MIDI.
#include "TestFramework.h"
#include "fx/EffectChain.h"
#include "instruments/Instrument.h"
#include "midi/MidiOutputs.h"
#include "studio/StudioEngine.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <mutex>
#include <vector>

using namespace amt;
using Info = juce::AudioPlayHead::PositionInfo;

namespace
{
    constexpr double rate = 48000.0;
    constexpr int block = 256;

    /** Un plugin de mentira, sin ventana ni ajustes. */
    class FakePlugin : public juce::AudioPluginInstance
    {
    public:
        using Buses = BusesProperties;
        using Process = std::function<void (FakePlugin&, juce::AudioBuffer<float>&, juce::MidiBuffer&)>;
        FakePlugin (const BusesProperties& buses, Process p, int latency = 0) : juce::AudioPluginInstance (buses), work (std::move (p)) { setLatencySamples (latency); }

        std::vector<Info> seen;         // dónde le han dicho que va la canción en cada bloque
        std::vector<int> sizes;

        void processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override
        {
            if (auto* head = getPlayHead())
                if (const auto p = head->getPosition())
                {
                    seen.push_back (*p);
                    sizes.push_back (audio.getNumSamples());
                }
            work (*this, audio, midi);
        }
        using juce::AudioProcessor::processBlock;
        const juce::String getName() const override { return "Mentira"; }
        void fillInPluginDescription (juce::PluginDescription& d) const override { d.name = "Mentira"; }
        void prepareToPlay (double, int) override {}
        void releaseResources() override {}
        bool isBusesLayoutSupported (const BusesLayout&) const override { return true; }
        double getTailLengthSeconds() const override { return 0.0; }
        bool acceptsMidi() const override { return true; }
        bool producesMidi() const override { return false; }
        bool hasEditor() const override { return false; }
        juce::AudioProcessorEditor* createEditor() override { return nullptr; }
        int getNumPrograms() override { return 1; }
        int getCurrentProgram() override { return 0; }
        void setCurrentProgram (int) override {}
        const juce::String getProgramName (int) override { return {}; }
        void changeProgramName (int, const juce::String&) override {}
        void getStateInformation (juce::MemoryBlock& m) override { m.replaceAll ("x", 1); }
        void setStateInformation (const void*, int) override {}

    private:
        Process work;
    };

    const auto stereo = juce::AudioChannelSet::stereo();
    using Buses = FakePlugin::Buses;

    /** Efecto que deja pasar la señal, con el retardo que se diga (de mentira: no la retrasa). */
    std::unique_ptr<FakePlugin> passing (int latency = 0)
    {
        return std::make_unique<FakePlugin> (Buses().withInput ("In", stereo).withOutput ("Out", stereo), [] (FakePlugin&, juce::AudioBuffer<float>&, juce::MidiBuffer&) {}, latency);
    }
    /** Saca la señal del sidechain en vez de la suya. */
    std::unique_ptr<FakePlugin> keyed (const juce::AudioChannelSet& key = stereo)
    {
        return std::make_unique<FakePlugin> (Buses().withInput ("In", stereo).withInput ("Key", key, false).withOutput ("Out", stereo),
            [] (FakePlugin& p, juce::AudioBuffer<float>& audio, juce::MidiBuffer&)
            {
                const auto from = plugins::keyChannelsOf (p);
                for (int c = 0; c < 2; ++c)
                {
                    if (from.count > 0) audio.copyFrom (c, 0, audio, from.first + std::min (c, from.count - 1), 0, audio.getNumSamples());
                    else                audio.clear (c, 0, audio.getNumSamples());
                }
            });
    }
    /** Batería de tres salidas: la nota 36 suena por la principal, la 38 por la segunda y la 42 por la tercera (en mono). Mientras esté pisada, 0,5. */
    std::unique_ptr<FakePlugin> kit()
    {
        auto down = std::make_shared<std::map<int, bool>>();
        return std::make_unique<FakePlugin> (Buses().withOutput ("Main", stereo).withOutput ("Caja", stereo, false).withOutput ("Charles", juce::AudioChannelSet::mono(), false),
            [down] (FakePlugin& p, juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi)
            {
                audio.clear();
                int from = 0;
                const auto fill = [&] (int to)
                {
                    int bus = 0;
                    for (const int note : { 36, 38, 42 })
                    {
                        if ((*down)[note] && p.getBusCount (false) > bus && p.getBus (false, bus)->isEnabled())
                            for (int c = 0; c < p.getChannelCountOfBus (false, bus); ++c)
                                juce::FloatVectorOperations::fill (audio.getWritePointer (p.getChannelIndexInProcessBlockBuffer (false, bus, c), from), 0.5f, to - from);
                        ++bus;
                    }
                    from = to;
                };
                for (const auto m : midi)
                {
                    fill (m.samplePosition);
                    const auto msg = m.getMessage();
                    if (msg.isNoteOnOrOff())
                        (*down)[msg.getNoteNumber()] = msg.isNoteOn();
                    else if (msg.isAllNotesOff() || msg.isAllSoundOff())
                        down->clear();
                }
                fill (audio.getNumSamples());
            });
    }

    std::shared_ptr<fx::PluginSlot> slotOf (std::unique_ptr<FakePlugin> p) { return std::make_shared<fx::PluginSlot> (std::move (p), "mentira"); }
    FakePlugin& fakeIn (fx::PluginSlot& s) { return static_cast<FakePlugin&> (s.getPlugin()); }

    /** Apunta lo que se manda fuera. */
    struct Sink final : midi::MidiSink
    {
        struct Sent { int port, at, status, a, b; };
        std::vector<Sent> notes, clock;
        std::vector<int> ports;
        std::vector<std::pair<int, int>> silenced;
        int allSilenced = 0, base = 0;
        static Sent sentOf (int port, int at, const std::uint8_t* d, int size) { return { port, at, d[0], size > 1 ? d[1] : 0, size > 2 ? d[2] : 0 }; }
        void send (int port, int sample, const std::uint8_t* d, int size) noexcept override { notes.push_back (sentOf (port, base + sample, d, size)); }
        void sendNow (int port, const std::uint8_t* d, int size) noexcept override { notes.push_back (sentOf (port, -1, d, size)); }
        void sendClock (int sample, const std::uint8_t* d, int size) noexcept override { clock.push_back (sentOf (0, base + sample, d, size)); }
        void silence (int port, int channel) noexcept override { silenced.push_back ({ port, channel }); }
        void usePorts (const std::vector<int>& p) override { ports = p; }
        void silenceAll() override { ++allSilenced; }
    };

    struct Rig
    {
        Sink sink;
        studio::StudioEngine st;
        juce::File folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("amt-pruebas-conexiones").getNonexistentSibling();
        std::vector<float> left, right;
        std::map<juce::String, int> connected { { "teclado A", 1 }, { "teclado B", 2 }, { "sinte", 1 }, { "caja", 2 } };

        Rig()
        {
            st.setMidiSink (&sink);
            st.setMidiPortFinder ([this] (const studio::MidiDevice& d, bool) { const auto it = connected.find (d.name); return it != connected.end() ? it->second : 0; });
            st.prepare (rate, block, 0, 0);
            CHECK (st.newProject (folder).isEmpty());
            while (st.getNumTracks() > 0)
                st.removeTrack (0);
            st.setClickEnabled (false);
            st.setCountInBars (0);
            st.setTempo (120.0);
        }
        ~Rig() { st.closeProject(); folder.deleteRecursively(); }

        int id (int track) const { return st.getTrack (track).id; }
        int addMidi (const juce::String& name, std::vector<studio::MidiNote> notes = {}, double seconds = 4.0)
        {
            const int t = st.addTrack (name, studio::TrackSource::midi, 0, false);
            st.getControls (t).volume.store (1.0f);
            if (! notes.empty())
            {
                studio::MidiSequence seq;
                seq.notes = std::move (notes);
                seq.length = seconds;
                CHECK (st.addMidiClip (t, 0, static_cast<std::int64_t> (seconds * rate)) >= 0);
                CHECK (st.replaceClipMidi (t, st.getTrack (t).clips[0].clipId, seq, "notas").isEmpty());
            }
            return t;
        }
        int addAudio (const juce::String& name, float value)
        {
            juce::AudioBuffer<float> b (2, static_cast<int> (rate * 2.0));
            for (int c = 0; c < 2; ++c)
                juce::FloatVectorOperations::fill (b.getWritePointer (c), value, b.getNumSamples());
            const auto file = folder.getChildFile (name + ".wav");
            CHECK (studio::writeWav (file, b, rate, true).isEmpty());
            const int t = st.addTrack (name, studio::TrackSource::none, 0, false);
            CHECK (st.importAudio (t, file, 0).isEmpty());
            st.getControls (t).volume.store (1.0f);
            return t;
        }
        void run (int blocks, const juce::MidiBuffer* midi = nullptr, const std::vector<std::uint16_t>& sources = {})
        {
            std::vector<float> l (block), r (block);
            float* outputs[2] = { l.data(), r.data() };
            for (int b = 0; b < blocks; ++b)
            {
                std::fill (l.begin(), l.end(), 0.0f);
                std::fill (r.begin(), r.end(), 0.0f);
                studio::StudioEngine::LiveSources live;
                if (b == 0 && midi != nullptr)
                {
                    live.midi = midi;
                    live.midiSources = sources.empty() ? nullptr : sources.data();
                }
                st.beginBlock (block);
                st.process (nullptr, 0, live, outputs, 2, block);
                sink.base += block;
                left.insert (left.end(), l.begin(), l.end());
                right.insert (right.end(), r.begin(), r.end());
            }
        }
        void play (int blocks, std::int64_t from = 0)
        {
            st.stop();
            st.locate (from);
            run (2);
            left.clear();
            right.clear();
            sink.notes.clear();
            sink.clock.clear();
            sink.base = 0;
            st.play();
            run (blocks);
        }
    };

    float at (const std::vector<float>& v, double seconds) { return v[static_cast<std::size_t> (seconds * rate)]; }
    bool near (double a, double b, double tolerance = 1.0e-3) { return std::abs (a - b) < tolerance; }

    /** El pulso que se le ha dicho al plugin en su bloque 'i' es el de su primera muestra, contando desde 'ahead'. */
    bool steady (const FakePlugin& p, double beatsPerSample, double start)
    {
        double at = 0.0;
        for (std::size_t i = 0; i < p.seen.size(); ++i)
        {
            if (! near (p.seen[i].getPpqPosition().orFallback (-1.0), start + at * beatsPerSample, 1.0e-6))
                return false;
            at += p.sizes[i];
        }
        return ! p.seen.empty();
    }
}

TEST_CASE ("Conexiones: los plugins saben el tempo, el compás y por dónde va la canción")
{
    Rig r;
    r.st.setTempoMap (studio::TempoMap (120.0, 3, { { 3, 90.0, 4 } }), "tempo");
    const int t = r.addAudio ("pista", 0.1f);
    auto effect = slotOf (passing());
    auto& p = fakeIn (*effect);
    r.st.getChain (t).insert (0, effect);
    r.st.chainStructureChanged (t);

    r.play (400);
    CHECK (p.seen.size() > 400);
    const auto find = [&p] (std::int64_t sample) { return *std::find_if (p.seen.begin(), p.seen.end(), [sample] (const Info& i) { return i.getIsPlaying() && i.getTimeInSamples().orFallback (-1) >= sample; }); };
    const auto early = find (48000);
    CHECK (near (*early.getBpm(), 120.0) && early.getTimeSignature()->numerator == 3);
    CHECK (near (*early.getPpqPosition(), 2.0 * static_cast<double> (*early.getTimeInSamples()) / rate, 1.0e-6));
    CHECK (near (*early.getPpqPositionOfLastBarStart(), 0.0));
    const auto later = find (100000);        // sigue en 3/4 hasta el segundo 3
    CHECK (near (*later.getPpqPositionOfLastBarStart(), 3.0));

    r.play (4, 48000 * 4);                                   // un segundo dentro del compás 3, a 90
    const auto now = p.seen.back();
    CHECK (near (*now.getBpm(), 90.0) && now.getTimeSignature()->numerator == 4 && near (*now.getPpqPositionOfLastBarStart(), 6.0));
    CHECK (near (*now.getPpqPosition(), 6.0 + 1.5 + 3 * block * 1.5 / rate, 1.0e-6));

    // Parada: con su tempo y sin moverse
    r.st.stop();
    r.run (3);
    CHECK (! p.seen.back().getIsPlaying() && p.seen.back().getBpm().hasValue());
}

TEST_CASE ("Conexiones: cada plugin sabe qué parte de la canción le está llegando")
{
    Rig r;
    const int t = r.addAudio ("pista", 0.1f);
    auto first = slotOf (passing (1000)), second = slotOf (passing (500));
    r.st.getChain (t).insert (0, first);
    r.st.getChain (t).insert (1, second);
    r.st.chainStructureChanged (t);
    r.st.stop();
    r.run (2);
    fakeIn (*first).seen.clear();
    fakeIn (*first).sizes.clear();
    fakeIn (*second).seen.clear();
    fakeIn (*second).sizes.clear();
    r.st.play();
    r.run (20);
    constexpr double perSample = 2.0 / rate;
    CHECK (steady (fakeIn (*first), perSample, 1500 * perSample));      // lo que entra ahora se oirá 1500 muestras después
    CHECK (steady (fakeIn (*second), perSample, 500 * perSample));
}

TEST_CASE ("Conexiones: al exportar, los trozos largos también llevan su pulso")
{
    Rig r;
    const int t = r.addAudio ("pista", 0.1f);
    auto effect = slotOf (passing());
    r.st.getChain (t).insert (0, effect);
    r.st.chainStructureChanged (t);
    r.run (1);
    auto& p = fakeIn (*effect);
    p.seen.clear();
    p.sizes.clear();
    CHECK (r.st.exportMix (r.folder.getChildFile ("mezcla.wav"), [] (double) { return true; }).isEmpty());
    std::size_t playing = 0;
    bool fine = true;
    for (std::size_t i = 1; i < p.seen.size(); ++i)
        if (p.seen[i].getIsPlaying() && p.seen[i - 1].getIsPlaying())
        {
            ++playing;
            fine = fine && *p.seen[i].getTimeInSamples() - *p.seen[i - 1].getTimeInSamples() == p.sizes[i - 1];
        }
    CHECK (playing > 40 && fine);
}

TEST_CASE ("Conexiones: el sidechain de un plugin recibe la pista elegida")
{
    for (const bool mono : { false, true })
    {
        Rig r;
        const int key = r.addAudio ("bombo", 0.25f), t = r.addAudio ("bajo", 0.75f);
        r.st.getControls (key).mute.store (true);               // en silencio también manda
        auto slot = slotOf (keyed (mono ? juce::AudioChannelSet::mono() : stereo));
        CHECK (slot->acceptsKey());
        r.st.getChain (t).insert (0, slot);
        r.st.chainStructureChanged (t);
        r.play (40);
        CHECK (near (at (r.left, 0.1), 0.0));                   // sin elegir: silencio
        slot->setKeyTrack (r.id (key));
        r.st.chainStructureChanged (t);
        r.play (40);
        CHECK (near (at (r.left, 0.1), 0.25) && near (at (r.right, 0.1), 0.25));
        CHECK (r.st.sidechainWouldLoop (key, r.id (t)));
        slot->setKeyTrack (fx::ChainSlot::ownKeyTrack);
        r.play (40);
        CHECK (near (at (r.left, 0.1), 0.75));
    }
    CHECK (! slotOf (passing())->acceptsKey());
}

TEST_CASE ("Conexiones: el sidechain de un plugin se guarda, y no se pierde si aquí falta el plugin")
{
    Rig r;
    const int key = r.addAudio ("bombo", 0.25f), t = r.addAudio ("bajo", 0.75f);
    auto slot = slotOf (keyed());
    slot->setKeyTrack (r.id (key));
    r.st.getChain (t).insert (0, slot);
    r.st.chainStructureChanged (t);
    const auto preset = r.st.getChain (t).savePreset();
    CHECK (! preset->getChildByName ("PLUGIN")->hasAttribute ("keyTrack"));
    CHECK (r.st.saveProject().isEmpty());
    const auto folder = r.folder;
    r.st.closeProject();
    CHECK (r.st.openProject (folder).isEmpty());                // sin quien cargue plugins: queda el hueco
    CHECK (r.st.getChain (1).getSlot (0)->getKeyTrack() == r.id (0));
    CHECK (r.st.saveProject().isEmpty());
    r.st.closeProject();
    CHECK (r.st.openProject (folder).isEmpty());
    CHECK (r.st.getChain (1).getSlot (0)->getKeyTrack() == r.id (0));

    // Y con él, vuelve a mandar
    r.st.closeProject();
    r.st.setPluginLoader ([] (const juce::String&, double, int, auto done) { done (keyed(), {}); });
    CHECK (r.st.openProject (folder).isEmpty());
    CHECK (dynamic_cast<fx::PluginSlot*> (r.st.getChain (1).getSlot (0)) != nullptr);
    r.st.getControls (0).mute.store (true);
    r.play (40);
    CHECK (near (at (r.left, 0.1), 0.25));
}

TEST_CASE ("Conexiones: las salidas de un instrumento van a sus buses")
{
    Rig r;
    const int t = r.addMidi ("batería", { { 0.0, 3.0, 36, 100 }, { 1.0, 2.0, 38, 100 }, { 2.0, 1.0, 42, 100 } });
    r.st.setTrackInstrument (t, instruments::createPluginInstrument (kit(), "mentira"), { "2", "mentira", "Batería" }, false);
    const float gain = r.st.getTrack (t).instrument->host.getGain();
    CHECK ((r.st.getInstrumentOutputs (t) == juce::StringArray { "Caja", "Charles" }));
    r.play (600);
    CHECK (near (at (r.left, 0.5), 0.5 * gain) && near (at (r.left, 2.5), 0.5 * gain));     // lo de las otras salidas aún no se oye

    CHECK (r.st.separateInstrumentOutputs (t, { 1, 2 }).isEmpty());
    CHECK (r.st.getNumTracks() == 3 && r.st.getTrack (1).isBus() && r.st.getTrack (1).name == "Caja" && r.st.getTrack (2).name == "Charles");
    CHECK (r.st.getInstrumentOutputBus (0, 1) == r.id (1) && r.st.getInstrumentOutputBus (0, 2) == r.id (2));
    CHECK (r.st.findSend (0, r.id (1)) == nullptr);              // no es un envío de los que se enseñan
    CHECK (r.st.separateInstrumentOutputs (0, { 1 }).isEmpty() && r.st.getNumTracks() == 3);
    r.play (600);
    CHECK (near (at (r.left, 0.5), 0.5 * gain) && near (at (r.left, 1.5), 1.0 * gain) && near (at (r.left, 2.5), 1.5 * gain));
    CHECK (near (at (r.right, 2.5), 1.5 * gain));                // la mono, por los dos lados

    // El volumen de la pista no toca a sus salidas; el solo de un bus lo deja solo; el silencio de la pista calla todo
    r.st.getControls (0).volume.store (0.0f);
    r.play (600);
    CHECK (near (at (r.left, 0.5), 0.0) && near (at (r.left, 1.5), 0.5 * gain));
    r.st.getControls (0).volume.store (1.0f);
    r.st.getControls (2).solo.store (true);
    r.play (600);
    CHECK (near (at (r.left, 1.5), 0.0) && near (at (r.left, 2.5), 0.5 * gain));
    r.st.getControls (2).solo.store (false);
    r.st.getControls (0).mute.store (true);
    r.play (600);
    CHECK (near (at (r.left, 2.5), 0.0));
    r.st.getControls (0).mute.store (false);

    CHECK (r.st.canFreeze (0).isNotEmpty());
    CHECK (r.st.undo() && r.st.getNumTracks() == 1 && ! r.st.usesInstrumentOutputs (0));
    CHECK (r.st.redo() && r.st.getNumTracks() == 3 && r.st.usesInstrumentOutputs (0));
}

TEST_CASE ("Conexiones: las salidas separadas llegan a la vez que la principal, y se guardan")
{
    Rig r;
    const int t = r.addMidi ("batería", { { 1.0, 1.0, 36, 100 }, { 1.0, 1.0, 38, 100 } });
    r.st.setInstrumentLoader ([] (const studio::InstrumentRef&, double, int, auto done) { done (instruments::createPluginInstrument (kit(), "mentira"), {}); });
    r.st.setTrackInstrument (t, instruments::createPluginInstrument (kit(), "mentira"), { "2", "mentira", "Batería" }, false);
    CHECK (r.st.separateInstrumentOutputs (t, { 1 }).isEmpty());
    // Un pedal que retrasa en la pista: las notas se adelantan, y la otra salida tiene que esperar
    auto late = std::make_unique<FakePlugin> (Buses().withInput ("In", stereo).withOutput ("Out", stereo),
        [line = std::make_shared<std::vector<float>> (700, 0.0f), pos = std::make_shared<std::size_t> (0)] (FakePlugin&, juce::AudioBuffer<float>& a, juce::MidiBuffer&)
        {
            for (int i = 0; i < a.getNumSamples(); ++i)
            {
                const float in = a.getSample (0, i);
                a.setSample (0, i, (*line)[*pos]);
                a.setSample (1, i, (*line)[*pos]);
                (*line)[*pos] = in;
                *pos = (*pos + 1) % line->size();
            }
        }, 700);
    r.st.getChain (0).insert (0, slotOf (std::move (late)));
    r.st.chainStructureChanged (0);
    r.play (300);
    const float gain = r.st.getTrack (0).instrument->host.getGain();
    CHECK (near (r.left[47990], 0.0));
    CHECK (near (r.left[48010], gain, 0.02));                    // las dos juntas desde la misma muestra

    r.st.getChain (0).remove (0);
    CHECK (r.st.saveProject().isEmpty());
    const auto xml = juce::XmlDocument::parse (r.folder.getChildFile ("project.xml"));
    CHECK (xml->getIntAttribute ("version") == 8);
    const auto folder = r.folder;
    r.st.closeProject();
    CHECK (r.st.openProject (folder).isEmpty());
    CHECK (r.st.getInstrumentOutputBus (0, 1) == r.id (1));
    r.play (300);
    CHECK (near (at (r.left, 1.5), gain));
    r.st.removeTrack (1);
    CHECK (! r.st.usesInstrumentOutputs (0));
    r.play (300);
    CHECK (near (at (r.left, 1.5), 0.5 * gain));
}

TEST_CASE ("Conexiones: cada pista escucha su teclado y su canal")
{
    Rig r;
    const int a = r.addMidi ("a"), b = r.addMidi ("b"), all = r.addMidi ("todos"), gone = r.addMidi ("sin conectar");
    r.st.setTrackMidiInput (a, { { {}, "teclado A" }, 0 });
    r.st.setTrackMidiInput (b, { { {}, "teclado B" }, 3 });
    r.st.setTrackMidiInput (gone, { { {}, "teclado C" }, 0 });
    for (int t = 0; t < 4; ++t)
        r.st.getControls (t).armed.store (true);
    const auto held = [&] (int t) { return r.st.getTrack (t).instrument->liveHeldCount; };

    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 0);     // teclado A
    midi.addEvent (juce::MidiMessage::noteOn (1, 62, 0.8f), 1);     // teclado B, canal 1
    midi.addEvent (juce::MidiMessage::noteOn (3, 64, 0.8f), 2);     // teclado B, canal 3
    r.run (1, &midi, { 1, 2, 2 });
    CHECK (held (a) == 1 && held (b) == 1 && held (all) == 3 && held (gone) == 0);

    juce::MidiBuffer screen;                                        // el teclado en pantalla toca en todas
    screen.addEvent (juce::MidiMessage::noteOn (1, 70, 0.8f), 0);
    r.run (1, &screen, { 0 });
    CHECK (held (a) == 2 && held (gone) == 1);

    // Soltar en otro teclado no apaga la nota de este; y al cambiar de entrada, la que estaba pisada se puede soltar
    juce::MidiBuffer off;
    off.addEvent (juce::MidiMessage::noteOff (1, 60), 0);
    r.run (1, &off, { 2 });
    CHECK (held (a) == 2);
    r.st.setTrackMidiInput (a, { { {}, "teclado B" }, 0 });
    r.run (1, &off, { 1 });
    CHECK (held (a) == 1);

    CHECK (r.st.saveProject().isEmpty());
    const auto folder = r.folder;
    r.st.closeProject();
    CHECK (r.st.openProject (folder).isEmpty());
    CHECK (r.st.getTrack (b).midiInput.channel == 3 && r.st.getTrack (b).midiInput.device.name == "teclado B");
}

TEST_CASE ("Conexiones: se graba solo lo del teclado de la pista, y donde se tocó")
{
    Rig r;
    const int a = r.addMidi ("a"), b = r.addMidi ("b");
    r.st.setTrackMidiInput (a, { { {}, "teclado A" }, 0 });
    r.st.setTrackMidiInput (b, { { {}, "teclado B" }, 0 });
    r.st.getControls (a).armed.store (true);
    r.st.getControls (b).armed.store (true);
    CHECK (r.st.record().isEmpty());
    r.run (10);
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, 60, 0.8f), 100);
    midi.addEvent (juce::MidiMessage::noteOn (1, 62, 0.8f), 200);
    r.run (1, &midi, { 1, 2 });
    r.run (10);
    juce::MidiBuffer off;
    off.addEvent (juce::MidiMessage::noteOff (1, 60), 0);
    off.addEvent (juce::MidiMessage::noteOff (1, 62), 0);
    r.run (2, &off, { 1, 2 });
    r.st.stop();
    r.st.completeRecording (true);
    const auto notes = [&] (int t) { return r.st.getClip (r.st.getTrack (t).clips.at (0).clipId)->midi->notes; };
    CHECK (notes (a).size() == 1 && notes (a)[0].pitch == 60 && near (notes (a)[0].start, (10 * block + 100) / rate, 1.0e-4));
    CHECK (notes (b).size() == 1 && notes (b)[0].pitch == 62 && near (notes (b)[0].start, (10 * block + 200) / rate, 1.0e-4));
}

TEST_CASE ("Conexiones: una pista toca un equipo de fuera")
{
    Rig r;
    const int t = r.addMidi ("sinte", { { 0.5, 0.5, 60, 100 }, { 1.5, 0.5, 64, 90 } });
    r.play (400);
    CHECK (r.sink.notes.empty());
    r.st.setTrackMidiOutput (t, { { {}, "sinte" }, 5, false });
    CHECK ((r.sink.ports == std::vector<int> { 1 }));
    CHECK ((r.st.getExternalOnlyTracks() == juce::StringArray { "sinte" }));
    r.play (400);
    std::vector<Sink::Sent> on;
    for (const auto& s : r.sink.notes)
        if ((s.status & 0xf0) == 0x90 && s.b > 0)
            on.push_back (s);
    CHECK (on.size() == 2 && on[0].status == 0x94 && on[0].a == 60 && on[0].at == 24000 && on[1].a == 64 && on[1].at == 72000);
    CHECK (*std::max_element (r.left.begin(), r.left.end()) < 1.0e-6f);          // su instrumento calla

    // Lo que retrasan los pedales no adelanta al equipo
    r.st.getChain (t).insert (0, slotOf (passing (900)));
    r.st.chainStructureChanged (t);
    r.play (200);
    const auto first = std::find_if (r.sink.notes.begin(), r.sink.notes.end(), [] (const auto& s) { return (s.status & 0xf0) == 0x90 && s.b > 0; });
    CHECK (first != r.sink.notes.end() && first->at == 24000);
    r.st.getChain (t).remove (0);

    // Parar a mitad de una nota la apaga; en silencio no empieza ninguna
    r.play (120);
    r.st.stop();
    r.run (2);
    CHECK (std::any_of (r.sink.notes.begin(), r.sink.notes.end(), [] (const auto& s) { return s.status == 0x84 && s.a == 60; }));
    r.st.getControls (t).mute.store (true);
    r.play (400);
    CHECK (std::none_of (r.sink.notes.begin(), r.sink.notes.end(), [] (const auto& s) { return (s.status & 0xf0) == 0x90 && s.b > 0; }));
    r.st.getControls (t).mute.store (false);

    // Lo que se toca sale ya
    r.st.stop();
    r.run (2);
    r.sink.notes.clear();
    r.st.getControls (t).armed.store (true);
    juce::MidiBuffer midi;
    midi.addEvent (juce::MidiMessage::noteOn (1, 72, 0.8f), 30);
    r.run (1, &midi, { 1 });
    CHECK (r.sink.notes.size() == 1 && r.sink.notes[0].at == -1 && r.sink.notes[0].status == 0x94 && r.sink.notes[0].a == 72);

    // Al quitar la salida se apaga lo que quedara, y vuelve a sonar el instrumento
    const int before = r.sink.allSilenced;
    r.st.setTrackMidiOutput (t, {});
    CHECK (r.sink.allSilenced > before && r.sink.ports.empty());
    r.play (400);
    CHECK (*std::max_element (r.left.begin(), r.left.end()) > 0.01f && r.sink.notes.empty());
}

TEST_CASE ("Conexiones: si el equipo no está, la pista calla y se acuerda de él")
{
    Rig r;
    const int t = r.addMidi ("sinte", { { 0.0, 1.0, 60, 100 } });
    r.st.setTrackMidiOutput (t, { { "id", "caja" }, 10, true });
    r.play (50);
    CHECK (! r.sink.notes.empty() && r.sink.notes[0].status == 0x99);
    CHECK (*std::max_element (r.left.begin(), r.left.end()) > 0.01f);            // y además su instrumento
    r.connected.erase ("caja");
    r.st.midiPortsChanged();
    r.st.setTrackMidiOutput (t, { { "id", "caja" }, 10, false });
    r.play (50);
    CHECK (r.sink.notes.empty() && *std::max_element (r.left.begin(), r.left.end()) < 1.0e-6f);
    CHECK (r.st.saveProject().isEmpty());
    const auto folder = r.folder;
    r.st.closeProject();
    r.connected["caja"] = 2;
    CHECK (r.st.openProject (folder).isEmpty());
    CHECK ((r.st.getTrack (t).midiOutput == studio::MidiOutputChoice { { "id", "caja" }, 10, false }));
    r.play (50);
    CHECK (! r.sink.notes.empty() && r.sink.notes[0].port == 2);
}

TEST_CASE ("Conexiones: el reloj sale con la canción y no se para al dar la vuelta el bucle")
{
    Rig r;
    r.addMidi ("a", { { 0.0, 1.0, 60, 100 } });
    r.st.setLoopRange (0, 48000);
    r.st.setLoopEnabled (true);
    r.play (600);                                                // 3,2 s: tres vueltas y pico
    int ticks = 0, starts = 0, stops = 0;
    bool even = true;
    int last = -1000;
    for (const auto& s : r.sink.clock)
    {
        starts += s.status == 0xfa || s.status == 0xfb;
        stops += s.status == 0xfc;
        if (s.status == 0xf8)
        {
            ++ticks;
            even = even && s.at - last == 1000;
            last = s.at;
        }
    }
    CHECK (starts == 1 && stops == 0 && ticks == 154 && even);
}

TEST_CASE ("Conexiones: la orden de reproducir puede esperar a los demás")
{
    Rig r;
    r.addAudio ("pista", 0.5f);
    r.st.locate (24000);
    r.run (1);
    r.st.holdPlay (true);
    r.st.play();
    const auto waiting = r.st.pendingPlay();
    CHECK (waiting.has_value() && near (waiting->beat, 1.0) && r.st.isWaitingToPlay());
    r.run (3);
    CHECK (! r.st.isPlaying() && r.st.getPosition() == 24000);
    r.st.stop();                                                 // se puede cancelar
    r.run (1);
    CHECK (! r.st.isWaitingToPlay() && ! r.st.pendingPlay().has_value());
    r.st.play();
    r.st.holdPlay (false);
    r.run (1);
    CHECK (r.st.isPlaying() && r.st.getPosition() == 24000 + block);
    r.st.stop();
}

TEST_CASE ("Salida MIDI: cada mensaje sale a su hora, y al cerrar no queda nada sonando")
{
    struct Log
    {
        std::mutex lock;
        std::vector<std::pair<double, std::vector<int>>> list;
        std::vector<std::pair<double, std::vector<int>>> copy() { const std::scoped_lock sl (lock); return list; }
    };
    auto log = std::make_shared<Log>();
    struct Device final : midi::MidiOutputs::Device
    {
        explicit Device (std::shared_ptr<Log> l) : log (std::move (l)) {}
        void send (const std::uint8_t* d, int size) override
        {
            const std::scoped_lock sl (log->lock);
            log->list.push_back ({ juce::Time::getMillisecondCounterHiRes(), std::vector<int> (d, d + size) });
        }
        std::shared_ptr<Log> log;
    };
    {
        midi::MidiOutputs out;
        out.setOpener ([log] (const juce::String& id) -> std::unique_ptr<midi::MidiOutputs::Device> { return id == "ocupada" ? nullptr : std::make_unique<Device> (log); });
        out.devicesChanged ({ juce::MidiDeviceInfo ("Sinte", "nuevo"), juce::MidiDeviceInfo ("Otra", "ocupada") });
        const int port = out.portFor ("viejo", "Sinte");            // el identificador ha cambiado: por el nombre
        CHECK (port > 0 && port == out.portFor ("nuevo", "Sinte"));
        const std::uint8_t on[3] { 0x90, 60, 100 }, second[3] { 0x90, 61, 100 }, tick = 0xf8;
        out.sendNow (port, on, 3);                                  // cerrada: no hace nada
        out.usePorts ({ port, out.portFor ("ocupada", "Otra") });
        CHECK ((out.getProblems() == juce::StringArray { "Otra" }));

        const double start = juce::Time::getMillisecondCounterHiRes();
        out.beginBlock (start + 60.0, 48000.0);
        out.send (port, 960, second, 3);                            // 20 ms después
        out.send (port, 0, on, 3);
        out.sendClock (0, &tick, 1);                                // nadie ha pedido reloj
        juce::Thread::sleep (150);
        auto sent = log->copy();
        CHECK (sent.size() == 2);
        if (sent.size() == 2)
        {
            CHECK (sent[0].second[1] == 60 && sent[1].second[1] == 61);
            CHECK (sent[0].first - start > 58.0 && sent[0].first - start < 75.0);
            CHECK (sent[1].first - start > 78.0 && sent[1].first - start < 95.0);
        }

        // Silenciar un canal apaga lo que suena y olvida lo que estaba por salir
        out.beginBlock (juce::Time::getMillisecondCounterHiRes() + 80.0, 48000.0);
        const std::uint8_t late[3] { 0x90, 70, 100 };
        out.send (port, 0, late, 3);
        out.silence (port, 0);
        juce::Thread::sleep (150);
        sent = log->copy();
        const auto has = [&] (int status, int note) { return std::any_of (sent.begin(), sent.end(), [&] (const auto& s) { return s.second[0] == status && s.second[1] == note; }); };
        CHECK (has (0x80, 60) && has (0x80, 61) && ! has (0x90, 70));

        out.setClockPorts ({ juce::MidiDeviceInfo ("Sinte", "nuevo") });
        CHECK (out.hasClock() && out.sendsClock ("nuevo"));
        out.beginBlock (juce::Time::getMillisecondCounterHiRes(), 48000.0);
        out.sendClock (0, &tick, 1);
        out.sendNow (port, on, 3);
        juce::Thread::sleep (50);
        const std::scoped_lock sl (log->lock);
        CHECK (std::any_of (log->list.begin(), log->list.end(), [] (const auto& s) { return s.second[0] == 0xf8; }));
        log->list.clear();
    }
    CHECK (! log->list.empty() && log->list[0].second[0] == 0x80 && log->list[0].second[1] == 60);
}
