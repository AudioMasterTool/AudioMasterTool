#include "score/ScorePlayer.h"
#include "i18n/I18n.h"

#include <algorithm>
#include <cmath>
#include <thread>

namespace amt::score
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }
        constexpr double notHeld = -1.0e9;
        constexpr double clickSeconds = 0.03;
    }

    ScorePlayer::ScorePlayer()
    {
        for (int p = 0; p < maxParts; ++p)
        {
            hosts[static_cast<size_t> (p)] = std::make_unique<instruments::InstrumentHost>();
            hosts[static_cast<size_t> (p)]->setInstrument (instruments::createBuiltinInstrument());
            usingBuiltin[static_cast<size_t> (p)] = true;
            builtinIsDrums[static_cast<size_t> (p)] = false;
            midi[static_cast<size_t> (p)].ensureSize (4096);
        }
        heldSince.fill (notHeld);
        snapshot.publish (std::make_unique<Snapshot>());
    }

    ScorePlayer::~ScorePlayer() = default;

    void ScorePlayer::prepare (double sr, int maxBlockSize)
    {
        sampleRate.store (sr > 0.0 ? sr : 44100.0);
        for (auto& h : hosts)
            h->prepare (sampleRate.load(), std::min (maxBlockSize, maxChunk));
        numPendingOffs = 0;
        deviceRunning.store (true);
    }

    void ScorePlayer::deviceStopped()
    {
        deviceRunning.store (false);
        playing.store (false);
        recording.store (false);
    }

    void ScorePlayer::setScore (const Score& score)
    {
        auto snap = std::make_unique<Snapshot>();
        snap->map = tempoMap (score);
        snap->numParts = std::min<int> (maxParts, static_cast<int> (score.parts.size()));

        bool anySolo = false;
        for (const auto& p : score.parts)
            anySolo = anySolo || p.solo;
        for (int p = 0; p < snap->numParts; ++p)
        {
            const auto& part = score.parts[static_cast<size_t> (p)];
            const bool audible = ! part.mute && (! anySolo || part.solo);
            const float vol = audible ? part.volume : 0.0f;
            // Ley de panorama de potencia constante
            const float angle = (part.pan + 1.0f) * juce::MathConstants<float>::pi * 0.25f;
            snap->gainL[static_cast<size_t> (p)] = vol * std::cos (angle) * juce::MathConstants<float>::sqrt2;
            snap->gainR[static_cast<size_t> (p)] = vol * std::sin (angle) * juce::MathConstants<float>::sqrt2;
            const bool drums = part.kind == StaffKind::percussion;
            snap->percussion[static_cast<size_t> (p)] = drums;

            // El sonido incluido depende del tipo de parte
            if (usingBuiltin[static_cast<size_t> (p)] && builtinIsDrums[static_cast<size_t> (p)] != drums)
            {
                auto old = hosts[static_cast<size_t> (p)]->setInstrument (drums ? instruments::createBuiltinDrumKit()
                                                                                 : instruments::createBuiltinInstrument());
                builtinIsDrums[static_cast<size_t> (p)] = drums;
                old.reset();
            }
            else if (! usingBuiltin[static_cast<size_t> (p)])
            {
                builtinIsDrums[static_cast<size_t> (p)] = drums;
            }
        }

        for (const auto& n : playNotes (score))
        {
            if (n.part >= snap->numParts)
                continue;
            const double on = snap->map.secondsAt (n.start);
            const double off = snap->map.secondsAt (n.start + n.length);
            snap->events.push_back ({ on, n.part, n.midi, n.velocity, true });
            snap->events.push_back ({ std::max (on + 0.001, off - 0.001), n.part, n.midi, 0, false });
        }
        std::stable_sort (snap->events.begin(), snap->events.end(), [] (const Ev& a, const Ev& b)
        {
            if (a.seconds < b.seconds) return true;
            if (b.seconds < a.seconds) return false;
            return ! a.on && b.on;
        });
        snap->totalSeconds = snap->map.secondsAt (score.totalTicks());

        // Pulsos para el clic: un compás virtual antes del primero (cuenta previa) y 64 tras el último
        const auto beatTicks = [&score] (int m)
        {
            const auto& info = score.measures[static_cast<size_t> (std::clamp (m, 0, score.numMeasures() - 1))];
            const bool compound = info.beatType == 8 && info.beats % 3 == 0 && info.beats > 3;
            return std::make_pair (compound ? 720 : ticksPerWhole / info.beatType,
                                   compound ? info.beats / 3 : info.beats);
        };
        if (score.numMeasures() > 0)
        {
            const auto [firstBeat, firstCount] = beatTicks (0);
            const double firstBpm = score.tempo;
            const double beatSec = static_cast<double> (firstBeat) / ticksPerQuarter * 60.0 / firstBpm;
            snap->firstMeasureSeconds = beatSec * firstCount;
            for (int b = 0; b < firstCount; ++b)
            {
                snap->beatSeconds.push_back (-snap->firstMeasureSeconds + beatSec * b);
                snap->downbeat.push_back (b == 0);
            }
            int tick = 0;
            for (int m = 0; m < score.numMeasures() + 64; ++m)
            {
                const auto [bt, count] = beatTicks (m);
                for (int b = 0; b < count; ++b)
                {
                    snap->beatSeconds.push_back (snap->map.secondsAt (tick + b * bt));
                    snap->downbeat.push_back (b == 0);
                }
                tick += m < score.numMeasures() ? score.measureLength (m) : score.measureLength (score.numMeasures() - 1);
            }
        }
        snapshot.publish (std::move (snap));
    }

    std::unique_ptr<instruments::Instrument> ScorePlayer::setPartInstrument (int part, std::unique_ptr<instruments::Instrument> instrument)
    {
        if (part < 0 || part >= maxParts)
            return instrument;
        auto& host = *hosts[static_cast<size_t> (part)];
        if (instrument == nullptr)
        {
            if (usingBuiltin[static_cast<size_t> (part)])
                return nullptr;
            usingBuiltin[static_cast<size_t> (part)] = true;
            return host.setInstrument (builtinIsDrums[static_cast<size_t> (part)] ? instruments::createBuiltinDrumKit()
                                                                                  : instruments::createBuiltinInstrument());
        }
        auto old = host.setInstrument (std::move (instrument));
        const bool wasBuiltin = usingBuiltin[static_cast<size_t> (part)];
        usingBuiltin[static_cast<size_t> (part)] = false;
        if (wasBuiltin)
            old.reset();   // el incluido se vuelve a crear cuando haga falta
        return old;
    }

    instruments::Instrument* ScorePlayer::getPartInstrument (int part) const noexcept
    {
        if (part < 0 || part >= maxParts || usingBuiltin[static_cast<size_t> (part)])
            return nullptr;
        return hosts[static_cast<size_t> (part)]->getInstrument();
    }

    std::vector<std::unique_ptr<instruments::Instrument>> ScorePlayer::remapParts (const std::vector<int>& newToOld)
    {
        stop();
        std::array<std::unique_ptr<instruments::Instrument>, maxParts> taken;
        std::array<bool, maxParts> wasBuiltin = usingBuiltin;
        std::array<bool, maxParts> wasDrums = builtinIsDrums;
        for (int p = 0; p < maxParts; ++p)
            taken[static_cast<size_t> (p)] = hosts[static_cast<size_t> (p)]->setInstrument (nullptr);

        for (int p = 0; p < maxParts; ++p)
        {
            const int from = p < static_cast<int> (newToOld.size()) ? newToOld[static_cast<size_t> (p)] : -1;
            std::unique_ptr<instruments::Instrument> inst;
            bool builtin = true, drums = false;
            if (from >= 0 && from < maxParts && taken[static_cast<size_t> (from)] != nullptr)
            {
                inst = std::move (taken[static_cast<size_t> (from)]);
                builtin = wasBuiltin[static_cast<size_t> (from)];
                drums = wasDrums[static_cast<size_t> (from)];
            }
            else
            {
                inst = instruments::createBuiltinInstrument();
            }
            hosts[static_cast<size_t> (p)]->setInstrument (std::move (inst));
            usingBuiltin[static_cast<size_t> (p)] = builtin;
            builtinIsDrums[static_cast<size_t> (p)] = drums;
        }
        std::vector<std::unique_ptr<instruments::Instrument>> leftovers;
        for (auto& t : taken)
            if (t != nullptr)
                leftovers.push_back (std::move (t));
        return leftovers;
    }

    void ScorePlayer::play (int fromTick, bool loop, int loopStartTick, int loopEndTick)
    {
        // Hilo de interfaz: se usa el objeto publicado directamente. Un Reader aquí pisaría la marca
        // de «en uso» del hilo de audio (el publicador admite un solo lector) y un setScore justo
        // después podría destruir la partitura que el audio aún está leyendo.
        const Snapshot* snap = snapshot.get();
        const double from = snap ? snap->map.secondsAt (std::max (0, fromTick)) : 0.0;
        if (snap && loop && loopEndTick > loopStartTick)
        {
            loopStartSeconds.store (snap->map.secondsAt (loopStartTick));
            loopEndSeconds.store (snap->map.secondsAt (loopEndTick));
            loopEnabled.store (true);
        }
        else
        {
            loopEnabled.store (false);
        }
        silentBefore.store (-1.0e9);
        recording.store (false);
        startSeconds.store (from);
        startRequested.store (true);
        playing.store (true);
    }

    void ScorePlayer::record (int fromTick, int part)
    {
        const Snapshot* snap = snapshot.get();     // hilo de interfaz (ver play)
        if (! snap)
            return;
        fromTick = std::max (0, fromTick);
        const double from = snap->map.secondsAt (fromTick);
        // Cuenta previa: un compás (el del primero si se empieza al principio)
        double countIn = snap->firstMeasureSeconds;
        if (fromTick > 0)
        {
            // Duración del compás anterior al punto de grabación
            int prevStart = 0;
            for (size_t i = 0; i + 1 < snap->beatSeconds.size(); ++i)
                if (snap->downbeat[i] && snap->beatSeconds[i] < from - 1e-6)
                    prevStart = static_cast<int> (i);
            countIn = std::max (0.2, from - snap->beatSeconds[static_cast<size_t> (prevStart)]);
        }
        recordRead.store (recordWrite.load());
        recordPart.store (part);
        recordStart.store (fromTick);
        loopEnabled.store (false);
        silentBefore.store (from);
        startSeconds.store (from - countIn);
        startRequested.store (true);
        recording.store (true);
        playing.store (true);
    }

    void ScorePlayer::stop()
    {
        if (playing.load())
            stopRequested.store (true);
        // Si el audio no corre, nadie atenderá la petición: se para aquí
        if (! deviceRunning.load())
        {
            playing.store (false);
            recording.store (false);
        }
    }

    void ScorePlayer::preview (int part, int midiNote, int velocity)
    {
        const int w = previewWrite.load (std::memory_order_relaxed);
        const int next = (w + 1) % static_cast<int> (previews.size());
        if (next == previewRead.load (std::memory_order_acquire))
            return;   // cola llena: se descarta
        previews[static_cast<size_t> (w)] = { std::clamp (part, 0, maxParts - 1), std::clamp (midiNote, 0, 127), std::clamp (velocity, 1, 127) };
        previewWrite.store (next, std::memory_order_release);
    }

    std::vector<ScorePlayer::RecordedNote> ScorePlayer::takeRecordedNotes()
    {
        std::vector<RecordedNote> out;
        int r = recordRead.load (std::memory_order_relaxed);
        const int w = recordWrite.load (std::memory_order_acquire);
        while (r != w)
        {
            out.push_back (recorded[static_cast<size_t> (r)]);
            r = (r + 1) % static_cast<int> (recorded.size());
        }
        recordRead.store (r, std::memory_order_release);
        return out;
    }

    void ScorePlayer::allNotesOff() noexcept
    {
        for (auto& h : hosts)
            h->panic();
        numPendingOffs = 0;
    }

    // ------------------------------------------------------------------------------------
    void ScorePlayer::process (float* left, float* right, int n, const juce::MidiBuffer& live) noexcept
    {
        processing.store (true, std::memory_order_seq_cst);
        juce::FloatVectorOperations::clear (left, n);
        juce::FloatVectorOperations::clear (right, n);
        if (suspended.load (std::memory_order_seq_cst) || n <= 0 || n > maxChunk)
        {
            processing.store (false, std::memory_order_seq_cst);
            return;
        }

        const RtPublisher<Snapshot>::Reader snap (snapshot);
        if (! snap)
        {
            processing.store (false, std::memory_order_seq_cst);
            return;
        }
        const double sr = sampleRate.load();
        for (int p = 0; p < maxParts; ++p)
            midi[static_cast<size_t> (p)].clear();

        if (stopRequested.exchange (false))
        {
            // Notas que siguen pulsadas al parar la grabación
            if (recording.load())
            {
                for (int note = 0; note < 128; ++note)
                {
                    if (heldSince[static_cast<size_t> (note)] <= notHeld + 1.0)
                        continue;
                    const int w = recordWrite.load (std::memory_order_relaxed);
                    const int next = (w + 1) % static_cast<int> (recorded.size());
                    if (next != recordRead.load (std::memory_order_acquire))
                    {
                        const double s = heldSince[static_cast<size_t> (note)];
                        recorded[static_cast<size_t> (w)] = { std::max (0.0, s), std::max (0.01, position - s), note, heldVelocity[static_cast<size_t> (note)] };
                        recordWrite.store (next, std::memory_order_release);
                    }
                    heldSince[static_cast<size_t> (note)] = notHeld;
                }
            }
            playing.store (false);
            recording.store (false);
            allNotesOff();
        }

        if (startRequested.exchange (false))
        {
            allNotesOff();
            position = startSeconds.load();
            nextEvent = static_cast<std::size_t> (std::lower_bound (snap->events.begin(), snap->events.end(), position,
                                                                    [] (const Ev& e, double t) { return e.seconds < t; }) - snap->events.begin());
            nextBeat = static_cast<std::size_t> (std::lower_bound (snap->beatSeconds.begin(), snap->beatSeconds.end(), position - 1e-9)
                                                 - snap->beatSeconds.begin());
            heldSince.fill (notHeld);
            clickRemaining = 0;
        }

        // Notas de prueba
        {
            int r = previewRead.load (std::memory_order_relaxed);
            const int w = previewWrite.load (std::memory_order_acquire);
            while (r != w)
            {
                const auto pv = previews[static_cast<size_t> (r)];
                const int channel = snap->percussion[static_cast<size_t> (pv.part)] ? 10 : 1;
                // Solo suena si hay sitio para apagarla después (si no, se quedaría colgada)
                if (numPendingOffs < static_cast<int> (pendingOffs.size()))
                {
                    midi[static_cast<size_t> (pv.part)].addEvent (juce::MidiMessage::noteOn (channel, pv.midi, static_cast<juce::uint8> (pv.velocity)), 0);
                    pendingOffs[static_cast<size_t> (numPendingOffs++)] = { pv.part, pv.midi, static_cast<int> (sr * 0.4) };
                }
                r = (r + 1) % static_cast<int> (previews.size());
            }
            previewRead.store (r, std::memory_order_release);
        }
        for (int i = 0; i < numPendingOffs;)
        {
            auto& off = pendingOffs[static_cast<size_t> (i)];
            if (off.remaining < n)
            {
                const int channel = snap->percussion[static_cast<size_t> (off.part)] ? 10 : 1;
                midi[static_cast<size_t> (off.part)].addEvent (juce::MidiMessage::noteOff (channel, off.midi), std::max (0, off.remaining));
                off = pendingOffs[static_cast<size_t> (--numPendingOffs)];
            }
            else
            {
                off.remaining -= n;
                ++i;
            }
        }

        float* click = clickBuffer.data();
        bool anyClick = false;
        if (playing.load())
        {
            const double blockSeconds = n / sr;
            double t0 = position;
            int done = 0;
            const bool rec = recording.load();
            const int recPart = recordPart.load();
            const double silent = silentBefore.load();

            // Grabación: notas de los teclados con su momento
            if (rec)
            {
                for (const auto metadata : live)
                {
                    const auto m = metadata.getMessage();
                    const double t = position + metadata.samplePosition / sr;
                    if (m.isNoteOn())
                    {
                        heldSince[static_cast<size_t> (m.getNoteNumber())] = t;
                        heldVelocity[static_cast<size_t> (m.getNoteNumber())] = m.getVelocity();
                    }
                    else if (m.isNoteOff())
                    {
                        const int note = m.getNoteNumber();
                        const double s = heldSince[static_cast<size_t> (note)];
                        if (s > notHeld + 1.0)
                        {
                            heldSince[static_cast<size_t> (note)] = notHeld;
                            // Lo tocado un poco antes de empezar cuenta como el primer tiempo
                            if (t > silent - 0.2)
                            {
                                const int w = recordWrite.load (std::memory_order_relaxed);
                                const int next = (w + 1) % static_cast<int> (recorded.size());
                                if (next != recordRead.load (std::memory_order_acquire))
                                {
                                    const double start = std::max (silent, s);
                                    recorded[static_cast<size_t> (w)] = { start - silent, std::max (0.01, t - start), note, heldVelocity[static_cast<size_t> (note)] };
                                    recordWrite.store (next, std::memory_order_release);
                                }
                            }
                        }
                    }
                }
            }

            while (done < n)
            {
                const double remaining = (n - done) / sr;
                double t1 = t0 + remaining;
                bool wrap = false;
                if (loopEnabled.load() && ! rec && t1 >= loopEndSeconds.load() && t0 < loopEndSeconds.load())
                {
                    t1 = loopEndSeconds.load();
                    wrap = true;
                }
                const int segment = wrap ? std::clamp (static_cast<int> (std::lround ((t1 - t0) * sr)), 0, n - done) : n - done;

                while (nextEvent < snap->events.size() && snap->events[nextEvent].seconds < t1)
                {
                    const auto& e = snap->events[nextEvent++];
                    if (e.part >= snap->numParts)
                        continue;
                    if (e.on && (e.seconds < silent - 1e-9 || (rec && e.part == recPart)))
                        continue;
                    const int offset = done + std::clamp (static_cast<int> ((e.seconds - t0) * sr), 0, std::max (0, segment - 1));
                    const int channel = snap->percussion[static_cast<size_t> (e.part)] ? 10 : 1;
                    midi[static_cast<size_t> (e.part)].addEvent (e.on ? juce::MidiMessage::noteOn (channel, e.midi, static_cast<juce::uint8> (e.velocity))
                                                                      : juce::MidiMessage::noteOff (channel, e.midi), offset);
                }

                // Clic (grabando, o si se pide)
                if (rec || clickAlways.load())
                {
                    while (nextBeat < snap->beatSeconds.size() && snap->beatSeconds[nextBeat] < t1)
                    {
                        if (snap->beatSeconds[nextBeat] >= t0 - 1e-9)
                        {
                            clickRemaining = static_cast<int> (sr * clickSeconds);
                            clickPhase = 0.0;
                            clickFrequency = snap->downbeat[nextBeat] ? 1500.0f : 1000.0f;
                            const int offset = done + std::clamp (static_cast<int> ((snap->beatSeconds[nextBeat] - t0) * sr), 0, std::max (0, segment - 1));
                            // Se genera al final; aquí solo se anota el retraso
                            if (! anyClick)
                            {
                                juce::FloatVectorOperations::clear (click, n);
                                anyClick = true;
                            }
                            const int total = static_cast<int> (sr * clickSeconds);
                            for (int i = offset; i < n && clickRemaining > 0; ++i, --clickRemaining)
                            {
                                const float env = static_cast<float> (clickRemaining) / static_cast<float> (total);
                                click[i] += 0.35f * env * static_cast<float> (std::sin (clickPhase));
                                clickPhase += 2.0 * juce::MathConstants<double>::pi * clickFrequency / sr;
                            }
                        }
                        ++nextBeat;
                    }
                }

                done += segment;
                t0 = t1;
                if (wrap)
                {
                    // Bucle: se apagan las notas y se vuelve al inicio
                    for (int p = 0; p < snap->numParts; ++p)
                    {
                        const int channel = snap->percussion[static_cast<size_t> (p)] ? 10 : 1;
                        midi[static_cast<size_t> (p)].addEvent (juce::MidiMessage::allNotesOff (channel), std::max (0, done - 1));
                    }
                    t0 = loopStartSeconds.load();
                    nextEvent = static_cast<std::size_t> (std::lower_bound (snap->events.begin(), snap->events.end(), t0,
                                                                            [] (const Ev& e, double t) { return e.seconds < t; }) - snap->events.begin());
                    nextBeat = static_cast<std::size_t> (std::lower_bound (snap->beatSeconds.begin(), snap->beatSeconds.end(), t0 - 1e-9)
                                                         - snap->beatSeconds.begin());
                }
            }
            position = t0;
            juce::ignoreUnused (blockSeconds);

            // Tick que suena (negativo en la cuenta previa)
            if (position >= 0.0)
                playTick.store (snap->map.tickAt (position));
            else
                playTick.store (static_cast<int> (position * snap->map.points.front().bpm / 60.0 * ticksPerQuarter));

            if (! rec && ! loopEnabled.load() && position > snap->totalSeconds + 0.3)
            {
                playing.store (false);
                for (int p = 0; p < snap->numParts; ++p)
                {
                    const int channel = snap->percussion[static_cast<size_t> (p)] ? 10 : 1;
                    midi[static_cast<size_t> (p)].addEvent (juce::MidiMessage::allNotesOff (channel), n - 1);
                }
            }
        }

        renderBlock (*snap, left, right, n, false);
        if (anyClick)
        {
            juce::FloatVectorOperations::add (left, click, n);
            juce::FloatVectorOperations::add (right, click, n);
        }
        processing.store (false, std::memory_order_seq_cst);
    }

    void ScorePlayer::renderBlock (const Snapshot& snap, float* left, float* right, int n, bool offline) noexcept
    {
        juce::ignoreUnused (offline);
        float* part[2] = { scratch.getWritePointer (0), scratch.getWritePointer (1) };
        const int count = std::max (snap.numParts, 1);
        for (int p = 0; p < count && p < maxParts; ++p)
        {
            juce::FloatVectorOperations::clear (part[0], n);
            juce::FloatVectorOperations::clear (part[1], n);
            hosts[static_cast<size_t> (p)]->process (part, 2, n, midi[static_cast<size_t> (p)]);
            const float gl = p < snap.numParts ? snap.gainL[static_cast<size_t> (p)] : 0.7f;
            const float gr = p < snap.numParts ? snap.gainR[static_cast<size_t> (p)] : 0.7f;
            juce::FloatVectorOperations::addWithMultiply (left, part[0], gl, n);
            juce::FloatVectorOperations::addWithMultiply (right, part[1], gr, n);
        }
    }

    // ------------------------------------------------------------------------------------
    juce::String ScorePlayer::renderOffline (juce::AudioBuffer<float>& out, double requestedRate,
                                             const std::function<bool (double)>& keepGoing)
    {
        const double sr = sampleRate.load();
        if (sr <= 0.0)
            return u ("No hay dispositivo de audio activo.");
        if (std::abs (requestedRate - sr) > 0.5)
            return u ("La frecuencia del dispositivo ha cambiado; vuelve a intentarlo.");
        if (rendering.exchange (true))
            return u ("Ya hay un render en marcha.");

        playing.store (false);
        recording.store (false);
        suspended.store (true, std::memory_order_seq_cst);
        while (processing.load (std::memory_order_seq_cst))
            std::this_thread::yield();

        juce::String error;
        {
            const RtPublisher<Snapshot>::Reader snap (snapshot);
            if (! snap || snap->events.empty())
            {
                error = u ("La partitura no tiene notas.");
            }
            else
            {
                allNotesOff();
                const double tail = 3.0;
                const auto total = static_cast<std::int64_t> (std::ceil ((snap->totalSeconds + tail) * sr));
                if (total > static_cast<std::int64_t> (sr * 60.0 * 30.0))
                {
                    error = u ("La partitura dura más de 30 minutos.");
                }
                else
                {
                    out.setSize (2, static_cast<int> (total));
                    out.clear();
                    std::size_t next = 0;
                    std::vector<float> l (maxChunk), r (maxChunk);
                    for (std::int64_t pos = 0; pos < total; pos += maxChunk)
                    {
                        const int n = static_cast<int> (std::min<std::int64_t> (maxChunk, total - pos));
                        const double t0 = static_cast<double> (pos) / sr;
                        const double t1 = static_cast<double> (pos + n) / sr;
                        for (int p = 0; p < maxParts; ++p)
                            midi[static_cast<size_t> (p)].clear();
                        while (next < snap->events.size() && snap->events[next].seconds < t1)
                        {
                            const auto& e = snap->events[next++];
                            if (e.part >= snap->numParts)
                                continue;
                            const int offset = std::clamp (static_cast<int> ((e.seconds - t0) * sr), 0, n - 1);
                            const int channel = snap->percussion[static_cast<size_t> (e.part)] ? 10 : 1;
                            midi[static_cast<size_t> (e.part)].addEvent (e.on ? juce::MidiMessage::noteOn (channel, e.midi, static_cast<juce::uint8> (e.velocity))
                                                                              : juce::MidiMessage::noteOff (channel, e.midi), offset);
                        }
                        std::fill (l.begin(), l.begin() + n, 0.0f);
                        std::fill (r.begin(), r.begin() + n, 0.0f);
                        renderBlock (*snap, l.data(), r.data(), n, true);
                        out.copyFrom (0, static_cast<int> (pos), l.data(), n);
                        out.copyFrom (1, static_cast<int> (pos), r.data(), n);
                        if (keepGoing && ! keepGoing (static_cast<double> (pos + n) / static_cast<double> (total)))
                        {
                            error = u ("Cancelado.");
                            break;
                        }
                    }
                    allNotesOff();
                    for (int p = 0; p < maxParts; ++p)
                        midi[static_cast<size_t> (p)].clear();
                }
            }
        }

        suspended.store (false, std::memory_order_seq_cst);
        rendering.store (false);
        return error;
    }
}
