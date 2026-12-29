#include "dsp/fx/ImpulseEffect.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <numbers>
#include <thread>
#include <vector>

namespace amt::dsp::fx
{
    namespace
    {
        /**
            Un solo hilo para todos los pedales: mira cada poco si alguno ha cambiado y lo recalcula.
            Se crea con el primer pedal y se cierra con el último.
        */
        class Worker
        {
        public:
            struct Entry
            {
                std::mutex lock;                // cogido mientras se usa 'owner'
                ImpulseEffect* owner = nullptr;
            };

            static std::shared_ptr<Worker> get()
            {
                static std::mutex creation;
                static std::weak_ptr<Worker> shared;
                const std::lock_guard<std::mutex> guard (creation);
                auto worker = shared.lock();
                if (worker == nullptr)
                {
                    worker = std::make_shared<Worker>();
                    shared = worker;
                }
                return worker;
            }

            Worker() : thread ([this] { run(); }) {}
            ~Worker()
            {
                {
                    const std::lock_guard<std::mutex> guard (lock);
                    stopping = true;
                }
                wake.notify_all();
                thread.join();
            }

            std::shared_ptr<Entry> add (ImpulseEffect* owner)
            {
                auto entry = std::make_shared<Entry>();
                entry->owner = owner;
                const std::lock_guard<std::mutex> guard (lock);
                entries.push_back (entry);
                return entry;
            }

        private:
            void run()
            {
                std::unique_lock<std::mutex> guard (lock);
                while (! stopping)
                {
                    // Como mucho unas diez veces por segundo: girando un mando no merece la pena más
                    wake.wait_for (guard, std::chrono::milliseconds (90), [this] { return stopping; });
                    if (stopping)
                        return;
                    std::vector<std::shared_ptr<Entry>> list;
                    for (auto it = entries.begin(); it != entries.end();)
                    {
                        if (auto entry = it->lock())
                        {
                            list.push_back (std::move (entry));
                            ++it;
                        }
                        else
                            it = entries.erase (it);
                    }
                    guard.unlock();
                    for (const auto& entry : list)
                    {
                        const std::lock_guard<std::mutex> use (entry->lock);
                        if (entry->owner != nullptr)
                            entry->owner->refresh();
                    }
                    list.clear();
                    guard.lock();
                }
            }

            std::mutex lock;
            std::condition_variable wake;
            std::vector<std::weak_ptr<Entry>> entries;
            bool stopping = false;
            std::thread thread;
        };

        /** Lo que guarda cada pedal: el hilo, vivo mientras exista, y su sitio en él. */
        struct Registration
        {
            explicit Registration (ImpulseEffect* owner) : worker (Worker::get()), entry (worker->add (owner)) {}
            ~Registration()
            {
                const std::lock_guard<std::mutex> guard (entry->lock);      // espera si lo está usando
                entry->owner = nullptr;
            }
            std::shared_ptr<Worker> worker;
            std::shared_ptr<Worker::Entry> entry;
        };
    }

    ImpulseEffect::ImpulseEffect (EffectType type) : Effect (descriptorFor (type)), reverb (type == EffectType::convolution)
    {
        sizeParam = paramIndex ("size");
        lengthParam = paramIndex ("length");
        predelayParam = paramIndex ("predelay");
        lowCutParam = paramIndex ("lowCut");
        highCutParam = paramIndex ("highCut");
        widthParam = paramIndex ("width");
        mixParam = paramIndex ("mix");
        wetOnlyParam = paramIndex ("wetOnly");
        levelParam = paramIndex ("level");
        registration = std::make_shared<Registration> (this);
    }

    ImpulseEffect::~ImpulseEffect()
    {
        registration.reset();
    }

    ImpulseEffect::Key ImpulseEffect::wantedKey() const noexcept
    {
        Key k;
        k.choice = static_cast<int> (getParam (choiceParam));
        k.size = sizeParam >= 0 ? getParam (sizeParam) : 1.0f;
        k.length = lengthParam >= 0 ? getParam (lengthParam) : 1.0f;
        k.sampleRate = sampleRate.load();
        k.user = userVersion.load();
        return k;
    }

    void ImpulseEffect::setUserImpulse (std::shared_ptr<const Impulse> impulse)
    {
        const std::lock_guard<std::mutex> guard (building);
        user = std::move (impulse);
        userVersion.fetch_add (1);
    }

    bool ImpulseEffect::hasUserImpulse() const
    {
        const std::lock_guard<std::mutex> guard (building);
        return user != nullptr && user->isValid();
    }

    void ImpulseEffect::prepare (double sr, int)
    {
        const std::lock_guard<std::mutex> guard (building);
        sampleRate.store (sr);
        for (auto& d : predelay)
            d.setMaxDelay (static_cast<int> (0.26 * sr));
        fadeLength = std::max (1, static_cast<int> (0.05 * sr));
        built = {};                         // un estado nuevo, aunque la respuesta sea la misma
        current.reset();
        build();
        reset();
    }

    void ImpulseEffect::settle() { refresh(); }

    void ImpulseEffect::refresh()
    {
        const std::lock_guard<std::mutex> guard (building);
        if (sampleRate.load() > 0.0 && ! (wantedKey() == built))
            build();
    }

    void ImpulseEffect::build()
    {
        const auto key = wantedKey();
        auto next = std::make_shared<Engine>();
        bool usable = false;
        ImpulseShape shape;
        shape.size = static_cast<double> (key.size);
        shape.length = static_cast<double> (key.length);
        shape.maxSeconds = reverb ? maxImpulseSeconds : 0.5;

        Impulse ready;
        if (key.choice == userChoice())
        {
            if (user != nullptr)
                ready = shapeImpulse (*user, key.sampleRate, shape);
        }
        else
        {
            if (sourceChoice != key.choice || std::abs (source.sampleRate - key.sampleRate) > 0.0)
            {
                source = reverb ? makeSpace (key.choice, key.sampleRate) : makeCabinet (key.choice, key.sampleRate);
                sourceChoice = key.choice;
            }
            ready = shapeImpulse (source, key.sampleRate, shape);
        }
        if (ready.isValid())
        {
            const auto left = std::make_shared<const ConvolutionKernel> (ready.channels.front());
            const auto right = ready.channels.size() > 1 ? std::make_shared<const ConvolutionKernel> (ready.channels[1]) : left;
            next->left = std::make_unique<Convolver> (left);
            next->right = std::make_unique<Convolver> (right);
            usable = true;
        }

        auto stage = std::make_unique<Stage>();
        stage->before = current;
        stage->now = usable ? next : nullptr;
        stage->number = ++stageNumber;
        current = stage->now;
        built = key;
        published.publish (std::move (stage));      // el anterior se destruye aquí, fuera del audio
    }

    void ImpulseEffect::reset() noexcept
    {
        const RtPublisher<Stage>::Reader reader (published);
        if (reader)
        {
            if (reader->now != nullptr)
            {
                reader->now->left->reset();
                reader->now->right->reset();
            }
            playing = reader->number;       // desde cero no hay nada que fundir
        }
        fadeLeft = 0;
        for (auto& d : predelay)
            d.reset();
        for (auto& s : lowState)  s.reset();
        for (auto& s : highState) s.reset();
        dryGain = -1.0f;
    }

    void ImpulseEffect::runEngine (Engine* engine, const float* inL, const float* inR, float* outL, float* outR, int n, bool mono) noexcept
    {
        if (engine == nullptr)
        {
            std::fill (outL, outL + n, 0.0f);
            std::fill (outR, outR + n, 0.0f);
            return;
        }
        engine->left->process (inL, outL, n);
        if (! mono)
            engine->right->process (inR, outR, n);
    }

    void ImpulseEffect::process (float* l, float* r, int numSamples) noexcept
    {
        const RtPublisher<Stage>::Reader stage (published);
        if (! stage)
            return;
        if (stage->number != playing)
        {
            playing = stage->number;
            fadeLeft = fadeLength;
        }
        const double sr = sampleRate.load (std::memory_order_relaxed);
        const bool mono = l == r;
        const int channels = mono ? 1 : 2;

        // Niveles a los que hay que llegar. Sin respuesta (falta el archivo), la señal pasa tal cual
        const float mix = param (mixParam);
        const float level = levelParam >= 0 ? std::pow (10.0f, param (levelParam) / 20.0f) : 1.0f;
        float dryTo = 1.0f, wetTo = 0.0f;
        if (stage->now != nullptr)
        {
            if (reverb)
            {
                const float angle = mix * 0.5f * std::numbers::pi_v<float>;     // no se parecen: suma de potencias
                dryTo = std::cos (angle);
                wetTo = std::sin (angle);
                if (param (wetOnlyParam) >= 0.5f)
                {
                    dryTo = 0.0f;
                    wetTo = mix;
                }
            }
            else
            {
                dryTo = (1.0f - mix) * level;
                wetTo = mix * level;
            }
        }
        if (dryGain < 0.0f)
        {
            dryGain = dryTo;
            wetGain = wetTo;
        }
        const float dryStep = (dryTo - dryGain) / static_cast<float> (std::max (1, numSamples));
        const float wetStep = (wetTo - wetGain) / static_cast<float> (std::max (1, numSamples));

        const bool cutLows = param (lowCutParam) > 20.5f, cutHighs = param (highCutParam) < 19500.0f;
        const auto low = cutLows ? designMatched (EqShape::highPass, sr, static_cast<double> (param (lowCutParam)), 0.7071, 0.0) : BiquadCoeffs {};
        const auto high = cutHighs ? designMatched (EqShape::lowPass, sr, static_cast<double> (param (highCutParam)), 0.7071, 0.0) : BiquadCoeffs {};
        const float delay = predelayParam >= 0 ? std::round (param (predelayParam) * 0.001f * static_cast<float> (sr)) : 0.0f;
        const float width = widthParam >= 0 ? param (widthParam) : 1.0f;

        for (int offset = 0; offset < numSamples; offset += chunk)
        {
            const int n = std::min (chunk, numSamples - offset);
            float* data[2] = { l + offset, r + offset };
            for (int c = 0; c < channels; ++c)
            {
                const auto ci = static_cast<std::size_t> (c);
                auto& line = predelay[ci];
                for (int i = 0; i < n; ++i)
                {
                    float x = data[c][i];
                    if (predelayParam >= 0)
                    {
                        const float now = x;
                        if (delay >= 1.0f)
                            x = line.read (delay);
                        line.push (now);
                    }
                    if (cutLows)  x = lowState[ci].process (low, x);
                    if (cutHighs) x = highState[ci].process (high, x);
                    in[ci][static_cast<std::size_t> (i)] = x;
                }
            }
            if (fadeLeft > 0)
            {
                // Lo que sonaba se apaga; a la nueva le entra el sonido poco a poco (fundir solo su salida dejaría
                // pasar un golpe con cada reflexión)
                runEngine (stage->before.get(), in[0].data(), in[1].data(), old[0].data(), old[1].data(), n, mono);
                for (int c = 0; c < channels; ++c)
                    for (int i = 0; i < n; ++i)
                        in[static_cast<std::size_t> (c)][static_cast<std::size_t> (i)] *= 1.0f - static_cast<float> (std::max (0, fadeLeft - i)) / static_cast<float> (fadeLength);
                runEngine (stage->now.get(), in[0].data(), in[1].data(), wet[0].data(), wet[1].data(), n, mono);
                for (int i = 0; i < n; ++i)
                {
                    const float a = static_cast<float> (std::max (0, fadeLeft - i)) / static_cast<float> (fadeLength);
                    for (int c = 0; c < channels; ++c)
                    {
                        wet[static_cast<std::size_t> (c)][static_cast<std::size_t> (i)] += old[static_cast<std::size_t> (c)][static_cast<std::size_t> (i)] * a;
                    }
                }
                fadeLeft = std::max (0, fadeLeft - n);
            }
            else
            {
                runEngine (stage->now.get(), in[0].data(), in[1].data(), wet[0].data(), wet[1].data(), n, mono);
            }
            for (int i = 0; i < n; ++i)
            {
                const auto k = static_cast<std::size_t> (i);
                dryGain += dryStep;
                wetGain += wetStep;
                if (mono)
                {
                    data[0][i] = data[0][i] * dryGain + wet[0][k] * wetGain;
                    continue;
                }
                const float mid = 0.5f * (wet[0][k] + wet[1][k]), side = 0.5f * (wet[0][k] - wet[1][k]) * width;
                data[0][i] = data[0][i] * dryGain + (mid + side) * wetGain;
                data[1][i] = data[1][i] * dryGain + (mid - side) * wetGain;
            }
        }
        dryGain = dryTo;
        wetGain = wetTo;
    }
}
