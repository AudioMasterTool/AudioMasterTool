#pragma once

#include "keys/Shortcuts.h"
#include "core/AudioEngine.h"
#include "core/DeviceHub.h"
#include "dj/DjMidiMap.h"
#include "ui/Widgets.h"

#include <juce_gui_extra/juce_gui_extra.h>

#include <array>
#include <map>
#include <memory>
#include <vector>

namespace amt::modules
{
    /**
        Mesa de DJ: dos platos con forma de onda (entera y ampliada con la rejilla de pulsos) y
        plato giratorio para hacer scratch, tempo con bloqueo de tono, SYNC, CUE, 4 puntos de memoria,
        bucles de 1/16 a 64 pulsos, efectos y florituras (freno, rebobinado, eco de salida, redoble,
        barrido y subida); mezclador con ganancia, ecualizador de 3 bandas con corte, filtro, fader,
        crossfader, escucha por auriculares y grabación; mezcla automática de un plato al otro y
        Auto DJ; explorador de canciones de una carpeta. El tempo y la tonalidad se analizan al cargar.
    */
    class DjComponent final : public juce::Component,
                              public juce::FileDragAndDropTarget,
                              public juce::DragAndDropContainer,
                              private juce::Timer,
                              private juce::ListBoxModel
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

        // --- Para las pruebas e integración ------------------------------------------------
        /** Datos de la canción de un plato (tras cargar y analizar). */
        struct TrackInfo
        {
            juce::File file;
            juce::String name;
            double duration = 0.0, sampleRate = 44100.0;
            std::vector<float> peaks;              // |muestra| máxima cada peakBin muestras
            int peakBin = 512;
            double bpm = 0.0;                      // 0 = sin analizar o sin pulso claro
            std::vector<double> beats;             // segundos
            juce::String key;
            juce::String camelot;                  // «8A»
            double lufs = -100.0;                  // sonoridad integrada (para la ganancia automática)
            bool analysing = false;
        };

        /** Carga en segundo plano (o en primer plano para las pruebas). Devuelve un error. */
        juce::String loadDeck (int deck, const juce::File& file, bool background = true);
        const TrackInfo* getTrackInfo (int deck) const;
        bool isDeckBusy (int deck) const;
        void togglePlay (int deck);
        void cuePressed (int deck);
        /** CUE como en los reproductores de club: parado en el punto CUE, suena mientras se mantiene. */
        void cueDown (int deck);
        void cueUp (int deck);
        bool sync (int deck);
        void setPitch (int deck, double ratio);
        double getPitch (int deck) const;
        /** Bucle de n pulsos (1/16 a 64) desde el pulso actual (0 = quitar). */
        bool setBeatLoop (int deck, double beats);
        /** Bucle a la mitad (0,5) o al doble (2), desde el mismo inicio. */
        bool scaleLoop (int deck, double factor);
        double getLoopBeats (int deck) const;
        /** Corrige el tempo analizado (×2, ÷2, ×3/2, ×2/3) conservando el primer pulso de compás cercano. */
        void scaleTempo (int deck, double factor);
        /** Mueve la rejilla para que el pulso 1 (primero de compás) caiga donde suena ahora. */
        void setDownbeatHere (int deck);
        /** Olvida el análisis guardado y vuelve a cargar y analizar la canción. */
        void reanalyse (int deck);
        /** Tono del plato en semitonos (-6..6, sin cambiar el tempo) e igualarlo con el otro plato por la rueda Camelot. */
        void setKeyShift (int deck, int semitones);
        void keySync (int deck);
        /** Código Camelot con el cambio de tono aplicado. */
        juce::String currentCamelot (int deck) const;
        /** Efecto del plato (índice de dj::DjEngine::FxType) y cantidad 0..1. */
        void setDeckFx (int deck, int type);
        void setDeckFxAmount (int deck, double amount);
        void hotCue (int deck, int index, bool clear = false);
        double currentBpm (int deck) const;
        juce::String startRecording();
        void stopRecording();
        void setBrowserFolder (const juce::File& folder);
        /** Analiza (tempo, tonalidad, sonoridad) todas las canciones de la lista que no lo estén. */
        void analyseAll();
        /** Entradas de la lista de temas de la última grabación (segundo, nombre). */
        const std::vector<std::pair<double, juce::String>>& getTracklist() const noexcept { return tracklist; }
        int getNumBrowserFiles() const noexcept { return static_cast<int> (shown.size()); }

        static constexpr int numHotCues = 4;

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
            Mezcla del plato que suena al otro: iguala el tempo, arranca el otro plato en fase y en
            compás, y hace la transición (graves, filtro, eco o corte) durante los pulsos del estilo.
            Si ya hay una mezcla en marcha, la termina en el acto.
        */
        bool startAutoMix();
        bool isAutoMixing() const noexcept;
        /** Progreso de la mezcla: <0 esperando al compás, 0..1 mezclando. */
        double getAutoMixProgress() const noexcept;
        void setAutoMixStyle (MixStyle s);
        MixStyle getAutoMixStyle() const noexcept { return mixStyle; }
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
        /** Posición de los mandos de la mezcladora (−1..1 el crossfader, 0..1 los faders). */
        double getCrossfaderPosition() const;
        double getChannelFaderPosition (int deck) const;
        std::function<void()> onMidiChanged;          // el panel se refresca

    private:
        class DeckView;
        class Platter;
        class MixerView;
        struct MoveClock;
        struct AutoMix;
        class MidiPanel;
        struct MidiPoll;
        struct DeckState;

        // ListBoxModel (explorador)
        int getNumRows() override { return getNumBrowserFiles(); }
        void paintListBoxItem (int row, juce::Graphics&, int width, int height, bool selected) override;
        void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
        juce::var getDragSourceDescription (const juce::SparseSet<int>& rows) override;

        void timerCallback() override;
        void chooseFolder();
        void refreshBrowser();
        void loadSelectedTo (int deck);
        void analyse (int deck, std::shared_ptr<TrackInfo> info, std::shared_ptr<const juce::AudioBuffer<float>> audio, bool background);
        void applyTempo (int deck);
        void handleAction (const dj::Action& a);
        juce::File midiMapFile() const;
        void loadMidiMaps();
        void showMessage (const juce::String& text);
        juce::File recordingsFolder() const;

        // Florituras, mezcla automática y Auto DJ (moveClock las mueve cada 10 ms mientras haya alguna)
        void ensureMoveClock();
        void tickMoves();
        void tickMove (int deck, double now);
        void endMove (int deck);
        void restoreDeckFx (int deck);
        void startDeckForAutoDj (int deck);
        void tickAutoMix (double now);
        void finishAutoMix();
        void tickAutoDj();
        bool loadNextForAutoDj (int deck);
        bool matchTempo (int deck, bool quiet);
        /** Pulso fraccionario (índice de la rejilla) de lo que suena; -1e9 si no hay rejilla. */
        double beatPosition (int deck) const;
        /** Pone un bucle de 'beats' pulsos desde el pulso 'index' y salta a 'index + offset'. */
        void setLoopAtBeat (int deck, double index, double beats, double offset);
        double audibility (int deck) const;

        // Datos guardados de cada canción (análisis, CUE y memorias), para no volver a analizar
        struct CachedTrack
        {
            juce::int64 size = 0, modified = 0;
            double bpm = 0.0, lufs = -100.0;
            std::vector<double> beats;
            juce::String key, camelot;
            double cue = 0.0;
            std::array<double, 4> hot { -1.0, -1.0, -1.0, -1.0 };
        };
        juce::File cacheFile() const;
        void loadCache();
        void saveCache();
        const CachedTrack* cachedFor (const juce::File& f) const;
        void storeAnalysis (const TrackInfo& info);
        void storeCues (int deck);
        void applyAutoGain (int deck);
        void updateFxTime (int deck);
        void logTrack (int deck);
        void writeTracklist();
        void sortFiles();
        void startBackgroundAnalysis (const juce::File& f);

        std::map<juce::String, CachedTrack> cache;            // ruta -> datos
        bool cacheDirty = false;
        int cacheSaveCountdown = 0;
        int pendingAnalyses = 0;
        std::vector<std::pair<double, juce::String>> tracklist;
        juce::File tracklistFor;

        AudioEngine& engine;
        DeviceHub& devices;
        dj::DjEngine& dj;
        juce::PropertiesFile& settings;

        std::array<std::unique_ptr<DeckState>, dj::DjEngine::numDecks> state;
        std::array<std::unique_ptr<DeckView>, dj::DjEngine::numDecks> deckViews;
        std::unique_ptr<MixerView> mixer;
        std::unique_ptr<MoveClock> moveClock;
        std::unique_ptr<AutoMix> autoMix;
        MixStyle mixStyle = MixStyle::bass16;
        bool autoDj = false;
        bool autoDjStart = false;                            // arrancar en cuanto termine de cargar la primera
        juce::StringArray autoDjPlayed;                      // rutas ya sonadas en esta sesión de Auto DJ
        juce::StringArray autoDjTried;                       // rutas ya cargadas (o intentadas) por el Auto DJ

        // Explorador
        juce::File browserFolder;
        juce::Array<juce::File> allFiles, shown;
        juce::TextEditor search;
        juce::TextButton folderButton, loadAButton, loadBButton, midiButton, analyseButton;
        juce::ComboBox sortBox;
        juce::ListBox browser { "canciones", this };
        juce::Label browserTitle, statusLabel;

        std::unique_ptr<juce::FileChooser> chooser;
        std::map<juce::String, dj::MidiMap> midiMaps;        // por nombre de dispositivo
        juce::StringArray controllerNames;
        bool learning = false;
        bool cueWarned = false;
        juce::String browserSignature;
        dj::Control learnControl = dj::Control::play;
        int learnDeck = 0;
        juce::String lastLearned;
        std::unique_ptr<MidiPoll> midiPoll;
        juce::Component::SafePointer<juce::DialogWindow> midiWindow;
        friend class MidiPanel;
        juce::ThreadPool pool { juce::ThreadPoolOptions{}.withThreadName ("AMT DJ").withNumberOfThreads (2) };
        juce::ThreadPool analysisPool { juce::ThreadPoolOptions{}.withThreadName ("AMT DJ analisis").withNumberOfThreads (1) };
        std::shared_ptr<bool> alive = std::make_shared<bool> (true);

        /** Lo que está pulsado en el teclado: al soltar, el CUE deja de sonar y el empujón se acaba. */
        struct Held { juce::KeyPress key; dj::Control control; int deck; };
        std::vector<Held> held;
        void releaseKeys (bool all);
        keys::Watcher keyTexts;              // los textos que enseñan teclas

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DjComponent)
    };
}
