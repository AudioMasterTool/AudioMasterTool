#include "instruments/Instrument.h"
#include "i18n/I18n.h"
#include "dsp/DrumSampler.h"
#include "dsp/DrumSynth.h"
#include "dsp/TestSynth.h"

namespace amt::instruments
{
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
