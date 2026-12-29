#pragma once

#include <memory>
#include <string>
#include <vector>

namespace amt::dsp::fx
{
    /** Respuesta al impulso: un canal o dos. */
    struct Impulse
    {
        std::vector<std::vector<float>> channels;
        double sampleRate = 48000.0;
        bool isValid() const noexcept { return ! channels.empty() && ! channels.front().empty() && sampleRate > 0.0; }
        double seconds() const noexcept { return isValid() ? static_cast<double> (channels.front().size()) / sampleRate : 0.0; }
    };

    /** Lo más largo que se usa de una respuesta. */
    constexpr double maxImpulseSeconds = 12.0;

    /**
        Espacios propios, calculados (no son grabaciones de sitios reales ni de aparatos de ninguna marca): ruido que se
        apaga a distinto ritmo en cada octava y primeras reflexiones; el muelle, con ecos que se dispersan.
        Siempre salen iguales.
    */
    std::vector<const char*> spaceNames();
    Impulse makeSpace (int index, double sampleRate);

    /** Pantallas propias, calculadas: resonancia de la caja, presencia y caída del altavoz, y reflexiones del cono y la caja. */
    std::vector<const char*> cabinetNames();
    Impulse makeCabinet (int index, double sampleRate);

    struct ImpulseShape
    {
        double size = 1.0;          // estira la respuesta: 2 = el doble de larga y más oscura
        double length = 1.0;        // 0..1: cuánto se deja sonar
        double maxSeconds = maxImpulseSeconds;
    };
    /**
        La deja lista para usar: quita el silencio del principio (sería retardo), la pasa a la frecuencia de la canción,
        la estira o acorta y la nivela para que el efecto suene más o menos como la entrada.
    */
    Impulse shapeImpulse (const Impulse& source, double sampleRate, const ImpulseShape& shape);
}
