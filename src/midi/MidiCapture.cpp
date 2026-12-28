#include "midi/MidiCapture.h"

#include <array>

namespace amt::midi
{
    std::vector<CapturedPhrase> lastPerformance (const std::vector<MidiCapture::Event>& events, std::int64_t gap, std::int64_t loopEnd)
    {
        // Lo último que se tocó decide qué frase es: soltar una tecla o el pedal después de parar no cuenta
        std::size_t last = events.size();
        for (std::size_t i = events.size(); i-- > 0;)
            if (events[i].isNoteOn())
            {
                last = i;
                break;
            }
        if (last == events.size())
            return {};

        std::vector<CapturedPhrase> phrases;
        std::array<bool, 128> held {};
        int heldCount = 0;
        const auto follow = [&] (const MidiCapture::Event& e)
        {
            auto& h = held[e.data1 & 0x7f];
            if (e.isNoteOn() && ! h)       { h = true; ++heldCount; }
            else if (e.isNoteOff() && h)   { h = false; --heldCount; }
        };

        if (events[last].song >= 0)
        {
            const auto session = events[last].session;
            std::size_t first = last;
            while (first > 0 && events[first - 1].session == session && events[first - 1].song >= 0)
                --first;
            for (std::size_t i = first; i < events.size(); ++i)
            {
                const auto& e = events[i];
                if (e.session != session || e.song < 0)
                    break;
                if (i == first || e.pass != events[i - 1].pass)
                {
                    if (! phrases.empty())
                        phrases.back().end = std::max (phrases.back().end, loopEnd);      // sonó hasta dar la vuelta
                    phrases.push_back ({ true, e.song, {} });
                    held.fill (false);
                    heldCount = 0;
                }
                auto& p = phrases.back();
                p.messages.push_back ({ e.song, e.status, e.data1, e.data2 });
                p.end = std::max (p.end, e.song);
                follow (e);
                last = i;
            }
            // Notas que seguían pisadas al parar: duran hasta que se sueltan
            auto& p = phrases.back();
            const auto offset = events[last].song - events[last].time;
            for (std::size_t i = last + 1; i < events.size() && heldCount > 0; ++i)
                if (const auto& e = events[i]; e.isNoteOff() && held[e.data1 & 0x7f])
                {
                    p.messages.push_back ({ e.time + offset, e.status, e.data1, e.data2 });
                    p.end = std::max (p.end, e.time + offset);
                    follow (e);
                }
        }
        else
        {
            // Parado: desde la última pausa larga sin ninguna tecla pisada
            std::size_t first = last;
            while (first > 0 && events[first - 1].song < 0)
                --first;
            std::size_t start = first;
            for (std::size_t i = first; i <= last; ++i)
            {
                if (i > first && heldCount == 0 && events[i].time - events[i - 1].time > gap)
                    start = i;
                follow (events[i]);
            }
            while (start < last && ! events[start].isNoteOn())
                ++start;                                      // empieza en la primera nota
            CapturedPhrase p;
            const auto origin = events[start].time;
            for (std::size_t i = start; i < events.size(); ++i)
            {
                const auto& e = events[i];
                p.messages.push_back ({ e.time - origin, e.status, e.data1, e.data2 });
                if (i <= last || e.isNoteOff())
                    p.end = std::max (p.end, e.time - origin);
            }
            phrases.push_back (std::move (p));
        }
        std::erase_if (phrases, [] (const CapturedPhrase& p)
        {
            return std::none_of (p.messages.begin(), p.messages.end(), [] (const CapturedMessage& m) { return (m.status & 0xf0) == 0x90 && m.data2 > 0; });
        });
        return phrases;
    }
}
