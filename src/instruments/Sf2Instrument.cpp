#include <algorithm>
#include "i18n/I18n.h"
#include "instruments/Instrument.h"

#include <atomic>
#include <vector>

// TinySoundFont es código externo: se compila aquí una sola vez y sin los avisos estrictos del proyecto.
JUCE_BEGIN_IGNORE_WARNINGS_MSVC (4100 4127 4189 4244 4245 4267 4305 4456 4457 4701 4706 4996)
JUCE_BEGIN_IGNORE_WARNINGS_GCC_LIKE ("-Wconversion", "-Wsign-conversion", "-Wfloat-conversion", "-Wfloat-equal",
                                     "-Wshadow", "-Wcast-align", "-Wzero-as-null-pointer-constant", "-Wunused-parameter",
                                     "-Wimplicit-fallthrough", "-Wmissing-field-initializers", "-Wold-style-cast",
                                     "-Wsign-compare", "-Wunused-function", "-Wcast-qual", "-Wuseless-cast",
                                     "-Wdouble-promotion", "-Wimplicit-int-float-conversion")
#define TSF_IMPLEMENTATION
#define TSF_STATIC
#include <tsf.h>
JUCE_END_IGNORE_WARNINGS_GCC_LIKE
JUCE_END_IGNORE_WARNINGS_MSVC

namespace amt::instruments
{
    namespace
    {
        constexpr int midiChannels = 16;
        constexpr int drumChannel = 9;     // canal 10 en numeración MIDI
        constexpr int maxVoices = 128;

        class Sf2Instrument final : public Instrument
        {
        public:
            Sf2Instrument (const juce::File& f, tsf* loaded) : file (f), soundFont (loaded)
            {
                presetCount = tsf_get_presetcount (soundFont);

                // Voces y canales se reservan aquí para no reservar nada en el hilo de audio.
                tsf_set_max_voices (soundFont, maxVoices);
                for (int ch = 0; ch < midiChannels; ++ch)
                {
                    if (ch == drumChannel)
                        tsf_channel_set_presetnumber (soundFont, ch, 0, 1);
                    else
                        tsf_channel_set_presetindex (soundFont, ch, 0);
                }

                for (int i = 0; i < presetCount; ++i)
                {
                    const char* presetName = tsf_get_presetname (soundFont, i);
                    names.add (juce::String (i + 1).paddedLeft ('0', 3) + "  "
                               + juce::String::fromUTF8 (presetName != nullptr ? presetName : "?").trim());
                }
            }

            ~Sf2Instrument() override
            {
                tsf_close (soundFont);
            }

            Kind kind() const noexcept override { return Kind::sf2; }
            juce::String name() const override  { return file.getFileNameWithoutExtension().replaceCharacter ('_', ' '); }

            void prepare (double sampleRate, int maxBlockSize) override
            {
                tsf_set_output (soundFont, TSF_STEREO_UNWEAVED, juce::roundToInt (sampleRate), 0.0f);
                scratch.assign (static_cast<size_t> (juce::jmax (16, maxBlockSize)) * 2, 0.0f);
            }

            void process (juce::AudioBuffer<float>& out, const juce::MidiBuffer& midi) noexcept override
            {
                const int requested = pendingProgram.exchange (-1);
                if (requested >= 0 && requested < presetCount)
                    for (int ch = 0; ch < midiChannels; ++ch)
                        if (ch != drumChannel)
                            tsf_channel_set_presetindex (soundFont, ch, requested);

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

            void allSoundOff() noexcept override
            {
                for (int ch = 0; ch < midiChannels; ++ch)
                {
                    // Primero el pedal: si se quedó pisado, las notas siguientes no se soltarían nunca.
                    tsf_channel_set_sustain (soundFont, ch, 0);
                    tsf_channel_sounds_off_all (soundFont, ch);
                }
            }

            juce::StringArray programNames() const override { return names; }
            int  currentProgram() const override             { return selected.load(); }

            bool selectGeneralMidiProgram (int program) override
            {
                const int index = tsf_get_presetindex (soundFont, 0, std::clamp (program, 0, 127));
                if (index < 0)
                    return false;
                selectProgram (index);
                return true;
            }

            void selectProgram (int index) override
            {
                if (index >= 0 && index < presetCount)
                {
                    selected.store (index);
                    pendingProgram.store (index);
                }
            }

        private:
            void render (juce::AudioBuffer<float>& out, int start, int count) noexcept
            {
                const int capacity = static_cast<int> (scratch.size() / 2);

                while (count > 0)
                {
                    const int chunk = juce::jmin (count, capacity);
                    // Formato "unweaved": primero 'chunk' muestras del canal izquierdo y luego las del derecho.
                    tsf_render_float (soundFont, scratch.data(), chunk, 0);
                    out.copyFrom (0, start, scratch.data(), chunk);
                    out.copyFrom (1, start, scratch.data() + chunk, chunk);
                    start += chunk;
                    count -= chunk;
                }
            }

            void handle (const juce::MidiMessage& m) noexcept
            {
                const int ch = juce::jlimit (0, midiChannels - 1, m.getChannel() - 1);

                if (m.isNoteOn())
                    tsf_channel_note_on (soundFont, ch, m.getNoteNumber(), m.getFloatVelocity());
                else if (m.isNoteOff())
                    tsf_channel_note_off (soundFont, ch, m.getNoteNumber());
                else if (m.isController())
                    tsf_channel_midi_control (soundFont, ch, m.getControllerNumber(), m.getControllerValue());
                else if (m.isPitchWheel())
                    tsf_channel_set_pitchwheel (soundFont, ch, m.getPitchWheelValue());
                else if (m.isProgramChange())
                    tsf_channel_set_presetnumber (soundFont, ch, m.getProgramChangeNumber(), ch == drumChannel ? 1 : 0);
            }

            juce::File file;
            tsf* soundFont = nullptr;
            int presetCount = 0;
            juce::StringArray names;
            std::vector<float> scratch;
            std::atomic<int> pendingProgram { -1 };
            std::atomic<int> selected { 0 };
        };
    }

    std::unique_ptr<Instrument> createSf2Instrument (const juce::File& file, juce::String& error)
    {
        juce::MemoryBlock data;
        if (! file.loadFileAsData (data) || data.getSize() < 12)
        {
            error = juce::String::fromUTF8 (amt::i18n::tr ("No se pudo leer ")) + file.getFullPathName();
            return nullptr;
        }

        // Se carga desde memoria: así funcionan también las rutas con tildes en Windows.
        auto* loaded = tsf_load_memory (data.getData(), static_cast<int> (data.getSize()));
        if (loaded == nullptr)
        {
            error = juce::String::fromUTF8 (amt::i18n::tr ("El archivo no es un SoundFont 2 válido."));
            return nullptr;
        }

        if (tsf_get_presetcount (loaded) <= 0)
        {
            tsf_close (loaded);
            error = juce::String::fromUTF8 (amt::i18n::tr ("El SoundFont no contiene ningún instrumento."));
            return nullptr;
        }

        auto instrument = std::make_unique<Sf2Instrument> (file, loaded);
        instrument->setSource (file.getFullPathName());
        return instrument;
    }
}
