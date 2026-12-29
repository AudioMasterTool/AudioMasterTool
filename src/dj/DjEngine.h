#pragma once

#include "core/RtPublisher.h"
#include "dj/DjSampler.h"
#include "dsp/DjEq.h"
#include "dsp/DjFx.h"
#include "dsp/fx/Effect.h"
#include "practice/PracticePlayer.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <array>
#include <atomic>
#include <cmath>
#include <memory>
#include <vector>

namespace amt::dj
{
    /**
        Mesa de DJ: cuatro platos (reproductor con tempo y bloqueo de tono) que se pueden sincronizar con uno maestro,
        y por canal ganancia, ecualizador de 3 bandas con corte total, mando de color, escucha previa (CUE), fader y
        lado del crossfader. Además, dos unidades de efectos al tempo, 16 muestras, micrófono, volumen general con
        limitador y grabación de la sesión en WAV de 24 bits.

        Escucha por auriculares: por las salidas 3-4 si la interfaz las tiene activas, o «dividido»
        (máster en mono por la izquierda y auriculares por la derecha, con un cable divisor). Cabina: salidas 5-6.

        Hilos: process() es del hilo de audio (sin reservas ni bloqueos); el resto, del de interfaz.
    */
    class DjEngine
    {
    public:
        static constexpr int numDecks = 4;
        static constexpr int maxChunk = practice::PracticePlayer::maxChunk;

        enum class CueMode { outputs34, split };

        DjEngine();
        ~DjEngine();

        void prepare (double sampleRate, int maxBlockSize);
        void deviceStopped();

        practice::PracticePlayer& player (int deck) noexcept { return decks[static_cast<size_t> (deck)].player; }

        // --- Canal (hilo de interfaz; atómicos) -------------------------------------------
        void setTrim (int deck, double db) noexcept;
        void setEq (int deck, double lowDb, double midDb, double highDb) noexcept;
        /** Mando de color (-1..1): el filtro o el efecto elegido con setColorType. */
        void setFilter (int deck, double amount) noexcept;
        void setFader (int deck, double level) noexcept;          // 0..1
        void setCue (int deck, bool on) noexcept;
        bool isCue (int deck) const noexcept { return decks[static_cast<size_t> (deck)].cue.load(); }
        /** Tempo del plato: 'ratio' 1 = original. Con bloqueo de tono, el tono no cambia. */
        void setTempo (int deck, double ratio, bool keyLock) noexcept;
        /** Empujón momentáneo (±, para ajustar a oído): multiplica el tempo mientras dure. */
        void setNudge (int deck, double factor) noexcept;
        /** Cambio de tono en semitonos (para mezclar en tonalidades compatibles), sin cambiar el tempo. */
        void setKeyShift (int deck, int semitones) noexcept;
        /**
            Ganancia de actuación (0..1), aparte del fader: la usan las florituras (eco de salida)
            para cortar el plato sin mover el fader. Va con rampa y antes de los efectos.
        */
        void setPerformanceGain (int deck, double gain) noexcept;

        // --- Efectos ---------------------------------------------------------------------
        using FxType = dsp::DjBeatFx::Type;
        using ColorType = dsp::DjColorFx::Type;
        static constexpr int numFxUnits = 2;
        static constexpr int masterTarget = numDecks;              // destino «máster» de una unidad

        /**
            Unidad de efectos: un efecto al tempo que se asigna a los platos que se quiera o al máster. Va después del
            fader: los ecos y la reverb siguen sonando al cerrar el canal.
        */
        void setFxUnit (int unit, FxType type, bool on, double amount, double beats) noexcept;
        void setFxAssign (int unit, int target, bool on) noexcept;
        bool isFxAssigned (int unit, int target) const noexcept { return ((units[static_cast<size_t> (unit)].assign.load() >> target) & 1) != 0; }

        /** Efecto de actuación de un plato (pads de efectos, eco de salida), aparte de las unidades. */
        void setPadFx (int deck, FxType type, bool on, double amount, double beats) noexcept;
        FxType getPadFx (int deck) const noexcept { return static_cast<FxType> (decks[static_cast<size_t> (deck)].padFx.type.load()); }

        /** Qué hace el mando de color de los canales: filtro, eco dub, espacio, lo-fi o ruido. */
        void setColorType (ColorType t) noexcept { colorType.store (static_cast<int> (t)); colorDirty.store (true); }

        // --- Sincronía continua -------------------------------------------------------------
        /**
            Pulsos de la canción (segundos) y su tempo medio. Con ellos el motor mantiene en fase los platos
            sincronizados y coloca los efectos en el pulso. Vacío = sin rejilla.
        */
        void setGrid (int deck, std::vector<double> beats, double bpm);
        /** Plato que marca el tempo (-1 = ninguno). */
        void setSyncMaster (int deck) noexcept { syncMaster.store (deck); }
        int getSyncMaster() const noexcept     { return syncMaster.load(); }
        /** SYNC enganchado: el plato sigue el tempo y el pulso del maestro mientras suenan los dos. */
        void setSync (int deck, bool on) noexcept;
        bool isSync (int deck) const noexcept { return decks[static_cast<size_t> (deck)].sync.load(); }
        /** Tempo que lleva de verdad (con la sincronía y el empujón). */
        double getEffectiveTempo (int deck) const noexcept { return decks[static_cast<size_t> (deck)].effective.load(); }
        /** Pulso por el que va el plato (negativo si no hay rejilla). */
        double getBeat (int deck) const noexcept { return decks[static_cast<size_t> (deck)].beatNow.load(); }

        // --- Muestras, micrófono, preescucha y cabina ---------------------------------------
        DjSampler& getSampler() noexcept { return sampler; }
        void setSamplerDb (double db) noexcept;
        void setSamplerCue (bool on) noexcept { samplerCue.store (on); }

        /** Canal de entrada del micrófono (entre los activos); -1 = apagado. Nunca va a la cabina. */
        void setMicInput (int channel) noexcept { micInput.store (channel); }
        void setMicDb (double db) noexcept;
        void setMicEq (double lowDb, double midDb, double highDb) noexcept;
        /** Al hablar, la música baja estos dB (0 = no baja). */
        void setTalkover (double db) noexcept { talkoverDb.store (juce::jlimit (0.0, 40.0, std::isfinite (db) ? db : 0.0)); }
        float consumeMicPeak() noexcept { return micPeak.exchange (0.0f); }

        /** Reproductor para probar canciones de la lista: solo se oye por los auriculares. */
        practice::PracticePlayer& previewPlayer() noexcept { return preview; }

        /** Salida de cabina por las salidas 5-6, con su volumen. */
        void setBooth (bool on, double db) noexcept;

        // --- Mezcla ---------------------------------------------------------------------
        void setCrossfader (double position) noexcept;            // -1 (A) .. +1 (B)
        /** Lado del crossfader de un canal: izquierda, directo (no le afecta) o derecha. */
        enum class Side { left, thru, right };
        void setSide (int deck, Side side) noexcept { decks[static_cast<size_t> (deck)].side.store (static_cast<int> (side)); }
        Side getSide (int deck) const noexcept      { return static_cast<Side> (decks[static_cast<size_t> (deck)].side.load()); }
        void setCrossfaderSharp (bool sharp) noexcept { crossSharp.store (sharp); }
        void setMasterDb (double db) noexcept;
        void setLimiter (bool on) noexcept { limiterOn.store (on); }
        void setCueMix (double mix) noexcept;                     // 0 = solo CUE, 1 = solo máster
        void setCueDb (double db) noexcept;
        void setCueMode (CueMode m) noexcept { cueMode.store (m == CueMode::split ? 1 : 0); }

        /** Ganancia de cada plato por el crossfader (para pruebas e interfaz). */
        static std::array<float, 2> crossfaderGains (double position, bool sharp) noexcept;

        /** Picos desde la última lectura (0..1): platos (pre-fader) y máster. */
        float consumeDeckPeak (int deck) noexcept { return decks[static_cast<size_t> (deck)].peak.exchange (0.0f); }
        float consumeMasterPeak (int channel) noexcept { return masterPeak[static_cast<size_t> (channel)].exchange (0.0f); }
        /** Veces que el limitador ha tenido que actuar fuerte (para avisar de que se va demasiado alto). */
        int consumeLimiterHits() noexcept { return limiterHits.exchange (0); }

        // --- Grabación de la sesión -------------------------------------------------------
        /** Empieza a grabar en un WAV de 24 bits (lo que sale por el máster). Devuelve un error. */
        juce::String startRecording (const juce::File& wavFile);
        /** Para y cierra el archivo (espera a que se escriba lo pendiente). */
        void stopRecording();
        bool isRecording() const noexcept { return recorder.load() != nullptr; }
        double recordedSeconds() const noexcept;
        juce::File recordingFile() const { return currentRecording; }
        /** Bloques que no cupieron en la cola de escritura (disco demasiado lento). */
        int droppedBlocks() const noexcept { return dropped.load(); }

        /**
            true (una vez) si el dispositivo de audio se paró mientras se grababa. Desde ese momento
            no se escribe nada más (al volver podría ir a otra frecuencia); la interfaz debe parar la
            grabación para cerrar el archivo.
        */
        bool takeRecordingInterrupted() noexcept { return isRecording() && interrupted.exchange (false); }

        /**
            Sesiones que se quedaron a medias (el programa se cerró grabando) en esa carpeta: repara
            la cabecera de cada WAV para que se pueda abrir. Devuelve sus nombres.
        */
        static juce::StringArray recoverInterruptedRecordings (const juce::File& folder);

        /**
            Hilo de audio: suma el máster a las salidas 1-2 (y los auriculares a 3-4 o
            divididos). Escribe en el archivo de la sesión si se está grabando.
        */
        void process (float* const* outputs, int numOutputs, int numSamples,
                      const float* const* inputs = nullptr, int numInputs = 0) noexcept;

    private:
        /** Lo que pide la interfaz a un efecto. */
        struct FxControl
        {
            std::atomic<int> type { 0 };
            std::atomic<bool> on { false };
            std::atomic<float> amount { 0.5f };
            std::atomic<double> beats { 1.0 };
        };
        /** Un efecto aplicado a un destino; 'idle' cuenta lo que lleva sin hacer falta (la cola se deja acabar). */
        struct FxInstance
        {
            dsp::DjBeatFx fx;
            double idle = 1e9;
        };
        struct Unit : FxControl
        {
            std::atomic<int> assign { 0 };
            std::array<FxInstance, numDecks + 1> targets;
        };
        struct Grid
        {
            std::vector<double> beats;
            double bpm = 0.0;
        };
        struct Deck
        {
            practice::PracticePlayer player;
            dsp::DjEq eq;
            std::atomic<float> trim { 1.0f }, fader { 1.0f };
            std::atomic<bool> cue { false };
            std::atomic<double> eqLow { 0.0 }, eqMid { 0.0 }, eqHigh { 0.0 }, filter { 0.0 };
            std::atomic<bool> eqDirty { true };
            std::atomic<double> tempo { 1.0 }, nudge { 1.0 };
            std::atomic<bool> keyLock { true }, tempoDirty { true };
            std::atomic<int> keyShift { 0 };
            std::atomic<float> perfGain { 1.0f };
            std::atomic<float> peak { 0.0f };
            float gainNow = 1.0f;                  // ganancia aplicada (suavizada)
            juce::AudioBuffer<float> buffer { 2, maxChunk };

            std::atomic<int> side { 1 };
            dsp::DjColorFx color;
            FxControl padFx;
            FxInstance pad;

            RtPublisher<Grid> grid;
            std::atomic<bool> sync { false };
            std::atomic<double> effective { 1.0 }, beatNow { -1.0 };
            double beat = -1.0, beatMs = 500.0;    // pulso y duración del pulso en este bloque
            double songBpm = 0.0;                  // tempo original por donde va (en directo cambia un poco)
            double follow = 0.0;                   // tempo que manda la sincronía (0 = el del mando)
            double correction = 1.0;               // empujoncito para volver a la fase
            bool correcting = false;
        };
        void applyTempo (Deck& d) noexcept;
        void updateBeats (Deck& d) noexcept;
        void updateSync() noexcept;
        void runFx (FxInstance& f, const FxControl& c, bool assigned, float* l, float* r, int n, double beatMs, double beat) noexcept;
        void processMic (const float* const* inputs, int numInputs, int n) noexcept;

        std::array<Deck, numDecks> decks;
        std::array<Unit, numFxUnits> units;
        std::atomic<int> colorType { 0 }, syncMaster { -1 };
        std::atomic<bool> colorDirty { false };
        DjSampler sampler;
        std::atomic<float> samplerGain { 1.0f };
        std::atomic<bool> samplerCue { false };
        practice::PracticePlayer preview;
        std::atomic<int> micInput { -1 };
        std::atomic<float> micGain { 1.0f }, micPeak { 0.0f };
        std::atomic<double> micLow { 0.0 }, micMid { 0.0 }, micHigh { 0.0 }, talkoverDb { 0.0 };
        std::atomic<bool> micDirty { true };
        dsp::DjEq micEq;
        float micGainNow = 0.0f, micEnvelope = 0.0f, duckNow = 1.0f, samplerNow = 1.0f;
        std::atomic<bool> boothOn { false };
        std::atomic<float> boothGain { 1.0f };
        juce::AudioBuffer<float> scratch { 2, maxChunk }, mic { 2, maxChunk }, booth { 2, maxChunk };
        std::atomic<float> crossfader { 0.0f }, masterGain { 1.0f }, cueMixValue { 0.5f }, cueGain { 1.0f };
        std::atomic<bool> crossSharp { false }, limiterOn { true };
        std::atomic<int> cueMode { 0 };
        std::array<std::atomic<float>, 2> masterPeak {};
        std::atomic<int> limiterHits { 0 };
        float masterNow = 1.0f;
        std::unique_ptr<dsp::fx::Effect> limiter;
        juce::AudioBuffer<float> master { 2, maxChunk }, cueBus { 2, maxChunk };
        // Los auriculares se retrasan lo mismo que el limitador del máster: si se mezclan CUE y
        // máster, el mismo plato no llega dos veces desfasado (sonaría «hueco», como un flanger).
        juce::AudioBuffer<float> cueDelay { 2, 4096 };
        int cueDelayWrite = 0;
        double sampleRate = 0.0;

        // Grabación: el hilo de audio usa 'recorder' mientras 'recorderBusy' está activo
        juce::TimeSliceThread writerThread { "AMT sesion DJ" };
        std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> recorderOwner;
        std::atomic<juce::AudioFormatWriter::ThreadedWriter*> recorder { nullptr };
        std::atomic<bool> recorderBusy { false };
        std::atomic<juce::int64> recordedSamples { 0 };
        std::atomic<int> dropped { 0 };
        juce::File currentRecording;
        std::atomic<double> recordingRate { 0.0 };
        std::atomic<bool> interrupted { false };      // el dispositivo se paró grabando (no se escribe más)
        std::atomic<bool> stopWriting { false };

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DjEngine)
    };
}
