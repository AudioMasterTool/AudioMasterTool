#pragma once

#include <deque>
#include <string>
#include <string_view>

namespace amt::convert
{
    /** Información básica del primer flujo de audio de un archivo (ffprobe). */
    struct ProbeInfo
    {
        bool        hasAudio = false;
        std::string codec;             // p. ej. "mp3", "flac", "pcm_s16le"
        std::string container;         // p. ej. "wav", "mov,mp4,m4a,3gp,3g2,mj2"
        int         sampleRate = 0;
        int         channels = 0;
        double      durationSeconds = -1.0;   // < 0 si se desconoce
    };

    /**
        Interpreta la salida de ffprobe con
        -show_entries stream=codec_name,sample_rate,channels:format=format_name,duration
        -of default=noprint_wrappers=1   (líneas "clave=valor").
    */
    ProbeInfo parseProbeOutput (std::string_view text);

    /**
        Lee de forma incremental la salida de ffmpeg -progress pipe:1 mezclada
        con sus mensajes de error. Acepta trozos de cualquier tamaño (incluso
        de un byte) y finales de línea \n o \r\n.
    */
    class ProgressParser
    {
    public:
        void feed (std::string_view chunk);

        /** Termina la última línea si quedó sin salto de línea. */
        void flush();

        /** Tiempo ya convertido (segundos). -1 si aún no se sabe. */
        double processedSeconds() const noexcept { return processed; }

        /** ffmpeg ha informado progress=end. */
        bool finished() const noexcept { return ended; }

        /** Últimas líneas que no son de progreso (mensajes de error), unidas con saltos de línea. */
        std::string messages() const;

        static constexpr size_t maxMessageLines = 8;

    private:
        void handleLine (std::string_view line);

        std::string pending;
        std::deque<std::string> messageLines;
        double processed = -1.0;
        bool ended = false;
    };

    /** Fracción completada (0..1) o -1 si no se puede calcular. */
    double progressFraction (double processedSeconds, double totalSeconds) noexcept;
}
