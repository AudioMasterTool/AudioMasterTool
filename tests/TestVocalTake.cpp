// Voz cantada en el proyecto: plan de la letra, toma en su pista, ficha para volver a cantar e instalación de la voz.
#include "TestFramework.h"
#include "singing/VocalTake.h"
#include <juce_cryptography/juce_cryptography.h>
#include <cmath>

using namespace amt;
using namespace amt::singing;

namespace
{
    struct TempFolder
    {
        juce::File folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("amt_voz", "", false);
        TempFolder() { folder.createDirectory(); }
        ~TempFolder() { folder.deleteRecursively(); }
    };

    std::vector<MelodyNote> scale (int count, double from = 0.0)
    {
        std::vector<MelodyNote> out;
        for (int i = 0; i < count; ++i)
            out.push_back ({ from + i * 0.5, 0.5, 60 + i });
        return out;
    }

    VocalSettings lyrics (const char* text)
    {
        VocalSettings s;
        s.lyrics = juce::String::fromUTF8 (text);
        return s;
    }

    SungAudio tone (double start, double seconds)
    {
        SungAudio a;
        a.startSeconds = start;
        a.audio.setSize (1, static_cast<int> (seconds * voiceSampleRate));
        for (int i = 0; i < a.audio.getNumSamples(); ++i)
            a.audio.setSample (0, i, 0.3f * std::sin (0.05f * static_cast<float> (i)));
        return a;
    }
}

TEST_CASE ("Toma cantada: el plan avisa de lo que no encaja")
{
    auto plan = planVocal (lyrics ("la luna sola"), scale (5), nullptr);
    CHECK (plan.ok() && plan.warnings.isEmpty());
    CHECK (plan.describe() == juce::String::fromUTF8 ("la (C4)  lu (C#4)·na (D4)  so (D#4)·la (E4)"));
    CHECK (planVocal (lyrics ("la lu_na"), scale (4), nullptr).describe() == juce::String::fromUTF8 ("la (C4)  lu (C#4 D4)  na (D#4)"));

    plan = planVocal (lyrics ("te amo luna mia"), scale (4), nullptr);
    CHECK (! plan.ok());
    CHECK (plan.errors.joinIntoString (" ").contains ("te~a"));
    plan = planVocal (lyrics ("la"), scale (3), nullptr);
    CHECK (plan.ok() && plan.warnings.size() == 1);
    CHECK (! planVocal (lyrics (""), scale (3), nullptr).ok());
    CHECK (! planVocal (lyrics ("la"), {}, nullptr).ok());
    CHECK (! planVocal (lyrics ("la 25"), scale (3), nullptr).ok());

    auto s = lyrics ("la");
    s.transpose = 24;
    plan = planVocal (s, scale (1), nullptr);
    CHECK (plan.assignment.notes[0].pitch == 84 && plan.melody[0].pitch == 60);
    CHECK (plan.warnings.size() == 1);          // se sale de su tesitura
}

TEST_CASE ("Toma cantada: el diccionario inglés va en el programa")
{
    CHECK (englishDictionary().size() > 100000);
    CHECK (englishDictionary().find ("love") == "l ah v");
    CHECK (englishDictionary().find ("lov").empty() || englishDictionary().find ("lov") != "l ah v");
    auto s = lyrics ("Don't let me down tonight");
    s.language = Language::english;
    const auto plan = planVocal (s, scale (6), nullptr);
    CHECK (plan.ok() && plan.lyrics.syllables.size() == 6);
}

TEST_CASE ("Toma cantada: se coloca en su sitio, se sustituye al repetirla y no tapa la siguiente")
{
    TempFolder t;
    studio::StudioEngine e;
    e.prepare (48000.0, 512, 0, 2);
    REQUIRE (e.newProject (t.folder.getChildFile ("cancion")).isEmpty());
    const auto plan = planVocal (lyrics ("la luna"), scale (3), nullptr);

    int track = -1;
    const int before = e.getNumTracks();
    REQUIRE (placeVocal (e, track, "Voz", plan, tone (-0.1, 1.6), 96000).isEmpty());
    CHECK (track == before && e.getNumTracks() == before + 1);
    REQUIRE (e.getTrack (track).clips.size() == 1);
    CHECK_NEAR (e.getTrack (track).clips[0].start, 96000 - 4800, 2);

    // La frase siguiente, y otra vez la primera
    REQUIRE (placeVocal (e, track, "Voz", plan, tone (-0.1, 1.6), 96000 + 72000).isEmpty());
    REQUIRE (e.getTrack (track).clips.size() == 2);
    const int second = e.getTrack (track).clips[1].clipId;
    REQUIRE (placeVocal (e, track, "Voz", plan, tone (-0.1, 1.65), 96000).isEmpty());
    REQUIRE (e.getTrack (track).clips.size() == 2);
    CHECK (e.getTrack (track).clips[1].clipId == second);       // la de después, por encima
    CHECK (e.undo());
    CHECK (e.getTrack (track).clips.size() == 2);

    // Una pista MIDI no vale
    int midi = e.addTrack ("Notas", studio::TrackSource::midi, 0, false);
    CHECK (placeVocal (e, midi, "Voz", plan, tone (0.0, 1.0), 0).isNotEmpty());
}

TEST_CASE ("Toma cantada: al principio de la canción y la ficha para volver a cantarla")
{
    TempFolder t;
    studio::StudioEngine e;
    e.prepare (48000.0, 512, 0, 2);
    REQUIRE (e.newProject (t.folder.getChildFile ("cancion")).isEmpty());
    auto s = lyrics ("canci\xc3\xb3n");
    s.language = Language::spanishAmerican;
    s.transpose = -12;
    s.sound = { 70.0, 10.0, -20.0, 40.0, true };
    const auto plan = planVocal (s, scale (2), nullptr);
    int track = -1;
    REQUIRE (placeVocal (e, track, "Voz", plan, tone (-0.1, 1.2), 0).isEmpty());
    const auto placed = e.getTrack (track).clips[0];
    CHECK (placed.start == 0);
    const auto record = readVocalRecord (e.getClip (placed.clipId)->file);
    REQUIRE (record.has_value());
    CHECK_NEAR (record->origin, 0.0, 1.0e-4);
    CHECK (record->settings.lyrics == s.lyrics);
    CHECK (record->settings.language == s.language && record->settings.transpose == -12);
    CHECK_NEAR (record->settings.sound.gender, 40.0, 1.0e-9);
    CHECK (record->settings.sound.draft);
    REQUIRE (record->melody.size() == 2);
    CHECK (record->melody[1].pitch == 61);
    vocalSidecar (e.getClip (placed.clipId)->file).replaceWithText ("{ roto");
    CHECK (! readVocalRecord (e.getClip (placed.clipId)->file).has_value());
}

TEST_CASE ("Toma cantada: la melodía sale del trozo que suena de la toma MIDI")
{
    TempFolder t;
    studio::StudioEngine e;
    e.prepare (48000.0, 512, 0, 2);
    REQUIRE (e.newProject (t.folder.getChildFile ("cancion")).isEmpty());
    const int track = e.addTrack ("Notas", studio::TrackSource::midi, 0, false);
    const int clip = e.addMidiClip (track, 48000, 4 * 48000);
    studio::MidiSequence seq;
    seq.notes = { { 0.0, 0.5, 60, 100 }, { 1.0, 1.0, 62, 100 }, { 2.5, 1.5, 64, 100 } };
    seq.length = 4.0;
    REQUIRE (e.replaceClipMidi (track, e.getTrack (track).clips[static_cast<size_t> (clip)].clipId, seq, "x").isEmpty());
    REQUIRE (e.splitClip (track, 0, 48000 + 24000 + 12000));       // en 0,75 s
    const auto& clips = e.getTrack (track).clips;
    int right = clips[0].start > clips[1].start ? 0 : 1;
    const auto notes = melodyOfClip (e, track, right);
    REQUIRE (notes.size() == 2);
    CHECK_NEAR (notes[0].start, 0.25, 1.0e-4);
    CHECK (melodyOfClip (e, track, 9).empty());
}

TEST_CASE ("Voz: solo se instala la versión fijada, y nada a medias")
{
    TempFolder t;
    const auto zip = t.folder.getChildFile ("Chiaki.zip");
    const auto target = t.folder.getChildFile ("Voces").getChildFile ("chiaki");
    CHECK (installVoiceZip (chiaki(), zip, {}, target).isNotEmpty());           // no existe
    zip.replaceWithText ("esto no es la voz");
    CHECK (installVoiceZip (chiaki(), zip, {}, target).isNotEmpty());
    CHECK (! target.exists());

    // Con la huella correcta pero sin lo que tiene que llevar dentro
    juce::ZipFile::Builder builder;
    builder.addEntry (std::make_unique<juce::MemoryInputStream> ("x", 1, true), 0, "Chiaki/terms.txt", juce::Time());
    builder.addEntry (std::make_unique<juce::MemoryInputStream> ("x", 1, true), 0, "Chiaki/../../fuera.txt", juce::Time());
    zip.deleteFile();
    {
        juce::FileOutputStream out (zip);
        REQUIRE (builder.writeToStream (out, nullptr));
    }
    juce::FileInputStream in (zip);
    const auto hash = juce::SHA256 (in).toHexString();
    auto fake = chiaki();
    fake.sha256 = hash.toRawUTF8();
    CHECK (installVoiceZip (fake, zip, {}, target).isNotEmpty());
    CHECK (! target.exists());
    CHECK (! target.getSiblingFile ("chiaki.nueva").exists());
    CHECK (! t.folder.getChildFile ("fuera.txt").exists() && ! t.folder.getChildFile ("Voces").getChildFile ("fuera.txt").exists());

    juce::String error;
    CHECK (VoiceBank::open (t.folder, error) == nullptr && error.isNotEmpty());
}
