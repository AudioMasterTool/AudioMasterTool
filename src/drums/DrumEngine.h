#pragma once

#include "core/RtPublisher.h"
#include "dsp/DrumSampler.h"
#include "dsp/DrumSynth.h"
#include "drums/DrumPattern.h"
#include "instruments/InstrumentHost.h"

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_events/juce_events.h>

#include <array>
#include <atomic>
#include <functional>
#include <memory>

namespace amt::drums
{
    /**
        Caja de ritmos: patrones con cualquier compás, figura y swing, modo
        canción, kit sintetizado incluido o cualquier instrumento de la biblioteca
        (kits SFZ, SoundFont General MIDI, VST3), y sincronía con el estudio.

        Hilos:
        - Todo lo público (salvo prepare, process y renderOffline) se llama desde el hilo de interfaz.
        - process() desde el hilo de audio: no reserva memoria ni bloquea.
        - Los pasos se guardan en atómicos: editar la rejilla no detiene el audio.
    */
    class DrumEngine final : public juce::ChangeBroadcaster
    {
    public:
        DrumEngine();
        ~DrumEngine() override;

        static constexpr int maxChunk = 2048;

        // --- Dispositivo ----------------------------------------------------------------
        void prepare (double sampleRate, int blockSize);
        void deviceStopped() noexcept { playing.store (false); }

        struct Sync
        {
            bool studioPlaying = false;
            double beatStart = 0.0, beatEnd = 0.0;      // pulsos al principio y al final del trozo
            double samplesPerBeat = 24000.0;
            // Cambio de tempo dentro del trozo (changeOffset < 0: no hay)
            int changeOffset = -1;
            double changeBeat = 0.0, samplesPerBeatAfter = 0.0;
        };

        /** Hilo de audio: escribe (no suma) el sonido de la caja en left/right. n ≤ maxChunk. */
        void process (float* left, float* right, int n, const Sync& sync) noexcept;

        // --- Canción (hilo de interfaz) --------------------------------------------------
        const Song& getSong() const noexcept { return song; }
        void setSong (Song newSong);
        void resetSong();

        void setStep (int pattern, int lane, int step, std::uint8_t velocity);
        void setShape (int pattern, const PatternShape& shape);
        void clearPattern (int pattern);
        void copyPattern (int from, int to);
        void applyPreset (int pattern, const RhythmPreset& preset);
        void setTempo (double bpm);
        void setSongMode (bool songMode);
        void setLoop (bool loop);
        void setCurrentPattern (int pattern);       // si suena, cambia al terminar el patrón en curso
        void setSequence (std::vector<SequenceEntry> sequence);

        void setLane (int index, const Lane& lane);
        bool addLane (const Lane& lane);
        void removeLane (int index);

        // --- Sonido ---------------------------------------------------------------------
        enum class Source { builtinKit, instrument };
        void setKitStyle (dsp::KitStyle style);
        dsp::KitStyle getKitStyle() const noexcept { return kitStyle; }
        Source getSource() const noexcept { return static_cast<Source> (source.load()); }
        /** Instrumento de la biblioteca (nullptr = volver al kit incluido). Devuelve el anterior. */
        std::unique_ptr<instruments::Instrument> setInstrument (std::unique_ptr<instruments::Instrument> instrument);
        instruments::Instrument* getInstrument() const noexcept { return instrumentHost.getInstrument(); }
        void setVolume (float v) noexcept { volume.store (juce::jlimit (0.0f, 1.5f, v)); }
        float getVolume() const noexcept { return volume.load(); }
        float consumePeak() noexcept { return peak.exchange (0.0f); }
        /** Toca un carril al momento (botón de prueba). */
        void audition (int lane, int velocity = velocityNormal) noexcept;

        // --- Transporte -----------------------------------------------------------------
        void play();
        void stop();
        bool isRunning() const noexcept { return running.load(); }       // suena (sola o con el estudio)
        bool isPlaying() const noexcept { return playing.load(); }       // reproducción propia
        void setFollowStudio (bool f) noexcept { followStudio.store (f); }
        bool getFollowStudio() const noexcept { return followStudio.load(); }

        /** Lo que suena ahora (para la interfaz). */
        int    getActivePattern() const noexcept { return activePatternUi.load(); }
        double getPatternPosition() const noexcept { return patternPositionUi.load(); }   // negras dentro del patrón
        double getSongPosition() const noexcept { return songPositionUi.load(); }

        // --- Render y archivos ------------------------------------------------------------
        /**
            Renderiza la canción (o el patrón actual 'patternRepeats' veces) con el sonido
            elegido. Bloquea: llamar desde un hilo de trabajo. Mientras dura, la caja calla.
        */
        juce::String renderOffline (juce::AudioBuffer<float>& out, double sampleRate, int patternRepeats,
                                    const std::function<bool (double)>& keepGoing);
        bool isRendering() const noexcept { return rendering.load(); }

        std::unique_ptr<juce::XmlElement> createXml() const;
        juce::String restoreFromXml (const juce::XmlElement& xml);

        /** Datos del instrumento de la biblioteca guardados con la sesión (para volver a cargarlo). */
        struct InstrumentRef
        {
            juce::String kind, location, name;
            int program = -1;
        };
        InstrumentRef getInstrumentRef() const { return instrumentRef; }
        void setInstrumentRef (InstrumentRef ref) { instrumentRef = std::move (ref); }

    private:
        struct Snapshot
        {
            std::vector<Segment> segments;     // modo canción
            double songLength = 0.0;
            bool songMode = false;
            bool loop = true;
            double tempo = 100.0;
            std::vector<PatternShape> shapes;
            int numLanes = 0;
            std::array<int, maxLanes> notes {};
            std::array<bool, maxLanes> audible {};
        };

        struct StepStore
        {
            std::unique_ptr<std::atomic<std::uint8_t>[]> data;
            StepStore();
            static size_t index (int p, int l, int s) noexcept
            {
                return (static_cast<size_t> (p) * maxLanes + static_cast<size_t> (l)) * maxStepsPerPattern + static_cast<size_t> (s);
            }
        };

        /** Fuente de pasos para forEachHit sobre la copia atómica. */
        struct AtomicSteps
        {
            const StepStore& store;
            const Snapshot& snap;
            int numLanes() const noexcept { return snap.numLanes; }
            int velocity (int p, int l, int s) const noexcept
            {
                if (! snap.audible[static_cast<size_t> (l)] || s < 0 || s >= maxStepsPerPattern)
                    return 0;
                return store.data[StepStore::index (p, l, s)].load (std::memory_order_relaxed);
            }
        };

        void publishSnapshot();
        void publishSamples();
        void syncStore (int pattern);
        void scheduleHits (const Snapshot& snap, double blockStart, double from, double to, double samplesPerQuarter,
                           int n, bool noLoop) noexcept;
        void trigger (const Snapshot& snap, int lane, int velocity, int offset, double stepQuarters, double samplesPerQuarter) noexcept;

        // Modelo (hilo de interfaz)
        Song song;
        dsp::KitStyle kitStyle = dsp::KitStyle::acoustic;
        InstrumentRef instrumentRef;
        juce::CriticalSection modelLock;      // song (lectura desde prepare) y publicaciones

        // Compartido con el hilo de audio
        StepStore store;
        RtPublisher<Snapshot> snapshot;
        RtPublisher<dsp::DrumSampleSet> sampleSet;
        instruments::InstrumentHost instrumentHost;
        std::atomic<double> sampleRate { 0.0 };
        std::atomic<int> blockSize { 512 };
        std::atomic<int> source { 0 };
        std::atomic<float> volume { 0.9f };
        std::atomic<float> peak { 0.0f };
        std::atomic<bool> playing { false }, running { false }, followStudio { true };
        std::atomic<bool> restartRequested { false };
        std::atomic<int> requestedPattern { 0 };
        std::atomic<int> auditionLane { -1 }, auditionVelocity { 0 };
        std::atomic<bool> suspended { false }, processing { false }, rendering { false };
        std::atomic<int> activePatternUi { 0 };
        std::atomic<double> patternPositionUi { 0.0 }, songPositionUi { 0.0 };

        // Solo hilo de audio (o de render con el audio en pausa)
        dsp::DrumSampler sampler;
        const dsp::DrumSampleSet* currentSet = nullptr;
        double positionQ = 0.0;           // reproducción propia, en negras
        double loopOrigin = 0.0;          // modo patrón: dónde empezó el patrón en curso
        int activePattern = 0;
        bool wasRunning = false;
        bool wasSynced = false;
        float smoothedVolume = 0.9f;
        juce::MidiBuffer midi;
        struct PendingOff { int note; int remaining; };
        std::array<PendingOff, 256> pendingOffs {};
        int numPendingOffs = 0;
        juce::AudioBuffer<float> scratch { 2, maxChunk };
        std::vector<Segment> oneSegment = std::vector<Segment> (1, Segment { 0, 0.0, 4.0 });

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DrumEngine)
    };
}
