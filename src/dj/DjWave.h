#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <cstdint>
#include <vector>

namespace amt::dj
{
    /**
        Forma de onda en tres bandas (graves, medios y agudos), a 150 columnas por segundo: con ella se dibujan las ondas
        de colores de la mesa. Cada valor va de 0 a 255, con la misma escala para las tres bandas y para toda la canción.
    */
    struct BandWave
    {
        static constexpr double columnsPerSecond = 150.0;
        std::vector<std::array<std::uint8_t, 3>> columns;
        double seconds = 0.0;

        /** Máximos de las bandas entre dos segundos. */
        std::array<std::uint8_t, 3> between (double from, double to) const noexcept;
    };

    /** Bloquea unas décimas de segundo: hilo de trabajo. */
    BandWave computeBandWave (const juce::AudioBuffer<float>& audio, double sampleRate);

    /** Onda en miniatura para la lista de canciones: 'size' columnas en texto (altura y banda que manda). */
    juce::String miniWave (const BandWave& wave, int size = 96);
    /** Altura (0..1) y banda (0 graves, 1 medios, 2 agudos) de una columna de la miniatura. */
    std::pair<float, int> miniWaveColumn (const juce::String& mini, int column) noexcept;
}
