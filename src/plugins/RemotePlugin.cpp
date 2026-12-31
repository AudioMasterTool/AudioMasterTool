#include "plugins/RemotePlugin.h"
#include "plugins/PluginBridge.h"
#include "i18n/I18n.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <map>
#include <mutex>
#include <utility>
#include <vector>

namespace amt::plugins
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

        std::function<void (const juce::String&, const juce::String&)>& troubleHandler()
        {
            static std::function<void (const juce::String&, const juce::String&)> handler;
            return handler;
        }

        constexpr int replyTimeout = 20000;         // ms: guardar el estado de un sampler grande tarda
        constexpr int stateTimeout = 90000;         // cargar sus muestras, más
        constexpr int loadTimeout = 90000;
        constexpr int scanTimeout = 60000;
        std::atomic<bool> wanted { true };
        thread_local bool audioThread = false;
        constexpr double hungAfter = 6000.0;        // ms sin responder para darlo por colgado

        /** Conexión con el proceso de un plugin. Las respuestas llegan por otro hilo. */
        class Link final : public juce::ChildProcessCoordinator
        {
        public:
            struct Events
            {
                std::function<void (Message, juce::MemoryBlock)> message;      // hilo de mensajes
                std::function<void()> lost;                                    // hilo de mensajes
            };
            explicit Link (Events e) : events (std::make_shared<Events> (std::move (e))) {}
            ~Link() override
            {
                *events = {};
                closing.store (true);
                killWorkerProcess();
            }

            bool send (Message type, const juce::MemoryBlock& content = {}) { return sendMessageToWorker (packMessage (type, 0, content)); }

            /** Manda una orden y espera la respuesta (hilo de mensajes). false si no llega. */
            bool ask (Message type, const juce::MemoryBlock& content, juce::MemoryBlock& reply, int timeoutMs = replyTimeout)
            {
                const auto pending = std::make_shared<Pending>();
                const int id = ++lastId;
                {
                    const std::scoped_lock sl (lock);
                    if (gone)
                        return false;
                    waiting[id] = pending;
                }
                const bool sent = sendMessageToWorker (packMessage (type, id, content));
                const bool arrived = sent && pending->ready.wait (timeoutMs) && ! pending->failed;
                const std::scoped_lock sl (lock);
                waiting.erase (id);
                if (arrived)
                    reply = std::move (pending->content);
                return arrived;
            }

        private:
            struct Pending
            {
                juce::WaitableEvent ready { true };
                juce::MemoryBlock content;
                bool failed = false;
            };

            void handleMessageFromWorker (const juce::MemoryBlock& message) override
            {
                Message type {};
                int id = 0;
                juce::MemoryBlock content;
                if (! readMessage (message, type, id, content))
                    return;
                if (type == Message::reply)
                {
                    const std::scoped_lock sl (lock);
                    if (const auto found = waiting.find (id); found != waiting.end())
                    {
                        found->second->content = std::move (content);
                        found->second->ready.signal();
                    }
                    return;
                }
                juce::MessageManager::callAsync ([weak = std::weak_ptr<Events> (events), type, content]
                {
                    // Una copia: atender el aviso puede cerrar esta misma conexión
                    if (const auto e = weak.lock(); e != nullptr && e->message)
                    {
                        const auto deliver = e->message;
                        deliver (type, content);
                    }
                });
            }

            void handleConnectionLost() override
            {
                if (closing.load())
                    return;
                {
                    const std::scoped_lock sl (lock);
                    if (std::exchange (gone, true))
                        return;
                    for (auto& [id, p] : waiting)       // que nadie se quede esperando
                    {
                        p->failed = true;
                        p->ready.signal();
                    }
                }
                juce::MessageManager::callAsync ([weak = std::weak_ptr<Events> (events)]
                {
                    if (const auto e = weak.lock(); e != nullptr && e->lost)
                    {
                        const auto deliver = e->lost;
                        deliver();
                    }
                });
            }

            std::shared_ptr<Events> events;
            std::mutex lock;
            std::map<int, std::shared_ptr<Pending>> waiting;
            int lastId = 0;
            bool gone = false;
            std::atomic<bool> closing { false };
        };

        // =================================================================================
        class Remote final : public RemotePlugin,
                             private juce::Timer
        {
        public:
            Remote (const BusesProperties& buses, const juce::PluginDescription& d, const juce::File& program, std::unique_ptr<Bridge> b, std::unique_ptr<Link> l, const juce::XmlElement& loaded)
                : RemotePlugin (buses), description (d), executable (program), bridge (std::move (b)), link (std::move (l)),
                  name (loaded.getStringAttribute ("name")), classId (loaded.getStringAttribute ("class")), editor (loaded.getBoolAttribute ("editor")), takesMidi (loaded.getBoolAttribute ("takesMidi")),
                  givesMidi (loaded.getBoolAttribute ("givesMidi")), tail (loaded.getDoubleAttribute ("tail")), program_ (loaded.getIntAttribute ("program"))
            {
                for (const auto* x : loaded.getChildWithTagNameIterator ("PROGRAM"))
                    programs.add (x->getStringAttribute ("name"));
                int index = 0;
                for (const auto* x : loaded.getChildWithTagNameIterator ("PARAM"))
                    addHostedParameter (std::make_unique<Parameter> (*this, index++, *x));
                setLatencySamples (loaded.getIntAttribute ("latency"));
                alive.store (true);
                startTimerHz (20);
            }

            ~Remote() override
            {
                stopTimer();
                alive.store (false);
                link.reset();
            }

            /** La conexión se hizo antes de que existiera este objeto: a partir de ahora los avisos son suyos. */
            Link::Events events()
            {
                const juce::WeakReference<Remote> weak (this);
                return { [weak] (Message type, juce::MemoryBlock content) { if (weak != nullptr) weak->received (type, content); },
                         [weak] { if (weak != nullptr) weak->died (u ("se ha cerrado")); } };
            }

            // --- Plugin ------------------------------------------------------------------------------
            void fillInPluginDescription (juce::PluginDescription& d) const override { d = description; }
            const juce::String getName() const override { return name; }
            juce::String getVst3ClassId() const override { return classId; }
            bool acceptsMidi() const override { return takesMidi; }
            bool producesMidi() const override { return givesMidi; }
            double getTailLengthSeconds() const override { return tail; }
            bool isAlive() const noexcept override { return alive.load(); }
            int getRestarts() const noexcept override { return restarts; }
            /** La disposición se decidió al abrirlo. */
            bool isBusesLayoutSupported (const BusesLayout& l) const override { return l == getBusesLayout(); }

            void prepareToPlay (double rate, int block) override
            {
                preparedRate = rate;
                preparedBlock = block;
                sendPrepare();
            }

            void releaseResources() override
            {
                preparedBlock = 0;
                ask (Message::release, {});
            }

            using juce::AudioProcessor::processBlock;
            void processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override
            {
                const bool instrument = getTotalNumInputChannels() == 0;
                for (int from = 0; from < audio.getNumSamples(); from += maxBlock)
                {
                    const int count = std::min (maxBlock, audio.getNumSamples() - from);
                    if (! exchange (audio, midi, from, count) && instrument)
                        for (int c = 0; c < audio.getNumChannels(); ++c)
                            audio.clear (c, from, count);           // un efecto deja pasar el sonido; un instrumento calla
                }
            }

            // --- Programas y estado ----------------------------------------------------------------------
            int getNumPrograms() override { return std::max (1, programs.size()); }
            int getCurrentProgram() override { return program_; }
            const juce::String getProgramName (int i) override { return programs[i]; }
            void changeProgramName (int, const juce::String&) override {}
            void setCurrentProgram (int index) override
            {
                program_ = index;
                ask (Message::setProgram, blockOf (juce::String (index)));
                readParameters();
            }

            void getStateInformation (juce::MemoryBlock& state) override
            {
                if (juce::MemoryBlock fresh; ask (Message::getState, {}, &fresh))
                    lastState = std::move (fresh);
                state.reset();                      // si no responde, lo último que se supo: guardar no pierde los ajustes
                state.append (lastState.getData(), lastState.getSize());
            }

            void setStateInformation (const void* data, int size) override
            {
                lastState.reset();
                lastState.append (data, static_cast<std::size_t> (std::max (0, size)));
                ask (Message::setState, lastState, nullptr, stateTimeout);
                readParameters();
            }

            // --- Ventana ---------------------------------------------------------------------------------
            bool hasEditor() const override { return editor; }
            juce::AudioProcessorEditor* createEditor() override;

            void showWindow()
            {
                allowOthersInFront();
                if (alive.load())
                    link->send (Message::showEditor, blockOf (name));
            }
            void hideWindow() { if (alive.load()) link->send (Message::hideEditor); }

        private:
            class Placeholder;

            struct Parameter final : public juce::HostedAudioProcessorParameter
            {
                Parameter (Remote& o, int i, const juce::XmlElement& x)
                    : owner (o), index (i), id (x.getStringAttribute ("id")), title (x.getStringAttribute ("name")), label (x.getStringAttribute ("label")),
                      initial (static_cast<float> (x.getDoubleAttribute ("default"))), steps (x.getIntAttribute ("steps")), discrete (x.getBoolAttribute ("discrete")),
                      onOff (x.getBoolAttribute ("boolean")), automatable (x.getBoolAttribute ("automatable")), meta (x.getBoolAttribute ("meta")),
                      value (static_cast<float> (x.getDoubleAttribute ("value"))) {}

                juce::String getParameterID() const override { return id; }
                float getValue() const override { return value.load(); }
                void setValue (float v) override            // también desde el hilo de audio
                {
                    value.store (v);
                    auto& shared = owner.bridge->data().parameters[index];
                    shared.fromHost.store (v);
                    shared.hostChanges.fetch_add (1, std::memory_order_release);
                }
                float getDefaultValue() const override { return initial; }
                juce::String getName (int length) const override { return title.substring (0, length); }
                juce::String getLabel() const override { return label; }
                int getNumSteps() const override { return steps; }
                bool isDiscrete() const override { return discrete; }
                bool isBoolean() const override { return onOff; }
                bool isAutomatable() const override { return automatable; }
                bool isMetaParameter() const override { return meta; }
                juce::String getText (float v, int length) const override
                {
                    juce::MemoryBlock reply;
                    if (owner.alive.load() && juce::MessageManager::existsAndIsCurrentThread()
                        && owner.link->ask (Message::parameterText, blockOf (juce::String (index) + " " + juce::String (v, 7)), reply, 200))
                        return reply.toString().substring (0, length);
                    return juce::String (v, 2).substring (0, length);
                }
                float getValueForText (const juce::String& text) const override { return text.getFloatValue(); }

                Remote& owner;
                const int index;
                const juce::String id, title, label;
                const float initial;
                const int steps;
                const bool discrete, onOff, automatable, meta;
                std::atomic<float> value;
                std::uint32_t seen = 0;
            };

            // --- Hilo de audio ---------------------------------------------------------------------------
            bool exchange (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi, int from, int count) noexcept
            {
                if (! alive.load (std::memory_order_acquire) || preparedBlock <= 0)
                    return false;
                auto& shared = bridge->data();
                const auto last = shared.asked.load (std::memory_order_relaxed);
                if (shared.answered.load (std::memory_order_acquire) != last)
                {
                    // Aún está con un bloque anterior: no se le espera, y su memoria no se toca. Las notas, para luego
                    keepNotes (midi);
                    return false;
                }
                lateSince.store (0.0);
                const int channels = std::min ({ maxChannels, audio.getNumChannels(), std::max (getTotalNumInputChannels(), getTotalNumOutputChannels()) });
                const int inputs = getTotalNumInputChannels();
                for (int c = 0; c < std::max (getTotalNumInputChannels(), getTotalNumOutputChannels()) && c < maxChannels; ++c)
                {
                    if (c < inputs && c < audio.getNumChannels())
                        std::memcpy (shared.audio[c], audio.getReadPointer (c, from), static_cast<std::size_t> (count) * sizeof (float));
                    else
                        std::memset (shared.audio[c], 0, static_cast<std::size_t> (count) * sizeof (float));
                }
                int at = 0;
                const auto add = [&at, &shared] (const std::uint8_t* data, int bytes, int sample)
                {
                    if (at + 8 + bytes > maxMidiBytes)
                        return;
                    const std::int32_t header[2] { sample, bytes };
                    std::memcpy (shared.midi + at, header, 8);
                    std::memcpy (shared.midi + at + 8, data, static_cast<std::size_t> (bytes));
                    at += 8 + bytes;
                };
                for (const auto m : kept)
                    add (m.data, m.numBytes, 0);
                kept.clear();
                for (const auto m : midi)
                    if (m.samplePosition >= from && m.samplePosition < from + count)
                        add (m.data, m.numBytes, m.samplePosition - from);
                shared.midiBytes = at;
                shared.samples = count;
                shared.offline = isNonRealtime() ? 1 : 0;
                shared.hasSong = 0;
                if (auto* head = getPlayHead())
                    if (const auto p = head->getPosition())
                    {
                        // Solo los bloques enormes llegan partidos: el pulso de cada parte, a tempo constante
                        const double seconds = from / std::max (1.0, preparedRate), moved = p->getIsPlaying() ? 1.0 : 0.0;
                        const auto loop = p->getLoopPoints().orFallback (juce::AudioPlayHead::LoopPoints {});
                        shared.hasSong = 1;
                        shared.bpm = p->getBpm().orFallback (120.0);
                        shared.beat = p->getPpqPosition().orFallback (0.0) + moved * seconds * shared.bpm / 60.0;
                        shared.barBeat = p->getPpqPositionOfLastBarStart().orFallback (0.0);
                        shared.beatsPerBar = p->getTimeSignature().orFallback (juce::AudioPlayHead::TimeSignature { 4, 4 }).numerator;
                        shared.songSample = p->getTimeInSamples().orFallback (0) + (p->getIsPlaying() ? from : 0);
                        shared.songSeconds = p->getTimeInSeconds().orFallback (0.0) + moved * seconds;
                        shared.playing = p->getIsPlaying() ? 1 : 0;
                        shared.recording = p->getIsRecording() ? 1 : 0;
                        shared.looping = p->getIsLooping() ? 1 : 0;
                        shared.loopFrom = loop.ppqStart;
                        shared.loopTo = loop.ppqEnd;
                    }
                const auto mine = last + 1;
                shared.asked.store (mine, std::memory_order_release);
                bridge->postWork();

                // En directo, como mucho dos bloques; exportando, lo que haga falta (con un tope por si se ha colgado)
                const double start = juce::Time::getMillisecondCounterHiRes();
                const double limit = ! audioThread || isNonRealtime() ? 30000.0 : juce::jlimit (4.0, 60.0, 2000.0 * count / std::max (1.0, preparedRate));
                for (int spin = 0; spin < 400 && shared.answered.load (std::memory_order_acquire) != mine; ++spin)
                    juce::Thread::yield();
                while (shared.answered.load (std::memory_order_acquire) != mine)
                {
                    const double left = start + limit - juce::Time::getMillisecondCounterHiRes();
                    if (left <= 0.0 || ! alive.load())
                    {
                        lateSince.store (start);
                        return false;
                    }
                    bridge->waitForDone (std::min (left, 20.0));
                }

                for (int c = 0; c < channels; ++c)
                    std::memcpy (audio.getWritePointer (c, from), shared.audio[c], static_cast<std::size_t> (count) * sizeof (float));
                if (givesMidi)
                {
                    midi.clear (from, count);
                    for (int m = 0; m + 8 <= std::min<int> (shared.midiOutBytes, maxMidiBytes);)
                    {
                        std::int32_t header[2];
                        std::memcpy (header, shared.midiOut + m, 8);
                        m += 8;
                        if (header[1] <= 0 || header[1] > maxMidiBytes - m)
                            break;
                        midi.addEvent (shared.midiOut + m, header[1], from + juce::jlimit (0, count - 1, static_cast<int> (header[0])));
                        m += header[1];
                    }
                }
                return true;
            }

            void keepNotes (const juce::MidiBuffer& midi) noexcept
            {
                if (kept.data.size() < maxMidiBytes / 2)
                    for (const auto m : midi)
                        kept.addEvent (m.data, m.numBytes, 0);
            }

            // --- Hilo de mensajes --------------------------------------------------------------------------
            /** Una orden. Si no contesta a tiempo, se da por colgado (después, no en mitad de lo que se esté haciendo). */
            bool ask (Message type, const juce::MemoryBlock& content, juce::MemoryBlock* reply = nullptr, int timeout = replyTimeout)
            {
                juce::MemoryBlock ignored;
                if (! alive.load())
                    return false;
                if (link->ask (type, content, reply != nullptr ? *reply : ignored, timeout))
                    return true;
                hung.store (true);
                return false;
            }

            void sendPrepare()
            {
                if (! alive.load() || preparedBlock <= 0)
                    return;
                kept.ensureSize (maxMidiBytes);
                juce::XmlElement xml ("PREPARE");
                xml.setAttribute ("rate", preparedRate);
                xml.setAttribute ("block", std::min (preparedBlock.load(), maxBlock));
                if (juce::MemoryBlock reply; ask (Message::prepare, blockOf (xml.toString()), &reply))
                    if (const auto r = xmlIn (reply))
                    {
                        setLatencySamples (r->getIntAttribute ("latency"));
                        tail = r->getDoubleAttribute ("tail");
                    }
            }

            /** Mandos que ha movido el propio plugin (en su ventana, o al cambiar de programa). */
            void readParameters()
            {
                for (auto* raw : getParameters())
                {
                    auto& p = static_cast<Parameter&> (*raw);
                    const auto& shared = bridge->data().parameters[p.index];
                    if (const auto changes = shared.pluginChanges.load(); changes != p.seen)
                    {
                        p.seen = changes;
                        p.value.store (shared.fromPlugin.load());
                        p.sendValueChangedMessageToListeners (p.value.load());
                    }
                }
            }

            void timerCallback() override
            {
                if (! alive.load())
                    return;
                readParameters();
                if (const double late = lateSince.load(); hung.exchange (false) || (late > 0.0 && juce::Time::getMillisecondCounterHiRes() - late > hungAfter))
                {
                    lateSince.store (0.0);
                    died (u ("se ha quedado colgado"));
                }
            }

            void received (Message type, const juce::MemoryBlock& content)
            {
                if (type == Message::latency)
                    setLatencySamples (content.toString().getIntValue());
                else if (type == Message::stateCopy)
                    lastState = content;
                else if (type == Message::editorClosed)
                    closeEditor();
                else if (type == Message::loaded && respawning)
                    respawned (content);
            }

            void closeEditor();

            /** El proceso ya no está (o no responde): se abre otro con los últimos ajustes, salvo que se cierre sin parar. */
            void died (const juce::String& what)
            {
                if (! alive.exchange (false) && ! respawning)
                    return;
                const auto now = juce::Time::getMillisecondCounterHiRes();
                const bool again = restarts == 0 || now - lastRestart > 60000.0;
                closeEditor();
                link.reset();
                respawning = false;
                if (auto& handler = troubleHandler())
                    handler (name, again ? what + u (". Se vuelve a abrir con sus últimos ajustes; mientras tanto, el sonido pasa sin él.")
                                         : what + u (" otra vez. Se queda apagado para que puedas seguir: guarda la canción y vuelve a abrirla para probar de nuevo."));
                if (! again)
                    return;
                lastRestart = now;
                ++restarts;
                // El audio puede estar mirando la memoria de antes: se queda la misma y solo se pone al día
                auto& shared = bridge->data();
                shared.answered.store (shared.asked.load());
                link = std::make_unique<Link> (events());
                respawning = link->launchWorkerProcess (executable, workerId, 10000, 0) && link->send (Message::load, loadRequest (description, *bridge, preparedRate, preparedBlock));
            }

            void respawned (const juce::MemoryBlock& content)
            {
                respawning = false;
                const auto xml = xmlIn (content);
                if (xml == nullptr || xml->hasAttribute ("error"))
                {
                    if (auto& handler = troubleHandler())
                        handler (name, u ("no se ha podido volver a abrir."));
                    link.reset();
                    return;
                }
                hung.store (false);
                lateSince.store (0.0);
                alive.store (true);
                // Primero los ajustes y luego el audio: mientras tanto sigue pasando sin él
                const int block = preparedBlock.exchange (0);
                if (lastState.getSize() > 0)
                    ask (Message::setState, lastState, nullptr, stateTimeout);
                preparedBlock = block;
                sendPrepare();
                readParameters();
            }

        public:
            static juce::MemoryBlock loadRequest (const juce::PluginDescription& d, const Bridge& b, double rate, int block)
            {
                juce::XmlElement xml ("LOAD");
                xml.setAttribute ("memory", b.getName());
                xml.setAttribute ("rate", rate > 0.0 ? rate : 48000.0);
                xml.setAttribute ("block", juce::jlimit (16, maxBlock, block > 0 ? block : 512));
                xml.addChildElement (d.createXml().release());
                xml.setAttribute ("lang", i18n::isEnglish() ? "en" : "es");
                return blockOf (xml.toString (juce::XmlElement::TextFormat().singleLine()));
            }

        private:
            juce::PluginDescription description;
            juce::File executable;
            std::unique_ptr<Bridge> bridge;
            std::unique_ptr<Link> link;
            juce::String name, classId;
            bool editor = false, takesMidi = false, givesMidi = false;
            double tail = 0.0;
            int program_ = 0;
            juce::StringArray programs;
            juce::MemoryBlock lastState;
            std::atomic<bool> alive { false }, hung { false };
            bool respawning = false;
            int restarts = 0;
            double lastRestart = 0.0;
            double preparedRate = 48000.0;
            std::atomic<int> preparedBlock { 0 };
            std::atomic<double> lateSince { 0.0 };      // desde cuándo no contesta (ms; 0: va bien)
            juce::MidiBuffer kept;                      // hilo de audio

            JUCE_DECLARE_WEAK_REFERENCEABLE (Remote)
            JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Remote)
        };

        // =================================================================================
        /** Lo que va en la ventana del programa: la del plugin es de su proceso. */
        class Remote::Placeholder final : public juce::AudioProcessorEditor
        {
        public:
            explicit Placeholder (Remote& r) : juce::AudioProcessorEditor (r), remote (r)
            {
                text.setText (u ("El plugin funciona en un proceso aparte y tiene su propia ventana."), juce::dontSendNotification);
                text.setJustificationType (juce::Justification::centred);
                front.setButtonText (u ("Mostrar la ventana del plugin"));
                front.onClick = [this] { remote.showWindow(); };
                addAndMakeVisible (text);
                addAndMakeVisible (front);
                setSize (360, 110);
                remote.showWindow();
            }
            ~Placeholder() override
            {
                remote.hideWindow();
                remote.editorBeingDeleted (this);
            }
            void resized() override
            {
                auto r = getLocalBounds().reduced (12);
                front.setBounds (r.removeFromBottom (30).withSizeKeepingCentre (240, 30));
                text.setBounds (r);
            }

        private:
            Remote& remote;
            juce::Label text;
            juce::TextButton front;
        };

        void Remote::closeEditor()
        {
            auto* e = getActiveEditor();
            // En la página de Instrumentos no tiene ventana propia: la de encima es la del programa, y esa no se toca
            if (auto* w = e != nullptr ? dynamic_cast<juce::DocumentWindow*> (e->getParentComponent()) : nullptr; w != nullptr && w->getContentComponent() == e)
                w->closeButtonPressed();
        }

        juce::AudioProcessorEditor* Remote::createEditor() { return alive.load() ? new Placeholder (*this) : nullptr; }

        // =================================================================================
        /** Un plugin que se está abriendo. Se destruye al acabar. */
        class Opening final : private juce::Timer
        {
        public:
            static void start (const juce::PluginDescription& d, double rate, int block, RemotePlugin::Created done, const juce::File& program)
            {
                auto* o = new Opening (d, std::move (done), program);
                o->launch (rate, block);
            }

        private:
            Opening (const juce::PluginDescription& d, RemotePlugin::Created cb, const juce::File& program) : description (d), done (std::move (cb)), executable (program) {}

            void launch (double rate, int block)
            {
                bridge = Bridge::create();
                redirect = std::make_shared<Link::Events>();
                link = std::make_unique<Link> (Link::Events {
                    [this, r = redirect] (Message type, juce::MemoryBlock content) { if (r->message) r->message (type, std::move (content)); else if (type == Message::loaded) loaded (content); },
                    [this, r = redirect] { if (r->lost) r->lost(); else finish (nullptr, u ("El plugin se ha cerrado al abrirlo.")); } });
                startTimer (loadTimeout);
                if (bridge == nullptr || ! link->launchWorkerProcess (executable, workerId, 10000, 0) || ! link->send (Message::load, Remote::loadRequest (description, *bridge, rate, block)))
                    juce::MessageManager::callAsync ([this] { finish (nullptr, u ("No se pudo preparar el proceso del plugin.")); });
            }

            void loaded (const juce::MemoryBlock& content)
            {
                const auto xml = xmlIn (content);
                if (xml == nullptr || xml->hasAttribute ("error"))
                {
                    finish (nullptr, xml != nullptr ? xml->getStringAttribute ("error") : u ("No se pudo abrir el plugin."));
                    return;
                }
                RemotePlugin::BusesProperties buses;
                for (const auto* b : xml->getChildWithTagNameIterator ("BUS"))
                    buses.addBus (b->getBoolAttribute ("input"), b->getStringAttribute ("name"), juce::AudioChannelSet::canonicalChannelSet (b->getIntAttribute ("channels", 2)));
                auto remote = std::make_unique<Remote> (buses, description, executable, std::move (bridge), std::move (link), *xml);
                *redirect = remote->events();
                finish (std::move (remote), {});
            }

            void timerCallback() override { finish (nullptr, u ("El plugin tarda demasiado en abrirse.")); }

            void finish (std::unique_ptr<juce::AudioPluginInstance> plugin, const juce::String& error)
            {
                if (std::exchange (finished, true))
                    return;
                stopTimer();
                auto callback = std::move (done);
                // Se está dentro de un aviso de la propia conexión: se borra después
                juce::MessageManager::callAsync ([this] { delete this; });
                if (callback)
                    callback (std::move (plugin), error);
            }

            juce::PluginDescription description;
            RemotePlugin::Created done;
            juce::File executable;
            std::unique_ptr<Bridge> bridge;
            std::unique_ptr<Link> link;
            std::shared_ptr<Link::Events> redirect;
            bool finished = false;
        };

        // =================================================================================
        class RemoteScanner final : public juce::KnownPluginList::CustomScanner
        {
        public:
            explicit RemoteScanner (const juce::File& program) : executable (program) {}

            bool findPluginTypesFor (juce::AudioPluginFormat& format, juce::OwnedArray<juce::PluginDescription>& result, const juce::String& file) override
            {
                if (! wanted.load())
                {
                    format.findAllTypesForFile (result, file);
                    return true;
                }
                if (link == nullptr)
                {
                    link = std::make_unique<Link> (Link::Events {});
                    if (! link->launchWorkerProcess (executable, workerId, 10000, 0))
                    {
                        // Sin poder abrir el proceso no se sabe nada del plugin: se examina aquí, como siempre
                        link.reset();
                        format.findAllTypesForFile (result, file);
                        return true;
                    }
                }
                juce::MemoryBlock reply;
                if (! link->ask (Message::scan, blockOf (file), reply, scanTimeout))
                {
                    link.reset();           // se ha cerrado o colgado: los siguientes, en uno nuevo
                    return false;
                }
                if (const auto xml = xmlIn (reply))
                    for (const auto* x : xml->getChildIterator())
                        if (auto d = std::make_unique<juce::PluginDescription>(); d->loadFromXml (*x))
                            result.add (d.release());
                return true;
            }

            void scanFinished() override { link.reset(); }

        private:
            juce::File executable;
            std::unique_ptr<Link> link;
        };

        juce::File programOr (const juce::File& f) { return f != juce::File() ? f : juce::File::getSpecialLocation (juce::File::currentExecutableFile); }
    }

    void RemotePlugin::create (const juce::PluginDescription& description, double sampleRate, int blockSize, Created done, const juce::File& executable)
    {
        Opening::start (description, sampleRate, blockSize, std::move (done), programOr (executable));
    }

    std::unique_ptr<juce::KnownPluginList::CustomScanner> createRemoteScanner (const juce::File& executable)
    {
        return std::make_unique<RemoteScanner> (programOr (executable));
    }

    void RemotePlugin::markAudioThread() noexcept { audioThread = true; }
    bool RemotePlugin::isWanted() noexcept { return wanted.load(); }
    void RemotePlugin::setWanted (bool separate) noexcept { wanted.store (separate); }

    void RemotePlugin::setTroubleHandler (std::function<void (const juce::String&, const juce::String&)> handler) { troubleHandler() = std::move (handler); }
}
