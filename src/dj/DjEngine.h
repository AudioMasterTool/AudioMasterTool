#pragma once

#include "dsp/DjEq.h"
#include "dsp/fx/Effect.h"
#include "practice/PracticePlayer.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <array>
#include <atomic>
#include <memory>

namespace amt::dj
{
    /**
        Mesa de DJ: dos platos (reproductor con tempo y bloqueo de tono), y por canal ganancia,
        ecualizador de 3 bandas con corte total, filtro, escucha previa (CUE) y fader; crossfader,
        volumen general con limitador y grabación de la sesión en WAV de 24 bits.

        Escucha por auriculares: por las salidas 3-4 si la interfaz las tiene activas, o «dividido»
        (máster en mono por la izquierda y auriculares por la derecha, con un cable divisor).

        Hilos: process() es del hilo de audio (sin reservas ni bloqueos); el resto, del de interfaz.
    */
    class DjEngine
    {
    public:
        static constexpr int numDecks = 2;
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

        // --- Efectos por plato (después del fader) ------------------------------------------
        /**
            Efectos de mesa. Eco y reverb van «en envío»: al bajar la cantidad la cola sigue
            sonando (para salir de un tema con eco). Flanger, phaser y lo-fi van «en inserción»:
            la cantidad es la mezcla seca/procesada.
        */
        enum class FxType { none = 0, echo, pingPong, reverb, flanger, phaser, crush, count };
        static constexpr int numFxTypes = static_cast<int> (FxType::count);
        static const char* fxName (FxType t) noexcept;      // UTF-8
        void setFx (int deck, FxType type) noexcept;
        FxType getFx (int deck) const noexcept { return static_cast<FxType> (decks[static_cast<size_t> (deck)].fxType.load()); }
        void setFxAmount (int deck, double amount) noexcept;  // 0..1
        /** Tiempo del eco (ms); la interfaz lo calcula con el tempo del plato. */
        void setFxTime (int deck, double milliseconds) noexcept;

        // --- Mezcla ---------------------------------------------------------------------
        void setCrossfader (double position) noexcept;            // -1 (A) .. +1 (B)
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
        void process (float* const* outputs, int numOutputs, int numSamples) noexcept;

    private:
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

            // Efectos: uno creado de cada tipo (sin reservas en el hilo de audio)
            std::array<std::unique_ptr<dsp::fx::Effect>, numFxTypes> fx;
            std::atomic<int> fxType { 0 };
            std::atomic<float> fxAmount { 0.0f };
            std::atomic<float> fxTimeMs { 469.0f };
            int fxActive = 0;                      // el que está procesando (hilo de audio)
            float fxAmountNow = 0.0f;
            juce::AudioBuffer<float> fxBuffer { 2, maxChunk }, fxDry { 2, maxChunk };
        };
        void processFx (Deck& d, int n, bool toCue) noexcept;
        void applyTempo (Deck& d) noexcept;

        std::array<Deck, numDecks> decks;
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
