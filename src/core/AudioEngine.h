#pragma once

#include "core/SystemAudio.h"
#include "core/InputTap.h"
#include "core/SequencePlayer.h"
#include "dj/DjEngine.h"
#include "drums/DrumEngine.h"
#include "score/ScorePlayer.h"
#include "practice/PracticePlayer.h"
#include "practice/ABPlayer.h"
#include "dsp/MetronomeEngine.h"
#include "dsp/LatencyProbe.h"
#include "fx/EffectChain.h"
#include "instruments/LayerRack.h"
#include "midi/BlockClock.h"
#include "midi/MidiEventQueue.h"
#include "midi/MidiOutputs.h"
#include "studio/StudioEngine.h"
#include "sync/LinkSession.h"

#include <juce_audio_devices/juce_audio_devices.h>

#include <array>
#include <atomic>
#include <memory>
#include <vector>

namespace amt
{
    /**
        Motor de audio central. Es el único AudioIODeviceCallback de la
        aplicación: cada módulo aporta su parte al callback desde aquí.
    */
    class AudioEngine final : private juce::AudioIODeviceCallback
    {
    public:
        AudioEngine();
        ~AudioEngine() override;

        /**
            Abre el dispositivo de audio. Usa el estado guardado si existe.
            @returns Mensaje de error vacío si todo ha ido bien.
        */
        juce::String initialise (const juce::XmlElement* savedState);

        /** Estado del dispositivo para guardarlo en los ajustes (puede ser nullptr). */
        std::unique_ptr<juce::XmlElement> createStateXml() const;

        juce::AudioDeviceManager&    getDeviceManager() noexcept { return deviceManager; }
        dsp::MetronomeEngine&        getMetronome() noexcept     { return metronome; }
        /** Medida de la latencia de ida y vuelta (señal de prueba por las salidas, grabada por las entradas). */
        dsp::LatencyProbe&           getLatencyProbe() noexcept  { return latencyProbe; }
        InputTap&                    getInputTap() noexcept      { return inputTap; }
        instruments::LayerRack& getInstruments() noexcept        { return instrumentLayers; }
        studio::StudioEngine&        getStudio() noexcept        { return studio; }
        drums::DrumEngine&           getDrums() noexcept         { return drumMachine; }
        score::ScorePlayer&          getScorePlayer() noexcept   { return scorePlayer; }
        practice::PracticePlayer&    getPracticePlayer() noexcept { return practicePlayer; }
        /** Reproductor de la página de análisis (independiente del de práctica). */
        practice::PracticePlayer&    getAnalysisPlayer() noexcept { return analysisPlayer; }
        /** Para escuchar un archivo del explorador del Estudio antes de usarlo. */
        practice::PracticePlayer&    getPreviewPlayer() noexcept { return previewPlayer; }
        /** Comparador original / masterizada de la página de masterización. */
        practice::ABPlayer&          getMasteringPlayer() noexcept { return masteringPlayer; }
        /** El de la ventana Masterizar que se abre desde el Estudio (no toca lo que haya en la página Masterizar). */
        practice::ABPlayer&          getStudioMasteringPlayer() noexcept { return studioMasteringPlayer; }
        /** Reproductor del editor de audio (lee directo; con tempo, tono o velocidad, pasa por el estirador). */
        practice::PracticePlayer&    getEditorPlayer() noexcept { return editorPlayer; }

        /**
            Escucha previa del editor: lo que suena del editor pasa por esta cadena de efectos y
            después por la ganancia y el panorama, solo mientras la escucha previa está activa.
        */
        fx::EffectChain&             getEditorChain() noexcept { return editorChain; }
        void setEditorPreview (bool enabled) noexcept               { editorPreview.store (enabled); }
        bool isEditorPreviewEnabled() const noexcept                { return editorPreview.load(); }
        void setEditorPreviewGain (float gainLinear, float pan) noexcept
        {
            editorPreviewGain.store (gainLinear);
            editorPreviewPan.store (juce::jlimit (-1.0f, 1.0f, pan));
        }
        /** Frecuencia y bloque del dispositivo (0 si no hay). */
        double getDeviceSampleRate() const noexcept { return deviceSampleRate.load(); }
        int getDeviceBlockSize() const noexcept     { return deviceBlockSize.load(); }

        /**
            Toma la cadena del editor para procesar fuera de línea (otro hilo): mientras exista,
            el hilo de audio no la usa y el dispositivo no la vuelve a preparar. Al soltarla se
            prepara otra vez para el dispositivo.
        */
        class EditorChainLease
        {
        public:
            explicit EditorChainLease (AudioEngine& e);
            ~EditorChainLease();
            fx::EffectChain& chain() noexcept { return engine.editorChain; }
        private:
            AudioEngine& engine;
            const juce::ScopedLock lock;
            JUCE_DECLARE_NON_COPYABLE (EditorChainLease)
        };
        /** Notas de las herramientas de composición (acordes, escalas, progresiones). */
        SequencePlayer&              getSequencePlayer() noexcept { return sequencePlayer; }
        /** Mesa de DJ (dos platos, mezclador y grabación de la sesión). */
        dj::DjEngine&                getDj() noexcept { return djEngine; }

        /** Cola de MIDI hacia el instrumento (dispositivos MIDI y teclado en pantalla). */
        midi::MidiEventQueue& getMidiQueue() noexcept { return midiQueue; }
        /** Salidas MIDI: las pistas con equipo de fuera y el reloj. */
        midi::MidiOutputs& getMidiOutputs() noexcept { return midiOutputs; }
        /** Ableton Link. */
        sync::LinkSession& getLink() noexcept { return link; }

        /** Pico de entrada desde la última llamada (0..1). Hilo de interfaz. */
        float consumeInputPeak() noexcept { return inputPeak.exchange (0.0f); }

        /** Máximo de canales de entrada que se miden por separado. */
        static constexpr int maxMeteredInputs = 32;

        /** Pico de un canal de entrada activo desde la última llamada (índice entre los canales activos). */
        float consumeChannelPeak (int activeChannelIndex) noexcept;

        /** Bloques en los que la salida pasó de 0 dBFS y se recortó (desde la última lectura). */
        int consumeOutputClips() noexcept { return outputClips.exchange (0); }

        /** Lo que suena en el ordenador, sin este programa (fuente «Audio del ordenador» de las pistas). */
        SystemAudio& getSystemAudio() noexcept { return systemAudio; }
        /** Lo captura solo mientras alguna pista armada lo necesita. Hilo de interfaz, a menudo. */
        void updateSystemAudio();

        /** Número de canales de entrada activos en el dispositivo actual. */
        int getNumActiveInputs() const noexcept { return activeInputs.load(); }

        /**
            Canal de entrada que analiza el afinador (índice entre los canales activos).
            -1 = la mezcla de todos los canales activos.
        */
        void setAnalysisInput (int activeChannelIndex) noexcept { analysisInput.store (activeChannelIndex); }
        int  getAnalysisInput() const noexcept                  { return analysisInput.load(); }

    private:
        void audioDeviceIOCallbackWithContext (const float* const* inputChannelData,
                                               int numInputChannels,
                                               float* const* outputChannelData,
                                               int numOutputChannels,
                                               int numSamples,
                                               const juce::AudioIODeviceCallbackContext& context) override;
        void audioDeviceAboutToStart (juce::AudioIODevice* device) override;
        void audioDeviceStopped() override;
        void audioDeviceError (const juce::String& errorMessage) override;

        void processInput (const float* const* inputs, int numInputs, int numSamples) noexcept;

        juce::AudioDeviceManager deviceManager;
        dsp::MetronomeEngine     metronome;
        dsp::LatencyProbe        latencyProbe;
        InputTap                 inputTap;

        instruments::LayerRack instrumentLayers;
        midi::MidiEventQueue midiQueue { 4096 };
        juce::MidiBuffer midiBlock;       // reservado en el constructor
        juce::MidiBuffer midiChunk;       // lo de midiBlock que cae en un trozo
        std::vector<std::uint16_t> midiSources, chunkSources;    // de qué dispositivo es cada mensaje, en el mismo orden
        midi::BlockClock blockClock;
        midi::MidiOutputs midiOutputs;    // antes que el estudio, que lo usa
        sync::LinkSession link;
        std::atomic<int> outputDelay { 0 };

        studio::StudioEngine studio;
        drums::DrumEngine drumMachine;
        juce::AudioBuffer<float> instrumentScratch { 2, studio::StudioEngine::maxChunk };
        juce::AudioBuffer<float> drumScratch { 2, studio::StudioEngine::maxChunk };
        score::ScorePlayer scorePlayer;
        juce::AudioBuffer<float> scoreScratch { 2, studio::StudioEngine::maxChunk };
        practice::PracticePlayer practicePlayer;
        practice::PracticePlayer analysisPlayer;
        practice::PracticePlayer previewPlayer;
        practice::ABPlayer masteringPlayer;
        practice::ABPlayer studioMasteringPlayer;
        practice::PracticePlayer editorPlayer;
        fx::EffectChain editorChain;
        std::atomic<bool> editorPreview { false }, editorChainOffline { false }, editorChainBusy { false };
        std::atomic<float> editorPreviewGain { 1.0f }, editorPreviewPan { 0.0f };
        juce::CriticalSection editorChainLock;     // preparar la cadena del editor frente al proceso fuera de línea
        std::atomic<double> deviceSampleRate { 0.0 };
        std::atomic<int> deviceBlockSize { 0 };
        SequencePlayer sequencePlayer;
        dj::DjEngine djEngine;

        std::vector<float>  monoScratch;  // reservado en el constructor
        std::atomic<float>  inputPeak { 0.0f };
        std::array<std::atomic<float>, maxMeteredInputs> channelPeaks {};
        std::atomic<int>    activeInputs { 0 };
        std::atomic<int>    outputClips { 0 };
        std::atomic<int>    analysisInput { -1 };

        SystemAudio systemAudio;
        juce::AudioBuffer<float> systemScratch { 2, studio::StudioEngine::maxChunk };

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioEngine)
    };
}
