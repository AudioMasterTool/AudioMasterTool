#include "dj/DjLibrary.h"
#include "dj/DjKeys.h"

#include <algorithm>
#include <cmath>

namespace amt::dj
{
    TrackRecord& Library::touch (const juce::String& path, juce::int64 size, juce::int64 modified)
    {
        auto& r = records[path];
        if (r.size != size || r.modified != modified)
        {
            if (r.size != 0)
            {
                r.analysed = false;
                r.tagsRead = false;
                r.bpm = 0.0;
                r.beats.clear();
                r.key.clear();
                r.camelot.clear();
                r.mini.clear();
                r.lufs = -100.0;
            }
            r.size = size;
            r.modified = modified;
        }
        if (r.added == 0)
            r.added = juce::Time::currentTimeMillis();
        return r;
    }

    TrackRecord* Library::find (const juce::String& path)
    {
        const auto it = records.find (path);
        return it != records.end() ? &it->second : nullptr;
    }
    const TrackRecord* Library::find (const juce::String& path) const
    {
        const auto it = records.find (path);
        return it != records.end() ? &it->second : nullptr;
    }

    juce::String Library::displayTitle (const juce::String& path, const TrackRecord* r)
    {
        if (r != nullptr && r->title.isNotEmpty())
            return r->title;
        // Sin juce::File: también vale para rutas de otro sistema
        const auto name = path.substring (std::max (path.lastIndexOfChar ('/'), path.lastIndexOfChar ('\\')) + 1);
        return name.containsChar ('.') ? name.upToLastOccurrenceOf (".", false, false) : name;
    }

    bool Library::matches (const juce::String& path, const TrackRecord* r, const juce::StringArray& words)
    {
        if (words.isEmpty())
            return true;
        auto text = path.substring (std::max (path.lastIndexOfChar ('/'), path.lastIndexOfChar ('\\')) + 1);
        if (r != nullptr)
            text << " " << r->title << " " << r->artist << " " << r->album << " " << r->genre << " " << r->comment << " " << r->camelot;
        text = text.toLowerCase();
        for (const auto& w : words)
            if (w.isNotEmpty() && ! text.contains (w))
                return false;
        return true;
    }

    bool Library::matches (const TrackRecord& r, const SmartRule& rule, const juce::String& path, juce::int64 now) const
    {
        if (rule.text.isNotEmpty() && ! matches (path, &r, juce::StringArray::fromTokens (rule.text.toLowerCase(), " ", {})))
            return false;
        if (rule.genre.isNotEmpty() && ! r.genre.containsIgnoreCase (rule.genre))
            return false;
        if (rule.bpmFrom > 0.0 && r.bpm < rule.bpmFrom)
            return false;
        if (rule.bpmTo > 0.0 && (r.bpm <= 0.0 || r.bpm > rule.bpmTo))
            return false;
        if (rule.camelot.isNotEmpty() && ! camelotCompatible (r.camelot, rule.camelot))
            return false;
        if (r.rating < rule.minRating)
            return false;
        if (rule.addedDays > 0 && now - r.added > static_cast<juce::int64> (rule.addedDays) * 86400000)
            return false;
        return ! (rule.neverPlayed && r.plays > 0);
    }

    std::vector<juce::String> Library::smartTracks (const SmartRule& rule, juce::int64 now) const
    {
        std::vector<juce::String> out;
        for (const auto& [path, r] : records)
            if (matches (r, rule, path, now))
                out.push_back (path);
        return out;
    }

    juce::String Library::uniqueListName (const juce::String& wanted) const
    {
        const auto taken = [this] (const juce::String& n)
        {
            return std::any_of (playlists.begin(), playlists.end(), [&] (const auto& p) { return p.name.equalsIgnoreCase (n); })
                   || std::any_of (smartLists.begin(), smartLists.end(), [&] (const auto& p) { return p.name.equalsIgnoreCase (n); });
        };
        auto name = wanted.trim();
        for (int k = 2; taken (name); ++k)
            name = wanted.trim() + " " + juce::String (k);
        return name;
    }

    void Library::logPlay (const juce::String& path, juce::int64 now, juce::int64 sessionStarted)
    {
        if (history.empty() || history.back().started != sessionStarted)
        {
            history.push_back ({ sessionStarted, {} });
            if (history.size() > maxSessions)
                history.erase (history.begin(), history.begin() + static_cast<std::ptrdiff_t> (history.size() - maxSessions));
        }
        history.back().plays.emplace_back (now, path);
        if (auto* r = find (path))
        {
            ++r->plays;
            r->lastPlayed = now;
        }
    }

    // =====================================================================================
    std::vector<double> straightGrid (double anchor, double period, double duration)
    {
        std::vector<double> beats;
        if (! (period > 0.05) || duration <= 0.0)
            return beats;
        const auto before = static_cast<long long> (std::floor (anchor / period));
        // El pulso de 'anchor' tiene que caer en un índice múltiplo de 4 (primero de compás)
        const long long skip = ((before % 4) + 4) % 4;
        for (long long k = skip; ; ++k)
        {
            const double t = anchor - static_cast<double> (before - k) * period;
            if (t > duration || beats.size() > 200000)
                break;
            if (t >= 0.0)
                beats.push_back (t);
        }
        return beats;
    }

    bool steadyGrid (std::vector<double>& beats, double& bpm, double duration, const BandWave* wave)
    {
        const auto n = beats.size();
        if (n < 16)
            return false;
        // De partida, los tramos de 16 pulsos más regulares: su periodo, prolongado, tiene que explicar el resto
        struct Line { double start = 0.0, period = 0.0; };
        const auto inliers = [&beats] (const Line& l, double tolerance)
        {
            // En el pulso y, aparte, en el contratiempo
            std::pair<size_t, size_t> count { 0, 0 };
            for (double b : beats)
            {
                const double k = (b - l.start) / l.period, off = k - 0.5;
                count.first += std::abs (k - std::round (k)) * l.period < tolerance ? 1u : 0u;
                count.second += std::abs (off - std::round (off)) * l.period < tolerance ? 1u : 0u;
            }
            return count;
        };
        const auto refine = [&beats] (Line l, double tolerance)
        {
            // Mínimos cuadrados con los pulsos que caen cerca de la recta, varias veces
            for (int pass = 0; pass < 8; ++pass)
            {
                double sx = 0, sy = 0, sxx = 0, sxy = 0, count = 0;
                for (double b : beats)
                {
                    const double k = std::round ((b - l.start) / l.period);
                    if (std::abs (l.start + k * l.period - b) > tolerance)
                        continue;
                    sx += k; sy += b; sxx += k * k; sxy += k * b; ++count;
                }
                const double d = count * sxx - sx * sx;
                if (count < 8 || std::abs (d) < 1e-9)
                    break;
                l.period = (count * sxy - sx * sy) / d;
                l.start = (sy - l.period * sx) / count;
            }
            return l;
        };
        Line best;
        size_t bestCount = 0;
        constexpr size_t run = 16;
        const size_t step = std::max<size_t> (1, n / 60);
        for (size_t i = 0; i + run < n; i += step)
        {
            Line l { beats[i], (beats[i + run] - beats[i]) / static_cast<double> (run) };
            if (l.period < 0.2 || l.period > 2.0)
                continue;
            // Se alarga poco a poco: con un tramo corto, al extrapolar a toda la canción se iría
            for (size_t reach = run * 2; reach < 2 * n; reach *= 2)
            {
                const size_t a = i, b = std::min (n, i + reach);
                double sx = 0, sy = 0, sxx = 0, sxy = 0, count = 0;
                for (size_t j = a; j < b; ++j)
                {
                    const double k = std::round ((beats[j] - l.start) / l.period);
                    if (std::abs (l.start + k * l.period - beats[j]) > 0.05)
                        continue;
                    sx += k; sy += beats[j]; sxx += k * k; sxy += k * beats[j]; ++count;
                }
                const double d = count * sxx - sx * sx;
                if (count < 8 || std::abs (d) < 1e-9)
                    break;
                l.period = (count * sxy - sx * sy) / d;
                l.start = (sy - l.period * sx) / count;
                if (b == n)
                    break;
            }
            l = refine (l, 0.04);
            if (! (l.period > 0.2 && l.period < 2.0))
                continue;
            if (const auto [on, off] = inliers (l, 0.03); on + off > bestCount && on >= off)
            {
                bestCount = on + off;
                best = l;
            }
        }
        if (static_cast<double> (bestCount) < 0.6 * static_cast<double> (n))
            return false;
        best = refine (best, 0.03);
        if (wave != nullptr && ! wave->columns.empty())
        {
            // ¿Pulso o contratiempo? Donde más suben los graves de golpe
            const auto hits = [&] (double start)
            {
                double sum = 0.0;
                for (double t = start - std::floor (start / best.period) * best.period; t < wave->seconds; t += best.period)
                    sum += std::max (0, static_cast<int> (wave->between (t - 0.01, t + 0.04)[0]) - static_cast<int> (wave->between (t - 0.05, t - 0.015)[0]));
                return sum;
            };
            if (hits (best.start + best.period * 0.5) > 1.15 * hits (best.start))
                best.start += best.period * 0.5;
        }
        // Tempo casi entero: lo es (los programas de música trabajan con tempos redondos). Solo si la diferencia es
        // menor que lo que se puede medir: 15 ms de un extremo a otro de la canción
        const double exact = std::round (60.0 / best.period * 100.0) / 100.0, whole = std::round (60.0 / best.period);
        for (const double candidate : { whole, std::round (60.0 / best.period * 2.0) / 2.0, exact })
            if (candidate > 0.0 && std::abs (60.0 / candidate - best.period) * static_cast<double> (n) < 0.015)
            {
                // Se gira por el medio, que es donde mejor se conoce la fase
                const double k = std::round ((beats[n / 2] - best.start) / best.period);
                const double middle = best.start + k * best.period;
                best.period = 60.0 / candidate;
                best.start = middle - k * best.period;
                break;
            }
        // Primero de compás: por mayoría entre los primeros pulsos que encajan (más adelante, con uno que falte ya no vale la cuenta)
        std::array<int, 4> votes {};
        int counted = 0;
        for (size_t j = 0; j < n && counted < 24; ++j)
        {
            const double k = std::round ((beats[j] - best.start) / best.period);
            if (std::abs (best.start + k * best.period - beats[j]) < 0.03)
            {
                ++votes[static_cast<size_t> (((static_cast<long long> (k) - static_cast<long long> (j)) % 4 + 4) % 4)];
                ++counted;
            }
        }
        const auto shift = std::max_element (votes.begin(), votes.end()) - votes.begin();
        beats = straightGrid (best.start + static_cast<double> (shift) * best.period, best.period, std::max (duration, beats.back()));
        bpm = 60.0 / best.period;
        return true;
    }

    void usualTempo (std::vector<double>& beats, double& bpm)
    {
        for (int guard = 0; guard < 3 && bpm > 0.0 && bpm < 70.0 && beats.size() > 1; ++guard)
        {
            std::vector<double> twice;
            twice.reserve (beats.size() * 2);
            for (size_t i = 0; i < beats.size(); ++i)
            {
                twice.push_back (beats[i]);
                twice.push_back (i + 1 < beats.size() ? 0.5 * (beats[i] + beats[i + 1]) : beats[i] + 0.5 * (beats[i] - beats[i - 1]));
            }
            beats = std::move (twice);
            bpm *= 2.0;
        }
        for (int guard = 0; guard < 3 && bpm > 190.0 && beats.size() > 3; ++guard)
        {
            std::vector<double> half;
            for (size_t i = 0; i < beats.size(); i += 2)
                half.push_back (beats[i]);
            beats = std::move (half);
            bpm *= 0.5;
        }
    }

    namespace
    {
        juce::String colourText (juce::uint32 c) { return c == 0 ? juce::String() : juce::String::toHexString (static_cast<juce::int64> (c)); }
        juce::uint32 colourFrom (const juce::String& t) { return static_cast<juce::uint32> (t.getHexValue64()); }

        void writeBeats (juce::XmlElement& e, const std::vector<double>& beats)
        {
            if (beats.empty())
                return;
            // Rejilla recta (lo normal): se guarda en tres números
            bool straight = beats.size() >= 2;
            const double period = straight ? (beats.back() - beats.front()) / static_cast<double> (beats.size() - 1) : 0.0;
            for (size_t k = 0; straight && k < beats.size(); ++k)
                straight = std::abs (beats[k] - (beats.front() + period * static_cast<double> (k))) < 1e-4;
            if (straight)
            {
                e.setAttribute ("grid", juce::String (beats.front(), 6) + " " + juce::String (period, 8) + " " + juce::String (static_cast<int> (beats.size())));
                return;
            }
            juce::String list;
            for (double b : beats)
                list << juce::String (b, 4) << " ";
            e.setAttribute ("beats", list.trimEnd());
        }

        std::vector<double> readBeats (const juce::XmlElement& e)
        {
            std::vector<double> beats;
            const auto grid = juce::StringArray::fromTokens (e.getStringAttribute ("grid"), " ", {});
            if (grid.size() == 3)
            {
                const double first = grid[0].getDoubleValue(), period = grid[1].getDoubleValue();
                const int count = juce::jlimit (0, 100000, grid[2].getIntValue());
                if (period > 0.0)
                    for (int k = 0; k < count; ++k)
                        beats.push_back (first + period * k);
            }
            else
                for (const auto& b : juce::StringArray::fromTokens (e.getStringAttribute ("beats"), " ", {}))
                    if (b.isNotEmpty())
                        beats.push_back (b.getDoubleValue());
            return beats;
        }

        void setIf (juce::XmlElement& e, const char* name, const juce::String& v)
        {
            if (v.isNotEmpty())
                e.setAttribute (name, v);
        }
    }

    void Library::loadTracks (const juce::File& file)
    {
        records.clear();
        const auto xml = juce::XmlDocument::parse (file);
        if (xml == nullptr || ! xml->hasTagName ("DJTRACKS"))
            return;
        for (auto* e : xml->getChildWithTagNameIterator ("TRACK"))
        {
            const auto path = e->getStringAttribute ("path");
            if (path.isEmpty())
                continue;
            auto& r = records[path];
            r.size = e->getStringAttribute ("size").getLargeIntValue();
            r.modified = e->getStringAttribute ("modified").getLargeIntValue();
            r.added = e->getStringAttribute ("added").getLargeIntValue();
            if (r.added == 0)
                r.added = r.modified;                                  // archivo de una versión anterior
            r.lastPlayed = e->getStringAttribute ("played").getLargeIntValue();
            r.plays = e->getIntAttribute ("plays");
            r.rating = juce::jlimit (0, 5, e->getIntAttribute ("rating"));
            r.colour = colourFrom (e->getStringAttribute ("colour"));
            r.tagsRead = e->getBoolAttribute ("tags");
            r.title = e->getStringAttribute ("title");
            r.artist = e->getStringAttribute ("artist");
            r.album = e->getStringAttribute ("album");
            r.genre = e->getStringAttribute ("genre");
            r.year = e->getStringAttribute ("year");
            r.comment = e->getStringAttribute ("comment");
            r.duration = e->getDoubleAttribute ("duration");
            r.bpm = e->getDoubleAttribute ("bpm");
            r.lufs = e->getDoubleAttribute ("lufs", -100.0);
            r.key = e->getStringAttribute ("key");
            r.camelot = e->getStringAttribute ("camelot");
            r.mini = e->getStringAttribute ("wave");
            r.cue = e->getDoubleAttribute ("cue");
            r.beats = readBeats (*e);
            // Las versiones anteriores solo guardaban canciones ya analizadas
            r.analysed = e->hasAttribute ("analysed") ? e->getBoolAttribute ("analysed") : true;
            const auto hot = juce::StringArray::fromTokens (e->getStringAttribute ("hot"), " ", {});
            for (int i = 0; i < numHotCues && i < hot.size(); ++i)
                r.hot[static_cast<size_t> (i)].at = hot[i].getDoubleValue();
            for (auto* m : e->getChildWithTagNameIterator ("CUE"))
                if (const int n = m->getIntAttribute ("n", -1); juce::isPositiveAndBelow (n, numHotCues))
                {
                    r.hot[static_cast<size_t> (n)].name = m->getStringAttribute ("name");
                    r.hot[static_cast<size_t> (n)].colour = colourFrom (m->getStringAttribute ("colour"));
                }
            for (auto* m : e->getChildWithTagNameIterator ("LOOP"))
                if (const int n = m->getIntAttribute ("n", -1); juce::isPositiveAndBelow (n, numSavedLoops))
                    r.loops[static_cast<size_t> (n)] = { m->getDoubleAttribute ("a", -1.0), m->getDoubleAttribute ("b", -1.0), m->getStringAttribute ("name") };
        }
    }

    bool Library::saveTracks (const juce::File& file) const
    {
        juce::XmlElement root ("DJTRACKS");
        for (const auto& [path, r] : records)
        {
            auto* e = root.createNewChildElement ("TRACK");
            e->setAttribute ("path", path);
            e->setAttribute ("size", juce::String (r.size));
            e->setAttribute ("modified", juce::String (r.modified));
            e->setAttribute ("added", juce::String (r.added));
            if (r.lastPlayed > 0) e->setAttribute ("played", juce::String (r.lastPlayed));
            if (r.plays > 0)      e->setAttribute ("plays", r.plays);
            if (r.rating > 0)     e->setAttribute ("rating", r.rating);
            setIf (*e, "colour", colourText (r.colour));
            e->setAttribute ("tags", r.tagsRead ? 1 : 0);
            setIf (*e, "title", r.title);
            setIf (*e, "artist", r.artist);
            setIf (*e, "album", r.album);
            setIf (*e, "genre", r.genre);
            setIf (*e, "year", r.year);
            setIf (*e, "comment", r.comment);
            if (r.duration > 0.0) e->setAttribute ("duration", r.duration);
            e->setAttribute ("analysed", r.analysed ? 1 : 0);
            e->setAttribute ("bpm", r.bpm);
            e->setAttribute ("lufs", r.lufs);
            setIf (*e, "key", r.key);
            setIf (*e, "camelot", r.camelot);
            setIf (*e, "wave", r.mini);
            e->setAttribute ("cue", r.cue);
            juce::StringArray hot;
            for (const auto& h : r.hot)
                hot.add (juce::String (h.at, 4));
            e->setAttribute ("hot", hot.joinIntoString (" "));
            for (int i = 0; i < numHotCues; ++i)
                if (const auto& h = r.hot[static_cast<size_t> (i)]; h.isSet() && (h.name.isNotEmpty() || h.colour != 0))
                {
                    auto* m = e->createNewChildElement ("CUE");
                    m->setAttribute ("n", i);
                    setIf (*m, "name", h.name);
                    setIf (*m, "colour", colourText (h.colour));
                }
            for (int i = 0; i < numSavedLoops; ++i)
                if (const auto& l = r.loops[static_cast<size_t> (i)]; l.isSet())
                {
                    auto* m = e->createNewChildElement ("LOOP");
                    m->setAttribute ("n", i);
                    m->setAttribute ("a", l.a);
                    m->setAttribute ("b", l.b);
                    setIf (*m, "name", l.name);
                }
            writeBeats (*e, r.beats);
        }
        return root.writeTo (file);          // escribe en un temporal y sustituye al final
    }

    void Library::loadLists (const juce::File& file)
    {
        playlists.clear();
        smartLists.clear();
        prepare.clear();
        history.clear();
        const auto xml = juce::XmlDocument::parse (file);
        if (xml == nullptr || ! xml->hasTagName ("DJLISTS"))
            return;
        const auto paths = [] (const juce::XmlElement& e)
        {
            std::vector<juce::String> out;
            for (auto* t : e.getChildWithTagNameIterator ("T"))
                out.push_back (t->getStringAttribute ("p"));
            return out;
        };
        for (auto* e : xml->getChildIterator())
        {
            if (e->hasTagName ("LIST"))
                playlists.push_back ({ e->getStringAttribute ("name"), paths (*e) });
            else if (e->hasTagName ("PREPARE"))
                prepare = paths (*e);
            else if (e->hasTagName ("SMART"))
            {
                SmartList s;
                s.name = e->getStringAttribute ("name");
                s.rule.text = e->getStringAttribute ("text");
                s.rule.genre = e->getStringAttribute ("genre");
                s.rule.bpmFrom = e->getDoubleAttribute ("bpmFrom");
                s.rule.bpmTo = e->getDoubleAttribute ("bpmTo");
                s.rule.camelot = e->getStringAttribute ("camelot");
                s.rule.minRating = e->getIntAttribute ("rating");
                s.rule.addedDays = e->getIntAttribute ("days");
                s.rule.neverPlayed = e->getBoolAttribute ("neverPlayed");
                smartLists.push_back (std::move (s));
            }
            else if (e->hasTagName ("SESSION"))
            {
                Session s;
                s.started = e->getStringAttribute ("started").getLargeIntValue();
                for (auto* t : e->getChildWithTagNameIterator ("T"))
                    s.plays.emplace_back (t->getStringAttribute ("at").getLargeIntValue(), t->getStringAttribute ("p"));
                if (! s.plays.empty())
                    history.push_back (std::move (s));
            }
        }
    }

    bool Library::saveLists (const juce::File& file) const
    {
        juce::XmlElement root ("DJLISTS");
        const auto add = [] (juce::XmlElement& e, const std::vector<juce::String>& paths)
        {
            for (const auto& p : paths)
                e.createNewChildElement ("T")->setAttribute ("p", p);
        };
        for (const auto& p : playlists)
        {
            auto* e = root.createNewChildElement ("LIST");
            e->setAttribute ("name", p.name);
            add (*e, p.paths);
        }
        if (! prepare.empty())
            add (*root.createNewChildElement ("PREPARE"), prepare);
        for (const auto& s : smartLists)
        {
            auto* e = root.createNewChildElement ("SMART");
            e->setAttribute ("name", s.name);
            setIf (*e, "text", s.rule.text);
            setIf (*e, "genre", s.rule.genre);
            if (s.rule.bpmFrom > 0.0) e->setAttribute ("bpmFrom", s.rule.bpmFrom);
            if (s.rule.bpmTo > 0.0)   e->setAttribute ("bpmTo", s.rule.bpmTo);
            setIf (*e, "camelot", s.rule.camelot);
            if (s.rule.minRating > 0) e->setAttribute ("rating", s.rule.minRating);
            if (s.rule.addedDays > 0) e->setAttribute ("days", s.rule.addedDays);
            if (s.rule.neverPlayed)   e->setAttribute ("neverPlayed", 1);
        }
        for (const auto& s : history)
        {
            auto* e = root.createNewChildElement ("SESSION");
            e->setAttribute ("started", juce::String (s.started));
            for (const auto& [at, path] : s.plays)
            {
                auto* t = e->createNewChildElement ("T");
                t->setAttribute ("at", juce::String (at));
                t->setAttribute ("p", path);
            }
        }
        return root.writeTo (file);
    }

    // =====================================================================================
    Library::ImportResult Library::importRekordbox (const juce::File& file)
    {
        ImportResult result;
        const auto xml = juce::XmlDocument::parse (file);
        if (xml == nullptr || ! xml->hasTagName ("DJ_PLAYLISTS"))
        {
            result.error = "xml";
            return result;
        }
        std::map<juce::String, juce::String> byId, byLocation;
        if (auto* collection = xml->getChildByName ("COLLECTION"))
            for (auto* t : collection->getChildWithTagNameIterator ("TRACK"))
            {
                // file://localhost/C:/Música/Tema.mp3 (con %20 y demás)
                const auto location = t->getStringAttribute ("Location");
                auto path = juce::URL::removeEscapeChars (location.replace ("+", "%2B"));
                for (const char* prefix : { "file://localhost", "file://" })
                    if (path.startsWithIgnoreCase (prefix))
                    {
                        path = path.substring (juce::String (prefix).length());
                        break;
                    }
                if (path.length() > 2 && path[0] == '/' && path[2] == ':')
                    path = path.substring (1);
               #if JUCE_WINDOWS
                path = path.replaceCharacter ('/', '\\');
               #endif
                if (! juce::File::isAbsolutePath (path) || ! juce::File (path).existsAsFile())
                {
                    ++result.missing;
                    continue;
                }
                const juce::File f (path);
                path = f.getFullPathName();
                byId[t->getStringAttribute ("TrackID")] = path;
                byLocation[location] = path;
                auto& r = touch (f);
                ++result.tracks;
                const auto text = [t] (const char* name, juce::String& to)
                {
                    if (const auto v = t->getStringAttribute (name).trim(); v.isNotEmpty())
                        to = v;
                };
                text ("Name", r.title);
                text ("Artist", r.artist);
                text ("Album", r.album);
                text ("Genre", r.genre);
                text ("Comments", r.comment);
                if (t->getIntAttribute ("Year") > 0)
                    r.year = t->getStringAttribute ("Year");
                r.tagsRead = true;
                if (const double d = t->getDoubleAttribute ("TotalTime"); d > 0.0 && r.duration <= 0.0)
                    r.duration = d;
                if (const int stars = t->getIntAttribute ("Rating"); stars > 0)
                    r.rating = juce::jlimit (0, 5, juce::roundToInt (stars / 51.0));
                r.plays = std::max (r.plays, t->getIntAttribute ("PlayCount"));
                if (const auto c = t->getStringAttribute ("Colour"); c.startsWithIgnoreCase ("0x"))
                    r.colour = 0xff000000u | static_cast<juce::uint32> (c.substring (2).getHexValue32());
                if (const auto date = juce::Time::fromISO8601 (t->getStringAttribute ("DateAdded")); date.toMilliseconds() > 0)
                    r.added = date.toMilliseconds();
                if (const auto key = camelotFromText (t->getStringAttribute ("Tonality")); key.isNotEmpty())
                {
                    r.camelot = key;
                    r.key = t->getStringAttribute ("Tonality");
                }
                // Rejilla: tramos con su primer pulso (Inizio), tempo y qué pulso del compás es (Battito)
                struct Tempo { double start, bpm; int beat; };
                std::vector<Tempo> tempos;
                for (auto* m : t->getChildWithTagNameIterator ("TEMPO"))
                    if (const double bpm = m->getDoubleAttribute ("Bpm"); bpm > 20.0 && bpm < 400.0)
                        tempos.push_back ({ m->getDoubleAttribute ("Inizio"), bpm, m->getIntAttribute ("Battito", 1) });
                std::sort (tempos.begin(), tempos.end(), [] (const auto& a, const auto& b) { return a.start < b.start; });
                const double length = std::max (r.duration, t->getDoubleAttribute ("TotalTime"));
                if (! tempos.empty() && length > 0.0)
                {
                    const auto& first = tempos.front();
                    const double period = 60.0 / first.bpm;
                    const double anchor = first.start - (juce::jlimit (1, 4, first.beat) - 1) * period;
                    const double firstEnd = tempos.size() > 1 ? tempos[1].start - period * 0.5 : length;
                    auto beats = straightGrid (anchor, period, firstEnd);
                    for (size_t k = 1; k < tempos.size(); ++k)
                    {
                        const double p = 60.0 / tempos[k].bpm;
                        const double end = k + 1 < tempos.size() ? tempos[k + 1].start - p * 0.5 : length;
                        for (double at = tempos[k].start; at <= end; at += p)
                            beats.push_back (at);
                    }
                    if (beats.size() > 1)
                    {
                        r.beats = std::move (beats);
                        const double average = t->getDoubleAttribute ("AverageBpm");
                        r.bpm = average > 20.0 ? average : first.bpm;
                    }
                }
                else if (const double average = t->getDoubleAttribute ("AverageBpm"); average > 20.0 && r.bpm <= 0.0)
                    r.bpm = average;
                // Marcas: Num 0..7 son los pads; -1, las memorias (la primera pasa a ser el CUE)
                bool cueSet = false;
                for (auto* m : t->getChildWithTagNameIterator ("POSITION_MARK"))
                {
                    const int num = m->getIntAttribute ("Num", -1), type = m->getIntAttribute ("Type");
                    const double start = m->getDoubleAttribute ("Start", -1.0), end = m->getDoubleAttribute ("End", -1.0);
                    if (start < 0.0)
                        continue;
                    if (type == 4 && end > start)
                    {
                        const auto slot = juce::isPositiveAndBelow (num, numSavedLoops)
                                              ? r.loops.begin() + num
                                              : std::find_if (r.loops.begin(), r.loops.end(), [] (const auto& l) { return ! l.isSet(); });
                        if (slot != r.loops.end())
                            *slot = { start, end, m->getStringAttribute ("Name") };
                    }
                    if (juce::isPositiveAndBelow (num, numHotCues))
                    {
                        auto& h = r.hot[static_cast<size_t> (num)];
                        h.at = start;
                        h.name = m->getStringAttribute ("Name");
                        h.colour = m->hasAttribute ("Red") ? 0xff000000u | (static_cast<juce::uint32> (m->getIntAttribute ("Red") & 255) << 16)
                                                                 | (static_cast<juce::uint32> (m->getIntAttribute ("Green") & 255) << 8)
                                                                 | static_cast<juce::uint32> (m->getIntAttribute ("Blue") & 255)
                                                           : 0;
                    }
                    else if (type == 0 && ! cueSet)
                    {
                        r.cue = start;
                        cueSet = true;
                    }
                }
            }

        // Listas (las carpetas se aplanan: «Carpeta / Lista»)
        const std::function<void (const juce::XmlElement&, const juce::String&)> walk = [&] (const juce::XmlElement& node, const juce::String& prefix)
        {
            for (auto* n : node.getChildWithTagNameIterator ("NODE"))
            {
                const auto name = n->getStringAttribute ("Name");
                if (n->getIntAttribute ("Type") == 0)
                {
                    walk (*n, name == "ROOT" ? juce::String() : prefix + name + " / ");
                    continue;
                }
                const auto& ids = n->getIntAttribute ("KeyType") == 0 ? byId : byLocation;
                Playlist list;
                for (auto* t : n->getChildWithTagNameIterator ("TRACK"))
                    if (const auto it = ids.find (t->getStringAttribute ("Key")); it != ids.end())
                        list.paths.push_back (it->second);
                if (list.paths.empty())
                    continue;
                list.name = uniqueListName (prefix + name);
                playlists.push_back (std::move (list));
                ++result.lists;
            }
        };
        if (auto* lists = xml->getChildByName ("PLAYLISTS"))
            walk (*lists, {});
        return result;
    }

    Library::ImportResult Library::importM3u (const juce::File& file)
    {
        ImportResult result;
        juce::MemoryBlock data;
        if (! file.loadFileAsData (data) || data.getSize() > 32 * 1024 * 1024)
        {
            result.error = "m3u";
            return result;
        }
        // UTF-8 si lo es; si no, Latin-1 (los .m3u antiguos)
        const auto* bytes = static_cast<const char*> (data.getData());
        const auto size = static_cast<int> (data.getSize());
        juce::String text;
        if (juce::CharPointer_UTF8::isValidString (bytes, size))
            text = juce::String::fromUTF8 (bytes, size);
        else
            for (int i = 0; i < size; ++i)
                text += juce::String::charToString (static_cast<juce::juce_wchar> (static_cast<unsigned char> (bytes[i])));
        Playlist list;
        for (auto line : juce::StringArray::fromLines (text))
        {
            line = line.trim().trimCharactersAtStart (juce::String::charToString (0xfeff));
            if (line.isEmpty() || line.startsWithChar ('#'))
                continue;
            if (line.startsWithIgnoreCase ("file://"))
                line = juce::URL::removeEscapeChars (line.fromFirstOccurrenceOf ("file://", false, true).replace ("+", "%2B"));
           #if ! JUCE_WINDOWS
            line = line.replaceCharacter ('\\', '/');
           #endif
            const auto f = juce::File::isAbsolutePath (line) ? juce::File (line) : file.getParentDirectory().getChildFile (line);
            if (! f.existsAsFile())
            {
                ++result.missing;
                continue;
            }
            touch (f);
            list.paths.push_back (f.getFullPathName());
            ++result.tracks;
        }
        if (! list.paths.empty())
        {
            list.name = uniqueListName (file.getFileNameWithoutExtension());
            playlists.push_back (std::move (list));
            result.lists = 1;
        }
        return result;
    }

    bool Library::exportM3u (const juce::File& file, const std::vector<juce::String>& paths) const
    {
        juce::String text ("#EXTM3U\r\n");
        for (const auto& p : paths)
        {
            const auto* r = find (p);
            text << "#EXTINF:" << juce::String (r != nullptr ? juce::roundToInt (r->duration) : -1) << ","
                 << (r != nullptr && r->artist.isNotEmpty() ? r->artist + " - " : juce::String()) << displayTitle (p, r) << "\r\n"
                 << p << "\r\n";
        }
        return file.replaceWithText (text, false, false, nullptr);
    }
}
