#pragma once

// Interno de la mesa de DJ: lo que comparten la lógica (DjComponent, DjMoves, DjMidi) y las vistas.

#include "modules/dj/DjComponent.h"

#include "dj/DjKeys.h"
#include "i18n/I18n.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"
#include "ui/Help.h"

namespace amt::modules
{
    namespace djui
    {
        inline juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

        /** Con contexto, para palabras con varias traducciones («Tono» aquí es la tonalidad). */
        inline juce::String uc (const char* text) { return juce::String::fromUTF8 (amt::i18n::trc ("dj", text)); }

        namespace Keys
        {
            constexpr const char* folder = "dj.folder";              // versiones anteriores: una sola carpeta
            constexpr const char* folders = "dj.folders";
            constexpr const char* cueMode = "dj.cueMode";
            constexpr const char* sharp = "dj.sharpCrossfader";
            constexpr const char* range = "dj.pitchRange";
            constexpr const char* limiter = "dj.limiter";
            constexpr const char* controllers = "dj.midiControllers";
            constexpr const char* lights = "dj.midiLights";
            constexpr const char* autoGain = "dj.autoGain";
            constexpr const char* mixStyle = "dj.mixStyle";
            constexpr const char* decks = "dj.decks";
            constexpr const char* quantize = "dj.quantize";
            constexpr const char* showFx = "dj.showFx";
            constexpr const char* showSampler = "dj.showSampler";
            constexpr const char* showMic = "dj.showMic";
            constexpr const char* bigLibrary = "dj.bigLibrary";
            constexpr const char* waveStyle = "dj.waveStyle";
            constexpr const char* zoom = "dj.waveZoom";
            constexpr const char* colorFx = "dj.colorFx";
            constexpr const char* columns = "dj.columns";
            constexpr const char* source = "dj.source";
            constexpr const char* sampler = "dj.sampler";
            constexpr const char* micInput = "dj.micInput";
            constexpr const char* talkover = "dj.talkover";
            constexpr const char* booth = "dj.booth";
            constexpr const char* boothDb = "dj.boothDb";
            constexpr const char* sides = "dj.sides";
        }

        /** Nivel de referencia de la ganancia automática (LUFS integrados). */
        constexpr double autoGainTargetLufs = -14.0;
        /** Tamaños de bucle (pulsos) que se pueden alcanzar con ½ y ×2. */
        constexpr double minLoopBeats = 1.0 / 16.0, maxLoopBeats = 64.0;
        /** Duraciones de los efectos, en pulsos. */
        constexpr double fxBeatChoices[] = { 0.125, 0.25, 0.5, 0.75, 1.0, 2.0, 4.0, 8.0, 16.0 };
        constexpr int numFxBeats = 9;
        extern const char* const fxBeatNames[numFxBeats];

        extern const std::array<juce::Colour, 4> deckColours;
        extern const std::array<juce::Colour, dj::numHotCues> cueColours;
        juce::Colour hotCueColour (const dj::HotCue& h, int index);
        juce::String deckLetter (int deck);

        double beatTime (const std::vector<double>& beats, double index);
        double snapToBeat (const std::vector<double>& beats, double pos);
        int beatIndexAt (const std::vector<double>& beats, double t);
        juce::String beatsLabel (double beats);
        juce::String clock (double seconds);
        juce::String shortClock (double seconds);
        juce::String number (double v, int decimals);
        double nowMs();
        double smoothstep (double x);
        double lerp (double a, double b, double t);
        double audioStart (const DjComponent::TrackInfo& t);
        double audioEnd (const DjComponent::TrackInfo& t);

        void styleKnob (juce::Slider& s, double min, double max, double centre, double value, const juce::String& suffix);
        void styleCaption (juce::Label& l, const juce::String& text);

        /** Botón de la mesa: plano, pequeño, con luz de color y con aviso al apretar y al soltar (los pads). */
        class DjButton : public juce::Button
        {
        public:
            explicit DjButton (const juce::String& text = {});
            void paintButton (juce::Graphics&, bool over, bool down) override;
            void mouseDown (const juce::MouseEvent&) override;
            void mouseUp (const juce::MouseEvent&) override;
            void setLit (bool on, juce::Colour c = ui::Colours::brass);
            bool isLit() const noexcept { return lit; }
            void setDetail (const juce::String& text);
            /** Color de la franja y del texto cuando está apagado (sin color = normal). */
            void setTint (juce::Colour c);
            void setIcon (ui::Icon i);
            void setFontHeight (float h) { fontHeight = h; repaint(); }

            std::function<void (const juce::ModifierKeys&)> onPress;
            std::function<void()> onRelease;

        private:
            juce::String detail;
            juce::Colour colour { ui::Colours::brass }, tint;
            ui::Icon icon = ui::Icon::none;
            float fontHeight = 12.0f;
            bool lit = false, pressed = false;
        };

        /** Deja una grabación a volumen de publicación (en segundo plano, con ventana de progreso). */
        void launchPolish (const juce::File& source, double lufs, std::function<void (juce::String)> done);
    }

    // =====================================================================================
    struct DjComponent::DeckState
    {
        std::shared_ptr<TrackInfo> info;
        bool loading = false;
        double pitch = 1.0;                       // tempo relativo (1 = original)
        bool keyLock = true;
        double cuePoint = 0.0;
        std::array<dj::HotCue, dj::numHotCues> hot;
        std::array<dj::SavedLoop, dj::numSavedLoops> loops;
        bool loopOn = false;
        double loopBeats = 0.0;                   // 0 = sin bucle (o bucle a mano, sin medida exacta)
        double loopIndex = 0.0;                   // pulso donde empieza el bucle
        double loopA = 0.0, loopB = 0.0;
        double lastLoopA = -1.0, lastLoopB = -1.0, lastLoopBeats = 0.0;
        double loopInMark = -1.0;                 // inicio marcado con IN, a la espera de OUT
        double autoLoopBeats = 4.0;               // tamaño que se enseña (y el del salto)
        bool previewing = false;                  // CUE mantenido: suena mientras se pulsa
        int keyShift = 0;                         // semitonos (bloqueo de tono)
        bool loggedInRecording = false;           // ya está en la lista de temas de la grabación
        double heardSeconds = 0.0;                // para apuntarla en el historial
        bool loggedInHistory = false;

        bool slip = false, slipping = false, reverse = false, censoring = false;
        PadMode padMode = PadMode::hotCue;
        int heldPad = -1;                         // pad mantenido (redoble, rebanada, efecto o muestra)
        PadMode heldMode = PadMode::hotCue;       // y en qué modo se apretó
        bool cueHeldPlay = false;                 // memoria mantenida con el plato parado: suena mientras se aprieta

        // Pistas
        std::array<bool, 4> stemOn { true, true, true, true };
        std::shared_ptr<std::atomic<double>> stemsProgress;      // mientras se separan (0..1); nullptr = nada en marcha

        // Plato giratorio
        bool scratching = false;                  // mano en el disco
        double scratchTarget = 0.0;               // segundo de la canción bajo la mano
        double bendUntil = 0.0;                   // ms: el empujón del borde dura hasta aquí si no llega otro

        // Floritura en marcha
        Move move = Move::none;
        double moveT0 = 0.0;                      // ms al empezar
        double moveBeat0 = 0.0;                   // pulso (fraccionario) al empezar
        double moveBpm = 120.0;                   // BPM efectivos al empezar
        double moveEnd = 0.0;                     // pulsos desde el inicio hasta el final (barrido, subida)
        int moveStep = 0;
        double moveStepT = 0.0;                   // ms del último cambio de paso
        bool moveGrid = false;                    // con rejilla de pulsos
        double savedFilter = 0.0;
        double moveCutAt = 0.0;                   // eco de salida: ms del corte

        // Posición suavizada para dibujar (el motor la da por bloques)
        double drawnPosition = 0.0, drawnAt = 0.0;
        double visualPosition (const practice::PracticePlayer& p, double rate);
    };

    /** Estado de la mezcla automática. */
    struct DjComponent::AutoMix
    {
        bool active = false;
        int from = 0, to = 1;
        MixStyle style = MixStyle::bass16;
        bool synced = true;                 // con tempo y rejilla: por pulsos; si no, fundido por segundos
        bool useCross = true;               // los dos platos están a lados distintos del crossfader
        double t0 = 0.0;                    // ms en que empieza (en un compás del que sale)
        double beats = 16.0, bpm = 120.0;   // largo y tempo del que sale
        double seconds = 8.0;               // largo del fundido sin tempo
        double progress = -1.0;
        // Mandos al empezar (se dejan como estaban en el plato que sale, ya parado)
        double crossStart = 0.0, crossEnd = 1.0;
        double fromFader = 1.0, toFader = 1.0;
        double fromLow = 0.0, fromMid = 0.0, fromHigh = 0.0, fromFilter = 0.0;
        double toLow = 0.0, toFilter = 0.0;
        double toFaderStart = 0.0, toLowStart = 0.0, toFilterStart = 0.0;
        bool echoStarted = false;
        // Auto DJ: después de la mezcla, el tempo vuelve poco a poco al original de la canción
        bool gliding = false;
        int glideDeck = 0;
        double glideFrom = 1.0, glideT0 = 0.0, glideSeconds = 15.0;
    };

    // =====================================================================================
    /** Las ondas ampliadas de los platos, una encima de otra y con el mismo punto de reproducción: para cuadrar a la vista. */
    class DjComponent::WaveStack final : public juce::Component
    {
    public:
        explicit WaveStack (DjComponent& o);
        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
        void setZoom (double seconds);

    private:
        juce::Rectangle<int> rowArea (int row) const;
        void paintRow (juce::Graphics&, int deck, juce::Rectangle<int> area);
        DjComponent& owner;
        double span = 4.0;                          // segundos a cada lado del punto de reproducción
        int dragDeck = -1;
        float lastX = 0.0f;
        djui::DjButton zoomIn { "+" }, zoomOut { "-" };
        std::array<juce::Image, static_cast<size_t> (numDecks)> images;
        std::unique_ptr<juce::VBlankAttachment> vblank;
    };

    /**
        Dibuja una onda en tres bandas en una imagen (escribe los píxeles: miles de columnas por fotograma no se pueden
        pedir una a una). Estilo 0: bandas superpuestas; 1: un color por columna según la banda que manda.
    */
    void drawBandWave (juce::Image& image, const dj::BandWave& wave, double from, double to, int style, double playedUntil);

    /** Plato giratorio (DjDeck.cpp). */
    class DjComponent::Platter final : public juce::Component
    {
    public:
        Platter (DjComponent& o, int d);
        void frame();
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;

    private:
        enum class Mode { none, scratch, bend };
        DjComponent& owner;
        const int deck;
        Mode mode = Mode::none;
        double lastAngle = 0.0, lastMs = 0.0, lastPos = -1.0;
        bool lastTouch = false, lastBlink = false;
        const void* lastInfo = nullptr;
    };

    class DjComponent::DeckView final : public juce::Component, public juce::DragAndDropTarget
    {
    public:
        DeckView (DjComponent& o, int d);
        void refresh();
        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        bool isInterestedInDragSource (const SourceDetails& d) override { return d.description.toString().startsWith ("dj:"); }
        void itemDragEnter (const SourceDetails&) override { dropping = true; repaint(); }
        void itemDragExit (const SourceDetails&) override  { dropping = false; repaint(); }
        void itemDropped (const SourceDetails&) override;

        double rangeValue() const;
        /** El fader va al revés que el número (arriba = más lento), como en los platos. */
        void setPitchSlider (double ratio);

        DjComponent& owner;
        const int deck;

    private:
        void paintOverview (juce::Graphics&);
        void seekFrom (const juce::MouseEvent&);
        void layoutTabs (juce::Rectangle<int> area, int lines);
        void showPadModeMenu();
        void updateTips();

        keys::Watcher keyTexts;
        djui::DjButton menuButton, playButton, cueButton, syncButton, masterButton, keyButton, slipButton, reverseButton,
                       loopInButton { "IN" }, loopOutButton { "OUT" }, reloopButton, halveButton, loopButton, doubleButton,
                       jumpBackButton, jumpForwardButton, nudgeDown { "-" }, nudgeUp { "+" }, rangeButton, moreModes;
        std::array<djui::DjButton, static_cast<size_t> (PadMode::count)> modeTabs;
        std::array<djui::DjButton, numPads> pads;
        juce::Slider pitch;
        Platter platter { owner, deck };
        juce::Rectangle<int> header, overview;
        juce::Image overviewImage;
        const void* overviewFor = nullptr;
        int overviewStyle = -1;
        bool cueHeld = false, dropping = false;
        int helpFor = -1;                           // modo del que son los textos de ayuda de los pads
        std::unique_ptr<juce::VBlankAttachment> vblank;
    };

    /** Mezclador: un canal por plato, crossfader, máster y auriculares. Sus mandos son el estado de la mezcla. */
    class DjComponent::MixerView final : public juce::Component
    {
    public:
        struct Channel
        {
            juce::Slider trim, high, mid, low, filter, fader { juce::Slider::LinearVertical, juce::Slider::NoTextBox };
            juce::Label trimL, highL, midL, lowL, filterL;
            djui::DjButton cue, sideLeft, sideThru, sideRight, fx1 { "FX1" }, fx2 { "FX2" };
            float meter = 0.0f, hold = 0.0f;
            juce::Rectangle<int> meterArea, area;
        };
        explicit MixerView (DjComponent& o);
        void paint (juce::Graphics&) override;
        void resized() override;
        void update();
        void applyChannel (int deck);
        void setSide (int deck, dj::DjEngine::Side side, bool save = true);
        void refreshAssigns();
        void setColorFx (int type);
        int idealWidth() const;

        DjComponent& owner;
        std::array<Channel, static_cast<size_t> (numDecks)> channels;
        juce::Slider crossfader, masterKnob, cueMix, cueVol, boothKnob, samplerKnob;
        juce::Label masterL, cueMixL, cueVolL, boothL, samplerL;
        djui::DjButton colorButton;

    private:
        std::vector<int> order() const;
        std::array<juce::Rectangle<int>, 2> masterMeters;
        std::array<float, 2> masterLevel { 0.0f, 0.0f }, masterHold { 0.0f, 0.0f };
    };

    /** Barra de arriba: qué se enseña, cuantizar, mezcla automática, grabación, MIDI y opciones. */
    class DjComponent::Toolbar final : public juce::Component
    {
    public:
        explicit Toolbar (DjComponent& o);
        void resized() override;
        void update();
        /** Alto que necesita con este ancho (una o dos filas). */
        int heightFor (int width) const;

        DjComponent& owner;
        djui::DjButton decksButton, fxButton, samplerButton, micButton, libraryButton, quantizeButton, mixButton, styleButton,
                       autoDjButton, recButton, recordingsButton, midiButton, optionsButton, helpButton;
        juce::Label status;

    private:
        keys::Watcher mixKeyText;
    };

    /** Las dos unidades de efectos. */
    class DjComponent::FxPanel final : public juce::Component
    {
    public:
        explicit FxPanel (DjComponent& o);
        void paint (juce::Graphics&) override;
        void resized() override;
        void refresh();

    private:
        struct Unit
        {
            djui::DjButton on, name, beatsDown, beats, beatsUp;
            juce::Slider amount;
            std::array<djui::DjButton, static_cast<size_t> (numDecks) + 1> assign;
        };
        DjComponent& owner;
        std::array<Unit, dj::DjEngine::numFxUnits> units;
    };

    /** Los pads de muestras del banco elegido. */
    class DjComponent::SamplerPanel final : public juce::Component, public juce::DragAndDropTarget, private juce::Timer
    {
    public:
        explicit SamplerPanel (DjComponent& o);
        void resized() override;
        void refresh();
        bool isInterestedInDragSource (const SourceDetails& d) override { return d.description.toString().startsWith ("dj:"); }
        void itemDropped (const SourceDetails&) override;
        int slotAt (juce::Point<int> p) const;

    private:
        void timerCallback() override { refresh(); }
        DjComponent& owner;
        std::array<djui::DjButton, dj::DjSampler::numBanks> banks;
        djui::DjButton stopAll, cueButton;
        std::array<djui::DjButton, dj::DjSampler::slotsPerBank> pads;
        std::array<djui::DjButton, dj::DjSampler::slotsPerBank> menus;
    };

    /** Micrófono: entrada, volumen, tono y cuánto baja la música al hablar. */
    class DjComponent::MicPanel final : public juce::Component
    {
    public:
        explicit MicPanel (DjComponent& o);
        void paint (juce::Graphics&) override;
        void resized() override;
        void update();
        void apply();
        void setOn (bool on);
        bool isOn() const { return onButton.isLit(); }

    private:
        DjComponent& owner;
        djui::DjButton onButton, inputButton, talkButton;
        juce::Slider level, low, mid, high, talkover;
        juce::Label levelL, lowL, midL, highL, talkoverL;
        juce::Rectangle<int> meterArea;
        float meter = 0.0f;
    };

    /** Biblioteca: orígenes a la izquierda (carpetas, listas, historial) y la tabla de canciones. */
    class DjComponent::LibraryView final : public juce::Component, private juce::TableListBoxModel, private juce::AsyncUpdater
    {
    public:
        explicit LibraryView (DjComponent& o);
        ~LibraryView() override;
        void resized() override;
        void paint (juce::Graphics&) override;

        enum class SourceKind { all, folder, prepare, list, smart, history };
        struct Source
        {
            SourceKind kind = SourceKind::all;
            juce::String name, path;                 // carpeta (ruta) o nombre de la lista
            int index = -1;                          // en la biblioteca
            int depth = 0;
            bool heading = false;
            juce::String id() const { return juce::String (static_cast<int> (kind)) + "|" + (kind == SourceKind::folder ? path : kind == SourceKind::history ? juce::String (index) : name); }
        };

        void addFolder (const juce::File& f);
        void rescan();
        void rebuildSources();
        void refreshTracks (bool keepSelection = true);
        void repaintTable();
        const std::vector<juce::String>& shown() const noexcept { return rows; }
        juce::String selectedPath() const;
        std::vector<juce::String> selectedPaths() const;
        void moveSelection (int step);
        void select (const juce::String& path);
        void focusSearch() { search.grabKeyboardFocus(); }
        bool isTyping() const { return search.hasKeyboardFocus (true); }
        void addToPrepare (const std::vector<juce::String>& paths);
        void showImportMenu();

    private:
        enum Column { colPlayed = 1, colWave, colTitle, colArtist, colBpm, colKey, colTime, colRating, colGenre, colAlbum, colYear,
                      colComment, colPlays, colLast, colAdded, colFile };
        class Sources;
        class Table;

        int getNumRows() override { return static_cast<int> (rows.size()); }
        void paintRowBackground (juce::Graphics&, int row, int w, int h, bool selected) override;
        void paintCell (juce::Graphics&, int row, int column, int w, int h, bool selected) override;
        void cellClicked (int row, int column, const juce::MouseEvent&) override;
        void cellDoubleClicked (int row, int column, const juce::MouseEvent&) override;
        void sortOrderChanged (int column, bool forwards) override;
        void returnKeyPressed (int row) override;
        void deleteKeyPressed (int row) override;
        juce::var getDragSourceDescription (const juce::SparseSet<int>& selected) override;
        void handleAsyncUpdate() override { refreshTracks(); }

        void sortRows();
        void chooseFolder();
        void showTrackMenu();
        void showSourceMenu (int index);
        void askName (const juce::String& title, const juce::String& initial, std::function<void (juce::String)> done);
        void editSmartList (int index);
        void dropOnSource (int index, const juce::StringArray& paths);
        void selectSource (int index);
        void readTags();
        std::vector<juce::String> tracksOf (const Source& s) const;
        const Source* current() const;

        DjComponent& owner;
        std::vector<Source> sources;
        juce::String currentId;
        std::map<juce::String, std::vector<juce::String>> folderFiles;     // carpeta añadida -> archivos
        juce::StringArray folders;
        std::vector<juce::String> rows;
        int sortColumn = colTitle;
        bool sortForwards = true, sortByOrder = false;

        djui::DjButton addFolderButton, newListButton, importButton, compatibleButton, analyseButton;
        juce::TextEditor search;
        juce::Label countLabel;
        std::unique_ptr<Sources> sourceList;
        std::unique_ptr<Table> table;
        juce::ThreadPool scanPool { juce::ThreadPoolOptions{}.withThreadName ("AMT DJ carpetas").withNumberOfThreads (1) };
        std::shared_ptr<bool> alive = std::make_shared<bool> (true);
        std::shared_ptr<std::atomic<int>> scanSerial = std::make_shared<std::atomic<int>> (0);
        friend class Sources;
        friend class Table;
    };

    // =====================================================================================
    /** Lee los mensajes de los controladores cada 5 ms (más deprisa que el refresco de la pantalla). */
    struct DjComponent::MidiPoll final : public juce::Timer
    {
        explicit MidiPoll (DjComponent& o) : owner (o) { startTimer (5); }
        void timerCallback() override;
        DjComponent& owner;
    };

    /** Reloj de las florituras y de la mezcla automática (cada 10 ms, solo mientras haya alguna en marcha). */
    struct DjComponent::MoveClock final : public juce::Timer
    {
        explicit MoveClock (DjComponent& o) : owner (o) {}
        void timerCallback() override { owner.tickMoves(); }
        DjComponent& owner;
    };
}
