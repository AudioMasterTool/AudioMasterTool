#pragma once

#include "i18n/I18n.h"
#include "core/RtPublisher.h"
#include "dsp/fx/Effect.h"
#include "plugins/PluginLayout.h"
#include "plugins/SongPlayHead.h"
#include "studio/SongPlace.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>
#include <atomic>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace amt::fx
{
    /** De dónde sacan los pedales con sidechain la señal de otra pista (hilo lector). */
    class KeySource
    {
    public:
        virtual ~KeySource() = default;
        /**
            Señal de esa pista para el bloque en curso (al menos 'numSamples' muestras). Nunca nullptr:
            si la pista no existe o no está lista, silencio.
        */
        virtual void getKey (int trackId, int numSamples, const float*& left, const float*& right) const noexcept = 0;
    };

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
        /**
            Hilo lector: dónde va la canción en el siguiente run(). 'ahead': lo que retrasan este pedal y los que van
            detrás; lo que entra ahora en él es de tantas muestras después.
        */
        virtual void setTransport (const studio::SongPlace& /*song*/, int /*ahead*/) noexcept {}
        /** Hilo lector: como si ya llevara sonando estos segundos. */
        virtual void advance (double /*seconds*/) noexcept {}

        // --- Sidechain ----------------------------------------------------------------------
        /** El pedal puede seguir la señal de otra pista. */
        virtual bool acceptsKey() const noexcept { return false; }
        /** Hilo lector: clave para el siguiente process() (nullptr = su propia entrada). */
        virtual void setKeyInput (const float* /*left*/, const float* /*right*/) noexcept {}

        static constexpr int noKeyTrack = 0;     // sin elegir: el pedal no actúa
        static constexpr int ownKeyTrack = -1;   // la propia pista
        /** Identificador (Track::id) de la pista que manda, o una de las constantes. Cualquier hilo. */
        void setKeyTrack (int trackId) noexcept { keyTrack.store (acceptsKey() ? std::max (trackId, ownKeyTrack) : noKeyTrack); }
        int  getKeyTrack() const noexcept       { return keyTrack.load(); }

        // --- Automatización --------------------------------------------------------------------
        /** Identificador estable del pedal dentro de su cadena (se guarda en el proyecto). 0 = sin asignar. */
        int  getUid() const noexcept   { return uid; }

        /** Mando que se puede automatizar. */
        struct AutomatableParam
        {
            std::string id;
            juce::String name;
            float min = 0.0f, max = 1.0f;
            bool stepped = false;      // interruptor o lista de opciones
            bool fixed = false;        // se mueve a mano, pero no se le puede dibujar una curva
            juce::String unit;
            juce::StringArray choices;
        };
        virtual std::vector<AutomatableParam> getAutomatableParams() const { return {}; }
        /** Posición del mando con ese identificador para get/setAutomatable, o -1. Hilo de interfaz. */
        virtual int automatableIndex (const std::string& /*id*/) const { return -1; }
        /** Termina lo que el pedal esté calculando aparte (fuera del hilo de audio; antes de exportar). */
        virtual void settle() {}

        // --- Archivo ---------------------------------------------------------------------------
        /** El pedal usa un archivo del usuario (una respuesta al impulso). */
        virtual bool usesFile() const noexcept { return false; }
        /** Su ruta completa o, si aquí falta, la portátil (library/PortablePath). Hilo de interfaz. */
        virtual juce::String getFile() const { return {}; }
        /** Lo carga. Si no se puede, se conserva la ruta y el sonido pasa sin cambios (getFileError dice por qué). */
        virtual void setFile (const juce::String& /*location*/) {}
        virtual juce::String getFileError() const { return {}; }

        /** Cualquier hilo. */
        virtual void setAutomatable (int /*index*/, float /*value*/) noexcept {}
        virtual float getAutomatable (int /*index*/) const noexcept { return 0.0f; }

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
        void run (float* left, float* right, int numSamples, const float* keyLeft = nullptr, const float* keyRight = nullptr) noexcept;

        static constexpr double bypassFadeSeconds = 0.010;

    private:
        friend class EffectChain;
        void runChunk (float* left, float* right, int n, bool mono) noexcept;

        int uid = 0;
        std::atomic<bool> bypassed { false };
        std::atomic<int> keyTrack { noKeyTrack };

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

        juce::String getName() const override { return juce::String::fromUTF8 (amt::i18n::tr (effect->descriptor().name)); }
        bool isPlugin() const noexcept override { return false; }
        void prepare (double sr, int bs) override { effect->prepare (sr, bs); }
        void reset() noexcept override { effect->reset(); }
        void process (float* l, float* r, int n) noexcept override { effect->process (l, r, n); }
        std::unique_ptr<juce::XmlElement> saveState() const override;
        int latencySamples() const noexcept override { return effect->latencySamples(); }
        void setTransport (const studio::SongPlace& song, int) noexcept override { effect->setTransport (song.bpm, song.beat); }
        void advance (double seconds) noexcept override { effect->advance (seconds); }
        bool acceptsKey() const noexcept override { return effect->hasKeyInput(); }
        void setKeyInput (const float* l, const float* r) noexcept override { effect->setKeyInput (l, r); }
        std::vector<AutomatableParam> getAutomatableParams() const override;
        int automatableIndex (const std::string& id) const override { return effect->paramIndex (id); }
        void setAutomatable (int index, float value) noexcept override { effect->setParam (index, value); }
        float getAutomatable (int index) const noexcept override { return effect->getParam (index); }
        void settle() override { effect->settle(); }
        bool usesFile() const noexcept override;
        juce::String getFile() const override { return file; }
        void setFile (const juce::String& location) override;
        juce::String getFileError() const override { return fileError; }

    private:
        std::unique_ptr<dsp::fx::Effect> effect;
        juce::String file, fileError;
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
        void setTransport (const studio::SongPlace& s, int ahead) noexcept override { song = s; songAhead = ahead; }
        /** Tiene entrada de sidechain. */
        bool acceptsKey() const noexcept override { return key.count > 0; }
        void setKeyInput (const float* l, const float* r) noexcept override { keyLeft = l; keyRight = r; }

        std::vector<AutomatableParam> getAutomatableParams() const override;
        int automatableIndex (const std::string& id) const override;
        void setAutomatable (int index, float value) noexcept override;
        float getAutomatable (int index) const noexcept override;

        /** Restaura el estado guardado por saveState() (hilo de interfaz). */
        void restoreState (const juce::XmlElement& xml);

    private:
        std::unique_ptr<juce::AudioPluginInstance> plugin;
        juce::String identifier;
        mutable juce::String classId;       // se le pregunta al guardar por primera vez
        juce::AudioBuffer<float> buffer;    // reservado en prepare()
        juce::MidiBuffer midi;
        int maxBlock = 0;
        plugins::KeyChannels key;

        // Hilo lector
        plugins::SongPlayHead playHead;
        studio::SongPlace song;
        int songAhead = 0;
        const float *keyLeft = nullptr, *keyRight = nullptr;
    };

    /**
        Sitio de un plugin que aún se está cargando o que no se pudo cargar (no instalado, movido...).
        Deja pasar el sonido y conserva su estado tal cual: guardar el proyecto no lo pierde, y al
        abrirlo donde el plugin sí está vuelve con sus ajustes.
    */
    class MissingPluginSlot final : public ChainSlot
    {
    public:
        explicit MissingPluginSlot (const juce::XmlElement& savedState);

        juce::String getName() const override;
        bool isPlugin() const noexcept override { return true; }
        void prepare (double, int) override {}
        void reset() noexcept override {}
        void process (float*, float*, int) noexcept override {}
        std::unique_ptr<juce::XmlElement> saveState() const override;
        bool acceptsKey() const noexcept override { return true; }      // que no se olvide a quién seguía

        /** Por qué no está (vacío mientras se carga). */
        const juce::String& getError() const noexcept { return error; }
        void setError (const juce::String& e)         { error = e; }
        int getToken() const noexcept                 { return token; }

    private:
        friend class EffectChain;
        std::shared_ptr<ChainSlot> replacement;       // el plugin que ocupó este sitio (para deshacer)
        juce::XmlElement state;
        juce::String error;
        int token;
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
        /** El pedal, compartido: quien lo dibuja lo mantiene vivo aunque salga de la cadena. */
        std::shared_ptr<ChainSlot> getSharedSlot (int index) const { return getSlot (index) != nullptr ? slots[static_cast<size_t> (index)] : nullptr; }
        /** El pedal con ese identificador, o nullptr. */
        ChainSlot* findSlot (int uid) const noexcept;
        void insert (int index, std::shared_ptr<ChainSlot> slot);
        std::shared_ptr<ChainSlot> remove (int index);
        void move (int from, int to);
        void clear();

        /**
            Foto de la cadena para deshacer: los pedales (compartidos), su orden, sus mandos, si están
            puenteados y a quién siguen. De un plugin no se guardan los mandos, que se tocan en su ventana.
        */
        struct State
        {
            struct Item
            {
                std::shared_ptr<ChainSlot> slot;
                bool bypassed = false;
                int keyTrack = 0;
                std::vector<float> values;
                juce::String file;
            };
            std::vector<Item> items;
        };
        State captureState() const;
        void applyState (const State& state);

        std::unique_ptr<juce::XmlElement> saveState() const;
        /** Lo mismo sin las pistas de sidechain, que solo valen en su proyecto (para guardar presets). */
        std::unique_ptr<juce::XmlElement> savePreset() const;

        /** Cambia las pistas de sidechain de los pedales (al abrir un proyecto las pistas estrenan identificador). */
        void remapKeyTracks (const std::function<int (int oldTrackId)>& newIdFor);
        /** Pistas a las que siguen los pedales de esta cadena (puede haber repetidas). */
        std::vector<int> getKeyTracks() const;

        /**
            Pone los pedales del estado guardado al final de la cadena. Los plugins quedan como
            MissingPluginSlot en su sitio y se devuelven para cargarlos aparte (resolvePlugin / failPlugin).
        */
        struct PendingPlugin
        {
            int token;
            juce::String identifier;
            std::unique_ptr<juce::XmlElement> state;
            bool bypassed;
        };
        std::vector<PendingPlugin> restoreBuiltins (const juce::XmlElement& xml);
        /** El plugin ya está cargado: ocupa su sitio con el estado y el bypass que tenía. false si el hueco ya no existe. */
        bool resolvePlugin (int token, std::unique_ptr<PluginSlot> plugin);
        /** No se pudo cargar: el hueco se queda, con el motivo. */
        void failPlugin (int token, const juce::String& error);

        // --- Hilo lector --------------------------------------------------------------------
        /** 'keys' da la señal de las otras pistas; sin él (máster, editor) los sidechain siguen su propia entrada. */
        void process (float* left, float* right, int numSamples, const KeySource* keys = nullptr) noexcept;
        /** Dónde va la canción en el siguiente process() (vale solo para ese). Sin llamarlo, está parada. */
        void setTransport (const studio::SongPlace& place) noexcept { song = place; }
        /** Fuera del hilo de audio, con la cadena sin cambiar: los pedales terminan lo que calculan aparte. */
        void settle();
        /** Coloca los LFO como si la cadena llevara sonando estos segundos. */
        void advance (double seconds) noexcept;

        /** Hilo lector: llama a visit (trackId) por cada pista a la que sigue algún pedal. */
        template <typename Visitor>
        void visitKeyTracks (Visitor&& visit) const noexcept
        {
            const typename RtPublisher<Snapshot>::Reader reader (published);
            if (reader)
                for (const auto* slot : reader->slots)
                    if (const int id = slot->getKeyTrack(); id > 0)
                        visit (id);
        }

        /**
            Hilo lector: llama a fn (pedal, retardo) por cada pedal; el retardo es el que hay desde su
            entrada hasta el final de la cadena (lo que se oirá de lo que entra ahora en él).
        */
        template <typename Fn>
        void forEachSlot (Fn&& fn) noexcept
        {
            const typename RtPublisher<Snapshot>::Reader reader (published);
            if (! reader)
                return;
            int remaining = 0;
            for (const auto* slot : reader->slots)
                remaining += slot->latencySamples();
            for (auto* slot : reader->slots)
            {
                fn (*slot, remaining);
                remaining -= slot->latencySamples();
            }
        }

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
        int indexOfMissing (int token) const noexcept;

        struct Snapshot { std::vector<ChainSlot*> slots; };

        std::vector<std::shared_ptr<ChainSlot>> slots;     // hilo de interfaz (compartidos con las fotos de deshacer)
        int lastUid = 0;                                   // no se repiten aunque el pedal se quite
        RtPublisher<Snapshot> published;
        juce::CriticalSection prepareLock;
        studio::SongPlace song;                            // hilo lector
        double sampleRate = 0.0;
        int blockSize = 0;
        mutable std::atomic<int> reportedLatency { 0 };
    };
}
