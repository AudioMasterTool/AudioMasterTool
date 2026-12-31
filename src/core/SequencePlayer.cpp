#include "core/SequencePlayer.h"

#include "instruments/Instrument.h"

#include <algorithm>
#include <cmath>

namespace amt
{
    SequencePlayer::SequencePlayer()
    {
        buffer.ensureSize (16384);
        host.prepare (48000.0, maxChunk);
        host.setInstrument (instruments::createBuiltinInstrument()).reset();
    }

    SequencePlayer::~SequencePlayer()
    {
        playing.store (false);
        publisher.publish (nullptr).reset();
    }

    void SequencePlayer::prepare (double sr, int)
    {
        sampleRate.store (sr);
        host.prepare (sr, maxChunk);
    }

    void SequencePlayer::deviceStopped()
    {
        sampleRate.store (0.0);
    }

    void SequencePlayer::play (const studio::MidiSequence& sequence, bool loop, int channel, double from)
    {
        auto m = std::make_unique<Material>();
        const auto ch = static_cast<std::uint8_t> (std::clamp (channel, 0, 15));
        m->events.reserve (sequence.notes.size() * 2);
        for (const auto& n : sequence.notes)
        {
            m->events.push_back ({ n.start, static_cast<std::uint8_t> (0x90 | ch), static_cast<std::uint8_t> (n.pitch),
                                   static_cast<std::uint8_t> (std::clamp (n.velocity, 1, 127)) });
            m->events.push_back ({ n.start + n.length, static_cast<std::uint8_t> (0x80 | ch), static_cast<std::uint8_t> (n.pitch), 0 });
        }
        std::stable_sort (m->events.begin(), m->events.end(), [] (const Event& a, const Event& b)
        {
            if (a.seconds < b.seconds)
                return true;
            if (b.seconds < a.seconds)
                return false;
            return (a.status & 0xf0) == 0x80 && (b.status & 0xf0) != 0x80;
        });
        m->length = std::max (sequence.length, sequence.endOfNotes());
        m->loop = loop && m->length > 0.05;
        m->channel = ch;
        if (from > 0.0 && from < m->length)
        {
            m->from = from;
            for (const auto& n : sequence.notes)
                if (n.start < from && n.start + n.length > from)
                    m->held[static_cast<size_t> (std::clamp (n.pitch, 0, 127))] = static_cast<std::uint8_t> (std::clamp (n.velocity, 1, 127));
        }
        length.store (m->length);
        position.store (m->from);
        stopRequested.store (false);
        publisher.publish (std::move (m)).reset();
        playing.store (true);
    }

    void SequencePlayer::playNotes (const std::vector<int>& notes, double secondsLong, double strum, int velocity, int channel)
    {
        studio::MidiSequence seq;
        auto sorted = notes;
        std::sort (sorted.begin(), sorted.end());
        for (size_t i = 0; i < sorted.size(); ++i)
        {
            const double at = strum * static_cast<double> (i);
            seq.notes.push_back ({ at, std::max (0.05, secondsLong - at), std::clamp (sorted[i], 0, 127), velocity });
        }
        seq.length = secondsLong;
        seq.normalise();
        play (seq, false, channel);
    }

    void SequencePlayer::stop()
    {
        stopRequested.store (true);
        playing.store (false);
    }

    void SequencePlayer::allOff (int sample) noexcept
    {
        for (int p = 0; p < 128; ++p)
            if (sounding[static_cast<size_t> (p)])
            {
                for (int ch = 0; ch < 16; ++ch)
                {
                    const std::uint8_t off[3] = { static_cast<std::uint8_t> (0x80 | ch), static_cast<std::uint8_t> (p), 0 };
                    buffer.addEvent (off, 3, sample);
                }
                sounding[static_cast<size_t> (p)] = false;
            }
    }

    void SequencePlayer::changeHeld (const Material& m) noexcept
    {
        for (size_t p = 0; p < 128; ++p)
        {
            const bool wanted = m.held[p] > 0;
            if (wanted == sounding[p])
                continue;
            const std::uint8_t bytes[3] = { static_cast<std::uint8_t> ((wanted ? 0x90 : 0x80) | m.channel), static_cast<std::uint8_t> (p), m.held[p] };
            buffer.addEvent (bytes, 3, 0);
            sounding[p] = wanted;
        }
    }

    void SequencePlayer::emitUntil (const Material& m, double endSeconds, int sampleBase, double blockStart, double rate) noexcept
    {
        while (nextEvent < m.events.size() && m.events[nextEvent].seconds < endSeconds)
        {
            const auto& e = m.events[nextEvent++];
            const int sample = sampleBase + std::max (0, static_cast<int> ((e.seconds - blockStart) * rate));
            const std::uint8_t bytes[3] = { e.status, e.data1, e.data2 };
            buffer.addEvent (bytes, 3, sample);
            sounding[static_cast<size_t> (e.data1 & 0x7f)] = (e.status & 0xf0) == 0x90;
        }
    }

    void SequencePlayer::process (float* left, float* right, int n) noexcept
    {
        juce::FloatVectorOperations::clear (left, n);
        juce::FloatVectorOperations::clear (right, n);
        const double rate = sampleRate.load();
        if (rate <= 0.0 || n <= 0)
            return;
        buffer.clear();
        {
            const RtPublisher<Material>::Reader reader (publisher);
            const Material* m = reader.get();
            if (m != current)
            {
                // Material nuevo: se corta lo anterior y se empieza por donde diga
                current = m;
                nextEvent = 0;
                seconds = 0.0;
                if (m == nullptr || m->from <= 0.0)
                    allOff (0);
                else
                {
                    changeHeld (*m);
                    seconds = m->from;
                    while (nextEvent < m->events.size() && m->events[nextEvent].seconds < seconds)
                        ++nextEvent;
                }
            }
            if (stopRequested.exchange (false) || ! playing.load() || m == nullptr)
            {
                allOff (0);
                playing.store (false);
            }
            else
            {
                int done = 0;
                while (done < n)
                {
                    const double remainingSeconds = (n - done) / rate;
                    const double end = seconds + remainingSeconds;
                    if (end < m->length)
                    {
                        emitUntil (*m, end, done, seconds, rate);
                        seconds = end;
                        break;
                    }
                    // Llega al final dentro de este bloque
                    emitUntil (*m, m->length + 1.0e-9, done, seconds, rate);
                    const int atEnd = std::clamp (done + static_cast<int> ((m->length - seconds) * rate), done, n - 1);
                    allOff (atEnd);
                    if (! m->loop)
                    {
                        playing.store (false);
                        seconds = m->length;
                        break;
                    }
                    done = atEnd;
                    seconds = 0.0;
                    nextEvent = 0;
                }
                position.store (seconds);
            }
        }
        float* channels[2] = { left, right };
        host.process (channels, 2, n, buffer);     // también las colas de las notas soltadas
    }
}
