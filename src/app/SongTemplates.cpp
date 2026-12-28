#include "app/SongTemplates.h"

#include "i18n/I18n.h"

#include <algorithm>

namespace amt::app
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (i18n::tr (text)); }

        /** Las pistas de una plantilla, con lo que lleva cada una. */
        class Tracks
        {
        public:
            explicit Tracks (juce::XmlElement& p) : project (p) {}

            juce::XmlElement& add (const char* name, const char* source, int input = 0, bool stereo = false, double volume = 0.8)
            {
                static const char* const colours[] = { "ffd08a2e", "ff3f8f86", "ffb04a3a", "ff6d8a3a", "ff7a5aa0", "ff4a7aa8", "ffa8743f", "ff8a8f4a" };
                auto& t = *project.createNewChildElement ("TRACK");
                t.setAttribute ("id", ++count);
                t.setAttribute ("name", u (name));
                t.setAttribute ("colour", colours[(count - 1) % 8]);
                t.setAttribute ("source", source);
                t.setAttribute ("input", input);
                t.setAttribute ("stereo", stereo);
                t.setAttribute ("volume", volume);
                t.createNewChildElement ("CHAIN");
                return t;
            }

            juce::XmlElement& addMidi (const char* name, bool drums = false)
            {
                auto& t = add (name, "midi", 0, false, 0.6);
                auto& i = *t.createNewChildElement ("INSTRUMENT");
                i.setAttribute ("kind", drums ? "builtin-drums" : "builtin");
                i.setAttribute ("drums", drums);
                return t;
            }

            static void pedal (juce::XmlElement& track, const char* type, std::initializer_list<std::pair<const char*, double>> values)
            {
                auto& chain = *track.getChildByName ("CHAIN");
                auto& p = *chain.createNewChildElement ("PEDAL");
                p.setAttribute ("type", type);
                p.setAttribute ("uid", chain.getNumChildElements());
                for (const auto& [id, value] : values)
                {
                    auto& x = *p.createNewChildElement ("PARAM");
                    x.setAttribute ("id", id);
                    x.setAttribute ("value", value);
                }
            }

            static void send (juce::XmlElement& track, const juce::XmlElement& bus, double level)
            {
                auto& s = *track.createNewChildElement ("SEND");
                s.setAttribute ("bus", bus.getIntAttribute ("id"));
                s.setAttribute ("level", level);
            }

            static void output (juce::XmlElement& track, const juce::XmlElement& bus) { track.setAttribute ("output", bus.getIntAttribute ("id")); }

            juce::XmlElement& addReverb()
            {
                auto& bus = add ("Reverb", "bus", 0, true);
                pedal (bus, "reverb", { { "size", 0.65 }, { "predelay", 20.0 }, { "lowCut", 200.0 }, { "wetOnly", 1.0 } });
                return bus;
            }

        private:
            juce::XmlElement& project;
            int count = 0;
        };

        void voice (juce::XmlElement& track)
        {
            Tracks::pedal (track, "compressor", { { "threshold", -22.0 }, { "ratio", 3.0 }, { "attack", 10.0 }, { "release", 150.0 }, { "makeup", 4.0 } });
        }
    }

    const std::vector<SongTemplate>& songTemplates()
    {
        static const std::vector<SongTemplate> list {
            { "usual", "Guitarra, voz y teclado", "Tres pistas para grabar una idea", ui::Icon::mic },
            { "empty", "Vacía", "Sin pistas: añades las que quieras", ui::Icon::plus },
            { "midi", "Producción con instrumentos", "Batería, bajo, acordes y melodía MIDI, voz y reverb", ui::Icon::piano },
            { "band", "Grupo con varias entradas", "Batería con cuatro micros, bajo, dos guitarras y voz", ui::Icon::drum },
            { "backing", "Tocar encima de una canción", "Una pista para la canción y otra para ti", ui::Icon::practice },
            { "podcast", "Voz o pódcast", "Dos voces comprimidas y una pista de música", ui::Icon::record },
        };
        return list;
    }

    std::unique_ptr<juce::XmlElement> projectFor (const NewSong& song)
    {
        std::unique_ptr<juce::XmlElement> xml;
        if (song.templateFile != juce::File())
        {
            xml = juce::XmlDocument::parse (song.templateFile);
            if (xml == nullptr || ! xml->hasTagName ("AMTPROJECT"))
                return nullptr;
        }
        else
        {
            xml = std::make_unique<juce::XmlElement> ("AMTPROJECT");
            xml->setAttribute ("version", 1);
            xml->setAttribute ("midiFollowsTempo", true);
            xml->setAttribute ("recordFloat", true);
            xml->setAttribute ("panLaw", 2);
            xml->setAttribute ("master", 1.0);
            xml->createNewChildElement ("MASTER")->createNewChildElement ("CHAIN");

            Tracks tracks (*xml);
            const auto& id = song.templateId;
            if (id == "midi")
            {
                auto& drums = tracks.addMidi ("Batería", true);
                auto& bass = tracks.addMidi ("Bajo");
                auto& chords = tracks.addMidi ("Acordes");
                auto& melody = tracks.addMidi ("Melodía");
                auto& vocals = tracks.add ("Voz", "input");
                voice (vocals);
                auto& reverb = tracks.addReverb();
                juce::ignoreUnused (drums, bass);
                Tracks::send (chords, reverb, 0.2);
                Tracks::send (melody, reverb, 0.25);
                Tracks::send (vocals, reverb, 0.25);
            }
            else if (id == "band")
            {
                juce::XmlElement* kit[] = { &tracks.add ("Bombo", "input", 0), &tracks.add ("Caja", "input", 1), &tracks.add ("Aéreos", "input", 2, true) };
                tracks.add ("Bajo", "input", 4);
                auto& left = tracks.add ("Guitarra 1", "input", 5);
                left.setAttribute ("pan", -0.4);
                auto& right = tracks.add ("Guitarra 2", "input", 6);
                right.setAttribute ("pan", 0.4);
                auto& vocals = tracks.add ("Voz", "input", 7);
                voice (vocals);
                auto& group = tracks.add ("Batería", "bus", 0, true);
                for (auto* t : kit)
                    Tracks::output (*t, group);
                auto& reverb = tracks.addReverb();
                Tracks::send (vocals, reverb, 0.25);
                // Con varias pistas a la vez, oírse a través del programa se elige pista a pista
                for (auto* t : xml->getChildWithTagNameIterator ("TRACK"))
                    if (t->getStringAttribute ("source") == "input")
                        t->setAttribute ("monitor", false);
            }
            else if (id == "backing")
            {
                tracks.add ("Canción", "none", 0, true, 0.7);
                tracks.add ("Yo", "input");
            }
            else if (id == "podcast")
            {
                voice (tracks.add ("Voz 1", "input", 0));
                voice (tracks.add ("Voz 2", "input", 1));
                tracks.add ("Música", "none", 0, true, 0.35);
                xml->setAttribute ("click", false);
            }
            else if (id != "empty")
            {
                tracks.add ("Guitarra", "input");
                tracks.add ("Voz", "input");
                tracks.add ("Teclado", "instrument");
            }
        }
        xml->setAttribute ("tempo", juce::jlimit (30.0, 300.0, song.bpm));
        xml->setAttribute ("beatsPerBar", juce::jlimit (1, 12, song.beatsPerBar));
        return xml;
    }

    juce::File userTemplatesFolder()
    {
        return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("AudioMasterTool").getChildFile ("Plantillas");
    }

    juce::Array<juce::File> userTemplates()
    {
        auto files = userTemplatesFolder().findChildFiles (juce::File::findFiles, false, "*.xml");
        std::sort (files.begin(), files.end(), [] (const juce::File& a, const juce::File& b) { return a.getFileName().compareNatural (b.getFileName()) < 0; });
        return files;
    }

    juce::String suggestedSongName()
    {
        return u ("Canción ") + juce::Time::getCurrentTime().formatted ("%d-%m-%Y %H.%M");
    }
}
