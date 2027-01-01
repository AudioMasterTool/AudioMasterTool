#include "plugins/PluginWorker.h"
#include "plugins/PluginLayout.h"
#include "plugins/PluginBridge.h"
#include "plugins/Vst3Preset.h"
#include "i18n/I18n.h"
#include "i18n/LanguageSetup.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_events/juce_events.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <thread>
#include <vector>

namespace amt::plugins
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

        class Worker final : public juce::ChildProcessWorker,
                             private juce::AudioProcessorListener,
                             private juce::Thread,
                             private juce::Timer,
                             private juce::AudioPlayHead
        {
        public:
            Worker() : juce::Thread ("Audio del plugin") { formats.addFormat (std::make_unique<juce::VST3PluginFormat>()); }
            // No se destruye nunca: el proceso termina de golpe al perder la conexión (ver handleConnectionLost)

        private:
            // --- Mensajes (llegan por otro hilo y se atienden en el de la interfaz, en orden) ------------
            void handleMessageFromCoordinator (const juce::MemoryBlock& message) override
            {
                juce::MessageManager::callAsync ([this, message]
                {
                    Message type {};
                    int id = 0;
                    juce::MemoryBlock content;
                    if (readMessage (message, type, id, content))
                        handle (type, id, content);
                });
            }

            /** El programa se ha cerrado, o ya no quiere este plugin: se cierra con orden, pero si se ha colgado no se le espera. */
            void handleConnectionLost() override
            {
                if (closing.exchange (true))
                    return;
                std::thread ([]
                {
                    std::this_thread::sleep_for (std::chrono::seconds (3));
                    leaveNow();
                }).detach();
                juce::MessageManager::callAsync ([this]
                {
                    stopTimer();
                    stopThread (2000);
                    window.reset();
                    if (plugin != nullptr)
                    {
                        plugin->removeListener (this);
                        plugin->releaseResources();
                        plugin.reset();
                    }
                    leaveNow();
                });
            }

            void answer (int id, const juce::MemoryBlock& content = {}) { sendMessageToCoordinator (packMessage (Message::reply, id, content)); }

            void handle (Message type, int id, const juce::MemoryBlock& content)
            {
                if (closing.load())
                    return;
                if (type == Message::scan)
                {
                    juce::OwnedArray<juce::PluginDescription> found;
                    for (auto* format : formats.getFormats())
                        format->findAllTypesForFile (found, content.toString());
                    juce::XmlElement r ("FOUND");
                    for (const auto* d : found)
                        r.addChildElement (d->createXml().release());
                    sendMessageToCoordinator (packMessage (Message::reply, id, r));
                    return;
                }
                if (type == Message::load)
                {
                    if (const auto xml = xmlIn (content))
                        load (*xml);
                    return;
                }
                if (plugin == nullptr)
                {
                    answer (id);
                    return;
                }
                switch (type)
                {
                    case Message::prepare:
                    {
                        const auto xml = xmlIn (content);
                        pause();
                        plugin->releaseResources();
                        const double rate = xml != nullptr ? xml->getDoubleAttribute ("rate", 48000.0) : 48000.0;
                        const int block = juce::jlimit (16, maxBlock, xml != nullptr ? xml->getIntAttribute ("block", 512) : 512);
                        plugin->setNonRealtime (false);
                        plugin->setRateAndBufferSizeDetails (rate, block);
                        plugin->prepareToPlay (rate, block);
                        resume();
                        juce::XmlElement r ("PREPARED");
                        r.setAttribute ("latency", plugin->getLatencySamples());
                        r.setAttribute ("tail", plugin->getTailLengthSeconds());
                        answer (id, blockOf (r.toString()));
                        break;
                    }
                    case Message::release:
                        pause();
                        plugin->releaseResources();
                        answer (id);
                        break;
                    case Message::getState:
                    {
                        juce::MemoryBlock state;
                        plugin->getStateInformation (state);
                        dirty = false;
                        answer (id, state);
                        break;
                    }
                    case Message::setState:
                    {
                        {
                            const juce::ScopedLock lock (plugin->getCallbackLock());
                            plugin->setStateInformation (content.getData(), static_cast<int> (content.getSize()));
                        }
                        reportValues();
                        answer (id);
                        break;
                    }
                    case Message::setProgram:
                    {
                        {
                            const juce::ScopedLock lock (plugin->getCallbackLock());
                            plugin->setCurrentProgram (content.toString().getIntValue());
                        }
                        reportValues();
                        dirty = true;
                        answer (id);
                        break;
                    }
                    case Message::parameterText:
                    {
                        const auto text = content.toString();
                        const int index = text.upToFirstOccurrenceOf (" ", false, false).getIntValue();
                        const auto& all = plugin->getParameters();
                        const auto shown = juce::isPositiveAndBelow (index, all.size()) ? all[index]->getText (text.fromFirstOccurrenceOf (" ", false, false).getFloatValue(), 60) : juce::String();
                        answer (id, blockOf (shown));
                        break;
                    }
                    case Message::showEditor: showEditor (content.toString()); break;
                    case Message::hideEditor: window.reset(); break;
                    case Message::scan:
                    case Message::load:
                    case Message::loaded:
                    case Message::reply:
                    case Message::latency:
                    case Message::editorClosed:
                    case Message::stateCopy: break;
                }
            }

            void load (const juce::XmlElement& xml)
            {
                i18n::applyLanguage (i18n::languageFromCode (xml.getStringAttribute ("lang").toStdString()));
                bridge = Bridge::open (xml.getStringAttribute ("memory"));
                juce::PluginDescription description;
                if (const auto* p = xml.getFirstChildElement(); bridge == nullptr || p == nullptr || ! description.loadFromXml (*p))
                {
                    juce::XmlElement r ("LOADED");
                    r.setAttribute ("error", u ("No se pudo preparar el proceso del plugin."));
                    sendMessageToCoordinator (packMessage (Message::loaded, 0, r));
                    return;
                }
                formats.createPluginInstanceAsync (description, xml.getDoubleAttribute ("rate", 48000.0), xml.getIntAttribute ("block", 512),
                    [this, instrument = description.isInstrument] (std::unique_ptr<juce::AudioPluginInstance> made, const juce::String& error)
                {
                    juce::XmlElement r ("LOADED");
                    if (made == nullptr)
                        r.setAttribute ("error", error.isNotEmpty() ? error : u ("No se pudo abrir el plugin."));
                    else
                    {
                        chooseLayout (*made, instrument, maxChannels);      // como con los plugins de dentro
                        if (std::max (made->getTotalNumInputChannels(), made->getTotalNumOutputChannels()) > maxChannels)
                        {
                            r.setAttribute ("error", u ("El plugin usa más de 128 canales. Para abrirlo, quita «En un proceso aparte» en Ajustes."));
                            sendMessageToCoordinator (packMessage (Message::loaded, 0, r));
                            return;
                        }
                        plugin = std::move (made);
                        plugin->setPlayHead (this);
                        describe (r);
                        plugin->addListener (this);
                        startTimer (2000);
                        if (! startRealtimeThread (juce::Thread::RealtimeOptions().withPriority (9)))
                            startThread (juce::Thread::Priority::highest);
                    }
                    sendMessageToCoordinator (packMessage (Message::loaded, 0, r));
                });
            }

            void describe (juce::XmlElement& r)
            {
                r.setAttribute ("name", plugin->getName());
                r.setAttribute ("class", vst3ClassIdOf (*plugin));
                r.setAttribute ("editor", plugin->hasEditor());
                r.setAttribute ("takesMidi", plugin->acceptsMidi());
                r.setAttribute ("givesMidi", plugin->producesMidi());
                r.setAttribute ("latency", plugin->getLatencySamples());
                r.setAttribute ("tail", plugin->getTailLengthSeconds());
                r.setAttribute ("program", plugin->getCurrentProgram());
                for (const bool input : { true, false })
                    for (int i = 0; i < plugin->getBusCount (input); ++i)
                        if (const auto* bus = plugin->getBus (input, i); bus->isEnabled())
                        {
                            auto* b = r.createNewChildElement ("BUS");
                            b->setAttribute ("input", input);
                            b->setAttribute ("name", bus->getName());
                            b->setAttribute ("channels", bus->getNumberOfChannels());
                        }
                for (int i = 0; i < std::min (plugin->getNumPrograms(), 1000); ++i)
                    r.createNewChildElement ("PROGRAM")->setAttribute ("name", plugin->getProgramName (i));
                const auto& all = plugin->getParameters();
                for (int i = 0; i < std::min (all.size(), maxParameters); ++i)
                {
                    const auto& p = *all[i];
                    auto* x = r.createNewChildElement ("PARAM");
                    const auto* hosted = dynamic_cast<const juce::HostedAudioProcessorParameter*> (&p);
                    x->setAttribute ("id", hosted != nullptr ? hosted->getParameterID() : juce::String (i));
                    x->setAttribute ("name", p.getName (80));
                    x->setAttribute ("label", p.getLabel());
                    x->setAttribute ("value", p.getValue());
                    x->setAttribute ("default", p.getDefaultValue());
                    x->setAttribute ("steps", p.getNumSteps());
                    x->setAttribute ("discrete", p.isDiscrete());
                    x->setAttribute ("boolean", p.isBoolean());
                    x->setAttribute ("automatable", p.isAutomatable());
                    x->setAttribute ("meta", p.isMetaParameter());
                    x->setAttribute ("text", p.getText (p.getValue(), 60));
                    bridge->data().parameters[i].fromPlugin.store (p.getValue());
                    applied.push_back (bridge->data().parameters[i].hostChanges.load());
                }
            }

            /** Cambiar el estado mueve los mandos sin avisar de cada uno. */
            void reportValues()
            {
                const auto& all = plugin->getParameters();
                for (int i = 0; i < static_cast<int> (applied.size()); ++i)
                {
                    auto& p = bridge->data().parameters[i];
                    if (const float now = all.getUnchecked (i)->getValue(); std::abs (now - p.fromPlugin.load()) > 0.0f)
                    {
                        p.fromPlugin.store (now);
                        p.pluginChanges.fetch_add (1);
                    }
                }
            }

            // --- Avisos del plugin -----------------------------------------------------------------------
            void audioProcessorParameterChanged (juce::AudioProcessor*, int index, float value) override
            {
                if (! juce::isPositiveAndBelow (index, static_cast<int> (applied.size())))
                    return;
                auto& p = bridge->data().parameters[index];
                p.fromPlugin.store (value);
                p.pluginChanges.fetch_add (1);
                dirty = true;
            }

            void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails& details) override
            {
                dirty = true;
                juce::MessageManager::callAsync ([this, details]
                {
                    if (closing.load())
                        return;
                    if (details.latencyChanged)
                    {
                        sendMessageToCoordinator (packMessage (Message::latency, 0, blockOf (juce::String (plugin->getLatencySamples()))));
                    }
                    if (details.programChanged || details.parameterInfoChanged)
                        reportValues();
                });
            }

            /** De vez en cuando se manda una copia del estado: si el plugin se cierra, vuelve con ella. */
            void timerCallback() override
            {
                if (! dirty.exchange (false))
                    return;
                juce::MemoryBlock state;
                plugin->getStateInformation (state);
                if (state.getSize() < 8 * 1024 * 1024)
                    sendMessageToCoordinator (packMessage (Message::stateCopy, 0, state));
            }

            // --- Ventana ---------------------------------------------------------------------------------
            struct Window final : juce::DocumentWindow
            {
                Window (const juce::String& title, juce::AudioProcessorEditor* editor, std::function<void()> onClose)
                    : juce::DocumentWindow (title, juce::Colours::black, juce::DocumentWindow::closeButton), closed (std::move (onClose))
                {
                    setUsingNativeTitleBar (true);
                    setResizable (editor->isResizable(), false);
                    setContentOwned (editor, true);
                    centreWithSize (getWidth(), getHeight());
                    // Es de otro proceso: si no, quedaría detrás de la ventana del programa
                    setAlwaysOnTop (true);
                    setVisible (true);
                    toFront (true);
                }
                void closeButtonPressed() override { closed(); }
                int getDesktopWindowStyleFlags() const override { return juce::DocumentWindow::getDesktopWindowStyleFlags() & ~juce::ComponentPeer::windowAppearsOnTaskbar; }
                std::function<void()> closed;
            };

            void showEditor (const juce::String& title)
            {
                if (window != nullptr)
                {
                    window->toFront (true);
                    return;
                }
                juce::AudioProcessorEditor* editor = plugin->hasEditor() ? plugin->createEditorAndMakeActive() : nullptr;
                if (editor == nullptr)
                    editor = new juce::GenericAudioProcessorEditor (*plugin);
                window = std::make_unique<Window> (title, editor, [this]
                {
                    juce::MessageManager::callAsync ([this]
                    {
                        if (closing.load())
                            return;
                        window.reset();
                        sendMessageToCoordinator (packMessage (Message::editorClosed, 0, juce::MemoryBlock()));
                    });
                });
                dirty = true;
            }

            // --- Audio -----------------------------------------------------------------------------------
            void pause()
            {
                const juce::ScopedLock sl (processing);
                ready = false;
            }
            void resume()
            {
                const juce::ScopedLock sl (processing);
                ready = true;
            }

            void run() override
            {
                auto& shared = bridge->data();
                std::vector<float*> channels (maxChannels);
                for (int c = 0; c < maxChannels; ++c)
                    channels[static_cast<std::size_t> (c)] = shared.audio[c];
                juce::MidiBuffer midi, held;
                midi.ensureSize (maxMidiBytes);
                held.ensureSize (maxMidiBytes);
                while (! threadShouldExit())
                {
                    bridge->waitForWork (100.0);
                    const auto wanted = shared.asked.load (std::memory_order_acquire);
                    const bool block = wanted != shared.answered.load (std::memory_order_relaxed);
                    applyParameters();
                    if (! block)
                        continue;
                    const int samples = juce::jlimit (0, maxBlock, static_cast<int> (shared.samples));
                    midi.clear();
                    if (! held.isEmpty())
                    {
                        for (const auto m : held)
                            midi.addEvent (m.data, m.numBytes, 0);
                        held.clear();
                    }
                    readMidi (shared.midi, shared.midiBytes, midi);
                    shared.midiOutBytes = 0;
                    {
                        const juce::ScopedLock sl (processing);
                        const juce::ScopedTryLock lock (plugin->getCallbackLock());
                        if (! ready || ! lock.isLocked() || plugin->isSuspended())
                        {
                            for (const auto m : midi)       // que no se pierda ningún apagado de nota
                                held.addEvent (m.data, m.numBytes, 0);
                        }
                        else
                        {
                            if (plugin->isNonRealtime() != (shared.offline != 0))
                                plugin->setNonRealtime (shared.offline != 0);
                            const int count = std::min (maxChannels, std::max (plugin->getTotalNumInputChannels(), plugin->getTotalNumOutputChannels()));
                            juce::AudioBuffer<float> audio (channels.data(), count, samples);
                            plugin->processBlock (audio, midi);
                            if (plugin->producesMidi())
                                shared.midiOutBytes = writeMidi (midi, shared.midiOut);
                        }
                    }
                    if (closing.load())             // el programa puede haber dado ya esta memoria a otro proceso
                        return;
                    shared.answered.store (wanted, std::memory_order_release);
                    bridge->postDone();
                }
            }

            void applyParameters() noexcept
            {
                const auto& all = plugin->getParameters();
                for (std::size_t i = 0; i < applied.size(); ++i)
                    if (const auto changes = bridge->data().parameters[i].hostChanges.load (std::memory_order_acquire); changes != applied[i])
                    {
                        applied[i] = changes;
                        all.getUnchecked (static_cast<int> (i))->setValue (bridge->data().parameters[i].fromHost.load());
                        dirty = true;
                    }
            }

            juce::Optional<PositionInfo> getPosition() const override
            {
                const auto& shared = bridge->data();
                if (shared.hasSong == 0)
                    return {};
                PositionInfo info;
                info.setBpm (shared.bpm);
                info.setTimeSignature (TimeSignature { shared.beatsPerBar, 4 });
                info.setPpqPosition (shared.beat);
                info.setPpqPositionOfLastBarStart (shared.barBeat);
                info.setTimeInSamples (shared.songSample);
                info.setTimeInSeconds (shared.songSeconds);
                info.setIsPlaying (shared.playing != 0);
                info.setIsRecording (shared.recording != 0);
                info.setIsLooping (shared.looping != 0);
                if (shared.looping != 0)
                    info.setLoopPoints (LoopPoints { shared.loopFrom, shared.loopTo });
                return info;
            }

        public:
            static void readMidi (const std::uint8_t* data, int bytes, juce::MidiBuffer& out)
            {
                for (int at = 0; at + 8 <= std::min (bytes, maxMidiBytes);)
                {
                    std::int32_t header[2];
                    std::memcpy (header, data + at, 8);
                    at += 8;
                    if (header[1] <= 0 || header[1] > maxMidiBytes - at)
                        return;
                    out.addEvent (data + at, header[1], header[0]);
                    at += header[1];
                }
            }
            static int writeMidi (const juce::MidiBuffer& in, std::uint8_t* data)
            {
                int at = 0;
                for (const auto m : in)
                {
                    if (at + 8 + m.numBytes > maxMidiBytes)
                        break;
                    const std::int32_t header[2] { m.samplePosition, m.numBytes };
                    std::memcpy (data + at, header, 8);
                    std::memcpy (data + at + 8, m.data, static_cast<std::size_t> (m.numBytes));
                    at += 8 + m.numBytes;
                }
                return at;
            }

        private:
            juce::AudioPluginFormatManager formats;
            std::unique_ptr<Bridge> bridge;
            std::unique_ptr<juce::AudioPluginInstance> plugin;
            std::unique_ptr<Window> window;
            std::vector<std::uint32_t> applied;         // cambios de cada mando ya aplicados
            std::atomic<bool> dirty { false }, closing { false };
            juce::CriticalSection processing;           // entre prepare y el audio (nunca mientras se cambia el estado)
            bool ready = false;
        };
    }

    bool isWorkerCommand (const juce::String& commandLine) { return commandLine.contains (juce::String ("--") + workerId + ":"); }

    bool startWorker (const juce::String& commandLine)
    {
        hideCrashDialogs();
        auto* worker = new Worker();                    // vive lo que el proceso
        if (worker->initialiseFromCommandLine (commandLine, workerId, 10000))
            return true;
        delete worker;
        return false;
    }
}
