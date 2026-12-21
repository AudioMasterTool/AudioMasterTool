#pragma once

#include "core/RtPublisher.h"
#include "dsp/fx/Effect.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <memory>
#include <vector>

namespace amt::fx
{
    /** Un pedal de la cadena: efecto incluido o plugin VST3. */
    class ChainSlot
    {
    public:
        virtual ~ChainSlot() = default;

        virtual juce::String getName() const = 0;
        virtual bool isPlugin() const noexcept = 0;

        /** Hilo de interfaz, con el audio sin usar este pedal. */
        virtual void prepare (double sampleRate, int maxBlockSize) = 0;
        /** Hilo lector. */
        virtual void reset() noexcept = 0;
        /** Hilo lector: procesa en el sitio (left == right en mono). */
        virtual void process (float* left, float* right, int numSamples) noexcept = 0;

        virtual std::unique_ptr<juce::XmlElement> saveState() const = 0;

        /** Retardo que añade el pedal (muestras). */
        virtual int latencySamples() const noexcept { return 0; }

        void setBypassed (bool b) noexcept { bypassed.store (b); }
        bool isBypassed() const noexcept   { return bypassed.load(); }

        /**
            Reserva lo necesario para puentear sin cortes (hilo de interfaz, con el audio sin
            usar este pedal). Lo llama EffectChain al preparar o insertar el pedal.
        */
        void prepareBypass (double sampleRate, int maxBlockSize);

        /**
            Hilo lector: procesa respetando el bypass. Al activar o puentear el pedal se pasa de
            uno a otro con un fundido corto (sin chasquidos), y puenteado sigue retrasando la
            señal lo mismo que el pedal: así la compensación de retardo del estudio no cambia y
            el audio no salta. Puenteado del todo no gasta procesador.
        */
        void run (float* left, float* right, int numSamples) noexcept;

        static constexpr double bypassFadeSeconds = 0.010;

    private:
        void runChunk (float* left, float* right, int n, bool mono) noexcept;

        std::atomic<bool> bypassed { false };

        // Solo hilo lector (reservado en prepareBypass)
        std::vector<float> dryLeft, dryRight;        // entrada retrasada lo que retrasa el pedal
        std::vector<float> delayLeft, delayRight;    // línea de retardo circular
        int delayPos = 0;
        int chunkCapacity = 0;
        float mix = -1.0f;                           // 1 = suena el pedal, 0 = puenteado; < 0: sin empezar
        float mixStep = 0.01f;
        int warmup = 0;                              // muestras que el pedal procesa antes de volver a oírse
    };

    /** Efecto incluido (lógica en dsp/fx). */
    class BuiltinSlot final : public ChainSlot
    {
    public:
        explicit BuiltinSlot (std::unique_ptr<dsp::fx::Effect> e) : effect (std::move (e)) {}

        dsp::fx::Effect& getEffect() noexcept { return *effect; }

        juce::String getName() const override { return juce::String::fromUTF8 (effect->descriptor().name); }
        bool isPlugin() const noexcept override { return false; }
        void prepare (double sr, int bs) override { effect->prepare (sr, bs); }
        void reset() noexcept override { effect->reset(); }
        void process (float* l, float* r, int n) noexcept override { effect->process (l, r, n); }
        std::unique_ptr<juce::XmlElement> saveState() const override;
        int latencySamples() const noexcept override { return effect->latencySamples(); }

    private:
        std::unique_ptr<dsp::fx::Effect> effect;
    };

    /** Plugin VST3 de efecto. */
    class PluginSlot final : public ChainSlot
    {
    public:
        PluginSlot (std::unique_ptr<juce::AudioPluginInstance> instance, juce::String identifier);
        ~PluginSlot() override;

        juce::AudioPluginInstance& getPlugin() noexcept { return *plugin; }
        const juce::String& getIdentifier() const noexcept { return identifier; }

        juce::String getName() const override { return plugin->getName(); }
        bool isPlugin() const noexcept override { return true; }
        void prepare (double sr, int bs) override;
        void reset() noexcept override;
        void process (float* l, float* r, int n) noexcept override;
        std::unique_ptr<juce::XmlElement> saveState() const override;
        int latencySamples() const noexcept override { return std::max (0, plugin->getLatencySamples()); }

        /** Restaura el estado guardado por saveState() (hilo de interfaz). */
        void restoreState (const juce::XmlElement& xml);

    private:
        std::unique_ptr<juce::AudioPluginInstance> plugin;
        juce::String identifier;
        juce::AudioBuffer<float> buffer;    // reservado en prepare()
        juce::MidiBuffer midi;
        int maxBlock = 0;
    };

    /** Crea un pedal incluido a partir de su estado guardado (nullptr si no es válido). */
    std::unique_ptr<BuiltinSlot> createBuiltinSlot (const juce::XmlElement& xml);
    std::unique_ptr<BuiltinSlot> createBuiltinSlot (const juce::String& effectId);

    /**
        Cadena de pedales de una pista. La estructura (añadir, quitar, ordenar)
        se cambia en el hilo de interfaz y se publica sin bloquear al lector;
        los parámetros y el bypass de cada pedal son atómicos.
    */
    class EffectChain
    {
    public:
        EffectChain() = default;
        ~EffectChain();

        /** Dispositivo arrancando (el audio no procesa). Prepara todos los pedales. */
        void prepare (double sampleRate, int maxBlockSize);

        // --- Hilo de interfaz ------------------------------------------------------------
        int size() const noexcept { return static_cast<int> (slots.size()); }
        ChainSlot* getSlot (int index) const noexcept;
        void insert (int index, std::unique_ptr<ChainSlot> slot);
        std::unique_ptr<ChainSlot> remove (int index);
        void move (int from, int to);
        void clear();

        std::unique_ptr<juce::XmlElement> saveState() const;

        /** Pedales incluidos del estado guardado; los plugins se devuelven para cargarlos aparte. */
        struct PendingPlugin
        {
            int position;
            juce::String identifier;
            std::unique_ptr<juce::XmlElement> state;
            bool bypassed;
        };
        std::vector<PendingPlugin> restoreBuiltins (const juce::XmlElement& xml);

        // --- Hilo lector --------------------------------------------------------------------
        void process (float* left, float* right, int numSamples) noexcept;
        void reset() noexcept;
        /**
            Retardo total de los pedales (muestras), también de los puenteados, que lo mantienen
            para que no cambie al activarlos o quitarlos. El estudio lee las tomas adelantadas
            esta cantidad para que lo procesado suene en su sitio.
        */
        int latencySamples() const noexcept;

        /** El último retardo calculado, para mostrarlo (cualquier hilo). */
        int lastLatency() const noexcept { return reportedLatency.load (std::memory_order_relaxed); }

    private:
        void publishSnapshot();

        struct Snapshot { std::vector<ChainSlot*> slots; };

        std::vector<std::unique_ptr<ChainSlot>> slots;     // propiedad (hilo de interfaz)
        RtPublisher<Snapshot> published;
        juce::CriticalSection prepareLock;
        double sampleRate = 0.0;
        int blockSize = 0;
        mutable std::atomic<int> reportedLatency { 0 };
    };
}
