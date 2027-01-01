#pragma once

#include <juce_core/juce_core.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <type_traits>

/**
    Lo que comparten el programa y el proceso donde vive un plugin: un trozo de memoria con el audio, el MIDI y los mandos, y
    dos avisos (hay trabajo / ya está). Lo demás (cargar, estado, ventana) va por mensajes.
*/
namespace amt::plugins
{
    constexpr int maxChannels = 128, maxBlock = 4096, maxParameters = 4096, maxMidiBytes = 1 << 16;

    struct SharedData
    {
        static constexpr std::uint32_t signature = 0x33504D41;      // "AMP3"
        std::uint32_t magic = signature, bytes = 0;

        // El programa pide un bloque sumando 1 a 'asked'; el plugin responde igualando 'answered'
        std::atomic<std::uint32_t> asked { 0 }, answered { 0 };
        std::int32_t samples = 0, midiBytes = 0, midiOutBytes = 0;
        std::int32_t offline = 0;

        // Dónde va la canción (hasSong = 0: no se sabe)
        std::int32_t hasSong = 0, playing = 0, recording = 0, looping = 0, beatsPerBar = 4;
        std::int64_t songSample = 0;
        double bpm = 0.0, beat = 0.0, barBeat = 0.0, songSeconds = 0.0, loopFrom = 0.0, loopTo = 0.0;

        struct Parameter
        {
            std::atomic<float> fromHost { 0.0f }, fromPlugin { 0.0f };
            std::atomic<std::uint32_t> hostChanges { 0 }, pluginChanges { 0 };
        };
        Parameter parameters[maxParameters];

        std::uint8_t midi[maxMidiBytes], midiOut[maxMidiBytes];
        float audio[maxChannels][maxBlock];
    };
    static_assert (std::atomic<std::uint32_t>::is_always_lock_free && std::atomic<float>::is_always_lock_free, "se comparte entre procesos");
    static_assert (std::is_standard_layout_v<SharedData>);

    /** La memoria y los avisos. El que la crea le pone nombre y el otro proceso la abre con él. */
    class Bridge
    {
    public:
        /** Nueva (nullptr si el sistema no deja). */
        static std::unique_ptr<Bridge> create();
        /** La de otro proceso. */
        static std::unique_ptr<Bridge> open (const juce::String& name);
        ~Bridge();

        const juce::String& getName() const noexcept { return name; }
        SharedData& data() noexcept { return *shared; }

        // Hilos de audio: no reservan memoria
        void postWork() noexcept;
        void postDone() noexcept;
        /** Espera el aviso como mucho ese tiempo. Puede volver antes: hay que mirar siempre asked y answered. */
        void waitForWork (double milliseconds) noexcept;
        void waitForDone (double milliseconds) noexcept;

    private:
        Bridge() = default;
        bool attach (const juce::String& wantedName, bool isNew);

        struct System;
        std::unique_ptr<System> system;
        juce::String name;
        SharedData* shared = nullptr;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Bridge)
    };

    // --- Mensajes ------------------------------------------------------------------------------------
    enum class Message : int
    {
        // Del programa al plugin
        load = 1, prepare, release, getState, setState, setProgram, showEditor, hideEditor, parameterText, scan,
        // Del plugin al programa
        loaded = 100, reply, latency, editorClosed, stateCopy
    };
    /** Nombre con el que el programa se reconoce a sí mismo cuando hace de proceso de un plugin. */
    constexpr const char* workerId = "amtPluginHost";

    juce::MemoryBlock packMessage (Message type, int id, const juce::MemoryBlock& content);
    juce::MemoryBlock packMessage (Message type, int id, const juce::XmlElement& content);
    bool readMessage (const juce::MemoryBlock& message, Message& type, int& id, juce::MemoryBlock& content);
    std::unique_ptr<juce::XmlElement> xmlIn (const juce::MemoryBlock& content);
    juce::MemoryBlock blockOf (const juce::String& text);

    // --- Sistema -------------------------------------------------------------------------------------
    /** Termina este proceso en el acto, sin pasar por la limpieza de nadie (puede haber un plugin colgado). */
    [[noreturn]] void leaveNow() noexcept;
    /** Que la ventana del plugin pueda ponerse delante de la del programa. */
    void allowOthersInFront() noexcept;
    /** Si el plugin falla, que Windows no pare el proceso con un cuadro de error. */
    void hideCrashDialogs() noexcept;
}
