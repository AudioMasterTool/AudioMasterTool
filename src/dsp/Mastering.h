#pragma once

#include <array>
#include <cstddef>
#include <limits>
#include <functional>
#include <string>
#include <vector>

namespace amt::dsp::mastering
{
    /**
        Masterización fuera de tiempo real (C++ puro, con tests). Cadena, en este orden:

        1. Limpieza: paso alto Butterworth de 4.º orden (subgraves y continua).
        2. Igualar a una referencia: curva por tercios de octava (diferencia de espectros
           medios sin el nivel, suavizada y limitada a ±6 dB) aplicada con un FIR de fase
           lineal de 4097 coeficientes.
        3. Tono: estantería de graves (90 Hz), medios-graves (300 Hz), presencia (3 kHz) y aire
           (estantería de 12 kHz).
        4. Multibanda: tres bandas con cruces Linkwitz-Riley de 4.º orden (150 Hz y 3 kHz, suma
           plana) y un compresor de rodilla suave por banda, enlazado en estéreo; el umbral sale
           de la propia canción (percentil 95 de su nivel), así que solo se toca lo que sobresale.
        5. Pegamento: compresor de bus lento (ataque 30 ms) con umbral en el percentil 90.
        6. Calidez: saturación tipo cinta (tanh) con sobremuestreo x4, mezclada en paralelo.
        7. Estéreo (medio/lados): anchura y graves en mono (paso alto de 4.º orden en los lados).
        8. Recorte (opcional): lo que pasa del límite se redondea con sobremuestreo x4.
        9. Volumen final: ganancia para llegar a la sonoridad pedida (EBU R128, en varias
           pasadas porque el limitador la reduce) y limitador de pico real con anticipación de
           1,5 ms, detección x4 entre muestras y desvanecimiento que depende del programa. Se
           comprueba el pico real del resultado y, si hiciera falta, se repite con un techo más
           bajo.
    */
    /** Banda de ecualización del modo avanzado. */
    struct EqBand
    {
        enum class Type { peak, lowShelf, highShelf };
        bool enabled = false;
        Type type = Type::peak;
        double frequency = 1000.0;     // Hz
        double gainDb = 0.0;           // ±12
        double q = 0.7;                // 0,1..10
    };

    /** Compresor (por banda o de bus) del modo avanzado. Umbral NaN = automático (percentil de la canción). */
    struct CompressorSettings
    {
        bool enabled = false;
        double thresholdDb = std::numeric_limits<double>::quiet_NaN();   // dBFS (nivel RMS del detector)
        double ratio = 2.0;            // 1..20
        double attackMs = 10.0;        // 0,1..300
        double releaseMs = 150.0;      // 5..3000
        double makeupDb = 0.0;         // ±12
        double kneeDb = 6.0;           // 0..24
        // Umbral automático: tantos dB por debajo de este percentil del nivel de la canción
        double autoPercentile = 0.95;
        double autoOffsetDb = 3.0;
    };

    /**
        Todos los parámetros de la cadena. En el modo sencillo se calculan a partir de los mandos
        (y los umbrales automáticos a partir de la canción); en el avanzado se usan tal cual.
    */
    struct Advanced
    {
        bool enabled = false;
        double highPassHz = 30.0;      // 0 = no
        int highPassOrder = 4;         // 2 o 4 (12 o 24 dB/oct)
        std::array<EqBand, 4> eq {};
        double crossoverLowHz = 150.0, crossoverHighHz = 3000.0;
        std::array<CompressorSettings, 3> bands {};      // graves, medios, agudos
        std::array<double, 3> bandWidth { 1.0, 1.0, 1.0 }; // anchura estéreo por banda (0..2)
        CompressorSettings glue {};
        double glueSidechainHz = 0.0;  // paso alto en la detección del bus (0 = no): que el bombo no lo bombee
        double saturationDriveDb = 0.0; // 0..18 (0 = sin saturación)
        double saturationMix = 0.0;     // 0..1
        double width = 1.0;
        double monoBassHz = 0.0;
        double lookaheadMs = 1.5;       // 0,5..10
        double releaseMs = 0.0;         // 0 = automático (40-250 ms según lo que trabaje)
        double clipDb = 0.0;            // recorte antes del limitador (como Settings::clipDb)
    };

    struct Settings
    {
        double highPassHz = 30.0;          // 0 = sin filtro
        double lowDb = 0.0;                // ±6
        double lowMidDb = 0.0;
        double presenceDb = 0.0;
        double airDb = 0.0;
        double matchAmount = 0.0;          // 0..1 (si hay curva de referencia)
        double multiband = 0.0;            // 0..1
        double glue = 0.0;                 // 0..1
        double warmth = 0.0;               // 0..1
        double width = 1.0;                // 0..2 (1 = igual)
        double monoBassHz = 0.0;           // 0 = no
        bool normalize = true;             // false: solo el limitador al techo
        double targetLufs = -14.0;
        double ceilingDbTp = -1.0;
        Advanced advanced;             // si advanced.enabled, manda sobre los mandos sencillos
        /**
            Recorte antes del limitador (dB, 0 = no): corta la punta de los golpes, hasta tanto como esto, con la curva
            redondeada y sobremuestreo x4. Un recorte dura unas muestras y no se oye donde el limitador bajaría
            toda la mezcla: así se llega a másteres fuertes sin bombeo.
        */
        double clipDb = 0.0;
        /** Lo más que puede bajar el limitador (dB, 0 = sin tope): si hiciera falta más, el máster se queda más flojo y avisa. */
        double maxReductionDb = 0.0;
    };

    /** Parámetros que corresponden a los mandos sencillos (umbrales automáticos = NaN). */
    Advanced advancedFromSimple (const Settings& settings);

    struct Preset
    {
        const char* name;
        const char* description;
        Settings settings;
    };
    const std::vector<Preset>& presets();

    struct LoudnessTarget { const char* name; double lufs; };
    const std::vector<LoudnessTarget>& loudnessTargets();

    struct Report
    {
        double inLufs = -100.0, inTruePeak = -100.0, inRange = 0.0;
        double outLufs = -100.0, outTruePeak = -100.0, outRange = 0.0;
        double gainDb = 0.0;               // ganancia antes del limitador
        double limiterMaxDb = 0.0;         // reducción máxima del limitador (positiva)
        double limiterAverageDb = 0.0;     // media mientras actúa
        double glueMaxDb = 0.0;
        double clipMaxDb = 0.0;            // lo que ha quitado el recorte en el golpe más fuerte
        double clippedPercent = 0.0;       // tiempo que pasa recortando
        bool reductionCapped = false;      // no ha llegado a la sonoridad pedida por no pasar de maxReductionDb
        std::array<double, 3> bandMaxDb {};   // reducción máxima de cada banda del multibanda
        Advanced effective;                   // lo que se ha usado de verdad (con los umbrales automáticos ya calculados)
        std::vector<std::string> warnings;
    };

    /** Espectro medio por tercios de octava (31 bandas, de 20 Hz a 20 kHz), en dB. */
    using Spectrum = std::vector<double>;
    constexpr int numBands = 31;
    double bandCentre (int band) noexcept;

    Spectrum averageSpectrum (const float* const* channels, int numChannels, std::size_t length, double sampleRate);

    /** Corrección (dB por banda) para acercar 'source' a 'reference' sin cambiar el nivel. */
    std::vector<double> matchCurve (const Spectrum& source, const Spectrum& reference);

    /**
        Masteriza. 'out' recibe tantos canales como la entrada (mono se trata como mono).
        'matchDb' (opcional) es la curva de matchCurve, escalada por settings.matchAmount.
        'progress' recibe 0..1 y devuelve false para cancelar (entonces devuelve false).
    */
    bool process (const float* const* input, int numChannels, std::size_t length, double sampleRate,
                  const Settings& settings, const std::vector<double>* matchDb,
                  std::vector<std::vector<float>>& out, Report* report,
                  const std::function<bool (double)>& progress = {});

    /** Ruido de tramado triangular (TPDF) de ±1 LSB para pasar a 'bits' bits. */
    void addDither (std::vector<std::vector<float>>& audio, int bits, unsigned seed = 1);

    /** Sonoridad integrada, pico real y LRA de un audio (para informes y comparaciones). */
    void measure (const float* const* channels, int numChannels, std::size_t length, double sampleRate,
                  double& lufs, double& truePeak, double& range);
}
