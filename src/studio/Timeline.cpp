#include "studio/Timeline.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace amt::studio
{
    std::vector<Segment> resolveOverlaps (const std::vector<ClipPlacement>& clips)
    {
        std::vector<Segment> segments;

        for (size_t index = 0; index < clips.size(); ++index)
        {
            const auto& clip = clips[index];
            if (clip.length <= 0)
                continue;

            const auto newStart = clip.start;
            const auto newEnd = clip.start + clip.length;
            std::vector<Segment> kept;

            for (const auto& s : segments)
            {
                const auto sEnd = s.start + s.length;
                if (sEnd <= newStart || s.start >= newEnd)
                {
                    kept.push_back (s);
                    continue;
                }

                if (s.start < newStart)   // parte de delante que sigue sonando
                    kept.push_back ({ s.clipId, s.start, newStart - s.start, s.sourceOffset, s.placement });

                if (sEnd > newEnd)        // parte de detrás que sigue sonando
                    kept.push_back ({ s.clipId, newEnd, sEnd - newEnd, s.sourceOffset + (newEnd - s.start), s.placement });
            }

            kept.push_back ({ clip.clipId, newStart, clip.length, clip.sourceOffset, static_cast<int> (index) });
            segments = std::move (kept);
        }

        std::sort (segments.begin(), segments.end(), [] (const Segment& a, const Segment& b) { return a.start < b.start; });
        return segments;
    }

    std::vector<FadedSegment> crossfadeOverlaps (const std::vector<Segment>& segments,
                                                 const std::vector<ClipPlacement>& placements, std::int64_t fade)
    {
        std::vector<FadedSegment> out;
        out.reserve (segments.size());
        for (const auto& s : segments)
        {
            FadedSegment f;
            static_cast<Segment&> (f) = s;
            out.push_back (f);
        }
        if (fade <= 0)
            return out;

        auto placementOf = [&placements] (const Segment& s) -> const ClipPlacement*
        {
            return s.placement >= 0 && static_cast<size_t> (s.placement) < placements.size()
                       ? &placements[static_cast<size_t> (s.placement)] : nullptr;
        };

        for (size_t i = 0; i + 1 < out.size(); ++i)
        {
            auto& a = out[i];
            auto& b = out[i + 1];
            if (a.start + a.length != b.start || a.placement == b.placement)
                continue;
            const auto* pa = placementOf (a);
            const auto* pb = placementOf (b);
            if (pa == nullptr || pb == nullptr)
                continue;
            const bool aEndsNaturally = a.start + a.length == pa->start + pa->length;
            const bool bStartsNaturally = b.start == pb->start;

            if (bStartsNaturally && ! aEndsNaturally)
            {
                // b entra tapando a a: a sigue sonando dentro de b mientras se apaga
                const auto available = (pa->start + pa->length) - (a.start + a.length);
                const auto x = std::min ({ fade, b.length / 2, available });
                if (x <= 0)
                    continue;
                a.length += x;
                a.fadeOut = x;
                b.fadeIn = x;
            }
            else if (aEndsNaturally && ! bStartsNaturally)
            {
                // a (la de encima) termina y b vuelve a oírse: b empieza antes, dentro de a
                const auto available = b.start - pb->start;
                const auto x = std::min ({ fade, a.length / 2, available });
                if (x <= 0)
                    continue;
                b.start -= x;
                b.sourceOffset -= x;
                b.length += x;
                b.fadeIn = x;
                a.fadeOut = x;
            }
        }
        return out;
    }

    float crossfadeGain (std::int64_t length, std::int64_t fadeIn, std::int64_t fadeOut, std::int64_t index) noexcept
    {
        constexpr double halfPi = 1.5707963267948966;
        double g = 1.0;
        if (fadeIn > 0 && index < fadeIn)
            g *= std::sin (halfPi * (static_cast<double> (std::max<std::int64_t> (index, 0)) + 0.5) / static_cast<double> (fadeIn));
        const auto fromEnd = length - 1 - index;
        if (fadeOut > 0 && fromEnd < fadeOut)
            g *= std::sin (halfPi * (static_cast<double> (std::max<std::int64_t> (fromEnd, 0)) + 0.5) / static_cast<double> (fadeOut));
        return static_cast<float> (g);
    }

    float crossfadeGain (const FadedSegment& segment, std::int64_t index) noexcept
    {
        return crossfadeGain (segment.length, segment.fadeIn, segment.fadeOut, index);
    }

    // =====================================================================================
    // Edición de tomas
    // =====================================================================================
    PlacedClip clampFades (PlacedClip clip) noexcept
    {
        clip.fadeIn = std::clamp<std::int64_t> (clip.fadeIn, 0, clip.length);
        clip.fadeOut = std::clamp<std::int64_t> (clip.fadeOut, 0, clip.length);
        if (clip.fadeIn + clip.fadeOut > clip.length)
        {
            // Se reparten en proporción
            const double total = static_cast<double> (clip.fadeIn + clip.fadeOut);
            clip.fadeIn = static_cast<std::int64_t> (std::floor (static_cast<double> (clip.length) * static_cast<double> (clip.fadeIn) / total));
            clip.fadeOut = clip.length - clip.fadeIn;
        }
        clip.gainDb = std::clamp (clip.gainDb, minClipGainDb, maxClipGainDb);
        return clip;
    }

    bool splitClip (const PlacedClip& clip, std::int64_t at, PlacedClip& left, PlacedClip& right) noexcept
    {
        if (at - clip.start < minClipLength || clip.end() - at < minClipLength)
            return false;
        left = clip;
        left.length = at - clip.start;
        left.fadeOut = 0;
        right = clip;
        right.start = at;
        right.offset = clip.offset + left.length;
        right.length = clip.length - left.length;
        right.fadeIn = 0;
        left = clampFades (left);
        right = clampFades (right);
        return true;
    }

    PlacedClip trimStart (const PlacedClip& clip, std::int64_t newStart) noexcept
    {
        // Límites: el principio del audio (offset 0) y dejar al menos minClipLength
        const auto earliest = clip.start - clip.offset;
        const auto latest = clip.end() - minClipLength;
        newStart = std::clamp (newStart, std::max<std::int64_t> (earliest, 0), std::max (latest, earliest));
        PlacedClip out = clip;
        const auto delta = newStart - clip.start;
        out.start = newStart;
        out.offset = clip.offset + delta;
        out.length = clip.length - delta;
        return clampFades (out);
    }

    PlacedClip trimEnd (const PlacedClip& clip, std::int64_t newEnd, std::int64_t sourceLength) noexcept
    {
        const auto latest = clip.start + (sourceLength - clip.offset);
        newEnd = std::clamp (newEnd, clip.start + minClipLength, std::max (latest, clip.start + minClipLength));
        PlacedClip out = clip;
        out.length = newEnd - clip.start;
        return clampFades (out);
    }

    float clipGainAt (const PlacedClip& clip, std::int64_t p) noexcept
    {
        float g = std::pow (10.0f, clip.gainDb / 20.0f);
        constexpr double halfPi = 1.57079632679489661923;
        if (clip.fadeIn > 0 && p < clip.fadeIn)
            g *= static_cast<float> (std::sin (halfPi * static_cast<double> (std::max<std::int64_t> (p, 0)) / static_cast<double> (clip.fadeIn)));
        const auto fromEnd = clip.length - p;
        if (clip.fadeOut > 0 && fromEnd < clip.fadeOut)
            g *= static_cast<float> (std::sin (halfPi * static_cast<double> (std::max<std::int64_t> (fromEnd, 0)) / static_cast<double> (clip.fadeOut)));
        return g;
    }

    bool promoteRange (std::vector<PlacedClip>& clips, int index, std::int64_t from, std::int64_t to)
    {
        if (index < 0 || index >= static_cast<int> (clips.size()))
            return false;
        const auto source = clips[static_cast<size_t> (index)];
        from = std::max (from, source.start);
        to = std::min (to, source.end());
        if (to - from < minClipLength)
            return false;

        if (from == source.start && to == source.end())
        {
            clips.erase (clips.begin() + index);
            clips.push_back (source);
            return true;
        }

        // Copia recortada encima; con fundidos cortos (5 ms a 48 kHz) en los cortes para que no chasquee
        PlacedClip piece = source;
        piece.start = from;
        piece.offset = source.offset + (from - source.start);
        piece.length = to - from;
        piece.fadeIn = from > source.start ? std::min<std::int64_t> (240, piece.length / 4) : source.fadeIn;
        piece.fadeOut = to < source.end() ? std::min<std::int64_t> (240, piece.length / 4) : source.fadeOut;
        clips.push_back (clampFades (piece));
        return true;
    }

    std::vector<int> clipsAt (const std::vector<PlacedClip>& clips, std::int64_t position)
    {
        std::vector<int> out;
        for (int i = static_cast<int> (clips.size()) - 1; i >= 0; --i)
        {
            const auto& c = clips[static_cast<size_t> (i)];
            if (position >= c.start && position < c.end())
                out.push_back (i);
        }
        return out;
    }

    std::vector<ClipPlacement> placementsOf (const std::vector<PlacedClip>& clips)
    {
        std::vector<ClipPlacement> out;
        out.reserve (clips.size());
        for (const auto& c : clips)
            out.push_back ({ c.clipId, c.start, c.length, c.offset });
        return out;
    }

    std::string formatTime (std::int64_t samples, double sampleRate)
    {
        if (sampleRate <= 0.0)
            return "0:00.0";

        const bool negative = samples < 0;
        const auto tenths = static_cast<std::int64_t> (std::floor (std::abs (static_cast<double> (samples)) / sampleRate * 10.0));
        const auto minutes = tenths / 600;
        const auto seconds = (tenths / 10) % 60;
        const auto tenth = tenths % 10;

        char text[48];
        std::snprintf (text, sizeof (text), "%s%lld:%02lld.%lld", negative ? "-" : "",
                       static_cast<long long> (minutes), static_cast<long long> (seconds), static_cast<long long> (tenth));
        return text;
    }

    CompensatedTake compensateLatency (std::int64_t recordStart, std::int64_t latencySamples) noexcept
    {
        latencySamples = std::max<std::int64_t> (0, latencySamples);
        const auto start = recordStart - latencySamples;
        if (start >= 0)
            return { start, 0 };
        // La toma no puede empezar antes del inicio del proyecto: se descarta lo que sobra.
        return { 0, -start };
    }

    // ---------------------------------------------------------------------------------------
    std::vector<PlacedClip> extractRange (const std::vector<PlacedClip>& clips, std::int64_t from, std::int64_t to,
                                          std::int64_t edgeFade)
    {
        std::vector<PlacedClip> out;
        if (to <= from)
            return out;
        for (const auto& seg : resolveOverlaps (placementsOf (clips)))
        {
            const std::int64_t a = std::max (from, seg.start), b = std::min (to, seg.start + seg.length);
            if (b - a < minClipLength || seg.placement < 0)
                continue;
            const auto& placed = clips[static_cast<size_t> (seg.placement)];
            PlacedClip piece = placed;
            piece.start = a - from;
            piece.offset = placed.offset + (a - placed.start);
            piece.length = b - a;
            piece.fadeIn = a == placed.start ? placed.fadeIn : (a == from ? edgeFade : 0);
            piece.fadeOut = b == placed.end() ? placed.fadeOut : (b == to ? edgeFade : 0);
            out.push_back (clampFades (piece));
        }
        return out;
    }

    void eraseRange (std::vector<PlacedClip>& clips, std::int64_t from, std::int64_t to, std::int64_t edgeFade)
    {
        if (to <= from)
            return;
        std::vector<PlacedClip> result;
        result.reserve (clips.size() + 2);
        for (const auto& c : clips)
        {
            if (c.end() <= from || c.start >= to)
            {
                result.push_back (c);
                continue;
            }
            if (c.start < from && from - c.start >= minClipLength)
            {
                PlacedClip left = c;
                left.length = from - c.start;
                left.fadeOut = edgeFade;
                result.push_back (clampFades (left));
            }
            if (c.end() > to && c.end() - to >= minClipLength)
            {
                PlacedClip right = c;
                right.offset = c.offset + (to - c.start);
                right.start = to;
                right.length = c.end() - to;
                right.fadeIn = edgeFade;
                result.push_back (clampFades (right));
            }
        }
        clips = std::move (result);
    }

    void pasteClips (std::vector<PlacedClip>& clips, const std::vector<PlacedClip>& pieces, std::int64_t at,
                     std::int64_t length, std::int64_t edgeFade)
    {
        at = std::max<std::int64_t> (0, at);
        eraseRange (clips, at, at + length, edgeFade);
        for (auto p : pieces)
        {
            p.start += at;
            clips.push_back (p);
        }
    }

    void removeTime (std::vector<PlacedClip>& clips, std::int64_t from, std::int64_t to, std::int64_t edgeFade)
    {
        if (to <= from)
            return;
        eraseRange (clips, from, to, edgeFade);
        for (auto& c : clips)
            if (c.start >= to)
                c.start -= to - from;
    }

    void insertTime (std::vector<PlacedClip>& clips, std::int64_t at, std::int64_t length, std::int64_t edgeFade)
    {
        if (length <= 0)
            return;
        std::vector<PlacedClip> result;
        for (const auto& c : clips)
        {
            PlacedClip left, right;
            if (c.start < at && c.end() > at && splitClip (c, at, left, right))
            {
                left.fadeOut = edgeFade;
                right.fadeIn = edgeFade;
                result.push_back (clampFades (left));
                right.start += length;
                result.push_back (clampFades (right));
            }
            else
            {
                PlacedClip moved = c;
                if (moved.start >= at)
                    moved.start += length;
                result.push_back (moved);
            }
        }
        clips = std::move (result);
    }

    std::pair<float, float> panGains (PanLaw law, float volume, float pan) noexcept
    {
        pan = std::isfinite (pan) ? std::clamp (pan, -1.0f, 1.0f) : 0.0f;
        switch (law)
        {
            case PanLaw::constantPower:
            case PanLaw::constantPowerCentre:
            {
                // cos/sin: L² + R² constante. Sin compensar, -3 dB en el centro; compensada, 0 dB en el centro.
                const double angle = (static_cast<double> (pan) + 1.0) * 0.25 * 3.14159265358979323846;
                const double scale = law == PanLaw::constantPowerCentre ? 1.4142135623730951 : 1.0;
                return { static_cast<float> (volume * scale * std::cos (angle)), static_cast<float> (volume * scale * std::sin (angle)) };
            }
            case PanLaw::balance:
            default:
                return { volume * (pan <= 0.0f ? 1.0f : 1.0f - pan), volume * (pan >= 0.0f ? 1.0f : 1.0f + pan) };
        }
    }

    // =====================================================================================
    // Ripple
    // =====================================================================================
    std::vector<TimeSpan> mergeSpans (std::vector<TimeSpan> spans)
    {
        std::erase_if (spans, [] (const TimeSpan& s) { return s.to <= s.from; });
        std::sort (spans.begin(), spans.end(), [] (const TimeSpan& a, const TimeSpan& b) { return a.from < b.from; });
        std::vector<TimeSpan> out;
        for (const auto& s : spans)
        {
            if (! out.empty() && s.from <= out.back().to)
                out.back().to = std::max (out.back().to, s.to);
            else
                out.push_back (s);
        }
        return out;
    }

    void shiftClipsAfter (std::vector<PlacedClip>& clips, std::int64_t pivot, std::int64_t delta, const std::vector<int>& exceptUids)
    {
        for (auto& c : clips)
            if (c.start >= pivot && std::find (exceptUids.begin(), exceptUids.end(), c.uid) == exceptUids.end())
                c.start = std::max<std::int64_t> (0, c.start + delta);
    }

    // =====================================================================================
    // Carriles
    // =====================================================================================
    std::vector<std::vector<PlacedClip>> splitIntoLanes (const std::vector<PlacedClip>& clips)
    {
        std::vector<std::vector<PlacedClip>> lanes;
        for (const auto& c : clips)
        {
            const auto fits = [&c] (const std::vector<PlacedClip>& lane)
            {
                return std::none_of (lane.begin(), lane.end(), [&c] (const PlacedClip& o) { return o.start < c.end() && c.start < o.end(); });
            };
            const auto lane = std::find_if (lanes.begin(), lanes.end(), fits);
            if (lane != lanes.end())
                lane->push_back (c);
            else
                lanes.push_back ({ c });
        }
        return lanes;
    }

    bool useLane (std::vector<PlacedClip>& clips, const std::vector<std::vector<PlacedClip>>& lanes, std::size_t lane, std::int64_t from, std::int64_t to,
                  std::int64_t crossfade)
    {
        if (lane >= lanes.size())
            return false;
        // La toma de un carril de la que salió un trozo: el mismo audio en el mismo sitio, y al menos ese trozo
        const auto originOf = [&lanes] (const PlacedClip& c) -> const PlacedClip*
        {
            for (const auto& l : lanes)
                for (const auto& o : l)
                    if (o.clipId == c.clipId && o.start - o.offset == c.start - c.offset && o.start <= c.start && o.end() >= c.end())
                        return &o;
            return nullptr;
        };
        const auto before = clips.size();
        for (const auto& source : lanes[lane])
        {
            const auto a = std::max (from, source.start), b = std::min (to, source.end());
            if (b - a < minClipLength)
                continue;
            // Los que terminaban o empezaban justo en el corte siguen un poco por debajo: así se cruzan con el nuevo
            bool joinsLeft = false, joinsRight = false;
            for (auto& c : clips)
            {
                joinsLeft = joinsLeft || (c.start < a && c.end() >= a);
                joinsRight = joinsRight || (c.start <= b && c.end() > b);
                const auto* origin = c.end() == a || c.start == b ? originOf (c) : nullptr;
                if (origin == nullptr)
                    continue;
                if (const auto more = std::min (crossfade, origin->end() - c.end()); c.end() == a && more > 0)
                {
                    c.length += more;
                    c.fadeOut = 0;
                }
                if (const auto more = std::min (crossfade, c.start - origin->start); c.start == b && more > 0)
                {
                    c.start -= more;
                    c.offset -= more;
                    c.length += more;
                    c.fadeIn = 0;
                }
            }
            PlacedClip piece = source;
            piece.uid = piece.group = 0;
            piece.start = a;
            piece.offset = source.offset + (a - source.start);
            piece.length = b - a;
            const auto edge = std::min<std::int64_t> (crossfade / 2, piece.length / 4);
            piece.fadeIn = a == source.start ? source.fadeIn : joinsLeft ? 0 : edge;
            piece.fadeOut = b == source.end() ? source.fadeOut : joinsRight ? 0 : edge;
            clips.push_back (clampFades (piece));
        }
        if (clips.size() == before)
            return false;

        // Tapado del todo por lo que hay encima y, además, en un carril con el mismo audio en el mismo sitio
        for (std::size_t i = before; i-- > 0;)
        {
            std::vector<TimeSpan> above;
            for (std::size_t k = i + 1; k < clips.size(); ++k)
                above.push_back ({ clips[k].start, clips[k].end() });
            const auto& c = clips[i];
            const auto merged = mergeSpans (std::move (above));
            if (std::any_of (merged.begin(), merged.end(), [&c] (const TimeSpan& s) { return s.from <= c.start && s.to >= c.end(); }) && originOf (c) != nullptr)
                clips.erase (clips.begin() + static_cast<std::ptrdiff_t> (i));
        }
        return true;
    }
}
