#pragma once

#include <juce_core/juce_core.h>

#include <functional>

namespace amt::media
{
    /**
        Descarga de vídeo o audio de páginas web (YouTube, Vimeo, SoundCloud, Bandcamp...)
        con yt-dlp (dominio público, «Unlicense»). yt-dlp no viene con el programa: se descarga
        de sus versiones publicadas en GitHub, comprobando su huella SHA-256, y se puede
        actualizar (las webs cambian a menudo y las versiones viejas dejan de funcionar).

        El audio se extrae con el FFmpeg del conversor.
    */
    juce::File toolsFolder();
    juce::File ytDlpExecutable();

    /** Versión instalada ("2026.11.30") o vacío si no está. Bloquea unos segundos: hilo de trabajo. */
    juce::String ytDlpVersion();

    /**
        Instala o actualiza yt-dlp. 'releaseBase' es la carpeta de descargas de la versión
        (por defecto, la última publicada en GitHub). Bloquea: hilo de trabajo.
    */
    juce::String installYtDlp (const std::function<bool (double, const juce::String&)>& progress,
                               const juce::String& releaseBase = "https://github.com/yt-dlp/yt-dlp/releases/latest/download");

    /** true si parece una dirección web válida para descargar (http o https, sin espacios). */
    bool isValidMediaUrl (const juce::String& url);

    enum class WebFormat { audioMp3, audioWav, video };

    struct WebDownloadRequest
    {
        juce::String url;
        WebFormat format = WebFormat::audioMp3;
        juce::File outputFolder;
        juce::File ffmpegFolder;     // carpeta de ffmpeg y ffprobe
    };

    struct WebDownloadOutcome
    {
        juce::String error;          // vacío si fue bien
        juce::File file;
    };

    /** Descarga (bloquea: hilo de trabajo). progress (0..1 o -1, texto) devuelve false para cancelar. */
    WebDownloadOutcome downloadFromWeb (const WebDownloadRequest& request,
                                        const std::function<bool (double, const juce::String&)>& progress);

    /**
        Saca el audio (primera pista de audio) de un vídeo de tu equipo con FFmpeg, a MP3
        (320 kbps) o WAV de 24 bits. No modifica el vídeo; si ya existe un archivo
        con ese nombre en la carpeta de salida se añade un número. Bloquea: hilo de trabajo.
        progress (0..1 o -1, texto) devuelve false para cancelar.
    */
    WebDownloadOutcome extractAudio (const juce::File& video, WebFormat format, const juce::File& outputFolder,
                                     const juce::File& ffmpegFolder, const std::function<bool (double, const juce::String&)>& progress);

    /** Para las pruebas: interpreta una línea de progreso de yt-dlp ("AMTPROGRESS  42.5%"). Devuelve -1 si no lo es. */
    double parseProgressLine (const juce::String& line);
}
