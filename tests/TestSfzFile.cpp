#include "TestFramework.h"

#include "instruments/Instrument.h"
#include "sfz/SfzFile.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <algorithm>
#include <cmath>

using namespace amt;

namespace
{
    /** Carpeta temporal con un WAV de un tono, borrada al terminar. */
    struct TestLibrary
    {
        juce::File folder = juce::File::createTempFile ("amt-sfz");

        TestLibrary() { folder.createDirectory(); }
        ~TestLibrary() { folder.deleteRecursively(); }

        void wav (const char* name, double frequency) const
        {
            const auto file = folder.getChildFile (juce::String::fromUTF8 (name));
            file.getParentDirectory().createDirectory();
            juce::AudioBuffer<float> audio (1, 44100);
            for (int i = 0; i < audio.getNumSamples(); ++i)
                audio.setSample (0, i, static_cast<float> (0.5 * std::sin (juce::MathConstants<double>::twoPi * frequency * i / 44100.0)));

            std::unique_ptr<juce::OutputStream> stream = file.createOutputStream();
            const auto writer = juce::WavAudioFormat().createWriterFor (stream, juce::AudioFormatWriterOptions{}
                .withSampleRate (44100.0).withNumChannels (1).withBitsPerSample (16));
            if (writer != nullptr)
                writer->writeFromAudioSampleBuffer (audio, 0, audio.getNumSamples());
        }

        std::string sfz (const char* name, const char* text) const
        {
            const auto file = folder.getChildFile (juce::String::fromUTF8 (name));
            file.getParentDirectory().createDirectory();
            file.replaceWithText (juce::String::fromUTF8 (text));
            return file.getFullPathName().toStdString();
        }
    };

    /** Frecuencia aproximada (cruces por cero) de lo que suena con una nota; 0 si no suena nada. */
    double frequencyOf (instruments::Instrument& instrument, int note)
    {
        instrument.allSoundOff();
        instrument.prepare (44100.0, 512);
        juce::AudioBuffer<float> block (2, 512);
        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::noteOn (1, note, 1.0f), 0);

        // Solo lo que sfizz tiene ya en memoria al cargar (8192 muestras): lo demás llega por otro hilo.
        int crossings = 0, counted = 0;
        float last = 0.0f, peak = 0.0f;
        for (int b = 0; b < 14; ++b)
        {
            block.clear();
            instrument.process (block, midi);
            midi.clear();
            if (b < 2)
                continue;
            for (int i = 0; i < 512; ++i)
            {
                const float v = block.getSample (0, i);
                peak = std::max (peak, std::abs (v));
                crossings += last <= 0.0f && v > 0.0f ? 1 : 0;
                last = v;
                ++counted;
            }
        }
        midi.addEvent (juce::MidiMessage::noteOff (1, note), 0);
        instrument.process (block, midi);
        return peak > 0.01f ? crossings * 44100.0 / counted : 0.0;
    }

    std::unique_ptr<instruments::Instrument> load (const std::string& path, juce::String& error)
    {
        return instruments::createSfzInstrument (juce::File (juce::String::fromUTF8 (path.c_str())), error);
    }

    const char* twoSounds =
        "<control> default_path=Muestras/ note_offset=2\n"
        "<group> lokey=34 hikey=34 pitch_keycenter=34 group_label=Bombo\n"
        "<region> sample=bombo.wav hivel=63\n"
        "<region> sample=bombo.wav lovel=64\n"
        "<group> lokey=46 hikey=70 pitch_keycenter=58\n"
        "<region> sample=nota.wav xfin_lokey=46 xfin_hikey=47\n";
}

TEST_CASE ("SFZ: notas en número y con nombre")
{
    CHECK (sfzfile::noteFromText ("60") == 60);
    CHECK (sfzfile::noteFromText ("c4") == 60);
    CHECK (sfzfile::noteFromText ("F#3") == 54);
    CHECK (sfzfile::noteFromText ("bb2") == 46);
    CHECK (sfzfile::noteFromText ("c-1") == 0);
    CHECK (sfzfile::noteFromText ("-1") == -1);
    CHECK (sfzfile::noteFromText ("") == -1);
    CHECK (sfzfile::noteFromText ("sample") == -1);
}

TEST_CASE ("SFZ: zonas, herencia, note_offset y agrupación en sonidos")
{
    TestLibrary lib;
    lib.wav ("Muestras/bombo.wav", 100.0);
    lib.wav ("Muestras/nota.wav", 440.0);
    const auto path = lib.sfz ("Prueba ñ.sfz", twoSounds);

    sfzfile::Document d;
    sfzfile::FileCache cache;
    REQUIRE (sfzfile::read (path, d, cache));
    REQUIRE (d.zones.size() == 3);
    CHECK (d.availableZones() == 3);
    CHECK (d.zones[0].low == 36 && d.zones[0].high == 36 && d.zones[0].root == 36);
    CHECK (d.zones[2].low == 48 && d.zones[2].high == 72 && d.zones[2].root == 60);

    const auto sounds = sfzfile::groupSounds (d);
    REQUIRE (sounds.size() == 2);
    CHECK (sounds[0].name == "Bombo");
    CHECK (sounds[0].zones.size() == 2);
    CHECK (sounds[1].name == "nota");
}

TEST_CASE ("SFZ: el nombre de un sonido sale de lo que tienen en común sus muestras")
{
    sfzfile::Document d;
    const auto add = [&d] (const char* sample, int key)
    {
        sfzfile::Zone z;
        z.sample = sample;
        z.low = z.high = z.root = key;
        d.zones.push_back (z);
    };
    add ("Kit/Caja_Clara_v1.wav", 38);
    add ("Kit/Caja_Clara_v2.wav", 38);
    add ("Kit/Tom 1.wav", 41);
    add ("a.wav", 50);
    add ("b.wav", 50);
    add ("*sine", 60);

    const auto sounds = sfzfile::groupSounds (d);
    REQUIRE (sounds.size() == 4);
    CHECK (sounds[0].name == "Caja Clara");
    CHECK (sounds[1].name == "Tom 1");
    CHECK (sounds[2].name == "a");
    CHECK (sounds[3].name == "*sine");
}

TEST_CASE ("SFZ: una pieza de otro archivo no encuentra sus muestras y el error lo explica")
{
    TestLibrary lib;
    lib.wav ("Samples/a/uno.wav", 440.0);
    const auto part = lib.sfz ("Programs/pieza.sfz", "<region> sample=a\\uno.wav key=60\n");
    const auto settings = lib.sfz ("Programs/ajustes.sfz", "<global> ampeg_release=0.1\n");
    const auto main = lib.sfz ("Programs/principal.sfz",
                               "<control> default_path=$sample_dir/\n#include \"ajustes.sfz\"\n#include \"pieza.sfz\"\n");
    // Como en los bancos de ARIA: la carpeta de muestras solo está escrita aquí.
    lib.sfz ("Prueba.bank.xml", "<AriaBank>\n<!-- <Define name=\"$sample_dir\" value=\"../No\"/> -->\n"
                                "<Define name=\"$sample_dir\" value=\"../Samples\"/>\n"
                                "<AriaProgram name=\"Otro\"><Define name=\"$sample_dir\" value=\"../Mal\"/>"
                                "<AriaElement path=\"Programs/otro.sfz\"/></AriaProgram></AriaBank>\n");

    sfzfile::Document d;
    sfzfile::FileCache cache;
    REQUIRE (sfzfile::read (part, d, cache));
    CHECK (d.zones.size() == 1);
    CHECK (d.availableZones() == 0);
    CHECK (d.missingSamples().size() == 1);

    REQUIRE (sfzfile::read (main, d, cache));
    CHECK (d.includes.size() == 2);
    CHECK (std::any_of (d.includes.begin(), d.includes.end(), [&] (const std::string& i)
    {
        return sfzfile::comparablePath (i) == sfzfile::comparablePath (part);
    }));

    juce::String error;
    CHECK (load (part, error) == nullptr);
    CHECK (error.contains ("a/uno.wav"));
    CHECK (load (settings, error) == nullptr);
    CHECK (error.isNotEmpty());

    error.clear();
    const auto instrument = load (main, error);
    REQUIRE (instrument != nullptr);
    CHECK (std::abs (frequencyOf (*instrument, 60) - 440.0) < 10.0);
}

TEST_CASE ("SFZ: las teclas cambiadas suenan donde se pide y con su tono, sin tocar el original")
{
    TestLibrary lib;
    lib.wav ("Muestras/bombo.wav", 100.0);
    lib.wav ("Muestras/nota.wav", 440.0);
    const auto path = lib.sfz ("kit.sfz", twoSounds);
    const auto before = juce::File (juce::String::fromUTF8 (path.c_str())).loadFileAsString();

    juce::String error;
    auto instrument = load (path, error);
    REQUIRE (instrument != nullptr);
    CHECK (std::abs (frequencyOf (*instrument, 36) - 100.0) < 10.0);
    CHECK (std::abs (frequencyOf (*instrument, 60) - 440.0) < 10.0);
    CHECK (frequencyOf (*instrument, 90) < 1.0);

    // El bombo pasa a la tecla 90 con el mismo tono; la nota, una octava arriba.
    std::vector<sfzfile::KeyChange> changes;
    for (const int zone : { 0, 1 })
        changes.push_back ({ zone, "Muestras/bombo.wav", 90, 90, 90, false, true, 0 });
    changes.push_back ({ 2, "Muestras/nota.wav", 60, 84, 72, false, true, 0 });

    const juce::File changesFile (juce::String::fromUTF8 (sfzfile::changesFileFor (path).c_str()));
    changesFile.replaceWithText (juce::String::fromUTF8 (sfzfile::changesToText (changes).c_str()));

    instrument = load (path, error);
    REQUIRE (instrument != nullptr);
    CHECK (frequencyOf (*instrument, 36) < 1.0);
    CHECK (std::abs (frequencyOf (*instrument, 90) - 100.0) < 10.0);
    CHECK (frequencyOf (*instrument, 50) < 1.0);
    CHECK (std::abs (frequencyOf (*instrument, 72) - 440.0) < 10.0);
    CHECK (std::abs (frequencyOf (*instrument, 62) - 440.0 * std::pow (2.0, -10.0 / 12.0)) < 10.0);   // el fundido por tecla también se movió

    // Sin tecla, y un cambio hecho para otra muestra (el SFZ cambió): se ignora.
    changes.resize (2);
    changes[0].onKeyboard = changes[1].onKeyboard = false;
    changes.push_back ({ 2, "Muestras/otra.wav", 0, 0, 0, false, true, 0 });
    changesFile.replaceWithText (juce::String::fromUTF8 (sfzfile::changesToText (changes).c_str()));
    instrument = load (path, error);
    REQUIRE (instrument != nullptr);
    CHECK (frequencyOf (*instrument, 90) < 1.0);
    CHECK (frequencyOf (*instrument, 36) < 1.0);
    CHECK (std::abs (frequencyOf (*instrument, 60) - 440.0) < 10.0);

    // Sin el archivo de cambios vuelve a ser el de siempre.
    changesFile.deleteFile();
    instrument = load (path, error);
    REQUIRE (instrument != nullptr);
    CHECK (std::abs (frequencyOf (*instrument, 36) - 100.0) < 10.0);
    CHECK (juce::File (juce::String::fromUTF8 (path.c_str())).loadFileAsString() == before);
}

TEST_CASE ("SFZ: archivo de cambios, ida y vuelta y textos dañados")
{
    const std::vector<sfzfile::KeyChange> changes { { 3, "a b/ñ 1.wav", 10, 20, 15, false, true, 0 },
                                                    { 4, "x.wav", 0, 127, 60, true, false, -5 } };
    std::vector<sfzfile::KeyChange> back;
    REQUIRE (sfzfile::changesFromText (sfzfile::changesToText (changes), back));
    REQUIRE (back.size() == 2);
    CHECK (back[0].sample == "a b/ñ 1.wav" && back[0].low == 10 && back[0].high == 20 && back[0].root == 15 && ! back[0].keepRoot);
    CHECK (back[1].keepRoot && ! back[1].onKeyboard && back[1].transpose == -5);

    CHECK (! sfzfile::changesFromText ("", back));
    CHECK (! sfzfile::changesFromText ("otra cosa\n1 2 3\n", back));
    CHECK (! sfzfile::changesFromText ("AudioMasterTool teclas 1\n0 50 40 60 1 0 x.wav\n", back));
    CHECK (! sfzfile::changesFromText ("AudioMasterTool teclas 1\n0 a\n", back));
}

TEST_CASE ("SFZ: un controlador fuera del límite de sfizz no cierra el programa")
{
    TestLibrary lib;
    lib.wav ("nota.wav", 440.0);
    juce::String error;
    const auto path = lib.sfz ("cc.sfz", "<control> set_hdcc512=0.5 set_cc512=64 label_cc512=X set_hdcc511=1\n"
                                         "<region> sample=nota.wav gain_cc512=6 locc512=0 amplitude_oncc512=50 cutoff_cc512=100 fil_type=lpf_2p cutoff=9000 start_locc512=1 volume_oncc512=3 delay_cc512=0.1\n");
    const auto instrument = load (path, error);
    REQUIRE (instrument != nullptr);
    CHECK (std::abs (frequencyOf (*instrument, 60) - 440.0) < 10.0);
}

// ---------------------------------------------------------------------------------------------
// Controladores propios de cada nota (131 a 137), valores iniciales y variables varNN
// ---------------------------------------------------------------------------------------------
namespace
{
    struct Heard { double level = 0.0; double brightness = 0.0; };     // dB y frecuencia media (Hz) aproximada

    /** Toca una nota que empieza en mitad de un bloque (como en el estudio) y mide de 'fromBlock' en adelante. */
    Heard hear (instruments::Instrument& instrument, int note, int velocity, int releaseVelocity = -1)
    {
        juce::AudioBuffer<float> block (2, 512);
        juce::MidiBuffer midi;
        double energy = 1.0e-12, slope = 0.0;
        float last = 0.0f;
        for (int b = 0; b < 40; ++b)
        {
            midi.clear();
            if (b == 1)
                midi.addEvent (juce::MidiMessage::noteOn (1, note, static_cast<juce::uint8> (velocity)), 300);
            if (b == (releaseVelocity >= 0 ? 4 : 16))
                midi.addEvent (juce::MidiMessage::noteOff (1, note, static_cast<juce::uint8> (std::max (0, releaseVelocity))), 100);
            block.clear();
            instrument.process (block, midi);
            for (int i = 0; i < 512 && b >= 6 && b < 14; ++i)
            {
                const float x = block.getSample (0, i);
                energy += static_cast<double> (x) * x;
                slope += static_cast<double> (x - last) * (x - last);
                last = x;
            }
        }
        instrument.allSoundOff();
        return { 10.0 * std::log10 (energy / (8 * 512)), std::sqrt (slope / energy) * 48000.0 / juce::MathConstants<double>::twoPi };
    }

    std::unique_ptr<instruments::Instrument> loadText (const TestLibrary& lib, const char* text)
    {
        juce::String error;
        auto instrument = load (lib.sfz ("prueba.sfz", text), error);
        if (instrument != nullptr)
            instrument->prepare (48000.0, 512);
        return instrument;
    }

    #define TODAS "<region> sample=*saw lokey=0 hikey=127 amp_veltrack=0 pitch_keytrack=0 ampeg_release=0.01 "
}

TEST_CASE ("SFZ: el volumen que depende de cc131 (fuerza) usa la de cada nota, también la primera")
{
    TestLibrary lib;
    // A mano, en una envolvente flexible, en una dinámica y en una curva invertida (como el MTG Tenor Sax)
    for (const char* text : { TODAS "volume=-40 volume_oncc131=30\n",
                              TODAS "eg01_ampeg=1 eg01_time1=0.001 eg01_level1=0.05 eg01_level1_oncc131=0.95 eg01_time2=9 eg01_level2=0.05 eg01_level2_oncc131=0.95 eg01_sustain=2\n",
                              TODAS "ampeg_dynamic=1 ampeg_decay=0.001 ampeg_sustain=5 ampeg_sustain_oncc131=95\n",
                              TODAS "ampeg_attack_oncc131=3 ampeg_attack_curvecc131=8\n<curve> curve_index=8 v000=1 v127=0\n" })
    {
        auto instrument = loadText (lib, text);
        REQUIRE (instrument != nullptr);
        const double loud = hear (*instrument, 60, 127).level, soft = hear (*instrument, 60, 15).level;
        const double loudAgain = hear (*instrument, 60, 127).level;
        CHECK (loud > soft + 10.0);
        CHECK_NEAR (loudAgain, loud, 0.5);
    }
}

TEST_CASE ("SFZ: el filtro que depende de cc133 (número de nota) se abre con la altura")
{
    TestLibrary lib;
    for (const char* text : { TODAS "cutoff=150 fil_type=lpf_2p cutoff_oncc133=8000\n",
                              TODAS "cutoff=150 fil_type=lpf_2p var02_cutoff=8000 var02_mod=mult var02_oncc133=1 var02_oncc90=1\n<control> set_cc90=127\n" })
    {
        auto instrument = loadText (lib, text);
        REQUIRE (instrument != nullptr);
        const double low = hear (*instrument, 24, 100).brightness, high = hear (*instrument, 108, 100).brightness;
        CHECK (high > low * 2.0);
    }
}

TEST_CASE ("SFZ: variables varNN sumadas, multiplicadas, con curva y con dos notas a la vez")
{
    TestLibrary lib;
    const double base = hear (*loadText (lib, TODAS "volume=-20\n"), 60, 127).level;
    // Suma: 1·cc20 + 0,5·cc21 = 1,5 -> +15 dB
    CHECK_NEAR (hear (*loadText (lib, "<control> set_cc20=127 set_cc21=127\n" TODAS "volume=-20 var01_mod=add var01_oncc20=1 var01_oncc21=0.5 var01_volume=10\n"), 60, 127).level, base + 15.0, 0.2);
    // Producto: 1 · 0,25 = 0,25 -> +2,5 dB
    CHECK_NEAR (hear (*loadText (lib, "<control> set_cc20=127 set_hdcc21=0.25\n" TODAS "volume=-20 var01_mod=mult var01_oncc20=1 var01_oncc21=1 var01_volume=10\n"), 60, 127).level, base + 2.5, 0.2);
    // Curva invertida (la 2 de ARIA): un controlador a 0 vale 1
    CHECK_NEAR (hear (*loadText (lib, TODAS "volume=-20 var01_oncc22=1 var01_curvecc22=2 var01_volume=10\n"), 60, 127).level, base + 10.0, 0.2);
    // Sin controladores, la variable vale 0
    CHECK_NEAR (hear (*loadText (lib, TODAS "volume=-20 var01_volume=10\n"), 60, 127).level, base, 0.2);
}

TEST_CASE ("SFZ: al soltar, cc131 es la fuerza de esa nota y cc132 la velocidad con que se suelta")
{
    TestLibrary lib;
    const auto onLevel = [&lib] (const char* text, int on, int off)
    {
        return hear (*loadText (lib, text), 60, on, off).level;
    };
    const char* byPress = "<region> sample=*silence lokey=0 hikey=127\n<region> sample=*saw trigger=release lokey=0 hikey=127 amp_veltrack=0 volume=-40 volume_oncc131=30\n";
    const char* byRelease = "<region> sample=*silence lokey=0 hikey=127\n<region> sample=*saw trigger=release lokey=0 hikey=127 amp_veltrack=0 volume=-40 volume_oncc132=30\n";
    CHECK (onLevel (byPress, 127, 20) > onLevel (byPress, 20, 127) + 15.0);
    CHECK (onLevel (byRelease, 20, 127) > onLevel (byRelease, 127, 20) + 15.0);
}

TEST_CASE ("SFZ: cc134 (otra nota pisada), cc135 y cc136 (al azar) y cc137 (alterna)")
{
    TestLibrary lib;
    // 137 vale 0 y 1 una nota sí y otra no
    auto alternate = loadText (lib, TODAS "volume=-40 volume_oncc137=30\n");
    REQUIRE (alternate != nullptr);
    const double a = hear (*alternate, 60, 100).level, b = hear (*alternate, 60, 100).level, c = hear (*alternate, 60, 100).level;
    CHECK_NEAR (std::abs (a - b), 30.0, 0.5);
    CHECK_NEAR (a, c, 0.5);

    // 135: de 0 a 1; 136: de -1 a 1. Cambian de una nota a otra
    for (const bool bipolar : { false, true })
    {
        auto random = loadText (lib, bipolar ? TODAS "volume=-30 volume_oncc136=20\n" : TODAS "volume=-30 volume_oncc135=20\n");
        REQUIRE (random != nullptr);
        double lowest = 200.0, highest = -200.0;
        for (int i = 0; i < 24; ++i)
        {
            const double level = hear (*random, 60, 100).level;
            lowest = std::min (lowest, level);
            highest = std::max (highest, level);
        }
        CHECK (highest - lowest > (bipolar ? 20.0 : 10.0));
        CHECK (highest - lowest < (bipolar ? 40.5 : 20.5));
    }

    // 134: 0 si no hay otra nota pisada; 1 si la hay
    auto gate = loadText (lib, "<region> sample=*saw key=60 amp_veltrack=0 volume=-40 volume_oncc134=30\n<region> sample=*silence key=40\n");
    REQUIRE (gate != nullptr);
    const double alone = hear (*gate, 60, 100).level;
    juce::AudioBuffer<float> block (2, 512);
    juce::MidiBuffer held;
    held.addEvent (juce::MidiMessage::noteOn (1, 40, 1.0f), 10);
    gate->process (block, held);
    CHECK_NEAR (hear (*gate, 60, 100).level - alone, 30.0, 0.5);
}
