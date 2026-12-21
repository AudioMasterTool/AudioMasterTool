#include "instruments/Instrument.h"
#include "i18n/I18n.h"

#include <sfizz.hpp>

namespace amt::instruments
{
    namespace
    {
        class SfzInstrument final : public Instrument
        {
        public:
            explicit SfzInstrument (const juce::File& f) : file (f) {}

            bool load (juce::String& error)
            {
                // sfizz trabaja con rutas UTF-8 (también en Windows).
                if (! synth.loadSfzFile (file.getFullPathName().toStdString()))
                {
                    error = juce::String::fromUTF8 (amt::i18n::tr ("No se pudo leer el archivo SFZ."));
                    return false;
                }

                if (synth.getNumRegions() <= 0)
                {
                    error = juce::String::fromUTF8 (amt::i18n::tr ("El archivo SFZ no contiene ninguna región con sonido."));
                    return false;
                }

                synth.setNumVoices (128);
                return true;
            }

            Kind kind() const noexcept override { return Kind::sfz; }
            juce::String name() const override  { return file.getFileNameWithoutExtension().replaceCharacter ('_', ' '); }

            void prepare (double sampleRate, int maxBlockSize) override
            {
                synth.setSampleRate (static_cast<float> (sampleRate));
                synth.setSamplesPerBlock (juce::jmax (16, maxBlockSize));
            }

            void process (juce::AudioBuffer<float>& out, const juce::MidiBuffer& midi) noexcept override
            {
                const int numSamples = out.getNumSamples();

                for (const auto metadata : midi)
                {
                    const auto& m = metadata.getMessage();
                    const int delay = juce::jlimit (0, juce::jmax (0, numSamples - 1), metadata.samplePosition);

                    if (m.isNoteOn())
                        synth.noteOn (delay, m.getNoteNumber(), m.getVelocity());
                    else if (m.isNoteOff())
                        synth.noteOff (delay, m.getNoteNumber(), m.getVelocity());
                    else if (m.isController())
                        synth.cc (delay, m.getControllerNumber(), m.getControllerValue());
                    else if (m.isPitchWheel())
                        synth.pitchWheel (delay, m.getPitchWheelValue() - 8192);
                    else if (m.isChannelPressure())
                        synth.channelAftertouch (delay, m.getChannelPressureValue());
                    else if (m.isAftertouch())
                        synth.polyAftertouch (delay, m.getNoteNumber(), m.getAfterTouchValue());
                    else if (m.isProgramChange())
                        synth.programChange (delay, m.getProgramChangeNumber());
                }

                float* channels[2] = { out.getWritePointer (0), out.getWritePointer (1) };
                synth.renderBlock (channels, static_cast<size_t> (numSamples), 1);
            }

            void allSoundOff() noexcept override
            {
                // Primero el pedal: si se quedó pisado, las notas siguientes no se soltarían nunca.
                synth.cc (0, 64, 0);
                synth.allSoundOff();
            }

        private:
            juce::File file;
            sfz::Sfizz synth;
        };
    }

    std::unique_ptr<Instrument> createSfzInstrument (const juce::File& file, juce::String& error)
    {
        if (! file.existsAsFile())
        {
            error = juce::String::fromUTF8 (amt::i18n::tr ("No existe el archivo ")) + file.getFullPathName();
            return nullptr;
        }

        auto instrument = std::make_unique<SfzInstrument> (file);
        if (! instrument->load (error))
            return nullptr;

        instrument->setSource (file.getFullPathName());
        return instrument;
    }
}
