#pragma once

#include "studio/TempoMap.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace amt::studio
{
    /**
        Notas de una toma MIDI del estudio (C++ puro, con tests). Los tiempos van en segundos
        desde el principio de la toma, como el audio: cambiar el tempo no mueve lo grabado
        (igual que pasa con las tomas de audio) y la frecuencia de muestreo da igual.
    */
    /** Punto de la inflexión de una nota. */
    struct PitchPoint
    {
        double seconds = 0.0;    // desde el principio de la nota
        double semitones = 0.0;
        bool operator== (const PitchPoint&) const = default;
    };

    struct MidiNote
    {
        double start = 0.0;      // segundos desde el principio de la toma
        double length = 0.1;     // segundos
        int pitch = 60;          // 0..127
        int velocity = 100;      // 1..127
        /** Inflexión de tono (estirados, caídas, vibrato): recta entre puntos. Vacía: sin inflexión. */
        std::vector<PitchPoint> bend {};
    };

    /** Un controlador MIDI (modulación, expresión, pedal...) en un momento de la toma. */
    struct ControlPoint
    {
        double seconds = 0.0;    // desde el principio de la toma
        int number = 1;          // 0..119
        double value = 0.0;      // 0..127
        bool ramp = false;       // va en recta hasta el siguiente punto de ese controlador; si no, se queda
        bool operator== (const ControlPoint&) const = default;
    };

    /** Lo más que se puede inflexionar una nota (semitonos). */
    constexpr double maxBend = 24.0;
    /** Inflexión en ese momento de la nota: 0 al empezar si no se dice otra cosa, y plana después del último punto. */
    double bendAt (const std::vector<PitchPoint>& bend, double seconds) noexcept;

    struct MidiSequence
    {
        std::vector<MidiNote> notes;    // ordenadas por inicio (y por nota)
        std::vector<ControlPoint> controls {};   // ordenados por tiempo
        double length = 0.0;            // largo de la toma (segundos), al menos hasta el final de la última nota

        void sort();
        /** Ordena, limita valores, quita notas vacías o duplicadas y ajusta el largo. */
        void normalise();
        double endOfNotes() const noexcept;
    };

    /** Duración mínima de una nota (segundos). */
    constexpr double minNoteLength = 0.005;
    /** Límites de una toma MIDI. */
    constexpr std::size_t maxNotes = 100000;
    constexpr double maxSequenceSeconds = 4.0 * 3600.0;

    /** Mensaje MIDI con su tiempo (grabación). */
    struct TimedMidiMessage
    {
        double seconds = 0.0;
        std::uint8_t status = 0, data1 = 0, data2 = 0;
    };

    /**
        Notas a partir de mensajes grabados (en orden de llegada). Empareja encendidos y
        apagados por nota (cualquier canal); la rueda de tono pasa a ser la inflexión de las notas que suenan y los
        controladores (modulación, expresión...) se guardan. Las notas que siguen pulsadas al final se cierran
        en 'length'. El pedal de sostenido (CC 64) alarga las notas soltadas mientras está pisado.
    */
    MidiSequence sequenceFromMessages (const std::vector<TimedMidiMessage>& messages, double length);

    // --- Edición -------------------------------------------------------------------------------
    /**
        Cuantiza las notas indicadas (todas si 'indices' está vacío) a una rejilla de 'grid'
        segundos que empieza en 'gridOrigin' (segundos de la toma). 'strength' 0..1 acerca a la
        rejilla solo esa parte. Con 'ends' también los finales (largo mínimo de una casilla).
    */
    void quantize (MidiSequence& seq, const std::vector<std::size_t>& indices, double grid, double gridOrigin,
                   double strength, bool ends);
    /** Lo mismo con una rejilla que cambia por el camino: 'snap' da el punto más cercano y 'cell', lo que dura la casilla ahí. */
    void quantize (MidiSequence& seq, const std::vector<std::size_t>& indices, const std::function<double (double)>& snap,
                   const std::function<double (double)>& cell, double strength, bool ends);
    /** Pasa unas notas escritas a un tempo fijo a los tempos de la canción, empezando en 'startBeat'. */
    MidiSequence atSongTempo (const MidiSequence& seq, double bpm, const TempoMap& tempoMap, double startBeat);
    /** Sube o baja semitonos (las notas que se saldrían de 0..127 se quedan en el borde). */
    void transpose (MidiSequence& seq, const std::vector<std::size_t>& indices, int semitones);
    /** Fuerza (velocity): multiplica y suma, y limita a 1..127. */
    void changeVelocity (MidiSequence& seq, const std::vector<std::size_t>& indices, double scale, int add);

    // --- Curvas dibujadas a mano (controladores e inflexiones) -----------------------------------
    /** Valor de un controlador en ese momento de la toma (el de por defecto antes de su primer punto). */
    double controlAt (const std::vector<ControlPoint>& controls, int number, double seconds) noexcept;
    /** Los puntos de un controlador, por orden. */
    std::vector<ControlPoint> controlCurve (const std::vector<ControlPoint>& controls, int number);
    /** Cambia todos los puntos de un controlador por estos. */
    void setControlCurve (std::vector<ControlPoint>& controls, int number, const std::vector<ControlPoint>& curve);
    /**
        Trazo a mano entre dos puntos (en cualquier sentido): sustituye lo que hubiera en medio por una recta. Lo de
        después no se mueve: el trazo acaba donde acaba y desde ahí el valor se queda hasta el punto siguiente.
    */
    void drawStroke (std::vector<ControlPoint>& curve, ControlPoint a, ControlPoint b);
    /** Lo mismo con la inflexión de una nota (siempre en rectas). */
    void drawStroke (std::vector<PitchPoint>& bend, PitchPoint a, PitchPoint b);

    /** Inflexiones hechas, para una nota de ese largo. */
    enum class BendShape { slideUp, slideDown, fall, vibrato };
    std::vector<PitchPoint> bendShape (BendShape shape, double length);

    // --- Para el reproductor --------------------------------------------------------------------
    /** Evento ya colocado en muestras del proyecto. */
    struct ScheduledMidi
    {
        std::int64_t position = 0;
        std::uint8_t status = 0, data1 = 0, data2 = 0;
        std::int16_t cents = 0;          // solo en 'noteBend': cuánto se aparta del tono la nota data1
    };
    /** Estado de los eventos que cambian el tono de una sola nota (no es un mensaje MIDI: cada instrumento lo aplica a su manera). */
    constexpr std::uint8_t noteBendStatus = 0xf4;
    /** Valor de un controlador que ninguna toma ha movido todavía (expresión y volumen, a tope; el resto, 0). */
    std::uint8_t defaultControlValue (int number) noexcept;

    /**
        Añade los eventos de un trozo de la toma que suena en el proyecto: el trozo empieza en
        'segmentStart' (muestras), lee la toma desde 'segmentOffset' y dura 'segmentLength'.
        Solo se encienden las notas que empiezan dentro del trozo; las que pasan del final se
        apagan en el final. 'channel' 0..15.
    */
    void appendSegmentEvents (std::vector<ScheduledMidi>& out, const MidiSequence& seq, double sampleRate,
                              std::int64_t segmentStart, std::int64_t segmentOffset, std::int64_t segmentLength,
                              int channel, float velocityScale = 1.0f);
    /** Ordena por posición (a igual posición, los apagados antes que los encendidos). */
    void sortScheduled (std::vector<ScheduledMidi>& events);

    // --- Archivos ---------------------------------------------------------------------------------
    /** SMF tipo 0, 960 PPQ, con el tempo y el compás del proyecto (para que cuadre en otros programas). */
    std::vector<std::uint8_t> writeSequenceMidi (const MidiSequence& seq, double bpm, int beatsPerBar, int channel);
    /** Lo mismo con todos los tempos y compases de la canción a partir de 'originSeconds' (donde empieza la toma). */
    std::vector<std::uint8_t> writeSequenceMidi (const MidiSequence& seq, const TempoMap& tempoMap, double originSeconds, int channel);
    /**
        Lee un archivo MIDI (tipo 0 o 1, todas las pistas y canales juntos) con su mapa de tempos.
        Si 'channel10' no es nulo, dice si la mayoría de las notas van por el canal 10 (batería).
        Con 'allowEmpty', un archivo sin notas vale: es una toma vacía del proyecto, con su largo.
    */
    bool readSequenceMidi (const std::uint8_t* data, std::size_t size, MidiSequence& out, std::string& error,
                           bool* channel10 = nullptr, bool allowEmpty = false);
}
