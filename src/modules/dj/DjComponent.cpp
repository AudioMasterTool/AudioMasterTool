#include "modules/dj/DjModule.h"

// Lógica de la mesa: transporte, sincronía, bucles, pads, efectos, pistas, muestras, grabación y biblioteca

#include "core/Paths.h"
#include "dsp/BeatTracker.h"
#include "dsp/SongAnalysis.h"
#include "practice/TrackLoader.h"
#include "separation/ModelStore.h"
#include "separation/StemSeparator.h"

#include <algorithm>
#include <cmath>

namespace amt::modules
{
    using namespace djui;

    namespace
    {
        const double autoLoopSizes[8] = { 0.25, 0.5, 1.0, 2.0, 4.0, 8.0, 16.0, 32.0 };
        const double rollSizes[8] = { 0.0625, 0.125, 0.25, 0.5, 0.75, 1.0, 2.0, 4.0 };
        const double jumpSizes[8] = { -1.0, -4.0, -8.0, -16.0, 1.0, 4.0, 8.0, 16.0 };
        constexpr int sliceBeats = 8;
        struct PadFxPreset { dsp::DjBeatFx::Type type; double beats, amount; };
        const PadFxPreset padFxPresets[8] = {
            { dsp::DjBeatFx::Type::echo, 0.75, 0.7 }, { dsp::DjBeatFx::Type::lowCutEcho, 0.5, 0.8 }, { dsp::DjBeatFx::Type::reverb, 1.0, 0.7 }, { dsp::DjBeatFx::Type::trans, 0.25, 1.0 },
            { dsp::DjBeatFx::Type::roll, 0.25, 1.0 }, { dsp::DjBeatFx::Type::filter, 4.0, 1.0 }, { dsp::DjBeatFx::Type::flanger, 4.0, 0.9 }, { dsp::DjBeatFx::Type::spiral, 0.5, 0.8 } };
        // Orden de los pads -> pista del separador (batería, bajo, otros, voz)
        const int stemSource[4] = { separation::vocals, separation::drums, separation::bass, separation::other };
        const char* stemNames[4] = { "Voz", "Batería", "Bajo", "Otros" };
        const char* stemFiles[4] = { "voz.flac", "bateria.flac", "bajo.flac", "otros.flac" };

        /** Tempo de una base por su duración: el número de pulsos (potencia de dos) que lo deja entre 80 y 160. */
        double guessLoopBpm (double seconds)
        {
            if (! (seconds > 0.2))
                return 0.0;
            for (int beats = 1; beats <= 512; beats *= 2)
                if (const double bpm = 60.0 * beats / seconds; bpm >= 80.0)
                    return bpm < 160.0 ? bpm : 0.0;
            return 0.0;
        }
    }

    // =====================================================================================
    DjComponent::DjComponent (AudioEngine& e, DeviceHub& dh, juce::PropertiesFile& s)
        : engine (e), devices (dh), dj (e.getDj()), settings (s)
    {
        setWantsKeyboardFocus (true);
        library.loadTracks (tracksFile());
        library.loadLists (listsFile());
        moveClock = std::make_unique<MoveClock> (*this);
        autoMix = std::make_unique<AutoMix>();
        mixStyle = static_cast<MixStyle> (juce::jlimit (0, static_cast<int> (MixStyle::count) - 1, settings.getIntValue (Keys::mixStyle, 0)));
        visibleDecks = settings.getIntValue (Keys::decks, 2) == 4 ? 4 : 2;
        quantize = settings.getBoolValue (Keys::quantize, true);
        for (auto& st : state)
            st = std::make_unique<DeckState>();
        // De entrada, la unidad 1 con un eco para A y C, y la 2 con una reverb para B y D
        fxUnits[0].type = static_cast<int> (dsp::DjBeatFx::Type::echo);
        fxUnits[0].beatIndex = 3;
        fxUnits[0].assigned = { true, false, true, false, false };
        fxUnits[1].type = static_cast<int> (dsp::DjBeatFx::Type::reverb);
        fxUnits[1].assigned = { false, true, false, true, false };

        mixer = std::make_unique<MixerView> (*this);
        toolbar = std::make_unique<Toolbar> (*this);
        waves = std::make_unique<WaveStack> (*this);
        fxPanel = std::make_unique<FxPanel> (*this);
        samplerPanel = std::make_unique<SamplerPanel> (*this);
        micPanel = std::make_unique<MicPanel> (*this);
        for (int d = 0; d < numDecks; ++d)
        {
            deckViews[static_cast<size_t> (d)] = std::make_unique<DeckView> (*this, d);
            addChildComponent (*deckViews[static_cast<size_t> (d)]);
            dj.setSync (d, false);
            applyTempo (d);
        }
        dj.setSyncMaster (-1);
        libraryView = std::make_unique<LibraryView> (*this);
        for (auto* c : std::initializer_list<juce::Component*> { toolbar.get(), waves.get(), mixer.get(), libraryView.get() })
            addAndMakeVisible (*c);
        for (auto* c : std::initializer_list<juce::Component*> { fxPanel.get(), samplerPanel.get(), micPanel.get() })
            addChildComponent (*c);
        for (int k = 0; k < dj::DjEngine::numFxUnits; ++k)
            setFxUnit (k, fxUnits[static_cast<size_t> (k)]);
        updateHardware();
        loadSampler();

        loadMidiMaps();
        controllerNames = juce::StringArray::fromLines (settings.getValue (Keys::controllers));
        controllerNames.removeEmptyStrings();
        devices.setControllerDevices (controllerNames);
        midiPoll = std::make_unique<MidiPoll> (*this);
        refreshAll();
        startTimerHz (30);

        // Sesiones que se cortaron (el programa se cerró grabando): se reparan para que se puedan abrir
        const auto recovered = dj::DjEngine::recoverInterruptedRecordings (recordingsFolder());
        if (! recovered.isEmpty())
            showMessage (u ("Se ha recuperado una sesión que se cortó al cerrarse el programa: ") + recovered.joinIntoString (", "));
    }

    DjComponent::~DjComponent()
    {
        *alive = false;
        stopTimer();
        moveClock->stopTimer();
        midiPoll = nullptr;
        if (dj.isRecording())
            stopRecording();
        for (int d = 0; d < numDecks; ++d)
            storeCues (d);
        saveSampler();
        saveLibrary();
        if (midiWindow != nullptr)
            delete midiWindow.getComponent();
        stemsPool.removeAllJobs (true, 30000);
        analysisPool.removeAllJobs (true, 10000);
        pool.removeAllJobs (true, 10000);
        libraryView = nullptr;
        dj.setSyncMaster (-1);
        dj.setMicInput (-1);
        dj.setBooth (false, 0.0);
        dj.previewPlayer().pause();
        dj.previewPlayer().setTrack (nullptr).reset();
        for (int i = 0; i < dj::DjSampler::numSlots; ++i)
            dj.getSampler().setSample (i, nullptr).reset();
        for (int k = 0; k < dj::DjEngine::numFxUnits; ++k)
            dj.setFxUnit (k, dj::DjEngine::FxType::none, false, 0.0, 1.0);
        for (int d = 0; d < numDecks; ++d)
        {
            dj.player (d).pause();
            dj.player (d).vinylEnd();
            dj.player (d).slipCancel();
            dj.setSync (d, false);
            dj.setPadFx (d, dj::DjEngine::FxType::none, false, 0.0, 1.0);
            dj.setPerformanceGain (d, 1.0);
            dj.setNudge (d, 1.0);
            dj.setGrid (d, {}, 0.0);
            dj.player (d).setTrack (nullptr).reset();
        }
    }

    void DjComponent::showMessage (const juce::String& text) { toolbar->status.setText (text, juce::dontSendNotification); }

    juce::File DjComponent::recordingsFolder() const
    {
        return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory).getChildFile ("AudioMasterTool").getChildFile ("Sesiones DJ");
    }

    const DjComponent::TrackInfo* DjComponent::getTrackInfo (int deck) const { return deckState (deck).info.get(); }

    bool DjComponent::isDeckBusy (int deck) const
    {
        const auto& st = deckState (deck);
        return st.loading || (st.info != nullptr && st.info->analysing);
    }

    void DjComponent::refreshDeck (int deck)
    {
        if (auto& v = deckViews[static_cast<size_t> (deck)]; v != nullptr)
            v->refresh();
    }
    void DjComponent::refreshAll()
    {
        for (int d = 0; d < numDecks; ++d)
            refreshDeck (d);
        toolbar->update();
        fxPanel->refresh();
        mixer->refreshAssigns();
        waves->repaint();
    }

    // =====================================================================================
    // Cargar y analizar
    // =====================================================================================
    juce::String DjComponent::loadDeck (int deck, const juce::File& file)
    {
        auto& st = deckState (deck);
        juce::String problem;
        if (st.loading)
            problem = u ("Ya se está cargando una canción en este plato.");
        else if (dj.player (deck).isPlaying())
            problem = u ("El plato ") + deckLetter (deck) + u (" está sonando: páralo antes de cargar otra canción.");
        else if (! file.existsAsFile())
            problem = u ("El archivo ya no está en su sitio: ") + file.getFullPathName();
        if (problem.isNotEmpty())
        {
            showMessage (problem);
            return problem;
        }
        storeCues (deck);
        st.loading = true;
        refreshDeck (deck);
        const auto ffmpeg = fileFromPath (settings.getValue ("converter.ffmpegFolder"));
        std::weak_ptr<bool> weak = alive;
        pool.addJob ([this, weak, deck, file, ffmpeg]
        {
            juce::String error;
            auto track = practice::loadTrack (file, ffmpeg, error, [weak] { return weak.expired(); });
            if (track == nullptr)
            {
                juce::MessageManager::callAsync ([this, weak, deck, file, error]
                {
                    if (weak.lock() == nullptr)
                        return;
                    deckState (deck).loading = false;
                    showMessage (file.getFileName() + ": " + (error.isNotEmpty() ? error : u ("No se ha podido abrir.")));
                    refreshDeck (deck);
                });
                return;
            }
            track->computePeaks();
            auto info = std::make_shared<TrackInfo>();
            info->file = file;
            info->name = file.getFileNameWithoutExtension();
            info->duration = track->lengthSeconds();
            info->sampleRate = track->sampleRate;
            info->peaks = track->peaks;
            info->peakBin = practice::Track::peakBin;
            info->wave = dj::computeBandWave (track->audio, track->sampleRate);
            info->analysing = true;
            auto shared = std::make_shared<std::unique_ptr<practice::Track>> (std::move (track));
            juce::MessageManager::callAsync ([this, weak, deck, info, shared]
            {
                if (weak.lock() == nullptr)
                    return;
                auto& s = deckState (deck);
                auto& p = dj.player (deck);
                auto& record = library.touch (info->file);
                if (record.title.isNotEmpty()) info->name = record.title;
                info->artist = record.artist;
                record.duration = info->duration;
                s.loading = false;
                s.info = info;
                s.move = Move::none;
                s.scratching = s.previewing = s.cueHeldPlay = false;
                s.slipping = s.reverse = s.censoring = false;
                s.heldPad = -1;
                s.loopOn = false;
                s.loopBeats = 0.0;
                s.loopInMark = -1.0;
                s.lastLoopA = s.lastLoopB = -1.0;
                s.loggedInRecording = s.loggedInHistory = false;
                s.heardSeconds = 0.0;
                s.keyShift = 0;
                s.stemOn = { true, true, true, true };
                s.cuePoint = juce::jlimit (0.0, info->duration, record.cue);
                s.hot = record.hot;
                s.loops = record.loops;
                for (auto& h : s.hot)
                    if (h.at > info->duration)
                        h = {};
                p.vinylEnd();
                p.slipCancel();
                dj.setPerformanceGain (deck, 1.0);
                dj.setPadFx (deck, dj::DjEngine::FxType::none, false, 0.0, 1.0);
                dj.setKeyShift (deck, 0);
                dj.setGrid (deck, {}, 0.0);
                // Para el análisis, una copia del audio: el reproductor se queda con la pista
                std::shared_ptr<const juce::AudioBuffer<float>> audio;
                if (! record.analysed)
                    audio = std::make_shared<const juce::AudioBuffer<float>> ((*shared)->audio);
                p.setTrack (std::move (*shared)).reset();
                applyTempo (deck);
                if (s.cuePoint > 0.0)
                    p.seek (s.cuePoint);
                if (record.analysed)
                {
                    info->analysing = false;
                    info->bpm = record.bpm;
                    info->beats = record.beats;
                    info->key = record.key;
                    info->camelot = record.camelot;
                    info->lufs = record.lufs;
                    if (record.mini.isEmpty())
                        record.mini = dj::miniWave (info->wave);
                    applyGrid (deck);
                    applyAutoGain (deck);
                }
                else
                    analyse (deck, info, audio);
                libraryChanged();
                if (s.padMode == PadMode::stems && stemsFolder (info->file).isDirectory())
                    requestStems (deck);
                refreshDeck (deck);
                libraryView->repaintTable();
                waves->repaint();
            });
        });
        return {};
    }

    void DjComponent::ejectDeck (int deck)
    {
        auto& st = deckState (deck);
        if (st.loading || dj.player (deck).isPlaying() || st.info == nullptr)
            return;
        storeCues (deck);
        dj.setGrid (deck, {}, 0.0);
        dj.player (deck).setTrack (nullptr).reset();
        const bool keyLock = st.keyLock, slip = st.slip;
        const auto mode = st.padMode;
        st = {};
        st.keyLock = keyLock;
        st.slip = slip;
        st.padMode = mode;
        applyTempo (deck);
        deckViews[static_cast<size_t> (deck)]->setPitchSlider (1.0);
        refreshAll();
        libraryView->repaintTable();
    }

    void DjComponent::chooseFile (int deck)
    {
        chooser = std::make_unique<juce::FileChooser> (u ("Cargar en el plato ") + deckLetter (deck), juce::File(), practice::trackPatterns());
        std::weak_ptr<bool> weak = alive;
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this, weak, deck] (const juce::FileChooser& fc)
        {
            if (weak.lock() != nullptr && fc.getResult() != juce::File())
                loadDeck (deck, fc.getResult());
        });
    }

    namespace
    {
        /** Análisis de una canción ya cargada; deja en 'info' tempo, rejilla, tonalidad y sonoridad. */
        bool analyseInto (DjComponent::TrackInfo& info, const juce::AudioBuffer<float>& audio, double sampleRate, const dj::BandWave& wave, const std::function<bool()>& keepGoing)
        {
            const float* channels[2] = { audio.getReadPointer (0), audio.getReadPointer (std::min (1, audio.getNumChannels() - 1)) };
            dsp::SongAnalysisOptions options;
            options.detail = dsp::ChordDetail::basic;
            const auto result = dsp::analyseSong (channels, audio.getNumChannels(), static_cast<std::size_t> (audio.getNumSamples()), sampleRate, options,
                                                  [&keepGoing] (double) { return keepGoing(); });
            if (! result.valid)
                return false;
            info.bpm = result.bpm;
            info.beats = result.beats;
            // La mesa cuenta los compases de 4 en 4 desde el primer pulso de la rejilla: que sea un «1»
            if (result.meter.beatsPerBar == 4 && result.meter.downbeat > 0 && info.beats.size() > static_cast<size_t> (result.meter.downbeat) + 8)
                info.beats.erase (info.beats.begin(), info.beats.begin() + result.meter.downbeat);
            dj::usualTempo (info.beats, info.bpm);
            dj::steadyGrid (info.beats, info.bpm, audio.getNumSamples() / sampleRate, &wave);
            info.key = juce::String::fromUTF8 (dsp::keyName (result.key.key).c_str());
            info.camelot = dj::camelot (result.key.key.tonic, result.key.key.minor);
            info.lufs = result.integratedLufs;
            return true;
        }
    }

    void DjComponent::analyse (int deck, std::shared_ptr<TrackInfo> info, std::shared_ptr<const juce::AudioBuffer<float>> audio)
    {
        std::weak_ptr<bool> weak = alive;
        pool.addJob ([this, weak, deck, info, audio]
        {
            auto result = std::make_shared<TrackInfo>();
            const bool ok = analyseInto (*result, *audio, info->sampleRate, info->wave, [weak] { return ! weak.expired(); });
            juce::MessageManager::callAsync ([this, weak, deck, info, result, ok]
            {
                if (weak.lock() == nullptr)
                    return;
                info->analysing = false;
                if (ok)
                {
                    info->bpm = result->bpm;
                    info->beats = result->beats;
                    info->key = result->key;
                    info->camelot = result->camelot;
                    info->lufs = result->lufs;
                    storeAnalysis (*info);
                    libraryView->repaintTable();
                }
                if (deckState (deck).info == info)
                {
                    applyGrid (deck);
                    applyAutoGain (deck);
                    refreshDeck (deck);
                    waves->repaint();
                }
            });
        });
    }

    void DjComponent::applyGrid (int deck)
    {
        if (const auto* t = deckState (deck).info.get())
            dj.setGrid (deck, t->beats, t->bpm);
    }

    void DjComponent::reanalyse (int deck)
    {
        auto& st = deckState (deck);
        if (st.info == nullptr || st.info->analysing)
            return;
        if (auto* r = library.find (st.info->file.getFullPathName()))
            r->analysed = false;
        if (dj.player (deck).isPlaying())
        {
            showMessage (u ("Se analizará de nuevo la próxima vez que cargues la canción (el plato está sonando)."));
            return;
        }
        loadDeck (deck, st.info->file);
    }

    // =====================================================================================
    // Transporte
    // =====================================================================================
    void DjComponent::togglePlay (int deck)
    {
        auto& st = deckState (deck);
        auto& p = dj.player (deck);
        if (st.info == nullptr || st.loading)
            return;
        if (st.previewing || st.cueHeldPlay)
        {
            // PLAY durante el CUE o la memoria mantenidos: sigue sonando al soltar
            st.previewing = st.cueHeldPlay = false;
            logTrack (deck);
        }
        else if (p.isPlaying())
        {
            if (st.reverse)
                setReverse (deck, false, st.censoring);
            if (st.move != Move::none)
                cancelMove (deck);
            p.pause();
        }
        else
        {
            if (engine.getDeviceSampleRate() <= 0.0)
                showMessage (u ("No hay dispositivo de audio activo. Elige uno en «Ajustes»."));
            // Con SYNC, arranca ya en el pulso del maestro
            const int master = dj.getSyncMaster();
            if (dj.isSync (deck) && master >= 0 && master != deck && dj.player (master).isPlaying() && matchTempo (deck, master, true))
                alignTo (deck, master);
            p.play();
            logTrack (deck);
        }
        refreshDeck (deck);
    }

    void DjComponent::cueDown (int deck)
    {
        auto& st = deckState (deck);
        auto& p = dj.player (deck);
        if (st.info == nullptr || st.loading)
            return;
        if (! p.isPlaying() && std::abs (p.getPosition() - st.cuePoint) < 0.02)
        {
            // Parado en el punto CUE: suena mientras se mantiene
            st.previewing = true;
            p.play();
            refreshDeck (deck);
            return;
        }
        cuePressed (deck);
    }

    void DjComponent::cueUp (int deck)
    {
        auto& st = deckState (deck);
        if (! st.previewing)
            return;
        st.previewing = false;
        auto& p = dj.player (deck);
        p.pause();
        p.seek (st.cuePoint);
        refreshDeck (deck);
    }

    void DjComponent::cuePressed (int deck)
    {
        auto& st = deckState (deck);
        auto& p = dj.player (deck);
        if (st.info == nullptr)
            return;
        if (p.isPlaying())
        {
            if (st.reverse)
                setReverse (deck, false, st.censoring);
            p.pause();
            p.seek (st.cuePoint);
        }
        else
        {
            st.cuePoint = quantize ? quantized (deck, p.getPosition()) : p.getPosition();
            p.seek (st.cuePoint);
            storeCues (deck);
        }
        refreshDeck (deck);
    }

    void DjComponent::applyTempo (int deck)
    {
        const auto& st = deckState (deck);
        dj.setTempo (deck, st.pitch, st.keyLock);
    }
    void DjComponent::setPitch (int deck, double ratio)
    {
        deckState (deck).pitch = juce::jlimit (0.5, 2.0, std::isfinite (ratio) ? ratio : 1.0);
        applyTempo (deck);
        refreshDeck (deck);
    }
    double DjComponent::getPitch (int deck) const { return deckState (deck).pitch; }
    void DjComponent::setKeyLock (int deck, bool on)
    {
        auto& st = deckState (deck);
        st.keyLock = on;
        if (! on && st.keyShift != 0)
        {
            // El cambio de tono va con el estirador: con KEY apagado el tempo también movería el tono
            st.keyShift = 0;
            dj.setKeyShift (deck, 0);
        }
        applyTempo (deck);
        refreshDeck (deck);
    }

    double DjComponent::currentBpm (int deck) const
    {
        const auto& st = deckState (deck);
        return st.info != nullptr && st.info->bpm > 0.0 ? st.info->bpm * st.pitch : 0.0;
    }

    double DjComponent::beatPosition (int deck) const
    {
        const auto& st = deckState (deck);
        if (st.info == nullptr || st.info->beats.size() < 2)
            return -1.0e9;
        const auto& b = st.info->beats;
        const double pos = dj.player (deck).getPosition();
        const int i = std::clamp (beatIndexAt (b, pos), 0, static_cast<int> (b.size()) - 2);
        const double period = b[static_cast<size_t> (i) + 1] - b[static_cast<size_t> (i)];
        return i + (period > 0.0 ? (pos - b[static_cast<size_t> (i)]) / period : 0.0);
    }

    double DjComponent::quantized (int deck, double seconds) const
    {
        const auto* t = deckState (deck).info.get();
        if (t == nullptr || t->beats.size() < 2)
            return seconds;
        const int i = std::clamp (beatIndexAt (t->beats, seconds), 0, static_cast<int> (t->beats.size()) - 2);
        const double a = t->beats[static_cast<size_t> (i)], b = t->beats[static_cast<size_t> (i) + 1];
        // Fuera de la rejilla (antes del primer pulso o en la cola), tal cual
        if (seconds < a - (b - a) || seconds > b + (b - a))
            return seconds;
        return seconds - a < b - seconds ? a : b;
    }

    void DjComponent::jumpTo (int deck, double target)
    {
        auto& p = dj.player (deck);
        const auto* t = deckState (deck).info.get();
        const double beat = beatPosition (deck);
        if (quantize && p.isPlaying() && t != nullptr && beat > 0.0)
        {
            // Se salta al mismo punto del pulso: el compás no se rompe. Si faltaba poco para el pulso, cae justo antes
            double frac = beat - std::floor (beat);
            if (frac > 0.5)
                frac -= 1.0;
            target += frac * 60.0 / std::max (20.0, t->bpm);
        }
        p.seek (juce::jlimit (0.0, t != nullptr ? t->duration : 0.0, target));
    }

    // --- Sincronía -------------------------------------------------------------------------------
    int DjComponent::referenceFor (int deck) const
    {
        const int master = dj.getSyncMaster();
        if (master >= 0 && master != deck && deckState (master).info != nullptr)
            return master;
        int best = -1;
        for (int d = 0; d < visibleDecks; ++d)
            if (d != deck && dj.player (d).isPlaying() && (best < 0 || audibility (d) > audibility (best)))
                best = d;
        if (best >= 0)
            return best;
        if ((deck ^ 1) < visibleDecks && deckState (deck ^ 1).info != nullptr)
            return deck ^ 1;
        for (int d = 0; d < visibleDecks; ++d)
            if (d != deck && deckState (d).info != nullptr)
                return d;
        return -1;
    }

    void DjComponent::alignTo (int deck, int reference)
    {
        const auto* me = deckState (deck).info.get();
        const auto* them = deckState (reference).info.get();
        if (me == nullptr || them == nullptr || me->beats.size() < 2 || them->beats.size() < 2 || currentBpm (reference) <= 0.0)
            return;
        const double ratio = currentBpm (deck) / currentBpm (reference);
        double at = dsp::phaseAlignedPosition (them->beats, dj.player (reference).getPosition(), me->beats, dj.player (deck).getPosition(), ratio);
        // Al principio de la canción puede tocar antes de que empiece: entonces, un pulso más allá
        const double step = std::max (1.0, std::round (ratio)) * 60.0 / std::max (20.0, me->bpm);
        while (at < 0.0)
            at += step;
        dj.player (deck).seek (std::min (at, me->duration));
    }

    bool DjComponent::setSync (int deck, bool on)
    {
        auto& st = deckState (deck);
        if (! on)
        {
            // Se queda con el tempo que llevaba: no hay salto
            if (dj.isSync (deck))
            {
                st.pitch = dj.getEffectiveTempo (deck);
                applyTempo (deck);
                deckViews[static_cast<size_t> (deck)]->setPitchSlider (st.pitch);
            }
            dj.setSync (deck, false);
            refreshDeck (deck);
            return true;
        }
        if (st.info != nullptr && ! st.info->analysing && st.info->bpm <= 0.0)
        {
            showMessage (u ("Esta canción no tiene un tempo claro: no se puede sincronizar."));
            return false;
        }
        const int reference = referenceFor (deck);
        if (reference >= 0 && deckState (reference).info->bpm > 0.0 && st.info != nullptr && st.info->bpm > 0.0)
        {
            if (! matchTempo (deck, reference, false))
                return false;
            if (dj.getSyncMaster() < 0 || dj.getSyncMaster() == deck)
                setTempoMaster (reference);
            if (dj.player (reference).isPlaying())
                alignTo (deck, reference);
            showMessage (u ("Plato ") + deckLetter (deck) + u (" a ") + number (currentBpm (deck), 1) + u (" BPM, enganchado al plato ") + deckLetter (dj.getSyncMaster()) + ".");
        }
        dj.setSync (deck, true);
        refreshDeck (deck);
        return true;
    }

    void DjComponent::setTempoMaster (int deck)
    {
        manualMaster = deck >= 0;
        if (deck >= 0)
        {
            auto& st = deckState (deck);
            st.pitch = dj.getEffectiveTempo (deck);
            applyTempo (deck);
        }
        dj.setSyncMaster (deck);
        for (int d = 0; d < numDecks; ++d)
            refreshDeck (d);
    }

    void DjComponent::tickMaster()
    {
        const int now = dj.getSyncMaster();
        // El elegido a mano manda mientras tenga canción; si no, el que suena, y si se para pasa a otro que suene
        if (now >= 0 && deckState (now).info != nullptr && (manualMaster || dj.player (now).isPlaying()))
            return;
        manualMaster = false;
        int best = -1;
        for (int d = 0; d < numDecks; ++d)
            if (dj.player (d).isPlaying() && deckState (d).info != nullptr && (best < 0 || audibility (d) > audibility (best) + 1e-6))
                best = d;
        if (best >= 0 && best != now)
        {
            setTempoMaster (best);
            manualMaster = false;
        }
        else if (best < 0 && now >= 0 && deckState (now).info == nullptr)
            dj.setSyncMaster (-1);
    }

    // =====================================================================================
    // Bucles, saltos y deslizamiento
    // =====================================================================================
    void DjComponent::beginSlip (int deck, bool force)
    {
        auto& st = deckState (deck);
        if ((force || st.slip) && ! st.slipping && dj.player (deck).isPlaying())
        {
            st.slipping = true;
            dj.player (deck).slipBegin();
        }
    }

    bool DjComponent::endSlip (int deck)
    {
        auto& st = deckState (deck);
        if (! std::exchange (st.slipping, false))
            return false;
        dj.player (deck).slipReturn();          // quita también el bucle y el modo vinilo
        st.loopOn = false;
        st.loopBeats = 0.0;
        return true;
    }

    void DjComponent::clearLoop (int deck)
    {
        auto& st = deckState (deck);
        dj.player (deck).setLoop (0.0, 0.0, false);
        st.loopOn = false;
        st.loopBeats = 0.0;
        st.loopInMark = -1.0;
    }

    void DjComponent::setLoopRange (int deck, double a, double b, double beats, double index)
    {
        auto& st = deckState (deck);
        dj.player (deck).setLoop (a, b, true);
        st.loopOn = true;
        st.loopA = a;
        st.loopB = b;
        st.loopBeats = beats;
        st.loopIndex = index;
        st.loopInMark = -1.0;
    }

    bool DjComponent::setBeatLoop (int deck, double beats)
    {
        auto& st = deckState (deck);
        auto& p = dj.player (deck);
        if (st.info == nullptr)
            return false;
        if (! (beats > 0.0))
        {
            if (st.loopOn)
            {
                st.lastLoopA = st.loopA;
                st.lastLoopB = st.loopB;
                st.lastLoopBeats = st.loopBeats;
            }
            if (! endSlip (deck))
                clearLoop (deck);
            refreshDeck (deck);
            return true;
        }
        const auto& b = st.info->beats;
        if (b.size() < 2)
            return false;
        beats = juce::jlimit (minLoopBeats, maxLoopBeats, beats);
        // Empieza en el pulso actual (o en la fracción de pulso actual, si el bucle es menor de un pulso);
        // sin cuantizar, justo donde se ha pulsado
        double index = beatPosition (deck);
        if (quantize)
        {
            const double unit = std::min (1.0, beats);
            index = std::floor ((index + 0.02) / unit) * unit;
        }
        const double a = beatTime (b, index);
        const double end = std::min (beatTime (b, index + beats), st.info->duration);
        if (a < 0.0 || end - a < 0.05)          // el reproductor no hace bucles de menos de 50 ms
            return false;
        beginSlip (deck, false);
        setLoopRange (deck, a, end, beats, index);
        st.autoLoopBeats = beats;
        if (p.getPosition() > end)
            p.seek (a);
        refreshDeck (deck);
        return true;
    }

    bool DjComponent::scaleLoop (int deck, double factor)
    {
        auto& st = deckState (deck);
        if (st.info == nullptr || ! st.loopOn)
            return false;
        const bool measured = st.loopBeats > 0.0 && st.info->beats.size() > 1;
        const double beats = measured ? juce::jlimit (minLoopBeats, maxLoopBeats, st.loopBeats * factor) : 0.0;
        const double a = st.loopA;
        const double end = std::min (measured ? beatTime (st.info->beats, st.loopIndex + beats) : a + (st.loopB - a) * factor, st.info->duration);
        if (end - a < 0.05)
            return false;
        auto& p = dj.player (deck);
        setLoopRange (deck, a, end, beats, st.loopIndex);
        if (measured)
            st.autoLoopBeats = beats;
        // Si el bucle se acorta y la reproducción ya había pasado el final nuevo, vuelve dentro
        if (p.getPosition() > end)
            p.seek (a + std::fmod (p.getPosition() - a, end - a));
        refreshDeck (deck);
        return true;
    }

    void DjComponent::loopIn (int deck)
    {
        auto& st = deckState (deck);
        if (st.info == nullptr)
            return;
        const double pos = dj.player (deck).getPosition();
        st.loopInMark = quantize ? quantized (deck, pos) : pos;
        refreshDeck (deck);
    }

    void DjComponent::loopOut (int deck)
    {
        auto& st = deckState (deck);
        if (st.info == nullptr)
            return;
        auto& p = dj.player (deck);
        const double pos = p.getPosition();
        const double a = st.loopInMark >= 0.0 ? st.loopInMark : st.loopOn ? st.loopA : -1.0;
        double b = quantize ? quantized (deck, pos) : pos;
        if (a < 0.0)
            return;
        if (b - a < 0.05)
        {
            showMessage (u ("El final del bucle tiene que ir después del inicio."));
            return;
        }
        // Si cae en pulsos enteros, se apunta su medida (para ½ y ×2)
        double beats = 0.0, index = 0.0;
        if (const auto& grid = st.info->beats; grid.size() > 1)
        {
            const int i = std::clamp (beatIndexAt (grid, a + 0.005), 0, static_cast<int> (grid.size()) - 2);
            const double period = grid[static_cast<size_t> (i) + 1] - grid[static_cast<size_t> (i)];
            index = i + (a - grid[static_cast<size_t> (i)]) / period;
            const double n = (b - a) / period;
            beats = std::abs (n - std::round (n)) < 0.02 ? std::round (n) : 0.0;
        }
        beginSlip (deck, false);
        setLoopRange (deck, a, b, beats, index);
        if (p.isPlaying() && pos >= b)
            p.seek (a + (pos - b));
        refreshDeck (deck);
    }

    void DjComponent::reloop (int deck)
    {
        auto& st = deckState (deck);
        if (st.info == nullptr)
            return;
        if (st.loopOn)
        {
            setBeatLoop (deck, 0.0);
            return;
        }
        if (st.lastLoopB <= st.lastLoopA)
            return;
        beginSlip (deck, false);
        setLoopRange (deck, st.lastLoopA, st.lastLoopB, st.lastLoopBeats, st.loopIndex);
        jumpTo (deck, st.lastLoopA);
        refreshDeck (deck);
    }

    void DjComponent::beatJump (int deck, double beats)
    {
        auto& st = deckState (deck);
        if (st.info == nullptr || st.info->beats.size() < 2)
            return;
        const auto& b = st.info->beats;
        auto& p = dj.player (deck);
        if (st.loopOn && ! st.slipping && st.loopBeats > 0.0)
        {
            // Con un bucle en marcha se mueve el bucle
            const double a = beatTime (b, st.loopIndex + beats), end = beatTime (b, st.loopIndex + beats + st.loopBeats);
            if (a < 0.0 || end > st.info->duration)
                return;
            const double inside = p.getPosition() - st.loopA;
            setLoopRange (deck, a, end, st.loopBeats, st.loopIndex + beats);
            p.seek (a + inside);
        }
        else
            p.seek (juce::jlimit (0.0, st.info->duration, beatTime (b, beatPosition (deck) + beats)));
        refreshDeck (deck);
    }

    void DjComponent::rollStart (int deck, double beats)
    {
        auto& st = deckState (deck);
        if (st.info == nullptr || st.info->beats.size() < 2 || ! dj.player (deck).isPlaying())
            return;
        beginSlip (deck, true);
        const double pos = beatPosition (deck);
        const double unit = std::min (1.0, beats);
        const double index = quantize ? std::floor ((pos + 0.02) / unit) * unit : pos;
        setLoopAtBeat (deck, index, beats, pos - index);
        refreshDeck (deck);
    }

    void DjComponent::rollEnd (int deck)
    {
        endSlip (deck);
        refreshDeck (deck);
    }

    void DjComponent::setReverse (int deck, bool on, bool censor)
    {
        auto& st = deckState (deck);
        auto& p = dj.player (deck);
        if (on == st.reverse)
            return;
        if (on)
        {
            if (st.info == nullptr || ! p.isPlaying() || st.scratching)
                return;
            if (st.move != Move::none)
                cancelMove (deck);
            beginSlip (deck, censor);
            const double rate = dj.getEffectiveTempo (deck);
            p.vinylRamp (-rate, -rate, 0.0);
        }
        else if (! endSlip (deck))
            p.vinylEnd();
        st.reverse = on;
        st.censoring = on && censor;
        refreshDeck (deck);
    }

    void DjComponent::setSlip (int deck, bool on)
    {
        auto& st = deckState (deck);
        st.slip = on;
        if (! on && st.slipping && st.heldPad < 0 && ! st.censoring)
            endSlip (deck);                     // apagarlo con un bucle en marcha: vuelve a su sitio
        refreshDeck (deck);
    }

    void DjComponent::setQuantize (bool on)
    {
        quantize = on;
        settings.setValue (Keys::quantize, on);
        toolbar->update();
    }

    // =====================================================================================
    // Rejilla y tono
    // =====================================================================================
    void DjComponent::scaleTempo (int deck, double factor)
    {
        auto& st = deckState (deck);
        if (st.info == nullptr || st.info->bpm <= 0.0 || st.info->beats.size() < 2)
            return;
        auto& info = *st.info;
        const double period = (info.beats.back() - info.beats.front()) / static_cast<double> (info.beats.size() - 1);
        // Se conserva el primer pulso de compás más cercano a lo que suena
        int i = std::clamp (beatIndexAt (info.beats, dj.player (deck).getPosition()), 0, static_cast<int> (info.beats.size()) - 1);
        i -= i % 4;
        info.beats = dj::straightGrid (info.beats[static_cast<size_t> (i)], period / factor, info.duration);
        info.bpm = 60.0 * factor / period;
        setBeatLoop (deck, 0.0);
        applyGrid (deck);
        storeAnalysis (info);
        refreshDeck (deck);
        libraryView->repaintTable();
        showMessage (u ("Tempo corregido: ") + number (info.bpm, 2) + " BPM.");
    }

    void DjComponent::setDownbeatHere (int deck)
    {
        auto& st = deckState (deck);
        if (st.info == nullptr || st.info->bpm <= 0.0 || st.info->beats.size() < 2)
            return;
        auto& info = *st.info;
        info.beats = dj::straightGrid (dj.player (deck).getPosition(), 60.0 / info.bpm, info.duration);
        setBeatLoop (deck, 0.0);
        applyGrid (deck);
        storeAnalysis (info);
        refreshDeck (deck);
        showMessage (u ("Rejilla alineada: el pulso 1 está donde sonaba."));
    }

    void DjComponent::shiftGrid (int deck, double milliseconds)
    {
        auto& st = deckState (deck);
        if (st.info == nullptr || st.info->beats.size() < 2)
            return;
        for (auto& b : st.info->beats)
            b += milliseconds / 1000.0;
        applyGrid (deck);
        storeAnalysis (*st.info);
        waves->repaint();
    }

    juce::String DjComponent::currentCamelot (int deck) const
    {
        const auto& st = deckState (deck);
        return st.info != nullptr ? dj::shiftCamelot (st.info->camelot, st.keyShift) : juce::String();
    }

    void DjComponent::setKeyShift (int deck, int semitones)
    {
        auto& st = deckState (deck);
        st.keyShift = juce::jlimit (-6, 6, semitones);
        dj.setKeyShift (deck, st.keyShift);
        if (st.keyShift != 0 && ! st.keyLock)
        {
            st.keyLock = true;
            applyTempo (deck);
        }
        refreshDeck (deck);
        libraryView->repaintTable();
    }

    void DjComponent::keySync (int deck)
    {
        const int other = referenceFor (deck);
        const auto& me = deckState (deck);
        const auto target = other >= 0 ? currentCamelot (other) : juce::String();
        if (me.info == nullptr || me.info->camelot.isEmpty() || target.isEmpty())
        {
            showMessage (u ("Para igualar la tonalidad hacen falta las dos canciones con la tonalidad analizada."));
            return;
        }
        // El cambio más pequeño que deja las dos en la misma zona de la rueda. Más de 3 semitonos
        // se nota demasiado (voces «de ardilla» o graves): entonces es mejor elegir otra canción.
        for (int step : { 0, 1, -1, 2, -2, 3, -3 })
            if (dj::camelotCompatible (dj::shiftCamelot (me.info->camelot, step), target))
            {
                setKeyShift (deck, step);
                showMessage (step == 0 ? u ("Las tonalidades ya encajan (") + target + ")."
                                       : u ("Tono ") + (step > 0 ? "+" : "") + juce::String (step) + u (": ahora encaja con ") + target + ".");
                return;
            }
        showMessage (u ("Para que encaje con ") + target + u (" haría falta cambiar más de 3 semitonos: mejor otra canción (en verde en la lista)."));
    }

    void DjComponent::showDeckMenu (int deck)
    {
        const auto& st = deckState (deck);
        const auto* t = st.info.get();
        const bool stopped = ! dj.player (deck).isPlaying();
        const bool hasGrid = t != nullptr && ! t->analysing && t->bpm > 0.0 && t->beats.size() > 1;
        juce::PopupMenu m, grid, key;
        m.addSectionHeader (u ("Plato ") + deckLetter (deck));
        m.addItem (1, u ("Cargar un archivo..."), stopped && ! st.loading);
        m.addItem (2, u ("Quitar la canción"), stopped && t != nullptr);
        m.addSeparator();
        grid.addSectionHeader (t != nullptr && t->bpm > 0.0 ? number (t->bpm, 2) + " BPM" : u ("sin tempo"));
        grid.addItem (10, u ("Pulso 1 aquí (alinea la rejilla con lo que suena ahora)"), hasGrid);
        grid.addItem (11, u ("Mover la rejilla 5 ms antes"), hasGrid);
        grid.addItem (12, u ("Mover la rejilla 5 ms después"), hasGrid);
        grid.addSeparator();
        grid.addItem (13, u ("Tempo al doble (×2)"), hasGrid);
        grid.addItem (14, u ("Tempo a la mitad (÷2)"), hasGrid);
        grid.addItem (15, u ("Tempo ×3/2 (el análisis contó 2 de cada 3)"), hasGrid);
        grid.addItem (16, u ("Tempo ×2/3 (el análisis contó 3 de cada 2)"), hasGrid);
        grid.addSeparator();
        grid.addItem (17, u ("Volver a analizar"), t != nullptr && ! t->analysing);
        m.addSubMenu (u ("Tempo y rejilla"), grid, t != nullptr);
        key.addItem (20, u ("Subir un semitono (sin cambiar el tempo)"), st.keyShift < 6);
        key.addItem (21, u ("Bajar un semitono (sin cambiar el tempo)"), st.keyShift > -6);
        key.addItem (22, u ("Tono original"), st.keyShift != 0);
        key.addItem (23, u ("Igualar la tonalidad con el otro plato (Camelot)"), t != nullptr && t->camelot.isNotEmpty());
        m.addSubMenu (uc ("Tono"), key, t != nullptr);
        m.addItem (40, u ("KEY: el tono no cambia con el tempo"), true, st.keyLock);
        m.addItem (41, u ("SLIP: la canción sigue por detrás"), true, st.slip);
        m.addItem (42, u ("Marcha atrás"), t != nullptr && ! stopped, st.reverse);
        m.addSeparator();
        m.addItem (30, dj.player (deck).hasStems() ? u ("Pistas separadas: listas (pads «PISTAS»)") : u ("Separar en pistas (voz, batería, bajo y otros)"),
                   t != nullptr && ! dj.player (deck).hasStems() && st.stemsProgress == nullptr);
        juce::Component::SafePointer<DjComponent> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [safe, deck] (int r)
        {
            if (safe == nullptr)
                return;
            auto& o = *safe;
            switch (r)
            {
                case 1: o.chooseFile (deck); break;
                case 2: o.ejectDeck (deck); break;
                case 10: o.setDownbeatHere (deck); break;
                case 11: o.shiftGrid (deck, -5.0); break;
                case 12: o.shiftGrid (deck, 5.0); break;
                case 13: o.scaleTempo (deck, 2.0); break;
                case 14: o.scaleTempo (deck, 0.5); break;
                case 15: o.scaleTempo (deck, 1.5); break;
                case 16: o.scaleTempo (deck, 2.0 / 3.0); break;
                case 17: o.reanalyse (deck); break;
                case 20: o.setKeyShift (deck, o.deckState (deck).keyShift + 1); break;
                case 21: o.setKeyShift (deck, o.deckState (deck).keyShift - 1); break;
                case 22: o.setKeyShift (deck, 0); break;
                case 23: o.keySync (deck); break;
                case 30: o.requestStems (deck); break;
                case 40: o.setKeyLock (deck, ! o.deckState (deck).keyLock); break;
                case 41: o.setSlip (deck, ! o.deckState (deck).slip); break;
                case 42: o.setReverse (deck, ! o.deckState (deck).reverse, false); break;
                default: break;
            }
        });
    }

    // =====================================================================================
    // Pads
    // =====================================================================================
    juce::String DjComponent::padModeName (PadMode m)
    {
        switch (m)
        {
            case PadMode::hotCue:     return u ("MEMORIAS");
            case PadMode::autoLoop:   return u ("BUCLES");
            case PadMode::roll:       return u ("REDOBLE");
            case PadMode::beatJump:   return u ("SALTOS");
            case PadMode::slicer:     return "SLICER";
            case PadMode::sampler:    return u ("MUESTRAS");
            case PadMode::stems:      return u ("PISTAS");
            case PadMode::padFx:      return u ("EFECTOS");
            case PadMode::savedLoops: return u ("GUARDADOS");
            case PadMode::moves:      return u ("FLORITURAS");
            case PadMode::keyShift:   return uc ("TONO");
            case PadMode::count: break;
        }
        return {};
    }

    DjComponent::PadMode DjComponent::getPadMode (int deck) const { return deckState (deck).padMode; }

    void DjComponent::setPadMode (int deck, PadMode m)
    {
        auto& st = deckState (deck);
        if (st.heldPad >= 0)
            padUp (deck, st.heldPad);
        st.padMode = m;
        if (m == PadMode::stems && st.info != nullptr && ! dj.player (deck).hasStems() && st.stemsProgress == nullptr && stemsFolder (st.info->file).isDirectory())
            requestStems (deck);
        refreshDeck (deck);
    }

    void DjComponent::hotCueDown (int deck, int index, bool clear)
    {
        auto& st = deckState (deck);
        if (st.info == nullptr || st.loading || ! juce::isPositiveAndBelow (index, dj::numHotCues))
            return;
        auto& h = st.hot[static_cast<size_t> (index)];
        auto& p = dj.player (deck);
        if (clear)
        {
            if (! h.isSet())
                return;
            // Nombre, color o borrar
            juce::PopupMenu m, colours;
            m.addSectionHeader (u ("Memoria ") + juce::String (index + 1));
            m.addItem (1, u ("Cambiar el nombre..."));
            const char* names[] = { "Verde", "Rojo", "Naranja", "Azul", "Morado", "Turquesa", "Rosa", "Amarillo" };
            for (int i = 0; i < 8; ++i)
                colours.addColouredItem (10 + i, u (names[i]), cueColours[static_cast<size_t> (i)]);
            m.addSubMenu (u ("Color"), colours);
            m.addSeparator();
            m.addItem (2, u ("Borrar"));
            juce::Component::SafePointer<DjComponent> safe (this);
            const std::weak_ptr<TrackInfo> song = st.info;
            m.showMenuAsync (juce::PopupMenu::Options().withMousePosition(), [safe, deck, index, song] (int r)
            {
                if (safe == nullptr || r == 0 || song.lock() != safe->deckState (deck).info)
                    return;
                auto& cue = safe->deckState (deck).hot[static_cast<size_t> (index)];
                if (r == 2)
                    cue = {};
                else if (r >= 10)
                    cue.colour = cueColours[static_cast<size_t> (r - 10)].getARGB();
                else if (r == 1)
                {
                    auto* w = new juce::AlertWindow (u ("Memoria ") + juce::String (index + 1), {}, juce::MessageBoxIconType::NoIcon, safe.getComponent());
                    w->addTextEditor ("nombre", cue.name, u ("Nombre:"));
                    w->addButton (u ("Aceptar"), 1, juce::KeyPress (juce::KeyPress::returnKey));
                    w->addButton (u ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));
                    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, deck, index, song, w] (int ok)
                    {
                        if (safe == nullptr || ok != 1 || song.lock() != safe->deckState (deck).info)
                            return;
                        safe->deckState (deck).hot[static_cast<size_t> (index)].name = w->getTextEditorContents ("nombre").trim().substring (0, 40);
                        safe->storeCues (deck);
                        safe->refreshDeck (deck);
                    }), true);
                    return;
                }
                safe->storeCues (deck);
                safe->refreshDeck (deck);
                safe->waves->repaint();
            });
            return;
        }
        if (! h.isSet())
        {
            h = {};
            h.at = quantize ? quantized (deck, p.getPosition()) : p.getPosition();
            storeCues (deck);
        }
        else if (p.isPlaying())
        {
            beginSlip (deck, false);
            if (st.loopOn && ! st.slipping)
                clearLoop (deck);
            jumpTo (deck, h.at);
        }
        else
        {
            // Parado: el CUE pasa a la memoria y suena mientras se aprieta
            st.cuePoint = h.at;
            p.seek (h.at);
            st.cueHeldPlay = true;
            p.play();
            storeCues (deck);
        }
        refreshDeck (deck);
    }

    void DjComponent::hotCueUp (int deck, int)
    {
        auto& st = deckState (deck);
        if (std::exchange (st.cueHeldPlay, false))
        {
            dj.player (deck).pause();
            dj.player (deck).seek (st.cuePoint);
        }
        else if (st.slipping && ! st.loopOn)
            endSlip (deck);
        refreshDeck (deck);
    }

    void DjComponent::padDown (int deck, int pad, bool alt)
    {
        auto& st = deckState (deck);
        if (! juce::isPositiveAndBelow (pad, numPads))
            return;
        if (st.padMode != PadMode::sampler && (st.info == nullptr || st.loading))
            return;
        if (st.heldPad >= 0 && st.heldPad != pad && st.heldMode != PadMode::roll && st.heldMode != PadMode::slicer)
            padUp (deck, st.heldPad);
        st.heldPad = pad;
        st.heldMode = st.padMode;
        const auto i = static_cast<size_t> (pad);
        switch (st.padMode)
        {
            case PadMode::hotCue: hotCueDown (deck, pad, alt); break;
            case PadMode::autoLoop:
                setBeatLoop (deck, st.loopOn && std::abs (st.loopBeats - autoLoopSizes[i]) < 1e-9 ? 0.0 : autoLoopSizes[i]);
                break;
            case PadMode::roll: rollStart (deck, rollSizes[i]); break;
            case PadMode::beatJump: beatJump (deck, jumpSizes[i]); break;
            case PadMode::slicer:
                if (dj.player (deck).isPlaying() && st.info->beats.size() > 1)
                {
                    // La ventana de 8 pulsos por la que va la canción (por detrás, si ya hay una rebanada sonando)
                    double beat = beatPosition (deck);
                    if (st.slipping)
                        beat = beatIndexAt (st.info->beats, dj.player (deck).getSlipPosition());
                    const double base = std::floor (std::max (0.0, beat) / sliceBeats) * sliceBeats;
                    const double frac = beatPosition (deck) - std::floor (beatPosition (deck));
                    beginSlip (deck, true);
                    setLoopAtBeat (deck, base + pad, 1.0, quantize ? frac : 0.0);
                }
                break;
            case PadMode::sampler: triggerSample (sampleBank * dj::DjSampler::slotsPerBank + pad, true); break;
            case PadMode::stems:
                if (pad < 4) toggleStem (deck, pad);
                else         soloStem (deck, pad - 4);
                break;
            case PadMode::padFx:
                dj.setPadFx (deck, padFxPresets[i].type, true, padFxPresets[i].amount, padFxPresets[i].beats);
                break;
            case PadMode::savedLoops:
            {
                auto& l = st.loops[i];
                if (alt)
                    l = {};
                else if (! l.isSet())
                {
                    if (! st.loopOn)
                    {
                        showMessage (u ("Haz un bucle y pulsa un pad vacío para guardarlo."));
                        break;
                    }
                    l = { st.loopA, st.loopB, {} };
                }
                else if (st.loopOn && std::abs (st.loopA - l.a) < 0.001 && std::abs (st.loopB - l.b) < 0.001)
                    setBeatLoop (deck, 0.0);
                else
                {
                    // Los pulsos que mide, para ½ y ×2
                    const auto& grid = st.info->beats;
                    double beats = 0.0, index = 0.0;
                    if (grid.size() > 1)
                    {
                        const int k = std::clamp (beatIndexAt (grid, l.a + 0.005), 0, static_cast<int> (grid.size()) - 2);
                        const double period = grid[static_cast<size_t> (k) + 1] - grid[static_cast<size_t> (k)];
                        index = k + (l.a - grid[static_cast<size_t> (k)]) / period;
                        const double n = (l.b - l.a) / period;
                        beats = std::abs (n - std::round (n)) < 0.02 ? std::round (n) : 0.0;
                    }
                    beginSlip (deck, false);
                    setLoopRange (deck, l.a, l.b, beats, index);
                    jumpTo (deck, l.a);
                }
                storeCues (deck);
                break;
            }
            case PadMode::moves:
                if (pad < 6)       startMove (deck, static_cast<Move> (pad + 1));
                else if (pad == 6) setReverse (deck, ! st.reverse, false);
                else               setReverse (deck, true, true);
                break;
            case PadMode::keyShift:
            {
                const int steps[8] = { -3, -2, -1, 0, 1, 2, 3, 0 };
                if (pad == 7) keySync (deck);
                else          setKeyShift (deck, steps[i]);
                break;
            }
            case PadMode::count: break;
        }
        refreshDeck (deck);
    }

    void DjComponent::padUp (int deck, int pad)
    {
        auto& st = deckState (deck);
        if (st.heldPad != pad)
            return;
        st.heldPad = -1;
        switch (st.heldMode)
        {
            case PadMode::hotCue:  hotCueUp (deck, pad); break;
            case PadMode::roll:
            case PadMode::slicer:  rollEnd (deck); break;
            case PadMode::sampler: triggerSample (sampleBank * dj::DjSampler::slotsPerBank + pad, false); break;
            case PadMode::padFx:
            {
                const auto& f = padFxPresets[static_cast<size_t> (pad)];
                dj.setPadFx (deck, f.type, false, f.amount, f.beats);
                break;
            }
            case PadMode::moves:   if (pad == 7) setReverse (deck, false, true); break;
            case PadMode::autoLoop: case PadMode::beatJump: case PadMode::stems: case PadMode::savedLoops: case PadMode::keyShift: case PadMode::count: break;
        }
        refreshDeck (deck);
    }

    DjComponent::PadLook DjComponent::padLook (int deck, int pad) const
    {
        const auto& st = deckState (deck);
        const auto i = static_cast<size_t> (pad);
        const auto colour = deckColours[static_cast<size_t> (deck)];
        const bool ready = st.info != nullptr && ! st.loading;
        const bool grid = ready && st.info->bpm > 0.0 && st.info->beats.size() > 1;
        const bool playing = ready && dj.player (deck).isPlaying();
        PadLook look;
        look.enabled = ready;
        const bool pressed = st.heldPad == pad && st.heldMode == st.padMode;
        switch (st.padMode)
        {
            case PadMode::hotCue:
            {
                const auto& h = st.hot[i];
                look.text = h.isSet() && h.name.isNotEmpty() ? h.name : juce::String (pad + 1);
                look.detail = h.isSet() ? clock (h.at) : juce::String();
                look.lit = h.isSet();
                look.colour = hotCueColour (h, pad);
                break;
            }
            case PadMode::autoLoop:
                look.text = beatsLabel (autoLoopSizes[i]);
                look.colour = ui::Colours::good;
                look.lit = st.loopOn && std::abs (st.loopBeats - autoLoopSizes[i]) < 1e-9;
                look.enabled = grid;
                break;
            case PadMode::roll:
                look.text = i == 4 ? juce::String ("3/4") : beatsLabel (rollSizes[i]);
                look.colour = ui::Colours::warning;
                look.lit = pressed;
                look.enabled = grid && playing;
                break;
            case PadMode::beatJump:
                look.text = juce::String::charToString (pad < 4 ? 0x25c0 : 0x25b6) + " " + beatsLabel (std::abs (jumpSizes[i]));
                look.colour = colour;
                look.lit = pressed;
                look.enabled = grid;
                break;
            case PadMode::slicer:
            {
                look.text = juce::String (pad + 1);
                look.colour = pressed ? ui::Colours::warning : colour;
                const int now = grid ? ((static_cast<int> (std::floor (std::max (0.0, beatPosition (deck)))) % sliceBeats) + sliceBeats) % sliceBeats : -1;
                look.lit = pressed || (playing && now == pad);
                look.enabled = grid && playing;
                break;
            }
            case PadMode::sampler:
            {
                const int slot = sampleBank * dj::DjSampler::slotsPerBank + pad;
                const bool full = dj.getSampler().getSample (slot) != nullptr;
                look.text = full ? samples[static_cast<size_t> (slot)].name : juce::String (pad + 1);
                look.colour = cueColours[i];
                look.lit = dj.getSampler().isPlaying (slot);
                look.enabled = full;
                break;
            }
            case PadMode::stems:
            {
                if (! dj.player (deck).hasStems())
                {
                    const bool working = st.stemsProgress != nullptr;
                    look.text = pad == 0 ? (working ? juce::String (juce::roundToInt (st.stemsProgress->load() * 100.0)) + " %" : u ("Separar")) : juce::String();
                    look.detail = pad == 0 && ! working ? u ("en pistas") : juce::String();
                    look.colour = colour;
                    look.enabled = ready && pad == 0 && ! working;
                    break;
                }
                const auto k = static_cast<size_t> (pad % 4);
                look.colour = cueColours[k + 3];
                look.text = u (stemNames[k]);
                const auto on = std::count (st.stemOn.begin(), st.stemOn.end(), true);
                look.detail = pad >= 4 ? u ("sola") : st.stemOn[k] ? u ("suena") : u ("quitada");
                look.lit = pad < 4 ? st.stemOn[k] : on == 1 && st.stemOn[k];
                break;
            }
            case PadMode::padFx:
                look.text = u (dsp::DjBeatFx::name (padFxPresets[i].type));
                look.detail = dsp::DjBeatFx::usesBeats (padFxPresets[i].type) ? (std::abs (padFxPresets[i].beats - 0.75) < 1e-9 ? juce::String ("3/4") : beatsLabel (padFxPresets[i].beats)) : juce::String();
                look.colour = ui::Colours::warning;
                look.lit = pressed;
                break;
            case PadMode::savedLoops:
            {
                const auto& l = st.loops[i];
                look.text = l.isSet() ? (l.name.isNotEmpty() ? l.name : u ("Bucle ") + juce::String (pad + 1)) : juce::String (pad + 1);
                look.detail = l.isSet() ? clock (l.a) : juce::String();
                look.colour = ui::Colours::good;
                look.lit = l.isSet();
                break;
            }
            case PadMode::moves:
                look.colour = ui::Colours::copper;
                if (pad < 6)
                {
                    const auto m = static_cast<Move> (pad + 1);
                    look.text = moveName (m);
                    look.lit = st.move == m;
                    look.enabled = st.move == m || (playing && ! st.scratching && (grid || (m != Move::roll && m != Move::buildUp)));
                }
                else
                {
                    look.text = pad == 6 ? u ("Marcha atrás") : u ("Censura");
                    look.lit = st.reverse && (pad == 7) == st.censoring;
                    look.enabled = playing;
                }
                break;
            case PadMode::keyShift:
            {
                const int steps[8] = { -3, -2, -1, 0, 1, 2, 3, 0 };
                look.text = pad == 7 ? u ("Igualar") : pad == 3 ? "0" : (steps[i] > 0 ? "+" : "") + juce::String (steps[i]);
                look.detail = ready && st.info->camelot.isNotEmpty() && pad != 7 ? dj::shiftCamelot (st.info->camelot, steps[i]) : juce::String();
                look.colour = colour;
                look.lit = pad != 7 && st.keyShift == steps[i];
                break;
            }
            case PadMode::count: break;
        }
        return look;
    }

    juce::String DjComponent::padHelp (PadMode m, int pad)
    {
        switch (m)
        {
            case PadMode::hotCue:     return u ("Memoria: vacía guarda el punto que suena; llena salta a él (parado, suena mientras aprietas). Clic derecho: nombre, color o borrar.");
            case PadMode::autoLoop:   return u ("Bucle de esos pulsos desde el pulso actual. Otra vez, lo quita.");
            case PadMode::roll:       return u ("Redoble: repite ese trocito mientras aprietas; al soltar, la canción sigue donde habría ido.");
            case PadMode::beatJump:   return u ("Salta esos pulsos hacia atrás o hacia delante sin perder el compás. Con un bucle en marcha, mueve el bucle.");
            case PadMode::slicer:     return u ("Slicer: cada pad repite uno de los 8 pulsos por los que va la canción; al soltar, sigue donde habría ido.");
            case PadMode::sampler:    return u ("Lanza la muestra de ese hueco. Se cargan en el panel «MUESTRAS».");
            case PadMode::stems:      return pad < 4 ? u ("Quita o pone esa pista. La primera vez hay que separar la canción (se guarda para otras veces).")
                                                     : u ("Deja sola esa pista. Otra vez, vuelven todas.");
            case PadMode::padFx:      return u ("Efecto mientras aprietas, al tempo de la canción.");
            case PadMode::savedLoops: return u ("Con un bucle en marcha, un pad vacío lo guarda; lleno, salta a él. Clic derecho: borrarlo.");
            case PadMode::keyShift:   return pad == 7 ? u ("Busca el cambio de tono más pequeño que encaja con el otro plato (rueda Camelot).")
                                                      : u ("Cambia el tono esos semitonos sin cambiar el tempo.");
            case PadMode::moves:
            {
                const char* tips[8] = {
                    "Freno: el disco se para como un tocadiscos al que le cortan la corriente (en 2 pulsos) y el plato queda en pausa.",
                    "Rebobinar: el disco gira hacia atrás y se para (el clásico «rewind» antes de soltar la siguiente).",
                    "Eco de salida: en el siguiente pulso corta el plato y deja sonar el eco a tempo hasta que se apaga; el plato queda en pausa.",
                    "Redoble: repite trocitos cada vez más cortos durante un compás (1/2, 1/4, 1/8 de pulso) y la canción sigue donde iba.",
                    "Barrido: abre el filtro de graves poco a poco hasta el final del compás y vuelve de golpe (para preparar la entrada).",
                    "Subida: filtro que se abre, eco que crece y redoble final durante 3-4 compases; todo vuelve a su sitio en el golpe.",
                    "Marcha atrás: la canción suena al revés hasta que lo apagues.",
                    "Censura: suena al revés mientras aprietas y al soltar sigue donde habría ido (para tapar una palabra)." };
                return u (tips[juce::jlimit (0, 7, pad)]) + (pad < 6 ? u (" Pulsa otra vez para cancelarla.") : juce::String());
            }
            case PadMode::count: break;
        }
        return {};
    }

    // =====================================================================================
    // Pistas separadas
    // =====================================================================================
    juce::File DjComponent::stemsFolder (const juce::File& song) const
    {
        const auto id = song.getFullPathName() + "|" + juce::String (song.getSize()) + "|" + juce::String (song.getLastModificationTime().toMilliseconds());
        return settings.getFile().getSiblingFile ("dj-pistas").getChildFile (juce::String::toHexString (id.hashCode64()));
    }

    /** Las pistas ocupan: se guardan las últimas usadas, hasta 4 GB. */
    void DjComponent::trimStemsCache() const
    {
        constexpr juce::int64 limit = 4LL * 1024 * 1024 * 1024;
        struct Entry { juce::File folder; juce::int64 size, used; };
        std::vector<Entry> entries;
        juce::int64 total = 0;
        for (const auto& e : juce::RangedDirectoryIterator (settings.getFile().getSiblingFile ("dj-pistas"), false, "*", juce::File::findDirectories))
        {
            juce::int64 size = 0;
            for (const auto& f : juce::RangedDirectoryIterator (e.getFile(), false, "*", juce::File::findFiles))
                size += f.getFileSize();
            entries.push_back ({ e.getFile(), size, e.getFile().getLastModificationTime().toMilliseconds() });
            total += size;
        }
        std::sort (entries.begin(), entries.end(), [] (const auto& a, const auto& b) { return a.used < b.used; });
        for (size_t i = 0; i + 1 < entries.size() && total > limit; ++i)
        {
            entries[i].folder.deleteRecursively();
            total -= entries[i].size;
        }
    }

    void DjComponent::requestStems (int deck)
    {
        auto& st = deckState (deck);
        if (st.info == nullptr || st.loading || st.stemsProgress != nullptr || dj.player (deck).hasStems())
            return;
        const auto folder = stemsFolder (st.info->file);
        const separation::ModelInfo* model = nullptr;
        if (! folder.isDirectory())
        {
            // El modelo elegido en el separador; si no está instalado, cualquiera que lo esté
            model = separation::findModel (settings.getValue ("separator.model", separation::defaultModel().id));
            if (model == nullptr || ! separation::isInstalled (*model))
            {
                model = nullptr;
                for (const auto& m : separation::modelCatalog())
                    if (model == nullptr && separation::isInstalled (m))
                        model = &m;
            }
            if (model == nullptr)
            {
                showMessage (u ("Para separar pistas hace falta el modelo de IA: descárgalo una vez en «Separador de pistas»."));
                return;
            }
        }
        auto progress = std::make_shared<std::atomic<double>> (0.0);
        st.stemsProgress = progress;
        const auto file = st.info->file;
        const std::weak_ptr<TrackInfo> song = st.info;
        const auto ffmpeg = fileFromPath (settings.getValue ("converter.ffmpegFolder"));
        const bool gpu = settings.getBoolValue ("separator.gpu", true);
        if (model != nullptr && separator == nullptr)
            separator = std::make_shared<separation::StemSeparator>();
        std::weak_ptr<bool> weak = alive;
        if (model != nullptr)
            showMessage (u ("Separando las pistas de «") + st.info->name + u ("». Sin tarjeta gráfica puede tardar varios minutos; se guardan para la próxima vez."));
        stemsPool.addJob ([this, weak, deck, song, file, folder, ffmpeg, gpu, model, progress, engineOfStems = separator]
        {
            const auto keep = [weak, song] { return ! weak.expired() && ! song.expired(); };
            juce::String error;
            auto set = std::make_shared<std::unique_ptr<practice::StemSet>>();
            const auto run = [&]
            {
                if (! folder.isDirectory())
                {
                    auto track = practice::loadTrack (file, ffmpeg, error, [&keep] { return ! keep(); });
                    if (track == nullptr)
                        return;
                    const double rate = track->sampleRate;
                    const int length = track->audio.getNumSamples();
                    auto mix = separation::resample (track->audio, rate, separation::modelSampleRate);
                    track.reset();
                    if (! engineOfStems->isLoaded())
                    {
                        separation::Options options;
                        options.useGpu = gpu;
                        error = engineOfStems->load (separation::installedModelFiles (*model), model->stems, options);
                        if (error.isNotEmpty())
                            return;
                    }
                    engineOfStems->setPasses (1);
                    separation::StemSeparator::Stems stems;
                    error = engineOfStems->separate (mix, stems, [&] (double p) { progress->store (p * 0.9); return keep(); });
                    if (error.isNotEmpty() || stems.size() < 4)
                        return;
                    // Con el modelo de seis pistas, guitarra y piano van con «otros»
                    for (size_t k = 4; k < stems.size(); ++k)
                        for (int c = 0; c < 2; ++c)
                            stems[separation::other].addFrom (c, 0, stems[k], c, 0, std::min (stems[k].getNumSamples(), stems[separation::other].getNumSamples()));
                    // Se escriben en una carpeta provisional: solo cuenta si están las cuatro
                    const auto temp = folder.getSiblingFile (folder.getFileName() + ".tmp");
                    temp.deleteRecursively();
                    if (! temp.createDirectory())
                    {
                        error = u ("No se puede crear ") + temp.getFullPathName();
                        return;
                    }
                    juce::FlacAudioFormat flac;
                    for (int k = 0; k < 4; ++k)
                    {
                        auto audio = separation::resample (stems[static_cast<size_t> (stemSource[k])], separation::modelSampleRate, rate);
                        stems[static_cast<size_t> (stemSource[k])].setSize (0, 0);
                        audio.setSize (2, length, true, true);
                        std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (temp.getChildFile (stemFiles[k]));
                        auto writer = flac.createWriterFor (stream, juce::AudioFormatWriterOptions{}.withSampleRate (rate).withNumChannels (2).withBitsPerSample (16));
                        if (writer == nullptr || ! writer->writeFromAudioSampleBuffer (audio, 0, length))
                        {
                            writer.reset();
                            temp.deleteRecursively();
                            error = u ("Error al escribir (¿disco lleno?).");
                            return;
                        }
                        progress->store (0.9 + 0.02 * (k + 1));
                    }
                    if (! temp.moveFileTo (folder))
                    {
                        error = u ("No se puede crear ") + folder.getFullPathName();
                        return;
                    }
                }
                // A memoria, en 16 bits
                auto loaded = std::make_unique<practice::StemSet>();
                juce::AudioFormatManager formats;
                formats.registerBasicFormats();
                juce::AudioBuffer<float> block (2, 65536);
                for (int k = 0; k < 4 && keep(); ++k)
                {
                    const std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (folder.getChildFile (stemFiles[k])));
                    if (reader == nullptr)
                    {
                        folder.deleteRecursively();
                        error = u ("Las pistas guardadas estaban dañadas y se han borrado: vuelve a separarlas.");
                        return;
                    }
                    auto& data = loaded->samples[static_cast<size_t> (k)];
                    data.resize (static_cast<size_t> (reader->lengthInSamples) * 2);
                    for (juce::int64 pos = 0; pos < reader->lengthInSamples; pos += block.getNumSamples())
                    {
                        const int n = static_cast<int> (std::min<juce::int64> (block.getNumSamples(), reader->lengthInSamples - pos));
                        reader->read (&block, 0, n, pos, true, true);
                        for (int c = 0; c < 2; ++c)
                        {
                            const float* from = block.getReadPointer (c);
                            for (int i = 0; i < n; ++i)
                                data[static_cast<size_t> (2 * (pos + i) + c)] = static_cast<std::int16_t> (juce::jlimit (-32768, 32767, juce::roundToInt (from[i] * 32768.0f)));
                        }
                    }
                }
                folder.setLastModificationTime (juce::Time::getCurrentTime());
                if (keep())
                    *set = std::move (loaded);
            };
            run();
            juce::MessageManager::callAsync ([this, weak, deck, song, set, error, progress]
            {
                if (weak.lock() == nullptr)
                    return;
                auto& s = deckState (deck);
                if (s.stemsProgress == progress)
                    s.stemsProgress = nullptr;
                if (song.lock() != s.info || s.info == nullptr)
                    return;
                if (*set != nullptr)
                {
                    dj.player (deck).setStems (std::move (*set));
                    for (int k = 0; k < 4; ++k)
                        dj.player (deck).setStemGain (k, s.stemOn[static_cast<size_t> (k)] ? 1.0f : 0.0f);
                    showMessage (u ("Pistas listas en el plato ") + deckLetter (deck) + u (": los pads «PISTAS» las quitan o las dejan solas."));
                    trimStemsCache();
                }
                else if (error.isNotEmpty())
                    showMessage (error);
                refreshDeck (deck);
            });
        });
        refreshDeck (deck);
    }

    void DjComponent::toggleStem (int deck, int stem)
    {
        auto& st = deckState (deck);
        if (! dj.player (deck).hasStems())
        {
            requestStems (deck);
            return;
        }
        auto& on = st.stemOn[static_cast<size_t> (stem)];
        on = ! on;
        dj.player (deck).setStemGain (stem, on ? 1.0f : 0.0f);
        refreshDeck (deck);
    }

    void DjComponent::soloStem (int deck, int stem)
    {
        auto& st = deckState (deck);
        if (! dj.player (deck).hasStems())
        {
            requestStems (deck);
            return;
        }
        const bool already = std::count (st.stemOn.begin(), st.stemOn.end(), true) == 1 && st.stemOn[static_cast<size_t> (stem)];
        for (int k = 0; k < 4; ++k)
        {
            st.stemOn[static_cast<size_t> (k)] = already || k == stem;
            dj.player (deck).setStemGain (k, st.stemOn[static_cast<size_t> (k)] ? 1.0f : 0.0f);
        }
        refreshDeck (deck);
    }

    // =====================================================================================
    // Efectos y muestras
    // =====================================================================================
    void DjComponent::setFxUnit (int unit, const FxUnitState& s)
    {
        auto& f = fxUnits[static_cast<size_t> (unit)];
        f = s;
        f.type = juce::jlimit (1, dsp::DjBeatFx::numTypes - 1, f.type);
        f.beatIndex = juce::jlimit (0, numFxBeats - 1, f.beatIndex);
        f.amount = juce::jlimit (0.0, 1.0, f.amount);
        dj.setFxUnit (unit, static_cast<dj::DjEngine::FxType> (f.type), f.on, f.amount, fxBeatChoices[f.beatIndex]);
        for (int t = 0; t <= numDecks; ++t)
            dj.setFxAssign (unit, t, f.assigned[static_cast<size_t> (t)]);
        fxPanel->refresh();
        mixer->refreshAssigns();
    }

    void DjComponent::triggerSample (int slot, bool down)
    {
        auto& s = dj.getSampler();
        if (s.getSample (slot) == nullptr)
            return;
        const auto mode = s.getMode (slot);
        if (down)
        {
            if (mode == dj::DjSampler::Mode::loop && s.isPlaying (slot))
                s.stop (slot);
            else
                s.trigger (slot);
        }
        else if (mode == dj::DjSampler::Mode::hold)
            s.stop (slot);
    }

    void DjComponent::updateSamplerSpeeds()
    {
        const int master = dj.getSyncMaster();
        const double bpm = master >= 0 ? currentBpm (master) : 0.0;
        for (int i = 0; i < dj::DjSampler::numSlots; ++i)
        {
            const auto& s = samples[static_cast<size_t> (i)];
            double speed = 1.0;
            if (s.sync && s.bpm > 0.0 && bpm > 0.0)
            {
                speed = bpm / s.bpm;
                while (speed > 1.42) speed *= 0.5;
                while (speed < 0.70) speed *= 2.0;
            }
            dj.getSampler().setSpeed (i, speed);
        }
    }

    void DjComponent::loadSample (int slot, const juce::File& file)
    {
        if (! juce::isPositiveAndBelow (slot, dj::DjSampler::numSlots) || ! file.existsAsFile())
            return;
        const auto ffmpeg = fileFromPath (settings.getValue ("converter.ffmpegFolder"));
        std::weak_ptr<bool> weak = alive;
        pool.addJob ([this, weak, slot, file, ffmpeg]
        {
            juce::String error;
            auto track = std::make_shared<std::unique_ptr<practice::Track>> (practice::loadTrack (file, ffmpeg, error, [weak] { return weak.expired(); }));
            juce::MessageManager::callAsync ([this, weak, slot, file, track, error]
            {
                if (weak.lock() == nullptr)
                    return;
                if (*track == nullptr)
                {
                    showMessage (file.getFileName() + ": " + error);
                    return;
                }
                if ((*track)->lengthSeconds() > 120.0)
                {
                    showMessage (u ("Las muestras pueden durar hasta 2 minutos: carga esa canción en un plato."));
                    return;
                }
                auto& s = samples[static_cast<size_t> (slot)];
                if (s.file != file)
                {
                    s.mode = 0;
                    s.gainDb = 0.0;
                    s.sync = false;
                }
                s.file = file;
                s.name = file.getFileNameWithoutExtension();
                s.bpm = guessLoopBpm ((*track)->lengthSeconds());
                dj.getSampler().setMode (slot, static_cast<dj::DjSampler::Mode> (s.mode));
                dj.getSampler().setGain (slot, juce::Decibels::decibelsToGain (static_cast<float> (s.gainDb)));
                dj.getSampler().setSample (slot, std::move (*track)).reset();
                saveSampler();
                samplerPanel->refresh();
                refreshAll();
            });
        });
    }

    void DjComponent::chooseSample (int slot)
    {
        chooser = std::make_unique<juce::FileChooser> (u ("Muestra para el pad ") + juce::String (slot % dj::DjSampler::slotsPerBank + 1), juce::File(), practice::trackPatterns());
        std::weak_ptr<bool> weak = alive;
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this, weak, slot] (const juce::FileChooser& fc)
        {
            if (weak.lock() != nullptr && fc.getResult() != juce::File())
                loadSample (slot, fc.getResult());
        });
    }

    void DjComponent::showSampleMenu (int slot, juce::Component& target)
    {
        const auto& s = samples[static_cast<size_t> (slot)];
        const bool full = dj.getSampler().getSample (slot) != nullptr;
        juce::PopupMenu m, volume;
        m.addItem (1, u ("Elegir un archivo..."));
        m.addSeparator();
        m.addItem (10, u ("Suena una vez"), full, s.mode == 0);
        m.addItem (11, u ("Se repite (otro clic la para)"), full, s.mode == 1);
        m.addItem (12, u ("Suena mientras aprietas"), full, s.mode == 2);
        m.addSeparator();
        m.addItem (13, u ("Al tempo del plato maestro") + (s.bpm > 0.0 ? " (" + number (s.bpm, 1) + " BPM)" : juce::String()), full && s.bpm > 0.0, s.sync);
        for (int k = 0; k < 7; ++k)
            volume.addItem (20 + k, (k < 2 ? "+" : "") + juce::String (6 - 3 * k) + " dB", true, juce::roundToInt (s.gainDb) == 6 - 3 * k);
        m.addSubMenu (u ("Volumen"), volume, full);
        m.addSeparator();
        m.addItem (2, u ("Vaciar"), full);
        std::weak_ptr<bool> weak = alive;
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&target), [this, weak, slot] (int r)
        {
            if (weak.lock() == nullptr || r == 0)
                return;
            auto& sample = samples[static_cast<size_t> (slot)];
            auto& player = dj.getSampler();
            if (r == 1)
            {
                chooseSample (slot);
                return;
            }
            if (r == 2)
            {
                sample = {};
                player.setSample (slot, nullptr).reset();
            }
            else if (r >= 10 && r <= 12)
            {
                sample.mode = r - 10;
                player.setMode (slot, static_cast<dj::DjSampler::Mode> (sample.mode));
            }
            else if (r == 13)
                sample.sync = ! sample.sync;
            else if (r >= 20)
            {
                sample.gainDb = 6 - 3 * (r - 20);
                player.setGain (slot, juce::Decibels::decibelsToGain (static_cast<float> (sample.gainDb)));
            }
            updateSamplerSpeeds();
            saveSampler();
            samplerPanel->refresh();
        });
    }

    void DjComponent::saveSampler()
    {
        juce::XmlElement root ("MUESTRAS");
        for (int i = 0; i < dj::DjSampler::numSlots; ++i)
            if (const auto& s = samples[static_cast<size_t> (i)]; s.file != juce::File())
            {
                auto* e = root.createNewChildElement ("M");
                e->setAttribute ("n", i);
                e->setAttribute ("archivo", s.file.getFullPathName());
                e->setAttribute ("modo", s.mode);
                e->setAttribute ("db", s.gainDb);
                e->setAttribute ("sync", s.sync ? 1 : 0);
            }
        settings.setValue (Keys::sampler, root.toString (juce::XmlElement::TextFormat().singleLine()));
    }

    void DjComponent::loadSampler()
    {
        const auto xml = settings.getXmlValue (Keys::sampler);
        if (xml == nullptr)
            return;
        for (auto* e : xml->getChildWithTagNameIterator ("M"))
        {
            const int slot = e->getIntAttribute ("n", -1);
            const auto file = fileFromPath (e->getStringAttribute ("archivo"));
            if (! juce::isPositiveAndBelow (slot, dj::DjSampler::numSlots) || ! file.existsAsFile())
                continue;
            auto& s = samples[static_cast<size_t> (slot)];
            s.file = file;
            s.mode = juce::jlimit (0, 2, e->getIntAttribute ("modo"));
            s.gainDb = juce::jlimit (-60.0, 12.0, e->getDoubleAttribute ("db"));
            s.sync = e->getBoolAttribute ("sync");
            loadSample (slot, file);
        }
    }

    // =====================================================================================
    // Grabación
    // =====================================================================================
    juce::String DjComponent::startRecording()
    {
        const auto file = recordingsFolder().getChildFile (u ("Sesión ") + juce::Time::getCurrentTime().formatted ("%Y-%m-%d %H-%M-%S") + ".wav");
        const auto e = dj.startRecording (file);
        showMessage (e.isEmpty() ? u ("Grabando en ") + file.getFullPathName() : e);
        if (e.isEmpty())
        {
            tracklist.clear();
            tracklistFor = file;
            for (int d = 0; d < numDecks; ++d)
            {
                deckState (d).loggedInRecording = false;
                if (dj.player (d).isPlaying())
                    logTrack (d);
            }
        }
        toolbar->update();
        return e;
    }

    void DjComponent::logTrack (int deck)
    {
        auto& st = deckState (deck);
        if (! dj.isRecording() || st.info == nullptr || st.loggedInRecording)
            return;
        st.loggedInRecording = true;
        tracklist.emplace_back (dj.recordedSeconds(), (st.info->artist.isNotEmpty() ? st.info->artist + " - " : juce::String()) + st.info->name);
    }

    /** Lista de temas junto a la grabación: .txt legible y .cue (para reproductores y editores). */
    void DjComponent::writeTracklist()
    {
        if (tracklist.empty() || tracklistFor == juce::File())
            return;
        juce::String txt, cue;
        cue << "TITLE \"" << tracklistFor.getFileNameWithoutExtension() << "\"\r\n"
            << "FILE \"" << tracklistFor.getFileName() << "\" WAVE\r\n";
        int n = 0;
        for (const auto& [seconds, name] : tracklist)
        {
            ++n;
            const auto total = static_cast<int> (seconds);
            txt << juce::String (n).paddedLeft ('0', 2) << ". " << juce::String (total / 3600) << ":"
                << juce::String ((total / 60) % 60).paddedLeft ('0', 2) << ":" << juce::String (total % 60).paddedLeft ('0', 2)
                << "  " << name << "\r\n";
            // En el .cue el primer tema empieza en 0 (los reproductores lo esperan así)
            const auto frames = n == 1 ? 0 : static_cast<int> (std::floor (seconds * 75.0));
            cue << "  TRACK " << juce::String (n).paddedLeft ('0', 2) << " AUDIO\r\n"
                << "    TITLE \"" << name.replaceCharacter ('"', '\'') << "\"\r\n"
                << "    INDEX 01 " << juce::String (frames / 75 / 60).paddedLeft ('0', 2) << ":"
                << juce::String ((frames / 75) % 60).paddedLeft ('0', 2) << ":" << juce::String (frames % 75).paddedLeft ('0', 2) << "\r\n";
        }
        tracklistFor.withFileExtension ("txt").replaceWithText (txt, false, false, "\r\n");
        tracklistFor.withFileExtension ("cue").replaceWithText (cue, false, false, "\r\n");
    }

    void DjComponent::stopRecording()
    {
        const bool was = dj.isRecording();
        dj.stopRecording();
        if (! was)
            return;
        writeTracklist();
        showMessage (u ("Sesión guardada: ") + dj.recordingFile().getFullPathName() + u (" (") + clock (dj.recordedSeconds()) + ")"
                     + (dj.droppedBlocks() > 0 ? u (" · aviso: el disco no dio abasto y faltan trozos") : juce::String()));
        toolbar->update();
    }

    void DjComponent::showRecordingsMenu (juce::Component& target)
    {
        const auto f = dj.recordingFile();
        juce::PopupMenu menu;
        menu.addItem (1, u ("Abrir la carpeta de grabaciones"));
        menu.addSeparator();
        const bool canPolish = ! dj.isRecording();
        const auto which = f.existsAsFile() ? u ("la última grabación") : u ("una grabación...");
        menu.addItem (2, u ("Pulir ") + which + u (" para publicarla (-14 LUFS, plataformas)"), canPolish);
        menu.addItem (3, u ("Pulir ") + which + u (", más fuerte (-9 LUFS, estilo club)"), canPolish);
        juce::Component::SafePointer<DjComponent> safe (this);
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&target), [safe, f] (int r)
        {
            if (safe == nullptr || r == 0)
                return;
            if (r == 1)
            {
                if (f.existsAsFile())
                    f.revealToUser();
                else
                {
                    safe->recordingsFolder().createDirectory();
                    safe->recordingsFolder().startAsProcess();
                }
                return;
            }
            const double lufs = r == 2 ? -14.0 : -9.0;
            const auto done = [safe] (juce::String message) { if (safe != nullptr) safe->showMessage (message); };
            if (f.existsAsFile())
            {
                launchPolish (f, lufs, done);
                return;
            }
            safe->chooser = std::make_unique<juce::FileChooser> (u ("Grabación que quieres pulir"), safe->recordingsFolder(), "*.wav;*.flac;*.aif;*.aiff");
            safe->chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                                        [lufs, done] (const juce::FileChooser& fc) { launchPolish (fc.getResult(), lufs, done); });
        });
    }

    // =====================================================================================
    // Opciones
    // =====================================================================================
    void DjComponent::updateHardware()
    {
        dj.setCrossfaderSharp (settings.getBoolValue (Keys::sharp, false));
        dj.setLimiter (settings.getBoolValue (Keys::limiter, true));
        dj.setCueMode (settings.getIntValue (Keys::cueMode, 1) == 2 ? dj::DjEngine::CueMode::split : dj::DjEngine::CueMode::outputs34);
        dj.setBooth (settings.getBoolValue (Keys::booth, false), mixer->boothKnob.getValue());
        mixer->boothKnob.setEnabled (settings.getBoolValue (Keys::booth, false));
        cueWarned = false;
    }

    void DjComponent::showOptions (juce::Component& target)
    {
        juce::PopupMenu m;
        const int cueMode = settings.getIntValue (Keys::cueMode, 1), style = settings.getIntValue (Keys::waveStyle, 0);
        m.addSectionHeader (u ("Mezclador"));
        m.addItem (1, u ("Crossfader de corte rápido (para scratch)"), true, settings.getBoolValue (Keys::sharp, false));
        m.addItem (2, u ("Limitador en el máster (no pasa de -0,3 dB)"), true, settings.getBoolValue (Keys::limiter, true));
        m.addItem (3, u ("Ganancia automática al cargar (todas a -14 LUFS)"), true, settings.getBoolValue (Keys::autoGain, true));
        m.addSectionHeader (u ("Auriculares"));
        m.addItem (4, u ("Por las salidas 3-4 (interfaz de 4 salidas)"), true, cueMode == 1);
        m.addItem (5, u ("Dividido: sala en mono por la izquierda, auriculares por la derecha"), true, cueMode == 2);
        m.addSectionHeader (u ("Cabina"));
        m.addItem (6, u ("Salida de cabina por las salidas 5-6"), true, settings.getBoolValue (Keys::booth, false));
        m.addSectionHeader (u ("Ondas"));
        m.addItem (7, u ("Tres bandas superpuestas"), true, style == 0);
        m.addItem (8, u ("Un color según la banda que manda"), true, style == 1);
        juce::Component::SafePointer<DjComponent> safe (this);
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&target), [safe] (int r)
        {
            if (safe == nullptr || r == 0)
                return;
            auto& s = safe->settings;
            const auto flip = [&s] (const char* key, bool fallback) { s.setValue (key, ! s.getBoolValue (key, fallback)); };
            switch (r)
            {
                case 1: flip (Keys::sharp, false); break;
                case 2: flip (Keys::limiter, true); break;
                case 3: flip (Keys::autoGain, true); break;
                case 4: s.setValue (Keys::cueMode, 1); break;
                case 5: s.setValue (Keys::cueMode, 2); break;
                case 6: flip (Keys::booth, false); break;
                case 7: s.setValue (Keys::waveStyle, juce::var (0)); break;
                case 8: s.setValue (Keys::waveStyle, 1); break;
                default: break;
            }
            safe->updateHardware();
            if (r == 6 && s.getBoolValue (Keys::booth, false))
                if (auto* device = safe->engine.getDeviceManager().getCurrentAudioDevice();
                    device == nullptr || device->getActiveOutputChannels().countNumberOfSetBits() < 6)
                    safe->showMessage (u ("La cabina necesita una interfaz con 6 salidas activas (actívalas en «Ajustes»)."));
            safe->refreshAll();
        });
    }

    void DjComponent::setDeckCount (int count)
    {
        count = count == 4 ? 4 : 2;
        if (count < visibleDecks)
            for (int d = count; d < numDecks; ++d)
                if (dj.player (d).isPlaying())
                {
                    showMessage (u ("Para volver a dos platos, para antes el plato ") + deckLetter (d) + ".");
                    return;
                }
        visibleDecks = count;
        settings.setValue (Keys::decks, count);
        relayout();
        refreshAll();
    }

    // =====================================================================================
    // Biblioteca
    // =====================================================================================
    juce::File DjComponent::tracksFile() const { return settings.getFile().getSiblingFile ("dj-canciones.xml"); }
    juce::File DjComponent::listsFile() const  { return settings.getFile().getSiblingFile ("dj-listas.xml"); }

    void DjComponent::libraryChanged (bool lists)
    {
        (lists ? listsDirty : tracksDirty) = true;
        saveCountdown = 120;             // unos 4 s sin cambios
    }

    void DjComponent::saveLibrary()
    {
        bool ok = true;
        if (std::exchange (tracksDirty, false))
            ok = library.saveTracks (tracksFile());
        if (std::exchange (listsDirty, false))
            ok = library.saveLists (listsFile()) && ok;
        if (! ok && toolbar != nullptr)
            showMessage (u ("No se ha podido guardar la biblioteca de la mesa (¿disco lleno?)."));
    }

    void DjComponent::storeAnalysis (const TrackInfo& info)
    {
        auto& r = library.touch (info.file);
        r.analysed = true;
        r.bpm = info.bpm;
        r.beats = info.beats;
        r.key = info.key;
        r.camelot = info.camelot;
        r.lufs = info.lufs;
        if (info.duration > 0.0)
            r.duration = info.duration;
        if (! info.wave.columns.empty())
            r.mini = dj::miniWave (info.wave);
        libraryChanged();
    }

    void DjComponent::storeCues (int deck)
    {
        const auto& st = deckState (deck);
        if (st.info == nullptr)
            return;
        auto* r = library.find (st.info->file.getFullPathName());
        if (r == nullptr || (juce::exactlyEqual (r->cue, st.cuePoint) && r->hot == st.hot && r->loops == st.loops))
            return;
        r->cue = st.cuePoint;
        r->hot = st.hot;
        r->loops = st.loops;
        libraryChanged();
    }

    void DjComponent::applyAutoGain (int deck)
    {
        const auto* t = deckState (deck).info.get();
        if (t == nullptr || t->lufs < -70.0 || ! settings.getBoolValue (Keys::autoGain, true))
            return;
        mixer->channels[static_cast<size_t> (deck)].trim.setValue (juce::jlimit (-24.0, 12.0, autoGainTargetLufs - t->lufs), juce::sendNotificationSync);
    }

    void DjComponent::queueAnalysis (const std::vector<juce::String>& paths)
    {
        int queued = 0;
        for (const auto& path : paths)
        {
            const auto* r = library.find (path);
            if ((r != nullptr && r->analysed && r->mini.isNotEmpty()) || queuedAnalyses.contains (path))
                continue;
            queuedAnalyses.add (path);
            startBackgroundAnalysis (juce::File (path));
            ++queued;
        }
        showMessage (queued == 0 ? u ("Todas las canciones de la lista están analizadas.")
                                 : u ("Analizando ") + juce::String (queued) + u (" canciones en segundo plano..."));
    }

    void DjComponent::startBackgroundAnalysis (const juce::File& f)
    {
        ++pendingAnalyses;
        std::weak_ptr<bool> weak = alive;
        const auto ffmpeg = fileFromPath (settings.getValue ("converter.ffmpegFolder"));
        analysisPool.addJob ([this, weak, f, ffmpeg]
        {
            if (weak.expired())
                return;
            const auto keep = [weak] { return ! weak.expired(); };
            juce::String error;
            auto info = std::make_shared<TrackInfo>();
            info->file = f;
            bool ok = false;
            if (const auto track = practice::loadTrack (f, ffmpeg, error, [&keep] { return ! keep(); }))
            {
                info->duration = track->lengthSeconds();
                info->wave = dj::computeBandWave (track->audio, track->sampleRate);
                ok = analyseInto (*info, track->audio, track->sampleRate, info->wave, keep);
            }
            juce::MessageManager::callAsync ([this, weak, info, ok]
            {
                if (weak.lock() == nullptr)
                    return;
                --pendingAnalyses;
                queuedAnalyses.removeString (info->file.getFullPathName());
                if (ok)
                {
                    // Lo que ya estuviera corregido a mano (tempo, rejilla) no se pisa: solo faltaba la onda
                    if (auto* r = library.find (info->file.getFullPathName()); r != nullptr && r->analysed)
                    {
                        r->mini = dj::miniWave (info->wave);
                        libraryChanged();
                    }
                    else
                        storeAnalysis (*info);
                }
                if (pendingAnalyses == 0)
                {
                    showMessage (u ("Análisis terminado."));
                    libraryView->refreshTracks();
                }
                else
                    showMessage (u ("Analizando: quedan ") + juce::String (pendingAnalyses) + "...");
                libraryView->repaintTable();
            });
        });
    }

    void DjComponent::previewTrack (const juce::String& path, double fraction)
    {
        auto& p = dj.previewPlayer();
        if (path == previewPath && p.getTrack() != nullptr)
        {
            p.seek (fraction * p.getTrack()->lengthSeconds());
            p.play();
            return;
        }
        if (settings.getIntValue (Keys::cueMode, 1) == 1)
        {
            int outputs = 0;
            if (auto* device = engine.getDeviceManager().getCurrentAudioDevice())
                outputs = device->getActiveOutputChannels().countNumberOfSetBits();
            if (outputs < 4)
            {
                showMessage (u ("La preescucha va por los auriculares: hacen falta 4 salidas activas, o elige «Dividido» en «Opciones»."));
                return;
            }
        }
        previewPath = path;
        previewSeek = fraction;
        const juce::File file (path);
        const auto ffmpeg = fileFromPath (settings.getValue ("converter.ffmpegFolder"));
        std::weak_ptr<bool> weak = alive;
        pool.addJob ([this, weak, path, file, ffmpeg]
        {
            juce::String error;
            auto track = std::make_shared<std::unique_ptr<practice::Track>> (practice::loadTrack (file, ffmpeg, error, [weak] { return weak.expired(); }));
            juce::MessageManager::callAsync ([this, weak, path, track, error, file]
            {
                if (weak.lock() == nullptr || path != previewPath)
                    return;
                if (*track == nullptr)
                {
                    previewPath.clear();
                    showMessage (file.getFileName() + ": " + error);
                    return;
                }
                auto& player = dj.previewPlayer();
                // Al mismo volumen que los demás, si se sabe su sonoridad
                const auto* r = library.find (path);
                player.setVolume (r != nullptr && r->lufs > -70.0 ? juce::Decibels::decibelsToGain (static_cast<float> (juce::jlimit (-24.0, 6.0, autoGainTargetLufs - r->lufs))) : 1.0f);
                const double length = (*track)->lengthSeconds();
                player.setTrack (std::move (*track)).reset();
                player.seek (previewSeek * length);
                player.play();
                showMessage (u ("Preescuchando «") + dj::Library::displayTitle (path, r) + u ("» por los auriculares. Clic en el icono de los auriculares de la fila para parar."));
            });
        });
        libraryView->repaintTable();
    }

    void DjComponent::stopPreview()
    {
        previewPath.clear();
        dj.previewPlayer().pause();
        dj.previewPlayer().setTrack (nullptr).reset();
        libraryView->repaintTable();
    }

    // =====================================================================================
    // Archivos arrastrados y teclado
    // =====================================================================================
    bool DjComponent::isInterestedInFileDrag (const juce::StringArray& files) { return ! files.isEmpty(); }

    void DjComponent::filesDropped (const juce::StringArray& files, int x, int y)
    {
        const juce::File first (files[0]);
        if (first.isDirectory())
        {
            for (const auto& f : files)
                libraryView->addFolder (juce::File (f));
            return;
        }
        const juce::Point<int> at (x, y);
        if (samplerPanel->isVisible() && samplerPanel->getBounds().contains (at))
        {
            if (const int slot = samplerPanel->slotAt (at - samplerPanel->getPosition()); slot >= 0)
                loadSample (slot, first);
            return;
        }
        if (libraryView->getBounds().contains (at))
        {
            std::vector<juce::String> paths;
            for (const auto& f : files)
                if (juce::File (f).existsAsFile())
                {
                    library.touch (juce::File (f));
                    paths.push_back (f);
                }
            libraryChanged();
            libraryView->addToPrepare (paths);
            showMessage (u ("Añadidas a «") + u ("Preparar") + u ("»."));
            return;
        }
        int deck = -1;
        for (int d = 0; d < visibleDecks; ++d)
            if (deckViews[static_cast<size_t> (d)]->isVisible() && deckViews[static_cast<size_t> (d)]->getBounds().contains (at))
                deck = d;
        if (deck < 0 && waves->getBounds().contains (at))
            deck = juce::jlimit (0, visibleDecks - 1, (y - waves->getY()) * visibleDecks / std::max (1, waves->getHeight()));
        loadDeck (deck >= 0 ? deck : (x < getWidth() / 2 ? 0 : 1), first);
    }

    bool DjComponent::keyPressed (const juce::KeyPress& key)
    {
        if (libraryView->isTyping())
            return false;
        const auto command = keys::find ("dj", key);
        if (command.empty())
            return false;
        if (command == "search")
        {
            libraryView->focusSearch();
            return true;
        }
        dj::Control control {};
        int deck = 0;
        if (! dj::controlFromCommand (command, control, deck))
            return false;
        // Con la tecla mantenida, el sistema la repite: solo cuenta la primera vez
        if (std::none_of (held.begin(), held.end(), [&] (const auto& h) { return h.control == control && h.deck == deck; }))
        {
            held.push_back ({ key, control, deck });
            handleAction ({ control, deck, 1.0f, true, false });
        }
        return true;
    }

    bool DjComponent::keyStateChanged (bool)
    {
        releaseKeys (false);
        return false;
    }

    void DjComponent::focusLost (FocusChangeType) { releaseKeys (true); }

    void DjComponent::releaseKeys (bool all)
    {
        for (size_t i = held.size(); i-- > 0;)
            if (all || ! juce::KeyPress::isKeyCurrentlyDown (held[i].key.getKeyCode()))
            {
                const auto h = held[i];
                held.erase (held.begin() + static_cast<std::ptrdiff_t> (i));
                handleAction ({ h.control, h.deck, 0.0f, false, false });
            }
    }

    // =====================================================================================
    void DjComponent::timerCallback()
    {
        // El dispositivo se paró grabando (interfaz desconectada o cambio de ajustes): se cierra la sesión
        if (dj.takeRecordingInterrupted())
        {
            const auto file = dj.recordingFile();
            stopRecording();
            showMessage (u ("La grabación de la sesión se ha parado porque el dispositivo de audio dejó de funcionar. Se ha guardado hasta ese momento: ")
                         + file.getFullPathName());
        }
        tickMaster();
        for (int d = 0; d < numDecks; ++d)
        {
            auto& st = deckState (d);
            // Un plato sincronizado lleva el tempo del maestro: se apunta para que no salte al soltarlo
            if (dj.isSync (d) && d != dj.getSyncMaster())
                if (const double now = dj.getEffectiveTempo (d); std::abs (now - st.pitch) > 1e-6)
                {
                    st.pitch = now;
                    applyTempo (d);
                }
            // Lo que lleva sonando más de 20 s cuenta como pinchado
            if (st.info != nullptr && ! st.loggedInHistory && audibility (d) > 0.1)
            {
                st.heardSeconds += 1.0 / 30.0;
                if (st.heardSeconds > 20.0)
                {
                    st.loggedInHistory = true;
                    library.logPlay (st.info->file.getFullPathName(), juce::Time::currentTimeMillis(), sessionStarted);
                    libraryChanged();
                    libraryChanged (true);
                    libraryView->rebuildSources();
                    libraryView->repaintTable();
                }
            }
            if (isDeckVisible (d))
                refreshDeck (d);
        }
        updateSamplerSpeeds();
        waves->repaint();
        toolbar->update();
        micPanel->update();
        mixer->update();
        updateLights();
        if (dj.previewPlayer().isPlaying())
            libraryView->repaintTable();

        // La lista marca las canciones cargadas y las compatibles con la que suena: se repinta entera si cambian
        juce::String signature (dj.getSyncMaster());
        for (int d = 0; d < numDecks; ++d)
            signature << (deckState (d).info != nullptr ? deckState (d).info->file.getFullPathName() + juce::String (currentBpm (d), 1) + currentCamelot (d) : juce::String()) << "|";
        if (signature != librarySignature)
        {
            librarySignature = signature;
            libraryView->repaintTable();
        }
        tickAutoDj();
        if (dj.consumeLimiterHits() > 0 && ! toolbar->status.getText().startsWith (u ("Aviso")))
            showMessage (u ("Aviso: el máster pasa de 0 dB (el limitador lo frena). Baja la ganancia o el máster."));

        // Con auriculares por la 3-4 hacen falta 4 salidas activas
        bool anyCue = false;
        for (int d = 0; d < visibleDecks; ++d)
            anyCue = anyCue || dj.isCue (d);
        if (anyCue && settings.getIntValue (Keys::cueMode, 1) == 1)
        {
            int outputs = 0;
            if (auto* device = engine.getDeviceManager().getCurrentAudioDevice())
                outputs = device->getActiveOutputChannels().countNumberOfSetBits();
            if (outputs < 4 && ! cueWarned)
            {
                cueWarned = true;
                showMessage (u ("Aviso: los auriculares van por las salidas 3-4, pero solo hay ") + juce::String (outputs)
                             + u (" salidas activas. Actívalas en «Ajustes» o elige «Dividido» en «Opciones»."));
            }
        }
        else
            cueWarned = false;
        if ((tracksDirty || listsDirty) && --saveCountdown <= 0)
            saveLibrary();
    }

    // =====================================================================================
    // Plato giratorio
    // =====================================================================================
    bool DjComponent::isScratching (int deck) const { return deckState (deck).scratching; }

    void DjComponent::platterTouch (int deck, bool down)
    {
        auto& st = deckState (deck);
        auto& p = dj.player (deck);
        if (down)
        {
            if (st.info == nullptr || st.loading || st.scratching)
                return;
            if (st.move != Move::none)
                cancelMove (deck);                     // la mano manda
            if (st.reverse)
                setReverse (deck, false, st.censoring);
            beginSlip (deck, false);
            st.scratching = true;
            st.scratchTarget = p.getPosition();
            p.vinylFollow (st.scratchTarget);
        }
        else if (st.scratching)
        {
            // Al soltar sigue como estaba: sonando o parado (parado, el disco sirve para buscar)
            st.scratching = false;
            if (! (st.slipping && ! st.loopOn && endSlip (deck)))
                p.vinylEnd();
        }
        refreshDeck (deck);
    }

    void DjComponent::platterScratch (int deck, double turns)
    {
        auto& st = deckState (deck);
        if (! st.scratching || st.info == nullptr || ! std::isfinite (turns))
            return;
        st.scratchTarget = juce::jlimit (0.0, st.info->duration, st.scratchTarget + turns * secondsPerTurn);
        dj.player (deck).vinylFollow (st.scratchTarget);
    }

    void DjComponent::platterBend (int deck, double turnsPerSecond)
    {
        auto& st = deckState (deck);
        if (st.info == nullptr || st.scratching)
            return;
        if (! std::isfinite (turnsPerSecond) || std::abs (turnsPerSecond) < 1e-6)
        {
            if (st.bendUntil > 0.0)
            {
                st.bendUntil = 0.0;
                dj.setNudge (deck, 1.0);
            }
            return;
        }
        // Una vuelta por segundo en el borde: un 12 % más rápido (hasta ±30 %)
        dj.setNudge (deck, 1.0 + juce::jlimit (-0.3, 0.3, turnsPerSecond * 0.12));
        st.bendUntil = nowMs() + 90.0;
        ensureMoveClock();
    }

    // =====================================================================================
    void DjComponent::paint (juce::Graphics&) {}

    void DjComponent::relayout()
    {
        resized();
        if (panelsDropped)
            showMessage (u ("No caben todos los paneles: agranda la ventana o esconde alguno."));
    }

    void DjComponent::resized()
    {
        if (libraryView == nullptr)
            return;
        auto r = getLocalBounds().reduced (8, 5);
        constexpr int gap = 4;
        toolbar->setBounds (r.removeFromTop (toolbar->heightFor (r.getWidth())));
        r.removeFromTop (gap);
        const bool big = settings.getBoolValue (Keys::bigLibrary, false);
        const bool four = visibleDecks == 4;
        const int row = four ? juce::jlimit (30, 56, r.getHeight() * 6 / 100) : juce::jlimit (42, 90, r.getHeight() * 95 / 1000);
        // Lo que no puede faltar: las ondas, los platos y unas filas de la biblioteca. Los paneles, si queda sitio
        int spare = r.getHeight() - row * visibleDecks - gap - (big ? 0 : four ? 300 : 214) - gap - 130;
        panelsDropped = false;
        const auto panel = [&] (juce::Component& c, const char* key, int height)
        {
            const bool wanted = settings.getBoolValue (key, false), show = wanted && spare >= height + gap;
            panelsDropped = panelsDropped || (wanted && ! show);
            c.setVisible (show);
            if (show)
                spare -= height + gap;
            if (show)
            {
                c.setBounds (r.removeFromTop (height));
                r.removeFromTop (gap);
            }
        };
        waves->setBounds (r.removeFromTop (row * visibleDecks));
        r.removeFromTop (gap);
        panel (*fxPanel, Keys::showFx, 32);
        panel (*samplerPanel, Keys::showSampler, 44);
        panel (*micPanel, Keys::showMic, 48);

        mixer->setVisible (! big);
        for (int d = 0; d < numDecks; ++d)
            deckViews[static_cast<size_t> (d)]->setVisible (! big && d < visibleDecks);
        if (! big)
        {
            // La biblioteca se queda al menos con unas filas
            const int room = r.getHeight() - 130;
            const int height = four ? juce::jlimit (300, 430, std::min (room, r.getHeight() * 62 / 100)) : juce::jlimit (214, 340, std::min (room, r.getHeight() * 55 / 100));
            auto decks = r.removeFromTop (height);
            r.removeFromTop (gap);
            const int mixerW = std::min (mixer->idealWidth(), decks.getWidth() * (four ? 40 : 30) / 100);
            const int side = (decks.getWidth() - mixerW - 2 * gap) / 2;
            auto left = decks.removeFromLeft (side);
            auto right = decks.removeFromRight (side);
            mixer->setBounds (decks.reduced (gap, 0));
            if (four)
            {
                const int h = (height - gap) / 2;
                deckViews[0]->setBounds (left.removeFromTop (h));
                deckViews[2]->setBounds (left.withTrimmedTop (gap));
                deckViews[1]->setBounds (right.removeFromTop (h));
                deckViews[3]->setBounds (right.withTrimmedTop (gap));
            }
            else
            {
                deckViews[0]->setBounds (left);
                deckViews[1]->setBounds (right);
            }
        }
        libraryView->setBounds (r);
        // El número de platos cambia la distribución de los paneles aunque su tamaño no cambie
        mixer->resized();
        fxPanel->resized();
        waves->resized();
        toolbar->update();
    }
}
