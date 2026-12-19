#pragma once

#include <cstddef>
#include <functional>
#include <vector>

namespace amt::dsp::edit
{
    /**
        Operaciones del editor de audio sobre canales en memoria (C++ puro, con tests).
        Los tramos son [from, to) en muestras; se recortan al largo del audio.
    */
    using Channels = std::vector<std::vector<float>>;

    std::size_t length (const Channels& a) noexcept;

    /** Copia del tramo. */
    Channels copyRange (const Channels& a, std::size_t from, std::size_t to);
    /** Quita el tramo (lo de después se adelanta). */
    void eraseRange (Channels& a, std::size_t from, std::size_t to);
    /** Inserta 'clip' en 'at' (si tiene otro número de canales se adapta: mono se duplica, estéreo se mezcla). */
    void insert (Channels& a, std::size_t at, const Channels& clip);
    /** Deja solo el tramo. */
    void cropTo (Channels& a, std::size_t from, std::size_t to);
    /** Silencio en el tramo. */
    void silence (Channels& a, std::size_t from, std::size_t to);
    /** Inserta 'count' muestras de silencio en 'at'. */
    void insertSilence (Channels& a, std::size_t at, std::size_t count);

    enum class FadeCurve { linear, equalPower, logarithmic };
    /** Fundido de entrada (sube de 0 a 1) o de salida en el tramo. */
    void fade (Channels& a, std::size_t from, std::size_t to, bool fadeIn, FadeCurve curve = FadeCurve::equalPower);
    void gain (Channels& a, std::size_t from, std::size_t to, double db);
    /** Pico (dBFS) del tramo; -100 si es silencio. */
    double peakDb (const Channels& a, std::size_t from, std::size_t to);
    /** Lleva el pico del tramo a 'targetDb'. Devuelve la ganancia aplicada (dB). */
    double normalizePeak (Channels& a, std::size_t from, std::size_t to, double targetDb);
    void reverse (Channels& a, std::size_t from, std::size_t to);
    /** Quita la continua: resta la media y aplica un paso alto de 1.er orden a 5 Hz en las dos direcciones (sin desfase). */
    void removeDc (Channels& a, double sampleRate);
    /** Invierte la polaridad del tramo. */
    void invert (Channels& a, std::size_t from, std::size_t to);
    /** Estéreo a mono (media) o mono a estéreo (copia). */
    void setChannelCount (Channels& a, int channels);
    /** Quita el silencio del principio y del final (por debajo de 'thresholdDb'), dejando 'keep' muestras. */
    void trimSilence (Channels& a, double thresholdDb, std::size_t keep);

    // --- Sonoridad --------------------------------------------------------------------
    /** Sonoridad integrada (LUFS, EBU R128) y pico real (dBTP) del tramo. */
    void measureLoudness (const Channels& a, std::size_t from, std::size_t to, double sampleRate,
                          double& lufs, double& truePeak);
    /**
        Lleva la sonoridad integrada del tramo a 'targetLufs' con un limitador de pico real a
        'ceilingDbTp' (la cadena de masterizar sin filtros, tono ni compresión). Si el audio es
        silencio no hace nada. Devuelve false si se cancela (el audio queda como estaba).
    */
    bool normalizeLoudness (Channels& a, std::size_t from, std::size_t to, double sampleRate, double targetLufs,
                            double ceilingDbTp, const std::function<bool (double)>& progress = {});

    // --- Lotes ------------------------------------------------------------------------
    struct BatchSettings
    {
        enum class Normalize { none, peak, loudness };
        int channels = 0;                // 0 = como estén, 1 = mono, 2 = estéreo
        bool removeDc = false;
        bool trimSilence = false;
        double trimThresholdDb = -60.0;
        Normalize normalize = Normalize::none;
        double peakDb = -1.0;
        double targetLufs = -14.0;
        double ceilingDbTp = -1.0;
        double fadeInMs = 0.0, fadeOutMs = 0.0;
    };
    /** Aplica, en este orden: canales, continua, silencios, normalizar y fundidos. False si se cancela. */
    bool processBatch (Channels& a, double sampleRate, const BatchSettings& settings,
                       const std::function<bool (double)>& progress = {});

    // --- Reducción de ruido ---------------------------------------------------------
    /** Espectro medio del ruido (magnitud por bin) aprendido de un tramo con solo ruido. */
    struct NoiseProfile
    {
        int fftSize = 0;
        std::vector<float> magnitude;      // fftSize/2 + 1
        bool isValid() const noexcept { return fftSize > 0 && ! magnitude.empty(); }
    };
    NoiseProfile learnNoise (const Channels& a, std::size_t from, std::size_t to, int fftSize = 2048);

    struct DenoiseSettings
    {
        double reductionDb = 12.0;   // cuánto se baja el ruido como mucho (3..40)
        double sensitivity = 2.0;    // margen sobre el perfil (1..4): más, quita más (y más artefactos)
        double smoothing = 0.5;      // suavizado en el tiempo (0..0,95): menos "agua"
    };
    /**
        Sustracción espectral con ganancia de Wiener: STFT con ventana de Hann y solape del
        75 %, ganancia por bin max(suelo, 1 - s·ruido²/señal²) suavizada en el tiempo y entre
        bins vecinos. Afecta solo al tramo (con 960 muestras de transición en los bordes:
        20 ms a 48 kHz).
    */
    bool denoise (Channels& a, std::size_t from, std::size_t to, const NoiseProfile& profile,
                  const DenoiseSettings& settings, const std::function<bool (double)>& progress = {});
}
