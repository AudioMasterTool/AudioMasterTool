#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

namespace amt::transcription
{
    /**
        Transcripción de batería a golpes (C++ puro). Pensada para la pista de batería que
        saca el separador, aunque sirve con cualquier grabación de batería sola.

        1. Análisis (lento, una vez): espectrograma con tramas de 5 ms agrupado en bandas
           logarítmicas de 30 Hz a 16 kHz y factorización NMF semiadaptativa (Dittmar y
           Gärtner, 2014): cada trama se explica como suma de plantillas de bombo, caja,
           charles y plato (sacadas del kit sintetizado del programa y adaptadas poco a poco
           a la grabación) más dos componentes libres que se quedan con lo demás (toms,
           restos de otros instrumentos). Así, un bombo y una caja a la vez dan las dos
           activaciones, en vez de confundirse.
        2. Decodificación (rápida, se repite al mover la sensibilidad): picos de la subida de
           cada activación por encima de un umbral adaptativo (mediana local + margen
           relativo a la escala de esa activación en toda la grabación). Los golpes de
           charles se clasifican por lo que tarda en apagarse la energía de 6–16 kHz
           (charles cerrado o abierto); los del plato son platos.

        No distingue toms ni ride (un ride sale como plato o como charles abierto).
    */
    enum class DrumClass { kick, snare, hatClosed, hatOpen, crash };
    constexpr int numDrumClasses = 5;

    /** Nota General MIDI (canal 10) de cada clase: 36, 38, 42, 46, 49. */
    int drumClassNote (DrumClass c) noexcept;
    /** Nombre en español (UTF-8). */
    const char* drumClassName (DrumClass c) noexcept;

    enum DrumComponent { componentKick = 0, componentSnare = 1, componentHat = 2, componentCymbal = 3, numDrumComponents = 4 };

    struct DrumActivations
    {
        double framesPerSecond = 0.0;
        int frames = 0;
        std::array<std::vector<float>, numDrumComponents> level;    // activación (raíz) de cada componente
        std::array<std::vector<float>, numDrumComponents> odf;      // subida de cada activación (≥ 0)
        std::array<std::vector<float>, numDrumComponents> median;   // mediana local de la subida (±100 ms)
        std::array<float, numDrumComponents> scale {};              // escala robusta de cada subida
        std::vector<float> hatEnergy;                               // energía de 6–16 kHz en dB (para el apagado)
        std::vector<float> lowEnergy;                               // energía de 30–150 Hz en dB (el bombo tiene que subirla)
        std::vector<float> noiseEnergy;                             // energía de 1–6 kHz en dB
        std::vector<float> totalEnergy;                             // energía total en dB (para no inventar golpes en silencio)
    };

    /**
        Analiza audio mono. keepGoing (0..1) puede devolver false para cancelar (entonces
        el resultado queda vacío).
    */
    DrumActivations analyseDrums (const float* mono, std::size_t length, double sampleRate,
                                  const std::function<bool (double)>& keepGoing = {});

    struct DrumDecodeOptions
    {
        double sensitivity = 0.5;        // 0..1: más alto = más golpes (también más falsos)
        double minGapMs = 45.0;          // separación mínima entre dos golpes de la misma clase
        bool openHats = true;            // si no, todos los agudos cortos y largos son charles cerrado
        bool cymbals = true;             // si no, los platos se cuentan como charles abierto
    };

    struct DrumHit
    {
        double time = 0.0;               // segundos
        DrumClass type = DrumClass::kick;
        float velocity = 0.8f;           // 0..1
    };

    /** Golpes ordenados por tiempo. */
    std::vector<DrumHit> decodeDrums (const DrumActivations& acts, const DrumDecodeOptions& options);

    /** Cuántos golpes hay de cada clase. */
    std::array<int, numDrumClasses> countDrumHits (const std::vector<DrumHit>& hits) noexcept;
}
