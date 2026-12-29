#pragma once

#include <juce_audio_formats/juce_audio_formats.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

namespace amt::studio
{
    /**
        El audio de una toma larga, leído del disco por bloques en vez de estar entero en memoria.

        - Hilo de audio: loaded(), que solo mira si el bloque está; nunca lee ni espera.
        - Hilo de disco (DiskStreamer): load() y unload(), que ponen y quitan los bloques.
        - Al exportar: wait(), que lee el bloque si hace falta. Tiene su propia reserva pequeña, para que una
          exportación (mucho más rápida que la reproducción) no llene la memoria.

        El archivo se abre la primera vez que hace falta y se cierra con setActive (false): en Windows, un archivo
        abierto no se puede borrar ni renombrar.
    */
    class ClipStream
    {
    public:
        static constexpr int blockFrames = 32768;
        using Block = juce::AudioBuffer<float>;

        /** Solo WAV y AIFF (se puede saltar a cualquier punto sin decodificar lo anterior). nullptr si no se puede. */
        static std::shared_ptr<ClipStream> open (const juce::File& file);
        ~ClipStream();

        juce::File getFile() const;
        /** El mismo archivo, copiado a otro sitio (guardar el proyecto en otra carpeta). */
        void relocate (const juce::File& copy);
        std::int64_t length() const noexcept       { return frames; }
        int numChannels() const noexcept           { return channels; }
        double getSampleRate() const noexcept      { return rate; }
        std::int64_t numBlocks() const noexcept    { return static_cast<std::int64_t> (slots.size()); }

        // --- Hilo de audio
        const Block* loaded (std::int64_t block) const noexcept { return slots[static_cast<size_t> (block)].load (std::memory_order_seq_cst); }
        bool isLoaded (std::int64_t block) const noexcept       { return loaded (block) != nullptr; }

        // --- Hilo de disco
        /** Lee el bloque (nada si la toma no está en uso). */
        void load (std::int64_t block);
        /** Quita el bloque. Quien llama lo libera cuando el hilo de audio ya no pueda estar usándolo. */
        std::unique_ptr<Block> unload (std::int64_t block);
        const std::vector<std::int64_t>& loadedBlocks() const noexcept { return present; }
        /** Última vez que hizo falta un bloque (la escribe y la lee solo el hilo de disco). */
        using Time = std::chrono::steady_clock::time_point;
        Time& lastWanted (std::int64_t block) noexcept { return wanted[static_cast<size_t> (block)]; }

        // --- Cualquier hilo que pueda esperar
        /** El bloque, leyéndolo si hace falta. En silencio si el archivo no se puede leer (y hasFailed()). */
        std::shared_ptr<const Block> wait (std::int64_t block);
        /** Suelta lo que haya guardado wait(). */
        void trim();
        /** Lee un trozo cualquiera, abriendo y cerrando el archivo. false si no se puede. */
        bool read (Block& destination, std::int64_t from, int count) const;
        /** La toma suena en la canción o no. Al volver de 'false', el archivo está cerrado. */
        void setActive (bool shouldBeActive);

        bool hasFailed() const noexcept { return failed.load(); }
        /** true si ha fallado desde la última vez que se preguntó. */
        bool takeFailure() noexcept     { return failed.exchange (false); }

    private:
        ClipStream (const juce::File& f, std::unique_ptr<juce::AudioFormatReader> r);
        std::unique_ptr<juce::AudioFormatReader> openAgain (const juce::File& from) const;
        std::unique_ptr<Block> readBlock (std::int64_t block);          // con el cerrojo puesto

        const std::int64_t frames;
        const int channels;
        const double rate;
        std::vector<std::atomic<Block*>> slots;
        std::vector<std::int64_t> present;                              // hilo de disco
        std::vector<Time> wanted;                                       // hilo de disco

        mutable std::mutex lock;                                        // archivo, lector, 'active' y reserva de wait()
        juce::File file;
        bool active = false;
        std::unique_ptr<juce::AudioFormatReader> reader;
        struct Kept { std::int64_t index; std::shared_ptr<const Block> block; };
        std::vector<Kept> kept;                                         // el usado hace menos, al final
        static constexpr size_t maxKept = 4;
        std::atomic<bool> failed { false };

        JUCE_DECLARE_NON_COPYABLE (ClipStream)
    };
}
