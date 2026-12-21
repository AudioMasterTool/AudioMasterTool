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

    const char* DjEngine::fxName (FxType t) noexcept
    {
        switch (t)
        {
            case FxType::echo:     return "Eco";
            case FxType::pingPong: return "Eco ping-pong";
            case FxType::reverb:   return "Reverb";
            case FxType::flanger:  return "Flanger";
            case FxType::phaser:   return "Phaser";
            case FxType::crush:    return "Lo-fi";
            case FxType::none: case FxType::count: break;
        }
        return "Sin efecto";
    }

    namespace
    {
        bool isSendFx (int type) noexcept
        {
            return type == static_cast<int> (DjEngine::FxType::echo) || type == static_cast<int> (DjEngine::FxType::pingPong)
                   || type == static_cast<int> (DjEngine::FxType::reverb);
        }

        void setParam (dsp::fx::Effect& e, const char* id, float v) noexcept
        {
            const int i = e.paramIndex (id);
            if (i >= 0)
                e.setParam (i, v);
        }
    }

    DjEngine::DjEngine()
    {
        for (auto& d : decks)
        {
            using T = FxType;
            d.fx[static_cast<size_t> (T::echo)] = dsp::fx::createEffect ("delay");
            d.fx[static_cast<size_t> (T::pingPong)] = dsp::fx::createEffect ("delay");
            d.fx[static_cast<size_t> (T::reverb)] = dsp::fx::createEffect ("reverb");
            d.fx[static_cast<size_t> (T::flanger)] = dsp::fx::createEffect ("flanger");
            d.fx[static_cast<size_t> (T::phaser)] = dsp::fx::createEffect ("phaser");
            d.fx[static_cast<size_t> (T::crush)] = dsp::fx::createEffect ("lofi");
            // En envío: 100 % procesado (lo seco ya va por el canal)
            for (auto t : { T::echo, T::pingPong })
                if (auto& e = d.fx[static_cast<size_t> (t)])
                {
                    setParam (*e, "mix", 1.0f);
                    setParam (*e, "feedback", 0.55f);
                    setParam (*e, "tone", 0.55f);
                    setParam (*e, "pingpong", t == T::pingPong ? 1.0f : 0.0f);
                }
            if (auto& e = d.fx[static_cast<size_t> (T::reverb)])
            {
                setParam (*e, "mix", 1.0f);
                setParam (*e, "size", 0.82f);
                setParam (*e, "damping", 0.45f);
            }
            if (auto& e = d.fx[static_cast<size_t> (T::flanger)])
            {
                setParam (*e, "rate", 0.12f);
                setParam (*e, "feedback", 0.6f);
            }
            if (auto& e = d.fx[static_cast<size_t> (T::crush)])
            {
                setParam (*e, "bits", 6.0f);
                setParam (*e, "rate", 6000.0f);
            }
        }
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
        }
        for (auto& d : decks)
            for (auto& e : d.fx)
                if (e != nullptr)
                {
                    e->prepare (sr, maxChunk);
                    e->reset();
                }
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

    void DjEngine::setFx (int deck, FxType type) noexcept
    {
        const int t = juce::jlimit (0, numFxTypes - 1, static_cast<int> (type));
        decks[static_cast<size_t> (deck)].fxType.store (t);
    }

    void DjEngine::setFxAmount (int deck, double amount) noexcept
    {
        decks[static_cast<size_t> (deck)].fxAmount.store (static_cast<float> (juce::jlimit (0.0, 1.0, std::isfinite (amount) ? amount : 0.0)));
    }

    void DjEngine::setFxTime (int deck, double ms) noexcept
    {
        decks[static_cast<size_t> (deck)].fxTimeMs.store (static_cast<float> (juce::jlimit (20.0, 2000.0, std::isfinite (ms) ? ms : 469.0)));
    }

    void DjEngine::processFx (Deck& d, int n, bool toCue) noexcept
    {
        const int wanted = d.fxType.load();
        if (wanted != d.fxActive)
        {
            // Cambio de efecto: el nuevo empieza limpio
            d.fxActive = wanted;
            if (auto& e = d.fx[static_cast<size_t> (wanted)])
                e->reset();
            d.fxAmountNow = 0.0f;
        }
        auto* e = d.fx[static_cast<size_t> (d.fxActive)].get();
        if (e == nullptr)
            return;
        const float amount = d.fxAmount.load();
        float* l = d.buffer.getWritePointer (0);
        float* r = d.buffer.getWritePointer (1);
        if (isSendFx (d.fxActive))
        {
            if (d.fxActive != static_cast<int> (FxType::reverb))
                setParam (*e, "time", d.fxTimeMs.load());
            // Envío: entra la señal por la cantidad; la cola sale entera aunque la cantidad baje
            float* fl = d.fxBuffer.getWritePointer (0);
            float* fr = d.fxBuffer.getWritePointer (1);
            juce::FloatVectorOperations::copy (fl, l, n);
            juce::FloatVectorOperations::copy (fr, r, n);
            d.fxBuffer.applyGainRamp (0, 0, n, d.fxAmountNow, amount);
            d.fxBuffer.applyGainRamp (1, 0, n, d.fxAmountNow, amount);
            d.fxAmountNow = amount;
            d.fxDry.copyFrom (0, 0, d.fxBuffer, 0, 0, n);
            d.fxDry.copyFrom (1, 0, d.fxBuffer, 1, 0, n);
            e->process (fl, fr, n);
            // Los efectos incluidos devuelven seco + procesado: se quita la parte seca
            // (el eco suma la entrada entera; la reverb, la mitad con la mezcla al 100 %)
            const float dry = d.fxActive == static_cast<int> (FxType::reverb) ? 0.5f : 1.0f;
            juce::FloatVectorOperations::addWithMultiply (fl, d.fxDry.getReadPointer (0), -dry, n);
            juce::FloatVectorOperations::addWithMultiply (fr, d.fxDry.getReadPointer (1), -dry, n);
            master.addFrom (0, 0, d.fxBuffer, 0, 0, n);
            master.addFrom (1, 0, d.fxBuffer, 1, 0, n);
            if (toCue)
            {
                cueBus.addFrom (0, 0, d.fxBuffer, 0, 0, n);
                cueBus.addFrom (1, 0, d.fxBuffer, 1, 0, n);
            }
            return;
        }
        // Inserción: la cantidad es la mezcla; sin cantidad no se procesa
        if (amount <= 0.0005f && d.fxAmountNow <= 0.0005f)
        {
            d.fxAmountNow = 0.0f;
            return;
        }
        setParam (*e, "mix", amount);
        d.fxAmountNow = amount;
        e->process (l, r, n);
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
        const double ratio = juce::jlimit (0.5, 2.0, d.tempo.load() * d.nudge.load());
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
    void DjEngine::process (float* const* outputs, int numOutputs, int n) noexcept
    {
        if (n <= 0 || n > maxChunk || sampleRate <= 0.0)
            return;
        master.clear (0, n);
        cueBus.clear (0, n);
        bool anyCue = false;
        const auto cross = crossfaderGains (crossfader.load(), crossSharp.load());

        for (size_t i = 0; i < decks.size(); ++i)
        {
            auto& d = decks[i];
            if (d.tempoDirty.exchange (false))
                applyTempo (d);
            if (d.eqDirty.exchange (false))
            {
                d.eq.setGains (d.eqLow.load(), d.eqMid.load(), d.eqHigh.load());
                d.eq.setFilter (d.filter.load());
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
            const float peak = std::max (d.buffer.getMagnitude (0, 0, n), d.buffer.getMagnitude (1, 0, n));
            if (peak > d.peak.load())
                d.peak.store (peak);
            if (d.cue.load())
            {
                anyCue = true;
                cueBus.addFrom (0, 0, d.buffer, 0, 0, n);
                cueBus.addFrom (1, 0, d.buffer, 1, 0, n);
            }
            const float target = d.fader.load() * cross[i] * d.perfGain.load();
            rampGain (d.buffer, n, d.gainNow, target);
            d.gainNow = target;
            // Efectos después del fader: el eco y la reverb siguen sonando al cerrar el canal
            processFx (d, n, d.cue.load());
            master.addFrom (0, 0, d.buffer, 0, 0, n);
            master.addFrom (1, 0, d.buffer, 1, 0, n);
        }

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
