#pragma once

#include "keys/Shortcuts.h"
#include "studio/StudioEngine.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace amt::modules
{
    /**
        Piano roll de una toma MIDI del estudio: notas sobre una rejilla de compases y
        semitonos, con teclado a la izquierda (o nombres de batería) y la fuerza de cada
        nota abajo. Cada gesto (añadir, mover, alargar, borrar, cuantizar...) se guarda en la
        toma al soltar y se puede deshacer en el estudio (Ctrl+Z también aquí).
    */
    class PianoRoll final : public juce::Component,
                            private juce::ChangeListener,
                            private juce::Timer
    {
    public:
        PianoRoll (studio::StudioEngine& studio, int trackIndex, int clipIndex);
        ~PianoRoll() override;

        void paint (juce::Graphics&) override;
        void resized() override;
        bool keyPressed (const juce::KeyPress&) override;

        std::function<void()> onClose;

        // --- Para el anfitrión y las pruebas -------------------------------------------------
        juce::String getError() const { return error; }
        int getTrackIndex() const noexcept { return track; }
        /** Qué colocación se está editando (TrackClip::uid): sus copias van por su cuenta. */
        int getClipUid() const noexcept { return clipUid; }
        int getNumNotes() const noexcept { return static_cast<int> (notes.size()); }
        const studio::MidiNote& getNote (int i) const { return notes[static_cast<size_t> (i)].note; }
        bool isSelected (int i) const { return notes[static_cast<size_t> (i)].selected; }
        void selectNote (int index, bool add);
        void selectAll();
        void clearSelection();
        int numSelected() const;

        /** Añade una nota (segundos del proyecto) y la deja seleccionada. */
        bool addNote (double projectSeconds, int pitch, double lengthSeconds, int velocity = 100);
        bool deleteSelected();
        bool moveSelected (double deltaSeconds, int deltaPitch);
        bool resizeSelected (double deltaSeconds);
        bool quantizeSelected (double strength, bool ends);
        bool transposeSelected (int semitones);
        bool setVelocitySelected (int velocity);
        /** Inflexión hecha a las seleccionadas; vacío: quitársela. */
        bool bendSelected (std::optional<studio::BendShape> shape);
        bool copySelected();
        bool pasteAt (double projectSeconds);
        bool duplicateSelected();
        /** Pulsos de la rejilla: 0 = compases enteros, -1 = libre. */
        double gridBeats() const;
        /** Lo que dura la casilla de la rejilla en un momento de la canción (una semicorchea si es libre). */
        double stepSeconds (double at) const;
        /** Principio de la casilla en la que cae. */
        double floorProject (double t) const;
        void setGridIndex (int index);
        /** Lo que se ve y se edita debajo de las notas: laneVelocity, laneBend o un número de controlador MIDI (0..119). */
        void setLane (int newLane);
        int getLane() const noexcept { return lane; }
        static constexpr int laneVelocity = -1, laneBend = -2;
        static juce::String controlName (int number);
        /** Ajusta la vista a la toma entera (tecla 0). */
        void fitToClip();

        static juce::String noteName (int pitch);
        /** Nombre del sonido General MIDI de batería (o vacío). */
        static juce::String drumName (int pitch);

    private:
        class Canvas;

        struct EditNote
        {
            studio::MidiNote note;
            bool selected = false;
        };

        void changeListenerCallback (juce::ChangeBroadcaster*) override;
        void timerCallback() override;

        /** Vuelve a leer la toma (tras un cambio en el estudio: deshacer, mover...). */
        bool resync (bool keepSelection);
        /** Guarda las notas en la toma (un paso de deshacer). */
        bool commit (const juce::String& description);
        const studio::TrackClip* placement() const;
        double clipShift() const;                // segundos del proyecto = segundos de la toma + esto
        double sourceSeconds (double projectSeconds) const { return projectSeconds - clipShift(); }
        double projectSeconds (double sourceSeconds) const { return sourceSeconds + clipShift(); }
        double snapProject (double projectSeconds, bool free) const;
        std::vector<std::size_t> selectedIndices() const;
        void updateControls();
        void showQuantizeMenu();
        void showTransposeMenu();

        studio::StudioEngine& studio;
        int track = 0;
        int clipIndex = 0;
        int clipId = 0, clipUid = 0;
        double sourceLength = 0.0;               // segundos de la toma
        double sampleRate = 48000.0;
        std::vector<EditNote> notes;
        std::vector<studio::ControlPoint> controls;    // ordenados por tiempo
        std::vector<studio::MidiNote> clipboard;    // tiempos relativos a la primera
        juce::String error;
        bool committing = false;

        std::unique_ptr<Canvas> canvas;
        int lane = laneVelocity;
        juce::ScrollBar horizontalBar { false }, verticalBar { true };
        class Bars;
        std::unique_ptr<Bars> bars;
        /** Las barras de desplazamiento, según lo que se ve. */
        void syncBars();
        /** Suena un momento: para oír la nota que se acaba de poner o mover con el teclado. */
        void blip (int pitch, int velocity);
        /** Pone al día la lista de curvas (los controladores con puntos llevan una marca). */
        void fillLaneBox();
        void askControlNumber();
        juce::Label title, gridCaption, velocityCaption, laneCaption, hint;
        juce::ComboBox gridBox, laneBox;
        juce::ToggleButton pencil;
        juce::TextButton quantizeButton, transposeButton, playButton, closeButton, undoButton, redoButton;
        juce::Slider velocitySlider { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight };

        keys::Watcher keyTexts;              // los textos que enseñan teclas

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PianoRoll)
    };
}
