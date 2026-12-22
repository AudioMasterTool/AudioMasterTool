#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

namespace amt::instruments
{
    /**
        Fuente de sonido que se toca con MIDI (sintetizador interno, SFZ,
        SoundFont o plugin VST3).

        Hilos:
        - prepare(): nunca a la vez que process() (lo garantiza InstrumentHost).
        - process(): hilo de audio. No debe reservar memoria ni bloquear.
        - El resto: hilo de interfaz.
    */
    class Instrument
    {
    public:
        enum class Kind
        {
            builtin,
            sfz,
            sf2,
            plugin
        };

        virtual ~Instrument() = default;

        virtual Kind kind() const noexcept = 0;
        virtual juce::String name() const = 0;

        /** Ubicación de origen (ruta del archivo o identificador del plugin), para recordarlo. */
        const juce::String& source() const noexcept { return sourceId; }
        void setSource (const juce::String& s) { sourceId = s; }

        virtual void prepare (double sampleRate, int maxBlockSize) = 0;

        /**
            Escribe (no suma) numSamples muestras estéreo en out (2 canales).
            numSamples nunca supera el maxBlockSize de prepare().
        */
        virtual void process (juce::AudioBuffer<float>& out, const juce::MidiBuffer& midi) noexcept = 0;

        /** Corta todo el sonido de inmediato (hilo de audio). */
        virtual void allSoundOff() noexcept {}

        /**
            Se va a calcular sin tiempo real (exportar): puede esperar a leer del disco lo que le falte, pero
            tiene que sonar igual que en directo. Con el audio parado.
        */
        virtual void setOffline (bool) {}

        // --- Programas (presets de SoundFont, programas de plugins) ----------
        virtual juce::StringArray programNames() const { return {}; }
        virtual int  currentProgram() const { return 0; }
        virtual void selectProgram (int) {}
        /** Elige el programa General MIDI (0..127) si el instrumento los tiene (SoundFont). */
        virtual bool selectGeneralMidiProgram (int) { return false; }

        // --- Ventana propia (plugins) -----------------------------------------
        virtual bool hasEditor() const { return false; }
        virtual juce::AudioProcessorEditor* createEditor() { return nullptr; }

        // --- Estado (plugins) ---------------------------------------------------
        virtual juce::MemoryBlock saveState() { return {}; }
        virtual void restoreState (const juce::MemoryBlock&) {}

    private:
        juce::String sourceId;
    };

    /** Nombre del tipo para la interfaz. */
    juce::String kindLabel (Instrument::Kind kind);

    /** Sintetizador incluido (no necesita archivos). Identificador de origen: "builtin". */
    std::unique_ptr<Instrument> createBuiltinInstrument();

    /** Batería sintetizada incluida (notas General MIDI). Identificador de origen: "builtin-drums". */
    std::unique_ptr<Instrument> createBuiltinDrumKit();

    /** Carga un SFZ. Puede tardar (lectura de muestras): llamar desde un hilo de trabajo. */
    std::unique_ptr<Instrument> createSfzInstrument (const juce::File& file, juce::String& error);

    /** Carga un SoundFont 2. Puede tardar: llamar desde un hilo de trabajo. */
    std::unique_ptr<Instrument> createSf2Instrument (const juce::File& file, juce::String& error);

    /** Envuelve un plugin ya creado (hilo de interfaz). */
    std::unique_ptr<Instrument> createPluginInstrument (std::unique_ptr<juce::AudioPluginInstance> plugin,
                                                        const juce::String& identifier);
}
