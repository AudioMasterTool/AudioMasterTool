#pragma once

#include <cmath>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace amt::studio
{
    /** Toma colocada en una pista. Las de id mayor son más recientes y tapan a las anteriores. */
    struct ClipPlacement
    {
        int clipId = 0;
        std::int64_t start = 0;         // muestra del proyecto donde empieza
        std::int64_t length = 0;        // muestras
        std::int64_t sourceOffset = 0;  // primera muestra de la toma que se usa (recortes y divisiones)
    };

    /** Trozo que suena de una toma. */
    struct Segment
    {
        int clipId = 0;
        std::int64_t start = 0;         // posición en el proyecto
        std::int64_t length = 0;
        std::int64_t sourceOffset = 0;  // desde qué muestra de la toma se lee
        int placement = -1;             // índice de la colocación (en el orden de la lista) a la que pertenece

        bool operator== (const Segment&) const = default;
    };

    /**
        Calcula qué trozo de cada toma suena cuando se solapan: la toma más
        reciente (la que aparece después en la lista) tapa a las anteriores,
        como al grabar encima en un magnetófono. Devuelve los trozos ordenados.
    */
    std::vector<Segment> resolveOverlaps (const std::vector<ClipPlacement>& clipsInRecordingOrder);

    /** Trozo que suena con los fundidos cruzados de los cortes entre tomas que se tapan. */
    struct FadedSegment : Segment
    {
        std::int64_t fadeIn = 0;        // fundido de potencia constante al empezar (muestras)
        std::int64_t fadeOut = 0;       // y al terminar
    };

    /**
        Fundidos cruzados automáticos donde una toma tapa a otra (grabar encima, comping): en
        lugar de cambiar de una a otra en seco (chasquido), la que queda debajo sigue sonando
        'fade' muestras más mientras se apaga y la de encima entra con un fundido. El cruce
        ocurre dentro de la toma de encima, que es la que se grabó para ese tramo. Si la toma de
        debajo no tiene audio para alargarse, o la de encima es muy corta, el cruce se acorta.
        Los cortes entre trozos que empiezan o terminan ahí de forma natural no se tocan.
        'segments' viene de resolveOverlaps (ordenado) con las mismas 'placements'.
    */
    std::vector<FadedSegment> crossfadeOverlaps (const std::vector<Segment>& segments,
                                                 const std::vector<ClipPlacement>& placements, std::int64_t fade);

    /** Ganancia de potencia constante de un trozo en la muestra 'index' (0..length-1). */
    float crossfadeGain (const FadedSegment& segment, std::int64_t index) noexcept;
    float crossfadeGain (std::int64_t length, std::int64_t fadeIn, std::int64_t fadeOut, std::int64_t index) noexcept;

    /** Ley de panorama de las pistas. */
    enum class PanLaw
    {
        balance = 0,              // balance: en el centro las dos salidas a tope (una fuente mono suena 3 dB más baja a un lado)
        constantPower = 1,        // potencia constante: -3 dB en el centro, el mismo volumen en cualquier posición
        constantPowerCentre = 2   // potencia constante sin bajar el centro (0 dB en el centro, +3 dB a un lado)
    };

    /** Ganancias izquierda/derecha de una pista con ese volumen (lineal) y panorama (-1..1). */
    std::pair<float, float> panGains (PanLaw law, float volume, float pan) noexcept;

    // ---------------------------------------------------------------------------------------
    // Edición de tomas (sin JUCE, con tests)
    // ---------------------------------------------------------------------------------------

    /** Una toma en una pista: qué parte del audio suena, dónde, con qué fundidos y ganancia. */
    struct PlacedClip
    {
        int clipId = 0;
        std::int64_t start = 0;         // posición en el proyecto
        std::int64_t offset = 0;        // primera muestra del audio de la toma que suena
        std::int64_t length = 0;        // muestras que suenan
        std::int64_t fadeIn = 0;        // muestras de fundido de entrada
        std::int64_t fadeOut = 0;       // muestras de fundido de salida
        float gainDb = 0.0f;            // ganancia de la toma (-24..+12 dB)
        int uid = 0;                    // identidad de la colocación mientras el proyecto está abierto (0: aún sin poner)
        int group = 0;                  // tomas que se seleccionan y se mueven juntas (0: ninguna)
        int fx = 0;                     // pedales propios de la toma (0: sin ellos)

        std::int64_t end() const noexcept { return start + length; }
        bool operator== (const PlacedClip&) const = default;
    };

    constexpr std::int64_t minClipLength = 64;
    constexpr float minClipGainDb = -24.0f, maxClipGainDb = 12.0f;

    /** Ajusta los fundidos para que quepan (juntos no pasan de la longitud). */
    PlacedClip clampFades (PlacedClip clip) noexcept;

    /** Divide en 'at' (posición del proyecto). false si queda un trozo de menos de minClipLength. */
    bool splitClip (const PlacedClip& clip, std::int64_t at, PlacedClip& left, PlacedClip& right) noexcept;

    /** Mueve el principio (recorte o recuperación de lo recortado), sin pasar del principio del audio. */
    PlacedClip trimStart (const PlacedClip& clip, std::int64_t newStart) noexcept;

    /** Mueve el final, sin pasar del final del audio (sourceLength). */
    PlacedClip trimEnd (const PlacedClip& clip, std::int64_t newEnd, std::int64_t sourceLength) noexcept;

    /** Ganancia (lineal) en una muestra de la toma, contando los fundidos (curvas de potencia constante). */
    float clipGainAt (const PlacedClip& clip, std::int64_t positionInClip) noexcept;

    /**
        "Usar esta toma aquí" (comping): pone encima de todo el trozo [from, to) de la toma 'index'.
        Si el tramo es la toma entera, la toma se sube; si no, se añade una copia recortada.
        Devuelve false si el tramo no cae dentro de la toma.
    */
    bool promoteRange (std::vector<PlacedClip>& clips, int index, std::int64_t from, std::int64_t to);

    /** Tomas que tienen audio en 'position', de la que suena (arriba) a la más tapada. */
    std::vector<int> clipsAt (const std::vector<PlacedClip>& clips, std::int64_t position);

    /** Colocaciones para resolveOverlaps. */
    std::vector<ClipPlacement> placementsOf (const std::vector<PlacedClip>& clips);

    struct BarBeat
    {
        std::int64_t bar = 1;   // 1 = primer compás (0 o negativo durante la cuenta previa)
        int beat = 1;           // 1..beatsPerBar
    };

    /** "m:ss.d" (con signo si es negativa). */
    std::string formatTime (std::int64_t samples, double sampleRate);

    /**
        Lo grabado llega con retraso (latencia de entrada + salida): la toma se
        coloca antes para que quede alineada con lo que se oía al grabar.
        Si quedaría antes del inicio del proyecto, se recorta el principio.
    */
    struct CompensatedTake
    {
        std::int64_t start = 0;
        std::int64_t skipSamples = 0;   // muestras a descartar al principio de la grabación
    };

    CompensatedTake compensateLatency (std::int64_t recordStart, std::int64_t latencySamples) noexcept;

    // ---------------------------------------------------------------------------------------
    // Edición por tramos de tiempo: copiar, cortar, pegar, borrar y quitar o insertar tiempo
    // (sin JUCE, con tests). 'edgeFade' = fundido corto en los cortes para que no chasqueen.
    // ---------------------------------------------------------------------------------------

    /**
        Lo que suena en [from, to) (la toma de encima en cada punto), como trozos desplazados
        para empezar en 0. Los cortes en los bordes del tramo llevan 'edgeFade'; los fundidos
        propios de las tomas se conservan.
    */
    std::vector<PlacedClip> extractRange (const std::vector<PlacedClip>& clips, std::int64_t from, std::int64_t to,
                                          std::int64_t edgeFade);

    /** Quita todo el audio de [from, to) (queda silencio). Las tomas cortadas mantienen su sitio en la pila. */
    void eraseRange (std::vector<PlacedClip>& clips, std::int64_t from, std::int64_t to, std::int64_t edgeFade);

    /** Pega 'pieces' (empiezan en 0) en 'at' sustituyendo lo que hubiera en [at, at + length). */
    void pasteClips (std::vector<PlacedClip>& clips, const std::vector<PlacedClip>& pieces, std::int64_t at,
                     std::int64_t length, std::int64_t edgeFade);

    /** Quita el tiempo [from, to): lo que hay después se adelanta y el hueco se cierra. */
    void removeTime (std::vector<PlacedClip>& clips, std::int64_t from, std::int64_t to, std::int64_t edgeFade);

    /** Inserta 'length' muestras de silencio en 'at': lo que hay después se retrasa. */
    void insertTime (std::vector<PlacedClip>& clips, std::int64_t at, std::int64_t length, std::int64_t edgeFade);

    // ---------------------------------------------------------------------------------------
    // Edición ripple: al quitar, mover o recortar, lo de después se mueve con ello
    // ---------------------------------------------------------------------------------------

    /** Tramo de tiempo [from, to). */
    struct TimeSpan
    {
        std::int64_t from = 0, to = 0;
        bool operator== (const TimeSpan&) const = default;
    };

    /** Junta los tramos que se tocan o se pisan, y los ordena. Los vacíos se quitan. */
    std::vector<TimeSpan> mergeSpans (std::vector<TimeSpan> spans);

    /** Mueve 'delta' las tomas que empiezan en 'pivot' o después, salvo las de esos uid. Ninguna queda antes del 0. */
    void shiftClipsAfter (std::vector<PlacedClip>& clips, std::int64_t pivot, std::int64_t delta, const std::vector<int>& exceptUids = {});

    // ---------------------------------------------------------------------------------------
    // Carriles de tomas alternativas
    // ---------------------------------------------------------------------------------------

    /**
        Reparte las tomas de una pista en carriles sin que en ninguno se pisen dos. Se conserva el orden de grabación:
        la primera toma va al primer carril y cada una de las siguientes, al primero en el que cabe.
    */
    std::vector<std::vector<PlacedClip>> splitIntoLanes (const std::vector<PlacedClip>& clips);

    /**
        En [from, to) pasa a sonar lo que tiene el carril 'lane' ahí: se pone encima, recortado. Donde el carril no
        tiene audio no se cambia nada. Los cortes con lo de al lado se cruzan ('crossfade' muestras). Lo que queda tapado del todo y sigue estando en algún carril se quita.
        Devuelve false si el carril no tiene nada en ese tramo.
    */
    bool useLane (std::vector<PlacedClip>& clips, const std::vector<std::vector<PlacedClip>>& lanes, std::size_t lane, std::int64_t from, std::int64_t to,
                  std::int64_t crossfade);
}
