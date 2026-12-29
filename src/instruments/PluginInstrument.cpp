#include "instruments/Instrument.h"
#include "i18n/I18n.h"
#include "plugins/Vst3Preset.h"

#include <atomic>

namespace amt::instruments
{
    namespace
    {
        class PluginInstrument final : public Instrument
        {
        public:
            PluginInstrument (std::unique_ptr<juce::AudioPluginInstance> p, const juce::String& id)
                : plugin (std::move (p))
            {
                setSource (id);
            }

            ~PluginInstrument() override
            {
                plugin->releaseResources();
            }

            Kind kind() const noexcept override { return Kind::plugin; }
            juce::String name() const override  { return plugin->getName(); }
            juce::String pluginClassId() override
            {
                if (classId.isEmpty())
                    classId = plugins::vst3ClassIdOf (*plugin);
                return classId;
            }

            void prepare (double sampleRate, int maxBlockSize) override
            {
                maxBlockSize = juce::jmax (16, maxBlockSize);
                plugin->releaseResources();
                plugin->setNonRealtime (false);
                plugin->setRateAndBufferSizeDetails (sampleRate, maxBlockSize);
                plugin->prepareToPlay (sampleRate, maxBlockSize);

                const int channels = juce::jmax (2, plugin->getTotalNumInputChannels(), plugin->getTotalNumOutputChannels());
                buffer.setSize (channels, maxBlockSize, false, true, true);
            }

            void process (juce::AudioBuffer<float>& out, const juce::MidiBuffer& midi) noexcept override
            {
                const int numSamples = out.getNumSamples();
                juce::AudioBuffer<float> block (buffer.getArrayOfWritePointers(), buffer.getNumChannels(), numSamples);
                block.clear();

                // processBlock puede modificar el MIDI (por ejemplo, arpegiadores): se le da una copia ya reservada.
                midiCopy.clear();
                if (silenceRequested.exchange (false))
                {
                    // Pánico: pedal suelto, todas las notas y todo el sonido apagados en los 16 canales,
                    // antes que cualquier otro mensaje del bloque.
                    for (int ch = 1; ch <= 16; ++ch)
                    {
                        midiCopy.addEvent (juce::MidiMessage::controllerEvent (ch, 64, 0), 0);
                        midiCopy.addEvent (juce::MidiMessage::allNotesOff (ch), 0);
                        midiCopy.addEvent (juce::MidiMessage::allSoundOff (ch), 0);
                    }
                }
                // MIDI de bloques que el plugin no pudo procesar (se le estaba cambiando el estado): va primero,
                // para que ningún apagado de nota se pierda
                if (! heldMidi.isEmpty())
                {
                    for (const auto m : heldMidi)
                        midiCopy.addEvent (m.data, m.numBytes, 0);
                    heldMidi.clear();
                }
                for (const auto m : midi)
                {
                    // Un plugin no entiende la inflexión de una sola nota: va a la rueda, que casi siempre recorre ±2 semitonos
                    if (int note = 0, cents = 0; readNoteBend (m.data, m.numBytes, note, cents))
                        midiCopy.addEvent (juce::MidiMessage::pitchWheel (m.data[2] + 1, juce::jlimit (0, 16383, 8192 + juce::roundToInt (cents * 8191.0 / 200.0))), m.samplePosition);
                    else
                        midiCopy.addEvent (m.data, m.numBytes, m.samplePosition);
                }
                {
                    // Como el reproductor de JUCE: no procesa mientras la interfaz le cambia el estado ni si está
                    // suspendido (sin esperar: el hilo de audio no se bloquea nunca)
                    const juce::ScopedTryLock lock (plugin->getCallbackLock());
                    if (! lock.isLocked() || plugin->isSuspended())
                    {
                        for (const auto m : midiCopy)
                            heldMidi.addEvent (m.data, m.numBytes, 0);
                        out.clear();
                        return;
                    }
                    plugin->processBlock (block, midiCopy);
                }

                const int outputs = plugin->getTotalNumOutputChannels();
                if (outputs <= 0)
                {
                    out.clear();
                    return;
                }

                out.copyFrom (0, 0, block, 0, 0, numSamples);
                out.copyFrom (1, 0, block, outputs > 1 ? 1 : 0, 0, numSamples);
            }

            /** Los plugins no tienen una llamada para callarse: se les manda el pánico por MIDI en el siguiente bloque. */
            void allSoundOff() noexcept override { silenceRequested.store (true); }

            juce::StringArray programNames() const override
            {
                juce::StringArray names;
                const int count = plugin->getNumPrograms();
                if (count <= 1)
                    return names;
                for (int i = 0; i < count; ++i)
                    names.add (plugin->getProgramName (i).isNotEmpty() ? plugin->getProgramName (i)
                                                                       : juce::String::fromUTF8 (amt::i18n::tr ("Programa ")) + juce::String (i + 1));
                return names;
            }

            int  currentProgram() const override      { return plugin->getCurrentProgram(); }
            void selectProgram (int index) override
            {
                const juce::ScopedLock lock (plugin->getCallbackLock());
                plugin->setCurrentProgram (index);
            }

            bool hasEditor() const override { return plugin->hasEditor(); }
            juce::AudioProcessorEditor* createEditor() override { return plugin->createEditorAndMakeActive(); }

            juce::MemoryBlock saveState() override
            {
                juce::MemoryBlock state;
                plugin->getStateInformation (state);
                return state;
            }

            void restoreState (const juce::MemoryBlock& state) override
            {
                if (state.getSize() > 0)
                {
                    const juce::ScopedLock lock (plugin->getCallbackLock());
                    plugin->setStateInformation (state.getData(), static_cast<int> (state.getSize()));
                }
            }

            void reserveMidi (int bytes)
            {
                midiCopy.ensureSize (static_cast<size_t> (bytes));
                heldMidi.ensureSize (static_cast<size_t> (bytes));
            }

        private:
            std::unique_ptr<juce::AudioPluginInstance> plugin;
            juce::String classId;               // se pregunta una vez
            juce::AudioBuffer<float> buffer;
            juce::MidiBuffer heldMidi;          // MIDI pendiente de un bloque que no se pudo procesar (hilo de audio)
            juce::MidiBuffer midiCopy;
            std::atomic<bool> silenceRequested { false };
        };
    }

    std::unique_ptr<Instrument> createPluginInstrument (std::unique_ptr<juce::AudioPluginInstance> plugin,
                                                        const juce::String& identifier)
    {
        if (plugin == nullptr)
            return nullptr;

        auto instrument = std::make_unique<PluginInstrument> (std::move (plugin), identifier);
        instrument->reserveMidi (16384);
        return instrument;
    }
}
