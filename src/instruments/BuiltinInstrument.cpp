#include "instruments/Instrument.h"
#include "i18n/I18n.h"
#include "dsp/DrumSampler.h"
#include "dsp/DrumSynth.h"
#include "dsp/SubSynth.h"
#include "dsp/TestSynth.h"

namespace amt::instruments
{
    void addNoteBend (juce::MidiBuffer& buffer, int channel, int note, int cents, int sample) noexcept
    {
        const int value = juce::jlimit (0, 0x3fff, cents + 0x2000);
        const std::uint8_t bytes[7] = { 0xf0, 0x7d, static_cast<std::uint8_t> (channel & 0x0f), static_cast<std::uint8_t> (note & 0x7f),
                                        static_cast<std::uint8_t> (value & 0x7f), static_cast<std::uint8_t> (value >> 7), 0xf7 };
        buffer.addEvent (bytes, 7, sample);
    }

    bool readNoteBend (const std::uint8_t* data, int size, int& note, int& cents) noexcept
    {
        if (size != 7 || data[0] != 0xf0 || data[1] != 0x7d)
            return false;
        note = data[3];
        cents = (data[4] | (data[5] << 7)) - 0x2000;
        return true;
    }

    const std::vector<dsp::fx::ParamInfo>& Instrument::parameters() const
    {
        static const std::vector<dsp::fx::ParamInfo> none;
        return none;
    }

    int Instrument::parameterIndex (std::string_view id) const noexcept
    {
        const auto& list = parameters();
        for (std::size_t i = 0; i < list.size(); ++i)
            if (id == list[i].id)
                return static_cast<int> (i);
        return -1;
    }

    juce::String kindLabel (Instrument::Kind kind)
    {
        switch (kind)
        {
            case Instrument::Kind::builtin: return juce::String::fromUTF8 (amt::i18n::tr ("Incluido"));
            case Instrument::Kind::sfz:     return "SFZ";
            case Instrument::Kind::sf2:     return "SoundFont";
            case Instrument::Kind::plugin:  return "VST3";
        }
        return {};
    }

    namespace
    {
        class BuiltinInstrument final : public Instrument
        {
        public:
            Kind kind() const noexcept override { return Kind::builtin; }
            juce::String name() const override  { return juce::String::fromUTF8 (amt::i18n::tr ("Piano eléctrico (incluido)")); }

            void prepare (double sampleRate, int) override
            {
                synth.prepare (sampleRate);
            }

            void process (juce::AudioBuffer<float>& out, const juce::MidiBuffer& midi) noexcept override
            {
                out.clear();
                const int numSamples = out.getNumSamples();
                int position = 0;

                for (const auto metadata : midi)
                {
                    const int eventPos = juce::jlimit (0, numSamples, metadata.samplePosition);
                    render (out, position, eventPos - position);
                    position = eventPos;
                    if (int note = 0, cents = 0; readNoteBend (metadata.data, metadata.numBytes, note, cents))
                        synth.setNoteBend (note, static_cast<float> (cents) * 0.01f);
                    else
                        handle (metadata.getMessage());
                }

                render (out, position, numSamples - position);
            }

            void allSoundOff() noexcept override { synth.allSoundOff(); }

        private:
            void render (juce::AudioBuffer<float>& out, int start, int count) noexcept
            {
                if (count > 0)
                    synth.render (out.getWritePointer (0, start), out.getWritePointer (1, start), count);
            }

            void handle (const juce::MidiMessage& m) noexcept
            {
                if (m.isNoteOn())
                    synth.noteOn (m.getNoteNumber(), m.getFloatVelocity());
                else if (m.isNoteOff())
                    synth.noteOff (m.getNoteNumber());
                else if (m.isSustainPedalOn())
                    synth.setSustain (true);
                else if (m.isSustainPedalOff())
                    synth.setSustain (false);
                else if (m.isPitchWheel())
                    synth.setPitchBend (static_cast<float> (m.getPitchWheelValue() - 8192) / 8192.0f * 2.0f);
                else if (m.isAllNotesOff())
                    synth.allNotesOff();
                else if (m.isAllSoundOff())
                    synth.allSoundOff();
            }

            dsp::TestSynth synth;
        };
    }

    namespace
    {
        /** Batería sintetizada (la de la caja de ritmos) tocada con notas General MIDI. */
        class BuiltinDrumKit final : public Instrument
        {
        public:
            explicit BuiltinDrumKit (dsp::KitStyle s) : style (s) {}

            Kind kind() const noexcept override { return Kind::builtin; }
            juce::String name() const override
            {
                return juce::String::fromUTF8 (amt::i18n::tr ("Batería incluida (")) + juce::String::fromUTF8 (dsp::kitStyleName (style)) + ")";
            }

            void prepare (double sampleRate, int) override
            {
                // Las muestras se sintetizan aquí (nunca a la vez que process())
                set.samples.clear();
                set.chokeGroups.clear();
                for (int i = 0; i < static_cast<int> (dsp::DrumSound::count); ++i)
                {
                    const auto sound = static_cast<dsp::DrumSound> (i);
                    set.samples.push_back (dsp::synthesiseDrum (sound, style, sampleRate));
                    set.chokeGroups.push_back (dsp::chokeGroup (sound));
                }
                sampler.setSampleSet (&set);
                sampler.reset();
            }

            void process (juce::AudioBuffer<float>& out, const juce::MidiBuffer& midi) noexcept override
            {
                out.clear();
                const int numSamples = out.getNumSamples();
                for (const auto metadata : midi)
                {
                    const auto m = metadata.getMessage();
                    if (m.isAllSoundOff() || m.isAllNotesOff())
                    {
                        sampler.reset();
                        continue;
                    }
                    if (! m.isNoteOn())
                        continue;
                    if (const auto sound = dsp::soundForGeneralMidiNote (m.getNoteNumber()))
                        sampler.trigger (static_cast<int> (*sound), m.getVelocity(), juce::jlimit (0, numSamples - 1, metadata.samplePosition));
                }
                sampler.render (out.getWritePointer (0), out.getWritePointer (1), numSamples);
            }

            void allSoundOff() noexcept override { sampler.reset(); }

        private:
            dsp::KitStyle style;
            dsp::DrumSampleSet set;
            dsp::DrumSampler sampler;
        };
    }

    namespace
    {
        class SynthInstrument final : public Instrument
        {
        public:
            Kind kind() const noexcept override { return Kind::builtin; }
            juce::String name() const override  { return juce::String::fromUTF8 (amt::i18n::tr ("Sintetizador")); }

            void prepare (double sampleRate, int) override { synth.prepare (sampleRate); }
            void setTransport (const studio::SongPlace& song, int) noexcept override { synth.setTransport (song.bpm, song.beat); }
            void advance (double seconds) noexcept override               { synth.advance (seconds); }

            void process (juce::AudioBuffer<float>& out, const juce::MidiBuffer& midi) noexcept override
            {
                const int numSamples = out.getNumSamples();
                int position = 0;
                const auto renderTo = [&] (int end)
                {
                    if (end > position)
                        synth.render (out.getWritePointer (0, position), out.getWritePointer (1, position), end - position);
                    position = std::max (position, end);
                };
                for (const auto metadata : midi)
                {
                    renderTo (juce::jlimit (0, numSamples, metadata.samplePosition));
                    if (int note = 0, cents = 0; readNoteBend (metadata.data, metadata.numBytes, note, cents))
                    {
                        synth.setNoteBend (note, static_cast<float> (cents) * 0.01f);
                        continue;
                    }
                    const auto m = metadata.getMessage();
                    if (m.isNoteOn())
                        synth.noteOn (m.getNoteNumber(), m.getFloatVelocity());
                    else if (m.isNoteOff())
                        synth.noteOff (m.getNoteNumber());
                    else if (m.isPitchWheel())
                        synth.setPitchBend (static_cast<float> (m.getPitchWheelValue() - 8192) / 8192.0f * 2.0f);
                    else if (m.isAllNotesOff())
                        synth.allNotesOff();
                    else if (m.isAllSoundOff())
                        synth.allSoundOff();
                    else if (m.isSustainPedalOn() || m.isSustainPedalOff())
                        synth.setSustain (m.isSustainPedalOn());
                    else if (m.isControllerOfType (1))
                        synth.setModulation (static_cast<float> (m.getControllerValue()) / 127.0f);
                    else if (m.isControllerOfType (11))
                        synth.setExpression (std::pow (static_cast<float> (m.getControllerValue()) / 127.0f, 2.0f));
                }
                renderTo (numSamples);
            }

            void allSoundOff() noexcept override { synth.allSoundOff(); }

            juce::StringArray programNames() const override
            {
                juce::StringArray names;
                for (const auto& p : dsp::SubSynth::presets())
                    names.add (juce::String::fromUTF8 (amt::i18n::tr (p.name)));
                return names;
            }
            int  currentProgram() const override { return program; }
            void selectProgram (int index) override
            {
                if (juce::isPositiveAndBelow (index, static_cast<int> (dsp::SubSynth::presets().size())))
                {
                    program = index;
                    synth.loadPreset (index);
                }
            }

            const std::vector<dsp::fx::ParamInfo>& parameters() const override { return dsp::SubSynth::parameters(); }
            void  setParameter (int index, float value) noexcept override { synth.setParam (index, value); }
            float getParameter (int index) const noexcept override        { return synth.getParam (index); }

            juce::MemoryBlock saveState() override
            {
                juce::String text;
                const auto& list = parameters();
                for (size_t i = 0; i < list.size(); ++i)
                    text << list[i].id << "=" << juce::String (synth.getParam (static_cast<int> (i)), 5) << ";";
                return { text.toRawUTF8(), text.getNumBytesAsUTF8() };
            }
            void restoreState (const juce::MemoryBlock& state) override
            {
                for (const auto& item : juce::StringArray::fromTokens (state.toString(), ";", {}))
                    synth.setParam (parameterIndex (item.upToFirstOccurrenceOf ("=", false, false).toStdString()),
                                    item.fromFirstOccurrenceOf ("=", false, false).getFloatValue());
            }

        private:
            dsp::SubSynth synth;
            int program = 0;
        };
    }

    std::unique_ptr<Instrument> createSynthInstrument()
    {
        auto instrument = std::make_unique<SynthInstrument>();
        instrument->setSource ("synth");
        return instrument;
    }

    std::unique_ptr<Instrument> createBuiltinDrumKit()
    {
        auto instrument = std::make_unique<BuiltinDrumKit> (dsp::KitStyle::acoustic);
        instrument->setSource ("builtin-drums");
        return instrument;
    }

    std::unique_ptr<Instrument> createBuiltinInstrument()
    {
        auto instrument = std::make_unique<BuiltinInstrument>();
        instrument->setSource ("builtin");
        return instrument;
    }
}
