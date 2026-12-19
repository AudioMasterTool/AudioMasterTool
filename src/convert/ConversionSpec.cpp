#include "convert/ConversionSpec.h"

#include <algorithm>
#include <cctype>
#include <stdexcept>

namespace amt::convert
{
    namespace
    {
        struct Bitrate
        {
            const char* label;
            int kbps;
        };

        // --- Tablas de calidad ----------------------------------------------------
        // El orden de cada tabla es el que ve el usuario; el índice se guarda en los ajustes.

        struct PcmChoice
        {
            const char* label;
            const char* codec;
        };

        const std::vector<PcmChoice>& wavChoices()
        {
            static const std::vector<PcmChoice> v {
                { "16 bits",               "pcm_s16le" },
                { "24 bits",               "pcm_s24le" },
                { "32 bits",               "pcm_s32le" },
                { "32 bits coma flotante", "pcm_f32le" },
            };
            return v;
        }

        const std::vector<PcmChoice>& aiffChoices()
        {
            static const std::vector<PcmChoice> v {
                { "16 bits", "pcm_s16be" },
                { "24 bits", "pcm_s24be" },
                { "32 bits", "pcm_s32be" },
            };
            return v;
        }

        // FLAC y ALAC: 0 = igual que el original, 1 = 16 bits, 2 = 24 bits.
        const std::vector<const char*>& losslessDepthChoices()
        {
            static const std::vector<const char*> v { "Igual que el original", "16 bits", "24 bits" };
            return v;
        }

        struct Mp3Choice
        {
            const char* label;
            bool vbr;
            int value;   // kbps (CBR) o nivel V (VBR)
        };

        const std::vector<Mp3Choice>& mp3Choices()
        {
            static const std::vector<Mp3Choice> v {
                { "320 kbps (CBR)",        false, 320 },
                { "256 kbps (CBR)",        false, 256 },
                { "192 kbps (CBR)",        false, 192 },
                { "128 kbps (CBR)",        false, 128 },
                { "VBR V0 (~245 kbps)",    true,  0 },
                { "VBR V2 (~190 kbps)",    true,  2 },
                { "VBR V4 (~165 kbps)",    true,  4 },
            };
            return v;
        }

        const std::vector<Bitrate>& aacChoices()
        {
            static const std::vector<Bitrate> v {
                { "320 kbps", 320 }, { "256 kbps", 256 }, { "192 kbps", 192 },
                { "160 kbps", 160 }, { "128 kbps", 128 }, { "96 kbps", 96 },
            };
            return v;
        }

        struct VorbisChoice
        {
            const char* label;
            int q;
        };

        const std::vector<VorbisChoice>& vorbisChoices()
        {
            static const std::vector<VorbisChoice> v {
                { "Q10 (~500 kbps)", 10 }, { "Q8 (~256 kbps)", 8 }, { "Q6 (~192 kbps)", 6 },
                { "Q5 (~160 kbps)", 5 },   { "Q4 (~128 kbps)", 4 }, { "Q3 (~112 kbps)", 3 },
            };
            return v;
        }

        const std::vector<Bitrate>& opusChoices()
        {
            static const std::vector<Bitrate> v {
                { "256 kbps", 256 }, { "192 kbps", 192 }, { "160 kbps", 160 },
                { "128 kbps", 128 }, { "96 kbps", 96 },   { "64 kbps", 64 },
            };
            return v;
        }

        std::string toLower (std::string_view s)
        {
            std::string out (s);
            std::transform (out.begin(), out.end(), out.begin(),
                            [] (unsigned char c) { return static_cast<char> (std::tolower (c)); });
            return out;
        }

        int clampQuality (OutputFormat format, int quality)
        {
            const int count = qualityCount (format);
            return quality >= 0 && quality < count ? quality : defaultQuality (format);
        }

        /** Frecuencia más cercana por arriba de una lista ordenada; si no hay, la mayor. */
        int nearestSupported (int requested, const std::vector<int>& supportedAscending)
        {
            for (int sr : supportedAscending)
                if (sr >= requested)
                    return sr;
            return supportedAscending.back();
        }

        /** "file:" evita que FFmpeg interprete nombres que empiezan por '-' o contienen ':'. */
        std::string asFileUrl (const std::string& path)
        {
            return "file:" + path;
        }

        void appendLosslessDepth (std::vector<std::string>& args, int quality, bool planar)
        {
            if (quality == 1)
            {
                args.insert (args.end(), { "-sample_fmt", planar ? "s16p" : "s16" });
            }
            else if (quality == 2)
            {
                args.insert (args.end(), { "-sample_fmt", planar ? "s32p" : "s32",
                                           "-bits_per_raw_sample", "24" });
            }
        }
    }

    // =========================================================================
    const std::vector<FormatInfo>& outputFormats()
    {
        static const std::vector<FormatInfo> formats {
            { OutputFormat::wav,    "wav",    "WAV",                       ".wav",  true },
            { OutputFormat::aiff,   "aiff",   "AIFF",                      ".aiff", true },
            { OutputFormat::flac,   "flac",   "FLAC",                      ".flac", true },
            { OutputFormat::alac,   "alac",   "ALAC (Apple Lossless)",     ".m4a",  true },
            { OutputFormat::mp3,    "mp3",    "MP3",                       ".mp3",  false },
            { OutputFormat::aac,    "aac",    "AAC (M4A)",                 ".m4a",  false },
            { OutputFormat::vorbis, "vorbis", "Ogg Vorbis",                ".ogg",  false },
            { OutputFormat::opus,   "opus",   "Opus",                      ".opus", false },
            { OutputFormat::raw,    "raw",    "RAW (PCM sin cabecera)",    ".raw",  true },
        };
        return formats;
    }

    const FormatInfo& formatInfo (OutputFormat format)
    {
        for (const auto& f : outputFormats())
            if (f.id == format)
                return f;
        throw std::invalid_argument ("Formato de salida desconocido");
    }

    std::optional<OutputFormat> formatFromKey (std::string_view key)
    {
        for (const auto& f : outputFormats())
            if (key == f.key)
                return f.id;
        return std::nullopt;
    }

    const std::vector<RawFormatInfo>& rawFormats()
    {
        static const std::vector<RawFormatInfo> formats {
            { RawSampleFormat::u8,    "u8",    "pcm_u8",    "8 bits sin signo",             1 },
            { RawSampleFormat::s16le, "s16le", "pcm_s16le", "16 bits (little-endian)",      2 },
            { RawSampleFormat::s16be, "s16be", "pcm_s16be", "16 bits (big-endian)",         2 },
            { RawSampleFormat::s24le, "s24le", "pcm_s24le", "24 bits (little-endian)",      3 },
            { RawSampleFormat::s24be, "s24be", "pcm_s24be", "24 bits (big-endian)",         3 },
            { RawSampleFormat::s32le, "s32le", "pcm_s32le", "32 bits (little-endian)",      4 },
            { RawSampleFormat::f32le, "f32le", "pcm_f32le", "32 bits flotante (little-endian)", 4 },
            { RawSampleFormat::f64le, "f64le", "pcm_f64le", "64 bits flotante (little-endian)", 8 },
        };
        return formats;
    }

    const RawFormatInfo& rawFormatInfo (RawSampleFormat format)
    {
        for (const auto& f : rawFormats())
            if (f.id == format)
                return f;
        throw std::invalid_argument ("Formato RAW desconocido");
    }

    std::optional<RawSampleFormat> rawFormatFromKey (std::string_view key)
    {
        for (const auto& f : rawFormats())
            if (key == f.key)
                return f.id;
        return std::nullopt;
    }

    std::vector<std::string> qualityLabels (OutputFormat format)
    {
        std::vector<std::string> labels;

        switch (format)
        {
            case OutputFormat::wav:    for (const auto& c : wavChoices())    labels.emplace_back (c.label); break;
            case OutputFormat::aiff:   for (const auto& c : aiffChoices())   labels.emplace_back (c.label); break;
            case OutputFormat::flac:
            case OutputFormat::alac:   for (const auto* c : losslessDepthChoices()) labels.emplace_back (c); break;
            case OutputFormat::mp3:    for (const auto& c : mp3Choices())    labels.emplace_back (c.label); break;
            case OutputFormat::aac:    for (const auto& c : aacChoices())    labels.emplace_back (c.label); break;
            case OutputFormat::vorbis: for (const auto& c : vorbisChoices()) labels.emplace_back (c.label); break;
            case OutputFormat::opus:   for (const auto& c : opusChoices())   labels.emplace_back (c.label); break;
            case OutputFormat::raw:    for (const auto& c : rawFormats())    labels.emplace_back (c.label); break;
        }

        return labels;
    }

    int qualityCount (OutputFormat format)
    {
        return static_cast<int> (qualityLabels (format).size());
    }

    int defaultQuality (OutputFormat format)
    {
        switch (format)
        {
            case OutputFormat::wav:    return 0;  // 16 bits
            case OutputFormat::aiff:   return 0;  // 16 bits
            case OutputFormat::flac:   return 0;  // igual que el original
            case OutputFormat::alac:   return 0;
            case OutputFormat::mp3:    return 0;  // 320 kbps
            case OutputFormat::aac:    return 1;  // 256 kbps
            case OutputFormat::vorbis: return 1;  // Q8
            case OutputFormat::opus:   return 2;  // 160 kbps
            case OutputFormat::raw:    return 1;  // s16le
        }
        return 0;
    }

    const std::vector<int>& sampleRateChoices()
    {
        static const std::vector<int> rates { 0, 8000, 11025, 16000, 22050, 32000, 44100, 48000,
                                              88200, 96000, 176400, 192000 };
        return rates;
    }

    int effectiveSampleRate (OutputFormat format, int requested)
    {
        if (requested <= 0)
            return 0;

        switch (format)
        {
            case OutputFormat::mp3:
                return nearestSupported (requested, { 8000, 11025, 12000, 16000, 22050, 24000, 32000, 44100, 48000 });
            case OutputFormat::opus:
                return nearestSupported (requested, { 8000, 12000, 16000, 24000, 48000 });
            case OutputFormat::aac:
                return nearestSupported (requested, { 7350, 8000, 11025, 12000, 16000, 22050, 24000, 32000,
                                                      44100, 48000, 64000, 88200, 96000 });
            case OutputFormat::wav:
            case OutputFormat::aiff:
            case OutputFormat::flac:
            case OutputFormat::alac:
            case OutputFormat::vorbis:
            case OutputFormat::raw:
                break;
        }

        return requested;
    }

    bool RawInputSpec::isValid() const noexcept
    {
        return sampleRate >= minRawSampleRate && sampleRate <= maxRawSampleRate
            && channels >= 1 && channels <= maxRawChannels;
    }

    bool isRawInputExtension (std::string_view extensionWithDot)
    {
        const auto ext = toLower (extensionWithDot);
        return ext == ".raw" || ext == ".pcm";
    }

    double rawDurationSeconds (std::uint64_t fileBytes, const RawInputSpec& spec)
    {
        if (! spec.isValid())
            return -1.0;

        const auto frameBytes = static_cast<std::uint64_t> (rawFormatInfo (spec.format).bytesPerSample)
                              * static_cast<std::uint64_t> (spec.channels);
        const auto frames = fileBytes / frameBytes;
        return static_cast<double> (frames) / static_cast<double> (spec.sampleRate);
    }

    std::vector<std::string> buildFfmpegArguments (const std::string& inputPath,
                                                   const std::string& outputPath,
                                                   const ConversionSettings& settings,
                                                   const std::optional<RawInputSpec>& rawInput)
    {
        const auto format  = settings.format;
        const int  quality = clampQuality (format, settings.quality);

        std::vector<std::string> args {
            "-hide_banner", "-nostdin", "-nostats",
            "-loglevel", "error",
            "-progress", "pipe:1",
            "-y"
        };

        if (rawInput.has_value())
        {
            if (! rawInput->isValid())
                throw std::invalid_argument ("Descripción de entrada RAW no válida");

            args.insert (args.end(), { "-f", rawFormatInfo (rawInput->format).key,
                                       "-ar", std::to_string (rawInput->sampleRate),
                                       "-ac", std::to_string (rawInput->channels) });
        }

        args.insert (args.end(), { "-i", asFileUrl (inputPath), "-map", "0:a:0" });

        // RAW no tiene dónde guardar etiquetas; el resto conserva título, artista, etc.
        args.insert (args.end(), { "-map_metadata", format == OutputFormat::raw ? "-1" : "0" });

        // Remuestreo de alta calidad (SoX) y dither triangular al reducir bits.
        args.insert (args.end(), { "-af", "aresample=resampler=soxr:precision=28:dither_method=triangular" });

        if (const int sr = effectiveSampleRate (format, settings.sampleRate); sr > 0)
            args.insert (args.end(), { "-ar", std::to_string (sr) });

        if (settings.channels == 1 || settings.channels == 2)
            args.insert (args.end(), { "-ac", std::to_string (settings.channels) });

        const char* muxer = "";

        switch (format)
        {
            case OutputFormat::wav:
                args.insert (args.end(), { "-c:a", wavChoices()[static_cast<size_t> (quality)].codec,
                                           "-rf64", "auto" });
                muxer = "wav";
                break;

            case OutputFormat::aiff:
                args.insert (args.end(), { "-c:a", aiffChoices()[static_cast<size_t> (quality)].codec });
                muxer = "aiff";
                break;

            case OutputFormat::flac:
                args.insert (args.end(), { "-c:a", "flac", "-compression_level", "8" });
                appendLosslessDepth (args, quality, false);
                muxer = "flac";
                break;

            case OutputFormat::alac:
                args.insert (args.end(), { "-c:a", "alac" });
                appendLosslessDepth (args, quality, true);
                muxer = "ipod";
                break;

            case OutputFormat::mp3:
            {
                const auto& c = mp3Choices()[static_cast<size_t> (quality)];
                args.insert (args.end(), { "-c:a", "libmp3lame" });
                if (c.vbr)
                    args.insert (args.end(), { "-q:a", std::to_string (c.value) });
                else
                    args.insert (args.end(), { "-b:a", std::to_string (c.value) + "k" });
                args.insert (args.end(), { "-id3v2_version", "3" });
                muxer = "mp3";
                break;
            }

            case OutputFormat::aac:
                args.insert (args.end(), { "-c:a", "aac",
                                           "-b:a", std::to_string (aacChoices()[static_cast<size_t> (quality)].kbps) + "k",
                                           "-movflags", "+faststart" });
                muxer = "ipod";
                break;

            case OutputFormat::vorbis:
                args.insert (args.end(), { "-c:a", "libvorbis",
                                           "-q:a", std::to_string (vorbisChoices()[static_cast<size_t> (quality)].q) });
                muxer = "ogg";
                break;

            case OutputFormat::opus:
                args.insert (args.end(), { "-c:a", "libopus",
                                           "-b:a", std::to_string (opusChoices()[static_cast<size_t> (quality)].kbps) + "k",
                                           "-vbr", "on" });
                muxer = "opus";
                break;

            case OutputFormat::raw:
            {
                const auto& raw = rawFormats()[static_cast<size_t> (quality)];
                args.insert (args.end(), { "-c:a", raw.codec });
                muxer = raw.key;
                break;
            }
        }

        args.insert (args.end(), { "-f", muxer, asFileUrl (outputPath) });
        return args;
    }

    std::vector<std::string> buildProbeArguments (const std::string& inputPath)
    {
        return {
            "-v", "error",
            "-select_streams", "a:0",
            "-show_entries", "stream=codec_name,sample_rate,channels:format=format_name,duration",
            "-of", "default=noprint_wrappers=1",
            asFileUrl (inputPath)
        };
    }
}
