// Caja de ritmos: muestras propias en los carriles.
#include "TestFramework.h"
#include "drums/DrumEngine.h"

#include <cmath>
#include <numbers>

using namespace amt;

namespace
{
    constexpr double rate = 48000.0;

    struct Folder
    {
        juce::File dir = juce::File::createTempFile ("amt-caja");
        Folder() { dir.createDirectory(); }
        ~Folder() { dir.deleteRecursively(); }

        /** Izquierda, un seno de 'hz'; derecha (si es estéreo), silencio. */
        juce::File wav (const char* name, double fileRate, int channels, double seconds, double hz = 500.0) const
        {
            juce::AudioBuffer<float> b (channels, static_cast<int> (seconds * fileRate));
            b.clear();
            for (int i = 0; i < b.getNumSamples(); ++i)
                b.setSample (0, i, 0.5f * static_cast<float> (std::sin (2.0 * std::numbers::pi * hz * i / fileRate)));
            const auto file = dir.getChildFile (juce::String::fromUTF8 (name));
            juce::WavAudioFormat format;
            std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (file);
            auto writer = format.createWriterFor (stream, juce::AudioFormatWriterOptions{}.withSampleRate (fileRate).withNumChannels (channels).withBitsPerSample (24));
            if (writer != nullptr)
                writer->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
            return file;
        }
    };

    /** Lo que suena al tocar un carril. */
    juce::AudioBuffer<float> play (drums::DrumEngine& e, int lane, int samples = 48000)
    {
        juce::AudioBuffer<float> out (2, samples);
        e.audition (lane, 127);
        for (int pos = 0; pos < samples; pos += 512)
            e.process (out.getWritePointer (0, pos), out.getWritePointer (1, pos), std::min (512, samples - pos), {});
        return out;
    }

    int crossings (const juce::AudioBuffer<float>& b, int from, int to)
    {
        int n = 0;
        for (int i = from + 1; i < to; ++i)
            n += b.getSample (0, i - 1) < 0.0f && b.getSample (0, i) >= 0.0f ? 1 : 0;
        return n;
    }
}

TEST_CASE ("Caja de ritmos: una muestra propia suena a su tono y en estéreo, sea cual sea su frecuencia")
{
    Folder folder;
    drums::DrumEngine e;
    e.prepare (rate, 512);
    for (const double fileRate : { 44100.0, 48000.0, 96000.0 })
    {
        REQUIRE (e.setLaneSample (2, folder.wav ("caja ñ.wav", fileRate, 2, 0.5)).isEmpty());
        const auto out = play (e, 2);
        CHECK (std::abs (crossings (out, 2400, 21600) - 200) <= 1);          // 500 Hz durante 0,4 s
        CHECK (out.getMagnitude (0, 0, 24000) > 0.1f);
        CHECK (out.getMagnitude (1, 0, 48000) < 1.0e-6f);
        CHECK (out.getMagnitude (0, 24200, 20000) < 1.0e-6f);                 // dura lo que dura
    }
    // Otra frecuencia en la tarjeta: se vuelve a preparar
    e.prepare (44100.0, 512);
    CHECK (std::abs (crossings (play (e, 2), 2205, 19845) - 200) <= 1);

    // Mono: igual por los dos lados
    REQUIRE (e.setLaneSample (2, folder.wav ("mono.wav", 44100.0, 1, 0.2)).isEmpty());
    const auto mono = play (e, 2);
    CHECK (mono.getMagnitude (0, 0, 8000) > 0.1f && std::abs (mono.getMagnitude (0, 0, 8000) - mono.getMagnitude (1, 0, 8000)) < 1.0e-6f);
}

TEST_CASE ("Caja de ritmos: las muestras se guardan con el ritmo y, si faltan, suena el kit")
{
    Folder folder;
    const auto file = folder.wav ("bombo.wav", 48000.0, 1, 0.3);
    drums::DrumEngine e;
    e.prepare (rate, 512);
    const auto kit = play (e, 0);
    REQUIRE (e.setLaneSample (0, file).isEmpty());
    const auto own = play (e, 0);
    const auto xml = e.createXml();

    drums::DrumEngine other;
    other.prepare (rate, 512);
    REQUIRE (other.restoreFromXml (*xml).isEmpty());
    CHECK (other.getMissingSamples().isEmpty());
    const auto again = play (other, 0);
    float difference = 0.0f;
    for (int i = 0; i < own.getNumSamples(); ++i)
        difference = std::max (difference, std::abs (own.getSample (0, i) - again.getSample (0, i)));
    CHECK (difference < 1.0e-6f);

    // Sin el archivo no se pierde el dato, avisa y suena algo
    file.deleteFile();
    drums::DrumEngine third;
    third.prepare (rate, 512);
    REQUIRE (third.restoreFromXml (*xml).isEmpty());
    CHECK (third.getMissingSamples() == juce::StringArray ("bombo.wav"));
    CHECK (third.getLanesWithoutSample() == juce::Array<int> (0));
    CHECK (std::abs (play (third, 0).getMagnitude (0, 48000) - kit.getMagnitude (0, 48000)) < 0.01f);
    CHECK (third.createXml()->getChildByName ("LANE")->getStringAttribute ("sample").endsWith ("bombo.wav"));

    // Quitarla devuelve el sonido del kit
    CHECK (e.setLaneSample (0, {}).isEmpty());
    CHECK (e.getSong().lanes[0].sample.empty());
    CHECK (std::abs (play (e, 0).getMagnitude (0, 48000) - kit.getMagnitude (0, 48000)) < 0.01f);
}

TEST_CASE ("Caja de ritmos: lo que no es audio, o dura demasiado, se rechaza sin cambiar nada")
{
    Folder folder;
    drums::DrumEngine e;
    e.prepare (rate, 512);
    const auto good = folder.wav ("bien.wav", 48000.0, 1, 0.1);
    REQUIRE (e.setLaneSample (1, good).isEmpty());
    const auto text = folder.dir.getChildFile ("texto.wav");
    text.replaceWithText ("esto no es audio");
    CHECK (e.setLaneSample (1, text).isNotEmpty());
    CHECK (e.setLaneSample (1, folder.dir.getChildFile ("no existe.wav")).isNotEmpty());
    CHECK (e.setLaneSample (1, folder.wav ("largo.wav", 8000.0, 1, 31.0)).isNotEmpty());
    CHECK (e.getSong().lanes[1].sample == good.getFullPathName().toStdString());
}

TEST_CASE ("Caja de ritmos: con un instrumento elegido, el carril con muestra sigue sonando con la suya")
{
    Folder folder;
    drums::DrumEngine e;
    e.prepare (rate, 512);
    REQUIRE (e.setLaneSample (3, folder.wav ("palmas.wav", 48000.0, 2, 0.5)).isEmpty());
    e.setInstrument (instruments::createBuiltinDrumKit()).reset();
    const auto own = play (e, 3);
    CHECK (own.getMagnitude (0, 0, 24000) > 0.1f && own.getMagnitude (1, 0, 48000) < 1.0e-6f);
    CHECK (play (e, 0).getMagnitude (1, 0, 48000) > 0.01f);      // los demás, con el instrumento

    // Y también al exportar
    drums::Song song = e.getSong();
    for (auto& p : song.patterns)
        p.clear();
    song.patterns[0].set (3, 0, 127);
    song.currentPattern = 0;
    e.setSong (song);
    juce::AudioBuffer<float> out;
    REQUIRE (e.renderOffline (out, rate, 1, {}).isEmpty());
    CHECK (out.getMagnitude (0, 0, 24000) > 0.1f && out.getMagnitude (1, 0, out.getNumSamples()) < 1.0e-6f);
}
