#include "singing/VocalTake.h"
#include "i18n/I18n.h"

#include <algorithm>
#include <cmath>

namespace amt::singing
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }
        juce::String str (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); }
        constexpr int maxListed = 8;

        juce::String list (const std::vector<std::string>& words)
        {
            juce::StringArray out;
            for (const auto& w : words)
                out.addIfNotAlreadyThere (u ("«") + str (w) + u ("»"));
            const int extra = out.size() - maxListed;
            if (extra > 0)
                out.removeRange (maxListed, extra);
            return out.joinIntoString (", ") + (extra > 0 ? u (" y ") + juce::String (extra) + u (" más") : juce::String());
        }

        juce::String noteName (int pitch) { return juce::MidiMessage::getMidiNoteName (pitch, true, true, 4); }
    }

    juce::String VocalPlan::describe (int maxSyllables) const
    {
        juce::String out;
        int syllable = -1, shown = 0;
        for (const auto& n : assignment.notes)
        {
            if (n.syllable != syllable)
            {
                if (++shown > maxSyllables)
                    return out + "...";
                syllable = n.syllable;
                const auto& s = lyrics.syllables[static_cast<size_t> (syllable)];
                out << (out.isEmpty() ? "" : s.startsWord ? "  " : u ("·")) << str (s.text);
                out << " (" << noteName (n.pitch) << ")";
            }
            else
                out = out.dropLastCharacters (1) + " " + noteName (n.pitch) + ")";
        }
        return out;
    }

    VocalPlan planVocal (const VocalSettings& settings, std::vector<MelodyNote> notes, const VoiceBank* bank)
    {
        VocalPlan plan;
        plan.settings = settings;
        plan.phonemes = bank != nullptr ? bank->phonemes() : builtinPhonemes();
        auto melody = singleVoice (std::move (notes));
        plan.melody = std::move (melody.notes);
        plan.lyrics = parseLyrics (settings.lyrics.toStdString(), settings.language, plan.phonemes,
                                   [] (const std::string& w) { return englishDictionary().find (w); });
        plan.assignment = assignLyrics (plan.lyrics, plan.melody);
        for (auto& n : plan.assignment.notes)
            n.pitch += settings.transpose;

        const auto& l = plan.lyrics;
        if (plan.melody.empty())
            plan.errors.add (u ("No hay notas que cantar."));
        if (! l.unknownWords.empty())
            plan.errors.add ((settings.language == Language::english
                                  ? u ("No están en el diccionario inglés: ") : u ("No se sabe leer: "))
                             + list (l.unknownWords) + u (". Escríbelas como suenan, o con sus fonemas entre corchetes."));
        if (! l.badPhonemes.empty())
            plan.errors.add (u ("Fonemas que la voz no tiene, o sin vocal: ") + list (l.badPhonemes) + ".");
        if (l.syllables.empty() && l.ok())
            plan.errors.add (u ("Falta la letra."));
        if (const int extra = l.notesNeeded() - static_cast<int> (plan.melody.size()); extra > 0 && ! plan.melody.empty())
        {
            auto text = u ("Sobra letra: hacen falta ") + juce::String (l.notesNeeded()) + u (" notas y la melodía tiene ")
                        + juce::String (plan.melody.size()) + ".";
            if (! l.possibleJoins.empty())
                text << u (" Puedes juntar vocales en una nota con «~»: ") << list (l.possibleJoins) << ".";
            plan.errors.add (text);
        }
        if (plan.assignment.notesWithoutLyrics > 0 && ! l.syllables.empty())
            plan.warnings.add (juce::String (plan.assignment.notesWithoutLyrics)
                               + u (" notas del final se quedan sin letra y no se cantan. Para alargar una sílaba a la nota siguiente, pon «_» detrás."));
        if (melody.chordNotesDropped > 0)
            plan.warnings.add (u ("Hay acordes: la voz canta solo la nota más aguda de cada uno."));
        if (melody.tooShortDropped > 0)
            plan.warnings.add (juce::String (melody.tooShortDropped) + u (" notas son demasiado cortas para cantarlas y se saltan."));

        const auto& voice = chiaki();
        int outside = 0, lowest = 127, highest = 0;
        for (const auto& n : plan.assignment.notes)
        {
            outside += n.pitch < voice.lowestPitch || n.pitch > voice.highestPitch ? 1 : 0;
            lowest = std::min (lowest, n.pitch);
            highest = std::max (highest, n.pitch);
        }
        if (outside > 0)
            plan.warnings.add (juce::String (outside) + u (" notas se salen de su tesitura (") + noteName (voice.lowestPitch) + " - "
                               + noteName (voice.highestPitch) + u ("; la melodía va de ") + noteName (lowest) + u (" a ") + noteName (highest)
                               + u ("): prueba a subir o bajar una octava."));
        return plan;
    }

    double SingOptions::curveAt (const std::vector<Point>& curve, double seconds) noexcept
    {
        if (curve.empty())
            return 0.0;
        if (seconds <= curve.front().seconds)
            return curve.front().value;
        for (std::size_t i = 1; i < curve.size(); ++i)
            if (seconds < curve[i].seconds)
                return curve[i - 1].value + (curve[i].value - curve[i - 1].value) * (seconds - curve[i - 1].seconds) / (curve[i].seconds - curve[i - 1].seconds);
        return curve.back().value;
    }

    juce::String singPlan (Singer& singer, const VocalPlan& plan, SungAudio& out, const std::function<bool (double)>& keepGoing)
    {
        if (! plan.ok())
            return plan.errors.joinIntoString ("\n");
        const auto phrases = buildPhrases (plan.assignment.notes, plan.lyrics, plan.phonemes);
        if (const auto error = singer.sing (phrases, plan.settings.sound, out, keepGoing); error.isNotEmpty())
            return error;

        // El silencio que se da a los modelos en los extremos taparía la toma de al lado
        const auto* data = out.audio.getReadPointer (0);
        const int length = out.audio.getNumSamples();
        const auto level = 0.003f * std::max (0.01f, out.audio.getMagnitude (0, length));
        int first = 0, last = length;
        while (first < last && std::abs (data[first]) < level)
            ++first;
        while (last > first && std::abs (data[last - 1]) < level)
            --last;
        const int margin = static_cast<int> (0.01 * voiceSampleRate);
        first = std::max (0, first - margin);
        last = std::min (length, last + margin);
        juce::AudioBuffer<float> trimmed (1, std::max (1, last - first));
        trimmed.clear();
        if (last > first)
            trimmed.copyFrom (0, 0, out.audio, 0, first, last - first);
        out.audio = std::move (trimmed);
        out.startSeconds += first / voiceSampleRate;
        return {};
    }

    // =====================================================================================
    juce::File vocalSidecar (const juce::File& audioFile) { return audioFile.withFileExtension (".amtvoz"); }

    namespace
    {
        juce::String writeVocalRecord (const juce::File& audioFile, const VocalPlan& plan, double origin)
        {
            const auto& voice = chiaki();
            auto* o = new juce::DynamicObject();
            const juce::var json (o);
            o->setProperty ("voice", voice.id);
            o->setProperty ("voice_version", voice.version);
            o->setProperty ("credit", voice.credit);
            o->setProperty ("lyrics", plan.settings.lyrics);
            o->setProperty ("language", languageCode (plan.settings.language));
            o->setProperty ("transpose", plan.settings.transpose);
            o->setProperty ("expression", plan.settings.sound.expression);
            o->setProperty ("breath", plan.settings.sound.breath);
            o->setProperty ("tension", plan.settings.sound.tension);
            o->setProperty ("gender", plan.settings.sound.gender);
            o->setProperty ("draft", plan.settings.sound.draft);
            const auto curve = [&o] (const char* key, const std::vector<SingOptions::Point>& points)
            {
                juce::Array<juce::var> list;
                for (const auto& p : points)
                    list.add (juce::Array<juce::var> { p.seconds, p.value });
                if (! list.isEmpty())
                    o->setProperty (key, list);
            };
            curve ("breath_curve", plan.settings.sound.breathCurve);
            curve ("tension_curve", plan.settings.sound.tensionCurve);
            o->setProperty ("origin", origin);
            juce::Array<juce::var> notes;
            for (const auto& n : plan.melody)
                notes.add (juce::Array<juce::var> { n.start, n.length, n.pitch });
            o->setProperty ("notes", notes);
            const auto file = vocalSidecar (audioFile);
            return file.replaceWithText (juce::JSON::toString (json), false, false, "\n") ? juce::String()
                                                                                         : u ("No se pudo guardar ") + file.getFullPathName();
        }

        double limited (const juce::var& json, const char* key, double lo, double hi, double otherwise)
        {
            const auto v = json.getProperty (key, otherwise);
            const double d = v.isDouble() || v.isInt() || v.isInt64() ? static_cast<double> (v) : otherwise;
            return std::isfinite (d) ? juce::jlimit (lo, hi, d) : otherwise;
        }
    }

    std::optional<VocalRecord> readVocalRecord (const juce::File& audioFile)
    {
        const auto file = vocalSidecar (audioFile);
        if (! file.existsAsFile() || file.getSize() > 8 * 1024 * 1024)
            return std::nullopt;
        const auto json = juce::JSON::parse (file);
        const auto* notes = json.getProperty ("notes", {}).getArray();
        VocalRecord r;
        if (notes == nullptr || ! languageFromCode (json.getProperty ("language", {}).toString().toStdString(), r.settings.language))
            return std::nullopt;
        for (const auto& n : *notes)
            if (const auto* values = n.getArray(); values != nullptr && values->size() == 3)
                r.melody.push_back ({ static_cast<double> ((*values)[0]), static_cast<double> ((*values)[1]), juce::jlimit (0, 127, static_cast<int> ((*values)[2])) });
        r.settings.lyrics = json.getProperty ("lyrics", {}).toString();
        r.settings.transpose = static_cast<int> (limited (json, "transpose", -36.0, 36.0, 0.0));
        r.settings.sound.expression = limited (json, "expression", 0.0, 100.0, 100.0);
        r.settings.sound.breath = limited (json, "breath", -100.0, 100.0, 0.0);
        r.settings.sound.tension = limited (json, "tension", -100.0, 100.0, 0.0);
        r.settings.sound.gender = limited (json, "gender", -100.0, 100.0, 0.0);
        r.settings.sound.draft = static_cast<bool> (json.getProperty ("draft", false));
        const auto curve = [&json] (const char* key, std::vector<SingOptions::Point>& points)
        {
            if (const auto* list = json.getProperty (key, {}).getArray())
                for (const auto& item : *list)
                    if (const auto* pair = item.getArray(); pair != nullptr && pair->size() == 2)
                        points.push_back ({ static_cast<double> ((*pair)[0]), juce::jlimit (-100.0, 100.0, static_cast<double> ((*pair)[1])) });
        };
        curve ("breath_curve", r.settings.sound.breathCurve);
        curve ("tension_curve", r.settings.sound.tensionCurve);
        r.origin = limited (json, "origin", -3600.0, 3600.0, 0.0);
        return r;
    }

    juce::String placeVocal (studio::StudioEngine& engine, int& trackIndex, const juce::String& name, const VocalPlan& plan,
                             const SungAudio& sung, std::int64_t melodyStart, std::vector<int> replacedClips)
    {
        const double rate = engine.getSampleRate();
        if (rate <= 0.0)
            return u ("No hay dispositivo de audio activo.");
        auto audio = studio::resample (sung.audio, voiceSampleRate, rate);
        const auto offset = static_cast<std::int64_t> (std::llround (sung.startSeconds * rate));
        auto position = melodyStart + offset;
        double origin = -static_cast<double> (offset) / rate;
        if (position < 0)
        {
            // La canción empieza cantando: las consonantes de antes de la primera nota no caben
            const int cut = static_cast<int> (std::min<std::int64_t> (-position, audio.getNumSamples() - 1));
            juce::AudioBuffer<float> rest (1, audio.getNumSamples() - cut);
            rest.copyFrom (0, 0, audio, 0, cut, rest.getNumSamples());
            rest.applyGainRamp (0, std::min (rest.getNumSamples(), 128), 0.0f, 1.0f);
            audio = std::move (rest);
            origin -= static_cast<double> (cut) / rate;
            position = 0;
        }

        // Lo cantado antes en el mismo sitio de esa pista: se sustituye
        if (juce::isPositiveAndBelow (trackIndex, engine.getNumTracks()) && ! plan.assignment.notes.empty())
        {
            const auto toSamples = [&] (double seconds) { return melodyStart + static_cast<std::int64_t> (std::llround (seconds * rate)); };
            const auto& last = plan.assignment.notes.back();
            const auto from = toSamples (plan.assignment.notes.front().start), to = toSamples (last.start + last.length);
            for (const auto& c : engine.getTrack (trackIndex).clips)
            {
                const auto data = engine.getClip (c.clipId);
                const auto shared = std::min (to, c.end()) - std::max (from, c.start);
                if (data != nullptr && shared * 2 > c.length && vocalSidecar (data->file).existsAsFile())
                    replacedClips.push_back (c.clipId);
            }
        }

        juce::File file;
        if (const auto error = engine.placeRenderedClip (trackIndex, name, audio, position, replacedClips, &file); error.isNotEmpty())
            return error;
        return writeVocalRecord (file, plan, origin);
    }

    std::vector<MelodyNote> melodyOfClip (const studio::StudioEngine& engine, int trackIndex, int clipIndex)
    {
        std::vector<MelodyNote> out;
        if (! juce::isPositiveAndBelow (trackIndex, engine.getNumTracks()))
            return out;
        const auto& clips = engine.getTrack (trackIndex).clips;
        if (! juce::isPositiveAndBelow (clipIndex, static_cast<int> (clips.size())))
            return out;
        const auto& placed = clips[static_cast<size_t> (clipIndex)];
        const auto clip = engine.getClip (placed.clipId);
        if (clip == nullptr || ! clip->isMidi() || clip->sampleRate <= 0.0)
            return out;
        const double from = static_cast<double> (placed.offset) / clip->sampleRate, length = static_cast<double> (placed.length) / clip->sampleRate;
        for (const auto& n : clip->midi->notes)
            if (n.start >= from - 1.0e-6 && n.start < from + length - 1.0e-6)
                out.push_back ({ std::max (0.0, n.start - from), std::min (n.length, from + length - n.start), n.pitch });
        return out;
    }
}
