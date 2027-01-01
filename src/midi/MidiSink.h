#pragma once

#include <cstdint>
#include <vector>

namespace amt::midi
{
    /** Adonde manda el estudio las notas para los equipos de fuera y el reloj MIDI. */
    class MidiSink
    {
    public:
        virtual ~MidiSink() = default;

        // --- Hilo de audio ---------------------------------------------------------------------
        /** Para que se oiga a la vez que esa muestra del bloque del dispositivo (puede ser de un bloque posterior). */
        virtual void send (int port, int sample, const std::uint8_t* data, int size) noexcept = 0;
        /** Lo antes posible (lo que se está tocando). */
        virtual void sendNow (int port, const std::uint8_t* data, int size) noexcept = 0;
        /** Reloj, arranque y parada: a las salidas que lo tienen encendido. */
        virtual void sendClock (int sample, const std::uint8_t* data, int size) noexcept = 0;
        /** Apaga lo que siga sonando en ese canal (0..15) y olvida lo que estaba por salir. */
        virtual void silence (int port, int channel) noexcept = 0;

        // --- Hilo de interfaz ------------------------------------------------------------------
        /** Las salidas que usan las pistas: se abren, y las que ya no se usan se cierran. */
        virtual void usePorts (const std::vector<int>& ports) = 0;
        /** Todo en silencio (se va a exportar, se cierra la canción...). */
        virtual void silenceAll() = 0;
    };
}
