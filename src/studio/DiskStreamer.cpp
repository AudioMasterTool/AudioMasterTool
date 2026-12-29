#include "studio/DiskStreamer.h"

#include <algorithm>
#include <utility>

namespace amt::studio
{
    using Clock = std::chrono::steady_clock;

    DiskStreamer::~DiskStreamer()
    {
        {
            const std::lock_guard guard (lock);
            quit = true;
        }
        wake.notify_all();
        if (thread.joinable())
            thread.join();
    }

    void DiskStreamer::setSpans (std::vector<Span> next, double sampleRate)
    {
        std::vector<Span> old;
        {
            const std::lock_guard guard (lock);
            if (next.empty() && spans.empty())
                return;
            old = std::exchange (spans, std::move (next));
            rate = sampleRate > 0.0 ? sampleRate : 48000.0;
            changed = newSpans = true;
            idle.store (false);
            // Los que ya no suenan, cerrados: así se puede borrar o mover el archivo
            const auto streamsOf = [] (const std::vector<Span>& list)
            {
                std::vector<ClipStream*> streams;
                for (const auto& s : list)
                    streams.push_back (s.stream.get());
                std::sort (streams.begin(), streams.end());
                streams.erase (std::unique (streams.begin(), streams.end()), streams.end());
                return streams;
            };
            const auto now = streamsOf (spans);
            for (auto* stream : streamsOf (old))
                if (! std::binary_search (now.begin(), now.end(), stream))
                    stream->setActive (false);
            for (auto* stream : now)
                stream->setActive (true);
            if (! thread.joinable())
                thread = std::thread ([this] { run(); });
        }
        wake.notify_all();
    }

    void DiskStreamer::want (std::vector<Wanted>& list, const std::vector<Span>& from, std::int64_t begin, std::int64_t end, std::int64_t distance) const
    {
        for (const auto& s : from)
        {
            const auto a = std::max (begin, s.start), b = std::min (end, s.start + s.length);
            if (a >= b)
                continue;
            const auto first = (s.offset + a - s.start) / ClipStream::blockFrames;
            const auto last = std::min ((s.offset + b - 1 - s.start) / ClipStream::blockFrames, s.stream->numBlocks() - 1);
            for (auto k = first; k <= last; ++k)
            {
                const auto at = s.start + std::max<std::int64_t> (0, k * ClipStream::blockFrames - s.offset);     // cuándo empieza a sonar
                list.push_back ({ distance + std::max<std::int64_t> (0, at - begin), s.stream.get(), k });
            }
        }
    }

    bool DiskStreamer::prepare (std::int64_t position, int timeoutMs)
    {
        std::unique_lock guard (lock);
        if (spans.empty())
            return true;
        std::vector<Wanted> needed;
        want (needed, spans, position, position + static_cast<std::int64_t> (startSeconds * rate), 0);
        // Los trozos siguen vivos: 'keep' los sujeta aunque cambie la canción mientras se espera
        const auto keep = spans;
        const auto ready = [&needed] { return std::all_of (needed.begin(), needed.end(), [] (const Wanted& w) { return w.stream->isLoaded (w.block); }); };
        focus = position;
        focusUntil = Clock::now() + std::chrono::seconds (3);
        changed = true;
        if (ready())
            return true;
        wake.notify_all();
        return progress.wait_for (guard, std::chrono::milliseconds (timeoutMs), ready);
    }

    void DiskStreamer::freeRetired()
    {
        const auto now = cycle.load (std::memory_order_seq_cst);
        std::erase_if (retired, [now] (const Retired& r) { return r.cycle % 2 == 0 || r.cycle != now; });
    }

    void DiskStreamer::run()
    {
        juce::Thread::setCurrentThreadName ("Tomas desde el disco");
        std::vector<Wanted> list;
        constexpr auto grace = std::chrono::seconds (3);
        for (;;)
        {
            std::vector<Span> current;
            std::int64_t jump = -1;
            double sr = 48000.0;
            bool fresh = false;
            {
                std::unique_lock guard (lock);
                // Sin nada que leer ni que soltar, se duerme hasta que haya algo
                if (spans.empty() && known.empty() && retired.empty())
                {
                    idle.store (true);
                    wake.wait (guard, [this] { return quit || changed; });
                }
                else
                {
                    wake.wait_for (guard, std::chrono::milliseconds (50), [this] { return quit || changed; });
                }
                if (quit)
                    break;
                changed = false;
                fresh = std::exchange (newSpans, false);
                current = spans;
                sr = rate;
                if (Clock::now() < focusUntil)
                    jump = focus;
            }

            // Qué hace falta. Un poco por detrás también: lo que se apaga al saltar, y la compensación de los pedales
            const auto here = place != nullptr ? place() : Place {};
            const auto ahead = static_cast<std::int64_t> (aheadSeconds * sr), behind = static_cast<std::int64_t> (0.25 * sr);
            list.clear();
            const bool wraps = here.looping && here.position < here.loopEnd;
            want (list, current, here.position - behind, here.position, 0);
            want (list, current, here.position, wraps ? std::min (here.position + ahead, here.loopEnd + behind) : here.position + ahead, 0);
            if (wraps)
                want (list, current, here.loopStart, std::min (here.loopStart + ahead, here.loopEnd), here.loopEnd - here.position);
            if (jump >= 0)
                want (list, current, jump, jump + ahead, 0);
            std::sort (list.begin(), list.end(), [] (const Wanted& a, const Wanted& b) { return a.distance < b.distance; });

            const auto now = Clock::now();
            if (fresh)
            {
                std::vector<ClipStream*> already;
                for (const auto& k : known)
                    already.push_back (k.lock().get());
                for (const auto& s : current)
                    if (std::find (already.begin(), already.end(), s.stream.get()) == already.end())
                    {
                        known.push_back (s.stream);
                        already.push_back (s.stream.get());
                    }
            }
            for (const auto& w : list)
                w.stream->lastWanted (w.block) = now;

            // Lo más urgente primero, y de pocos en pocos: mientras se lee, la canción avanza o se salta a otro sitio
            int read = 0;
            for (const auto& w : list)
            {
                if (w.stream->isLoaded (w.block))
                    continue;
                w.stream->load (w.block);
                { const std::lock_guard guard (lock); }        // que quien espera no se pierda el aviso
                progress.notify_all();
                if (++read >= 8)
                    break;
            }
            if (read >= 8)
            {
                const std::lock_guard guard (lock);
                changed = true;                                // queda más: se sigue sin esperar
            }

            // Lo que lleva un rato sin hacer falta se suelta. Se libera cuando el hilo de audio ya no puede tenerlo
            std::int64_t total = 0;
            std::erase_if (known, [&] (const std::weak_ptr<ClipStream>& weak)
            {
                const auto stream = weak.lock();
                if (stream == nullptr)
                    return true;
                const auto present = stream->loadedBlocks();
                for (const auto block : present)
                    if (now - stream->lastWanted (block) < grace)
                        total += static_cast<std::int64_t> (stream->numChannels()) * ClipStream::blockFrames * static_cast<std::int64_t> (sizeof (float));
                    else if (auto data = stream->unload (block))
                        retired.push_back ({ std::move (data), cycle.load (std::memory_order_seq_cst) });
                return stream->loadedBlocks().empty()
                       && std::none_of (current.begin(), current.end(), [&stream] (const Span& s) { return s.stream == stream; });
            });
            bytes.store (total);
            freeRetired();
        }
    }
}
