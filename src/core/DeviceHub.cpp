#include "core/DeviceHub.h"
#include "i18n/I18n.h"
#include "dsp/NoteUtils.h"

namespace amt
{
    namespace
    {
        namespace Keys
        {
            constexpr const char* autoEnable   = "devices.autoEnableMidi";
            constexpr const char* disabledMidi = "devices.disabledMidi";
            constexpr const char* clockOutputs = "devices.midiClockOutputs";
            constexpr const char* outputOffset = "devices.midiOutputOffsetMs";
        }

        /** Tiempo durante el que un cambio del gestor de audio se atribuye a un cambio de la lista de dispositivos. */
        constexpr juce::uint32 listChangeWindowMs = 3000;

        juce::String fromUtf8 (const std::string& s)
        {
            return juce::String::fromUTF8 (s.c_str());
        }
    }

    juce::String describeMidiMessage (const juce::MidiMessage& m)
    {
        const auto note = [] (int n) { return fromUtf8 (dsp::noteNameWithOctave (n, dsp::defaultNaming())); };
        const auto channel = m.getChannel() > 0 ? juce::String::fromUTF8 (amt::i18n::tr ("  ·  canal ")) + juce::String (m.getChannel())
                                                : juce::String();

        if (m.isNoteOn())
            return juce::String::fromUTF8 (amt::i18n::tr ("Nota ")) + note (m.getNoteNumber()) + juce::String::fromUTF8 (amt::i18n::tr ("  ·  vel. ")) + juce::String (m.getVelocity()) + channel;
        if (m.isNoteOff())
            return juce::String::fromUTF8 (amt::i18n::tr ("Suelta ")) + note (m.getNoteNumber()) + channel;
        if (m.isSustainPedalOn())
            return juce::String::fromUTF8 (amt::i18n::tr ("Pedal de sustain pisado")) + channel;
        if (m.isSustainPedalOff())
            return juce::String::fromUTF8 (amt::i18n::tr ("Pedal de sustain soltado")) + channel;

        if (m.isController())
        {
            const int cc = m.getControllerNumber();
            juce::String label;
            switch (cc)
            {
                case 1:  label = juce::String::fromUTF8 (amt::i18n::tr ("Rueda de modulación")); break;
                case 7:  label = juce::String::fromUTF8 (amt::i18n::tr ("Volumen")); break;
                case 10: label = juce::String::fromUTF8 (amt::i18n::tr ("Panorama")); break;
                case 11: label = juce::String::fromUTF8 (amt::i18n::tr ("Expresión")); break;
                default: label = "Control " + juce::String (cc); break;
            }
            return label + " = " + juce::String (m.getControllerValue()) + channel;
        }

        if (m.isPitchWheel())
        {
            const int bend = m.getPitchWheelValue() - 8192;
            return "Pitch bend " + juce::String (bend > 0 ? "+" : "") + juce::String (bend) + channel;
        }
        if (m.isProgramChange())
            return juce::String::fromUTF8 (amt::i18n::tr ("Programa ")) + juce::String (m.getProgramChangeNumber() + 1) + channel;
        if (m.isChannelPressure() || m.isAftertouch())
            return "Aftertouch" + channel;
        if (m.isSysEx())
            return "SysEx (" + juce::String (m.getSysExDataSize()) + " bytes)";

        return juce::String::fromUTF8 (amt::i18n::tr ("Mensaje MIDI"));
    }

    // =========================================================================
    DeviceHub::DeviceHub (AudioEngine& audioEngine, juce::PropertiesFile& settingsFile, const juce::XmlElement* savedAudioState)
        : engine (audioEngine),
          deviceManager (audioEngine.getDeviceManager()),
          settings (settingsFile)
    {
        autoEnable = settings.getBoolValue (Keys::autoEnable, true);
        userDisabledMidi.addLines (settings.getValue (Keys::disabledMidi));
        userDisabledMidi.removeEmptyStrings();

        // La preferencia de audio es la guardada, aunque esa interfaz no esté conectada ahora.
        if (savedAudioState != nullptr)
            preferredAudioState = std::make_unique<juce::XmlElement> (*savedAudioState);
        else
            preferredAudioState = deviceManager.createStateXml();

        deviceManager.addMidiInputDeviceCallback ({}, this);
        deviceManager.addChangeListener (this);

        for (auto* type : deviceManager.getAvailableDeviceTypes())
            type->addListener (this);

        knownAudioDevices = currentAudioDeviceNames();
        refreshMidiDevices (false);

        // Las pistas del estudio nombran sus aparatos; quien sabe cuáles están conectados es esto
        auto& outputs = engine.getMidiOutputs();
        outputs.setOffset (settings.getDoubleValue (Keys::outputOffset, 0.0));
        for (const auto& line : juce::StringArray::fromLines (settings.getValue (Keys::clockOutputs)))
            if (const auto id = line.upToFirstOccurrenceOf ("\t", false, false); id.isNotEmpty())
                clockOutputs.push_back ({ line.fromFirstOccurrenceOf ("\t", false, false), id });
        outputs.devicesChanged (getMidiOutputs());
        outputs.setClockPorts (clockOutputs);
        engine.getStudio().setMidiPortFinder ([this] (const studio::MidiDevice& d, bool output)
                                              { return output ? engine.getMidiOutputs().portFor (d.identifier, d.name) : inputPortFor (d); });

        midiListConnection = juce::MidiDeviceListConnection::make ([this] { refreshMidiDevices (true); });
    }

    DeviceHub::~DeviceHub()
    {
        midiListConnection.reset();
        engine.getStudio().setMidiPortFinder ({});

        for (auto* type : deviceManager.getAvailableDeviceTypes())
            type->removeListener (this);

        deviceManager.removeChangeListener (this);
        deviceManager.removeMidiInputDeviceCallback ({}, this);
    }

    // -------------------------------------------------------------------------
    // MIDI
    // -------------------------------------------------------------------------
    std::uint16_t DeviceHub::sourceIdFor (const juce::String& identifier)
    {
        const juce::SpinLock::ScopedLockType sl (activityLock);
        if (auto it = sourceIds.find (identifier); it != sourceIds.end())
            return it->second;

        const auto id = static_cast<std::uint16_t> (sourceIds.size() + 1);   // 0 = teclado en pantalla
        sourceIds[identifier] = id;
        return id;
    }

    void DeviceHub::refreshMidiDevices (bool announce)
    {
        const auto available = juce::MidiInput::getAvailableDevices();

        for (const auto& info : available)
        {
            sourceIdFor (info.identifier);

            const bool isNew = ! knownMidiInputs.contains (info);
            if (! isNew && announce)
                continue;

            const bool shouldEnable = autoEnable && ! userDisabledMidi.contains (info.identifier);
            if (shouldEnable && ! deviceManager.isMidiInputDeviceEnabled (info.identifier))
                deviceManager.setMidiInputDeviceEnabled (info.identifier, true);

            if (isNew && announce && onDeviceEvent)
                onDeviceEvent (juce::String::fromUTF8 (amt::i18n::tr ("Dispositivo MIDI conectado: ")) + info.name, true);
        }

        if (announce && onDeviceEvent)
            for (const auto& old : knownMidiInputs)
                if (! available.contains (old))
                    onDeviceEvent (juce::String::fromUTF8 (amt::i18n::tr ("Dispositivo MIDI desconectado: ")) + old.name, false);

        knownMidiInputs = available;

        if (announce)
        {
            engine.getMidiOutputs().devicesChanged (getMidiOutputs());
            engine.getMidiOutputs().setClockPorts (clockOutputs);
            engine.getStudio().midiPortsChanged();
        }
        sendChangeMessage();
    }

    std::vector<DeviceHub::MidiDevice> DeviceHub::getMidiInputs() const
    {
        std::vector<MidiDevice> result;
        for (const auto& info : juce::MidiInput::getAvailableDevices())
            result.push_back ({ info, deviceManager.isMidiInputDeviceEnabled (info.identifier) });
        return result;
    }

    juce::Array<juce::MidiDeviceInfo> DeviceHub::getMidiOutputs() const
    {
        return juce::MidiOutput::getAvailableDevices();
    }

    int DeviceHub::inputPortFor (const studio::MidiDevice& device)
    {
        const auto available = juce::MidiInput::getAvailableDevices();
        for (const auto& info : available)
            if (info.identifier == device.identifier)
                return sourceIdFor (info.identifier);
        for (const auto& info : available)
            if (info.name == device.name)
                return sourceIdFor (info.identifier);
        return 0;
    }

    bool DeviceHub::isClockOutput (const juce::MidiDeviceInfo& output) const
    {
        return engine.getMidiOutputs().sendsClock (output.identifier);
    }

    void DeviceHub::setClockOutput (const juce::MidiDeviceInfo& output, bool on)
    {
        std::erase_if (clockOutputs, [&output] (const auto& o) { return o.identifier == output.identifier || o.name == output.name; });
        if (on)
            clockOutputs.push_back (output);
        juce::StringArray lines;
        for (const auto& o : clockOutputs)
            lines.add (o.identifier + "\t" + o.name);
        settings.setValue (Keys::clockOutputs, lines.joinIntoString ("\n"));
        engine.getMidiOutputs().setClockPorts (clockOutputs);
        sendChangeMessage();
    }

    void DeviceHub::setMidiOutputOffset (double ms)
    {
        engine.getMidiOutputs().setOffset (ms);
        settings.setValue (Keys::outputOffset, engine.getMidiOutputs().getOffset());
    }

    void DeviceHub::setMidiInputEnabled (const juce::String& identifier, bool enabled)
    {
        deviceManager.setMidiInputDeviceEnabled (identifier, enabled);

        if (enabled)
            userDisabledMidi.removeString (identifier);
        else
            userDisabledMidi.addIfNotAlreadyThere (identifier);

        saveMidiSettings();

        sendChangeMessage();
    }

    void DeviceHub::setAutoEnableNewMidiDevices (bool shouldAutoEnable)
    {
        autoEnable = shouldAutoEnable;
        saveMidiSettings();
        if (autoEnable)
            refreshMidiDevices (false);
    }

    void DeviceHub::saveMidiSettings()
    {
        settings.setValue (Keys::autoEnable, autoEnable);
        settings.setValue (Keys::disabledMidi, userDisabledMidi.joinIntoString ("\n"));
    }

    DeviceHub::Activity DeviceHub::getActivity (const juce::String& identifier) const
    {
        const juce::SpinLock::ScopedLockType sl (activityLock);
        if (auto it = activity.find (identifier); it != activity.end())
            return it->second;
        return {};
    }

    juce::String DeviceHub::nameForSource (std::uint16_t source) const
    {
        juce::String identifier;
        {
            const juce::SpinLock::ScopedLockType sl (activityLock);
            for (const auto& [id, number] : sourceIds)
                if (number == source)
                    identifier = id;
        }
        if (identifier.isEmpty())
            return {};
        for (const auto& d : juce::MidiInput::getAvailableDevices())
            if (d.identifier == identifier)
                return d.name;
        return {};
    }

    void DeviceHub::setControllerDevices (const juce::StringArray& names)
    {
        const juce::SpinLock::ScopedLockType sl (activityLock);
        controllerDevices = names;
    }

    juce::StringArray DeviceHub::getControllerDevices() const
    {
        const juce::SpinLock::ScopedLockType sl (activityLock);
        return controllerDevices;
    }

    void DeviceHub::handleIncomingMidiMessage (juce::MidiInput* source, const juce::MidiMessage& message)
    {
        // Hilo MIDI (no es el de audio): aquí sí se puede reservar memoria.
        const auto* raw = message.getRawData();
        const int size = message.getRawDataSize();
        if (raw == nullptr || size <= 0)
            return;

        const auto status = raw[0];
        const bool realtime = status >= 0xf8;   // reloj, start/stop, active sensing

        const juce::String identifier = source != nullptr ? source->getIdentifier() : juce::String();
        std::uint16_t sourceId = 0;

        bool controller = false;
        {
            const juce::SpinLock::ScopedLockType sl (activityLock);
            if (auto it = sourceIds.find (identifier); it != sourceIds.end())
                sourceId = it->second;
            controller = source != nullptr && controllerDevices.contains (source->getName());
        }

        const int length = midi::shortMessageLength (status);
        if (length > 0 && length <= size && ! realtime)
        {
            midi::MidiEvent event;
            // La hora a la que llega, no la que dice el controlador: algunos cuentan con otro reloj, que se va separando
            event.time = juce::Time::getMillisecondCounterHiRes();
            event.size = static_cast<std::uint8_t> (length);
            event.source = sourceId;
            for (int i = 0; i < length; ++i)
                event.data[i] = raw[i];

            controlQueue.push (event);
            if (controller)
            {
                // Un controlador de DJ no toca notas en el instrumento ni en el estudio
                auto description = describeMidiMessage (message);
                const juce::SpinLock::ScopedLockType sl (activityLock);
                auto& a = activity[identifier];
                ++a.count;
                a.lastMessage = std::move (description);
                return;
            }

            engine.getMidiQueue().push (event);

            if (message.isNoteOnOrOff() || message.isAllNotesOff() || message.isAllSoundOff())
            {
                displayQueue.push (event);
                scoreQueue.push (event);
            }
        }

        if (! realtime)
        {
            auto description = describeMidiMessage (message);
            const juce::SpinLock::ScopedLockType sl (activityLock);
            auto& a = activity[identifier];
            ++a.count;
            a.lastMessage = std::move (description);
        }
    }

    // -------------------------------------------------------------------------
    // Audio
    // -------------------------------------------------------------------------
    juce::StringArray DeviceHub::currentAudioDeviceNames() const
    {
        juce::StringArray names;
        for (auto* type : deviceManager.getAvailableDeviceTypes())
        {
            for (const auto& n : type->getDeviceNames (false))
                names.addIfNotAlreadyThere (n);
            for (const auto& n : type->getDeviceNames (true))
                names.addIfNotAlreadyThere (n);
        }
        return names;
    }

    std::vector<std::pair<juce::String, juce::StringArray>> DeviceHub::getAudioDevicesByType() const
    {
        std::vector<std::pair<juce::String, juce::StringArray>> result;
        for (auto* type : deviceManager.getAvailableDeviceTypes())
        {
            juce::StringArray names;
            for (const auto& n : type->getDeviceNames (false))
                names.addIfNotAlreadyThere (n);
            for (const auto& n : type->getDeviceNames (true))
                names.addIfNotAlreadyThere (n);
            result.emplace_back (type->getTypeName(), names);
        }
        return result;
    }

    void DeviceHub::audioDeviceListChanged()
    {
        refreshAudioDevices (true);
    }

    void DeviceHub::refreshAudioDevices (bool announce)
    {
        const auto now = currentAudioDeviceNames();
        bool changed = false;

        for (const auto& n : now)
        {
            if (! knownAudioDevices.contains (n))
            {
                changed = true;
                if (announce && onDeviceEvent)
                    onDeviceEvent (juce::String::fromUTF8 (amt::i18n::tr ("Audio conectado: ")) + n, true);
            }
        }

        for (const auto& n : knownAudioDevices)
        {
            if (! now.contains (n))
            {
                changed = true;
                if (announce && onDeviceEvent)
                    onDeviceEvent (juce::String::fromUTF8 (amt::i18n::tr ("Audio desconectado: ")) + n, false);
            }
        }

        knownAudioDevices = now;

        if (changed)
        {
            lastListChangeMs = juce::Time::getMillisecondCounter();
            restorePreferredAudioDeviceIfAvailable();

            sendChangeMessage();
        }
    }

    void DeviceHub::changeListenerCallback (juce::ChangeBroadcaster*)
    {
        // Los cambios que no vienen de enchufar o desenchufar algo son elecciones del usuario.
        if (currentAudioDeviceNames() != knownAudioDevices)
        {
            refreshAudioDevices (true);
            return;
        }

        const bool recentListChange = juce::Time::getMillisecondCounter() - lastListChangeMs < listChangeWindowMs;
        if (! restoringAudio && ! recentListChange && deviceManager.getCurrentAudioDevice() != nullptr)
            preferredAudioState = deviceManager.createStateXml();

        sendChangeMessage();
    }

    void DeviceHub::restorePreferredAudioDeviceIfAvailable()
    {
        if (preferredAudioState == nullptr)
            return;

        const auto& xml = *preferredAudioState;
        const auto typeName   = xml.getStringAttribute ("deviceType");
        const auto outputName = xml.getStringAttribute ("audioOutputDeviceName");
        const auto inputName  = xml.getStringAttribute ("audioInputDeviceName");
        if (outputName.isEmpty() && inputName.isEmpty())
            return;

        // ¿Ya se está usando?
        const auto current = deviceManager.getAudioDeviceSetup();
        if (deviceManager.getCurrentAudioDeviceType() == typeName
            && current.outputDeviceName == outputName && current.inputDeviceName == inputName
            && deviceManager.getCurrentAudioDevice() != nullptr)
            return;

        // ¿Está conectada?
        juce::AudioIODeviceType* type = nullptr;
        for (auto* t : deviceManager.getAvailableDeviceTypes())
            if (t->getTypeName() == typeName)
                type = t;
        if (type == nullptr)
            return;

        const bool outputAvailable = outputName.isEmpty() || type->getDeviceNames (false).contains (outputName);
        const bool inputAvailable  = inputName.isEmpty()  || type->getDeviceNames (true).contains (inputName);
        if (! outputAvailable || ! inputAvailable)
            return;

        const juce::ScopedValueSetter<bool> guard (restoringAudio, true);

        deviceManager.setCurrentAudioDeviceType (typeName, true);

        auto setup = deviceManager.getAudioDeviceSetup();
        setup.outputDeviceName = outputName;
        setup.inputDeviceName = inputName;
        setup.sampleRate = xml.getDoubleAttribute ("audioDeviceRate", setup.sampleRate);
        setup.bufferSize = xml.getIntAttribute ("audioDeviceBufferSize", setup.bufferSize);

        if (xml.hasAttribute ("audioDeviceInChans"))
        {
            setup.inputChannels.parseString (xml.getStringAttribute ("audioDeviceInChans"), 2);
            setup.useDefaultInputChannels = false;
        }
        if (xml.hasAttribute ("audioDeviceOutChans"))
        {
            setup.outputChannels.parseString (xml.getStringAttribute ("audioDeviceOutChans"), 2);
            setup.useDefaultOutputChannels = false;
        }

        const auto error = deviceManager.setAudioDeviceSetup (setup, true);

        if (error.isEmpty() && onDeviceEvent)
            onDeviceEvent (juce::String::fromUTF8 (amt::i18n::tr ("Se ha vuelto a usar ")) + (outputName.isNotEmpty() ? outputName : inputName), true);
    }

    std::unique_ptr<juce::XmlElement> DeviceHub::createPreferredAudioStateXml() const
    {
        if (preferredAudioState != nullptr)
            return std::make_unique<juce::XmlElement> (*preferredAudioState);
        return deviceManager.createStateXml();
    }
}
