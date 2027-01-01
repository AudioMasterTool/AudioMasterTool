#include "exchange/Song.h"

#include "dsp/fx/Effect.h"
#include "i18n/I18n.h"
#include "library/LibraryIndex.h"
#include "plugins/Vst3Preset.h"
#include "studio/AudioClip.h"
#include "studio/AudioWarp.h"
#include "studio/ClipStretch.h"
#include "studio/ProjectPackage.h"
#include "studio/StudioEngine.h"

#include <algorithm>
#include <cmath>
#include <set>

namespace amt::exchange
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

        constexpr double rate = 48000.0;            // para pasar segundos a muestras y al revés, solo aquí
        std::int64_t samples (double seconds) { return static_cast<std::int64_t> (std::llround (seconds * rate)); }
        double seconds (std::int64_t n) { return static_cast<double> (n) / rate; }

        /** Así guarda el proyecto que el instrumento de una pista es un plugin. */
        juce::String pluginKind() { return juce::String (static_cast<int> (library::EntryKind::pluginInstrument)); }

        /** Los tramos rectos entre dos valores bastan; los doblados y los que van en octavas se trocean. */
        Curve readCurve (const juce::XmlElement& ax)
        {
            Curve curve;
            if (! ax.getBoolAttribute ("enabled", true))
                return curve;
            std::vector<studio::AutomationPoint> points;
            for (const auto& text : juce::StringArray::fromTokens (ax.getStringAttribute ("points"), " ", {}))
            {
                const auto parts = juce::StringArray::fromTokens (text, ":", {});
                if (parts.size() < 2)
                    continue;
                studio::AutomationPoint p { samples (parts[0].getDoubleValue()), parts[1].getFloatValue() };
                if (parts[2].startsWithChar ('s'))
                    p.segment = studio::AutomationSegment::step;
                else if (parts[2].startsWithChar ('c'))
                {
                    p.segment = studio::AutomationSegment::curve;
                    p.bend = parts[2].substring (1).getFloatValue();
                }
                points.push_back (p);
            }
            const auto shape = studio::automationShapeFromKey (ax.getStringAttribute ("shape").toStdString());
            for (std::size_t i = 0; i < points.size(); ++i)
            {
                const auto& p = points[i];
                const bool step = p.segment == studio::AutomationSegment::step || shape == studio::AutomationShape::stepped;
                curve.push_back ({ seconds (p.position), p.value, step });
                const bool bent = p.segment == studio::AutomationSegment::curve || shape == studio::AutomationShape::logarithmic;
                if (step || ! bent || i + 1 == points.size())
                    continue;
                constexpr int pieces = 16;
                const auto length = points[i + 1].position - p.position;
                for (int k = 1; k < pieces && length > pieces; ++k)
                {
                    const auto at = p.position + length * k / pieces;
                    curve.push_back ({ seconds (at), studio::automationValueAt (points, shape, at), false });
                }
            }
            return curve;
        }

        juce::String writeCurve (const Curve& curve)
        {
            juce::StringArray points;
            for (const auto& p : curve)
                points.add (juce::String (std::max (0.0, p.seconds), 6) + ":" + juce::String (p.value, 6) + (p.hold ? ":s" : ""));
            return points.joinIntoString (" ");
        }

        std::optional<Device::Kind> kindForPedal (const juce::String& type)
        {
            if (type == "peq")        return Device::Kind::eq;
            if (type == "compressor") return Device::Kind::compressor;
            if (type == "gate")       return Device::Kind::gate;
            if (type == "limiter")    return Device::Kind::limiter;
            return {};
        }
        const char* pedalFor (Device::Kind kind)
        {
            switch (kind)
            {
                case Device::Kind::eq:         return "peq";
                case Device::Kind::compressor: return "compressor";
                case Device::Kind::gate:       return "gate";
                case Device::Kind::limiter:    return "limiter";
                case Device::Kind::vst3:       break;
            }
            return "";
        }

        juce::MemoryBlock fromBase64 (const juce::String& text)
        {
            juce::MemoryBlock b;
            b.fromBase64Encoding (text);
            return b;
        }

        /** Pedales y curvas de una pista o del máster. */
        void readChain (const juce::XmlElement& owner, Track& track, Report& report)
        {
            std::map<int, std::size_t> byUid;
            if (const auto* chain = owner.getChildByName ("CHAIN"))
                for (const auto* px : chain->getChildIterator())
                {
                    Device d;
                    d.bypassed = px->getBoolAttribute ("bypass", false);
                    if (px->hasTagName ("PLUGIN"))
                    {
                        d.name = px->getStringAttribute ("name");
                        d.identifier = px->getStringAttribute ("id");
                        d.classId = px->getStringAttribute ("class");
                        d.state = fromBase64 (px->getStringAttribute ("state"));
                    }
                    else if (const auto kind = kindForPedal (px->getStringAttribute ("type")))
                    {
                        d.kind = *kind;
                        d.name = juce::String::fromUTF8 (amt::i18n::tr (dsp::fx::findEffect (pedalFor (*kind))->name));
                        for (const auto* x : px->getChildWithTagNameIterator ("PARAM"))
                            d.values[x->getStringAttribute ("id")] = x->getDoubleAttribute ("value");
                    }
                    else
                    {
                        const auto* effect = dsp::fx::findEffect (px->getStringAttribute ("type").toStdString());
                        if (! d.bypassed && effect != nullptr)
                            report.note (u ("Pedales de este programa que no existen en otros: ") + juce::String::fromUTF8 (amt::i18n::tr (effect->name))
                                         + " (" + track.name + ")");
                        continue;
                    }
                    byUid[px->getIntAttribute ("uid", 0)] = track.devices.size();
                    track.devices.push_back (std::move (d));
                }
            for (const auto* ax : owner.getChildWithTagNameIterator ("AUTOMATION"))
            {
                auto curve = readCurve (*ax);
                if (curve.empty())
                    continue;
                const auto target = ax->getStringAttribute ("target");
                if (target == "volume")    track.volumeCurve = std::move (curve);
                else if (target == "pan")  track.panCurve = std::move (curve);
                else if (target == "mute") track.muteCurve = std::move (curve);
                else if (target == "send")
                {
                    for (auto& s : track.sends)
                        if (s.bus == ax->getIntAttribute ("item"))
                            s.automation = curve;
                }
                else if (const auto found = byUid.find (ax->getIntAttribute ("item")); target == "pedal" && found != byUid.end())
                    track.devices[found->second].automation[ax->getStringAttribute ("param")] = std::move (curve);
                else if (target == "instrument")
                    report.note (u ("La automatización de los mandos del instrumento de «") + track.name + u ("» no se lleva."));
            }
        }

        struct Loaded { std::shared_ptr<studio::ClipData> midi; std::optional<AudioInfo> audio; };
    }

    double curveAt (const Curve& c, double at) noexcept
    {
        if (c.empty())
            return 0.0;
        if (at <= c.front().seconds)
            return c.front().value;
        for (std::size_t i = 1; i < c.size(); ++i)
            if (at < c[i].seconds)
            {
                const auto& a = c[i - 1];
                const double span = c[i].seconds - a.seconds;
                return a.hold || span <= 0.0 ? a.value : a.value + (c[i].value - a.value) * (at - a.seconds) / span;
            }
        return c.back().value;
    }

    double Song::length() const noexcept
    {
        double end = 0.0;
        for (const auto& t : tracks)
            for (const auto& c : t.clips)
                end = std::max (end, c.end());
        return end;
    }

    std::optional<AudioInfo> audioInfo (const juce::File& file)
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        const std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
        if (reader == nullptr || reader->sampleRate <= 0.0 || reader->numChannels == 0 || reader->lengthInSamples <= 0)
            return {};
        return AudioInfo { reader->sampleRate, static_cast<double> (reader->lengthInSamples) / reader->sampleRate,
                           static_cast<int> (reader->numChannels), reader->lengthInSamples };
    }

    juce::String readProject (const juce::File& folder, Song& song, Report& report)
    {
        const auto xml = juce::XmlDocument::parse (folder.getChildFile ("project.xml"));
        if (xml == nullptr || ! xml->hasTagName ("AMTPROJECT"))
            return u ("No es un proyecto de AudioMasterTool: ") + folder.getFullPathName();
        song = {};
        song.title = folder.getFileName();
        std::vector<studio::TempoChange> changes;
        for (const auto* x : xml->getChildWithTagNameIterator ("TEMPO"))
            changes.push_back ({ x->getIntAttribute ("bar"), x->getDoubleAttribute ("bpm", 100.0), x->getIntAttribute ("beatsPerBar", 4) });
        song.tempo = studio::TempoMap (xml->getDoubleAttribute ("tempo", 100.0), xml->getIntAttribute ("beatsPerBar", 4), std::move (changes));
        for (const auto* x : xml->getChildWithTagNameIterator ("MARKER"))
            song.markers.push_back ({ x->getDoubleAttribute ("time"), x->getStringAttribute ("name") });
        song.master.name = u ("Máster");
        song.master.volume = xml->getDoubleAttribute ("master", 1.0);
        if (const auto* m = xml->getChildByName ("MASTER"))
            readChain (*m, song.master, report);

        std::map<int, double> vcas;                         // los VCA no los entiende casi nadie: se suman a cada pista
        for (const auto* tx : xml->getChildWithTagNameIterator ("TRACK"))
            if (tx->getStringAttribute ("source") == "vca")
            {
                vcas[tx->getIntAttribute ("id")] = tx->getBoolAttribute ("mute") ? 0.0 : tx->getDoubleAttribute ("volume", 1.0);
                report.note (u ("El VCA «") + tx->getStringAttribute ("name") + u ("» no pasa como pista: su volumen queda aplicado en las que lo siguen."));
            }

        std::map<juce::String, Loaded> files;
        for (const auto* tx : xml->getChildWithTagNameIterator ("TRACK"))
        {
            const auto source = tx->getStringAttribute ("source");
            if (source == "vca")
                continue;
            Track t;
            t.id = tx->getIntAttribute ("id");
            t.name = tx->getStringAttribute ("name");
            t.colour = juce::Colour::fromString (tx->getStringAttribute ("colour", "ff6a8caf"));
            t.volume = tx->getDoubleAttribute ("volume", 0.8);
            t.pan = tx->getDoubleAttribute ("pan");
            t.mute = tx->getBoolAttribute ("mute");
            t.solo = tx->getBoolAttribute ("solo");
            t.folder = tx->getIntAttribute ("folder");
            t.output = tx->getIntAttribute ("output");
            const bool frozen = tx->getChildByName ("FROZEN") != nullptr;
            t.kind = source == "bus" ? Track::Kind::bus : source == "folder" ? Track::Kind::folder
                   : source == "midi" && ! frozen ? Track::Kind::midi : Track::Kind::audio;
            for (const auto* sx : tx->getChildWithTagNameIterator ("SEND"))
                if (sx->getIntAttribute ("instrumentOutput") > 0)
                    report.note (u ("Las salidas separadas de un instrumento no se llevan (en el otro programa habrá que volver a separarlas): ") + t.name);
                else
                    t.sends.push_back ({ sx->getIntAttribute ("bus"), sx->getDoubleAttribute ("level", 0.5), sx->getBoolAttribute ("pre"), {} });
            if (const auto v = vcas.find (tx->getIntAttribute ("vca")); v != vcas.end())
                t.volume *= v->second;

            if (const auto* ix = tx->getChildByName ("INSTRUMENT"); ix != nullptr && t.kind == Track::Kind::midi)
            {
                t.drums = ix->getBoolAttribute ("drums");
                if (ix->getStringAttribute ("kind") == pluginKind())
                {
                    Device d;
                    d.instrument = true;
                    d.name = ix->getStringAttribute ("name");
                    d.identifier = ix->getStringAttribute ("location");
                    d.classId = ix->getStringAttribute ("class");
                    d.state = fromBase64 (ix->getStringAttribute ("state"));
                    t.devices.push_back (std::move (d));
                }
                else
                    report.note (u ("Van sus notas, pero no su sonido (es un instrumento de este programa): ") + t.name);
            }
            if (frozen)
            {
                Track mix;                                  // los pedales ya están en el audio congelado
                mix.name = t.name;
                mix.sends = t.sends;
                Report ignored;
                readChain (*tx, mix, ignored);
                t.sends = std::move (mix.sends);
                t.volumeCurve = std::move (mix.volumeCurve);
                t.panCurve = std::move (mix.panCurve);
                t.muteCurve = std::move (mix.muteCurve);
            }
            else
                readChain (*tx, t, report);
            if (tx->getChildByName ("LANE") != nullptr)
                report.note (u ("De las pistas con carriles de tomas va lo que suena, no las tomas alternativas: ") + t.name);
            const auto* fx = tx->getChildByName ("MIDIFX");
            const auto effects = fx != nullptr ? studio::readMidiEffects (*fx) : studio::MidiEffectSettings {};

            // Lo que suena de cada toma, sin que ninguna tape a otra
            std::vector<const juce::XmlElement*> placed;
            std::vector<studio::PlacedClip> list;
            for (const auto* cx : tx->getChildWithTagNameIterator (frozen ? "FROZEN" : "CLIP"))
            {
                studio::PlacedClip c;
                c.clipId = static_cast<int> (placed.size()) + 1;
                c.start = samples (cx->getDoubleAttribute ("start"));
                c.offset = samples (cx->getDoubleAttribute ("offset"));
                c.length = samples (cx->getDoubleAttribute ("length"));
                c.fadeIn = samples (cx->getDoubleAttribute ("fadeIn"));
                c.fadeOut = samples (cx->getDoubleAttribute ("fadeOut"));
                if (c.length <= 0)
                    continue;
                placed.push_back (cx);
                list.push_back (c);
                if (cx->getIntAttribute ("fx") != 0)
                    report.note (u ("Los pedales puestos en una sola toma no se llevan: ") + t.name);
            }
            for (const auto& s : studio::resolveOverlaps (studio::placementsOf (list)))
            {
                const auto& c = list[static_cast<std::size_t> (s.placement)];
                const auto* cx = placed[static_cast<std::size_t> (s.placement)];
                const auto file = folder.getChildFile (cx->getStringAttribute ("file"));
                auto& loaded = files[file.getFullPathName()];
                Clip clip;
                clip.name = file.getFileNameWithoutExtension();
                clip.start = seconds (s.start);
                clip.length = seconds (s.length);
                if (t.kind == Track::Kind::midi)
                {
                    juce::String error;
                    if (loaded.midi == nullptr)
                        loaded.midi = file.isAChildOf (folder) ? studio::loadMidiClip (file, rate, error) : nullptr;
                    if (loaded.midi == nullptr)
                    {
                        report.note (u ("Falta el archivo de una toma: ") + file.getFileName());
                        continue;
                    }
                    auto piece = c;
                    piece.offset = s.sourceOffset;
                    piece.length = s.length;
                    clip.midi = studio::StudioEngine::soundingMidi (*loaded.midi, piece);
                    if (! (effects == studio::MidiEffectSettings {}))
                        clip.midi = studio::renderMidiEffects (clip.midi, effects, song.tempo, clip.start);
                    clip.midi.length = clip.length;
                }
                else
                {
                    if (! loaded.audio)
                        loaded.audio = file.isAChildOf (folder) ? audioInfo (file) : std::nullopt;
                    if (! loaded.audio)
                    {
                        report.note (u ("Falta el archivo de una toma: ") + file.getFileName());
                        continue;
                    }
                    clip.file = file;
                    clip.offset = seconds (s.sourceOffset);
                    clip.length = std::min (clip.length, loaded.audio->seconds - clip.offset);
                    if (clip.length <= 0.0)
                        continue;
                    clip.gainDb = cx->getDoubleAttribute ("gain");
                    // Donde la corta otra toma, un fundido muy corto: que no chasquee
                    constexpr double cut = 0.002;
                    const double half = clip.length / 2.0;
                    clip.fadeIn = std::min (half, s.start == c.start ? seconds (c.fadeIn) : cut);
                    clip.fadeOut = std::min (half, s.start + s.length == c.end() ? seconds (c.fadeOut) : cut);
                }
                ++report.clips;
                t.clips.push_back (std::move (clip));
            }
            report.plugins += static_cast<int> (std::count_if (t.devices.begin(), t.devices.end(), [] (const Device& d) { return d.kind == Device::Kind::vst3; }));
            ++report.tracks;
            song.tracks.push_back (std::move (t));
        }
        return {};
    }

    namespace
    {
        void writeDevices (juce::XmlElement& owner, const std::vector<Device>& devices, const FindPlugin& findPlugin, Report& report)
        {
            auto* chain = owner.createNewChildElement ("CHAIN");
            int uid = 0;
            for (const auto& d : devices)
            {
                if (d.instrument)
                    continue;
                ++uid;
                juce::XmlElement* px = nullptr;
                if (d.kind == Device::Kind::vst3)
                {
                    px = chain->createNewChildElement ("PLUGIN");
                    const auto id = findPlugin != nullptr ? findPlugin (d.classId, false) : juce::String();
                    if (id.isEmpty())
                        report.note (u ("Plugins que no están instalados en este ordenador (sus ajustes se guardan por si los instalas): ") + d.name);
                    // Sin instalar, un identificador que lo encontrará en cuanto se busque
                    px->setAttribute ("id", id.isNotEmpty() ? id : "VST3-" + d.name + "-0-" + plugins::juceIdForClass (d.classId));
                    px->setAttribute ("name", d.name);
                    px->setAttribute ("class", d.classId);
                    px->setAttribute ("state", d.state.toBase64Encoding());
                    ++report.plugins;
                }
                else
                {
                    px = chain->createNewChildElement ("PEDAL");
                    px->setAttribute ("type", pedalFor (d.kind));
                    const auto* effect = dsp::fx::findEffect (pedalFor (d.kind));
                    for (const auto& p : effect->params)
                    {
                        auto* x = px->createNewChildElement ("PARAM");
                        const auto v = d.values.find (p.id);
                        x->setAttribute ("id", p.id);
                        x->setAttribute ("value", juce::jlimit (static_cast<double> (p.min), static_cast<double> (p.max), v != d.values.end() ? v->second : static_cast<double> (p.defaultValue)));
                    }
                }
                px->setAttribute ("bypass", d.bypassed);
                px->setAttribute ("uid", uid);
                for (const auto& [param, curve] : d.automation)
                {
                    if (curve.empty())
                        continue;
                    auto* ax = owner.createNewChildElement ("AUTOMATION");
                    ax->setAttribute ("target", "pedal");
                    ax->setAttribute ("item", uid);
                    ax->setAttribute ("param", param);
                    double low = 0.0, high = 1.0;
                    if (d.kind != Device::Kind::vst3)
                        for (const auto& p : dsp::fx::findEffect (pedalFor (d.kind))->params)
                            if (param == p.id)
                            {
                                low = static_cast<double> (p.min);
                                high = static_cast<double> (p.max);
                            }
                    ax->setAttribute ("min", low);
                    ax->setAttribute ("max", high);
                    ax->setAttribute ("shape", studio::automationShapeKey (studio::AutomationShape::linear));
                    ax->setAttribute ("points", writeCurve (curve));
                }
            }
        }

        void writeMixCurve (juce::XmlElement& owner, const char* target, const Curve& curve, double low, double high, int item = 0)
        {
            if (curve.empty())
                return;
            auto* ax = owner.createNewChildElement ("AUTOMATION");
            ax->setAttribute ("target", target);
            if (item != 0)
                ax->setAttribute ("item", item);
            ax->setAttribute ("min", low);
            ax->setAttribute ("max", high);
            ax->setAttribute ("shape", studio::automationShapeKey (juce::String (target) == "mute" ? studio::AutomationShape::stepped : studio::AutomationShape::linear));
            Curve limited = curve;
            for (auto& p : limited)
                p.value = juce::jlimit (low, high, p.value);
            ax->setAttribute ("points", writeCurve (limited));
        }

        /** Calcula el audio de una toma estirada y la deja sin estirar. */
        juce::String renderStretched (Clip& clip, const juce::File& audioFolder)
        {
            juce::AudioFormatManager formats;
            formats.registerBasicFormats();
            const std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (clip.file));
            if (reader == nullptr || clip.warp.size() < 2)
                return u ("No se puede leer ") + clip.file.getFileName();
            const double sr = reader->sampleRate;
            // Solo lo que suena, con las marcas dadas desde ahí
            const double from = clip.warp.front().second, to = clip.warp.back().second;
            const double length = clip.warp.back().first - clip.warp.front().first;
            if (! (to > from) || ! (length > 0.0))
                return u ("No se puede estirar ") + clip.file.getFileName();
            const auto count = static_cast<juce::int64> (std::llround ((to - from) * sr));
            if (count <= 0 || count > static_cast<juce::int64> (studio::maxClipMinutes * 60.0 * sr))
                return u ("Es demasiado largo para estirarlo: ") + clip.file.getFileName();
            juce::AudioBuffer<float> audio (juce::jlimit (1, 2, static_cast<int> (reader->numChannels)), static_cast<int> (count));
            audio.clear();
            reader->read (&audio, 0, static_cast<int> (count), static_cast<juce::int64> (std::llround (from * sr)), true, true);

            const double ratio = juce::jlimit (studio::minStretchRatio, studio::maxStretchRatio, length / (to - from));
            studio::PlacedClip all;
            all.length = count;
            auto stretched = std::abs (ratio - 1.0) > 1.0e-4 ? studio::stretchClip (audio, sr, all, ratio, 0.0).audio : std::move (audio);
            // Lo que cada marca se aparta de ese estirado parejo
            std::vector<studio::WarpMarker> markers;
            bool uneven = false;
            for (std::size_t i = 1; i + 1 < clip.warp.size(); ++i)
            {
                studio::WarpMarker m;
                m.source = static_cast<std::int64_t> (std::llround ((clip.warp[i].second - from) * ratio * sr));
                m.target = static_cast<std::int64_t> (std::llround ((clip.warp[i].first - clip.warp.front().first) * sr));
                uneven = uneven || std::abs (m.source - m.target) > static_cast<std::int64_t> (0.001 * sr);
                markers.push_back (m);
            }
            if (uneven)
                stretched = studio::renderWarp (stretched, sr, studio::tidyMarkers (std::move (markers), stretched.getNumSamples()), false);
            const auto file = audioFolder.getNonexistentChildFile (clip.file.getFileNameWithoutExtension() + "-tempo", ".wav", false);
            if (const auto error = studio::writeWav (file, stretched, sr, true); error.isNotEmpty())
                return error;
            clip.file = file;
            clip.offset = 0.0;
            clip.length = std::min (clip.length, stretched.getNumSamples() / sr);
            clip.warp.clear();
            return {};
        }
    }

    juce::String writeProject (Song& song, const juce::File& folder, const FindPlugin& findPlugin, const KeepGoing& keepGoing, Report& report)
    {
        const auto audioFolder = folder.getChildFile ("Audio");
        juce::XmlElement xml ("AMTPROJECT");
        xml.setAttribute ("version", 7);
        xml.setAttribute ("tempo", song.tempo.getInitialBpm());
        xml.setAttribute ("beatsPerBar", song.tempo.getInitialBeatsPerBar());
        xml.setAttribute ("midiFollowsTempo", true);
        if (! song.audioFollowsTempo)
            xml.setAttribute ("audioTempo", "stay");
        xml.setAttribute ("panLaw", static_cast<int> (studio::PanLaw::constantPowerCentre));
        xml.setAttribute ("master", juce::jlimit (0.0, 1.5, song.master.volume));
        for (const auto& c : song.tempo.getChanges())
        {
            auto* x = xml.createNewChildElement ("TEMPO");
            x->setAttribute ("bar", c.bar);
            x->setAttribute ("bpm", c.bpm);
            x->setAttribute ("beatsPerBar", c.beatsPerBar);
        }
        for (const auto& m : song.markers)
        {
            auto* x = xml.createNewChildElement ("MARKER");
            x->setAttribute ("time", m.seconds);
            x->setAttribute ("name", m.name);
        }
        auto* master = xml.createNewChildElement ("MASTER");
        writeDevices (*master, song.master.devices, findPlugin, report);
        writeMixCurve (*master, "volume", song.master.volumeCurve, 0.0, 1.5);

        std::size_t done = 0, total = 0;
        for (const auto& t : song.tracks)
            total += t.clips.size();
        const int maxTracks = studio::StudioEngine::maxTracks;
        if (static_cast<int> (song.tracks.size()) > maxTracks)
        {
            report.note (u ("La canción tiene más pistas de las que caben: se han dejado fuera las últimas."));
            song.tracks.resize (static_cast<std::size_t> (maxTracks));
        }
        std::set<int> buses;
        for (const auto& t : song.tracks)
            if (t.kind == Track::Kind::bus)
                buses.insert (t.id);

        for (auto& t : song.tracks)
        {
            auto* tx = xml.createNewChildElement ("TRACK");
            tx->setAttribute ("id", t.id);
            tx->setAttribute ("name", t.name);
            tx->setAttribute ("colour", t.colour.toString());
            tx->setAttribute ("source", t.kind == Track::Kind::bus ? "bus" : t.kind == Track::Kind::folder ? "folder" : t.kind == Track::Kind::midi ? "midi" : "input");
            tx->setAttribute ("stereo", t.stereo);
            if (t.volume > 1.5)
                report.note (u ("El volumen de alguna pista pasaba del máximo de aquí (+3,5 dB) y se ha quedado en él: ") + t.name);
            tx->setAttribute ("volume", juce::jlimit (0.0, 1.5, t.volume));
            tx->setAttribute ("pan", juce::jlimit (-1.0, 1.0, t.pan));
            tx->setAttribute ("mute", t.mute);
            tx->setAttribute ("solo", t.solo);
            if (t.folder != 0) tx->setAttribute ("folder", t.folder);
            if (buses.count (t.output) != 0) tx->setAttribute ("output", t.output);
            for (const auto& s : t.sends)
                if (buses.count (s.bus) != 0)
                {
                    auto* sx = tx->createNewChildElement ("SEND");
                    sx->setAttribute ("bus", s.bus);
                    sx->setAttribute ("level", juce::jlimit (0.0, 1.5, s.level));
                    sx->setAttribute ("pre", s.preFader);
                    writeMixCurve (*tx, "send", s.automation, 0.0, 1.5, s.bus);
                }
            writeDevices (*tx, t.devices, findPlugin, report);
            writeMixCurve (*tx, "volume", t.volumeCurve, 0.0, 1.5);
            writeMixCurve (*tx, "pan", t.panCurve, -1.0, 1.0);
            writeMixCurve (*tx, "mute", t.muteCurve, 0.0, 1.0);
            if (t.kind == Track::Kind::midi)
            {
                auto* ix = tx->createNewChildElement ("INSTRUMENT");
                const auto device = std::find_if (t.devices.begin(), t.devices.end(), [] (const Device& d) { return d.instrument && d.kind == Device::Kind::vst3; });
                const auto id = device != t.devices.end() && findPlugin != nullptr ? findPlugin (device->classId, true) : juce::String();
                if (device != t.devices.end())
                {
                    if (id.isEmpty())
                        report.note (u ("Plugins que no están instalados en este ordenador (sus ajustes se guardan por si los instalas): ") + device->name);
                    ix->setAttribute ("kind", pluginKind());
                    ix->setAttribute ("location", id.isNotEmpty() ? id : "VST3-" + device->name + "-0-" + plugins::juceIdForClass (device->classId));
                    ix->setAttribute ("name", device->name);
                    ix->setAttribute ("class", device->classId);
                    ix->setAttribute ("state", device->state.toBase64Encoding());
                    ++report.plugins;
                    if (! device->automation.empty())
                        report.note (u ("La automatización de los mandos del instrumento de «") + t.name + u ("» no se lleva."));
                }
                else
                {
                    ix->setAttribute ("kind", t.drums ? "builtin-drums" : "builtin");
                    report.note (u ("Pistas cuyo instrumento no se puede traer (suenan con el de este programa): ") + t.name);
                }
                ix->setAttribute ("drums", t.drums);
            }
            for (auto& c : t.clips)
            {
                if (keepGoing != nullptr && ! keepGoing (total > 0 ? static_cast<double> (done) / static_cast<double> (total) : 1.0))
                    return u ("Cancelado.");
                ++done;
                if (c.length <= 0.001 || c.start < 0.0 || c.isMidi() != (t.kind == Track::Kind::midi))
                    continue;
                if (! c.warp.empty())
                    if (const auto error = renderStretched (c, audioFolder); error.isNotEmpty())
                    {
                        report.note (error);
                        continue;
                    }
                auto file = c.file;
                if (c.isMidi())
                {
                    c.midi.length = c.length;
                    c.midi.normalise();
                    const auto base = juce::File::createLegalFileName (t.name).trim();
                    file = audioFolder.getNonexistentChildFile (base.isNotEmpty() ? base : juce::String ("midi"), ".mid", false);
                    if (const auto error = studio::writeMidiClip (file, c.midi, song.tempo, c.start, t.drums ? 9 : 0); error.isNotEmpty())
                        return error;
                }
                auto* cx = tx->createNewChildElement ("CLIP");
                cx->setAttribute ("file", file.getRelativePathFrom (folder).replaceCharacter ('\\', '/'));
                cx->setAttribute ("start", c.start);
                cx->setAttribute ("offset", c.offset);
                cx->setAttribute ("length", c.length);
                if (c.fadeIn > 0.0)  cx->setAttribute ("fadeIn", c.fadeIn);
                if (c.fadeOut > 0.0) cx->setAttribute ("fadeOut", c.fadeOut);
                if (std::abs (c.gainDb) > 1.0e-3)
                    cx->setAttribute ("gain", juce::jlimit (static_cast<double> (studio::minClipGainDb), static_cast<double> (studio::maxClipGainDb), c.gainDb));
                ++report.clips;
            }
            ++report.tracks;
        }
        if (! xml.writeTo (folder.getChildFile ("project.xml")))
            return u ("No se pudo escribir ") + folder.getChildFile ("project.xml").getFullPathName();
        return {};
    }

    juce::String importSong (const juce::File& wantedFolder, const std::function<juce::String (const juce::File&, Song&)>& fill,
                             const FindPlugin& findPlugin, const KeepGoing& keepGoing, Report& report, juce::File& projectFolder)
    {
        const auto folder = studio::freeFolder (wantedFolder);
        const auto audioFolder = folder.getChildFile ("Audio");
        if (! folder.createDirectory() || ! audioFolder.createDirectory())
            return u ("No se puede crear la carpeta ") + folder.getFullPathName();
        Song song;
        // Leer y descomprimir es la primera mitad; escribir (y estirar), la segunda
        auto error = fill (audioFolder, song);
        if (error.isEmpty() && song.tracks.empty())
            error = u ("El archivo no tiene ninguna pista.");
        if (error.isEmpty())
            error = writeProject (song, folder, findPlugin, [&keepGoing] (double p) { return keepGoing == nullptr || keepGoing (0.5 + 0.5 * p); }, report);
        if (error.isNotEmpty())
        {
            folder.deleteRecursively();         // la acaba de crear esta función
            return error;
        }
        projectFolder = folder;
        return {};
    }
}
