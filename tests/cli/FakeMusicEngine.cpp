// Imita a audiocpp_cli (audio.cpp) lo justo para probar la música con IA sin modelo ni tarjeta gráfica.
// No genera nada: devuelve la fuente 40 ms tarde y más floja. La descripción decide qué más pasa:
//   FALLA -> error de memoria en la segunda toma; ROTO -> error antes de empezar; MUDO -> silencio; LENTO -> tarda.
#include <juce_audio_formats/juce_audio_formats.h>

#include <cmath>
#include <iostream>
#include <memory>

namespace
{
    int fail (const juce::String& text)
    {
        std::cerr << "audiocpp_cli failed: " << text << std::endl;
        return 1;
    }

    bool write (const juce::File& file, const juce::AudioBuffer<float>& audio)
    {
        juce::WavAudioFormat format;
        std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (file);
        const auto writer = format.createWriterFor (stream, juce::AudioFormatWriterOptions{}.withSampleRate (48000.0).withNumChannels (2).withBitsPerSample (32)
                                                                .withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
        if (writer == nullptr)
            return false;
        return writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples());
    }
}

int main (int argc, char* argv[])
{
    const juce::ArgumentList args (argc, argv);
    if (args.containsOption ("--list-devices"))
    {
        std::cout << "aviso del controlador\n"
                  << R"({"schema_version":1,"devices":[{"backend":"cpu","index":0,"name":"CPU","description":"Procesador","type":"cpu","memory":{"free_bytes":1,"total_bytes":99999999999}},)"
                  << R"({"backend":"vulkan","index":1,"name":"Vulkan1","description":"Tarjeta de prueba","type":"gpu","memory":{"free_bytes":15000000000,"total_bytes":17095983104}}]})" << std::endl;
        return 0;
    }
    juce::StringPairArray values;
    for (int i = 1; i + 1 < argc; ++i)
    {
        const auto name = juce::String::fromUTF8 (argv[i]);
        if (name.startsWith ("--"))
            values.set (name, juce::String::fromUTF8 (argv[i + 1]));
    }
    // Lo que el motor de verdad exige
    if (values["--task"] != "gen" || values["--family"] != "ace_step" || values["--backend"] != "vulkan" || values["--device"] != "1" || values["--out-format"] != "float32")
        return fail ("bad arguments");
    if (! juce::File (values["--model"]).existsAsFile())
        return fail ("model path does not exist: " + values["--model"]);
    const auto json = juce::JSON::parse (juce::File (values["--request-sequence"]));
    const auto* requests = json.getProperty ("requests", {}).getArray();
    if (requests == nullptr || requests->isEmpty())
        return fail ("no requests");

    int number = 0;
    for (const auto& r : *requests)
    {
        ++number;
        const auto text = r.getProperty ("text", {}).toString();
        const auto options = r.getProperty ("options", {});
        const auto route = r.getProperty ("task_route", {}).toString();
        if (text.contains ("ROTO"))
            return fail ("unsupported tensor");
        const auto lyrics = r.getProperty ("lyrics", {}).toString();
        if (lyrics.isEmpty() || (lyrics != "[Instrumental]") != r.hasProperty ("language") || ! r.hasProperty ("seed") || options.getProperty ("shift", {}).toString() != "3.0")
            return fail ("bad request");
        std::cout << "[TIMING] ace_step.session.parse_request_ms 1" << std::endl;
        for (int i = 0; text.contains ("LENTO") && i < 100; ++i)
            juce::Thread::sleep (100);
        if (text.contains ("FALLA") && number == 2)
            return fail ("vk::Device::allocateMemory: ErrorOutOfDeviceMemory");

        juce::AudioBuffer<float> out;
        if (route == "cover")
        {
            juce::WavAudioFormat format;
            const std::unique_ptr<juce::AudioFormatReader> in (format.createReaderFor (juce::File (r.getProperty ("audio", {}).toString()).createInputStream().release(), true));
            if (in == nullptr || in->numChannels != 2 || std::abs (in->sampleRate - 48000.0) > 0.1 || ! options.hasProperty ("audio_cover_strength"))
                return fail ("bad source audio");
            constexpr int delay = 1920;             // 40 ms
            out.setSize (2, static_cast<int> (in->lengthInSamples));
            out.clear();
            in->read (&out, delay, out.getNumSamples() - delay, 0, true, true);
            out.applyGain (0.25f);
        }
        else if (route == "repaint")
        {
            // Lo de fuera del trozo queda como estaba; el trozo, un tono
            juce::WavAudioFormat format;
            const std::unique_ptr<juce::AudioFormatReader> in (format.createReaderFor (juce::File (r.getProperty ("audio", {}).toString()).createInputStream().release(), true));
            const double from = options.getProperty ("repainting_start", {}).toString().getDoubleValue(), to = options.getProperty ("repainting_end", {}).toString().getDoubleValue();
            const auto strength = options.getProperty ("repaint_strength", {}).toString();
            if (in == nullptr || in->numChannels != 2 || to <= from || strength.isEmpty() || options.getProperty ("repaint_mode", {}).toString() != "balanced")
                return fail ("bad repaint window");
            out.setSize (2, static_cast<int> (in->lengthInSamples));
            in->read (&out, 0, out.getNumSamples(), 0, true, true);
            for (int i = juce::roundToInt (from * 48000.0); i < std::min (out.getNumSamples(), juce::roundToInt (to * 48000.0)); ++i)
                for (int ch = 0; ch < 2; ++ch)
                    out.setSample (ch, i, 0.2f * std::sin (0.03f * static_cast<float> (i)));
        }
        else if (route == "text2music")
        {
            out.setSize (2, juce::roundToInt (options.getProperty ("duration_sec", {}).toString().getDoubleValue() * 48000.0));
            for (int i = 0; i < out.getNumSamples(); ++i)
                for (int ch = 0; ch < 2; ++ch)
                    out.setSample (ch, i, 0.2f * std::sin (0.03f * static_cast<float> (i)));
        }
        else
            return fail ("bad route");
        if (text.contains ("MUDO"))
            out.clear();
        std::cout << "[TIMING] ace_step.session.pre_dit_prepare_ms 1\n[TIMING] ace_step.session.diffusion_generate_ms 1\n[TIMING] ace_step.session.vae_decode_ms 1\n";
        const auto id = r.getProperty ("id", {}).toString();
        if (! write (juce::File (values["--out-dir"]).getChildFile (id + ".wav"), out))
            return fail ("cannot write");
        std::cout << "request_index=" << (number - 1) << "\nrequest_id=" << id << std::endl;
    }
    return 0;
}
