#include "score/ScoreFiles.h"
#include "library/PortablePath.h"
#include "i18n/I18n.h"

#include "score/MidiFile.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

namespace amt::score
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }
        juce::String s8 (const std::string& s) { return juce::String::fromUTF8 (s.c_str()); }
        std::string toStd (const juce::String& s) { return s.toStdString(); }

        constexpr const char* stepNames = "CDEFGAB";
        constexpr const char* typeNames[numNoteValues] = { "whole", "half", "quarter", "eighth", "16th", "32nd", "64th" };

        juce::XmlElement* child (juce::XmlElement& parent, const juce::String& name, const juce::String& text = {})
        {
            auto* e = parent.createNewChildElement (name);
            if (text.isNotEmpty())
                e->addTextElement (text);
            return e;
        }

        juce::String clefSign (Clef c, int& line, int& octave)
        {
            octave = 0;
            switch (c)
            {
                case Clef::treble:     line = 2; return "G";
                case Clef::treble8vb:  line = 2; octave = -1; return "G";
                case Clef::bass:       line = 4; return "F";
                case Clef::alto:       line = 3; return "C";
                case Clef::tenor:      line = 4; return "C";
                case Clef::percussion: line = 3; return "percussion";
                case Clef::tab:        line = 5; return "TAB";
            }
            line = 2;
            return "G";
        }

        // ---- Cifrado: texto <-> root + kind -------------------------------------------------
        struct KindMap { const char* suffix; const char* kind; };
        constexpr KindMap kinds[] = {
            { "maj7", "major-seventh" }, { "m7b5", "half-diminished" }, { "dim7", "diminished-seventh" },
            { "m7", "minor-seventh" }, { "m6", "minor-sixth" }, { "m9", "minor-ninth" }, { "sus4", "suspended-fourth" },
            { "sus2", "suspended-second" }, { "dim", "diminished" }, { "aug", "augmented" }, { "7", "dominant" },
            { "9", "dominant-ninth" }, { "6", "major-sixth" }, { "m", "minor" }, { "", "major" },
        };

        void writeHarmony (juce::XmlElement& measure, const std::string& text, int offset)
        {
            auto* h = child (measure, "harmony");
            const auto t = s8 (text);
            if (t.isEmpty() || juce::String ("ABCDEFG").indexOfChar (juce::CharacterFunctions::toUpperCase (t[0])) < 0)
            {
                auto* root = child (*h, "root");
                child (*root, "root-step", "C");
                child (*h, "kind", "none")->setAttribute ("text", t);
            }
            else
            {
                int i = 1;
                int alter = 0;
                while (i < t.length() && (t[i] == '#' || t[i] == 'b' || t[i] == 0x266f || t[i] == 0x266d))
                {
                    alter += (t[i] == '#' || t[i] == 0x266f) ? 1 : -1;
                    ++i;
                }
                auto rest = t.substring (i);
                juce::String bass;
                if (rest.containsChar ('/'))
                {
                    bass = rest.fromLastOccurrenceOf ("/", false, false);
                    rest = rest.upToLastOccurrenceOf ("/", false, false);
                }
                auto* root = child (*h, "root");
                child (*root, "root-step", juce::String::charToString (juce::CharacterFunctions::toUpperCase (t[0])));
                if (alter != 0)
                    child (*root, "root-alter", juce::String (alter));
                juce::String kind = "other";
                for (const auto& k : kinds)
                    if (rest == u (k.suffix))
                    {
                        kind = k.kind;
                        break;
                    }
                child (*h, "kind", kind)->setAttribute ("text", rest);
                if (bass.isNotEmpty() && juce::String ("ABCDEFG").indexOfChar (juce::CharacterFunctions::toUpperCase (bass[0])) >= 0)
                {
                    auto* b = child (*h, "bass");
                    child (*b, "bass-step", juce::String::charToString (juce::CharacterFunctions::toUpperCase (bass[0])));
                    int ba = 0;
                    for (int k = 1; k < bass.length(); ++k)
                        ba += bass[k] == '#' ? 1 : bass[k] == 'b' ? -1 : 0;
                    if (ba != 0)
                        child (*b, "bass-alter", juce::String (ba));
                }
            }
            if (offset > 0)
                child (*h, "offset", juce::String (offset));
        }

        std::string readHarmony (const juce::XmlElement& h)
        {
            juce::String text;
            if (auto* root = h.getChildByName ("root"))
            {
                text = root->getChildElementAllSubText ("root-step", {}).trim();
                const int alter = juce::roundToInt (root->getChildElementAllSubText ("root-alter", "0").getDoubleValue());
                for (int i = 0; i < std::abs (alter); ++i)
                    text << (alter > 0 ? "#" : "b");
            }
            if (auto* kind = h.getChildByName ("kind"))
            {
                const auto value = kind->getAllSubText().trim();
                if (kind->hasAttribute ("text"))
                    text << kind->getStringAttribute ("text");
                else
                    for (const auto& k : kinds)
                        if (value == k.kind)
                        {
                            text << k.suffix;
                            break;
                        }
                if (value == "none")
                    text = kind->getStringAttribute ("text");
            }
            if (auto* bass = h.getChildByName ("bass"))
            {
                text << "/" << bass->getChildElementAllSubText ("bass-step", {}).trim();
                const int alter = juce::roundToInt (bass->getChildElementAllSubText ("bass-alter", "0").getDoubleValue());
                for (int i = 0; i < std::abs (alter); ++i)
                    text << (alter > 0 ? "#" : "b");
            }
            return toStd (text.trim());
        }

        juce::String partId (int p) { return "P" + juce::String (p + 1); }

        void misc (juce::XmlElement& parent, const juce::String& name, const juce::String& value)
        {
            child (parent, "miscellaneous-field", value)->setAttribute ("name", name);
        }
    }

    // =====================================================================================
    juce::String toMusicXml (const Score& score)
    {
        juce::XmlElement root ("score-partwise");
        root.setAttribute ("version", "4.0");

        auto* work = child (root, "work");
        child (*work, "work-title", s8 (score.title));

        auto* ident = child (root, "identification");
        if (! score.composer.empty())
            child (*ident, "creator", s8 (score.composer))->setAttribute ("type", "composer");
        auto* encoding = child (*ident, "encoding");
        child (*encoding, "software", "AudioMasterTool");
        child (*encoding, "encoding-date", juce::Time::getCurrentTime().formatted ("%Y-%m-%d"));
        auto* miscellaneous = child (*ident, "miscellaneous");
        misc (*miscellaneous, "amt-format", "1");
        for (int p = 0; p < static_cast<int> (score.parts.size()); ++p)
        {
            const auto& part = score.parts[static_cast<size_t> (p)];
            const auto prefix = "amt-part-" + juce::String (p + 1) + "-";
            if (! part.instrumentKind.empty())
            {
                misc (*miscellaneous, prefix + "instrument-kind", s8 (part.instrumentKind));
                misc (*miscellaneous, prefix + "instrument-location", library::portable::toPortable (s8 (part.instrumentLocation)));
                misc (*miscellaneous, prefix + "instrument-name", s8 (part.instrumentName));
            }
            misc (*miscellaneous, prefix + "volume", juce::String (part.volume, 3));
            misc (*miscellaneous, prefix + "pan", juce::String (part.pan, 3));
            misc (*miscellaneous, prefix + "mute", part.mute ? "1" : "0");
            misc (*miscellaneous, prefix + "solo", part.solo ? "1" : "0");
            misc (*miscellaneous, prefix + "max-fret", juce::String (part.maxFret));
        }

        // Lista de partes
        auto* list = child (root, "part-list");
        static constexpr int melodicChannels[15] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 11, 12, 13, 14, 15, 16 };
        int nextChannel = 0;
        for (int p = 0; p < static_cast<int> (score.parts.size()); ++p)
        {
            const auto& part = score.parts[static_cast<size_t> (p)];
            auto* sp = child (*list, "score-part");
            sp->setAttribute ("id", partId (p));
            child (*sp, "part-name", s8 (part.name));
            if (! part.abbreviation.empty())
                child (*sp, "part-abbreviation", s8 (part.abbreviation));
            if (part.kind == StaffKind::percussion)
            {
                for (const auto& d : drumMap())
                {
                    auto* si = child (*sp, "score-instrument");
                    si->setAttribute ("id", partId (p) + "-I" + juce::String (d.midi));
                    child (*si, "instrument-name", u (d.name));
                }
                for (const auto& d : drumMap())
                {
                    auto* mi = child (*sp, "midi-instrument");
                    mi->setAttribute ("id", partId (p) + "-I" + juce::String (d.midi));
                    child (*mi, "midi-channel", "10");
                    child (*mi, "midi-unpitched", juce::String (d.midi + 1));
                    child (*mi, "volume", juce::String (part.volume * 100.0f, 1));
                    child (*mi, "pan", juce::String (part.pan * 90.0f, 1));
                }
            }
            else
            {
                auto* si = child (*sp, "score-instrument");
                si->setAttribute ("id", partId (p) + "-I1");
                child (*si, "instrument-name", s8 (part.name));
                auto* mi = child (*sp, "midi-instrument");
                mi->setAttribute ("id", partId (p) + "-I1");
                child (*mi, "midi-channel", juce::String (melodicChannels[nextChannel++ % 15]));
                child (*mi, "midi-program", juce::String (part.midiProgram + 1));
                child (*mi, "volume", juce::String (part.volume * 100.0f, 1));
                child (*mi, "pan", juce::String (part.pan * 90.0f, 1));
            }
        }

        for (int p = 0; p < static_cast<int> (score.parts.size()); ++p)
        {
            const auto& part = score.parts[static_cast<size_t> (p)];
            auto* xp = child (root, "part");
            xp->setAttribute ("id", partId (p));
            std::array<std::set<int>, 2> tiedFrom;   // alturas ligadas desde el evento anterior

            for (int m = 0; m < score.numMeasures(); ++m)
            {
                const auto& info = score.measures[static_cast<size_t> (m)];
                const auto& pm = part.measures[static_cast<size_t> (m)];
                auto* xm = child (*xp, "measure");
                xm->setAttribute ("number", m + 1);
                const int length = score.measureLength (m);

                const bool first = m == 0;
                const auto* prev = first ? nullptr : &score.measures[static_cast<size_t> (m - 1)];
                const bool keyChange = first || prev->keyFifths != info.keyFifths;
                const bool timeChange = first || prev->beats != info.beats || prev->beatType != info.beatType;
                if (first || keyChange || timeChange)
                {
                    auto* attr = child (*xm, "attributes");
                    if (first)
                        child (*attr, "divisions", juce::String (ticksPerQuarter));
                    if (keyChange)
                    {
                        auto* key = child (*attr, "key");
                        child (*key, "fifths", juce::String (part.kind == StaffKind::standard ? info.keyFifths : 0));
                    }
                    if (timeChange)
                    {
                        auto* time = child (*attr, "time");
                        child (*time, "beats", juce::String (info.beats));
                        child (*time, "beat-type", juce::String (info.beatType));
                    }
                    if (first)
                    {
                        int line = 2, octave = 0;
                        const auto sign = clefSign (part.clef, line, octave);
                        auto* clef = child (*attr, "clef");
                        child (*clef, "sign", sign);
                        if (sign != "percussion")
                            child (*clef, "line", juce::String (line));
                        if (octave != 0)
                            child (*clef, "clef-octave-change", juce::String (octave));
                        if (part.kind == StaffKind::tablature)
                        {
                            auto* details = child (*attr, "staff-details");
                            child (*details, "staff-lines", juce::String (static_cast<int> (part.tuning.size())));
                            const int n = static_cast<int> (part.tuning.size());
                            for (int s = n - 1; s >= 0; --s)
                            {
                                const auto note = spell (part.tuning[static_cast<size_t> (s)], 1);
                                auto* tuning = child (*details, "staff-tuning");
                                tuning->setAttribute ("line", n - s);
                                child (*tuning, "tuning-step", juce::String::charToString (stepNames[note.step]));
                                if (note.alter != 0)
                                    child (*tuning, "tuning-alter", juce::String (note.alter));
                                child (*tuning, "tuning-octave", juce::String (note.octave));
                            }
                        }
                        if (part.transpose != 0 && part.kind != StaffKind::percussion)
                        {
                            auto* tr = child (*attr, "transpose");
                            const int octaves = part.transpose / 12;
                            const int chromatic = part.transpose - octaves * 12;
                            child (*tr, "diatonic", juce::String (chromatic == 0 ? 0 : (chromatic > 0 ? 1 : -1)));
                            child (*tr, "chromatic", juce::String (chromatic));
                            if (octaves != 0)
                                child (*tr, "octave-change", juce::String (octaves));
                        }
                    }
                }

                // Tempo
                const double tempo = first ? score.tempo : info.tempo;
                if (p == 0 && tempo > 0.0)
                {
                    auto* dir = child (*xm, "direction");
                    dir->setAttribute ("placement", "above");
                    auto* type = child (*dir, "direction-type");
                    auto* metro = child (*type, "metronome");
                    child (*metro, "beat-unit", "quarter");
                    child (*metro, "per-minute", juce::String (tempo, 2).trimCharactersAtEnd ("0").trimCharactersAtEnd ("."));
                    child (*dir, "sound")->setAttribute ("tempo", juce::String (tempo, 3));
                }

                size_t chordIndex = 0;
                for (int v = 0; v < 2; ++v)
                {
                    const auto& voice = pm.voices[static_cast<size_t> (v)];
                    if (voice.empty())
                        continue;
                    if (v == 1)
                    {
                        auto* backup = child (*xm, "backup");
                        child (*backup, "duration", juce::String (length));
                    }
                    int pos = 0;
                    for (const auto& e : voice)
                    {
                        const int t = e.ticks();
                        if (v == 0)
                            while (chordIndex < pm.chords.size() && pm.chords[chordIndex].tick < pos + t)
                            {
                                writeHarmony (*xm, pm.chords[chordIndex].text, std::max (0, pm.chords[chordIndex].tick - pos));
                                ++chordIndex;
                            }

                        std::set<int> nowTied;
                        const auto strings = part.kind == StaffKind::tablature ? chordStrings (part, e.notes) : std::vector<StringFret> {};
                        const int count = e.rest ? 1 : static_cast<int> (e.notes.size());
                        for (int k = 0; k < count; ++k)
                        {
                            auto* xn = child (*xm, "note");
                            if (k > 0)
                                child (*xn, "chord");
                            const Note* n = e.rest ? nullptr : &e.notes[static_cast<size_t> (k)];
                            if (n == nullptr)
                            {
                                auto* rest = child (*xn, "rest");
                                if (t == length && pos == 0)
                                    rest->setAttribute ("measure", "yes");
                            }
                            else if (part.kind == StaffKind::percussion)
                            {
                                const auto* d = drumInfo (n->midi);
                                int step = 0, octave = 4;
                                stepAtStaffPosition (Clef::treble, d != nullptr ? d->staffStep : 4, step, octave);
                                auto* un = child (*xn, "unpitched");
                                child (*un, "display-step", juce::String::charToString (stepNames[step]));
                                child (*un, "display-octave", juce::String (octave));
                            }
                            else
                            {
                                auto* pitch = child (*xn, "pitch");
                                child (*pitch, "step", juce::String::charToString (stepNames[std::clamp (n->step, 0, 6)]));
                                if (n->alter != 0)
                                    child (*pitch, "alter", juce::String (n->alter));
                                child (*pitch, "octave", juce::String (n->octave));
                            }
                            child (*xn, "duration", juce::String (t));
                            const bool tieStop = n != nullptr && tiedFrom[static_cast<size_t> (v)].count (n->midi) != 0;
                            if (tieStop)
                                child (*xn, "tie")->setAttribute ("type", "stop");
                            if (n != nullptr && n->tieToNext)
                            {
                                child (*xn, "tie")->setAttribute ("type", "start");
                                nowTied.insert (n->midi);
                            }
                            if (n != nullptr && part.kind == StaffKind::percussion)
                                child (*xn, "instrument")->setAttribute ("id", partId (p) + "-I" + juce::String (drumInfo (n->midi) != nullptr ? n->midi : 38));
                            child (*xn, "voice", juce::String (v + 1));
                            child (*xn, "type", typeNames[static_cast<int> (e.duration.value)]);
                            for (int d = 0; d < e.duration.dots; ++d)
                                child (*xn, "dot");
                            if (e.duration.isTuplet())
                            {
                                auto* tm = child (*xn, "time-modification");
                                child (*tm, "actual-notes", juce::String (e.duration.tupletActual));
                                child (*tm, "normal-notes", juce::String (e.duration.tupletNormal));
                            }
                            if (n != nullptr && part.kind == StaffKind::percussion && drumInfo (n->midi) != nullptr && drumInfo (n->midi)->cross)
                                child (*xn, "notehead", "x");
                            const bool tab = n != nullptr && part.kind == StaffKind::tablature && strings[static_cast<size_t> (k)].string >= 0;
                            if (tieStop || (n != nullptr && n->tieToNext) || tab)
                            {
                                auto* notations = child (*xn, "notations");
                                if (tieStop)
                                    child (*notations, "tied")->setAttribute ("type", "stop");
                                if (n != nullptr && n->tieToNext)
                                    child (*notations, "tied")->setAttribute ("type", "start");
                                if (tab)
                                {
                                    auto* tech = child (*notations, "technical");
                                    child (*tech, "string", juce::String (strings[static_cast<size_t> (k)].string + 1));
                                    child (*tech, "fret", juce::String (strings[static_cast<size_t> (k)].fret));
                                }
                            }
                            if (n != nullptr && e.velocity != 90)
                                xn->setAttribute ("dynamics", juce::String (e.velocity / 90.0 * 100.0, 1));
                        }
                        tiedFrom[static_cast<size_t> (v)] = std::move (nowTied);
                        pos += t;
                    }
                }
                if (pm.voices[1].empty())
                    tiedFrom[1].clear();
                if (m == score.numMeasures() - 1)
                {
                    auto* bar = child (*xm, "barline");
                    bar->setAttribute ("location", "right");
                    child (*bar, "bar-style", "light-heavy");
                }
            }
        }

        juce::XmlElement::TextFormat format;
        format.dtd = "<!DOCTYPE score-partwise PUBLIC \"-//Recordare//DTD MusicXML 4.0 Partwise//EN\" \"http://www.musicxml.org/dtds/partwise.dtd\">";
        return root.toString (format);
    }

    // =====================================================================================
    bool fromMusicXml (const juce::String& xmlText, Score& out, juce::String& error)
    {
        const auto doc = juce::XmlDocument::parse (xmlText);
        if (doc == nullptr)
        {
            error = u ("El archivo no es XML válido.");
            return false;
        }
        if (doc->hasTagName ("score-timewise"))
        {
            error = u ("Las partituras MusicXML «timewise» no están admitidas; expórtala como «partwise».");
            return false;
        }
        if (! doc->hasTagName ("score-partwise"))
        {
            error = u ("No es una partitura MusicXML.");
            return false;
        }

        Score score;
        score.measures.clear();
        if (auto* work = doc->getChildByName ("work"))
            score.title = toStd (work->getChildElementAllSubText ("work-title", {}).trim());
        if (score.title.empty())
            score.title = toStd (doc->getChildElementAllSubText ("movement-title", {}).trim());
        if (score.title.empty())
            score.title = toStd (u ("Sin título"));

        std::map<juce::String, juce::String> extras;
        if (auto* ident = doc->getChildByName ("identification"))
        {
            for (auto* c : ident->getChildWithTagNameIterator ("creator"))
                if (c->getStringAttribute ("type") == "composer")
                    score.composer = toStd (c->getAllSubText().trim());
            if (auto* misc = ident->getChildByName ("miscellaneous"))
                for (auto* f : misc->getChildWithTagNameIterator ("miscellaneous-field"))
                    extras[f->getStringAttribute ("name")] = f->getAllSubText().trim();
        }

        // Partes declaradas
        struct Declared
        {
            juce::String id, name, abbreviation;
            int program = 0, channel = 1;
            std::map<juce::String, int> unpitched;   // instrumento -> nota GM
            double volume = -1.0, pan = 0.0;
        };
        std::vector<Declared> declared;
        if (auto* list = doc->getChildByName ("part-list"))
        {
            for (auto* sp : list->getChildWithTagNameIterator ("score-part"))
            {
                Declared d;
                d.id = sp->getStringAttribute ("id");
                d.name = sp->getChildElementAllSubText ("part-name", {}).trim();
                d.abbreviation = sp->getChildElementAllSubText ("part-abbreviation", {}).trim();
                for (auto* mi : sp->getChildWithTagNameIterator ("midi-instrument"))
                {
                    const int channel = mi->getChildElementAllSubText ("midi-channel", "0").getIntValue();
                    if (channel > 0)
                        d.channel = channel;
                    const int program = mi->getChildElementAllSubText ("midi-program", "0").getIntValue();
                    if (program > 0)
                        d.program = program - 1;
                    const int un = mi->getChildElementAllSubText ("midi-unpitched", "0").getIntValue();
                    if (un > 0)
                        d.unpitched[mi->getStringAttribute ("id")] = un - 1;
                    if (mi->getChildByName ("volume") != nullptr)
                        d.volume = mi->getChildElementAllSubText ("volume", "80").getDoubleValue() / 100.0;
                    if (mi->getChildByName ("pan") != nullptr)
                        d.pan = mi->getChildElementAllSubText ("pan", "0").getDoubleValue() / 90.0;
                }
                declared.push_back (d);
            }
        }

        struct Entry { int start; Event event; };
        int partIndex = 0;
        for (auto* xp : doc->getChildWithTagNameIterator ("part"))
        {
            if (partIndex >= maxParts)
                break;
            const auto id = xp->getStringAttribute ("id");
            const Declared* decl = nullptr;
            for (const auto& d : declared)
                if (d.id == id)
                    decl = &d;

            Part part = makePart (PartPreset::piano);
            part.measures.clear();
            if (decl != nullptr)
            {
                part.name = toStd (decl->name.isNotEmpty() ? decl->name : u ("Parte ") + juce::String (partIndex + 1));
                part.abbreviation = toStd (decl->abbreviation);
                part.midiProgram = std::clamp (decl->program, 0, 127);
                if (decl->volume >= 0.0)
                    part.volume = static_cast<float> (std::clamp (decl->volume, 0.0, 1.0));
                part.pan = static_cast<float> (std::clamp (decl->pan, -1.0, 1.0));
                if (decl->channel == 10)
                {
                    part.kind = StaffKind::percussion;
                    part.clef = Clef::percussion;
                }
            }

            int divisions = 1;
            int measureIndex = 0;
            std::map<juce::String, int> voiceMap;
            for (auto* xm : xp->getChildWithTagNameIterator ("measure"))
            {
                if (measureIndex >= maxMeasures)
                    break;
                if (partIndex == 0 || measureIndex >= score.numMeasures())
                {
                    if (measureIndex >= score.numMeasures())
                    {
                        MeasureInfo info = score.measures.empty() ? MeasureInfo {} : score.measures.back();
                        info.tempo = 0.0;
                        score.measures.push_back (info);
                    }
                }
                auto& info = score.measures[static_cast<size_t> (measureIndex)];

                std::array<std::vector<Entry>, 2> entries;
                std::vector<ChordSymbol> chords;
                int cursor = 0;
                int lastStart = 0;
                int lastVoice = 0;
                auto toTicks = [&divisions] (double d) { return static_cast<int> (std::lround (d * ticksPerQuarter / std::max (1, divisions))); };

                for (auto* el : xm->getChildIterator())
                {
                    const auto tag = el->getTagName();
                    if (tag == "attributes")
                    {
                        if (auto* d = el->getChildByName ("divisions"))
                            divisions = std::max (1, d->getAllSubText().getIntValue());
                        if (partIndex == 0)
                        {
                            if (auto* key = el->getChildByName ("key"))
                                if (key->getChildByName ("fifths") != nullptr)
                                    for (int k = measureIndex; k < score.numMeasures(); ++k)
                                        score.measures[static_cast<size_t> (k)].keyFifths = std::clamp (key->getChildElementAllSubText ("fifths", "0").getIntValue(), -7, 7);
                            if (auto* time = el->getChildByName ("time"))
                            {
                                info.beats = std::clamp (time->getChildElementAllSubText ("beats", "4").getIntValue(), 1, 32);
                                info.beatType = std::clamp (time->getChildElementAllSubText ("beat-type", "4").getIntValue(), 1, 32);
                            }
                        }
                        if (auto* clef = el->getChildByName ("clef"); clef != nullptr && measureIndex == 0)
                        {
                            const auto sign = clef->getChildElementAllSubText ("sign", "G").trim();
                            const int line = clef->getChildElementAllSubText ("line", "0").getIntValue();
                            const int oct = clef->getChildElementAllSubText ("clef-octave-change", "0").getIntValue();
                            if (sign == "TAB")
                            {
                                part.kind = StaffKind::tablature;
                                part.clef = Clef::tab;
                            }
                            else if (sign == "percussion")
                            {
                                part.kind = StaffKind::percussion;
                                part.clef = Clef::percussion;
                            }
                            else if (sign == "F")
                                part.clef = Clef::bass;
                            else if (sign == "C")
                                part.clef = line == 4 ? Clef::tenor : Clef::alto;
                            else
                                part.clef = oct == -1 ? Clef::treble8vb : Clef::treble;
                        }
                        if (auto* details = el->getChildByName ("staff-details"))
                        {
                            std::map<int, int> tuning;   // línea -> MIDI
                            for (auto* t : details->getChildWithTagNameIterator ("staff-tuning"))
                            {
                                const auto step = t->getChildElementAllSubText ("tuning-step", "E").trim().toUpperCase();
                                const int stepIndex = juce::String (stepNames).indexOf (step);
                                const int alter = juce::roundToInt (t->getChildElementAllSubText ("tuning-alter", "0").getDoubleValue());
                                const int octave = t->getChildElementAllSubText ("tuning-octave", "4").getIntValue();
                                if (stepIndex >= 0)
                                    tuning[t->getIntAttribute ("line")] = midiFromSpelling (stepIndex, alter, octave);
                            }
                            if (! tuning.empty())
                            {
                                part.tuning.clear();
                                for (auto it = tuning.rbegin(); it != tuning.rend(); ++it)
                                    part.tuning.push_back (it->second);
                                part.kind = StaffKind::tablature;
                                part.clef = Clef::tab;
                            }
                        }
                        if (auto* tr = el->getChildByName ("transpose"); tr != nullptr && measureIndex == 0)
                            part.transpose = tr->getChildElementAllSubText ("chromatic", "0").getIntValue()
                                           + 12 * tr->getChildElementAllSubText ("octave-change", "0").getIntValue();
                    }
                    else if (tag == "backup")
                    {
                        cursor = std::max (0, cursor - toTicks (el->getChildElementAllSubText ("duration", "0").getDoubleValue()));
                    }
                    else if (tag == "forward")
                    {
                        cursor += toTicks (el->getChildElementAllSubText ("duration", "0").getDoubleValue());
                    }
                    else if (tag == "direction" || tag == "sound")
                    {
                        const auto* sound = tag == "sound" ? el : el->getChildByName ("sound");
                        if (sound != nullptr && sound->hasAttribute ("tempo") && partIndex == 0)
                        {
                            const double t = sound->getDoubleAttribute ("tempo");
                            if (t >= 20.0 && t <= 400.0)
                            {
                                if (measureIndex == 0 && cursor == 0)
                                    score.tempo = t;
                                else
                                    info.tempo = t;
                            }
                        }
                    }
                    else if (tag == "harmony")
                    {
                        const auto text = readHarmony (*el);
                        if (! text.empty())
                            chords.push_back ({ cursor + toTicks (el->getChildElementAllSubText ("offset", "0").getDoubleValue()), text });
                    }
                    else if (tag == "note")
                    {
                        if (el->getChildByName ("grace") != nullptr || el->getChildByName ("cue") != nullptr)
                            continue;
                        const int ticks = toTicks (el->getChildElementAllSubText ("duration", "0").getDoubleValue());
                        const bool chord = el->getChildByName ("chord") != nullptr;
                        const auto voiceName = el->getChildElementAllSubText ("voice", "1").trim();
                        if (voiceMap.find (voiceName) == voiceMap.end())
                            voiceMap[voiceName] = static_cast<int> (voiceMap.size());
                        const int v = voiceMap[voiceName];

                        Note note;
                        bool rest = el->getChildByName ("rest") != nullptr;
                        if (auto* pitch = el->getChildByName ("pitch"))
                        {
                            note.step = std::max (0, juce::String (stepNames).indexOf (pitch->getChildElementAllSubText ("step", "C").trim().toUpperCase()));
                            note.alter = std::clamp (juce::roundToInt (pitch->getChildElementAllSubText ("alter", "0").getDoubleValue()), -2, 2);
                            note.octave = std::clamp (pitch->getChildElementAllSubText ("octave", "4").getIntValue(), 0, 9);
                            note.midi = std::clamp (midiFromSpelling (note.step, note.alter, note.octave), 0, 127);
                        }
                        else if (auto* un = el->getChildByName ("unpitched"))
                        {
                            int midi = -1;
                            if (auto* inst = el->getChildByName ("instrument"); inst != nullptr && decl != nullptr)
                                if (auto it = decl->unpitched.find (inst->getStringAttribute ("id")); it != decl->unpitched.end())
                                    midi = it->second;
                            if (midi < 0)
                            {
                                const int step = std::max (0, juce::String (stepNames).indexOf (un->getChildElementAllSubText ("display-step", "C").trim().toUpperCase()));
                                const int octave = un->getChildElementAllSubText ("display-octave", "5").getIntValue();
                                const auto* d = drumForStaffStep (staffStep (Clef::treble, step, octave));
                                midi = d != nullptr ? d->midi : 38;
                            }
                            note.midi = midi;
                            if (part.kind != StaffKind::percussion)
                            {
                                part.kind = StaffKind::percussion;
                                part.clef = Clef::percussion;
                            }
                        }
                        else
                        {
                            rest = true;
                        }
                        for (auto* tie : el->getChildWithTagNameIterator ("tie"))
                            if (tie->getStringAttribute ("type") == "start")
                                note.tieToNext = true;
                        if (auto* notations = el->getChildByName ("notations"))
                            if (auto* tech = notations->getChildByName ("technical"))
                                if (tech->getChildByName ("string") != nullptr)
                                    note.string = tech->getChildElementAllSubText ("string", "0").getIntValue() - 1;

                        if (v > 1)
                        {
                            if (! chord)
                                cursor += ticks;
                            continue;   // solo se importan dos voces
                        }
                        if (chord && ! rest && ! entries[static_cast<size_t> (lastVoice)].empty())
                        {
                            auto& prevEntry = entries[static_cast<size_t> (lastVoice)].back();
                            if (prevEntry.start == lastStart && ! prevEntry.event.rest)
                                prevEntry.event.notes.push_back (note);
                            continue;
                        }
                        Event e;
                        e.rest = rest;
                        if (! rest)
                            e.notes = { note };
                        // Figura escrita, si coincide con la duración
                        const auto typeText = el->getChildElementAllSubText ("type", {}).trim();
                        int typeIndex = -1;
                        for (int k = 0; k < numNoteValues; ++k)
                            if (typeText == typeNames[k])
                                typeIndex = k;
                        if (typeIndex >= 0)
                        {
                            Duration d;
                            d.value = static_cast<NoteValue> (typeIndex);
                            int dots = 0;
                            for (auto* dot : el->getChildWithTagNameIterator ("dot"))
                            {
                                juce::ignoreUnused (dot);
                                ++dots;
                            }
                            d.dots = std::min (2, dots);
                            if (auto* tm = el->getChildByName ("time-modification"))
                            {
                                d.tupletActual = std::max (1, tm->getChildElementAllSubText ("actual-notes", "1").getIntValue());
                                d.tupletNormal = std::max (1, tm->getChildElementAllSubText ("normal-notes", "1").getIntValue());
                            }
                            e.duration = d;
                        }
                        if (typeIndex < 0 || e.duration.ticks() != ticks)
                        {
                            const auto ds = durationsForTicks (ticks);
                            e.duration = ds.empty() ? Duration {} : ds.front();
                        }
                        if (el->hasAttribute ("dynamics"))
                            e.velocity = std::clamp (juce::roundToInt (el->getDoubleAttribute ("dynamics") * 0.9), 1, 127);
                        entries[static_cast<size_t> (v)].push_back ({ cursor, e });
                        lastStart = cursor;
                        lastVoice = v;
                        // Si la figura no coincidía con la duración, se escribe la parte que falta ligada
                        if (! rest && e.duration.ticks() < ticks)
                        {
                            const auto ds = durationsForTicks (ticks);
                            auto& back = entries[static_cast<size_t> (v)].back();
                            for (auto& n : back.event.notes)
                                n.tieToNext = true;
                            int at = cursor + back.event.duration.ticks();
                            for (size_t k = 1; k < ds.size(); ++k)
                            {
                                Event piece = e;
                                piece.duration = ds[k];
                                for (auto& n : piece.notes)
                                    n.tieToNext = (k + 1 < ds.size()) || note.tieToNext;
                                entries[static_cast<size_t> (v)].push_back ({ at, piece });
                                at += ds[k].ticks();
                            }
                        }
                        cursor += ticks;
                    }
                }

                // Montar las voces del compás
                PartMeasure pm;
                pm.chords = chords;
                for (int v = 0; v < 2; ++v)
                {
                    auto list = entries[static_cast<size_t> (v)];
                    std::stable_sort (list.begin(), list.end(), [] (const Entry& a, const Entry& b) { return a.start < b.start; });
                    int pos = 0;
                    std::vector<Event> voice;
                    for (const auto& entry : list)
                    {
                        if (entry.start < pos)
                            continue;   // se solapa con la anterior: se ignora
                        if (entry.start > pos)
                        {
                            for (const auto& d : durationsForTicks (entry.start - pos))
                            {
                                Event r;
                                r.duration = d;
                                voice.push_back (r);
                            }
                        }
                        voice.push_back (entry.event);
                        pos = entry.start + entry.event.ticks();
                    }
                    if (v == 1 && std::none_of (voice.begin(), voice.end(), [] (const Event& e) { return ! e.rest; }))
                        voice.clear();
                    pm.voices[static_cast<size_t> (v)] = std::move (voice);
                }
                if (static_cast<int> (part.measures.size()) <= measureIndex)
                    part.measures.resize (static_cast<size_t> (measureIndex + 1));
                part.measures[static_cast<size_t> (measureIndex)] = std::move (pm);
                ++measureIndex;
            }

            // Extras propios
            const auto prefix = "amt-part-" + juce::String (partIndex + 1) + "-";
            auto extra = [&extras, &prefix] (const char* name) -> juce::String
            {
                auto it = extras.find (prefix + name);
                return it != extras.end() ? it->second : juce::String();
            };
            if (extra ("instrument-kind").isNotEmpty())
            {
                part.instrumentKind = toStd (extra ("instrument-kind"));
                part.instrumentLocation = toStd (library::portable::resolve (extra ("instrument-location")));
                part.instrumentName = toStd (extra ("instrument-name"));
            }
            if (extra ("volume").isNotEmpty()) part.volume = static_cast<float> (extra ("volume").getDoubleValue());
            if (extra ("pan").isNotEmpty())    part.pan = static_cast<float> (extra ("pan").getDoubleValue());
            if (extra ("mute").isNotEmpty())   part.mute = extra ("mute") == "1";
            if (extra ("solo").isNotEmpty())   part.solo = extra ("solo") == "1";
            if (extra ("max-fret").isNotEmpty()) part.maxFret = extra ("max-fret").getIntValue();
            if (part.kind == StaffKind::percussion)
                part.transpose = 0;

            score.parts.push_back (std::move (part));
            ++partIndex;
        }

        if (score.parts.empty())
        {
            error = u ("La partitura no tiene partes.");
            return false;
        }
        if (score.measures.empty())
            score.measures.push_back ({});
        normalizeAll (score);
        out = std::move (score);
        return true;
    }

    // =====================================================================================
    bool loadScoreFile (const juce::File& file, Score& out, juce::String& error)
    {
        if (! file.existsAsFile())
        {
            error = u ("No existe el archivo.");
            return false;
        }
        if (file.getSize() > 64 * 1024 * 1024)
        {
            error = u ("El archivo es demasiado grande (más de 64 MB).");
            return false;
        }
        const auto ext = file.getFileExtension().toLowerCase();
        if (ext == ".mid" || ext == ".midi")
        {
            juce::MemoryBlock data;
            if (! file.loadFileAsData (data))
            {
                error = u ("No se pudo leer el archivo.");
                return false;
            }
            MidiImport midi;
            std::string err;
            if (! readMidiFile (static_cast<const std::uint8_t*> (data.getData()), data.getSize(), midi, err))
            {
                error = s8 (err);
                return false;
            }
            out = scoreFromMidi (midi);
            if (midi.title.empty())
                out.title = toStd (file.getFileNameWithoutExtension());
            return true;
        }
        if (ext == ".mxl")
        {
            juce::ZipFile zip (file);
            juce::String rootPath;
            if (const auto* entry = zip.getEntry ("META-INF/container.xml"))
            {
                std::unique_ptr<juce::InputStream> in (zip.createStreamForEntry (*entry));
                if (in != nullptr)
                    if (auto container = juce::XmlDocument::parse (in->readEntireStreamAsString()))
                        if (auto* rootfiles = container->getChildByName ("rootfiles"))
                            if (auto* rf = rootfiles->getChildByName ("rootfile"))
                                rootPath = rf->getStringAttribute ("full-path");
            }
            if (rootPath.isEmpty())
                for (int i = 0; i < zip.getNumEntries(); ++i)
                {
                    const auto name = zip.getEntry (i)->filename;
                    if (! name.startsWith ("META-INF") && (name.endsWithIgnoreCase (".xml") || name.endsWithIgnoreCase (".musicxml")))
                    {
                        rootPath = name;
                        break;
                    }
                }
            const auto* entry = zip.getEntry (rootPath);
            if (entry == nullptr || entry->uncompressedSize > 128 * 1024 * 1024)
            {
                error = u ("El archivo .mxl no contiene una partitura válida.");
                return false;
            }
            std::unique_ptr<juce::InputStream> in (zip.createStreamForEntry (*entry));
            if (in == nullptr)
            {
                error = u ("No se pudo descomprimir el archivo .mxl.");
                return false;
            }
            return fromMusicXml (in->readEntireStreamAsString(), out, error);
        }
        return fromMusicXml (file.loadFileAsString(), out, error);
    }

    bool saveScoreFile (const juce::File& file, const Score& score, juce::String& error)
    {
        const auto ext = file.getFileExtension().toLowerCase();
        juce::TemporaryFile temp (file);
        bool ok = false;
        if (ext == ".mid" || ext == ".midi")
        {
            const auto bytes = writeMidiFile (score);
            ok = temp.getFile().replaceWithData (bytes.data(), bytes.size());
        }
        else
        {
            ok = temp.getFile().replaceWithText (toMusicXml (score), false, false, "\n");
        }
        if (! ok || ! temp.overwriteTargetFileWithTemporary())
        {
            error = u ("No se pudo guardar ") + file.getFullPathName();
            return false;
        }
        return true;
    }

    juce::String openPatterns()
    {
        return "*.musicxml;*.xml;*.mxl;*.mid;*.midi";
    }
}
