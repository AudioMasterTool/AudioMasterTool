#pragma once

#include "midi/MidiSink.h"

#include <juce_audio_devices/juce_audio_devices.h>

#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include <vector>

namespace amt::midi
{
    /**
        Las salidas MIDI del ordenador. El hilo de audio deja los mensajes con su hora en una cola sin bloqueos y un hilo
        propio los manda cuando toca (con un error de alrededor de un milisegundo).
    */
    class MidiOutputs final : public MidiSink,
                              private juce::Thread
    {
    public:
        MidiOutputs();
        ~MidiOutputs() override;

        /** Lo que hace falta de una salida del sistema; en las pruebas, otra cosa. */
        struct Device
        {
            virtual ~Device() = default;
            virtual void send (const std::uint8_t* data, int size) = 0;
        };
        using Opener = std::function<std::unique_ptr<Device> (const juce::String& identifier)>;
        /** Quién abre las salidas (las pruebas). Antes de usar nada. */
        void setOpener (Opener o) { opener = std::move (o); }

        // --- Hilo de interfaz ------------------------------------------------------------------
        /** El número de esa salida, el mismo hasta cerrar el programa. Si el identificador ha cambiado, se busca por el nombre. 0: ninguna. */
        int portFor (const juce::String& identifier, const juce::String& name);
        /** Han aparecido o desaparecido salidas: se vuelven a abrir las que hacen falta. */
        void devicesChanged (const juce::Array<juce::MidiDeviceInfo>& available);
        /** Una que hace falta y no se ha podido abrir (la usa otro programa...). */
        juce::StringArray getProblems() const;

        /** Salidas que reciben el reloj (por identificador y nombre). */
        void setClockPorts (const std::vector<juce::MidiDeviceInfo>& ports);
        bool sendsClock (const juce::String& identifier) const;
        bool hasClock() const noexcept { return clockWanted.load (std::memory_order_relaxed); }

        /** Milisegundos que se adelanta (negativo) o se retrasa todo, para cuadrar un equipo que tarda en sonar. */
        void setOffset (double ms) noexcept { offset.store (juce::jlimit (-200.0, 200.0, ms)); }
        double getOffset() const noexcept   { return offset.load(); }

        void usePorts (const std::vector<int>& ports) override;
        void silenceAll() override;

        // --- Hilo de audio ---------------------------------------------------------------------
        /** Empieza un bloque: a qué hora (ms) se oirá su primera muestra. */
        void beginBlock (double heardAt, double sampleRate) noexcept { blockTime = heardAt; samplesToMs = sampleRate > 0.0 ? 1000.0 / sampleRate : 0.0; }
        void send (int port, int sample, const std::uint8_t* data, int size) noexcept override;
        void sendNow (int port, const std::uint8_t* data, int size) noexcept override;
        void sendClock (int sample, const std::uint8_t* data, int size) noexcept override;
        void silence (int port, int channel) noexcept override;

    private:
        static constexpr int everyClock = -1;

        struct Item
        {
            double due = 0.0;               // 0: ya
            std::int16_t port = 0;
            std::uint8_t size = 0;          // 0: silenciar el canal data[0]
            std::uint8_t data[3] {};
        };

        struct Port
        {
            juce::String identifier, name;
            std::unique_ptr<Device> device;
            bool used = false, clock = false, failed = false;
            std::array<std::array<bool, 128>, 16> held {};
        };

        void run() override;
        void push (const Item& item) noexcept;
        void deliver (const Item& item);
        void quiet (Port& port, int channel);
        void openAndClose();

        Opener opener;
        juce::Array<juce::MidiDeviceInfo> present;       // lo último que dijo el sistema (hilo de interfaz)

        mutable std::mutex lock;                         // interfaz y el hilo que manda; el de audio, nunca
        std::vector<std::unique_ptr<Port>> ports;        // el número es la posición + 1
        std::vector<Item> waiting;                       // por hora; solo el hilo que manda

        // Cola del hilo de audio al que manda
        static constexpr std::size_t capacity = 1u << 13;
        std::unique_ptr<Item[]> queue { new Item[capacity] };
        std::atomic<std::size_t> head { 0 }, tail { 0 };

        std::atomic<double> offset { 0.0 };
        std::atomic<bool> clockWanted { false }, anyOpen { false }, allQuiet { false };
        double blockTime = 0.0, samplesToMs = 0.0;       // hilo de audio
        juce::WaitableEvent wake;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MidiOutputs)
    };
}
