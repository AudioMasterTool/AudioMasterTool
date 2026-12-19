#include "convert/FfmpegOutput.h"

#include <array>
#include <cerrno>
#include <cstdlib>
#include <optional>

namespace amt::convert
{
    namespace
    {
        std::string_view trim (std::string_view s)
        {
            while (! s.empty() && (s.front() == ' ' || s.front() == '\t' || s.front() == '\r'))
                s.remove_prefix (1);
            while (! s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r'))
                s.remove_suffix (1);
            return s;
        }

        std::optional<long long> parseInteger (std::string_view s)
        {
            const std::string text (trim (s));
            if (text.empty())
                return std::nullopt;

            char* end = nullptr;
            errno = 0;
            const long long value = std::strtoll (text.c_str(), &end, 10);
            if (errno != 0 || end == text.c_str() || *end != '\0')
                return std::nullopt;
            return value;
        }

        std::optional<double> parseDecimal (std::string_view s)
        {
            const std::string text (trim (s));
            if (text.empty())
                return std::nullopt;

            // ffmpeg siempre usa '.' como separador decimal; se parsea a mano
            // para no depender de la configuración regional del sistema.
            double value = 0.0;
            double scale = 0.0;
            bool any = false;
            size_t i = 0;
            const bool negative = text[0] == '-';
            if (negative || text[0] == '+')
                ++i;

            for (; i < text.size(); ++i)
            {
                const char c = text[i];
                if (c >= '0' && c <= '9')
                {
                    any = true;
                    if (scale == 0.0)
                        value = value * 10.0 + (c - '0');
                    else
                    {
                        value += (c - '0') * scale;
                        scale *= 0.1;
                    }
                }
                else if (c == '.' && scale == 0.0)
                {
                    scale = 0.1;
                }
                else
                {
                    return std::nullopt;
                }
            }

            if (! any)
                return std::nullopt;
            return negative ? -value : value;
        }

        bool isProgressKey (std::string_view key)
        {
            static constexpr std::array<std::string_view, 12> known {
                "frame", "fps", "bitrate", "total_size", "out_time_us", "out_time_ms", "out_time",
                "dup_frames", "drop_frames", "speed", "progress", "size"
            };

            if (key.empty())
                return false;

            for (const char c : key)
                if (! ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_'))
                    return false;

            if (key.substr (0, 7) == "stream_")
                return true;

            for (const auto k : known)
                if (key == k)
                    return true;

            return false;
        }
    }

    // =========================================================================
    ProbeInfo parseProbeOutput (std::string_view text)
    {
        ProbeInfo info;

        while (! text.empty())
        {
            const auto newline = text.find ('\n');
            const auto line = trim (text.substr (0, newline));
            text = newline == std::string_view::npos ? std::string_view {} : text.substr (newline + 1);

            const auto eq = line.find ('=');
            if (eq == std::string_view::npos)
                continue;

            const auto key   = trim (line.substr (0, eq));
            const auto value = trim (line.substr (eq + 1));

            if (key == "codec_name")
            {
                info.codec = std::string (value);
                info.hasAudio = ! value.empty();
            }
            else if (key == "sample_rate")
            {
                if (const auto v = parseInteger (value); v && *v > 0 && *v < 10'000'000)
                    info.sampleRate = static_cast<int> (*v);
            }
            else if (key == "channels")
            {
                if (const auto v = parseInteger (value); v && *v > 0 && *v < 1024)
                    info.channels = static_cast<int> (*v);
            }
            else if (key == "format_name")
            {
                info.container = std::string (value);
            }
            else if (key == "duration")
            {
                if (const auto v = parseDecimal (value); v && *v >= 0.0)
                    info.durationSeconds = *v;
            }
        }

        return info;
    }

    // =========================================================================
    void ProgressParser::feed (std::string_view chunk)
    {
        for (const char c : chunk)
        {
            if (c == '\n')
            {
                handleLine (pending);
                pending.clear();
            }
            else if (pending.size() < 4096)   // protección ante líneas anómalas
            {
                pending.push_back (c);
            }
        }
    }

    void ProgressParser::flush()
    {
        if (! pending.empty())
        {
            handleLine (pending);
            pending.clear();
        }
    }

    void ProgressParser::handleLine (std::string_view rawLine)
    {
        const auto line = trim (rawLine);
        if (line.empty())
            return;

        const auto eq = line.find ('=');
        if (eq != std::string_view::npos)
        {
            const auto key = line.substr (0, eq);
            if (isProgressKey (key))
            {
                const auto value = line.substr (eq + 1);

                if (key == "out_time_us" || key == "out_time_ms")   // ambos vienen en microsegundos
                {
                    if (const auto us = parseInteger (value); us && *us >= 0)
                        processed = static_cast<double> (*us) / 1'000'000.0;
                }
                else if (key == "progress" && trim (value) == "end")
                {
                    ended = true;
                }
                return;
            }
        }

        messageLines.emplace_back (line);
        while (messageLines.size() > maxMessageLines)
            messageLines.pop_front();
    }

    std::string ProgressParser::messages() const
    {
        std::string out;
        for (const auto& l : messageLines)
        {
            if (! out.empty())
                out += '\n';
            out += l;
        }
        return out;
    }

    double progressFraction (double processedSeconds, double totalSeconds) noexcept
    {
        if (totalSeconds <= 0.0 || processedSeconds < 0.0)
            return -1.0;
        const double f = processedSeconds / totalSeconds;
        return f < 0.0 ? 0.0 : (f > 1.0 ? 1.0 : f);
    }
}
