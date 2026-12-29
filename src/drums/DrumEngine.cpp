#include "drums/DrumEngine.h"
#include "core/Paths.h"
#include "dsp/Resampler.h"
#include "library/PortablePath.h"
#include "i18n/I18n.h"

#include <algorithm>
#include <cmath>

namespace amt::drums
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }
        constexpr int drumMidiChannel = 10;

        float peakOf (const float* d, int n) noexcept
        {
            const auto r = juce::FloatVectorOperations::findMinAndMax (d, n);
            return std::max (std::abs (r.getStart()), std::abs (r.getEnd()));
        }
    }

    DrumEngine::StepStore::StepStore()
        : data (new std::atomic<std::uint8_t>[static_cast<size_t> (maxPatterns) * maxLanes * maxStepsPerPattern])
    {
        const size_t total = static_cast<size_t> (maxPatterns) * maxLanes * maxStepsPerPattern;
        for (size_t i = 0; i < total; ++i)
            data[i].store (0, std::memory_order_relaxed);
    }

    DrumEngine::DrumEngine()
    {
        midi.ensureSize (4096);
        scratch.clear();
        resetSong();
    }

    DrumEngine::~DrumEngine()
    {
        snapshot.publish (nullptr);
        sampleSet.publish (nullptr);
    }

    // =====================================================================================
    // Publicación hacia el hilo de audio
    // =====================================================================================
    void DrumEngine::publishSnapshot()
    {
        auto s = std::make_unique<Snapshot>();
        {
            const juce::ScopedLock sl (modelLock);
            s->songMode = song.songMode;
            s->loop = song.loop;
            s->tempo = song.tempo;
            s->shapes = shapesOf (song);
            s->numLanes = std::min (maxLanes, static_cast<int> (song.lanes.size()));
            for (int l = 0; l < s->numLanes; ++l)
            {
                s->notes[static_cast<size_t> (l)] = song.lanes[static_cast<size_t> (l)].note;
                s->audible[static_cast<size_t> (l)] = song.laneAudible (l);
                s->ownSample[static_cast<size_t> (l)] = hasSample (song.lanes[static_cast<size_t> (l)]);
            }
            if (song.songMode)
            {
                s->segments = timeline (song);
                s->songLength = song.lengthQuarters();
            }
        }
        requestedPattern.store (song.currentPattern);
        snapshot.publish (std::move (s));
    }

    void DrumEngine::publishSamples()
    {
        const double sr = sampleRate.load();
        if (sr <= 0.0)
            return;

        const juce::ScopedLock sl (modelLock);
        auto set = std::make_unique<dsp::DrumSampleSet>();
        for (const auto& lane : song.lanes)
        {
            const auto sound = static_cast<dsp::DrumSound> (juce::jlimit (0, static_cast<int> (dsp::DrumSound::count) - 1, lane.sound));
            if (hasSample (lane))
            {
                auto& user = *userSamples[lane.sample];
                if (std::abs (user.preparedRate - sr) > 0.01)
                {
                    const dsp::Resampler resampler (user.rate, sr);
                    user.left = resampler.process (user.audio.getReadPointer (0), user.audio.getNumSamples());
                    user.right = user.audio.getNumChannels() > 1 ? resampler.process (user.audio.getReadPointer (1), user.audio.getNumSamples())
                                                                 : std::vector<float>();
                    user.preparedRate = sr;
                }
                set->samples.push_back (user.left);
                set->right.push_back (user.right);
            }
            else
            {
                set->samples.push_back (dsp::synthesiseDrum (sound, kitStyle, sr));
                set->right.emplace_back();
            }
            set->chokeGroups.push_back (dsp::chokeGroup (sound));
        }
        for (size_t l = 0; l < song.lanes.size(); ++l)
        {
            sampler.setLaneVolume (static_cast<int> (l), song.lanes[l].volume);
            sampler.setLanePan (static_cast<int> (l), song.lanes[l].pan);
        }
        sampleSet.publish (std::move (set));
    }

    void DrumEngine::syncStore (int pattern)
    {
        const auto& p = song.patterns[static_cast<size_t> (pattern)];
        for (int l = 0; l < maxLanes; ++l)
            for (int s = 0; s < maxStepsPerPattern; ++s)
                store.data[StepStore::index (pattern, l, s)].store (p.get (l, s), std::memory_order_relaxed);
    }

    // =====================================================================================
    // Dispositivo
    // =====================================================================================
    void DrumEngine::prepare (double sr, int bs)
    {
        sampleRate.store (sr);
        blockSize.store (bs);
        instrumentHost.prepare (sr, std::min (bs > 0 ? bs : maxChunk, maxChunk));
        publishSamples();
    }

    // =====================================================================================
    // Hilo de audio
    // =====================================================================================
    void DrumEngine::process (float* left, float* right, int n, const Sync& sync) noexcept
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
        const RtPublisher<dsp::DrumSampleSet>::Reader set (sampleSet);
        if (set.get() != currentSet)
        {
            sampler.reset();
            currentSet = set.get();
            sampler.setSampleSet (currentSet);
        }

        const double sr = sampleRate.load();
        scratch.clear (0, n);
        midi.clear();

        // Notas pendientes de apagar (instrumentos)
        for (int i = 0; i < numPendingOffs;)
        {
            auto& off = pendingOffs[static_cast<size_t> (i)];
            if (off.remaining < n)
            {
                midi.addEvent (juce::MidiMessage::noteOff (drumMidiChannel, off.note), std::max (0, off.remaining));
                off = pendingOffs[static_cast<size_t> (--numPendingOffs)];
            }
            else
            {
                ++i;
            }
        }

        if (snap && sr > 0.0)
        {
            if (const int lane = auditionLane.exchange (-1); lane >= 0 && lane < snap->numLanes)
                trigger (*snap, lane, auditionVelocity.load(), 0, 0.25, sr * 60.0 / snap->tempo);

            const bool synced = sync.recording;
            const bool own = playing.load() && ! synced;
            double spq = 0.0, q0 = 0.0, q1 = 0.0;

            if (synced)
            {
                spq = std::max (1.0, sync.samplesPerBeat);
                q0 = sync.beatStart;
                q1 = sync.beatEnd;
                if (! wasSynced)
                {
                    loopOrigin = 0.0;
                    activePattern = requestedPattern.load();
                }
            }
            else if (own)
            {
                spq = sr * 60.0 / std::max (1.0, snap->tempo);
                if (restartRequested.exchange (false) || wasSynced)
                {
                    positionQ = 0.0;
                    loopOrigin = 0.0;
                    activePattern = requestedPattern.load();
                }
                q0 = positionQ;
                q1 = q0 + n / spq;
                positionQ = q1;
            }

            const bool isRunning = synced || own;
            if (isRunning && q1 > 0.0)
            {
                const double from = std::max (0.0, q0);
                if (synced && sync.changeOffset >= 0 && sync.changeBeat > from && sync.changeBeat < q1)
                {
                    // El estudio cambia de tempo a mitad del trozo: cada parte, con el suyo
                    const double after = std::max (1.0, sync.samplesPerBeatAfter);
                    scheduleHits (*snap, q0, from, sync.changeBeat, spq, n, false);
                    scheduleHits (*snap, sync.changeBeat - sync.changeOffset / after, sync.changeBeat, q1, after, n, false);
                }
                else
                {
                    scheduleHits (*snap, q0, from, q1, spq, n, false);
                }
            }

            running.store (isRunning);
            wasSynced = synced;
            wasRunning = isRunning;

            // Posición para la interfaz
            if (isRunning)
            {
                songPositionUi.store (std::max (0.0, q1));
                if (snap->songMode && ! snap->segments.empty() && snap->songLength > 0.0)
                {
                    const double t = snap->loop ? std::fmod (std::max (0.0, q1), snap->songLength) : std::max (0.0, q1);
                    for (const auto& seg : snap->segments)
                        if (t >= seg.start && t < seg.start + seg.length)
                        {
                            activePatternUi.store (seg.pattern);
                            patternPositionUi.store (t - seg.start);
                        }
                }
                else
                {
                    const double len = snap->shapes[static_cast<size_t> (activePattern)].lengthQuarters();
                    activePatternUi.store (activePattern);
                    patternPositionUi.store (len > 0.0 ? std::fmod (std::max (0.0, q1 - loopOrigin), len) : 0.0);
                }
            }
        }

        // Sonido
        float* buf[2] = { scratch.getWritePointer (0), scratch.getWritePointer (1) };
        if (source.load() == static_cast<int> (Source::instrument))
            instrumentHost.process (buf, 2, n, midi);
        sampler.render (buf[0], buf[1], n);         // el kit o, con un instrumento, los carriles con muestra propia

        for (int i = 0; i < numPendingOffs; ++i)
            pendingOffs[static_cast<size_t> (i)].remaining -= n;

        const float target = volume.load();
        scratch.applyGainRamp (0, n, smoothedVolume, target);
        smoothedVolume = target;
        juce::FloatVectorOperations::copy (left, buf[0], n);
        juce::FloatVectorOperations::copy (right, buf[1], n);

        const float p = std::max (peakOf (left, n), peakOf (right, n));
        float previous = peak.load();
        while (p > previous && ! peak.compare_exchange_weak (previous, p))
        {
        }

        processing.store (false, std::memory_order_seq_cst);
    }

    void DrumEngine::trigger (const Snapshot& snap, int lane, int velocity, int offset, double stepQuarters, double spq) noexcept
    {
        if (source.load() == static_cast<int> (Source::instrument) && ! snap.ownSample[static_cast<size_t> (lane)])
        {
            // Solo suena si hay sitio para apagarla después (si no, se quedaría colgada)
            if (numPendingOffs >= static_cast<int> (pendingOffs.size()))
                return;
            const int note = juce::jlimit (0, 127, snap.notes[static_cast<size_t> (lane)]);
            midi.addEvent (juce::MidiMessage::noteOn (drumMidiChannel, note, static_cast<juce::uint8> (juce::jlimit (1, 127, velocity))), offset);

            const double sr = sampleRate.load();
            const int length = std::max (1, static_cast<int> (std::min (stepQuarters * spq * 0.9, 0.25 * sr)));
            const int off = offset + length;
            pendingOffs[static_cast<size_t> (numPendingOffs++)] = { note, off };
        }
        else
        {
            sampler.trigger (lane, velocity, offset);
        }
    }

    void DrumEngine::scheduleHits (const Snapshot& snap, double blockStart, double from, double to,
                                   double spq, int n, bool noLoop) noexcept
    {
        const AtomicSteps steps { store, snap };
        auto emit = [&] (double t, int lane, int velocity, double stepLen)
        {
            const auto offset = static_cast<int> (std::clamp<long long> (std::llround ((t - blockStart) * spq), 0, n - 1));
            trigger (snap, lane, velocity, offset, stepLen, spq);
        };

        if (snap.songMode && ! snap.segments.empty())
        {
            forEachHit (snap.segments, snap.songLength, snap.loop && ! noLoop, snap.shapes, steps, from, to, emit);
            return;
        }

        // Modo patrón: el cambio de patrón se hace al terminar el que suena.
        int guard = 0;
        while (from < to && guard++ < 64)
        {
            const double len = snap.shapes[static_cast<size_t> (activePattern)].lengthQuarters();
            if (len <= 0.0)
                return;

            const int wanted = requestedPattern.load();
            const double local = from - loopOrigin;
            const double cycles = std::floor (local / len + 1.0e-9);
            const double atBoundary = local - cycles * len;
            if (wanted != activePattern && std::abs (atBoundary) < 1.0e-9)
            {
                loopOrigin = from;
                activePattern = juce::jlimit (0, maxPatterns - 1, wanted);
                continue;
            }

            const double nextBoundary = loopOrigin + (cycles + 1.0) * len;
            const double end = wanted != activePattern ? std::min (to, nextBoundary) : to;

            oneSegment[0] = { activePattern, 0.0, len };
            const double origin = loopOrigin;
            forEachHit (oneSegment, len, true, snap.shapes, steps, from - origin, end - origin,
                        [&] (double t, int lane, int velocity, double stepLen) { emit (t + origin, lane, velocity, stepLen); });

            if (end >= nextBoundary - 1.0e-12 && wanted != activePattern)
            {
                loopOrigin = nextBoundary;
                activePattern = juce::jlimit (0, maxPatterns - 1, wanted);
            }
            from = end;
        }
    }

    // =====================================================================================
    // Transporte
    // =====================================================================================
    void DrumEngine::play()
    {
        if (rendering.load())
            return;
        restartRequested.store (true);
        playing.store (true);
        sendChangeMessage();
    }

    void DrumEngine::stop()
    {
        playing.store (false);
        sendChangeMessage();
    }

    void DrumEngine::audition (int lane, int velocity) noexcept
    {
        auditionVelocity.store (juce::jlimit (1, 127, velocity));
        auditionLane.store (lane);
    }

    // =====================================================================================
    // Canción
    // =====================================================================================
    void DrumEngine::resetSong()
    {
        Song fresh;
        if (! rhythmPresets().empty())
        {
            drums::applyPreset (rhythmPresets().front(), fresh.lanes, fresh.patterns[0]);
            fresh.tempo = rhythmPresets().front().tempo;
        }
        setSong (std::move (fresh));
    }

    void DrumEngine::setSong (Song newSong)
    {
        if (rendering.load())
            return;

        // Normalizar
        if (newSong.lanes.empty())
            newSong.lanes = Song::defaultLanes();
        if (newSong.lanes.size() > static_cast<size_t> (maxLanes))
            newSong.lanes.resize (static_cast<size_t> (maxLanes));
        newSong.patterns.resize (static_cast<size_t> (maxPatterns));
        for (auto& p : newSong.patterns)
        {
            p.shape.clamp();
            if (p.steps.size() != static_cast<size_t> (maxLanes * maxStepsPerPattern))
                p.steps.assign (static_cast<size_t> (maxLanes * maxStepsPerPattern), 0);
        }
        newSong.tempo = juce::jlimit (20.0, 400.0, newSong.tempo);
        newSong.currentPattern = juce::jlimit (0, maxPatterns - 1, newSong.currentPattern);
        if (newSong.sequence.size() > static_cast<size_t> (maxSequenceEntries))
            newSong.sequence.resize (static_cast<size_t> (maxSequenceEntries));

        {
            const juce::ScopedLock sl (modelLock);
            song = std::move (newSong);
        }
        loadSamples();
        for (int p = 0; p < maxPatterns; ++p)
            syncStore (p);
        publishSnapshot();
        publishSamples();
        sendChangeMessage();
    }

    void DrumEngine::setStep (int pattern, int lane, int step, std::uint8_t velocity)
    {
        if (! juce::isPositiveAndBelow (pattern, maxPatterns) || ! juce::isPositiveAndBelow (lane, static_cast<int> (song.lanes.size()))
            || ! juce::isPositiveAndBelow (step, maxStepsPerPattern))
            return;
        song.patterns[static_cast<size_t> (pattern)].set (lane, step, velocity);
        store.data[StepStore::index (pattern, lane, step)].store (velocity, std::memory_order_relaxed);
    }

    void DrumEngine::setShape (int pattern, const PatternShape& shape)
    {
        if (! juce::isPositiveAndBelow (pattern, maxPatterns) || rendering.load())
            return;
        {
            const juce::ScopedLock sl (modelLock);
            song.patterns[static_cast<size_t> (pattern)].reshape (shape);
        }
        syncStore (pattern);
        publishSnapshot();
        sendChangeMessage();
    }

    void DrumEngine::clearPattern (int pattern)
    {
        if (! juce::isPositiveAndBelow (pattern, maxPatterns))
            return;
        song.patterns[static_cast<size_t> (pattern)].clear();
        syncStore (pattern);
        sendChangeMessage();
    }

    void DrumEngine::copyPattern (int from, int to)
    {
        if (! juce::isPositiveAndBelow (from, maxPatterns) || ! juce::isPositiveAndBelow (to, maxPatterns) || from == to || rendering.load())
            return;
        {
            const juce::ScopedLock sl (modelLock);
            const auto name = song.patterns[static_cast<size_t> (to)].name;
            song.patterns[static_cast<size_t> (to)] = song.patterns[static_cast<size_t> (from)];
            song.patterns[static_cast<size_t> (to)].name = name;
        }
        syncStore (to);
        publishSnapshot();
        sendChangeMessage();
    }

    void DrumEngine::applyPreset (int pattern, const RhythmPreset& preset)
    {
        if (! juce::isPositiveAndBelow (pattern, maxPatterns) || rendering.load())
            return;
        bool lanesAdded = false;
        {
            const juce::ScopedLock sl (modelLock);
            lanesAdded = drums::applyPreset (preset, song.lanes, song.patterns[static_cast<size_t> (pattern)]);
            song.tempo = juce::jlimit (20.0, 400.0, preset.tempo);   // el tempo pensado para ese estilo
        }
        if (lanesAdded)
        {
            for (int p = 0; p < maxPatterns; ++p)
                syncStore (p);
            publishSamples();
        }
        else
        {
            syncStore (pattern);
        }
        publishSnapshot();
        sendChangeMessage();
    }

    void DrumEngine::setTempo (double bpm)
    {
        if (rendering.load())
            return;
        {
            const juce::ScopedLock sl (modelLock);
            song.tempo = juce::jlimit (20.0, 400.0, bpm);
        }
        publishSnapshot();
    }

    void DrumEngine::setSongMode (bool songMode)
    {
        if (rendering.load())
            return;
        {
            const juce::ScopedLock sl (modelLock);
            song.songMode = songMode;
        }
        publishSnapshot();
        sendChangeMessage();
    }

    void DrumEngine::setLoop (bool loop)
    {
        if (rendering.load())
            return;
        {
            const juce::ScopedLock sl (modelLock);
            song.loop = loop;
        }
        publishSnapshot();
    }

    void DrumEngine::setCurrentPattern (int pattern)
    {
        if (! juce::isPositiveAndBelow (pattern, maxPatterns))
            return;
        {
            const juce::ScopedLock sl (modelLock);
            song.currentPattern = pattern;
        }
        requestedPattern.store (pattern);
        sendChangeMessage();
    }

    void DrumEngine::setSequence (std::vector<SequenceEntry> sequence)
    {
        if (rendering.load())
            return;
        sequence.erase (std::remove_if (sequence.begin(), sequence.end(),
                                        [] (const SequenceEntry& e) { return ! juce::isPositiveAndBelow (e.pattern, maxPatterns); }),
                        sequence.end());
        for (auto& e : sequence)
            e.repeats = juce::jlimit (1, 16, e.repeats);
        if (sequence.size() > static_cast<size_t> (maxSequenceEntries))
            sequence.resize (static_cast<size_t> (maxSequenceEntries));
        {
            const juce::ScopedLock sl (modelLock);
            song.sequence = std::move (sequence);
        }
        publishSnapshot();
        sendChangeMessage();
    }

    void DrumEngine::setLane (int index, const Lane& lane)
    {
        if (! juce::isPositiveAndBelow (index, static_cast<int> (song.lanes.size())) || rendering.load())
            return;
        bool soundChanged = false;
        {
            const juce::ScopedLock sl (modelLock);
            auto& l = song.lanes[static_cast<size_t> (index)];
            soundChanged = l.sound != lane.sound || l.sample != lane.sample;
            l = lane;
            l.volume = juce::jlimit (0.0f, 1.5f, l.volume);
            l.pan = juce::jlimit (-1.0f, 1.0f, l.pan);
            l.note = juce::jlimit (0, 127, l.note);
        }
        sampler.setLaneVolume (index, lane.volume);
        sampler.setLanePan (index, lane.pan);
        if (soundChanged)
            loadSamples();
        publishSnapshot();
        if (soundChanged)
            publishSamples();
    }

    bool DrumEngine::addLane (const Lane& lane)
    {
        if (song.lanes.size() >= static_cast<size_t> (maxLanes) || rendering.load())
            return false;
        {
            const juce::ScopedLock sl (modelLock);
            song.lanes.push_back (lane);
            const int index = static_cast<int> (song.lanes.size()) - 1;
            for (auto& p : song.patterns)
                for (int s = 0; s < maxStepsPerPattern; ++s)
                    p.set (index, s, 0);
        }
        for (int p = 0; p < maxPatterns; ++p)
            syncStore (p);
        loadSamples();
        publishSnapshot();
        publishSamples();
        sendChangeMessage();
        return true;
    }

    void DrumEngine::removeLane (int index)
    {
        if (! juce::isPositiveAndBelow (index, static_cast<int> (song.lanes.size())) || song.lanes.size() <= 1 || rendering.load())
            return;
        {
            const juce::ScopedLock sl (modelLock);
            song.lanes.erase (song.lanes.begin() + index);
            for (auto& p : song.patterns)
            {
                for (int l = index; l < maxLanes; ++l)
                    for (int s = 0; s < maxStepsPerPattern; ++s)
                        p.set (l, s, l + 1 < maxLanes ? p.get (l + 1, s) : 0);
            }
        }
        loadSamples();      // la suya ya no hace falta en memoria
        for (int p = 0; p < maxPatterns; ++p)
            syncStore (p);
        publishSnapshot();
        publishSamples();
        sendChangeMessage();
    }

    // =====================================================================================
    // Muestras propias
    // =====================================================================================
    juce::String DrumEngine::samplePatterns()
    {
        return "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3";
    }

    std::shared_ptr<DrumEngine::UserSample> DrumEngine::readSample (const juce::File& file, juce::String& error)
    {
        if (! file.existsAsFile())
        {
            error = u ("No existe el archivo ") + file.getFullPathName();
            return nullptr;
        }
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        const std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
        if (reader == nullptr || reader->lengthInSamples <= 0 || reader->sampleRate <= 0.0 || reader->numChannels == 0)
        {
            error = u ("No se puede leer como audio. Valen WAV, AIFF, FLAC, Ogg y MP3; para otros, usa antes el Conversor.");
            return nullptr;
        }
        if (static_cast<double> (reader->lengthInSamples) > maxSampleSeconds * reader->sampleRate)
        {
            error = u ("Dura demasiado: un sonido de la caja puede tener hasta 30 segundos. Recórtalo antes en el Editor de audio.");
            return nullptr;
        }
        auto sample = std::make_shared<UserSample>();
        const int length = static_cast<int> (reader->lengthInSamples);
        sample->audio.setSize (reader->numChannels > 1 ? 2 : 1, length);
        if (! reader->read (&sample->audio, 0, length, 0, true, true))
        {
            error = u ("No se pudo leer el archivo entero.");
            return nullptr;
        }
        sample->rate = reader->sampleRate;
        return sample;
    }

    void DrumEngine::loadSamples()
    {
        // Se lee sin el candado: el audio puede estar abriéndose en otro hilo y no tiene que esperar al disco
        std::map<std::string, std::shared_ptr<UserSample>> wanted;
        for (const auto& lane : song.lanes)
        {
            if (lane.sample.empty() || wanted.count (lane.sample) > 0)
                continue;
            if (const auto known = userSamples.find (lane.sample); known != userSamples.end())
            {
                wanted.insert (*known);
                continue;
            }
            juce::String error;
            const auto path = juce::String::fromUTF8 (lane.sample.c_str());
            if (isFullPath (path))
                if (auto sample = readSample (juce::File (path), error))
                    wanted.emplace (lane.sample, std::move (sample));
        }
        const juce::ScopedLock sl (modelLock);
        userSamples.swap (wanted);
    }

    juce::String DrumEngine::setLaneSample (int index, const juce::File& file)
    {
        if (! juce::isPositiveAndBelow (index, static_cast<int> (song.lanes.size())))
            return {};
        if (rendering.load())
            return u ("Ya hay un render en marcha.");
        auto lane = song.lanes[static_cast<size_t> (index)];
        lane.sample.clear();
        if (file != juce::File())
        {
            juce::String error;
            auto sample = readSample (file, error);
            if (sample == nullptr)
                return error;
            lane.sample = file.getFullPathName().toStdString();
            const juce::ScopedLock sl (modelLock);
            userSamples[lane.sample] = std::move (sample);       // recién leída: el archivo puede haber cambiado
        }
        const bool sameFile = lane.sample == song.lanes[static_cast<size_t> (index)].sample;
        setLane (index, lane);
        if (sameFile)
            publishSamples();
        sendChangeMessage();
        return {};
    }

    juce::Array<int> DrumEngine::getLanesWithoutSample() const
    {
        juce::Array<int> result;
        for (int l = 0; l < static_cast<int> (song.lanes.size()); ++l)
            if (! song.lanes[static_cast<size_t> (l)].sample.empty() && ! hasSample (song.lanes[static_cast<size_t> (l)]))
                result.add (l);
        return result;
    }

    juce::StringArray DrumEngine::getMissingSamples() const
    {
        juce::StringArray names;
        for (const auto& lane : song.lanes)
            if (! lane.sample.empty() && ! hasSample (lane))
                names.addIfNotAlreadyThere (juce::String::fromUTF8 (lane.sample.c_str()).replaceCharacter ('\\', '/').fromLastOccurrenceOf ("/", false, false));
        return names;
    }

    // =====================================================================================
    // Sonido
    // =====================================================================================
    void DrumEngine::setKitStyle (dsp::KitStyle style)
    {
        kitStyle = style;
        source.store (static_cast<int> (Source::builtinKit));
        publishSamples();
        sendChangeMessage();
    }

    std::unique_ptr<instruments::Instrument> DrumEngine::setInstrument (std::unique_ptr<instruments::Instrument> instrument)
    {
        const bool hasInstrument = instrument != nullptr;
        if (! hasInstrument)
            source.store (static_cast<int> (Source::builtinKit));
        auto previous = instrumentHost.setInstrument (std::move (instrument));
        if (hasInstrument)
            source.store (static_cast<int> (Source::instrument));
        else
            instrumentRef = {};
        sendChangeMessage();
        return previous;
    }

    // =====================================================================================
    // Render
    // =====================================================================================
    juce::String DrumEngine::renderOffline (juce::AudioBuffer<float>& out, double requestedRate, int patternRepeats,
                                           const std::function<bool (double)>& keepGoing, double tempo)
    {
        const double sr = sampleRate.load();
        if (sr <= 0.0)
            return u ("No hay dispositivo de audio activo.");
        if (std::abs (requestedRate - sr) > 0.5)
            return u ("La frecuencia del dispositivo ha cambiado; vuelve a intentarlo.");
        if (rendering.exchange (true))
            return u ("Ya hay un render en marcha.");

        playing.store (false);
        suspended.store (true, std::memory_order_seq_cst);
        while (processing.load (std::memory_order_seq_cst))
            juce::Thread::yield();

        juce::String error;
        {
            const RtPublisher<Snapshot>::Reader snap (snapshot);
            const RtPublisher<dsp::DrumSampleSet>::Reader set (sampleSet);
            if (! snap)
            {
                error = u ("No hay ritmo cargado.");
            }
            else
            {
                currentSet = set.get();
                sampler.setSampleSet (currentSet);
                sampler.reset();
                instrumentHost.panic();
                numPendingOffs = 0;
                loopOrigin = 0.0;
                activePattern = requestedPattern.load();

                const bool songMode = snap->songMode && ! snap->segments.empty();
                const double quarters = songMode ? snap->songLength
                                                 : snap->shapes[static_cast<size_t> (activePattern)].lengthQuarters()
                                                       * juce::jlimit (1, 64, patternRepeats);
                const double spq = sr * 60.0 / (tempo > 0.0 ? tempo : snap->tempo);
                const auto musicSamples = static_cast<std::int64_t> (std::ceil (quarters * spq));
                const auto total = musicSamples + static_cast<std::int64_t> (sr * 2.0);   // cola del último golpe
                if (total > static_cast<std::int64_t> (sr * 60.0 * 30.0))
                {
                    error = u ("El ritmo dura más de 30 minutos.");
                }
                else
                {
                    out.setSize (2, static_cast<int> (total));
                    out.clear();
                    const float vol = volume.load();

                    for (std::int64_t pos = 0; pos < total; pos += maxChunk)
                    {
                        const int n = static_cast<int> (std::min<std::int64_t> (maxChunk, total - pos));
                        scratch.clear (0, n);
                        midi.clear();
                        for (int i = 0; i < numPendingOffs;)
                        {
                            auto& off = pendingOffs[static_cast<size_t> (i)];
                            if (off.remaining < n)
                            {
                                midi.addEvent (juce::MidiMessage::noteOff (drumMidiChannel, off.note), std::max (0, off.remaining));
                                off = pendingOffs[static_cast<size_t> (--numPendingOffs)];
                            }
                            else
                                ++i;
                        }

                        const double q0 = static_cast<double> (pos) / spq;
                        const double q1 = std::min (quarters, static_cast<double> (pos + n) / spq);
                        if (q0 < quarters)
                            scheduleHits (*snap, q0, q0, q1, spq, n, true);

                        float* buf[2] = { scratch.getWritePointer (0), scratch.getWritePointer (1) };
                        if (source.load() == static_cast<int> (Source::instrument))
                            instrumentHost.process (buf, 2, n, midi);
                        sampler.render (buf[0], buf[1], n);
                        for (int i = 0; i < numPendingOffs; ++i)
                            pendingOffs[static_cast<size_t> (i)].remaining -= n;

                        out.copyFrom (0, static_cast<int> (pos), buf[0], n, vol);
                        out.copyFrom (1, static_cast<int> (pos), buf[1], n, vol);

                        if (keepGoing && ! keepGoing (static_cast<double> (pos + n) / static_cast<double> (total)))
                        {
                            error = u ("Cancelado.");
                            break;
                        }
                    }
                }
            }
        }

        sampler.reset();
        instrumentHost.panic();
        numPendingOffs = 0;
        wasSynced = false;
        restartRequested.store (true);
        suspended.store (false, std::memory_order_seq_cst);
        rendering.store (false);
        return error;
    }

    // =====================================================================================
    // Archivo
    // =====================================================================================
    std::unique_ptr<juce::XmlElement> DrumEngine::createXml() const
    {
        auto xml = std::make_unique<juce::XmlElement> ("AMTDRUMS");
        xml->setAttribute ("version", 1);
        xml->setAttribute ("tempo", song.tempo);
        xml->setAttribute ("songMode", song.songMode);
        xml->setAttribute ("loop", song.loop);
        xml->setAttribute ("current", song.currentPattern);
        xml->setAttribute ("kit", static_cast<int> (kitStyle));
        xml->setAttribute ("volume", static_cast<double> (volume.load()));

        if (source.load() == static_cast<int> (Source::instrument) && instrumentRef.location.isNotEmpty())
        {
            auto* ix = xml->createNewChildElement ("INSTRUMENT");
            ix->setAttribute ("kind", instrumentRef.kind);
            ix->setAttribute ("location", library::portable::toPortable (instrumentRef.location));
            ix->setAttribute ("name", instrumentRef.name);
            ix->setAttribute ("program", instrumentRef.program);
            auto state = instrumentRef.state;
            if (auto* loaded = instrumentHost.getInstrument(); loaded != nullptr && loaded->kind() == instruments::Instrument::Kind::sfz)
            {
                const auto now = loaded->saveState();
                state = now.getSize() > 0 ? now.toBase64Encoding() : juce::String();
            }
            if (state.isNotEmpty())
                ix->setAttribute ("state", state);
        }

        for (const auto& lane : song.lanes)
        {
            auto* lx = xml->createNewChildElement ("LANE");
            lx->setAttribute ("name", juce::String::fromUTF8 (lane.name.c_str()));
            lx->setAttribute ("sound", lane.sound);
            if (! lane.sample.empty())
                lx->setAttribute ("sample", library::portable::toPortable (juce::String::fromUTF8 (lane.sample.c_str())));
            lx->setAttribute ("note", lane.note);
            lx->setAttribute ("volume", static_cast<double> (lane.volume));
            lx->setAttribute ("pan", static_cast<double> (lane.pan));
            lx->setAttribute ("mute", lane.mute);
            lx->setAttribute ("solo", lane.solo);
        }

        for (int p = 0; p < maxPatterns; ++p)
        {
            const auto& pattern = song.patterns[static_cast<size_t> (p)];
            auto* px = xml->createNewChildElement ("PATTERN");
            px->setAttribute ("index", p);
            px->setAttribute ("beats", pattern.shape.beatsPerBar);
            px->setAttribute ("unit", pattern.shape.beatUnit);
            px->setAttribute ("steps", pattern.shape.stepsPerBeat);
            px->setAttribute ("bars", pattern.shape.bars);
            px->setAttribute ("swing", pattern.shape.swing);
            const int numSteps = pattern.shape.numSteps();
            for (int l = 0; l < static_cast<int> (song.lanes.size()); ++l)
            {
                std::vector<std::uint8_t> row (static_cast<size_t> (numSteps));
                bool any = false;
                for (int s = 0; s < numSteps; ++s)
                {
                    row[static_cast<size_t> (s)] = pattern.get (l, s);
                    any = any || row[static_cast<size_t> (s)] != 0;
                }
                if (! any)
                    continue;
                auto* rx = px->createNewChildElement ("ROW");
                rx->setAttribute ("lane", l);
                rx->setAttribute ("v", juce::String::toHexString (row.data(), numSteps, 0));
            }
        }

        for (const auto& e : song.sequence)
        {
            auto* sx = xml->createNewChildElement ("SEQ");
            sx->setAttribute ("pattern", e.pattern);
            sx->setAttribute ("repeats", e.repeats);
        }
        return xml;
    }

    juce::String DrumEngine::restoreFromXml (const juce::XmlElement& xml)
    {
        if (! xml.hasTagName ("AMTDRUMS"))
            return u ("No es un archivo de ritmos de AudioMasterTool.");
        if (xml.getIntAttribute ("version", 0) > 1)
            return u ("El archivo se creó con una versión más nueva del programa.");

        Song s;
        s.tempo = xml.getDoubleAttribute ("tempo", 100.0);
        s.songMode = xml.getBoolAttribute ("songMode", false);
        s.loop = xml.getBoolAttribute ("loop", true);
        s.currentPattern = xml.getIntAttribute ("current", 0);

        s.lanes.clear();
        for (auto* lx : xml.getChildWithTagNameIterator ("LANE"))
        {
            if (s.lanes.size() >= static_cast<size_t> (maxLanes))
                break;
            Lane lane;
            lane.name = lx->getStringAttribute ("name", "?").substring (0, 40).toStdString();
            lane.sound = juce::jlimit (0, static_cast<int> (dsp::DrumSound::count) - 1, lx->getIntAttribute ("sound", 0));
            if (const auto sample = lx->getStringAttribute ("sample"); sample.isNotEmpty())
                lane.sample = library::portable::resolve (sample).toStdString();
            lane.note = juce::jlimit (0, 127, lx->getIntAttribute ("note", 36));
            lane.volume = juce::jlimit (0.0f, 1.5f, static_cast<float> (lx->getDoubleAttribute ("volume", 0.8)));
            lane.pan = juce::jlimit (-1.0f, 1.0f, static_cast<float> (lx->getDoubleAttribute ("pan", 0.0)));
            lane.mute = lx->getBoolAttribute ("mute", false);
            lane.solo = lx->getBoolAttribute ("solo", false);
            s.lanes.push_back (lane);
        }

        for (auto* px : xml.getChildWithTagNameIterator ("PATTERN"))
        {
            const int p = px->getIntAttribute ("index", -1);
            if (! juce::isPositiveAndBelow (p, maxPatterns))
                continue;
            auto& pattern = s.patterns[static_cast<size_t> (p)];
            pattern.shape = { px->getIntAttribute ("beats", 4), px->getIntAttribute ("unit", 4), px->getIntAttribute ("steps", 4),
                              px->getIntAttribute ("bars", 1), px->getIntAttribute ("swing", 50) };
            pattern.shape.clamp();
            const int numSteps = pattern.shape.numSteps();
            for (auto* rx : px->getChildWithTagNameIterator ("ROW"))
            {
                const int lane = rx->getIntAttribute ("lane", -1);
                if (! juce::isPositiveAndBelow (lane, maxLanes))
                    continue;
                juce::MemoryBlock data;
                data.loadFromHexString (rx->getStringAttribute ("v"));
                const auto* bytes = static_cast<const std::uint8_t*> (data.getData());
                for (int st = 0; st < std::min (numSteps, static_cast<int> (data.getSize())); ++st)
                    pattern.set (lane, st, bytes[st]);
            }
        }

        s.sequence.clear();
        for (auto* sx : xml.getChildWithTagNameIterator ("SEQ"))
            s.sequence.push_back ({ sx->getIntAttribute ("pattern", 0), sx->getIntAttribute ("repeats", 1) });

        kitStyle = static_cast<dsp::KitStyle> (juce::jlimit (0, static_cast<int> (dsp::KitStyle::count) - 1, xml.getIntAttribute ("kit", 0)));
        setVolume (static_cast<float> (xml.getDoubleAttribute ("volume", 0.9)));

        instrumentRef = {};
        if (auto* ix = xml.getChildByName ("INSTRUMENT"))
            instrumentRef = { ix->getStringAttribute ("kind"), library::portable::resolve (ix->getStringAttribute ("location")),
                              ix->getStringAttribute ("name"), ix->getIntAttribute ("program", -1), ix->getStringAttribute ("state") };

        setSong (std::move (s));
        for (auto& e : song.sequence)
            e.repeats = juce::jlimit (1, 16, e.repeats);
        setSequence (song.sequence);
        return {};
    }
}
