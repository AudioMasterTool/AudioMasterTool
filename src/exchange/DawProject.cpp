#include "exchange/DawProject.h"

#include "i18n/I18n.h"
#include "plugins/Vst3Preset.h"
#include "studio/AudioClip.h"
#include "studio/CountedFile.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <memory>
#include <set>
#include <utility>

#ifndef JUCE_APPLICATION_VERSION_STRING
 #define JUCE_APPLICATION_VERSION_STRING "0"
#endif

namespace amt::exchange
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }
        double toDb (double gain) { return 20.0 * std::log10 (std::max (1.0e-6, gain)); }
        double fromDb (double db) { return db <= -120.0 ? 0.0 : std::pow (10.0, db / 20.0); }

        // Un mando de aquí con su sitio en los dispositivos genéricos: allí las duraciones van en segundos
        struct GenericParam { const char* element; const char* param; const char* unit; double scale; };
        const std::vector<GenericParam>& genericParams (Device::Kind kind)
        {
            // En el orden que pide el esquema
            static const std::vector<GenericParam> compressor { { "Attack", "attack", "seconds", 0.001 }, { "OutputGain", "makeup", "decibel", 1.0 },
                                                                { "Ratio", "ratio", "percent", 1.0 }, { "Release", "release", "seconds", 0.001 },
                                                                { "Threshold", "threshold", "decibel", 1.0 } };
            static const std::vector<GenericParam> gate { { "Release", "release", "seconds", 0.001 }, { "Threshold", "threshold", "decibel", 1.0 } };
            static const std::vector<GenericParam> limiter { { "InputGain", "gain", "decibel", 1.0 }, { "Release", "release", "seconds", 0.001 },
                                                             { "Threshold", "ceiling", "decibel", 1.0 } };
            static const std::vector<GenericParam> none;
            return kind == Device::Kind::compressor ? compressor : kind == Device::Kind::gate ? gate : kind == Device::Kind::limiter ? limiter : none;
        }
        /** El ratio va en tanto por ciento de reducción (1:1 = 0 %, ∞:1 = 100 %). */
        double ratioToPercent (double ratio) { return 100.0 * (1.0 - 1.0 / std::max (1.0, ratio)); }
        double percentToRatio (double percent) { return 1.0 / std::max (0.01, 1.0 - juce::jlimit (0.0, 100.0, percent) / 100.0); }
        double toGeneric (const GenericParam& p, double v) { return juce::String (p.param) == "ratio" ? ratioToPercent (v) : v * p.scale; }
        double fromGeneric (const GenericParam& p, double v, const juce::String& unit)
        {
            if (juce::String (p.param) == "ratio")
                return unit == "percent" ? percentToRatio (v) : v;
            return v / p.scale;
        }

        // =================================================================================
        class Writer
        {
        public:
            Writer (const Song& s, Report& r) : song (s), report (r) {}

            DawProjectContents make()
            {
                out.project = std::make_unique<juce::XmlElement> ("Project");
                auto& root = *out.project;
                root.setAttribute ("version", "1.0");
                auto* app = root.createNewChildElement ("Application");
                app->setAttribute ("name", "AudioMasterTool");
                app->setAttribute ("version", JUCE_APPLICATION_VERSION_STRING);

                auto* transport = root.createNewChildElement ("Transport");
                const auto tempoId = real (*transport, "Tempo", "bpm", song.tempo.getInitialBpm(), studio::TempoMap::minBpm, studio::TempoMap::maxBpm, "Tempo");
                auto* signature = transport->createNewChildElement ("TimeSignature");
                signature->setAttribute ("denominator", 4);
                signature->setAttribute ("numerator", song.tempo.getInitialBeatsPerBar());
                const auto signatureId = newId();
                signature->setAttribute ("id", signatureId);

                // Primero los identificadores: un canal puede apuntar a otro que se escribe después
                masterChannel = newId();
                for (const auto& t : song.tracks)
                {
                    trackIds[t.id] = newId();
                    channelIds[t.id] = newId();
                }
                auto* structure = root.createNewChildElement ("Structure");
                writeTracks (*structure, 0);
                writeTrack (*structure, song.master, true);

                auto* arrangement = root.createNewChildElement ("Arrangement");
                arrangement->setAttribute ("id", newId());
                auto* lanes = arrangement->createNewChildElement ("Lanes");
                lanes->setAttribute ("timeUnit", "beats");
                lanes->setAttribute ("id", newId());
                for (const auto& t : song.tracks)
                    writeLanes (*lanes, t, trackIds[t.id]);
                writeLanes (*lanes, song.master, masterTrack);

                if (! song.markers.empty())
                {
                    auto* markers = arrangement->createNewChildElement ("Markers");
                    markers->setAttribute ("timeUnit", "beats");
                    markers->setAttribute ("id", newId());
                    for (const auto& m : song.markers)
                    {
                        auto* x = markers->createNewChildElement ("Marker");
                        x->setAttribute ("time", beat (m.seconds));
                        x->setAttribute ("name", m.name);
                    }
                }
                if (! song.tempo.isConstant())
                {
                    auto* tempo = arrangement->createNewChildElement ("TempoAutomation");
                    tempo->setAttribute ("timeUnit", "beats");
                    tempo->setAttribute ("unit", "bpm");
                    tempo->setAttribute ("id", newId());
                    tempo->createNewChildElement ("Target")->setAttribute ("parameter", tempoId);
                    const auto point = [tempo] (double at, double bpm)
                    {
                        auto* x = tempo->createNewChildElement ("RealPoint");
                        x->setAttribute ("time", at);
                        x->setAttribute ("value", bpm);
                        x->setAttribute ("interpolation", "hold");
                    };
                    point (0.0, song.tempo.getInitialBpm());
                    for (const auto& c : song.tempo.getChanges())
                        point (song.tempo.beatOfBar (c.bar), c.bpm);
                    if (song.tempo.hasMeterChanges())
                    {
                        auto* meter = arrangement->createNewChildElement ("TimeSignatureAutomation");
                        meter->setAttribute ("timeUnit", "beats");
                        meter->setAttribute ("id", newId());
                        meter->createNewChildElement ("Target")->setAttribute ("parameter", signatureId);
                        int last = -1;
                        const auto change = [meter, &last] (double at, int beats)
                        {
                            if (std::exchange (last, beats) == beats)
                                return;
                            auto* x = meter->createNewChildElement ("TimeSignaturePoint");
                            x->setAttribute ("time", at);
                            x->setAttribute ("numerator", beats);
                            x->setAttribute ("denominator", 4);
                        };
                        change (0.0, song.tempo.getInitialBeatsPerBar());
                        for (const auto& c : song.tempo.getChanges())
                            change (song.tempo.beatOfBar (c.bar), c.beatsPerBar);
                    }
                }
                root.createNewChildElement ("Scenes");
                out.metadata = std::make_unique<juce::XmlElement> ("MetaData");
                out.metadata->createNewChildElement ("Title")->addTextElement (song.title);
                return std::move (out);
            }

        private:
            juce::String newId() { return "id" + juce::String (lastId++); }
            double beat (double seconds) const { return song.tempo.beatAtSeconds (seconds); }

            juce::String real (juce::XmlElement& parent, const char* tag, const char* unit, double value, double low, double high, const juce::String& name)
            {
                auto* x = parent.createNewChildElement (tag);
                x->setAttribute ("max", high);
                x->setAttribute ("min", low);
                x->setAttribute ("unit", unit);
                x->setAttribute ("value", value);
                const auto id = newId();
                x->setAttribute ("id", id);
                x->setAttribute ("name", name);
                return id;
            }
            juce::String boolean (juce::XmlElement& parent, const char* tag, bool value, const juce::String& name)
            {
                auto* x = parent.createNewChildElement (tag);
                x->setAttribute ("value", value ? "true" : "false");
                const auto id = newId();
                x->setAttribute ("id", id);
                x->setAttribute ("name", name);
                return id;
            }

            /** Una curva que se escribirá en la zona de su pista. */
            struct Automation { juce::String parameter, unit; Curve curve; bool isBool = false; };

            void writeTracks (juce::XmlElement& parent, int folder)
            {
                for (const auto& t : song.tracks)
                    if (t.folder == folder || (folder == 0 && trackIds.count (t.folder) == 0))
                        writeTrack (parent, t, false);
            }

            void writeTrack (juce::XmlElement& parent, const Track& t, bool master)
            {
                auto* x = parent.createNewChildElement ("Track");
                const bool hasChildren = ! master && std::any_of (song.tracks.begin(), song.tracks.end(), [&t] (const Track& o) { return o.folder == t.id; });
                x->setAttribute ("contentType", master ? "audio notes" : t.kind == Track::Kind::folder ? "tracks"
                                                : t.kind == Track::Kind::midi ? "notes" : t.kind == Track::Kind::bus && hasChildren ? "audio tracks" : "audio");
                x->setAttribute ("loaded", "true");
                if (master)
                    masterTrack = newId();
                x->setAttribute ("id", master ? masterTrack : trackIds[t.id]);
                x->setAttribute ("name", t.name);
                if (! master)
                    x->setAttribute ("color", "#" + t.colour.toDisplayString (false).toLowerCase());
                auto& curves = automation[master ? 0 : t.id];

                if (t.kind != Track::Kind::folder)
                {
                    auto* c = x->createNewChildElement ("Channel");
                    c->setAttribute ("audioChannels", 2);
                    if (! master)
                        c->setAttribute ("destination", channelIds.count (t.output) != 0 ? channelIds[t.output] : masterChannel);
                    const bool sentTo = std::any_of (song.tracks.begin(), song.tracks.end(), [&t] (const Track& o)
                        { return std::any_of (o.sends.begin(), o.sends.end(), [&t] (const Send& s) { return s.bus == t.id; }); });
                    c->setAttribute ("role", master ? "master" : t.kind != Track::Kind::bus ? "regular" : sentTo ? "effect" : "submix");
                    c->setAttribute ("solo", t.solo ? "true" : "false");
                    c->setAttribute ("id", master ? masterChannel : channelIds[t.id]);
                    if (! t.devices.empty())
                    {
                        auto* devices = c->createNewChildElement ("Devices");
                        for (const auto& d : t.devices)
                            writeDevice (*devices, d, curves);
                    }
                    curves.push_back ({ boolean (*c, "Mute", t.mute, "Mute"), {}, t.muteCurve, true });
                    auto pan = t.panCurve;
                    for (auto& p : pan)
                        p.value = (p.value + 1.0) * 0.5;
                    curves.push_back ({ real (*c, "Pan", "normalized", (t.pan + 1.0) * 0.5, 0.0, 1.0, "Pan"), "normalized", std::move (pan) });
                    if (! t.sends.empty())
                    {
                        auto* sends = c->createNewChildElement ("Sends");
                        for (const auto& s : t.sends)
                            if (channelIds.count (s.bus) != 0)
                            {
                                auto* sx = sends->createNewChildElement ("Send");
                                sx->setAttribute ("destination", channelIds[s.bus]);
                                sx->setAttribute ("type", s.preFader ? "pre" : "post");
                                sx->setAttribute ("id", newId());
                                curves.push_back ({ real (*sx, "Volume", "linear", s.level, 0.0, 2.0, "Send"), "linear", s.automation });
                            }
                    }
                    curves.push_back ({ real (*c, "Volume", "linear", t.volume, 0.0, 2.0, "Volume"), "linear", t.volumeCurve });
                }
                if (hasChildren)
                    writeTracks (*x, t.id);
            }

            void writeDevice (juce::XmlElement& parent, const Device& d, std::vector<Automation>& curves)
            {
                static constexpr const char* tags[] { "Vst3Plugin", "Equalizer", "Compressor", "NoiseGate", "Limiter" };
                auto* x = parent.createNewChildElement (tags[static_cast<int> (d.kind)]);
                const bool vst3 = d.kind == Device::Kind::vst3;
                if (vst3 && d.classId.isNotEmpty())
                    x->setAttribute ("deviceID", d.classId);
                x->setAttribute ("deviceName", d.name);
                x->setAttribute ("deviceRole", d.instrument ? "instrument" : "audioFX");
                x->setAttribute ("loaded", "true");
                x->setAttribute ("id", newId());
                x->setAttribute ("name", d.name);
                const auto value = [&d] (const char* param) { const auto v = d.values.find (param); return v != d.values.end() ? v->second : 0.0; };
                const auto curveOf = [&d] (const juce::String& param) { const auto c = d.automation.find (param); return c != d.automation.end() ? c->second : Curve(); };

                if (vst3)
                {
                    auto* params = x->createNewChildElement ("Parameters");
                    for (const auto& [param, curve] : d.automation)
                    {
                        const auto id = real (*params, "RealParameter", "normalized", curveAt (curve, 0.0), 0.0, 1.0, param);
                        params->getChildByAttribute ("id", id)->setAttribute ("parameterID", static_cast<int> (static_cast<juce::uint32> (param.getLargeIntValue())));
                        curves.push_back ({ id, "normalized", curve });
                    }
                }
                boolean (*x, "Enabled", ! d.bypassed, "On/Off");
                if (vst3)
                {
                    const auto preset = plugins::toVstPreset (d.classId, d.state);
                    if (preset.isEmpty())
                        report.note (u ("Plugins que van sin sus ajustes (ábrelos una vez aquí y guarda la canción): ") + d.name);
                    else
                    {
                        const auto path = "plugins/" + juce::String (out.states.size() + 1) + "-" + juce::File::createLegalFileName (d.name).retainCharacters ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_ ") + ".vstpreset";
                        x->createNewChildElement ("State")->setAttribute ("path", path);
                        out.states[path] = preset;
                    }
                    return;
                }
                if (d.kind == Device::Kind::eq)
                {
                    int index = 0;
                    const auto band = [&] (const char* type, const juce::String& freq, const juce::String& gain, const juce::String& q)
                    {
                        auto* b = x->createNewChildElement ("Band");
                        b->setAttribute ("type", type);
                        b->setAttribute ("order", index++);
                        const auto add = [&] (const char* tag, const char* unit, const juce::String& param, double low, double high)
                        {
                            if (param.isNotEmpty())
                                curves.push_back ({ real (*b, tag, unit, value (param.toRawUTF8()), low, high, tag), unit, curveOf (param) });
                        };
                        add ("Freq", "hertz", freq, 20.0, 20000.0);
                        add ("Gain", "decibel", gain, -18.0, 18.0);
                        add ("Q", "linear", q, 0.1, 10.0);
                        boolean (*b, "Enabled", true, "On/Off");
                    };
                    if (value ("hpSlope") > 0.5) band ("highPass", "hpFreq", {}, {});
                    band ("lowShelf", "lowFreq", "lowGain", {});
                    for (int i = 1; i <= 4; ++i)
                    {
                        const auto n = "b" + juce::String (i);
                        band ("bell", n + "Freq", n + "Gain", n + "Q");
                    }
                    band ("highShelf", "highFreq", "highGain", {});
                    if (value ("lpSlope") > 0.5) band ("lowPass", "lpFreq", {}, {});
                    if (value ("hpSlope") > 1.5 || value ("lpSlope") > 1.5)
                        report.note (u ("La pendiente de los filtros de paso del EQ paramétrico no se puede decir en DAWproject: revísala."));
                    curves.push_back ({ real (*x, "OutputGain", "decibel", value ("output"), -18.0, 18.0, "OutputGain"), "decibel", curveOf ("output") });
                    return;
                }
                for (const auto& p : genericParams (d.kind))
                {
                    auto curve = curveOf (p.param);
                    for (auto& point : curve)
                        point.value = toGeneric (p, point.value);
                    const bool db = juce::String (p.unit) == "decibel", percent = juce::String (p.unit) == "percent";
                    curves.push_back ({ real (*x, p.element, p.unit, toGeneric (p, value (p.param)), db ? -90.0 : 0.0, db ? 24.0 : percent ? 100.0 : 5.0, p.element), p.unit, std::move (curve) });
                }
            }

            void writeLanes (juce::XmlElement& parent, const Track& t, const juce::String& trackId)
            {
                if (t.kind == Track::Kind::folder)
                    return;
                auto* lanes = parent.createNewChildElement ("Lanes");
                lanes->setAttribute ("track", trackId);
                lanes->setAttribute ("id", newId());
                auto* clips = lanes->createNewChildElement ("Clips");
                clips->setAttribute ("id", newId());
                for (const auto& c : t.clips)
                    writeClip (*clips, c, t.drums ? 9 : 0);
                for (const auto& a : automation[&t == &song.master ? 0 : t.id])
                {
                    if (a.curve.empty())
                        continue;
                    auto* points = lanes->createNewChildElement ("Points");
                    if (! a.isBool)
                        points->setAttribute ("unit", a.unit);
                    points->setAttribute ("id", newId());
                    points->createNewChildElement ("Target")->setAttribute ("parameter", a.parameter);
                    writePoints (*points, a.curve, a.isBool);
                }
            }

            /** Una recta en segundos no lo es en pulsos si cambia el tempo por el camino: se pone un punto en cada cambio. */
            void writePoints (juce::XmlElement& parent, const Curve& curve, bool isBool)
            {
                const auto add = [&] (double seconds, double value, bool hold)
                {
                    auto* x = parent.createNewChildElement (isBool ? "BoolPoint" : "RealPoint");
                    x->setAttribute ("time", beat (seconds));
                    if (isBool)
                        x->setAttribute ("value", value > 0.5 ? "true" : "false");
                    else
                    {
                        x->setAttribute ("value", value);
                        x->setAttribute ("interpolation", hold ? "hold" : "linear");
                    }
                };
                for (std::size_t i = 0; i < curve.size(); ++i)
                {
                    add (curve[i].seconds, curve[i].value, curve[i].hold);
                    if (! curve[i].hold && ! isBool && i + 1 < curve.size())
                        for (const auto& c : song.tempo.getChanges())
                            if (const double at = song.tempo.secondsOfBar (c.bar); at > curve[i].seconds && at < curve[i + 1].seconds)
                                add (at, curveAt (curve, at), false);
                }
            }

            void writeClip (juce::XmlElement& parent, const Clip& c, int channel)
            {
                auto* x = parent.createNewChildElement ("Clip");
                const double from = beat (c.start);
                x->setAttribute ("time", from);
                x->setAttribute ("duration", beat (c.end()) - from);
                if (! c.isMidi())
                {
                    x->setAttribute ("contentTimeUnit", "seconds");
                    x->setAttribute ("playStart", c.offset);
                    x->setAttribute ("playStop", c.offset + c.length);
                    if (c.fadeIn > 0.0 || c.fadeOut > 0.0)
                    {
                        x->setAttribute ("fadeTimeUnit", "seconds");
                        x->setAttribute ("fadeInTime", c.fadeIn);
                        x->setAttribute ("fadeOutTime", c.fadeOut);
                    }
                    x->setAttribute ("name", c.name);
                    auto* content = x;
                    if (std::abs (c.gainDb) > 1.0e-3)
                    {
                        content = x->createNewChildElement ("Lanes");
                        content->setAttribute ("id", newId());
                    }
                    writeAudio (*content, c.file);
                    if (content != x)
                    {
                        auto* gain = content->createNewChildElement ("Points");
                        gain->setAttribute ("unit", "linear");
                        gain->setAttribute ("id", newId());
                        gain->createNewChildElement ("Target")->setAttribute ("expression", "gain");
                        auto* p = gain->createNewChildElement ("RealPoint");
                        p->setAttribute ("time", c.offset);
                        p->setAttribute ("value", fromDb (c.gainDb));
                        p->setAttribute ("interpolation", "hold");
                    }
                    return;
                }
                x->setAttribute ("contentTimeUnit", "beats");
                x->setAttribute ("playStart", 0.0);
                x->setAttribute ("name", c.name);
                auto* content = x;
                if (! c.midi.controls.empty())
                {
                    content = x->createNewChildElement ("Lanes");
                    content->setAttribute ("id", newId());
                }
                auto* notes = content->createNewChildElement ("Notes");
                notes->setAttribute ("id", newId());
                for (const auto& n : c.midi.notes)
                {
                    auto* nx = notes->createNewChildElement ("Note");
                    const double at = beat (c.start + n.start);
                    nx->setAttribute ("time", at - from);
                    nx->setAttribute ("duration", beat (c.start + n.start + n.length) - at);
                    nx->setAttribute ("channel", channel);
                    nx->setAttribute ("key", n.pitch);
                    nx->setAttribute ("vel", n.velocity / 127.0);
                    if (n.bend.empty())
                        continue;
                    auto* bend = nx->createNewChildElement ("Points");
                    bend->setAttribute ("unit", "semitones");
                    bend->setAttribute ("id", newId());
                    bend->createNewChildElement ("Target")->setAttribute ("expression", "transpose");
                    for (const auto& b : n.bend)
                    {
                        auto* p = bend->createNewChildElement ("RealPoint");
                        p->setAttribute ("time", beat (c.start + n.start + b.seconds) - at);
                        p->setAttribute ("value", b.semitones);
                        p->setAttribute ("interpolation", "linear");
                    }
                }
                std::set<int> numbers;
                for (const auto& p : c.midi.controls)
                    numbers.insert (p.number);
                for (const int number : numbers)
                {
                    auto* points = content->createNewChildElement ("Points");
                    points->setAttribute ("unit", "normalized");
                    points->setAttribute ("id", newId());
                    auto* target = points->createNewChildElement ("Target");
                    target->setAttribute ("expression", "channelController");
                    target->setAttribute ("channel", channel);
                    target->setAttribute ("controller", number);
                    for (const auto& p : c.midi.controls)
                        if (p.number == number)
                        {
                            auto* px = points->createNewChildElement ("RealPoint");
                            px->setAttribute ("time", beat (c.start + p.seconds) - from);
                            px->setAttribute ("value", p.value / 127.0);
                            px->setAttribute ("interpolation", p.ramp ? "linear" : "hold");
                        }
                }
            }

            void writeAudio (juce::XmlElement& parent, const juce::File& file)
            {
                auto& known = audio[file.getFullPathName()];
                if (known.first.isEmpty())
                {
                    known.second = audioInfo (file).value_or (AudioInfo { 48000.0, 0.0, 2, 0 });
                    auto name = file.getFileName();
                    for (int n = 2; out.audio.count ("audio/" + name) != 0; ++n)
                        name = file.getFileNameWithoutExtension() + " (" + juce::String (n) + ")" + file.getFileExtension();
                    known.first = "audio/" + name;
                    out.audio[known.first] = file;
                }
                auto* x = parent.createNewChildElement ("Audio");
                x->setAttribute ("algorithm", "raw");
                x->setAttribute ("channels", known.second.channels);
                x->setAttribute ("sampleRate", juce::roundToInt (known.second.sampleRate));
                x->setAttribute ("duration", known.second.seconds);
                x->setAttribute ("id", newId());
                x->createNewChildElement ("File")->setAttribute ("path", known.first);
            }

            const Song& song;
            Report& report;
            DawProjectContents out;
            int lastId = 0;
            juce::String masterChannel, masterTrack;
            std::map<int, juce::String> trackIds, channelIds;
            std::map<int, std::vector<Automation>> automation;          // por pista (0: el máster)
            std::map<juce::String, std::pair<juce::String, AudioInfo>> audio;
        };

        // =================================================================================
        enum class Unit { beats, seconds };

        /** Un trozo de línea de tiempo dentro de otra: tiempo de dentro + shift = tiempo de la canción, en su unidad. */
        struct Frame
        {
            Unit unit = Unit::beats;
            double shift = 0.0;
            double from = 0.0, to = std::numeric_limits<double>::max();     // lo que se oye (segundos de la canción)
        };

        class Reader
        {
        public:
            Reader (const juce::File& f, const juce::File& folder, Song& s, const KeepGoing& k, Report& r)
                : file (f), audioFolder (folder), song (s), keepGoing (k), report (r), zip (f) {}

            juce::String read()
            {
                if (zip.getNumEntries() <= 0 || zip.getNumEntries() > 100000)
                    return notOne();
                const auto text = load ("project.xml", 512 * 1024 * 1024).toString();
                // Un DOCTYPE no pinta nada aquí y podría traer entidades que se multiplican
                if (text.isEmpty() || text.contains ("<!DOCTYPE") || text.contains ("<!ENTITY"))
                    return notOne();
                root = juce::parseXML (text);
                if (root == nullptr || ! root->hasTagName ("Project"))
                    return notOne();
                song = {};
                song.title = file.getFileNameWithoutExtension();
                index (*root);

                const auto* arrangement = root->getChildByName ("Arrangement");
                readTempo (arrangement);
                song.master.name = u ("Máster");
                if (const auto* structure = root->getChildByName ("Structure"))
                    readStructure (*structure, 0);
                resolveRoutes();
                if (arrangement != nullptr)
                {
                    if (const auto* lanes = arrangement->getChildByName ("Lanes"))
                        readTimeline (*lanes, { unitOf (*lanes, Unit::beats), 0.0 }, -1);
                    if (const auto* markers = arrangement->getChildByName ("Markers"))
                        readMarkers (*markers, { unitOf (*markers, Unit::beats), 0.0 });
                }
                if (cancelled)
                    return u ("Cancelado.");
                finishTracks();
                if (const auto* scenes = root->getChildByName ("Scenes"); scenes != nullptr && scenes->getNumChildElements() > 0)
                    report.note (u ("Las escenas (lanzador de clips) no se importan: solo la canción montada en el tiempo."));
                return {};
            }

        private:
            juce::String notOne() const { return u ("No es un DAWproject, o está dañado: ") + file.getFileName(); }

            juce::MemoryBlock load (const juce::String& path, juce::int64 limit)
            {
                juce::MemoryBlock data;
                const int at = zip.getIndexOfFileName (path.replaceCharacter ('\\', '/'));
                if (at < 0 || zip.getEntry (at)->uncompressedSize > limit)
                    return data;
                if (const std::unique_ptr<juce::InputStream> in (zip.createStreamForEntry (at)); in != nullptr)
                    in->readIntoMemoryBlock (data, static_cast<juce::pointer_sized_int> (limit));
                return data;
            }

            void index (const juce::XmlElement& x)
            {
                if (x.hasAttribute ("id"))
                    byId[x.getStringAttribute ("id")] = &x;
                for (const auto* child : x.getChildIterator())
                    index (*child);
            }

            static double number (const juce::XmlElement& x, const char* name, double fallback = 0.0)
            {
                const auto text = x.getStringAttribute (name).trim();
                if (text.isEmpty())
                    return fallback;
                if (text.containsIgnoreCase ("inf"))
                    return text.startsWithChar ('-') ? -1.0e9 : 1.0e9;
                const double v = text.getDoubleValue();
                return std::isfinite (v) ? v : fallback;
            }

            static Unit unitOf (const juce::XmlElement& x, Unit inherited, const char* name = "timeUnit")
            {
                const auto text = x.getStringAttribute (name);
                return text == "seconds" ? Unit::seconds : text == "beats" ? Unit::beats : inherited;
            }

            double toSeconds (Unit unit, double t) const { return unit == Unit::seconds ? t : song.tempo.secondsAtBeat (t); }
            double fromSeconds (Unit unit, double s) const { return unit == Unit::seconds ? s : song.tempo.beatAtSeconds (s); }

            // --- Tempo -----------------------------------------------------------------------------------
            void readTempo (const juce::XmlElement* arrangement)
            {
                double bpm = 120.0;
                int beats = 4;
                const auto beatsOf = [this] (const juce::XmlElement& x)
                {
                    const double quarter = 4.0 * number (x, "numerator", 4.0) / std::max (1.0, number (x, "denominator", 4.0));
                    if (std::abs (quarter - std::round (quarter)) > 1.0e-6 || quarter > studio::TempoMap::maxBeatsPerBar || x.getIntAttribute ("denominator", 4) != 4)
                        report.note (u ("Los compases que no son de negras se pasan a negras (6/8 es 3/4): revisa el metrónomo."));
                    return juce::jlimit (1, studio::TempoMap::maxBeatsPerBar, static_cast<int> (std::lround (quarter)));
                };
                if (const auto* t = root->getChildByName ("Transport"))
                {
                    if (const auto* x = t->getChildByName ("Tempo"))
                        bpm = number (*x, "value", bpm);
                    if (const auto* x = t->getChildByName ("TimeSignature"))
                        beats = beatsOf (*x);
                }
                struct Change { double beat, bpm; bool ramp; };
                std::vector<Change> tempos;
                std::vector<std::pair<double, int>> meters;
                if (arrangement != nullptr)
                {
                    if (const auto* a = arrangement->getChildByName ("TempoAutomation"); a != nullptr && unitOf (*a, Unit::beats) == Unit::beats)
                        for (const auto* p : a->getChildWithTagNameIterator ("RealPoint"))
                            tempos.push_back ({ number (*p, "time"), number (*p, "value", bpm), p->getStringAttribute ("interpolation") == "linear" });
                    if (const auto* a = arrangement->getChildByName ("TimeSignatureAutomation"); a != nullptr && unitOf (*a, Unit::beats) == Unit::beats)
                        for (const auto* p : a->getChildWithTagNameIterator ("TimeSignaturePoint"))
                            meters.emplace_back (number (*p, "time"), beatsOf (*p));
                }
                std::stable_sort (tempos.begin(), tempos.end(), [] (const Change& a, const Change& b) { return a.beat < b.beat; });
                std::stable_sort (meters.begin(), meters.end(), [] (const auto& a, const auto& b) { return a.first < b.first; });
                const auto tempoAt = [&tempos, bpm] (double beat)
                {
                    double value = tempos.empty() ? bpm : tempos.front().bpm;
                    for (std::size_t i = 0; i < tempos.size() && tempos[i].beat <= beat + 1.0e-6; ++i)
                    {
                        value = tempos[i].bpm;
                        if (tempos[i].ramp && i + 1 < tempos.size() && tempos[i + 1].beat > beat)
                            value += (tempos[i + 1].bpm - value) * (beat - tempos[i].beat) / (tempos[i + 1].beat - tempos[i].beat);
                    }
                    return value;
                };
                // Aquí los cambios van a principio de compás: se mira cada uno
                double at = 0.0;
                const double last = std::max (tempos.empty() ? 0.0 : tempos.back().beat, meters.empty() ? 0.0 : meters.back().first);
                std::vector<studio::TempoChange> changes;
                std::size_t meter = 0;
                const auto advance = [&] { for (; meter < meters.size() && meters[meter].first <= at + 1.0e-6; ++meter) beats = meters[meter].second; };
                advance();
                const double firstBpm = tempoAt (0.0);
                const int firstBeats = beats;
                bool approximate = false;
                for (const auto& t : tempos)
                    approximate = approximate || (t.ramp && &t != &tempos.back() && std::abs ((&t)[1].bpm - t.bpm) > 1.0e-6);
                for (int bar = 2; at < last && bar <= studio::TempoMap::maxBar; ++bar)
                {
                    at += beats;
                    advance();
                    changes.push_back ({ bar, tempoAt (at), beats });
                }
                for (const auto& t : tempos)
                {
                    const double nearest = std::round (t.beat);
                    approximate = approximate || std::abs (t.beat - nearest) > 1.0e-3;
                }
                song.tempo = studio::TempoMap (firstBpm, firstBeats, std::move (changes));
                for (const auto& t : tempos)
                    if (! approximate && std::abs (song.tempo.bpmAtSeconds (song.tempo.secondsAtBeat (t.beat) + 1.0e-4) - juce::jlimit (studio::TempoMap::minBpm, studio::TempoMap::maxBpm, t.bpm)) > 0.01)
                        approximate = true;
                if (approximate)
                    report.note (u ("Los cambios de tempo graduales o a mitad de compás se han puesto al principio de cada compás."));
            }

            // --- Pistas ------------------------------------------------------------------------------------
            /** Adónde va una curva. */
            struct Target { enum class What { none, volume, pan, mute, send, device } what = What::none; int track = -1; int item = 0; juce::String param {}; const juce::XmlElement* x = nullptr; const GenericParam* generic = nullptr; };

            Track& trackAt (int i) { return i < 0 ? song.master : song.tracks[static_cast<std::size_t> (i)]; }

            void readStructure (const juce::XmlElement& parent, int folder)
            {
                for (const auto* x : parent.getChildIterator())
                {
                    // Un canal suelto solo lo es en la raíz: dentro de una pista es el suyo
                    if (! x->hasTagName ("Track") && ! (x->hasTagName ("Channel") && parent.hasTagName ("Structure")))
                        continue;
                    const auto* channel = x->hasTagName ("Channel") ? x : x->getChildByName ("Channel");
                    const auto role = channel != nullptr ? channel->getStringAttribute ("role") : juce::String();
                    if (role == "master")
                    {
                        trackOf[x->getStringAttribute ("id")] = -1;
                        masterId = channel->getStringAttribute ("id");
                        readChannel (*channel, -1);
                        readStructure (*x, folder);
                        continue;
                    }
                    if (role == "vca")
                    {
                        report.note (u ("Los VCA de otros programas no se importan: ") + x->getStringAttribute ("name"));
                        continue;
                    }
                    Track t;
                    const auto content = juce::StringArray::fromTokens (x->getStringAttribute ("contentType"), " ", {});
                    const bool group = x->getChildByName ("Track") != nullptr || content.contains ("tracks");
                    t.kind = group ? (channel != nullptr ? Track::Kind::bus : Track::Kind::folder)
                           : role == "effect" || role == "submix" || x->hasTagName ("Channel") ? Track::Kind::bus
                           : content.contains ("notes") && ! content.contains ("audio") ? Track::Kind::midi : Track::Kind::audio;
                    t.id = static_cast<int> (song.tracks.size()) + 1;
                    t.name = x->getStringAttribute ("name", u ("Pista ") + juce::String (t.id)).substring (0, 60);
                    if (const auto colour = x->getStringAttribute ("color").trimCharactersAtStart ("#"); colour.length() >= 6)
                        t.colour = juce::Colour (0xff000000u | static_cast<juce::uint32> (colour.substring (0, 6).getHexValue32()));
                    t.folder = folder;
                    const int at = static_cast<int> (song.tracks.size());
                    song.tracks.push_back (std::move (t));
                    trackOf[x->getStringAttribute ("id")] = at;
                    if (channel != nullptr)
                    {
                        channelOf[channel->getStringAttribute ("id")] = at;
                        routes.push_back ({ at, channel->getStringAttribute ("destination") });
                        readChannel (*channel, at);
                    }
                    if (group)
                        readStructure (*x, at + 1);
                }
            }

            static double linear (const juce::XmlElement& x, double value) { return linearFrom (x.getStringAttribute ("unit"), value); }
            static double linearFrom (const juce::String& unit, double value) { return unit == "decibel" ? fromDb (value) : unit == "percent" ? value / 100.0 : value; }

            static double panFrom (const juce::XmlElement& x, double value)
            {
                const double low = number (x, "min", x.getStringAttribute ("unit") == "linear" ? -1.0 : 0.0);
                const double high = number (x, "max", 1.0);
                return high > low ? juce::jlimit (-1.0, 1.0, 2.0 * (value - low) / (high - low) - 1.0) : 0.0;
            }

            void remember (const juce::XmlElement* x, Target target)
            {
                if (x == nullptr || ! x->hasAttribute ("id"))
                    return;
                target.x = x;
                targets[x->getStringAttribute ("id")] = target;
            }

            void readChannel (const juce::XmlElement& c, int at)
            {
                auto& t = trackAt (at);
                using What = Target::What;
                t.solo = c.getBoolAttribute ("solo");
                if (const auto* x = c.getChildByName ("Volume"))
                {
                    t.volume = std::max (0.0, linear (*x, number (*x, "value", 1.0)));
                    remember (x, { What::volume, at });
                }
                if (const auto* x = c.getChildByName ("Pan"))
                {
                    if (x->hasAttribute ("value"))
                        t.pan = panFrom (*x, number (*x, "value"));
                    remember (x, { What::pan, at });
                    if (at < 0 && std::abs (t.pan) > 0.01)
                        report.note (u ("El panorama del máster no se importa."));
                }
                if (const auto* x = c.getChildByName ("Mute"))
                {
                    t.mute = x->getBoolAttribute ("value");
                    remember (x, { What::mute, at });
                }
                if (const auto* sends = c.getChildByName ("Sends"))
                    for (const auto* s : sends->getChildWithTagNameIterator ("Send"))
                    {
                        const auto* v = s->getChildByName ("Volume");
                        const auto* enable = s->getChildByName ("Enable");
                        if (v == nullptr || (enable != nullptr && ! enable->getBoolAttribute ("value", true)))
                            continue;
                        t.sends.push_back ({ 0, linear (*v, number (*v, "value")), s->getStringAttribute ("type") == "pre", {} });
                        sendRoutes.push_back ({ at, static_cast<int> (t.sends.size()) - 1, s->getStringAttribute ("destination") });
                        remember (v, { What::send, at, static_cast<int> (t.sends.size()) - 1 });
                    }
                if (const auto* devices = c.getChildByName ("Devices"))
                    for (const auto* d : devices->getChildIterator())
                        readDevice (*d, at);
            }

            void readDevice (const juce::XmlElement& x, int at)
            {
                auto& t = trackAt (at);
                Device d;
                d.name = x.getStringAttribute ("deviceName", x.getStringAttribute ("name"));
                const auto role = x.getStringAttribute ("deviceRole");
                d.instrument = role == "instrument";
                if (const auto* e = x.getChildByName ("Enabled"))
                    d.bypassed = ! e->getBoolAttribute ("value", true);
                const int index = static_cast<int> (t.devices.size());
                if (x.hasTagName ("Vst3Plugin"))
                {
                    d.classId = x.getStringAttribute ("deviceID").removeCharacters ("{}-").toUpperCase();
                    if (const auto* s = x.getChildByName ("State"); s != nullptr && ! s->getBoolAttribute ("external"))
                    {
                        juce::String owner;
                        d.state = plugins::fromVstPreset (load (s->getStringAttribute ("path"), 1024 * 1024 * 1024), owner);
                        if (owner.isNotEmpty())
                            d.classId = owner;
                    }
                    if (d.classId.isEmpty())
                    {
                        report.note (u ("Plugins que no se pueden identificar: ") + d.name);
                        return;
                    }
                    if (role == "noteFX")
                    {
                        report.note (u ("Los efectos MIDI en plugin no se pueden usar aquí: ") + d.name);
                        return;
                    }
                    if (const auto* params = x.getChildByName ("Parameters"))
                        for (const auto* p : params->getChildIterator())
                            if (p->hasAttribute ("parameterID"))
                                remember (p, { Target::What::device, at, index, juce::String (static_cast<juce::int64> (static_cast<juce::uint32> (p->getStringAttribute ("parameterID").getLargeIntValue()))) });
                    t.devices.push_back (std::move (d));
                    return;
                }
                if (! x.hasTagName ("Equalizer") && ! x.hasTagName ("Compressor") && ! x.hasTagName ("NoiseGate") && ! x.hasTagName ("Limiter"))
                {
                    if (d.name.isNotEmpty())
                        report.note (u ("Efectos e instrumentos que no son VST3 (o son del otro programa) y no se pueden traer: ") + d.name);
                    return;
                }
                d.kind = x.hasTagName ("Equalizer") ? Device::Kind::eq : x.hasTagName ("Compressor") ? Device::Kind::compressor
                       : x.hasTagName ("NoiseGate") ? Device::Kind::gate : Device::Kind::limiter;
                const auto take = [&] (const juce::XmlElement* p, const juce::String& param)
                {
                    if (p == nullptr)
                        return;
                    d.values[param] = number (*p, "value");
                    remember (p, { Target::What::device, at, index, param });
                };
                if (d.kind == Device::Kind::eq)
                {
                    int bells = 0;
                    bool low = false, high = false, extra = false;
                    for (const auto* b : x.getChildWithTagNameIterator ("Band"))
                    {
                        if (const auto* e = b->getChildByName ("Enabled"); e != nullptr && ! e->getBoolAttribute ("value", true))
                            continue;
                        const auto type = b->getStringAttribute ("type");
                        const auto* freq = b->getChildByName ("Freq");
                        const auto* gain = b->getChildByName ("Gain");
                        if (type == "highPass" || type == "lowPass")
                        {
                            const juce::String n (type == "highPass" ? "hp" : "lp");
                            extra = extra || d.values.count (n + "Freq") != 0;
                            take (freq, n + "Freq");
                            d.values[n + "Slope"] = 1.0;
                        }
                        else if ((type == "lowShelf" && ! low) || (type == "highShelf" && ! high))
                        {
                            const juce::String n (type == "lowShelf" ? "low" : "high");
                            (type == "lowShelf" ? low : high) = true;
                            take (freq, n + "Freq");
                            take (gain, n + "Gain");
                        }
                        else if (type == "bell" && bells < 4)
                        {
                            const auto n = "b" + juce::String (++bells);
                            take (freq, n + "Freq");
                            take (gain, n + "Gain");
                            take (b->getChildByName ("Q"), n + "Q");
                        }
                        else
                            extra = true;
                    }
                    if (extra)
                        report.note (u ("Un ecualizador tenía bandas que no caben en el de aquí: ") + t.name);
                    take (x.getChildByName ("OutputGain"), "output");
                }
                else
                    for (const auto& p : genericParams (d.kind))
                        if (const auto* v = x.getChildByName (p.element))
                        {
                            d.values[p.param] = fromGeneric (p, number (*v, "value"), v->getStringAttribute ("unit"));
                            Target target { Target::What::device, at, index, p.param };
                            target.generic = &p;
                            remember (v, target);
                        }
                if (d.kind == Device::Kind::limiter)
                    if (const auto* v = x.getChildByName ("OutputGain"); v != nullptr && x.getChildByName ("Threshold") == nullptr)
                        take (v, "ceiling");
                t.devices.push_back (std::move (d));
            }

            void resolveRoutes()
            {
                for (const auto& [at, destination] : routes)
                    if (const auto c = channelOf.find (destination); c != channelOf.end() && c->second != at)
                    {
                        auto& bus = song.tracks[static_cast<std::size_t> (c->second)];
                        bus.kind = Track::Kind::bus;            // recibe sonido de otra: lo es, se llame como se llame
                        song.tracks[static_cast<std::size_t> (at)].output = bus.id;
                    }
                for (const auto& r : sendRoutes)
                    if (const auto c = channelOf.find (r.destination); c != channelOf.end() && r.track != c->second)
                    {
                        auto& bus = song.tracks[static_cast<std::size_t> (c->second)];
                        bus.kind = Track::Kind::bus;
                        trackAt (r.track).sends[static_cast<std::size_t> (r.send)].bus = bus.id;
                    }
                // Un grupo por el que no pasa nada es solo una carpeta
                for (auto& t : song.tracks)
                    if (t.kind == Track::Kind::bus && t.devices.empty() && std::abs (t.volume - 1.0) < 1.0e-6 && ! t.mute && t.sends.empty()
                        && std::any_of (song.tracks.begin(), song.tracks.end(), [&t] (const Track& o) { return o.folder == t.id; })
                        && std::none_of (song.tracks.begin(), song.tracks.end(), [&t] (const Track& o)
                               { return o.output == t.id || std::any_of (o.sends.begin(), o.sends.end(), [&t] (const Send& s) { return s.bus == t.id; }); }))
                        t.kind = Track::Kind::folder;
            }

            // --- Línea de tiempo -----------------------------------------------------------------------------
            /** Lo que se junta de una toma: sus notas van a una toma MIDI y cada audio, a una de audio. */
            struct Collected
            {
                std::vector<Clip> audio;
                std::vector<studio::MidiNote> notes;            // segundos de la canción
                std::vector<studio::ControlPoint> controls;
                bool hasNotes = false;
                int drumBalance = 0;                            // notas del canal 10 menos las demás
                double gain = 1.0;
                juce::String name;
            };

            void readMarkers (const juce::XmlElement& x, const Frame& frame)
            {
                for (const auto* m : x.getChildWithTagNameIterator ("Marker"))
                    if (const double at = toSeconds (frame.unit, number (*m, "time") + frame.shift); at >= 0.0)
                        song.markers.push_back ({ at, m->getStringAttribute ("name") });
            }

            void readTimeline (const juce::XmlElement& x, Frame frame, int track)
            {
                if (x.hasAttribute ("track"))
                    if (const auto t = trackOf.find (x.getStringAttribute ("track")); t != trackOf.end())
                        track = t->second;
                frame.unit = unitOf (x, frame.unit);
                if (x.hasTagName ("Lanes"))
                {
                    for (const auto* child : x.getChildIterator())
                        readTimeline (*child, frame, track);
                }
                else if (x.hasTagName ("markers") || x.hasTagName ("Markers"))
                    readMarkers (x, frame);
                else if (x.hasTagName ("Points"))
                    readAutomation (x, frame, track);
                else if (track >= 0 && x.hasTagName ("Clips"))
                {
                    for (const auto* c : x.getChildWithTagNameIterator ("Clip"))
                    {
                        if (cancelled)
                            return;
                        Collected all;
                        double from = 0.0, to = 0.0;
                        readClip (*c, frame, all, 0, &from, &to);
                        place (all, track, from, to);
                    }
                }
                else if (track >= 0 && (x.hasTagName ("Notes") || x.hasTagName ("Audio") || x.hasTagName ("Warps")))
                {
                    Collected all;
                    readContent (x, frame, all, 0);
                    double end = 0.0;
                    for (const auto& n : all.notes)
                        end = std::max (end, n.start + n.length);
                    place (all, track, 0.0, end);
                }
            }

            const juce::XmlElement* contentOf (const juce::XmlElement& clip) const
            {
                if (const auto found = byId.find (clip.getStringAttribute ("reference")); clip.hasAttribute ("reference") && found != byId.end())
                    return found->second;
                return clip.getFirstChildElement();
            }

            void readClip (const juce::XmlElement& c, const Frame& frame, Collected& all, int depth, double* startOut = nullptr, double* endOut = nullptr)
            {
                const auto* content = contentOf (c);
                if (content == nullptr || depth > 12)
                    return;
                if (! c.getBoolAttribute ("enable", true))
                {
                    report.note (u ("Las tomas desactivadas no se importan."));
                    return;
                }
                if (all.name.isEmpty())
                    all.name = c.getStringAttribute ("name");
                const double time = number (c, "time") + frame.shift;
                double start = toSeconds (frame.unit, time);
                const auto inner = unitOf (c, frame.unit, "contentTimeUnit");
                const double playStart = number (c, "playStart");
                double end = 0.0;
                if (c.hasAttribute ("duration"))
                    end = toSeconds (frame.unit, time + number (c, "duration"));
                else if (c.hasAttribute ("playStop"))
                    end = toSeconds (inner, fromSeconds (inner, start) + number (c, "playStop") - playStart);
                else
                    end = start + lengthOf (*content, inner);
                const double fadeIn = fade (c, "fadeInTime", frame, start), fadeOut = fade (c, "fadeOutTime", frame, end);
                const double anchor = start;
                if (fadeIn < 0.0)           // fundido cruzado: la toma empieza antes
                    start += fadeIn;
                const std::size_t firstAudio = all.audio.size();
                if (startOut != nullptr)
                {
                    *startOut = std::max (0.0, start);
                    *endOut = end;
                }

                Frame play { inner, fromSeconds (inner, anchor) - playStart, std::max (frame.from, start), std::min (frame.to, end) };
                if (! (play.to > play.from))
                    return;
                const double loopStart = number (c, "loopStart"), loopEnd = number (c, "loopEnd");
                if (c.hasAttribute ("loopEnd") && loopEnd - loopStart > 1.0e-3 && toSeconds (inner, play.shift + loopEnd) < play.to - 1.0e-3)
                {
                    // Cada vuelta, un trozo
                    double shift = play.shift;
                    for (int turn = 0; turn < 10000; ++turn)
                    {
                        Frame part = play;
                        part.shift = shift;
                        if (turn > 0)
                            part.from = std::max (part.from, toSeconds (inner, shift + loopStart));
                        part.to = std::min (part.to, toSeconds (inner, shift + loopEnd));
                        if (part.to > part.from)
                            readContent (*content, part, all, depth + 1);
                        if (toSeconds (inner, shift + loopEnd) >= play.to - 1.0e-6)
                            break;
                        shift += loopEnd - loopStart;
                    }
                }
                else
                    readContent (*content, play, all, depth + 1);

                for (std::size_t i = firstAudio; i < all.audio.size(); ++i)
                {
                    auto& a = all.audio[i];
                    if (std::abs (fadeIn) > 0.0 && std::abs (a.start - play.from) < 1.0e-4)
                        a.fadeIn = std::max (a.fadeIn, std::min (a.length, std::abs (fadeIn)));
                    if (std::abs (fadeOut) > 0.0 && std::abs (a.end() - play.to) < 1.0e-3)
                        a.fadeOut = std::max (a.fadeOut, std::min (a.length, std::abs (fadeOut)));
                }
            }

            double fade (const juce::XmlElement& c, const char* name, const Frame& frame, double near) const
            {
                const double v = number (c, name);
                const auto unit = unitOf (c, frame.unit, "fadeTimeUnit");
                return unit == Unit::seconds ? v : v * 60.0 / song.tempo.bpmAtSeconds (std::max (0.0, near));
            }

            /** Duración (en segundos) de lo de dentro, cuando la toma no la dice. */
            double lengthOf (const juce::XmlElement& x, Unit unit) const
            {
                if (x.hasTagName ("Audio"))
                    return number (x, "duration");
                double end = 0.0;
                for (const auto* child : x.getChildIterator())
                    end = std::max (end, child->hasTagName ("Audio") && ! x.hasTagName ("Warps") ? fromSeconds (unit, number (*child, "duration"))
                                                                                                : number (*child, "time") + number (*child, "duration"));
                return toSeconds (unit, end);
            }

            void readContent (const juce::XmlElement& x, Frame frame, Collected& all, int depth)
            {
                if (cancelled || depth > 12)
                    return;
                if (! x.hasTagName ("Audio"))
                    frame.unit = switchUnit (frame, unitOf (x, frame.unit));
                if (x.hasTagName ("Lanes"))
                {
                    for (const auto* child : x.getChildIterator())
                        readContent (*child, frame, all, depth + 1);
                }
                else if (x.hasTagName ("Clips"))
                {
                    for (const auto* c : x.getChildWithTagNameIterator ("Clip"))
                        readClip (*c, frame, all, depth + 1);
                }
                else if (x.hasTagName ("Notes"))
                    readNotes (x, frame, all);
                else if (x.hasTagName ("Points"))
                    readExpression (x, frame, all);
                else if (x.hasTagName ("Audio"))
                {
                    const double zero = toSeconds (frame.unit, frame.shift);         // dónde caería el principio del archivo
                    addAudio (x, { { frame.from, frame.from - zero }, { frame.to, frame.to - zero } }, all);
                }
                else if (x.hasTagName ("Warps"))
                    readWarps (x, frame, all);
                else if (x.hasTagName ("Video"))
                    report.note (u ("El vídeo no se importa."));
            }

            /** Si lo de dentro va en otra unidad, su cero cae en el mismo momento. */
            Unit switchUnit (Frame& frame, Unit wanted) const
            {
                if (wanted != frame.unit)
                    frame.shift = fromSeconds (wanted, toSeconds (frame.unit, frame.shift));
                return wanted;
            }

            void readWarps (const juce::XmlElement& x, const Frame& frame, Collected& all)
            {
                const juce::XmlElement* audio = nullptr;
                std::vector<std::pair<double, double>> marks;       // segundos de la canción -> segundos del archivo
                for (const auto* child : x.getChildIterator())
                {
                    if (child->hasTagName ("Audio"))
                        audio = child;
                    else if (child->hasTagName ("Warp"))
                        marks.emplace_back (number (*child, "time") + frame.shift, number (*child, "contentTime"));
                }
                std::stable_sort (marks.begin(), marks.end());
                if (audio == nullptr || unitOf (x, Unit::seconds, "contentTimeUnit") != Unit::seconds || marks.size() < 2)
                {
                    report.note (u ("Alguna toma usa un estirado que no se entiende y no se ha importado: ") + all.name);
                    return;
                }
                // Entre dos marcas también puede cambiar el tempo de la canción
                if (frame.unit == Unit::beats)
                {
                    auto more = marks;
                    for (const auto& c : song.tempo.getChanges())
                    {
                        const double at = song.tempo.beatOfBar (c.bar);
                        for (std::size_t i = 1; i < marks.size(); ++i)
                            if (at > marks[i - 1].first + 1.0e-6 && at < marks[i].first - 1.0e-6)
                                more.emplace_back (at, marks[i - 1].second + (marks[i].second - marks[i - 1].second) * (at - marks[i - 1].first) / (marks[i].first - marks[i - 1].first));
                    }
                    std::sort (more.begin(), more.end());
                    marks = std::move (more);
                }
                for (auto& m : marks)
                    m.first = toSeconds (frame.unit, m.first);
                const auto sourceAt = [&marks] (double at)
                {
                    std::size_t i = 1;
                    while (i + 1 < marks.size() && at > marks[i].first)
                        ++i;
                    const auto &a = marks[i - 1], &b = marks[i];
                    return b.first > a.first ? a.second + (b.second - a.second) * (at - a.first) / (b.first - a.first) : a.second;
                };
                std::vector<std::pair<double, double>> used { { frame.from, sourceAt (frame.from) } };
                for (const auto& m : marks)
                    if (m.first > frame.from + 1.0e-3 && m.first < frame.to - 1.0e-3 && m.second > used.back().second)
                        used.push_back (m);
                used.emplace_back (frame.to, sourceAt (frame.to));
                addAudio (*audio, std::move (used), all);
            }

            /** 'map': momentos de la canción y del archivo, en orden; el primero y el último son los bordes de lo que suena. */
            void addAudio (const juce::XmlElement& x, std::vector<std::pair<double, double>> map, Collected& all)
            {
                const auto* f = x.getChildByName ("File");
                const auto source = f != nullptr ? extract (*f) : juce::File();
                if (source == juce::File())
                    return;
                const auto info = audioInfo (source);
                if (! info)
                {
                    report.note (u ("No se puede leer un archivo de audio: ") + source.getFileName());
                    return;
                }
                // Lo que cae antes del principio del archivo, después de su final o antes de la canción no suena
                const auto clipTo = [&map] (bool front, double limit, bool bySource)
                {
                    const auto key = [bySource] (const std::pair<double, double>& p) { return bySource ? p.second : p.first; };
                    if (front)
                        while (map.size() > 2 && key (map[1]) <= limit)
                            map.erase (map.begin());
                    else
                        while (map.size() > 2 && key (map[map.size() - 2]) >= limit)
                            map.pop_back();
                    auto& edge = front ? map.front() : map.back();
                    const auto& other = front ? map[1] : map[map.size() - 2];
                    const double span = key (other) - key (edge);
                    if (front ? key (edge) >= limit : key (edge) <= limit)
                        return true;
                    if (std::abs (span) < 1.0e-12)
                        return false;
                    const double part = (limit - key (edge)) / span;
                    if (part >= 1.0)
                        return false;
                    edge = { edge.first + (other.first - edge.first) * part, edge.second + (other.second - edge.second) * part };
                    return true;
                };
                if (! clipTo (true, 0.0, false) || ! clipTo (true, 0.0, true) || ! clipTo (false, info->seconds, true))
                    return;
                Clip c;
                c.name = all.name.isNotEmpty() ? all.name : source.getFileNameWithoutExtension();
                c.file = source;
                c.start = map.front().first;
                c.length = map.back().first - c.start;
                c.offset = map.front().second;
                bool stretched = false;
                for (const auto& m : map)
                    stretched = stretched || std::abs ((m.first - c.start) - (m.second - c.offset)) > 0.001;
                if (stretched)
                {
                    c.warp = std::move (map);
                    for (auto& m : c.warp)
                        m.first -= c.start;
                    report.note (u ("Las tomas estiradas en el otro programa se han vuelto a calcular aquí: puede variar un poco cómo suenan."));
                }
                if (c.length > 0.0)
                    all.audio.push_back (std::move (c));
            }

            /** Saca un archivo del zip (o de la carpeta de al lado) una sola vez, con un nombre nuestro. */
            juce::File extract (const juce::XmlElement& f)
            {
                const auto path = f.getStringAttribute ("path");
                if (const auto known = extracted.find (path); known != extracted.end())
                    return known->second;
                auto& result = extracted[path];
                const auto name = juce::File::createLegalFileName (path.replaceCharacter ('\\', '/').fromLastOccurrenceOf ("/", false, false));
                if (! juce::File (audioFolder.getChildFile (name)).hasFileExtension ("wav;aif;aiff;flac;ogg;mp3;bwf;wave"))
                {
                    report.note (u ("Formato de audio que no se reconoce: ") + name);
                    return {};
                }
                std::unique_ptr<juce::InputStream> in;
                juce::int64 size = 0;
                if (f.getBoolAttribute ("external"))
                {
                    // De fuera del zip solo se acepta lo que esté en su misma carpeta: el archivo puede venir de cualquiera
                    const auto beside = juce::File::isAbsolutePath (path) ? juce::File() : file.getSiblingFile (path);
                    if (beside.existsAsFile() && beside.isAChildOf (file.getParentDirectory()))
                    {
                        in = beside.createInputStream();
                        size = beside.getSize();
                    }
                }
                else if (const int at = zip.getIndexOfFileName (path); at >= 0)
                {
                    in.reset (zip.createStreamForEntry (at));
                    size = zip.getEntry (at)->uncompressedSize;
                }
                if (in == nullptr)
                {
                    report.note (u ("Falta el archivo de una toma: ") + name);
                    return {};
                }
                if (const auto space = audioFolder.getBytesFreeOnVolume(); space > 0 && size > space)
                {
                    report.note (u ("No queda sitio en el disco para ") + name);
                    return {};
                }
                auto target = audioFolder.getNonexistentChildFile (juce::File (audioFolder.getChildFile (name)).getFileNameWithoutExtension(),
                                                                   juce::File (audioFolder.getChildFile (name)).getFileExtension(), false);
                {
                    juce::FileOutputStream out (target);
                    juce::HeapBlock<char> buffer (1 << 16);
                    juce::int64 total = 0;
                    bool failed = ! out.openedOk();
                    while (! failed)
                    {
                        const int n = in->read (buffer, 1 << 16);
                        if (n <= 0)
                            break;
                        total += n;
                        failed = total > size || ! out.write (buffer, static_cast<std::size_t> (n));
                        if (keepGoing != nullptr && ! keepGoing (progress))
                            cancelled = failed = true;
                    }
                    out.flush();
                    if (failed || out.getStatus().failed())
                    {
                        report.note (u ("No se pudo escribir ") + name);
                        return {};
                    }
                }
                progress = std::min (0.49, progress + 0.49 / std::max (1, zip.getNumEntries()));
                result = target;
                return result;
            }

            void readNotes (const juce::XmlElement& x, const Frame& frame, Collected& all)
            {
                all.hasNotes = true;
                for (const auto* n : x.getChildWithTagNameIterator ("Note"))
                {
                    const double time = number (*n, "time") + frame.shift;
                    const double start = toSeconds (frame.unit, time), end = toSeconds (frame.unit, time + number (*n, "duration"));
                    // Una nota que empezó antes de lo que se oye no vuelve a atacar
                    if (start < frame.from - 1.0e-4 || start >= frame.to - 1.0e-6 || all.notes.size() >= studio::maxNotes)
                        continue;
                    studio::MidiNote note { std::max (start, frame.from), std::min (end, frame.to) - start, juce::jlimit (0, 127, n->getIntAttribute ("key", 60)),
                                            juce::jlimit (1, 127, static_cast<int> (std::lround (number (*n, "vel", 0.8) * 127.0))) };
                    for (const auto* content : n->getChildIterator())
                        readBend (*content, frame.unit, start, note);
                    all.drumBalance += n->getIntAttribute ("channel") == 9 ? 1 : -1;
                    all.notes.push_back (std::move (note));
                }
            }

            void readBend (const juce::XmlElement& x, Unit unit, double start, studio::MidiNote& note)
            {
                if (x.hasTagName ("Lanes"))
                {
                    for (const auto* child : x.getChildIterator())
                        readBend (*child, unitOf (x, unit), start, note);
                    return;
                }
                const auto* target = x.getChildByName ("Target");
                if (! x.hasTagName ("Points") || target == nullptr)
                    return;
                if (target->getStringAttribute ("expression") != "transpose")
                {
                    report.note (u ("De las expresiones de cada nota solo se importa el tono."));
                    return;
                }
                const auto own = unitOf (x, unit);
                for (const auto* p : x.getChildWithTagNameIterator ("RealPoint"))
                {
                    const double at = own == Unit::seconds ? number (*p, "time") : toSeconds (Unit::beats, fromSeconds (Unit::beats, start) + number (*p, "time")) - start;
                    const double value = juce::jlimit (-studio::maxBend, studio::maxBend, number (*p, "value"));
                    note.bend.push_back ({ std::max (0.0, at), value });
                }
            }

            /** Dentro de una toma: controladores MIDI y ganancia. */
            void readExpression (const juce::XmlElement& x, const Frame& frame, Collected& all)
            {
                const auto* target = x.getChildByName ("Target");
                if (target == nullptr)
                    return;
                const auto expression = target->getStringAttribute ("expression");
                const auto unit = x.getStringAttribute ("unit");
                if (expression == "gain")
                {
                    const auto* first = x.getChildByName ("RealPoint");
                    if (first != nullptr)
                        all.gain = linearFrom (unit, number (*first, "value", 1.0));
                    for (const auto* p : x.getChildWithTagNameIterator ("RealPoint"))
                        if (std::abs (number (*p, "value") - number (*first, "value")) > 1.0e-6)
                        {
                            report.note (u ("La ganancia que cambia dentro de una toma se queda en su primer valor: ") + all.name);
                            break;
                        }
                    return;
                }
                if (expression == "channelController")
                {
                    const double scale = unit == "percent" ? 1.27 : unit == "linear" ? 1.0 : 127.0;
                    const int controller = target->getIntAttribute ("controller", -1);
                    if (controller < 0 || controller > 119)
                        return;
                    for (const auto* p : x.getChildWithTagNameIterator ("RealPoint"))
                        if (const double at = toSeconds (frame.unit, number (*p, "time") + frame.shift); at < frame.to)
                            all.controls.push_back ({ at, controller, juce::jlimit (0.0, 127.0, number (*p, "value") * scale), p->getStringAttribute ("interpolation") == "linear" });
                    return;
                }
                report.note (u ("Automatización que no se puede traer: ") + (expression.isNotEmpty() ? expression : all.name));
            }

            /** Pone lo recogido en su pista. */
            void place (Collected& all, int track, double from, double to)
            {
                auto& t = trackAt (track);
                drumBalance[track] += all.drumBalance;
                for (auto& a : all.audio)
                {
                    a.gainDb = toDb (std::max (1.0e-3, all.gain));
                    t.clips.push_back (std::move (a));
                }
                if ((all.hasNotes || ! all.controls.empty()) && to > std::max (0.0, from))
                {
                    Clip c;
                    c.name = all.name;
                    c.start = std::max (0.0, from);
                    c.length = to - c.start;
                    for (auto& n : all.notes)
                        if (n.start >= c.start - 1.0e-4)
                        {
                            n.start = std::max (0.0, n.start - c.start);
                            c.midi.notes.push_back (std::move (n));
                        }
                    std::stable_sort (all.controls.begin(), all.controls.end(), [] (const auto& a, const auto& b) { return a.seconds < b.seconds; });
                    addControls (c, all.controls);
                    c.midi.length = c.length;
                    t.clips.push_back (std::move (c));
                }
            }

            /** Los puntos (en segundos de la canción) que caen en la toma, y el valor con el que empieza. */
            static void addControls (Clip& c, const std::vector<studio::ControlPoint>& points)
            {
                std::set<int> numbers;
                for (const auto& p : points)
                    numbers.insert (p.number);
                for (const int number : numbers)
                {
                    Curve curve;
                    for (const auto& p : points)
                        if (p.number == number)
                            curve.push_back ({ p.seconds, p.value, ! p.ramp });
                    if (curve.front().seconds < c.start)
                    {
                        bool ramp = false;
                        for (const auto& p : curve)
                            if (p.seconds <= c.start)
                                ramp = ! p.hold;
                        c.midi.controls.push_back ({ 0.0, number, curveAt (curve, c.start), ramp });
                    }
                    for (const auto& p : curve)
                        if (p.seconds >= c.start && p.seconds < c.end())
                            c.midi.controls.push_back ({ p.seconds - c.start, number, p.value, ! p.hold });
                }
                std::stable_sort (c.midi.controls.begin(), c.midi.controls.end(), [] (const auto& a, const auto& b) { return a.seconds < b.seconds; });
            }

            void readAutomation (const juce::XmlElement& x, const Frame& frame, int track)
            {
                const auto* targetXml = x.getChildByName ("Target");
                if (targetXml == nullptr)
                    return;
                if (! targetXml->hasAttribute ("parameter"))
                {
                    if (track < 0)
                        return;
                    Collected loose;
                    readExpression (x, frame, loose);
                    auto& list = trackControls[track];
                    list.insert (list.end(), loose.controls.begin(), loose.controls.end());
                    return;
                }
                const auto found = targets.find (targetXml->getStringAttribute ("parameter"));
                if (found == targets.end())
                {
                    if (x.getNumChildElements() > 1)
                        report.note (u ("Automatización que no se puede traer: ") + trackAt (track).name);
                    return;
                }
                const auto& target = found->second;
                const auto unit = x.getStringAttribute ("unit", target.x->getStringAttribute ("unit"));
                Curve curve;
                for (const auto* p : x.getChildIterator())
                {
                    if (! p->hasTagName ("RealPoint") && ! p->hasTagName ("BoolPoint") && ! p->hasTagName ("IntegerPoint") && ! p->hasTagName ("EnumPoint"))
                        continue;
                    const double at = toSeconds (frame.unit, number (*p, "time") + frame.shift);
                    double v = p->hasTagName ("BoolPoint") ? (p->getBoolAttribute ("value") ? 1.0 : 0.0) : number (*p, "value");
                    using What = Target::What;
                    if (target.what == What::volume || target.what == What::send)
                        v = linearFrom (unit, v);
                    else if (target.what == What::pan)
                        v = panFrom (*target.x, v);
                    else if (target.generic != nullptr)
                        v = fromGeneric (*target.generic, v, unit);
                    else if (target.what == What::device && ! target.x->getStringAttribute ("unit").equalsIgnoreCase ("normalized") && trackAt (target.track).devices[static_cast<std::size_t> (target.item)].kind == Device::Kind::vst3)
                    {
                        // Aquí los mandos de un plugin van de 0 a 1
                        const double low = number (*target.x, "min"), high = number (*target.x, "max", target.x->hasTagName ("EnumParameter") ? number (*target.x, "count", 2.0) - 1.0 : 1.0);
                        v = high > low ? (v - low) / (high - low) : v;
                    }
                    curve.push_back ({ std::max (0.0, at), v, ! p->hasTagName ("RealPoint") || p->getStringAttribute ("interpolation") != "linear" });
                }
                std::stable_sort (curve.begin(), curve.end(), [] (const CurvePoint& a, const CurvePoint& b) { return a.seconds < b.seconds; });
                auto& t = trackAt (target.track);
                switch (target.what)
                {
                    case Target::What::volume: t.volumeCurve = std::move (curve); break;
                    case Target::What::pan:    t.panCurve = std::move (curve); break;
                    case Target::What::mute:   t.muteCurve = std::move (curve); break;
                    case Target::What::send:   t.sends[static_cast<std::size_t> (target.item)].automation = std::move (curve); break;
                    case Target::What::device: t.devices[static_cast<std::size_t> (target.item)].automation[target.param] = std::move (curve); break;
                    case Target::What::none:   break;
                }
            }

            /** Una pista de aquí es de audio o de notas: si traía de las dos cosas, se reparte en dos. */
            void finishTracks()
            {
                for (const auto& [track, points] : trackControls)
                    for (auto& c : song.tracks[static_cast<std::size_t> (track)].clips)
                        if (c.isMidi())
                            addControls (c, points);
                std::vector<Track> extra;
                int nextId = static_cast<int> (song.tracks.size()) + 1;
                for (std::size_t i = 0; i < song.tracks.size(); ++i)
                    song.tracks[i].drums = drumBalance[static_cast<int> (i)] > 0;       // casi todo por el canal 10
                for (auto& t : song.tracks)
                {
                    const auto isMidi = [] (const Clip& c) { return c.isMidi(); };
                    const bool notes = std::any_of (t.clips.begin(), t.clips.end(), isMidi);
                    const bool audio = std::any_of (t.clips.begin(), t.clips.end(), std::not_fn (isMidi));
                    const bool instrument = std::any_of (t.devices.begin(), t.devices.end(), [] (const Device& d) { return d.instrument; });
                    if (t.kind == Track::Kind::bus || t.kind == Track::Kind::folder)
                    {
                        if (! notes && ! audio)
                            continue;
                        // Un canal que recibe de otros y además tiene tomas: las tomas, a una pista que entra en él
                        Track own;
                        own.id = nextId++;
                        own.name = t.name;
                        own.colour = t.colour;
                        own.folder = t.id;
                        own.output = t.kind == Track::Kind::bus ? t.id : t.output;
                        own.kind = notes ? Track::Kind::midi : Track::Kind::audio;
                        own.clips = std::exchange (t.clips, {});
                        extra.push_back (std::move (own));
                        continue;
                    }
                    if (notes && audio)
                    {
                        Track other = t;
                        other.id = nextId++;
                        other.name = t.name + " (MIDI)";
                        other.kind = Track::Kind::midi;
                        std::erase_if (other.clips, std::not_fn (isMidi));
                        std::erase_if (t.clips, isMidi);
                        std::erase_if (t.devices, [] (const Device& d) { return d.instrument; });
                        t.kind = Track::Kind::audio;
                        extra.push_back (std::move (other));
                    }
                    else if (notes || (! audio && instrument))
                        t.kind = Track::Kind::midi;
                    else if (audio)
                        t.kind = Track::Kind::audio;
                    if (t.kind == Track::Kind::audio)
                        std::erase_if (t.devices, [] (const Device& d) { return d.instrument; });
                }
                for (auto& t : extra)
                    song.tracks.push_back (std::move (t));
            }

            struct SendRoute { int track, send; juce::String destination; };

            juce::File file, audioFolder;
            Song& song;
            const KeepGoing& keepGoing;
            Report& report;
            juce::ZipFile zip;
            std::unique_ptr<juce::XmlElement> root;
            std::map<juce::String, const juce::XmlElement*> byId;
            std::map<juce::String, int> trackOf, channelOf;             // identificador -> posición (-1: el máster)
            std::vector<std::pair<int, juce::String>> routes;
            std::vector<SendRoute> sendRoutes;
            std::map<juce::String, Target> targets;
            std::map<int, std::vector<studio::ControlPoint>> trackControls;
            std::map<juce::String, juce::File> extracted;
            juce::String masterId;
            double progress = 0.0;
            std::map<int, int> drumBalance;
            bool cancelled = false;
        };
    }

    DawProjectContents makeDawProject (const Song& song, Report& report) { return Writer (song, report).make(); }

    juce::String writeDawProject (const Song& song, const juce::File& file, const KeepGoing& keepGoing, Report& report)
    {
        const auto contents = makeDawProject (song, report);
        juce::ZipFile::Builder zip;
        const auto addText = [&zip] (const juce::XmlElement& xml, const juce::String& path)
        {
            const auto text = xml.toString();
            zip.addEntry (std::make_unique<juce::MemoryInputStream> (text.toRawUTF8(), text.getNumBytesAsUTF8(), true), 6, path, juce::Time::getCurrentTime());
        };
        addText (*contents.project, "project.xml");
        addText (*contents.metadata, "metadata.xml");
        for (const auto& [path, state] : contents.states)
            zip.addEntry (std::make_unique<juce::MemoryInputStream> (state, true), 6, path, juce::Time::getCurrentTime());
        juce::int64 total = 0, done = 0;
        bool cancelled = false;
        for (const auto& [path, source] : contents.audio)
            total += source.getSize();
        if (total > 4'000'000'000LL)
            return u ("El audio de la canción pasa de 4 GB, que es lo que cabe en un archivo de este tipo.");
        for (const auto& [path, source] : contents.audio)
            zip.addEntry (std::make_unique<studio::CountedFile> (source, [&] (int n)
                          {
                              done += n;
                              cancelled = cancelled || (keepGoing != nullptr && ! keepGoing (total > 0 ? static_cast<double> (done) / static_cast<double> (total) : 1.0));
                              return ! cancelled;
                          }), source.hasFileExtension ("wav;aif;aiff") ? 1 : 0, path, source.getLastModificationTime());
        // Se escribe aparte y se cambia al final: si falla, el que hubiera sigue ahí
        juce::TemporaryFile temp (file);
        bool written = false;
        {
            juce::FileOutputStream out (temp.getFile());
            written = out.openedOk() && zip.writeToStream (out, nullptr) && out.getStatus().wasOk();
        }
        if (cancelled)
            return u ("Cancelado.");
        if (! written || ! temp.overwriteTargetFileWithTemporary())
            return u ("No se pudo escribir ") + file.getFullPathName();
        return {};
    }

    juce::String readDawProject (const juce::File& file, const juce::File& audioFolder, Song& song, const KeepGoing& keepGoing, Report& report)
    {
        return Reader (file, audioFolder, song, keepGoing, report).read();
    }
}
