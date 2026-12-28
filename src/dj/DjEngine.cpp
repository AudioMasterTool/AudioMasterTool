#include "dj/DjEngine.h"
#include "media/WavRepair.h"
#include "i18n/I18n.h"

#include <algorithm>
#include <cmath>

namespace amt::dj
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

        float dbToGain (double db, double floorDb = -60.0)
        {
            if (! std::isfinite (db) || db <= floorDb)
                return 0.0f;
            return static_cast<float> (std::pow (10.0, std::min (12.0, db) / 20.0));
        }

        /** Ganancia que va de 'from' a 'to' a lo largo del bloque (sin chasquidos). */
        void rampGain (juce::AudioBuffer<float>& b, int n, float from, float to)
        {
            for (int c = 0; c < b.getNumChannels(); ++c)
                b.applyGainRamp (c, 0, n, from, to);
        }
    }

    DjEngine::DjEngine()
    {
        // Como en cualquier mezclador de cuatro canales: A y C a la izquierda del crossfader; B y D a la derecha
        for (int i = 0; i < numDecks; ++i)
            setSide (i, i % 2 == 0 ? Side::left : Side::right);
        for (auto& p : masterPeak)
            p.store (0.0f);
        limiter = dsp::fx::createEffect ("limiter");
        if (limiter != nullptr)
        {
            limiter->setParam (limiter->paramIndex ("gain"), 0.0f);
            limiter->setParam (limiter->paramIndex ("ceiling"), -0.3f);
        }
    }

    DjEngine::~DjEngine()
    {
        stopRecording();
        writerThread.stopThread (4000);
    }

    void DjEngine::prepare (double sr, int maxBlockSize)
    {
        sampleRate = sr;
        for (auto& d : decks)
        {
            d.player.prepare (sr, maxBlockSize);
            d.player.setDirectWhenNeutral (true);
            d.eq.prepare (sr);
            d.eqDirty.store (true);
            d.tempoDirty.store (true);
            d.color.prepare (sr, maxChunk);
            d.pad.fx.prepare (sr, maxChunk);
            d.pad.idle = 1e9;
            d.follow = 0.0;
            d.correction = 1.0;
            d.correcting = false;
        }
        for (auto& unit : units)
            for (auto& t : unit.targets)
            {
                t.fx.prepare (sr, maxChunk);
                t.idle = 1e9;
            }
        sampler.prepare (sr);
        preview.prepare (sr, maxBlockSize);
        preview.setDirectWhenNeutral (true);
        micEq.prepare (sr);
        micDirty.store (true);
        micGainNow = micEnvelope = 0.0f;
        duckNow = 1.0f;
        if (limiter != nullptr)
        {
            limiter->prepare (sr, maxChunk);
            limiter->reset();
        }
        cueDelay.clear();
        cueDelayWrite = 0;
    }

    void DjEngine::deviceStopped()
    {
        for (auto& d : decks)
            d.player.deviceStopped();
        preview.deviceStopped();
        if (isRecording())
        {
            stopWriting.store (true);
            interrupted.store (true);
        }
    }

    namespace
    {
        juce::File recordingMarker (const juce::File& wav) { return wav.getSiblingFile (wav.getFileName() + ".amtgrabando"); }
    }

    juce::StringArray DjEngine::recoverInterruptedRecordings (const juce::File& folder)
    {
        juce::StringArray names;
        if (! folder.isDirectory())
            return names;
        for (const auto& entry : juce::RangedDirectoryIterator (folder, false, "*.amtgrabando", juce::File::findFiles))
        {
            const auto marker = entry.getFile();
            const auto wav = marker.getSiblingFile (marker.getFileNameWithoutExtension());
            if (! wav.existsAsFile())
            {
                marker.deleteFile();
                continue;
            }
            // Grabación en marcha en otra ventana del programa: no se toca
            if (juce::Time::getCurrentTime() - wav.getLastModificationTime() < juce::RelativeTime::seconds (15.0))
                continue;
           #if JUCE_WINDOWS
            const std::filesystem::path path (wav.getFullPathName().toWideCharPointer());
           #else
            const std::filesystem::path path (wav.getFullPathName().toStdString());
           #endif
            const auto result = media::repairWavLength (path);
            if (result == media::WavRepair::repaired || result == media::WavRepair::alreadyOk)
            {
                marker.deleteFile();
                names.add (wav.getFileName());
            }
        }
        return names;
    }

    // =====================================================================================
    void DjEngine::setTrim (int deck, double db) noexcept           { decks[static_cast<size_t> (deck)].trim.store (dbToGain (db, -100.0)); }
    void DjEngine::setFader (int deck, double level) noexcept
    {
        decks[static_cast<size_t> (deck)].fader.store (static_cast<float> (juce::jlimit (0.0, 1.0, std::isfinite (level) ? level : 0.0)));
    }
    void DjEngine::setCue (int deck, bool on) noexcept              { decks[static_cast<size_t> (deck)].cue.store (on); }

    void DjEngine::setEq (int deck, double lowDb, double midDb, double highDb) noexcept
    {
        auto& d = decks[static_cast<size_t> (deck)];
        d.eqLow.store (lowDb);
        d.eqMid.store (midDb);
        d.eqHigh.store (highDb);
        d.eqDirty.store (true);
    }

    void DjEngine::setFilter (int deck, double amount) noexcept
    {
        auto& d = decks[static_cast<size_t> (deck)];
        d.filter.store (amount);
        d.eqDirty.store (true);
    }

    void DjEngine::setTempo (int deck, double ratio, bool keyLock) noexcept
    {
        auto& d = decks[static_cast<size_t> (deck)];
        d.tempo.store (juce::jlimit (0.5, 2.0, std::isfinite (ratio) ? ratio : 1.0));
        d.keyLock.store (keyLock);
        d.tempoDirty.store (true);
    }

    void DjEngine::setNudge (int deck, double factor) noexcept
    {
        auto& d = decks[static_cast<size_t> (deck)];
        d.nudge.store (juce::jlimit (0.9, 1.1, std::isfinite (factor) ? factor : 1.0));
        d.tempoDirty.store (true);
    }

    // --- Efectos --------------------------------------------------------------------------
    void DjEngine::setFxUnit (int unit, FxType type, bool on, double amount, double beats) noexcept
    {
        auto& f = units[static_cast<size_t> (juce::jlimit (0, numFxUnits - 1, unit))];
        f.type.store (juce::jlimit (0, dsp::DjBeatFx::numTypes - 1, static_cast<int> (type)));
        f.on.store (on);
        f.amount.store (static_cast<float> (juce::jlimit (0.0, 1.0, std::isfinite (amount) ? amount : 0.0)));
        f.beats.store (juce::jlimit (0.0625, 32.0, std::isfinite (beats) ? beats : 1.0));
    }

    void DjEngine::setFxAssign (int unit, int target, bool on) noexcept
    {
        auto& f = units[static_cast<size_t> (juce::jlimit (0, numFxUnits - 1, unit))];
        const int bit = 1 << juce::jlimit (0, masterTarget, target);
        if (on)
            f.assign.fetch_or (bit);
        else
            f.assign.fetch_and (~bit);
    }

    void DjEngine::setPadFx (int deck, FxType type, bool on, double amount, double beats) noexcept
    {
        auto& f = decks[static_cast<size_t> (deck)].padFx;
        f.type.store (juce::jlimit (0, dsp::DjBeatFx::numTypes - 1, static_cast<int> (type)));
        f.amount.store (static_cast<float> (juce::jlimit (0.0, 1.0, std::isfinite (amount) ? amount : 0.0)));
        f.beats.store (juce::jlimit (0.0625, 32.0, std::isfinite (beats) ? beats : 1.0));
        f.on.store (on);
    }

    void DjEngine::runFx (FxInstance& f, const FxControl& c, bool assigned, float* l, float* r, int n, double beatMs, double beat) noexcept
    {
        const auto type = static_cast<FxType> (c.type.load());
        const bool on = assigned && c.on.load() && type != FxType::none;
        // Apagado: se deja acabar la cola (12 s dan para el eco más largo) y luego ya no gasta procesador
        f.idle = on ? 0.0 : f.idle + n / sampleRate;
        const double tail = dsp::DjBeatFx::hasTail (type) ? 12.0 : 0.5;
        if (type == FxType::none || f.idle > tail + 1.0)
            return;
        dsp::DjBeatFx::Settings settings;
        settings.type = type;
        settings.on = on;
        settings.amount = c.amount.load();
        settings.beatMs = beatMs;
        settings.beats = c.beats.load();
        settings.beat = beat;
        f.fx.process (l, r, n, settings);
        if (f.idle > tail)
        {
            f.fx.reset();
            f.idle = 1e9;
        }
    }

    // --- Rejilla y sincronía -----------------------------------------------------------------
    void DjEngine::setGrid (int deck, std::vector<double> beats, double bpm)
    {
        std::unique_ptr<Grid> g;
        if (beats.size() >= 2 && bpm > 0.0)
        {
            g = std::make_unique<Grid>();
            g->beats = std::move (beats);
            g->bpm = bpm;
        }
        decks[static_cast<size_t> (deck)].grid.publish (std::move (g));
    }

    void DjEngine::setSync (int deck, bool on) noexcept
    {
        auto& d = decks[static_cast<size_t> (deck)];
        d.sync.store (on);
        d.tempoDirty.store (true);
    }

    /** Pulso y duración del pulso de un plato al empezar el bloque. */
    void DjEngine::updateBeats (Deck& d) noexcept
    {
        const RtPublisher<Grid>::Reader g (d.grid);
        const double tempoNow = std::max (0.05, d.player.getTempo() * d.player.getSpeed());
        d.beat = -1.0;
        d.beatMs = 500.0;
        d.songBpm = 0.0;
        if (! g)
        {
            d.beatNow.store (-1.0);
            return;
        }
        const auto& b = g->beats;
        const double at = d.player.getPosition();
        const auto it = std::upper_bound (b.begin(), b.end(), at);
        const auto k = static_cast<size_t> (std::clamp<std::ptrdiff_t> (it - b.begin() - 1, 0, static_cast<std::ptrdiff_t> (b.size()) - 2));
        const double length = std::max (0.05, b[k + 1] - b[k]);
        d.beat = std::max (0.0, static_cast<double> (k) + (at - b[k]) / length);
        // Tempo de los ocho pulsos de alrededor: vale para una rejilla recta y para una que se mueve
        const size_t from = k > 4 ? k - 4 : 0, to = std::min (b.size() - 1, k + 4);
        d.songBpm = to > from && b[to] > b[from] ? juce::jlimit (0.8 * g->bpm, 1.25 * g->bpm, 60.0 * static_cast<double> (to - from) / (b[to] - b[from])) : g->bpm;
        d.beatMs = 60000.0 / d.songBpm / tempoNow;
        d.beatNow.store (d.beat);
    }

    void DjEngine::updateSync() noexcept
    {
        for (auto& d : decks)
            updateBeats (d);
        const int m = syncMaster.load();
        const auto* master_ = m >= 0 && m < numDecks ? &decks[static_cast<size_t> (m)] : nullptr;
        double masterBpm = 0.0;
        if (master_ != nullptr && master_->beat >= 0.0)
            masterBpm = 60000.0 / master_->beatMs;
        for (int i = 0; i < numDecks; ++i)
        {
            auto& d = decks[static_cast<size_t> (i)];
            double follow = 0.0, correction = 1.0;
            if (d.sync.load() && i != m && masterBpm > 0.0 && d.beat >= 0.0)
            {
                const double own = d.songBpm;
                if (own > 0.0)
                {
                    // Al doble o a la mitad si queda más cerca (un tema a 87 con otro a 174)
                    double ratio = masterBpm / own;
                    double beatsPerMaster = 1.0;
                    while (ratio > 1.42) { ratio *= 0.5; beatsPerMaster *= 0.5; }
                    while (ratio < 0.70) { ratio *= 2.0; beatsPerMaster *= 2.0; }
                    follow = ratio;
                    // Fase: solo con los dos sonando, sin mano en el plato y sin empujón
                    const bool free = d.player.isPlaying() && master_->player.isPlaying() && ! d.player.isVinyl()
                                      && ! master_->player.isVinyl() && std::abs (d.nudge.load() - 1.0) < 1e-9;
                    if (free)
                    {
                        const double step = std::max (1.0, 1.0 / beatsPerMaster);
                        double error = (master_->beat - d.beat / beatsPerMaster) / step;      // en pulsos del más lento
                        error -= std::round (error);
                        const double ms = error * step * master_->beatMs;
                        if (! d.correcting && std::abs (ms) > 6.0)
                            d.correcting = true;
                        if (d.correcting && std::abs (ms) < 1.5)
                            d.correcting = false;
                        if (d.correcting)
                            correction = 1.0 + juce::jlimit (-0.03, 0.03, ms / 400.0);
                    }
                    else
                        d.correcting = false;
                }
            }
            if (std::abs (follow - d.follow) > 1e-9 || std::abs (correction - d.correction) > 1e-9)
            {
                d.follow = follow;
                d.correction = correction;
                d.tempoDirty.store (true);
            }
        }
    }

    // --- Muestras, micrófono y cabina ------------------------------------------------------------
    void DjEngine::setSamplerDb (double db) noexcept { samplerGain.store (dbToGain (db)); }
    void DjEngine::setMicDb (double db) noexcept     { micGain.store (dbToGain (db)); }
    void DjEngine::setMicEq (double lowDb, double midDb, double highDb) noexcept
    {
        micLow.store (lowDb);
        micMid.store (midDb);
        micHigh.store (highDb);
        micDirty.store (true);
    }
    void DjEngine::setBooth (bool on, double db) noexcept
    {
        boothOn.store (on);
        boothGain.store (dbToGain (db));
    }

    /** Deja en 'mic' lo que entra (ya ecualizado) y calcula cuánto baja la música al hablar. */
    void DjEngine::processMic (const float* const* inputs, int numInputs, int n) noexcept
    {
        const int channel = micInput.load();
        const float* in = inputs != nullptr && channel >= 0 && channel < numInputs ? inputs[channel] : nullptr;
        mic.clear (0, n);
        const float target = in != nullptr ? micGain.load() : 0.0f;
        if (micDirty.exchange (false))
            micEq.setGains (micLow.load(), micMid.load(), micHigh.load());
        if (in != nullptr)
        {
            mic.copyFrom (0, 0, in, n);
            mic.copyFrom (1, 0, in, n);
            micEq.process (mic.getWritePointer (0), mic.getWritePointer (1), n);
            rampGain (mic, n, micGainNow, target);
        }
        micGainNow = target;
        const float peak = mic.getMagnitude (0, 0, n);
        if (peak > micPeak.load())
            micPeak.store (peak);
        // Voz por encima de -34 dB: la música baja enseguida y vuelve sin prisa
        const auto release = static_cast<float> (std::exp (-n / (0.5 * sampleRate)));
        micEnvelope = std::max (peak, micEnvelope * release);
    }

    void DjEngine::setKeyShift (int deck, int semitones) noexcept
    {
        auto& d = decks[static_cast<size_t> (deck)];
        d.keyShift.store (juce::jlimit (-6, 6, semitones));
        d.tempoDirty.store (true);
    }

    void DjEngine::setPerformanceGain (int deck, double gain) noexcept
    {
        decks[static_cast<size_t> (deck)].perfGain.store (static_cast<float> (juce::jlimit (0.0, 1.0, std::isfinite (gain) ? gain : 1.0)));
    }

    void DjEngine::applyTempo (Deck& d) noexcept
    {
        d.player.setPitch (static_cast<double> (d.keyShift.load()));
        const double base = d.follow > 0.0 ? d.follow : d.tempo.load();
        const double ratio = juce::jlimit (0.5, 2.0, base * d.correction * d.nudge.load());
        d.effective.store (base);
        if (d.keyLock.load())
        {
            // Bloqueo de tono: cambia el tempo con el estirador; con 100 % y sin cambio de tono suena directo
            d.player.setSpeed (1.0);
            d.player.setTempo (ratio);
        }
        else
        {
            // Como un vinilo: más rápido y más agudo (remuestreo directo, sin estirador)
            d.player.setTempo (1.0);
            d.player.setSpeed (ratio);
        }
    }

    void DjEngine::setCrossfader (double position) noexcept
    {
        crossfader.store (static_cast<float> (juce::jlimit (-1.0, 1.0, std::isfinite (position) ? position : 0.0)));
    }

    void DjEngine::setMasterDb (double db) noexcept   { masterGain.store (dbToGain (db)); }
    void DjEngine::setCueDb (double db) noexcept      { cueGain.store (dbToGain (db)); }
    void DjEngine::setCueMix (double mix) noexcept
    {
        cueMixValue.store (static_cast<float> (juce::jlimit (0.0, 1.0, std::isfinite (mix) ? mix : 0.5)));
    }

    std::array<float, 2> DjEngine::crossfaderGains (double position, bool sharp) noexcept
    {
        position = juce::jlimit (-1.0, 1.0, position);
        if (sharp)
        {
            // Corte rápido (para scratch): cada lado suena entero hasta casi el otro extremo
            return { static_cast<float> (juce::jlimit (0.0, 1.0, (1.0 - position) / 0.1)),
                     static_cast<float> (juce::jlimit (0.0, 1.0, (1.0 + position) / 0.1)) };
        }
        // Potencia constante: el volumen total no baja en el centro
        const double angle = (position + 1.0) * 0.25 * juce::MathConstants<double>::pi;
        return { static_cast<float> (std::cos (angle)), static_cast<float> (std::sin (angle)) };
    }

    // =====================================================================================
    juce::String DjEngine::startRecording (const juce::File& wavFile)
    {
        if (isRecording())
            return u ("Ya se está grabando.");
        if (sampleRate <= 0.0)
            return u ("No hay dispositivo de audio activo.");
        if (! wavFile.getParentDirectory().createDirectory())
            return u ("No se puede crear la carpeta ") + wavFile.getParentDirectory().getFullPathName();
        wavFile.deleteFile();
        std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (wavFile);
        if (auto* fos = dynamic_cast<juce::FileOutputStream*> (stream.get()); fos == nullptr || fos->failedToOpen())
            return u ("No se puede escribir en ") + wavFile.getFullPathName();
        juce::WavAudioFormat wav;
        auto writer = wav.createWriterFor (stream, juce::AudioFormatWriterOptions{}.withSampleRate (sampleRate)
                                                       .withNumChannels (2).withBitsPerSample (24));
        if (writer == nullptr)
            return u ("No se puede crear el WAV.");
        // Marca de «grabando»: si el programa se cierra a mitad, al volver se repara el archivo
        recordingMarker (wavFile).replaceWithText ("AudioMasterTool");
        if (! writerThread.isThreadRunning())
            writerThread.startThread();
        // Unos 6 s de margen por si el disco va lento
        recorderOwner = std::make_unique<juce::AudioFormatWriter::ThreadedWriter> (writer.release(), writerThread,
                                                                                    static_cast<int> (sampleRate * 6.0));
        // Cabecera al día cada segundo: un cierre inesperado pierde como mucho ese segundo
        recorderOwner->setFlushInterval (std::max (1, static_cast<int> (sampleRate)));
        interrupted.store (false);
        stopWriting.store (false);
        recordedSamples.store (0);
        dropped.store (0);
        recordingRate.store (sampleRate);
        currentRecording = wavFile;
        recorder.store (recorderOwner.get(), std::memory_order_seq_cst);
        return {};
    }

    void DjEngine::stopRecording()
    {
        if (recorder.exchange (nullptr, std::memory_order_seq_cst) == nullptr)
            return;
        while (recorderBusy.load (std::memory_order_seq_cst))
            juce::Thread::yield();
        recorderOwner.reset();     // escribe lo pendiente y cierra el archivo
        recordingMarker (currentRecording).deleteFile();
    }

    double DjEngine::recordedSeconds() const noexcept
    {
        const double sr = recordingRate.load();
        return sr > 0.0 ? static_cast<double> (recordedSamples.load()) / sr : 0.0;
    }

    // =====================================================================================
    void DjEngine::process (float* const* outputs, int numOutputs, int n, const float* const* inputs, int numInputs) noexcept
    {
        if (n <= 0 || n > maxChunk || sampleRate <= 0.0)
            return;
        master.clear (0, n);
        cueBus.clear (0, n);
        bool anyCue = false;
        const auto cross = crossfaderGains (crossfader.load(), crossSharp.load());
        const auto color = static_cast<ColorType> (colorType.load());
        const bool colorChanged = colorDirty.exchange (false);
        updateSync();
        const auto addToCue = [this, &anyCue, n] (const juce::AudioBuffer<float>& b, float gain)
        {
            anyCue = true;
            cueBus.addFrom (0, 0, b, 0, 0, n, gain);
            cueBus.addFrom (1, 0, b, 1, 0, n, gain);
        };

        for (size_t i = 0; i < decks.size(); ++i)
        {
            auto& d = decks[i];
            if (d.tempoDirty.exchange (false))
                applyTempo (d);
            if (d.eqDirty.exchange (false) || colorChanged)
            {
                d.eq.setGains (d.eqLow.load(), d.eqMid.load(), d.eqHigh.load());
                d.eq.setFilter (color == ColorType::filter ? d.filter.load() : 0.0);
            }
            float* l = d.buffer.getWritePointer (0);
            float* r = d.buffer.getWritePointer (1);
            d.player.process (l, r, n);
            const float trim = d.trim.load();
            if (std::abs (trim - 1.0f) > 1e-6f)
            {
                juce::FloatVectorOperations::multiply (l, trim, n);
                juce::FloatVectorOperations::multiply (r, trim, n);
            }
            d.eq.process (l, r, n);
            d.color.process (l, r, n, color, static_cast<float> (d.filter.load()), d.beatMs);
            const float peak = std::max (d.buffer.getMagnitude (0, 0, n), d.buffer.getMagnitude (1, 0, n));
            if (peak > d.peak.load())
                d.peak.store (peak);
            const bool toCue = d.cue.load();
            if (toCue)
                addToCue (d.buffer, 1.0f);
            const auto side = static_cast<Side> (d.side.load());
            const float cg = side == Side::left ? cross[0] : side == Side::right ? cross[1] : 1.0f;
            const float target = d.fader.load() * cg * d.perfGain.load();
            rampGain (d.buffer, n, d.gainNow, target);
            d.gainNow = target;
            // Efectos después del fader: el eco y la reverb siguen sonando al cerrar el canal. Lo que añaden se oye
            // también por los auriculares si el canal tiene CUE.
            if (toCue)
                addToCue (d.buffer, -1.0f);
            runFx (d.pad, d.padFx, true, l, r, n, d.beatMs, d.beat);
            for (auto& unit : units)
                runFx (unit.targets[i], unit, ((unit.assign.load() >> i) & 1) != 0, l, r, n, d.beatMs, d.beat);
            if (toCue)
                addToCue (d.buffer, 1.0f);
            master.addFrom (0, 0, d.buffer, 0, 0, n);
            master.addFrom (1, 0, d.buffer, 1, 0, n);
        }

        // Muestras
        scratch.clear (0, n);
        sampler.process (scratch.getWritePointer (0), scratch.getWritePointer (1), n);
        const float sg = samplerGain.load();
        if (samplerCue.load())
            addToCue (scratch, sg);
        rampGain (scratch, n, samplerNow, sg);
        samplerNow = sg;
        master.addFrom (0, 0, scratch, 0, 0, n);
        master.addFrom (1, 0, scratch, 1, 0, n);

        // Unidades de efectos asignadas al máster: van con el pulso del plato maestro
        {
            const int m = syncMaster.load();
            const auto& lead = decks[static_cast<size_t> (m >= 0 && m < numDecks ? m : 0)];
            for (auto& unit : units)
                runFx (unit.targets[masterTarget], unit, ((unit.assign.load() >> masterTarget) & 1) != 0,
                       master.getWritePointer (0), master.getWritePointer (1), n, lead.beatMs, lead.beat);
        }

        // Preescucha de la lista: solo por los auriculares
        preview.process (scratch.getWritePointer (0), scratch.getWritePointer (1), n);
        if (preview.isPlaying())
            addToCue (scratch, 1.0f);

        // Micrófono, con la música más baja al hablar
        processMic (inputs, numInputs, n);
        const auto duck = static_cast<float> (micEnvelope > 0.02f ? std::pow (10.0, -talkoverDb.load() / 20.0) : 1.0);
        const auto duckGlide = static_cast<float> (1.0 - std::exp (-n / ((duck < duckNow ? 0.03 : 0.35) * sampleRate)));
        const float duckEnd = duckNow + (duck - duckNow) * duckGlide;
        if (duckNow < 0.9999f || duckEnd < 0.9999f)
            rampGain (master, n, duckNow, duckEnd);
        duckNow = duckEnd > 0.9999f ? 1.0f : duckEnd;
        const bool useBooth = boothOn.load() && numOutputs >= 6;
        if (useBooth)
        {
            const float bg = boothGain.load();
            for (int c = 0; c < 2; ++c)
                for (int i = 0; i < n; ++i)
                    booth.setSample (c, i, juce::jlimit (-1.0f, 1.0f, bg * master.getSample (c, i)));
        }
        master.addFrom (0, 0, mic, 0, 0, n);
        master.addFrom (1, 0, mic, 1, 0, n);

        const float mg = masterGain.load();
        rampGain (master, n, masterNow, mg);
        masterNow = mg;
        if (master.getMagnitude (0, n) > 1.0f)
            limiterHits.fetch_add (1);
        if (limiterOn.load() && limiter != nullptr)
            limiter->process (master.getWritePointer (0), master.getWritePointer (1), n);
        for (int c = 0; c < 2; ++c)
        {
            const float p = master.getMagnitude (c, 0, n);
            if (p > masterPeak[static_cast<size_t> (c)].load())
                masterPeak[static_cast<size_t> (c)].store (p);
        }

        // Grabación de la sesión (lo que sale por el máster)
        recorderBusy.store (true, std::memory_order_seq_cst);
        if (auto* w = recorder.load (std::memory_order_seq_cst); w != nullptr && ! stopWriting.load())
        {
            const float* channels[2] = { master.getReadPointer (0), master.getReadPointer (1) };
            if (w->write (channels, n))
                recordedSamples.fetch_add (n);
            else
                dropped.fetch_add (1);
        }
        recorderBusy.store (false, std::memory_order_seq_cst);

        // Auriculares: lo que tiene CUE se retrasa lo mismo que el limitador del máster
        const int delay = (limiterOn.load() && limiter != nullptr) ? juce::jlimit (0, cueDelay.getNumSamples() - 1, limiter->latencySamples()) : 0;
        if (anyCue || delay > 0)
        {
            const int size = cueDelay.getNumSamples();
            for (int c = 0; c < 2; ++c)
            {
                float* line = cueDelay.getWritePointer (c);
                float* bus = cueBus.getWritePointer (c);
                int w = cueDelayWrite;
                for (int i = 0; i < n; ++i)
                {
                    line[w] = bus[i];
                    int rd = w - delay;
                    if (rd < 0) rd += size;
                    bus[i] = line[rd];
                    if (++w == size) w = 0;
                }
            }
            cueDelayWrite = (cueDelayWrite + n) % size;
            anyCue = true;
        }

        if (useBooth)
            for (int c = 0; c < 2; ++c)
                if (outputs[4 + c] != nullptr)
                    juce::FloatVectorOperations::add (outputs[4 + c], booth.getReadPointer (c), n);

        // Auriculares: mezcla de lo que tiene CUE y del máster
        const float mix = cueMixValue.load(), cg = cueGain.load();
        auto cueSample = [&] (int c, int i)
        {
            const float pre = anyCue ? cueBus.getSample (c, i) : 0.0f;
            return cg * ((1.0f - mix) * pre + mix * master.getSample (c, i));
        };
        auto out = [&] (int c) -> float* { return c < numOutputs ? outputs[c] : nullptr; };
        if (cueMode.load() == 1)
        {
            // Dividido: máster en mono por la izquierda y auriculares en mono por la derecha
            if (auto* o = out (0))
                for (int i = 0; i < n; ++i)
                    o[i] += 0.5f * (master.getSample (0, i) + master.getSample (1, i));
            if (auto* o = out (1))
                for (int i = 0; i < n; ++i)
                    o[i] += 0.5f * (cueSample (0, i) + cueSample (1, i));
            return;
        }
        if (numOutputs == 1 && out (0) != nullptr)
        {
            juce::FloatVectorOperations::addWithMultiply (outputs[0], master.getReadPointer (0), 0.5f, n);
            juce::FloatVectorOperations::addWithMultiply (outputs[0], master.getReadPointer (1), 0.5f, n);
            return;
        }
        if (auto* o = out (0)) juce::FloatVectorOperations::add (o, master.getReadPointer (0), n);
        if (auto* o = out (1)) juce::FloatVectorOperations::add (o, master.getReadPointer (1), n);
        for (int c = 0; c < 2; ++c)
            if (auto* o = out (2 + c))
                for (int i = 0; i < n; ++i)
                    o[i] += cueSample (c, i);
    }
}
