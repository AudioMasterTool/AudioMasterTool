#pragma once

#include "keys/Shortcuts.h"
#include "core/AudioEngine.h"
#include "core/DeviceHub.h"
#include "dj/DjLibrary.h"
#include "dj/DjMidiMap.h"
#include "dj/DjWave.h"
#include "ui/Widgets.h"

#include <juce_gui_extra/juce_gui_extra.h>

#include <array>
#include <atomic>
#include <map>
#include <memory>
#include <vector>

namespace amt::separation { class StemSeparator; }

namespace amt::modules
{
    /**
        Mesa de DJ con la disposición de los programas del sector: arriba, las ondas de los platos en paralelo; en medio,
        los platos a los lados del mezclador (dos o cuatro); debajo, efectos y muestras si se enseñan, y la biblioteca.

        Este archivo tiene la lógica (transporte, sincronía, pads, efectos, mezcla automática, biblioteca, MIDI); las
        vistas están en DjWaves, DjDeck, DjMixer, DjPanels y DjLibraryView, y lo que comparten, en DjModule.h.
    */
    class DjComponent final : public juce::Component,
                              public juce::FileDragAndDropTarget,
                              public juce::DragAndDropContainer,
                              private juce::Timer
    {
    public:
        DjComponent (AudioEngine& engine, DeviceHub& devices, juce::PropertiesFile& settings);
        ~DjComponent() override;

        void paint (juce::Graphics&) override;
        void resized() override;
        bool keyPressed (const juce::KeyPress& key) override;
        bool keyStateChanged (bool isKeyDown) override;
        void focusLost (FocusChangeType) override;

        bool isInterestedInFileDrag (const juce::StringArray& files) override;
        void filesDropped (const juce::StringArray& files, int x, int y) override;

        static constexpr int numDecks = dj::DjEngine::numDecks;

        /** Datos de la canción de un plato (tras cargar y analizar). */
        struct TrackInfo
        {
            juce::File file;
            juce::String name, artist;
            double duration = 0.0, sampleRate = 44100.0;
            std::vector<float> peaks;              // |muestra| máxima cada peakBin muestras
            int peakBin = 512;
            dj::BandWave wave;                     // onda en tres bandas
            double bpm = 0.0;                      // 0 = sin analizar o sin pulso claro
            std::vector<double> beats;             // segundos
            juce::String key;
            juce::String camelot;                  // «8A»
            double lufs = -100.0;                  // sonoridad integrada (para la ganancia automática)
            bool analysing = false;
        };

        // --- Platos --------------------------------------------------------------------------
        /** Carga en segundo plano. Devuelve un error. */
        juce::String loadDeck (int deck, const juce::File& file);
        void ejectDeck (int deck);
        const TrackInfo* getTrackInfo (int deck) const;
        bool isDeckBusy (int deck) const;
        void togglePlay (int deck);
        void cuePressed (int deck);
        /** CUE como en los reproductores de club: parado en el punto CUE, suena mientras se mantiene. */
        void cueDown (int deck);
        void cueUp (int deck);
        void setPitch (int deck, double ratio);
        double getPitch (int deck) const;
        double currentBpm (int deck) const;
        void setKeyLock (int deck, bool on);

        // --- Sincronía ----------------------------------------------------------------------
        /** SYNC enganchado: el plato sigue el tempo y el pulso del maestro. Devuelve false si no se puede. */
        bool setSync (int deck, bool on);
        /** Plato que marca el tempo; con -1, lo elige el programa (el que más se oye). */
        void setTempoMaster (int deck);
        int getTempoMaster() const noexcept { return dj.getSyncMaster(); }
        /** Con quién se compara un plato (el maestro o, si es él mismo, otro que suene o esté cargado); -1 = nadie. */
        int referenceFor (int deck) const;

        // --- Bucles y saltos -----------------------------------------------------------------
        /** Bucle de n pulsos (1/16 a 64) desde el pulso actual (0 = quitar). */
        bool setBeatLoop (int deck, double beats);
        /** Bucle a la mitad (0,5) o al doble (2), desde el mismo inicio. */
        bool scaleLoop (int deck, double factor);
        void loopIn (int deck);
        void loopOut (int deck);
        /** Sale del bucle o vuelve al último. */
        void reloop (int deck);
        void beatJump (int deck, double beats);
        /** Repite un trocito mientras se aprieta; al soltar, la canción sigue donde habría ido. */
        void rollStart (int deck, double beats);
        void rollEnd (int deck);
        /** Marcha atrás; con 'censor', al soltar vuelve a donde habría ido. */
        void setReverse (int deck, bool on, bool censor);
        void setSlip (int deck, bool on);
        void setQuantize (bool on);
        bool isQuantized() const noexcept { return quantize; }

        // --- Rejilla y tono --------------------------------------------------------------------
        /** Corrige el tempo analizado (×2, ÷2, ×3/2, ×2/3) conservando el primer pulso de compás cercano. */
        void scaleTempo (int deck, double factor);
        /** Mueve la rejilla para que el pulso 1 (primero de compás) caiga donde suena ahora. */
        void setDownbeatHere (int deck);
        /** Mueve toda la rejilla unos milisegundos. */
        void shiftGrid (int deck, double milliseconds);
        /** Olvida el análisis guardado y vuelve a analizar la canción. */
        void reanalyse (int deck);
        /** Tono del plato en semitonos (-6..6, sin cambiar el tempo) e igualarlo con el otro plato por la rueda Camelot. */
        void setKeyShift (int deck, int semitones);
        void keySync (int deck);
        /** Código Camelot con el cambio de tono aplicado. */
        juce::String currentCamelot (int deck) const;

        // --- Pads --------------------------------------------------------------------------------
        enum class PadMode { hotCue, autoLoop, roll, beatJump, slicer, sampler, stems, padFx, savedLoops, moves, keyShift, count };
        static juce::String padModeName (PadMode m);
        static constexpr int numPads = 8;
        void setPadMode (int deck, PadMode m);
        PadMode getPadMode (int deck) const;
        /** Aprieta un pad; con 'alt' (clic derecho o Mayús), su segunda función (borrar, dejar sola la pista...). */
        void padDown (int deck, int pad, bool alt);
        void padUp (int deck, int pad);
        struct PadLook { juce::String text, detail; juce::Colour colour; bool lit = false, enabled = true; };
        PadLook padLook (int deck, int pad) const;
        /** Qué hace ese pad en ese modo, para la ayuda. */
        static juce::String padHelp (PadMode m, int pad);
        void hotCueDown (int deck, int index, bool clear);
        void hotCueUp (int deck, int index);

        // --- Pistas (voz, batería, bajo y otros) --------------------------------------------------
        /** Separa la canción del plato en segundo plano (o carga las pistas ya separadas). */
        void requestStems (int deck);
        void toggleStem (int deck, int stem);
        void soloStem (int deck, int stem);

        // --- Efectos ------------------------------------------------------------------------------
        struct FxUnitState
        {
            int type = 1;
            bool on = false;
            double amount = 0.5;
            int beatIndex = 4;                    // en fxBeatChoices
            std::array<bool, static_cast<size_t> (numDecks) + 1> assigned {};
        };
        void setFxUnit (int unit, const FxUnitState& s);
        const FxUnitState& getFxUnit (int unit) const { return fxUnits[static_cast<size_t> (unit)]; }

        // --- Grabación -----------------------------------------------------------------------------
        juce::String startRecording();
        void stopRecording();

        // --- Plato giratorio (scratch) -----------------------------------------------------
        /** Mano sobre el disco (ratón o jog con sensor de tacto): mientras se toca, la canción sigue al disco. */
        void platterTouch (int deck, bool down);
        /** Gira el disco tocado 'turns' vueltas (positivo = hacia delante). Una vuelta = 1,8 s de canción. */
        void platterScratch (int deck, double turns);
        /** Gira el borde del plato: acelera o frena un poco mientras gira (para cuadrar los golpes a oído). */
        void platterBend (int deck, double turnsPerSecond);
        bool isScratching (int deck) const;
        static constexpr double secondsPerTurn = 60.0 / (100.0 / 3.0);      // disco a 33 1/3 rpm

        // --- Florituras ----------------------------------------------------------------------
        enum class Move { none, brake, spinback, echoOut, roll, sweep, buildUp, count };
        static juce::String moveName (Move m);
        /** Lanza una floritura en un plato; si ya está en marcha, la cancela. Devuelve false si no se puede. */
        bool startMove (int deck, Move m);
        void cancelMove (int deck);
        Move currentMove (int deck) const;

        // --- Mezcla automática y Auto DJ -----------------------------------------------------
        enum class MixStyle { bass16, long32, short8, filter16, echo, cut, count };
        static juce::String mixStyleName (MixStyle s);
        /**
            Mezcla del plato que suena a otro: iguala el tempo, arranca el otro plato en fase y en
            compás, y hace la transición (graves, filtro, eco o corte) durante los pulsos del estilo.
            Si ya hay una mezcla en marcha, la termina en el acto.
        */
        bool startAutoMix();
        bool isAutoMixing() const noexcept;
        /** Progreso de la mezcla: <0 esperando al compás, 0..1 mezclando. */
        double getAutoMixProgress() const noexcept;
        void setAutoMixStyle (MixStyle s);
        MixStyle getAutoMixStyle() const noexcept { return mixStyle; }
        /** De qué plato a cuál iría la mezcla ahora (-1 si no suena nada). */
        std::pair<int, int> autoMixDecks() const;
        /** Auto DJ: va mezclando sola las canciones de la lista, en orden, hasta el final. */
        void setAutoDj (bool on);
        bool isAutoDj() const noexcept { return autoDj; }

        // --- Controladores MIDI ------------------------------------------------------------
        /** Procesa un mensaje de un controlador (o lo usa para aprender, si se está aprendiendo). */
        void handleMidi (const juce::uint8* data, int size, const juce::String& deviceName);
        /** Lo siguiente que llegue se asigna a este mando (de este plato). */
        void startLearning (dj::Control c, int deck);
        void cancelLearning() { learning = false; }
        bool isLearning() const noexcept { return learning; }
        dj::MidiMap& mapFor (const juce::String& deviceName);
        /** Importa un mapeo de Mixxx para un dispositivo. Devuelve el resumen (o el error). */
        juce::String importMixxx (const juce::File& file, const juce::String& deviceName);
        void setControllerDevice (const juce::String& deviceName, bool isController);
        bool isControllerDevice (const juce::String& deviceName) const;
        void saveMidiMaps();
        void openMidiPanel();
        std::function<void()> onMidiChanged;          // el panel se refresca

        std::function<void()> onHelp;                 // abre la ayuda de esta página

        struct DeckState;                             // en DjModule.h

    private:
        class WaveStack;
        class DeckView;
        class Platter;
        class MixerView;
        class Toolbar;
        class FxPanel;
        class SamplerPanel;
        class MicPanel;
        class LibraryView;
        struct MoveClock;
        struct AutoMix;
        class MidiPanel;
        struct MidiPoll;

        DeckState& deckState (int deck) const { return *state[static_cast<size_t> (deck)]; }

        void timerCallback() override;
        void refreshDeck (int deck);
        void refreshAll();
        void chooseFile (int deck);
        void showDeckMenu (int deck);
        void analyse (int deck, std::shared_ptr<TrackInfo> info, std::shared_ptr<const juce::AudioBuffer<float>> audio);
        void applyTempo (int deck);
        void applyGrid (int deck);
        void handleAction (const dj::Action& a);
        juce::File midiMapFile() const;
        void loadMidiMaps();
        void showMessage (const juce::String& text);
        juce::File recordingsFolder() const;
        void showRecordingsMenu (juce::Component& target);
        void showOptions (juce::Component& target);
        void setDeckCount (int count);
        /** Recoloca todo tras cambiar lo que se enseña, y avisa si algún panel no cabe. */
        void relayout();
        bool isDeckVisible (int deck) const { return deck < visibleDecks; }
        void updateHardware();                       // salidas, micrófono y cabina según los ajustes

        // Transporte
        double beatPosition (int deck) const;
        /** Salta a 'target' sin perder el compás si está activada la cuantización y suena. */
        void jumpTo (int deck, double target);
        double quantized (int deck, double seconds) const;
        void beginSlip (int deck, bool force);
        /** Si se estaba deslizando, vuelve a donde estaría la canción. */
        bool endSlip (int deck);
        void clearLoop (int deck);
        void setLoopRange (int deck, double a, double b, double beats, double index);
        /** Pone un bucle de 'beats' pulsos desde el pulso 'index' y salta a 'index + offset'. */
        void setLoopAtBeat (int deck, double index, double beats, double offset);
        bool matchTempo (int deck, int reference, bool quiet);
        /** Coloca el plato en el mismo punto del pulso que el otro (también si uno va al doble o a la mitad). */
        void alignTo (int deck, int reference);
        void tickMaster();
        double audibility (int deck) const;
        double sideGain (int deck) const;

        // Florituras, mezcla automática y Auto DJ (moveClock las mueve cada 10 ms mientras haya alguna)
        void ensureMoveClock();
        void tickMoves();
        void tickMove (int deck, double now);
        void endMove (int deck);
        void startDeckForAutoDj (int deck);
        void tickAutoMix (double now);
        void finishAutoMix();
        void tickAutoDj();
        bool loadNextForAutoDj (int deck);

        // Pistas separadas
        juce::File stemsFolder (const juce::File& song) const;
        void trimStemsCache() const;

        // Muestras
        void loadSample (int slot, const juce::File& file);
        void chooseSample (int slot);
        void showSampleMenu (int slot, juce::Component& target);
        void triggerSample (int slot, bool down);
        void saveSampler();
        void loadSampler();
        void updateSamplerSpeeds();

        // Biblioteca
        juce::File tracksFile() const;
        juce::File listsFile() const;
        void libraryChanged (bool lists = false);     // se guarda a los pocos segundos
        void saveLibrary();
        void storeAnalysis (const TrackInfo& info);
        void storeCues (int deck);
        void applyAutoGain (int deck);
        void logTrack (int deck);
        void writeTracklist();
        void queueAnalysis (const std::vector<juce::String>& paths);
        void startBackgroundAnalysis (const juce::File& f);
        void previewTrack (const juce::String& path, double fraction);
        void stopPreview();

        // Luces de los controladores
        void updateLights();

        dj::Library library;
        bool tracksDirty = false, listsDirty = false;
        int saveCountdown = 0;
        int pendingAnalyses = 0;
        juce::StringArray queuedAnalyses;
        const juce::int64 sessionStarted = juce::Time::currentTimeMillis();
        std::vector<std::pair<double, juce::String>> tracklist;
        juce::File tracklistFor;

        AudioEngine& engine;
        DeviceHub& devices;
        dj::DjEngine& dj;
        juce::PropertiesFile& settings;

        std::array<std::unique_ptr<DeckState>, static_cast<size_t> (numDecks)> state;
        std::array<std::unique_ptr<DeckView>, static_cast<size_t> (numDecks)> deckViews;
        std::unique_ptr<Toolbar> toolbar;
        std::unique_ptr<WaveStack> waves;
        std::unique_ptr<MixerView> mixer;
        std::unique_ptr<FxPanel> fxPanel;
        std::unique_ptr<SamplerPanel> samplerPanel;
        std::unique_ptr<MicPanel> micPanel;
        std::unique_ptr<LibraryView> libraryView;
        std::unique_ptr<MoveClock> moveClock;
        std::unique_ptr<AutoMix> autoMix;
        MixStyle mixStyle = MixStyle::bass16;
        int visibleDecks = 2;
        bool quantize = true;
        bool panelsDropped = false;
        bool manualMaster = false;
        std::array<FxUnitState, dj::DjEngine::numFxUnits> fxUnits;
        bool autoDj = false;
        bool autoDjStart = false;                            // arrancar en cuanto termine de cargar la primera
        juce::StringArray autoDjPlayed;                      // rutas ya sonadas en esta sesión de Auto DJ
        juce::StringArray autoDjTried;                       // rutas ya cargadas (o intentadas) por el Auto DJ

        struct SampleSlot { juce::File file; int mode = 0; double gainDb = 0.0; bool sync = false; double bpm = 0.0; juce::String name; };
        std::array<SampleSlot, dj::DjSampler::numSlots> samples;
        int sampleBank = 0;

        juce::String previewPath;
        double previewSeek = -1.0;

        std::unique_ptr<juce::FileChooser> chooser;
        std::map<juce::String, dj::MidiMap> midiMaps;        // por nombre de dispositivo
        juce::StringArray controllerNames;
        std::map<juce::String, std::unique_ptr<juce::MidiOutput>> lightOutputs;
        std::map<juce::String, std::map<int, bool>> lightState;
        int lightRetry = 0;
        bool learning = false;
        bool cueWarned = false;
        juce::String librarySignature;
        dj::Control learnControl = dj::Control::play;
        int learnDeck = 0;
        juce::String lastLearned;
        std::unique_ptr<MidiPoll> midiPoll;
        juce::Component::SafePointer<juce::DialogWindow> midiWindow;
        std::shared_ptr<separation::StemSeparator> separator;       // se carga la primera vez que hace falta
        juce::ThreadPool pool { juce::ThreadPoolOptions{}.withThreadName ("AMT DJ").withNumberOfThreads (2) };
        juce::ThreadPool analysisPool { juce::ThreadPoolOptions{}.withThreadName ("AMT DJ analisis").withNumberOfThreads (1) };
        juce::ThreadPool stemsPool { juce::ThreadPoolOptions{}.withThreadName ("AMT DJ pistas").withNumberOfThreads (1) };
        std::shared_ptr<bool> alive = std::make_shared<bool> (true);

        /** Lo que está pulsado en el teclado: al soltar, el CUE deja de sonar y el empujón se acaba. */
        struct Held { juce::KeyPress key; dj::Control control; int deck; };
        std::vector<Held> held;
        void releaseKeys (bool all);

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DjComponent)
    };
}
