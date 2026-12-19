#include "TestFramework.h"
#include "convert/ConversionSpec.h"
#include "convert/FfmpegOutput.h"
#include "convert/OutputNaming.h"

#include <algorithm>
#include <set>

using namespace amt::convert;

namespace
{
    bool contains (const std::vector<std::string>& args, const std::string& value)
    {
        return std::find (args.begin(), args.end(), value) != args.end();
    }

    /** Valor que sigue a la opción indicada (o "" si no está). */
    std::string valueAfter (const std::vector<std::string>& args, const std::string& option, size_t occurrence = 0)
    {
        size_t seen = 0;
        for (size_t i = 0; i + 1 < args.size(); ++i)
            if (args[i] == option && seen++ == occurrence)
                return args[i + 1];
        return {};
    }

    size_t indexOf (const std::vector<std::string>& args, const std::string& value)
    {
        return static_cast<size_t> (std::find (args.begin(), args.end(), value) - args.begin());
    }
}

// --- Catálogo -----------------------------------------------------------------

TEST_CASE ("Conversor: catalogo de formatos coherente")
{
    std::set<std::string> keys;
    for (const auto& f : outputFormats())
    {
        CHECK (keys.insert (f.key).second);
        CHECK (formatFromKey (f.key) == f.id);
        CHECK (std::string (f.extension).front() == '.');
        CHECK (qualityCount (f.id) > 0);
        CHECK (defaultQuality (f.id) >= 0 && defaultQuality (f.id) < qualityCount (f.id));
    }
    CHECK (! formatFromKey ("noexiste").has_value());

    for (const auto& r : rawFormats())
    {
        CHECK (rawFormatFromKey (r.key) == r.id);
        CHECK (r.bytesPerSample >= 1 && r.bytesPerSample <= 8);
    }
    CHECK (qualityCount (OutputFormat::raw) == static_cast<int> (rawFormats().size()));
}

TEST_CASE ("Conversor: extensiones RAW y duracion")
{
    CHECK (isRawInputExtension (".raw"));
    CHECK (isRawInputExtension (".PCM"));
    CHECK (! isRawInputExtension (".wav"));
    CHECK (! isRawInputExtension (""));

    RawInputSpec spec { RawSampleFormat::s16le, 44100, 2 };
    CHECK_NEAR (rawDurationSeconds (44100ull * 2 * 2 * 10, spec), 10.0, 1e-9);

    spec = { RawSampleFormat::s24le, 48000, 1 };
    CHECK_NEAR (rawDurationSeconds (48000ull * 3 * 5 + 2, spec), 5.0, 1e-9);   // bytes sobrantes se ignoran

    spec.channels = 0;
    CHECK (rawDurationSeconds (1000, spec) < 0.0);
}

TEST_CASE ("Conversor: frecuencias efectivas por formato")
{
    CHECK (effectiveSampleRate (OutputFormat::wav, 0) == 0);
    CHECK (effectiveSampleRate (OutputFormat::wav, 192000) == 192000);
    CHECK (effectiveSampleRate (OutputFormat::mp3, 96000) == 48000);
    CHECK (effectiveSampleRate (OutputFormat::mp3, 44100) == 44100);
    CHECK (effectiveSampleRate (OutputFormat::opus, 44100) == 48000);
    CHECK (effectiveSampleRate (OutputFormat::opus, 22050) == 24000);
    CHECK (effectiveSampleRate (OutputFormat::opus, 11025) == 12000);
    CHECK (effectiveSampleRate (OutputFormat::aac, 192000) == 96000);
    CHECK (effectiveSampleRate (OutputFormat::aac, 44100) == 44100);
}

// --- Argumentos de ffmpeg ---------------------------------------------------

TEST_CASE ("Conversor: argumentos MP3 CBR con remuestreo")
{
    ConversionSettings s;
    s.format = OutputFormat::mp3;
    s.quality = 2;          // 192 kbps CBR
    s.sampleRate = 96000;   // MP3 no la admite: se baja a 48000
    s.channels = 1;

    const auto args = buildFfmpegArguments ("C:\\música\\-tema.flac", "C:\\out\\tema.mp3.amtpart", s, std::nullopt);

    CHECK (valueAfter (args, "-i") == "file:C:\\música\\-tema.flac");
    CHECK (valueAfter (args, "-progress") == "pipe:1");
    CHECK (valueAfter (args, "-map") == "0:a:0");
    CHECK (valueAfter (args, "-map_metadata") == "0");
    CHECK (valueAfter (args, "-c:a") == "libmp3lame");
    CHECK (valueAfter (args, "-b:a") == "192k");
    CHECK (! contains (args, "-q:a"));
    CHECK (valueAfter (args, "-ar") == "48000");
    CHECK (valueAfter (args, "-ac") == "1");
    CHECK (valueAfter (args, "-f") == "mp3");
    CHECK (args.back() == "file:C:\\out\\tema.mp3.amtpart");
    CHECK (contains (args, "-y"));
    CHECK (contains (args, "-nostdin"));
}

TEST_CASE ("Conversor: argumentos MP3 VBR y calidad fuera de rango")
{
    ConversionSettings s;
    s.format = OutputFormat::mp3;
    s.quality = 4;   // VBR V0
    auto args = buildFfmpegArguments ("a.wav", "b.mp3", s, std::nullopt);
    CHECK (valueAfter (args, "-q:a") == "0");
    CHECK (! contains (args, "-b:a"));
    CHECK (! contains (args, "-ar"));
    CHECK (! contains (args, "-ac"));

    s.quality = 99;  // se usa la calidad por defecto (320 kbps)
    args = buildFfmpegArguments ("a.wav", "b.mp3", s, std::nullopt);
    CHECK (valueAfter (args, "-b:a") == "320k");
}

TEST_CASE ("Conversor: argumentos PCM, FLAC y ALAC")
{
    ConversionSettings s;
    s.format = OutputFormat::wav;
    s.quality = 1;
    auto args = buildFfmpegArguments ("a.mp3", "b.wav", s, std::nullopt);
    CHECK (valueAfter (args, "-c:a") == "pcm_s24le");
    CHECK (valueAfter (args, "-f") == "wav");

    s.format = OutputFormat::aiff;
    s.quality = 0;
    args = buildFfmpegArguments ("a.mp3", "b.aiff", s, std::nullopt);
    CHECK (valueAfter (args, "-c:a") == "pcm_s16be");
    CHECK (valueAfter (args, "-f") == "aiff");

    s.format = OutputFormat::flac;
    s.quality = 0;
    args = buildFfmpegArguments ("a.wav", "b.flac", s, std::nullopt);
    CHECK (! contains (args, "-sample_fmt"));
    s.quality = 2;
    args = buildFfmpegArguments ("a.wav", "b.flac", s, std::nullopt);
    CHECK (valueAfter (args, "-sample_fmt") == "s32");
    CHECK (valueAfter (args, "-bits_per_raw_sample") == "24");

    s.format = OutputFormat::alac;
    s.quality = 1;
    args = buildFfmpegArguments ("a.wav", "b.m4a", s, std::nullopt);
    CHECK (valueAfter (args, "-c:a") == "alac");
    CHECK (valueAfter (args, "-sample_fmt") == "s16p");
    CHECK (valueAfter (args, "-f") == "ipod");
}

TEST_CASE ("Conversor: argumentos AAC, Vorbis y Opus")
{
    ConversionSettings s;
    s.format = OutputFormat::aac;
    s.quality = defaultQuality (OutputFormat::aac);
    auto args = buildFfmpegArguments ("a.wav", "b.m4a", s, std::nullopt);
    CHECK (valueAfter (args, "-c:a") == "aac");
    CHECK (valueAfter (args, "-b:a") == "256k");
    CHECK (valueAfter (args, "-f") == "ipod");

    s.format = OutputFormat::vorbis;
    s.quality = 0;
    args = buildFfmpegArguments ("a.wav", "b.ogg", s, std::nullopt);
    CHECK (valueAfter (args, "-q:a") == "10");
    CHECK (valueAfter (args, "-f") == "ogg");

    s.format = OutputFormat::opus;
    s.quality = 5;
    s.sampleRate = 44100;
    args = buildFfmpegArguments ("a.wav", "b.opus", s, std::nullopt);
    CHECK (valueAfter (args, "-b:a") == "64k");
    CHECK (valueAfter (args, "-ar") == "48000");
    CHECK (valueAfter (args, "-f") == "opus");
}

TEST_CASE ("Conversor: entrada y salida RAW")
{
    ConversionSettings s;
    s.format = OutputFormat::raw;
    s.quality = 6;   // f32le

    const RawInputSpec in { RawSampleFormat::s24be, 96000, 2 };
    const auto args = buildFfmpegArguments ("a.pcm", "b.raw", s, in);

    // La descripción de la entrada va antes de -i.
    const auto inputPos = indexOf (args, "-i");
    CHECK (indexOf (args, "s24be") < inputPos);
    CHECK (valueAfter (args, "-f", 0) == "s24be");
    CHECK (valueAfter (args, "-ar", 0) == "96000");
    CHECK (valueAfter (args, "-ac", 0) == "2");

    CHECK (valueAfter (args, "-map_metadata") == "-1");
    CHECK (valueAfter (args, "-c:a") == "pcm_f32le");
    CHECK (valueAfter (args, "-f", 1) == "f32le");

    bool threw = false;
    try
    {
        buildFfmpegArguments ("a.pcm", "b.raw", s, RawInputSpec { RawSampleFormat::s16le, 100, 2 });
    }
    catch (const std::invalid_argument&)
    {
        threw = true;
    }
    CHECK (threw);
}

TEST_CASE ("Conversor: argumentos de ffprobe")
{
    const auto args = buildProbeArguments ("-raro:nombre.mp3");
    CHECK (args.back() == "file:-raro:nombre.mp3");
    CHECK (valueAfter (args, "-select_streams") == "a:0");
    CHECK (valueAfter (args, "-of") == "default=noprint_wrappers=1");
}

// --- Salida de ffprobe / ffmpeg ---------------------------------------------

TEST_CASE ("Conversor: interpreta la salida de ffprobe")
{
    const auto info = parseProbeOutput ("codec_name=flac\r\nsample_rate=96000\r\nchannels=2\r\n"
                                        "format_name=flac\r\nduration=245.123456\r\n");
    CHECK (info.hasAudio);
    CHECK (info.codec == "flac");
    CHECK (info.container == "flac");
    CHECK (info.sampleRate == 96000);
    CHECK (info.channels == 2);
    CHECK_NEAR (info.durationSeconds, 245.123456, 1e-9);

    const auto noAudio = parseProbeOutput ("format_name=png_pipe\nduration=N/A\n");
    CHECK (! noAudio.hasAudio);
    CHECK (noAudio.durationSeconds < 0.0);
    CHECK (noAudio.container == "png_pipe");

    const auto garbage = parseProbeOutput ("sample_rate=abc\nchannels=-3\nduration=1,5\nbasura");
    CHECK (garbage.sampleRate == 0);
    CHECK (garbage.channels == 0);
    CHECK (garbage.durationSeconds < 0.0);
}

TEST_CASE ("Conversor: progreso de ffmpeg por trozos")
{
    const std::string output =
        "out_time_us=1500000\r\nout_time=00:00:01.500000\r\nspeed=40.1x\r\nprogress=continue\r\n"
        "file:x.wav: Invalid data found when processing input\r\n"
        "bitrate=1411.2kbits/s\nout_time_us=3000000\nprogress=end\n";

    ProgressParser p;
    for (const char c : output)        // byte a byte, como llega de la tubería
        p.feed (std::string_view (&c, 1));

    CHECK_NEAR (p.processedSeconds(), 3.0, 1e-12);
    CHECK (p.finished());
    CHECK (p.messages() == "file:x.wav: Invalid data found when processing input");

    ProgressParser na;
    na.feed ("out_time_us=N/A\nprogress=continue");
    CHECK (na.processedSeconds() < 0.0);
    CHECK (! na.finished());
    na.feed ("\nalgo = raro\n");
    na.flush();
    CHECK (na.messages() == "algo = raro");

    ProgressParser many;
    for (int i = 0; i < 20; ++i)
        many.feed ("error " + std::to_string (i) + "\n");
    CHECK (many.messages().find ("error 19") != std::string::npos);
    CHECK (many.messages().find ("error 11") == std::string::npos);

    CHECK_NEAR (progressFraction (5.0, 10.0), 0.5, 1e-12);
    CHECK_NEAR (progressFraction (12.0, 10.0), 1.0, 1e-12);
    CHECK (progressFraction (5.0, -1.0) < 0.0);
    CHECK (progressFraction (-1.0, 10.0) < 0.0);
}

// --- Nombres de salida ------------------------------------------------------

TEST_CASE ("Conversor: nombres de salida segun la politica")
{
    std::set<std::string> disk { "tema.mp3", "tema (1).mp3" };
    std::set<std::string> reserved;

    const auto exists = [&] (const std::string& n) { return disk.count (n) > 0; };
    const auto avoid  = [&] (const std::string& n) { return reserved.count (n) > 0; };

    auto r = chooseOutputName ("nuevo", ".mp3", ConflictPolicy::skip, exists, avoid);
    CHECK (r.kind == NamingResult::Kind::use);
    CHECK (r.fileName == "nuevo.mp3");
    CHECK (! r.replacesExisting);

    r = chooseOutputName ("tema", ".mp3", ConflictPolicy::rename, exists, avoid);
    CHECK (r.kind == NamingResult::Kind::use);
    CHECK (r.fileName == "tema (2).mp3");

    r = chooseOutputName ("tema", ".mp3", ConflictPolicy::overwrite, exists, avoid);
    CHECK (r.fileName == "tema.mp3");
    CHECK (r.replacesExisting);

    r = chooseOutputName ("tema", ".mp3", ConflictPolicy::skip, exists, avoid);
    CHECK (r.kind == NamingResult::Kind::skip);

    // Un nombre reservado (el original u otro del lote) nunca se sobrescribe.
    reserved.insert ("tema.mp3");
    r = chooseOutputName ("tema", ".mp3", ConflictPolicy::overwrite, exists, avoid);
    CHECK (r.kind == NamingResult::Kind::use);
    CHECK (r.fileName == "tema (2).mp3");

    r = chooseOutputName ("x", ".wav", ConflictPolicy::rename,
                          [] (const std::string&) { return true; }, avoid);
    CHECK (r.kind == NamingResult::Kind::failed);

    CHECK (numberedFileName ("a b", ".ogg", 7) == "a b (7).ogg");
}
