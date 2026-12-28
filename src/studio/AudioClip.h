#pragma once

#include "studio/MidiSequence.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <cstdint>
#include <memory>
#include <vector>

namespace amt::studio
{
    /**
        Toma en memoria, inmutable una vez creada: audio a la frecuencia del dispositivo o,
        en las pistas MIDI, notas (en segundos) y su largo en muestras.
    */
    struct ClipData
    {
        int id = 0;
        juce::File file;
        juce::AudioBuffer<float> audio;     // 1 o 2 canales (vacío en las tomas MIDI)
        double sampleRate = 0.0;
        std::shared_ptr<const MidiSequence> midi;   // solo las tomas MIDI
        std::int64_t midiLength = 0;
        // Estirada para seguir al tempo: la toma original y cuánto dura respecto a ella (se vuelve a partir de ahí)
        juce::File stretchSource;
        double stretchRatio = 1.0;

        static constexpr int samplesPerPeak = 256;
        std::vector<float> peakMin, peakMax;   // resumen para dibujar la forma de onda (mezcla mono)

        bool isMidi() const noexcept { return midi != nullptr; }
        std::int64_t length() const noexcept { return midi != nullptr ? midiLength : audio.getNumSamples(); }
    };

    /** Toma MIDI en memoria (sin archivo todavía) a partir de unas notas. */
    std::shared_ptr<ClipData> makeMidiClip (MidiSequence sequence, double sampleRate);
    /** Lee una toma MIDI de un archivo .mid. */
    std::shared_ptr<ClipData> loadMidiClip (const juce::File& file, double sampleRate, juce::String& error);
    /** Escribe las notas como .mid (con los tempos y compases del proyecto desde 'originSeconds', donde empieza la toma). */
    juce::String writeMidiClip (const juce::File& file, const MidiSequence& sequence, const TempoMap& tempoMap, double originSeconds, int channel);

    /** Límite de duración de una toma en memoria (minutos). */
    constexpr double maxClipMinutes = 30.0;

    /**
        Lee un archivo de audio, lo pasa a la frecuencia indicada y calcula su
        resumen. Bloquea: llamar fuera del hilo de audio.
        @param skipSamples  muestras a descartar al principio (a la frecuencia del archivo).
    */
    std::shared_ptr<ClipData> loadClip (juce::AudioFormatManager& formats, const juce::File& file,
                                        double targetSampleRate, std::int64_t skipSamples, juce::String& error);

    /** Cambia la frecuencia de muestreo (sinc con ventana). */
    juce::AudioBuffer<float> resample (const juce::AudioBuffer<float>& input, double fromRate, double toRate);

    void computePeaks (ClipData& clip);

    /** Escribe un WAV de 24 bits. Devuelve un mensaje de error o vacío. */
    juce::String writeWav (const juce::File& file, const juce::AudioBuffer<float>& audio, double sampleRate, bool floatingPoint = false);

    /** Crea un escritor WAV de 24 bits (nullptr si falla). */
    /** WAV de 24 bits o, con 'floatingPoint', de 32 bits en coma flotante (no recorta nunca en el archivo). */
    std::unique_ptr<juce::AudioFormatWriter> createWavWriter (const juce::File& file, double sampleRate, int channels,
                                                              bool floatingPoint = false);

    /** WAV para exportar: 16 o 24 bits enteros, o 32 bits en coma flotante (nullptr si falla). */
    std::unique_ptr<juce::AudioFormatWriter> createExportWavWriter (const juce::File& file, double sampleRate, int channels, int bits);
}
