#include "ai/BackgroundJobs.h"

#include <algorithm>
#include <exception>

namespace amt::ai
{
    const char* BackgroundJobs::key (State state) noexcept
    {
        switch (state)
        {
            case State::queued:    return "queued";
            case State::running:   return "running";
            case State::done:      return "done";
            case State::failed:    return "error";
            case State::cancelled: return "cancelled";
        }
        return "error";
    }

    BackgroundJobs::BackgroundJobs()
    {
        worker = std::thread ([this] { loop(); });
    }

    BackgroundJobs::~BackgroundJobs()
    {
        {
            const std::lock_guard<std::mutex> guard (lock);
            stopping = true;
            for (auto& job : jobs)
                job->cancelled.store (true);
        }
        changed.notify_all();
        if (worker.joinable())
            worker.join();
    }

    std::shared_ptr<BackgroundJobs::Job> BackgroundJobs::find (const juce::String& id) const
    {
        for (const auto& job : jobs)
            if (job->status.id == id)
                return job;
        return nullptr;
    }

    BackgroundJobs::Status BackgroundJobs::snapshot (const Job& job) const
    {
        auto s = job.status;
        if (s.state != State::queued && job.started != Clock::time_point {})
            s.seconds = std::chrono::duration<double> ((s.finished() ? job.ended : Clock::now()) - job.started).count();
        return s;
    }

    void BackgroundJobs::forgetOld()
    {
        auto finished = std::count_if (jobs.begin(), jobs.end(), [] (const auto& j) { return j->status.finished(); });
        for (auto it = jobs.begin(); it != jobs.end() && finished > maxFinished;)
            if ((*it)->status.finished())
            {
                it = jobs.erase (it);
                --finished;
            }
            else
                ++it;
    }

    juce::String BackgroundJobs::start (const juce::String& kind, juce::var request, juce::Array<juce::File> outputs, Work work)
    {
        auto job = std::make_shared<Job>();
        job->work = std::move (work);
        job->outputs = std::move (outputs);
        job->status.kind = kind;
        job->status.request = std::move (request);
        {
            const std::lock_guard<std::mutex> guard (lock);
            const auto waiting = std::count_if (jobs.begin(), jobs.end(), [] (const auto& j) { return j->status.state == State::queued; });
            if (stopping || waiting >= maxQueued)
                return {};
            // Con una parte al azar: el identificador de una sesión anterior no se confunde con uno de esta
            job->status.id = kind + "-" + juce::String (++counter) + "-"
                             + juce::String::toHexString (juce::Random::getSystemRandom().nextInt (0x10000)).paddedLeft ('0', 4);
            jobs.push_back (job);
        }
        changed.notify_all();
        return job->status.id;
    }

    std::optional<BackgroundJobs::Status> BackgroundJobs::status (const juce::String& id) const
    {
        const std::lock_guard<std::mutex> guard (lock);
        const auto job = find (id);
        return job != nullptr ? std::optional (snapshot (*job)) : std::nullopt;
    }

    std::vector<BackgroundJobs::Status> BackgroundJobs::list() const
    {
        const std::lock_guard<std::mutex> guard (lock);
        std::vector<Status> out;
        for (const auto& job : jobs)
            out.push_back (snapshot (*job));
        return out;
    }

    bool BackgroundJobs::cancel (const juce::String& id)
    {
        {
            const std::lock_guard<std::mutex> guard (lock);
            const auto job = find (id);
            if (job == nullptr || job->status.finished())
                return false;
            job->cancelled.store (true);
            if (job->status.state == State::queued)
            {
                job->status.state = State::cancelled;
                job->work = nullptr;
            }
        }
        changed.notify_all();
        return true;
    }

    std::optional<BackgroundJobs::Status> BackgroundJobs::wait (const juce::String& id, double seconds, const Progress& keepWaiting)
    {
        const auto deadline = Clock::now() + std::chrono::duration_cast<Clock::duration> (std::chrono::duration<double> (std::max (0.0, seconds)));
        for (;;)
        {
            Status now;
            {
                std::unique_lock<std::mutex> guard (lock);
                const auto job = find (id);
                if (job == nullptr)
                    return std::nullopt;
                now = snapshot (*job);
                if (now.finished() || (seconds >= 0.0 && Clock::now() >= deadline))
                    return now;
                auto until = Clock::now() + std::chrono::milliseconds (100);
                changed.wait_until (guard, seconds >= 0.0 ? std::min (until, deadline) : until);
            }
            if (keepWaiting && ! keepWaiting (now.progress))
                return now;
        }
    }

    juce::File BackgroundJobs::freeFile (const juce::File& wanted) const
    {
        const std::lock_guard<std::mutex> guard (lock);
        const auto taken = [this] (const juce::File& f)
        {
            return f.exists() || std::any_of (jobs.begin(), jobs.end(), [&f] (const auto& j)
                                              { return ! j->status.finished() && j->outputs.contains (f); });
        };
        auto file = wanted;
        for (int n = 2; taken (file); ++n)
            file = wanted.getSiblingFile (wanted.getFileNameWithoutExtension() + " (" + juce::String (n) + ")" + wanted.getFileExtension());
        return file;
    }

    void BackgroundJobs::loop()
    {
        for (;;)
        {
            std::shared_ptr<Job> job;
            {
                std::unique_lock<std::mutex> guard (lock);
                const auto next = [this]
                {
                    return std::find_if (jobs.begin(), jobs.end(), [] (const auto& j) { return j->status.state == State::queued; });
                };
                changed.wait (guard, [&] { return stopping || next() != jobs.end(); });
                if (stopping)
                    return;
                job = *next();
                job->status.state = State::running;
                job->started = Clock::now();
            }
            changed.notify_all();

            Reporter reporter;
            reporter.stage = [this, &job] (const juce::String& stage)
            {
                const std::lock_guard<std::mutex> guard (lock);
                job->status.stage = stage;
            };
            reporter.progress = [this, &job] (double p)
            {
                const std::lock_guard<std::mutex> guard (lock);
                job->status.progress = std::max (job->status.progress, juce::jlimit (0.0, 1.0, p));
                return ! job->cancelled.load();
            };
            ToolOutcome outcome;
            try
            {
                outcome = job->work (reporter);
            }
            catch (const std::exception& e)
            {
                outcome.isError = true;
                outcome.text = juce::String::fromUTF8 (e.what());
            }
            {
                const std::lock_guard<std::mutex> guard (lock);
                job->ended = Clock::now();
                job->work = nullptr;               // suelta lo que tuviera cogido (el proyecto, los instrumentos)
                job->status.stage = {};
                if (! outcome.isError)
                {
                    // Terminado justo antes de que llegara la cancelación: el archivo está, y se dice
                    job->status.state = State::done;
                    job->status.progress = 1.0;
                    job->status.result = outcome.data;
                }
                else if (job->cancelled.load())
                    job->status.state = State::cancelled;
                else
                {
                    job->status.state = State::failed;
                    job->status.error = outcome.text;
                }
                forgetOld();
            }
            changed.notify_all();
        }
    }
}
