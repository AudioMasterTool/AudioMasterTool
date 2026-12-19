#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace amt::convert
{
    /** Formatos de salida del conversor. */
    enum class OutputFormat
    {
        wav,
        aiff,
        flac,
        alac,
        mp3,
        aac,
        vorbis,
        opus,
        raw
    };

    /** Formatos de muestra PCM sin cabecera (entrada y salida RAW). */
    enum class RawSampleFormat
    {
        u8,
        s16le,
        s16be,
        s24le,
        s24be,
        s32le,
        f32le,
        f64le
    };

    struct RawFormatInfo
    {
        RawSampleFormat id;
        const char* key;      // nombre del formato en FFmpeg (s16le, f32le...)
        const char* codec;    // códec PCM de FFmpeg (pcm_s16le...)
        const char* label;    // texto para la interfaz (UTF-8)
        int bytesPerSample;
    };

    struct FormatInfo
    {
        OutputFormat id;
        const char* key;        // clave estable para guardar ajustes
        const char* name;       // nombre para la interfaz (UTF-8)
        const char* extension;  // con punto
        bool lossless;
    };

    /** Todos los formatos de salida, en el orden en que se muestran. */
    const std::vector<FormatInfo>& outputFormats();
    const FormatInfo& formatInfo (OutputFormat format);
    std::optional<OutputFormat> formatFromKey (std::string_view key);

    /** Formatos PCM sin cabecera, en el orden en que se muestran. */
    const std::vector<RawFormatInfo>& rawFormats();
    const RawFormatInfo& rawFormatInfo (RawSampleFormat format);
    std::optional<RawSampleFormat> rawFormatFromKey (std::string_view key);

    /**
        Opciones de calidad de un formato (bits, kbps, VBR...). El índice
        elegido se guarda en ConversionSettings::quality.
    */
    std::vector<std::string> qualityLabels (OutputFormat format);
    int defaultQuality (OutputFormat format);
    int qualityCount (OutputFormat format);

    /** Frecuencias de muestreo que ofrece la interfaz (Hz). 0 = la del original. */
    const std::vector<int>& sampleRateChoices();

    /**
        Frecuencia que se usará realmente: MP3, AAC y Opus solo admiten
        algunas, así que se elige la soportada más cercana por arriba
        (o la mayor). 0 = conservar la del original.
    */
    int effectiveSampleRate (OutputFormat format, int requested);

    /** Descripción de una entrada PCM sin cabecera. */
    struct RawInputSpec
    {
        RawSampleFormat format = RawSampleFormat::s16le;
        int sampleRate = 44100;
        int channels = 2;

        bool isValid() const noexcept;
    };

    struct ConversionSettings
    {
        OutputFormat format = OutputFormat::wav;
        int quality = 0;      // índice en qualityLabels (format); se ajusta si está fuera de rango
        int sampleRate = 0;   // 0 = conservar
        int channels = 0;     // 0 = conservar, 1 = mono, 2 = estéreo
    };

    /** Límites aceptados para la entrada RAW. */
    constexpr int minRawSampleRate = 1000;
    constexpr int maxRawSampleRate = 768000;
    constexpr int maxRawChannels   = 8;

    /** Extensiones que se tratan como PCM sin cabecera (.raw, .pcm). Sin distinguir mayúsculas. */
    bool isRawInputExtension (std::string_view extensionWithDot);

    /** Duración de un archivo RAW a partir de su tamaño. Devuelve -1 si la descripción no es válida. */
    double rawDurationSeconds (std::uint64_t fileBytes, const RawInputSpec& spec);

    /**
        Argumentos de ffmpeg (sin el ejecutable) para convertir input en output.
        La salida se escribe con el muxer indicado de forma explícita, así que
        el nombre del archivo de salida puede tener cualquier extensión
        (se usa un nombre temporal y se renombra al terminar).
        El progreso se emite por stdout con -progress.
    */
    std::vector<std::string> buildFfmpegArguments (const std::string& inputPath,
                                                   const std::string& outputPath,
                                                   const ConversionSettings& settings,
                                                   const std::optional<RawInputSpec>& rawInput);

    /** Argumentos de ffprobe (sin el ejecutable) para leer la información del primer flujo de audio. */
    std::vector<std::string> buildProbeArguments (const std::string& inputPath);
}
