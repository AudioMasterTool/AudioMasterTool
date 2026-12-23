#include "instruments/Instrument.h"
#include "i18n/I18n.h"
#include "sfz/SfzFile.h"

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
                const auto path = file.getFullPathName().toStdString();
                const auto changes = sfzfile::loadChanges (path);

                for (const auto& [name, value] : sfzfile::bankDefinitions (path))
                    synth.addExternalDefinition (name, value);

                bool opened = changes.empty() && synth.loadSfzFile (path);

                if (! opened || synth.getNumRegions() <= 0)
                {
                    // Teclas cambiadas por el usuario, o un archivo que no suena: hay que leerlo.
                    sfzfile::Document document;
                    sfzfile::FileCache cache;
                    if (! sfzfile::read (path, document, cache))
                    {
                        error = juce::String::fromUTF8 (amt::i18n::tr ("No se pudo leer el archivo SFZ."));
                        return false;
                    }

                    if (! changes.empty())
                        opened = synth.loadSfzString (path, sfzfile::textWithChanges (document, changes));

                    if (! opened || synth.getNumRegions() <= 0)
                    {
                        error = explain (document);
                        return false;
                    }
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
                    const int delay = juce::jlimit (0, juce::jmax (0, numSamples - 1), metadata.samplePosition);
                    if (int note = 0, cents = 0; readNoteBend (metadata.data, metadata.numBytes, note, cents))
                    {
                        synth.noteTuning (delay, note, static_cast<float> (cents));
                        continue;
                    }
                    const auto& m = metadata.getMessage();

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

            void setOffline (bool offline) override
            {
                if (! offline)
                {
                    synth.disableFreeWheeling();
                    return;
                }
                // sfizz espera a que lleguen las muestras del disco (en directo, si no llegan a tiempo, la nota se
                // corta). Por defecto cambiaría además a otro interpolador: se le deja el mismo, para que suene igual
                synth.setSampleQuality (::sfz::Sfizz::ProcessFreewheeling, synth.getSampleQuality (::sfz::Sfizz::ProcessLive));
                synth.setOscillatorQuality (::sfz::Sfizz::ProcessFreewheeling, synth.getOscillatorQuality (::sfz::Sfizz::ProcessLive));
                synth.enableFreeWheeling();
            }

        private:
            /** Por qué un SFZ no suena, dicho para quien lo quiere tocar. */
            static juce::String explain (const sfzfile::Document& document)
            {
                using amt::i18n::tr;
                const auto text = [] (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); };

                if (! document.missingIncludes.empty())
                    return juce::String::fromUTF8 (tr ("Le falta otro archivo SFZ que necesita:\n"))
                         + juce::File (text (document.missingIncludes.front())).getFileName();

                if (document.zones.empty())
                    return juce::String::fromUTF8 (tr ("No es un instrumento: solo contiene ajustes que usan otros archivos SFZ."));

                const auto missing = document.missingSamples();
                if (missing.empty())
                    return juce::String::fromUTF8 (tr ("El archivo SFZ no contiene ninguna región con sonido."));

                return juce::String::fromUTF8 (tr ("No se encuentran sus muestras de sonido (faltan %1), por ejemplo:\n%2\n\n"
                                                   "Suele pasar si el archivo es una pieza de otro instrumento de la misma carpeta, "
                                                   "o si la biblioteca se copió sin las muestras."))
                    .replace ("%1", juce::String (static_cast<int> (missing.size())))
                    .replace ("%2", text (missing.front()));
            }

            juce::File file;
            ::sfz::Sfizz synth;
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
