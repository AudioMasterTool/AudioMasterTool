#pragma once

#include "dsp/fx/Effect.h"
#include "studio/SongPlace.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <cstdint>
#include <memory>
#include <string_view>
#include <utility>
#include <vector>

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
        /** Clase del VST3 (ver plugins::vst3ClassIdOf). Vacía si no lo es. */
        virtual juce::String pluginClassId() { return {}; }

        // --- Programas (presets de SoundFont, programas de plugins) ----------
        virtual juce::StringArray programNames() const { return {}; }
        virtual int  currentProgram() const { return 0; }
        virtual void selectProgram (int) {}
        /** Baterías General MIDI que tiene (banco 128 de un SoundFont): programa y nombre. */
        virtual std::vector<std::pair<int, juce::String>> drumKits() const { return {}; }
        /** La batería que suena por el canal 10. false si no la tiene. */
        virtual bool selectDrumKit (int /*program*/) { return false; }
        /** Elige el programa General MIDI (0..127) si el instrumento los tiene (SoundFont). */
        virtual bool selectGeneralMidiProgram (int) { return false; }

        // --- Ventana propia (plugins) -----------------------------------------
        virtual bool hasEditor() const { return false; }
        virtual juce::AudioProcessorEditor* createEditor() { return nullptr; }

        // --- Estado (plugins) ---------------------------------------------------
        virtual juce::MemoryBlock saveState() { return {}; }
        virtual void restoreState (const juce::MemoryBlock&) {}

        /**
            Dónde va la canción en el siguiente process(), para lo que va sincronizado. 'ahead': lo que retrasa lo que viene
            detrás; las notas que llegan ahora son de tantas muestras después.
        */
        virtual void setTransport (const studio::SongPlace& /*song*/, int /*ahead*/) noexcept {}

        // --- Salidas de más (plugins con varias salidas estéreo) ----------------------------------------
        /** Sus nombres, sin la principal. */
        virtual juce::StringArray extraOutputs() const { return {}; }
        /** Hilo de audio: suma en 'out' (2 canales) lo que ha salido por una de ellas en el último process(). */
        virtual void addExtraOutput (int /*index*/, juce::AudioBuffer<float>& /*out*/) const noexcept {}
        /** Como si ya llevara sonando estos segundos (exportar solo un tramo). */
        virtual void advance (double /*seconds*/) noexcept {}

        // --- Mandos propios (el sintetizador incluido y los SFZ que los traen) --------------------------------------------
        /** Mandos que se pueden mover y automatizar (vacío: no tiene). */
        virtual const std::vector<dsp::fx::ParamInfo>& parameters() const;
        /** Cualquier hilo. */
        virtual void  setParameter (int, float) noexcept {}
        virtual float getParameter (int) const noexcept { return 0.0f; }
        /** Posición de un mando por su identificador, o -1. */
        int parameterIndex (std::string_view id) const noexcept;

    private:
        juce::String sourceId;
    };

    // --- Tono de una sola nota -------------------------------------------------------------------
    // Las notas escritas pueden llevar su propia inflexión (estirados, caídas, vibrato). La rueda de MIDI mueve
    // todas las del canal, así que viaja en un mensaje propio: F0 7D <canal> <nota> <centésimas de semitono, 14 bits> F7.
    // Cabe en un juce::MidiMessage sin reservar memoria.
    void addNoteBend (juce::MidiBuffer& buffer, int channel, int note, int cents, int sample) noexcept;
    /** true si el mensaje es uno de esos. */
    bool readNoteBend (const std::uint8_t* data, int size, int& note, int& cents) noexcept;

    /** Nombre del tipo para la interfaz. */
    juce::String kindLabel (Instrument::Kind kind);

    /** Sintetizador incluido (no necesita archivos). Identificador de origen: "builtin". */
    std::unique_ptr<Instrument> createBuiltinInstrument();

    /** Batería sintetizada incluida (notas General MIDI). Identificador de origen: "builtin-drums". */
    std::unique_ptr<Instrument> createBuiltinDrumKit();

    /**
        Sintetizador sustractivo incluido (dsp::SubSynth). Sus programas son los sonidos de fábrica y su estado, el
        texto "mando=valor;...". Identificador de origen: "synth".
    */
    std::unique_ptr<Instrument> createSynthInstrument();

    /** Carga un SFZ. Puede tardar (lectura de muestras): llamar desde un hilo de trabajo. */
    std::unique_ptr<Instrument> createSfzInstrument (const juce::File& file, juce::String& error);

    /** Carga un SoundFont 2. Puede tardar: llamar desde un hilo de trabajo. */
    std::unique_ptr<Instrument> createSf2Instrument (const juce::File& file, juce::String& error);

    /** Envuelve un plugin ya creado (hilo de interfaz). */
    std::unique_ptr<Instrument> createPluginInstrument (std::unique_ptr<juce::AudioPluginInstance> plugin,
                                                        const juce::String& identifier);
}
