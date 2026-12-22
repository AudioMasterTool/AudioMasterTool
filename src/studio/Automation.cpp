#include "studio/Automation.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace amt::studio
{
    namespace
    {
        auto firstAtOrAfter (const std::vector<AutomationPoint>& points, std::int64_t position) noexcept
        {
            return std::lower_bound (points.begin(), points.end(), position,
                                     [] (const AutomationPoint& p, std::int64_t at) { return p.position < at; });
        }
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
        }
        return "volume";
    }

    bool automationFromKey (std::string_view key, AutomationTarget& target) noexcept
    {
        for (const auto t : { AutomationTarget::volume, AutomationTarget::pan, AutomationTarget::mute, AutomationTarget::send, AutomationTarget::pedal })
            if (key == automationKey (t))
            {
                target = t;
                return true;
            }
        return false;
    }

    float automationValueAt (const std::vector<AutomationPoint>& points, bool stepped, std::int64_t position) noexcept
    {
        const auto next = firstAtOrAfter (points, position);
        if (next == points.end())
            return points.back().value;
        if (next == points.begin() || next->position == position)
            return next->value;
        const auto& previous = *(next - 1);
        if (stepped)
            return previous.value;
        const double t = static_cast<double> (position - previous.position) / static_cast<double> (next->position - previous.position);
        return static_cast<float> (previous.value + (next->value - previous.value) * t);
    }

    int setAutomationPoint (std::vector<AutomationPoint>& points, std::int64_t position, float value)
    {
        position = std::max<std::int64_t> (0, position);
        const auto at = firstAtOrAfter (points, position);
        const auto index = static_cast<int> (at - points.begin());
        if (at != points.end() && at->position == position)
            points[static_cast<size_t> (index)].value = value;
        else
            points.insert (at, { position, value });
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
        points[i] = { std::max (lowest, position), value };
    }

    void thinAutomation (std::vector<AutomationPoint>& points, bool stepped, float tolerance)
    {
        if (points.size() < 3)
            return;
        std::vector<char> keep (points.size(), 0);
        keep.front() = keep.back() = 1;
        if (stepped)
        {
            for (size_t i = 1; i + 1 < points.size(); ++i)
                keep[i] = std::abs (points[i].value - points[i - 1].value) > tolerance ? 1 : 0;
        }
        else
        {
            std::vector<std::pair<size_t, size_t>> pending { { 0, points.size() - 1 } };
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
                    const double error = std::abs (points[i].value - (points[a].value + (points[b].value - points[a].value) * t));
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

    void writeAutomation (std::vector<AutomationPoint>& points, bool stepped, std::int64_t from, std::int64_t to,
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
        thinAutomation (written, stepped, tolerance);

        std::vector<AutomationPoint> result;
        // Justo antes del tramo la curva sigue valiendo lo que valía
        const bool hadCurve = ! points.empty();
        const float before = hadCurve && from > 0 ? automationValueAt (points, stepped, from - 1) : 0.0f;
        for (const auto& p : points)
            if (p.position < from)
                result.push_back (p);
        if (hadCurve && from > 0 && ! stepped && (result.empty() || result.back().position < from - 1))
            result.push_back ({ from - 1, before });
        else if (hadCurve && from > 0 && stepped && result.empty() && before != written.front().value)
            result.push_back ({ 0, before });
        result.insert (result.end(), written.begin(), written.end());
        // Al soltar se vuelve a la curva, si sigue; si no había nada después, el mando se queda donde se dejó
        if (hadCurve && points.back().position > to && firstAtOrAfter (points, to + 1)->position != to + 1)
            result.push_back ({ to + 1, automationValueAt (points, stepped, to + 1) });
        for (const auto& p : points)
            if (p.position > to)
                result.push_back (p);
        points = std::move (result);
    }

    void removeAutomationTime (std::vector<AutomationPoint>& points, bool stepped, std::int64_t from, std::int64_t to)
    {
        if (points.empty() || to <= from)
            return;
        const float before = automationValueAt (points, stepped, from), after = automationValueAt (points, stepped, to);
        const bool reachesBefore = points.front().position < from, reachesAfter = points.back().position > to;
        std::vector<AutomationPoint> result;
        for (const auto& p : points)
            if (p.position < from)
                result.push_back (p);
        // En el corte cada lado conserva su valor (con un salto si no coincidían)
        if (reachesBefore && ! stepped && before != after && result.back().position < from - 1 && from > 0)
            result.push_back ({ from - 1, before });
        if (reachesAfter || result.empty() || before != after)
            result.push_back ({ from, after });
        for (const auto& p : points)
            if (p.position > to)
                result.push_back ({ p.position - (to - from), p.value });
        points = std::move (result);
        thinAutomation (points, stepped, 0.0f);
    }

    void insertAutomationTime (std::vector<AutomationPoint>& points, bool stepped, std::int64_t at, std::int64_t length)
    {
        if (points.empty() || length <= 0)
            return;
        // Dentro del hueco se queda el valor del punto de corte
        const float value = automationValueAt (points, stepped, at);
        const bool crosses = points.front().position < at && points.back().position >= at;
        std::vector<AutomationPoint> result;
        for (const auto& p : points)
            if (p.position < at)
                result.push_back (p);
        if (crosses && ! stepped)
        {
            result.push_back ({ at, value });
            if (firstAtOrAfter (points, at)->position != at)
                result.push_back ({ at + length, value });
        }
        for (const auto& p : points)
            if (p.position >= at)
                result.push_back ({ p.position + length, p.value });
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
            if (! result.empty() && result.back().position == p.position)
                result.back().value = p.value;
            else
                result.push_back (p);
        }
        lane.points = std::move (result);
    }
}
