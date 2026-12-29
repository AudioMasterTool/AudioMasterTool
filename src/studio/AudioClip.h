#pragma once

#include "studio/ClipStream.h"
#include "studio/MidiSequence.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

namespace amt::studio
{
    /**
        Una toma, inmutable una vez creada: audio a la frecuencia del dispositivo (en memoria o, si es larga,
        leído del disco según hace falta) o, en las pistas MIDI, notas (en segundos) y su largo en muestras.
    */
    struct ClipData
    {
        int id = 0;
        juce::File file;
        std::shared_ptr<const juce::AudioBuffer<float>> memory;   // 1 o 2 canales (nullptr: MIDI o desde el disco)
        std::shared_ptr<ClipStream> stream;                       // desde el disco
        double sampleRate = 0.0;
        std::shared_ptr<const MidiSequence> midi;   // solo las tomas MIDI
        std::int64_t midiLength = 0;
        // Estirada para seguir al tempo: la toma original y cuánto dura respecto a ella (se vuelve a partir de ahí)
        juce::File stretchSource;
        double stretchRatio = 1.0;

        static constexpr int samplesPerPeak = 256;
        std::vector<float> peakMin, peakMax;   // resumen para dibujar la forma de onda (mezcla mono)

        bool isMidi() const noexcept { return midi != nullptr; }
        std::int64_t length() const noexcept
        {
            return midi != nullptr ? midiLength : stream != nullptr ? stream->length() : memory != nullptr ? memory->getNumSamples() : 0;
        }
        int numChannels() const noexcept { return stream != nullptr ? stream->numChannels() : memory != nullptr ? memory->getNumChannels() : 0; }

        void setAudio (juce::AudioBuffer<float> audio) { memory = std::make_shared<const juce::AudioBuffer<float>> (std::move (audio)); }
        /**
            Todo el audio. Si está en el disco, lo lee entero cada vez: no llamar desde el hilo de audio y guardarlo
            mientras se use. nullptr si el archivo ya no se puede leer.
        */
        std::shared_ptr<const juce::AudioBuffer<float>> samples() const;
        /** Un trozo del audio (los mismos canales). false si se sale de la toma o el archivo no se puede leer. */
        bool read (juce::AudioBuffer<float>& destination, std::int64_t from, int count) const;
        /** Con el audio ya escrito en 'file': si es largo, se deja de tener en memoria. */
        void moveToDisk();
    };

    /** Toma MIDI en memoria (sin archivo todavía) a partir de unas notas. */
    std::shared_ptr<ClipData> makeMidiClip (MidiSequence sequence, double sampleRate);
    /** Lee una toma MIDI de un archivo .mid. */
    std::shared_ptr<ClipData> loadMidiClip (const juce::File& file, double sampleRate, juce::String& error);
    /** Escribe las notas como .mid (con los tempos y compases del proyecto desde 'originSeconds', donde empieza la toma). */
    juce::String writeMidiClip (const juce::File& file, const MidiSequence& sequence, const TempoMap& tempoMap, double originSeconds, int channel);

    /** Límite de duración de una toma (minutos). */
    constexpr double maxClipMinutes = 120.0;
    /** Desde esta duración, las tomas se leen del disco (las cortas ocupan menos en memoria que su reserva de lectura). */
    constexpr double minStreamSeconds = 30.0;

    /**
        Lee un archivo de audio, lo pasa a la frecuencia indicada y calcula su
        resumen. Bloquea: llamar fuera del hilo de audio.
        @param skipSamples  muestras a descartar al principio (a la frecuencia del archivo).
    */
    std::shared_ptr<ClipData> loadClip (juce::AudioFormatManager& formats, const juce::File& file,
                                        double targetSampleRate, std::int64_t skipSamples, juce::String& error);

    /**
        Como loadClip, pero una toma larga se queda en el disco. Si el archivo está a otra frecuencia o comprimido, se
        prepara una copia en ClipCache. Con 'fromDisk' a false, siempre en memoria.
    */
    std::shared_ptr<ClipData> openClip (juce::AudioFormatManager& formats, const juce::File& file, double targetSampleRate,
                                        bool fromDisk, juce::String& error);

    /**
        Pasa un archivo de audio a WAV con otra frecuencia sin cargarlo entero (los dos primeros canales). El destino
        aparece completo o no aparece. 'keepGoing' recibe lo hecho (0 a 1); false lo cancela.
    */
    juce::String convertToWav (juce::AudioFormatManager& formats, const juce::File& file, const juce::File& destination,
                               double targetSampleRate, bool floatingPoint, const std::function<bool (double)>& keepGoing = {});

    /** Cambia la frecuencia de muestreo (sinc con ventana). */
    juce::AudioBuffer<float> resample (const juce::AudioBuffer<float>& input, double fromRate, double toRate);

    /** Resumen para dibujar. false si el archivo no se pudo leer. */
    bool computePeaks (ClipData& clip);

    /** Escribe un WAV de 24 bits. Devuelve un mensaje de error o vacío. */
    juce::String writeWav (const juce::File& file, const juce::AudioBuffer<float>& audio, double sampleRate, bool floatingPoint = false);

    /** Crea un escritor WAV de 24 bits (nullptr si falla). */
    /** WAV de 24 bits o, con 'floatingPoint', de 32 bits en coma flotante (no recorta nunca en el archivo). */
    std::unique_ptr<juce::AudioFormatWriter> createWavWriter (const juce::File& file, double sampleRate, int channels,
                                                              bool floatingPoint = false);

    /** WAV para exportar: 16 o 24 bits enteros, o 32 bits en coma flotante (nullptr si falla). */
    std::unique_ptr<juce::AudioFormatWriter> createExportWavWriter (const juce::File& file, double sampleRate, int channels, int bits);
}
