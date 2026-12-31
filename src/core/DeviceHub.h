#pragma once

#include "core/AudioEngine.h"
#include "midi/MidiEventQueue.h"

#include <juce_audio_devices/juce_audio_devices.h>

#include <functional>
#include <map>
#include <memory>
#include <vector>

namespace amt
{
    /**
        Vigila los dispositivos conectados al PC:

        - Teclados y controladores MIDI (USB, Bluetooth en Windows 10/11, o
          conectores DIN a través de una interfaz): se detectan al enchufarlos,
          se activan solos (opcional) y su MIDI llega al instrumento activo.
        - Interfaces de audio (donde se enchufan guitarras, micrófonos, etc. por
          jack o XLR): se avisa al conectar o desconectar, y si se vuelve a
          conectar la interfaz que el usuario había elegido, se recupera sola.

        Todo se usa desde el hilo de interfaz salvo la recepción de MIDI.
        Envía un mensaje de cambio (ChangeBroadcaster) cuando cambian los dispositivos o su estado.
    */
    class DeviceHub final : public juce::ChangeBroadcaster,
                            private juce::MidiInputCallback,
                            private juce::ChangeListener,
                            private juce::AudioIODeviceType::Listener
    {
    public:
        DeviceHub (AudioEngine& engine, juce::PropertiesFile& settings, const juce::XmlElement* savedAudioState);
        ~DeviceHub() override;

        struct MidiDevice
        {
            juce::MidiDeviceInfo info;
            bool enabled = false;
        };

        struct Activity
        {
            juce::uint32 count = 0;          // mensajes recibidos (para hacer parpadear el piloto)
            juce::String lastMessage;        // descripción del último mensaje
        };

        std::vector<MidiDevice> getMidiInputs() const;
        juce::Array<juce::MidiDeviceInfo> getMidiOutputs() const;
        /** Mandar el reloj MIDI de la canción por esa salida (se recuerda). */
        void setClockOutput (const juce::MidiDeviceInfo& output, bool on);
        bool isClockOutput (const juce::MidiDeviceInfo& output) const;
        /** Adelanto (negativo) o retraso de todo lo que sale por MIDI, en ms (se recuerda). */
        void setMidiOutputOffset (double ms);

        void setMidiInputEnabled (const juce::String& identifier, bool enabled);
        Activity getActivity (const juce::String& identifier) const;

        bool getAutoEnableNewMidiDevices() const noexcept { return autoEnable; }
        void setAutoEnableNewMidiDevices (bool shouldAutoEnable);

        /** Nombres de las interfaces de audio detectadas, por tipo de controlador. */
        std::vector<std::pair<juce::String, juce::StringArray>> getAudioDevicesByType() const;

        /**
            Estado del dispositivo de audio que eligió el usuario (para guardarlo al salir).
            Si la interfaz preferida está desconectada en ese momento, se conserva igualmente.
        */
        std::unique_ptr<juce::XmlElement> createPreferredAudioStateXml() const;

        /** Avisos de conexión y desconexión (texto ya preparado para mostrar). */
        std::function<void (const juce::String& message, bool connected)> onDeviceEvent;

        /**
            Notas recibidas de los dispositivos MIDI, para mostrarlas en el teclado
            en pantalla (hilo de interfaz, sin bloquear al productor).
        */
        midi::MidiEventQueue& getDisplayQueue() noexcept { return displayQueue; }

        /** Notas recibidas para escribir partituras (entrada paso a paso). Hilo de interfaz. */
        midi::MidiEventQueue& getScoreQueue() noexcept { return scoreQueue; }

        /** Todos los mensajes (notas y controles) para la mesa de DJ. Hilo de interfaz. */
        midi::MidiEventQueue& getControlQueue() noexcept { return controlQueue; }
        /** Nombre del dispositivo de un evento (por su 'source'). */
        juce::String nameForSource (std::uint16_t source) const;
        /**
            Dispositivos que son controladores de DJ: sus mensajes solo van a la mesa de DJ, no al
            instrumento ni al estudio (así sus botones no suenan como notas). Por nombre.
        */
        void setControllerDevices (const juce::StringArray& names);
        juce::StringArray getControllerDevices() const;

    private:
        void handleIncomingMidiMessage (juce::MidiInput* source, const juce::MidiMessage& message) override;
        void changeListenerCallback (juce::ChangeBroadcaster*) override;
        void audioDeviceListChanged() override;

        void refreshMidiDevices (bool announce);
        void refreshAudioDevices (bool announce);
        void restorePreferredAudioDeviceIfAvailable();
        juce::StringArray currentAudioDeviceNames() const;
        void saveMidiSettings();
        std::uint16_t sourceIdFor (const juce::String& identifier);
        /** El número de un teclado de los que hay conectados (por identificador o, si ha cambiado, por el nombre), o 0. */
        int inputPortFor (const studio::MidiDevice& device);

        AudioEngine& engine;
        juce::AudioDeviceManager& deviceManager;
        juce::PropertiesFile& settings;

        juce::MidiDeviceListConnection midiListConnection;
        juce::Array<juce::MidiDeviceInfo> knownMidiInputs;
        juce::StringArray userDisabledMidi;   // identificadores desactivados a mano
        std::vector<juce::MidiDeviceInfo> clockOutputs;
        bool autoEnable = true;

        juce::StringArray knownAudioDevices;
        std::unique_ptr<juce::XmlElement> preferredAudioState;
        bool restoringAudio = false;
        juce::uint32 lastListChangeMs = 0;

        // Actividad por dispositivo (escrita desde el hilo MIDI)
        mutable juce::SpinLock activityLock;
        std::map<juce::String, Activity> activity;
        std::map<juce::String, std::uint16_t> sourceIds;

        midi::MidiEventQueue displayQueue { 1024 };
        midi::MidiEventQueue scoreQueue { 1024 };
        midi::MidiEventQueue controlQueue { 4096 };
        juce::StringArray controllerDevices;           // protegido por activityLock

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DeviceHub)
    };

    /** Texto breve que describe un mensaje MIDI ("Nota Do4 · vel. 100", "Control 64 = 127"...). */
    juce::String describeMidiMessage (const juce::MidiMessage& message);
}
