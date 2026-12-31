// Lo que conecta el Estudio con lo de fuera: teclado y equipo de cada pista, salidas de los instrumentos y Ableton Link.
#include "modules/studio/StudioComponent.h"
#include "i18n/I18n.h"
#include "ui/AmtLookAndFeel.h"

#include <juce_audio_devices/juce_audio_devices.h>

namespace amt::modules
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

        bool isSame (const studio::MidiDevice& saved, const juce::MidiDeviceInfo& info)
        {
            return saved.identifier == info.identifier || (saved.name.isNotEmpty() && saved.name == info.name);
        }

        /** Los aparatos conectados y, si el elegido no está, también él (para que se vea qué falta). */
        struct Listed { studio::MidiDevice device; bool present, chosen; };
        std::vector<Listed> listDevices (const juce::Array<juce::MidiDeviceInfo>& available, const studio::MidiDevice& chosen)
        {
            std::vector<Listed> list;
            bool found = ! chosen.isSet();
            // Primero el identificador exacto: puede haber dos aparatos con el mismo nombre
            const bool exact = std::any_of (available.begin(), available.end(), [&] (const auto& d) { return d.identifier == chosen.identifier; });
            for (const auto& d : available)
            {
                const bool is = ! found && (exact ? d.identifier == chosen.identifier : isSame (chosen, d));
                found = found || is;
                list.push_back ({ { d.identifier, d.name }, true, is });
            }
            if (! found)
                list.push_back ({ chosen, false, true });
            return list;
        }
    }

    void StudioComponent::addConnectionItems (juce::PopupMenu& m, int index)
    {
        const auto& track = studio.getTrack (index);
        const bool free = ! studio.isRecording() && ! exporting && ! track.isFrozen();
        const int id = track.id;
        std::weak_ptr<bool> weak = alive;

        // Todo lo elegido se busca otra vez por la pista: con el menú abierto puede haber cambiado de sitio
        const auto setInput = [this, weak, id] (const studio::MidiInputChoice& choice) -> std::function<void()>
        {
            return [this, weak, id, choice] { if (weak.lock() != nullptr) studio.setTrackMidiInput (studio.trackIndexForId (id), choice); };
        };
        const auto setOutput = [this, weak, id] (const studio::MidiOutputChoice& choice) -> std::function<void()>
        {
            return [this, weak, id, choice] { if (weak.lock() != nullptr) studio.setTrackMidiOutput (studio.trackIndexForId (id), choice); };
        };
        const auto labelOf = [] (const Listed& d) { return d.present ? d.device.name : d.device.name + u (" (no está conectado)"); };

        // --- Qué teclado toca en ella
        {
            const auto& now = track.midiInput;
            juce::PopupMenu input, channels;
            input.addItem (u ("Todos los teclados"), true, ! now.device.isSet(), setInput ({ {}, now.channel }));
            input.addSeparator();
            for (const auto& d : listDevices (juce::MidiInput::getAvailableDevices(), now.device))
            {
                const bool off = d.present && ! engine.getDeviceManager().isMidiInputDeviceEnabled (d.device.identifier);
                input.addItem (labelOf (d) + (off ? u (" (apagado en Dispositivos)") : juce::String()), true, d.chosen, setInput ({ d.device, now.channel }));
            }
            input.addSeparator();
            channels.addItem (u ("Todos los canales"), true, now.channel == 0, setInput ({ now.device, 0 }));
            for (int c = 1; c <= 16; ++c)
                channels.addItem (u ("Canal ") + juce::String (c), true, now.channel == c, setInput ({ now.device, c }));
            input.addSubMenu (now.channel == 0 ? u ("Canal: todos") : u ("Canal ") + juce::String (now.channel), channels);
            m.addSubMenu (u ("Entrada MIDI: ") + (now.device.isSet() ? now.device.name : u ("todos los teclados"))
                              + (now.channel > 0 ? u (", canal ") + juce::String (now.channel) : juce::String()), input, free);
        }

        // --- A qué equipo de fuera van sus notas
        {
            const auto& now = track.midiOutput;
            juce::PopupMenu output, channels;
            output.addItem (u ("Ninguna: suena su instrumento"), true, ! now.device.isSet(), setOutput ({ {}, now.channel, now.instrumentToo }));
            output.addSeparator();
            const auto devices = listDevices (juce::MidiOutput::getAvailableDevices(), now.device);
            for (const auto& d : devices)
                output.addItem (labelOf (d), true, d.chosen, setOutput ({ d.device, now.channel, now.instrumentToo }));
            if (devices.empty())
                output.addItem (u ("No hay ninguna salida MIDI conectada"), false, false, [] {});
            output.addSeparator();
            for (int c = 1; c <= 16; ++c)
                channels.addItem (u ("Canal ") + juce::String (c), true, now.channel == c, setOutput ({ now.device, c, now.instrumentToo }));
            output.addSubMenu (u ("Canal ") + juce::String (now.channel), channels, now.device.isSet());
            output.addItem (u ("Que suene también su instrumento"), now.device.isSet(), now.instrumentToo, setOutput ({ now.device, now.channel, ! now.instrumentToo }));
            m.addSubMenu (u ("Salida MIDI: ") + (now.device.isSet() ? now.device.name + u (", canal ") + juce::String (now.channel) : u ("ninguna")), output, free);
        }

        // --- Las otras salidas del instrumento
        if (const auto names = studio.getInstrumentOutputs (index); ! names.isEmpty())
        {
            const auto separate = [this, weak, id] (std::vector<int> outputs) -> std::function<void()>
            {
                return [this, weak, id, outputs = std::move (outputs)]
                {
                    if (weak.lock() != nullptr)
                        separateOutputs (id, outputs);
                };
            };
            juce::PopupMenu outputs;
            outputs.addSectionHeader (u ("La salida principal sigue en la pista; las demás no se oyen hasta llevarlas a un bus"));
            std::vector<int> pending;
            for (int i = 0; i < names.size(); ++i)
                if (studio.getInstrumentOutputBus (index, i + 1) == 0)
                    pending.push_back (i + 1);
            outputs.addItem (u ("Todas, cada una a su bus"), ! pending.empty(), false, separate (pending));
            outputs.addSeparator();
            for (int i = 0; i < names.size(); ++i)
            {
                const int bus = studio.trackIndexForId (studio.getInstrumentOutputBus (index, i + 1));
                outputs.addItem (juce::String (i + 2) + ". " + names[i] + (bus >= 0 ? juce::String::fromUTF8 (" → ") + studio.getTrack (bus).name : juce::String()),
                                 bus < 0, bus >= 0, separate ({ i + 1 }));
            }
            m.addSubMenu (u ("Salidas del instrumento"), outputs, free);
        }
    }

    juce::PopupMenu StudioComponent::linkMenu()
    {
        std::weak_ptr<bool> weak = alive;
        juce::PopupMenu m;
        for (const auto& line : juce::StringArray::fromLines (link.describe()))
            m.addSectionHeader (line);
        const bool on = link.isEnabled();
        m.addItem (u ("Tocar a la vez que otros (Ableton Link)"), true, on, [this, weak] { if (weak.lock() != nullptr) link.setEnabled (! link.isEnabled()); });
        m.addItem (u ("Arrancar y parar con los demás"), on, link.isStartStopSync(), [this, weak] { if (weak.lock() != nullptr) link.setStartStopSync (! link.isStartStopSync()); });
        m.addSeparator();
        const bool other = link.hasOtherTempo() && ! studio.isRecording();
        m.addItem (u ("Poner la canción al tempo de la sesión"), other, false, [this, weak]
        {
            if (weak.lock() == nullptr || ! link.hasOtherTempo())
                return;
            if (studio.isPlaying())
                studio.stop();
            const double bpm = juce::jlimit (studio::TempoMap::minBpm, studio::TempoMap::maxBpm, std::round (link.getSessionTempo() * 100.0) / 100.0);
            applyTempoMap (studio.getTempoMap().withInitial (bpm, studio.getBeatsPerBar()), u ("Cambiar el tempo"));
        });
        m.addItem (u ("Poner la sesión al tempo de la canción (se lo cambia a todos)"), other, false, [this, weak] { if (weak.lock() != nullptr) link.useSongTempo(); });
        return m;
    }

    void StudioComponent::refreshLink()
    {
        linkButton.setToggleState (link.isEnabled(), juce::dontSendNotification);
        linkButton.setButtonText (link.getNumPeers() > 0 ? "LINK " + juce::String (link.getNumPeers()) : "LINK");
        linkButton.setTooltip (u ("Ableton Link: tocar a la vez que otros programas y aparatos de la red") + "\n" + link.describe());
        linkButton.setColour (juce::TextButton::buttonOnColourId, link.hasOtherTempo() ? ui::Colours::bad.darker (0.3f) : ui::Colours::amberDeep);
    }
}
