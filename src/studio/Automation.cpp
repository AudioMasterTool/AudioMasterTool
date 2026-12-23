#include "studio/Automation.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace amt::studio
{
    namespace
    {
        double onCurve (AutomationShape shape, float v) noexcept
        {
            return shape == AutomationShape::logarithmic ? std::log (std::max (1.0e-6, static_cast<double> (v))) : static_cast<double> (v);
        }

        auto firstAtOrAfter (const std::vector<AutomationPoint>& points, std::int64_t position) noexcept
        {
            return std::lower_bound (points.begin(), points.end(), position,
                                     [] (const AutomationPoint& p, std::int64_t at) { return p.position < at; });
        }
    }

    namespace
    {
        /** Recorrido (0..1) de un tramo a una fracción t de su duración. */
        double progress (AutomationShape shape, const AutomationPoint& from, double t) noexcept
        {
            if (shape == AutomationShape::stepped || from.segment == AutomationSegment::step)
                return 0.0;
            const double k = from.segment == AutomationSegment::curve ? automationMaxBend * static_cast<double> (from.bend) : 0.0;
            return std::abs (k) < 1.0e-6 ? t : std::expm1 (k * t) / std::expm1 (k);
        }

        double valueOn (AutomationShape shape, const AutomationPoint& a, const AutomationPoint& b, std::int64_t position) noexcept
        {
            const double t = static_cast<double> (position - a.position) / static_cast<double> (b.position - a.position);
            const double x = progress (shape, a, t);
            if (x <= 0.0)
                return a.value;
            const double from = onCurve (shape, a.value), to = onCurve (shape, b.value);
            const double v = from + (to - from) * x;
            return shape == AutomationShape::logarithmic ? std::exp (v) : v;
        }
    }

    const char* automationSegmentKey (AutomationSegment segment) noexcept
    {
        return segment == AutomationSegment::curve ? "curve" : segment == AutomationSegment::step ? "step" : "line";
    }

    bool automationSegmentFromKey (std::string_view key, AutomationSegment& segment) noexcept
    {
        for (const auto s : { AutomationSegment::line, AutomationSegment::curve, AutomationSegment::step })
            if (key == automationSegmentKey (s))
            {
                segment = s;
                return true;
            }
        return false;
    }

    const char* automationKey (AutomationTarget target) noexcept
    {
        switch (target)
        {
            case AutomationTarget::volume: return "volume";
            case AutomationTarget::pan:    return "pan";
            case AutomationTarget::mute:   return "mute";
            case AutomationTarget::send:   return "send";
            case AutomationTarget::pedal:  return "pedal";
            case AutomationTarget::instrument: return "instrument";
        }
        return "volume";
    }

    bool automationFromKey (std::string_view key, AutomationTarget& target) noexcept
    {
        for (const auto t : { AutomationTarget::volume, AutomationTarget::pan, AutomationTarget::mute, AutomationTarget::send, AutomationTarget::pedal,
                               AutomationTarget::instrument })
            if (key == automationKey (t))
            {
                target = t;
                return true;
            }
        return false;
    }

    const char* automationShapeKey (AutomationShape shape) noexcept
    {
        return shape == AutomationShape::stepped ? "stepped" : shape == AutomationShape::logarithmic ? "log" : "linear";
    }

    AutomationShape automationShapeFromKey (std::string_view key) noexcept
    {
        return key == "stepped" ? AutomationShape::stepped : key == "log" ? AutomationShape::logarithmic : AutomationShape::linear;
    }

    double automationToUnit (AutomationShape shape, float min, float max, float value) noexcept
    {
        const double low = onCurve (shape, min), high = onCurve (shape, max);
        return high > low ? std::clamp ((onCurve (shape, value) - low) / (high - low), 0.0, 1.0) : 0.0;
    }

    float automationFromUnit (AutomationShape shape, float min, float max, double unit) noexcept
    {
        const double low = onCurve (shape, min), high = onCurve (shape, max);
        const double v = low + (high - low) * std::clamp (unit, 0.0, 1.0);
        if (shape == AutomationShape::stepped)
            return static_cast<float> (std::round (v));
        return std::clamp (static_cast<float> (shape == AutomationShape::logarithmic ? std::exp (v) : v), min, max);
    }

    float automationValueAt (const std::vector<AutomationPoint>& points, AutomationShape shape, std::int64_t position) noexcept
    {
        const auto next = firstAtOrAfter (points, position);
        if (next == points.end())
            return points.back().value;
        if (next == points.begin() || next->position == position)
            return next->value;
        return static_cast<float> (valueOn (shape, *(next - 1), *next, position));
    }

    int splitAutomation (std::vector<AutomationPoint>& points, AutomationShape shape, std::int64_t position)
    {
        if (points.empty())
            return -1;
        const auto next = firstAtOrAfter (points, position);
        const auto index = static_cast<size_t> (next - points.begin());
        if (next != points.end() && next->position == position)
            return static_cast<int> (index);
        AutomationPoint point { position, automationValueAt (points, shape, position) };
        if (next != points.begin())
        {
            auto& previous = points[index - 1];
            point.segment = previous.segment;
            if (next != points.end() && previous.segment == AutomationSegment::curve)
            {
                // Un trozo de exponencial es otra exponencial, con el exponente que le toca por su duración
                const auto t = static_cast<float> (static_cast<double> (position - previous.position)
                                                   / static_cast<double> (next->position - previous.position));
                point.bend = previous.bend * (1.0f - t);
                previous.bend *= t;
            }
        }
        points.insert (next, point);
        return static_cast<int> (index);
    }

    std::vector<AutomationPoint> copyAutomationRange (const std::vector<AutomationPoint>& points, AutomationShape shape,
                                                      std::int64_t from, std::int64_t to)
    {
        if (points.empty() || to <= from)
            return {};
        auto all = points;
        splitAutomation (all, shape, from);
        splitAutomation (all, shape, to - 1);
        std::vector<AutomationPoint> part;
        for (auto p : all)
            if (p.position >= from && p.position < to)
            {
                p.position -= from;
                part.push_back (p);
            }
        return part;
    }

    void pasteAutomationRange (std::vector<AutomationPoint>& points, AutomationShape shape, std::int64_t at, std::int64_t length,
                               const std::vector<AutomationPoint>& part)
    {
        if (part.empty() || length <= 0 || at < 0)
            return;
        if (! points.empty())
        {
            if (at > 0)
                splitAutomation (points, shape, at - 1);
            splitAutomation (points, shape, at + length);
            std::erase_if (points, [at, length] (const AutomationPoint& p) { return p.position >= at && p.position < at + length; });
            // El salto de una muestra hasta lo pegado es recto
            for (auto& p : points)
                if (p.position == at - 1 && p.segment == AutomationSegment::curve)
                    p.segment = AutomationSegment::line;
        }
        auto where = firstAtOrAfter (points, at) - points.begin();
        for (auto p : part)
        {
            p.position += at;
            if (p.position < at || p.position >= at + length)
                continue;
            points.insert (points.begin() + where++, p);
        }
    }

    void eraseAutomationRange (std::vector<AutomationPoint>& points, AutomationShape shape, std::int64_t from, std::int64_t to)
    {
        const auto inside = [from, to] (const AutomationPoint& p) { return p.position >= from && p.position < to; };
        if (to <= from || std::none_of (points.begin(), points.end(), inside))
            return;
        if (std::all_of (points.begin(), points.end(), inside))
        {
            points.clear();
            return;
        }
        const int first = splitAutomation (points, shape, from);
        splitAutomation (points, shape, to);
        points[static_cast<size_t> (first)].segment = AutomationSegment::line;
        points[static_cast<size_t> (first)].bend = 0.0f;
        std::erase_if (points, [from, to] (const AutomationPoint& p) { return p.position > from && p.position < to; });
    }

    int setAutomationPoint (std::vector<AutomationPoint>& points, std::int64_t position, float value)
    {
        position = std::max<std::int64_t> (0, position);
        const auto at = firstAtOrAfter (points, position);
        const auto index = static_cast<int> (at - points.begin());
        if (at != points.end() && at->position == position)
            points[static_cast<size_t> (index)].value = value;
        else
        {
            AutomationPoint point { position, value };
            if (index > 0)
            {
                point.segment = points[static_cast<size_t> (index) - 1].segment;
                point.bend = points[static_cast<size_t> (index) - 1].bend;
            }
            points.insert (at, point);
        }
        return index;
    }

    void moveAutomationPoint (std::vector<AutomationPoint>& points, int index, std::int64_t position, float value)
    {
        if (index < 0 || index >= static_cast<int> (points.size()))
            return;
        const auto i = static_cast<size_t> (index);
        const auto lowest = i > 0 ? points[i - 1].position + 1 : 0;
        if (i + 1 < points.size())
            position = std::min (position, points[i + 1].position - 1);
        points[i].position = std::max (lowest, position);
        points[i].value = value;
    }

    void thinAutomation (std::vector<AutomationPoint>& points, AutomationShape shape, float tolerance)
    {
        if (points.size() < 3)
            return;
        std::vector<char> keep (points.size(), 0);
        keep.front() = keep.back() = 1;
        if (shape == AutomationShape::stepped)
        {
            for (size_t i = 1; i + 1 < points.size(); ++i)
                keep[i] = std::abs (points[i].value - points[i - 1].value) > tolerance ? 1 : 0;
        }
        else
        {
            // Solo se puede quitar un punto entre dos rectas: los tramos doblados y los saltos se respetan
            std::vector<std::pair<size_t, size_t>> pending;
            size_t start = 0;
            for (size_t i = 0; i + 1 < points.size(); ++i)
                if (points[i].segment != AutomationSegment::line)
                {
                    keep[i] = keep[i + 1] = 1;
                    if (i > start)
                        pending.push_back ({ start, i });
                    start = i + 1;
                }
            if (points.size() - 1 > start)
                pending.push_back ({ start, points.size() - 1 });
            while (! pending.empty())
            {
                const auto [a, b] = pending.back();
                pending.pop_back();
                const double span = static_cast<double> (points[b].position - points[a].position);
                double worst = 0.0;
                size_t split = a;
                for (size_t i = a + 1; i < b; ++i)
                {
                    const double t = static_cast<double> (points[i].position - points[a].position) / span;
                    const double from = onCurve (shape, points[a].value), upTo = onCurve (shape, points[b].value);
                    const double error = std::abs (onCurve (shape, points[i].value) - (from + (upTo - from) * t));
                    if (error > worst)
                    {
                        worst = error;
                        split = i;
                    }
                }
                if (worst > tolerance)
                {
                    keep[split] = 1;
                    pending.push_back ({ a, split });
                    pending.push_back ({ split, b });
                }
            }
        }
        size_t out = 0;
        for (size_t i = 0; i < points.size(); ++i)
            if (keep[i] != 0)
                points[out++] = points[i];
        points.resize (out);
    }

    void writeAutomation (std::vector<AutomationPoint>& points, AutomationShape shape, std::int64_t from, std::int64_t to,
                          std::vector<AutomationPoint> recorded, float tolerance)
    {
        from = std::max<std::int64_t> (0, from);
        if (recorded.empty() || to < from)
            return;
        // Lo que se escribió, en orden y sin repetir posición (vale lo último)
        std::vector<AutomationPoint> written;
        std::stable_sort (recorded.begin(), recorded.end(), [] (const auto& a, const auto& b) { return a.position < b.position; });
        for (auto p : recorded)
        {
            p.position = std::clamp (p.position, from, to);
            if (! written.empty() && written.back().position == p.position)
                written.back().value = p.value;
            else
                written.push_back (p);
        }
        thinAutomation (written, shape, tolerance);

        std::vector<AutomationPoint> result;
        // Justo antes del tramo la curva sigue valiendo lo que valía
        const bool hadCurve = ! points.empty();
        const float before = hadCurve && from > 0 ? automationValueAt (points, shape, from - 1) : 0.0f;
        const float after = hadCurve ? automationValueAt (points, shape, to + 1) : 0.0f;
        const bool goesOn = hadCurve && points.back().position > to;
        const bool pointAfter = goesOn && firstAtOrAfter (points, to + 1)->position == to + 1;
        if (shape != AutomationShape::stepped && hadCurve)
        {
            // Los tramos cortados conservan su forma por los dos lados
            if (from > 0 && points.front().position < from - 1)
                splitAutomation (points, shape, from - 1);
            if (goesOn)
                splitAutomation (points, shape, to + 1);
            for (auto& p : points)
                if (p.position == from - 1)
                {
                    p.segment = AutomationSegment::line;
                    p.bend = 0.0f;
                }
        }
        for (const auto& p : points)
            if (p.position < from)
                result.push_back (p);
        if (hadCurve && from > 0 && shape != AutomationShape::stepped && (result.empty() || result.back().position < from - 1))
            result.push_back ({ from - 1, before });
        else if (hadCurve && from > 0 && shape == AutomationShape::stepped && result.empty() && before != written.front().value)
            result.push_back ({ 0, before });
        result.insert (result.end(), written.begin(), written.end());
        // Al soltar se vuelve a la curva, si sigue; si no había nada después, el mando se queda donde se dejó
        if (goesOn && ! pointAfter && shape == AutomationShape::stepped)
            result.push_back ({ to + 1, after });
        for (const auto& p : points)
            if (p.position > to)
                result.push_back (p);
        points = std::move (result);
    }

    void removeAutomationTime (std::vector<AutomationPoint>& points, AutomationShape shape, std::int64_t from, std::int64_t to)
    {
        if (points.empty() || to <= from)
            return;
        const float before = automationValueAt (points, shape, from), after = automationValueAt (points, shape, to);
        const bool reachesBefore = points.front().position < from, reachesAfter = points.back().position > to;
        // En el corte cada lado conserva su valor y su forma (con un salto si no coincidían)
        if (reachesBefore && shape != AutomationShape::stepped && before != after && from > 0)
        {
            const int last = splitAutomation (points, shape, from - 1);
            points[static_cast<size_t> (last)].segment = AutomationSegment::line;
            points[static_cast<size_t> (last)].bend = 0.0f;
        }
        const int next = splitAutomation (points, shape, to);
        const auto atCut = points[static_cast<size_t> (next)];
        std::vector<AutomationPoint> result;
        for (const auto& p : points)
            if (p.position < from)
                result.push_back (p);
        if (reachesAfter || result.empty() || before != after)
            result.push_back ({ from, after, atCut.segment, atCut.bend });
        for (auto p : points)
            if (p.position > to)
            {
                p.position -= to - from;
                result.push_back (p);
            }
        points = std::move (result);
        thinAutomation (points, shape, 0.0f);
    }

    void insertAutomationTime (std::vector<AutomationPoint>& points, AutomationShape shape, std::int64_t at, std::int64_t length)
    {
        if (points.empty() || length <= 0)
            return;
        // Dentro del hueco se queda el valor del punto de corte
        const bool crosses = points.front().position < at && points.back().position >= at;
        const bool pointAt = std::any_of (points.begin(), points.end(), [at] (const AutomationPoint& p) { return p.position == at; });
        const float value = automationValueAt (points, shape, at);
        if (crosses && shape != AutomationShape::stepped && ! pointAt)
            splitAutomation (points, shape, at);
        std::vector<AutomationPoint> result;
        for (const auto& p : points)
            if (p.position < at)
                result.push_back (p);
        if (crosses && shape != AutomationShape::stepped)
            result.push_back ({ at, value });
        for (auto p : points)
            if (p.position >= at)
            {
                p.position += length;
                result.push_back (p);
            }
        points = std::move (result);
    }

    void cleanAutomation (AutomationLane& lane)
    {
        std::erase_if (lane.points, [] (const AutomationPoint& p) { return ! std::isfinite (p.value) || p.position < 0; });
        std::stable_sort (lane.points.begin(), lane.points.end(), [] (const auto& a, const auto& b) { return a.position < b.position; });
        std::vector<AutomationPoint> result;
        for (auto p : lane.points)
        {
            p.value = std::clamp (p.value, lane.min, lane.max);
            p.bend = p.segment == AutomationSegment::curve && std::isfinite (p.bend) ? std::clamp (p.bend, -1.0f, 1.0f) : 0.0f;
            if (! result.empty() && result.back().position == p.position)
                result.back() = p;
            else
                result.push_back (p);
        }
        lane.points = std::move (result);
    }
}
