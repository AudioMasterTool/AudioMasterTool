#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_core/juce_core.h>

#include <algorithm>
#include <array>
#include <functional>
#include <memory>
#include <vector>

namespace amt::separation
{
    /**
        Separación de pistas con HT-Demucs (Meta, MIT) exportado a ONNX, ejecutado con
        ONNX Runtime (Microsoft, MIT). En Windows se intenta usar la tarjeta gráfica con
        DirectML y, si no se puede, el procesador.

        ONNX Runtime se carga al usarlo (onnxruntime.dll junto al programa): si falta,
        el resto del programa funciona igual.
    */
    constexpr int modelSampleRate = 44100;
    constexpr int segmentSamples = 343980;          // 7,8 s, lo que espera el modelo
    constexpr int numStems = 4;                     // modelos de 4 pistas
    constexpr int maxStems = 6;                     // htdemucs_6s: además guitarra y piano
    enum Stem { drums = 0, bass = 1, other = 2, vocals = 3, guitar = 4, piano = 5 };
    /** Nombre de la pista; con 6 pistas «otros» ya no lleva guitarras ni teclados. */
    const char* stemName (int stem, int totalStems = numStems) noexcept;   // en español, UTF-8
    const char* stemFileName (int stem) noexcept;   // sin tildes ni espacios

    /** Ventanas de procesado (con solape de un cuarto) para una canción de 'length' muestras. */
    struct Chunk { std::int64_t start; int length; };
    std::vector<Chunk> planChunks (std::int64_t length);
    /** Peso de cada muestra del trozo (rampa lineal en los solapes). */
    float chunkWeight (int index, int length, int overlap, bool first, bool last) noexcept;

    /** Información de ONNX Runtime (versión) o el motivo por el que no está. */
    juce::String runtimeStatus (bool& available);

    struct Options
    {
        bool useGpu = true;
        int threads = 0;        // 0 = automático
    };

    class StemSeparator
    {
    public:
        StemSeparator();
        ~StemSeparator();

        /**
            Carga el modelo (puede tardar). Devuelve el error o vacío. Con varios archivos es un
            conjunto de especialistas (htdemucs_ft): el archivo k da la pista k. 'stems' es el
            número de pistas que devuelve cada archivo (4 o 6).
        */
        juce::String load (const std::vector<juce::File>& models, int stems, const Options& options);
        juce::String load (const juce::File& model, const Options& options) { return load (std::vector<juce::File> { model }, numStems, options); }
        bool isLoaded() const noexcept;
        /** Pistas que da el modelo cargado (4 o 6). */
        int getNumStems() const noexcept { return loadedStems; }
        bool isUsingGpu() const noexcept { return usingGpu; }
        /** Se pidió la tarjeta gráfica pero falló (al cargar o a mitad) y se usa el procesador. */
        bool fellBackToCpu() const noexcept { return fellBack; }

        /** Una pista por elemento (4 o 6, en el orden de Stem). */
        using Stems = std::vector<juce::AudioBuffer<float>>;

        /**
            Separa una mezcla estéreo a 44,1 kHz. keepGoing recibe el progreso (0..1) y
            devuelve false para cancelar. Bloquea: hilo de trabajo.
        */
        juce::String separate (const juce::AudioBuffer<float>& mix, Stems& out,
                               const std::function<bool (double)>& keepGoing);

        /**
            Pasadas por canción (1 = normal). Con más, cada pasada empieza la canción un poco
            desplazada (hasta 0,5 s) y se promedian los resultados: el "shift trick" de Demucs.
            Tarda tantas veces más como pasadas.
        */
        void setPasses (int passes) noexcept { numPasses = std::max (1, std::min (passes, 10)); }
        int getPasses() const noexcept { return numPasses; }
        static constexpr int highQualityPasses = 3;

       #if AMT_TESTING
        /** Solo en las pruebas: las próximas 'count' ejecuciones del modelo fallan y se puede fingir la tarjeta. */
        void failNextRunsForTesting (int count, bool pretendGpu);
       #endif

    private:
        struct Impl;
        std::unique_ptr<Impl> impl;
        juce::String separateOnce (const juce::AudioBuffer<float>& mix, Stems& out,
                                   const std::function<bool (double)>& keepGoing);

        bool usingGpu = false;
        bool fellBack = false;
        int numPasses = 1;
        int loadedStems = numStems;
    };

    /** Cambia la frecuencia de muestreo (sinc con ventana) de un búfer estéreo. */
    juce::AudioBuffer<float> resample (const juce::AudioBuffer<float>& in, double fromRate, double toRate);
}
