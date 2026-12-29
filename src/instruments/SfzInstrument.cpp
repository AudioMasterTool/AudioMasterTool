#include "instruments/Instrument.h"
#include "i18n/I18n.h"
#include "sfz/SfzFile.h"

#include <sfizz.hpp>
#include <sfizz_message.h>

#include <algorithm>
#include <atomic>
#include <deque>
#include <memory>
#include <string>
#include <vector>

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
                findControls();
                return true;
            }

            Kind kind() const noexcept override { return Kind::sfz; }
            juce::String name() const override  { return file.getFileNameWithoutExtension().replaceCharacter ('_', ' '); }

            void prepare (double sampleRate, int maxBlockSize) override
            {
                synth.setSampleRate (static_cast<float> (sampleRate));
                synth.setSamplesPerBlock (juce::jmax (16, maxBlockSize));
            }

            const std::vector<dsp::fx::ParamInfo>& parameters() const override { return infos; }

            void setParameter (int index, float value) noexcept override
            {
                if (! juce::isPositiveAndBelow (index, static_cast<int> (infos.size())) || ! std::isfinite (value))
                    return;
                auto& c = controls[static_cast<size_t> (index)];
                value = juce::jlimit (0.0f, 1.0f, value);
                // Sin cambio no se manda: pisaría lo que haya puesto un controlador MIDI
                if (std::abs (c.value.exchange (value) - value) < 1.0e-6f)
                    return;
                c.pending.store (true, std::memory_order_release);
                anyPending.store (true, std::memory_order_release);
            }

            float getParameter (int index) const noexcept override
            {
                return juce::isPositiveAndBelow (index, static_cast<int> (infos.size())) ? controls[static_cast<size_t> (index)].value.load() : 0.0f;
            }

            juce::MemoryBlock saveState() override
            {
                // Solo lo cambiado: si la biblioteca se actualiza con otros valores de partida, el resto los sigue
                juce::String text;
                for (size_t i = 0; i < infos.size(); ++i)
                    if (const float v = controls[i].value.load(); std::abs (v - infos[i].defaultValue) > 1.0e-5f)
                        text << infos[i].id << "=" << juce::String (v, 5) << ";";
                return { text.toRawUTF8(), text.getNumBytesAsUTF8() };
            }

            void restoreState (const juce::MemoryBlock& state) override
            {
                for (size_t i = 0; i < infos.size(); ++i)
                    setParameter (static_cast<int> (i), infos[i].defaultValue);
                for (const auto& item : juce::StringArray::fromTokens (state.toString(), ";", {}))
                    if (item.containsChar ('='))
                        setParameter (parameterIndex (item.upToFirstOccurrenceOf ("=", false, false).toStdString()),
                                      item.fromFirstOccurrenceOf ("=", false, false).getFloatValue());
            }

            void process (juce::AudioBuffer<float>& out, const juce::MidiBuffer& midi) noexcept override
            {
                const int numSamples = out.getNumSamples();
                sendPending (false);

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
                    {
                        synth.cc (delay, m.getControllerNumber(), m.getControllerValue());
                        if (m.isResetAllControllers())
                            resend = true;      // vuelven a los valores del archivo: los del usuario, otra vez
                    }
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
                if (std::exchange (resend, false))
                    sendPending (true);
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
            /** Un mando del archivo: un controlador MIDI, de 0 a 1. */
            struct Control
            {
                int cc = 0;
                std::atomic<float> value { 0.0f };
                std::atomic<bool> pending { false };
            };

            /** Hilo de audio: pasa a sfizz lo que se ha movido ('changed': todo lo que no esté en su valor de partida). */
            void sendPending (bool changed) noexcept
            {
                if (! anyPending.exchange (false, std::memory_order_acquire) && ! changed)
                    return;
                for (size_t i = 0; i < infos.size(); ++i)
                {
                    auto& c = controls[i];
                    if (c.pending.exchange (false, std::memory_order_acquire) || (changed && std::abs (c.value.load() - infos[i].defaultValue) > 1.0e-6f))
                        synth.automateHdcc (0, c.cc, c.value.load());
                }
            }

            /** Lo que contesta sfizz a una pregunta. */
            struct Answer
            {
                float number = 0.0f;
                std::vector<std::uint8_t> bits;
                static void receive (void* data, int, const char*, const char* sig, const sfizz_arg_t* args)
                {
                    auto& a = *static_cast<Answer*> (data);
                    if (sig[0] == 'f')
                        a.number = args[0].f;
                    else if (sig[0] == 'b')
                        a.bits.assign (args[0].b->data, args[0].b->data + args[0].b->size);
                }
            };

            /** Los controladores que usa el archivo, con el nombre que les da (al cargar, antes de que suene). */
            void findControls()
            {
                Answer answer;
                const auto client = ::sfz::Sfizz::createClient (&answer);
                ::sfz::Sfizz::setReceiveCallback (*client, &Answer::receive);
                synth.sendMessage (*client, 0, "/cc/slots", "", nullptr);
                const auto used = [bits = answer.bits] (int cc)
                { return static_cast<size_t> (cc / 8) < bits.size() && (bits[static_cast<size_t> (cc / 8)] >> (cc % 8) & 1) != 0; };
                const auto labels = synth.getCCLabels();        // en el orden del archivo
                const auto labelOf = [&labels] (int cc) -> std::string
                {
                    for (const auto& [number, text] : labels)
                        if (number == cc)
                            return text;
                    return {};
                };

                std::vector<std::pair<int, std::string>> found;
                const auto add = [&] (int cc, std::string name)
                {
                    if (used (cc) && std::none_of (found.begin(), found.end(), [cc] (const auto& f) { return f.first == cc; }))
                        found.emplace_back (cc, std::move (name));
                };
                for (const auto& [cc, text] : labels)
                {
                    // Volumen, panorama y expresión los pone sfizz en todos: solo cuentan si el archivo les da otro uso
                    const bool standard = (cc == 7 && text == "Volume") || (cc == 10 && text == "Pan") || (cc == 11 && text == "Expression");
                    if (! standard && ! isPlayed (cc))
                        add (cc, readableName (text));
                }
                for (int cc = 0; cc < maxControllers; ++cc)
                    if (cc != 7 && cc != 10 && cc != 11 && ! isPlayed (cc) && labelOf (cc).empty())
                        add (cc, cc == 1 ? amt::i18n::tr ("Rueda de modulación") : "CC " + std::to_string (cc));

                controls = std::vector<Control> (found.size());
                for (size_t i = 0; i < found.size(); ++i)
                {
                    const auto cc = found[i].first;
                    const auto path = "/cc" + std::to_string (cc) + "/default";
                    answer.number = 0.0f;
                    synth.sendMessage (*client, 0, path.c_str(), "", nullptr);
                    texts.push_back ("cc" + std::to_string (cc));
                    const char* id = texts.back().c_str();
                    texts.push_back (found[i].second);
                    const float start = juce::jlimit (0.0f, 1.0f, answer.number);
                    infos.push_back ({ id, texts.back().c_str(), 0.0f, 1.0f, start, "%" });
                    controls[i].cc = cc;
                    controls[i].value.store (start);
                }
            }

            /** Los que se tocan (pedales) o calcula el propio reproductor (fuerza, tecla, azar...): no son mandos. */
            static bool isPlayed (int cc) noexcept
            {
                return cc == 64 || cc == 66 || cc == 67 || (cc >= 120 && cc <= 141);
            }

            /** El nombre del archivo en UTF-8: hay bibliotecas antiguas escritas en Latin-1. */
            static std::string readableName (const std::string& text)
            {
                if (juce::CharPointer_UTF8::isValidString (text.c_str(), static_cast<int> (text.size())))
                    return juce::String::fromUTF8 (text.c_str()).trim().toStdString();
                juce::String latin;
                for (const char c : text)
                    latin << juce::String::charToString (static_cast<juce::juce_wchar> (static_cast<unsigned char> (c)));
                return latin.trim().toStdString();
            }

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

            static constexpr int maxControllers = 512;      // los que admite sfizz

            juce::File file;
            ::sfz::Sfizz synth;
            std::deque<std::string> texts;                  // identificadores y nombres: infos apunta aquí (no se mueven)
            std::vector<dsp::fx::ParamInfo> infos;
            std::vector<Control> controls;
            std::atomic<bool> anyPending { false };
            bool resend = false;                            // hilo de audio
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
