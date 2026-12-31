#pragma once

#include "theory/MusicTheory.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <map>
#include <vector>

namespace amt::modules
{
    /** Colores de las funciones armónicas (tónica, subdominante, dominante). */
    juce::Colour functionColour (theory::Function f);

    /**
        Diagrama de acorde de guitarra: cuerdas en vertical (la más grave a la izquierda), cejuela o
        número de traste, puntos con el dedo, cejilla y X / O encima.
    */
    void paintChordDiagram (juce::Graphics& g, juce::Rectangle<float> area, const theory::GuitarVoicing& voicing,
                            const juce::String& title, bool showFingers = true);

    /** Teclado de piano que resalta notas y avisa de los clics. */
    class KeyboardView final : public juce::Component
    {
    public:
        KeyboardView();
        void setRange (int lowestNote, int highestNote);
        /** Notas resaltadas (MIDI exactas) o, si 'byPitchClass', todas las de esas clases. */
        void setHighlighted (const std::vector<int>& notes, bool byPitchClass, int rootPitchClass = -1);
        void setLabels (bool show, theory::NoteNaming naming, bool flats);
        std::function<void (int note)> onNoteDown, onNoteUp;
        /** Deslizar el ratón apretado toca las teclas por las que pasa (salvo que se quite). */
        void setGlide (bool on) { glide = on; }

        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;
        int noteAt (juce::Point<float> p) const;

    private:
        juce::Rectangle<float> keyRect (int note) const;
        int low = 48, high = 83;
        std::vector<int> highlighted;
        bool pitchClasses = true;
        int root = -1;
        bool labels = true;
        theory::NoteNaming naming = theory::NoteNaming::English;
        bool flats = false;
        int pressed = -1;
        bool glide = true;
        void press (int note);
    };

    /** Mástil con las notas de una escala (o un acorde) para cualquier afinación. */
    class FretboardView final : public juce::Component
    {
    public:
        void setTuning (const std::vector<int>& lowToHigh);
        void setNotes (const std::vector<int>& pitchClasses, int rootPitchClass, const std::vector<std::string>& names);
        void setFrets (int count) { frets = juce::jlimit (5, 24, count); repaint(); }
        std::function<void (int midiNote)> onNoteClick;

        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;

    private:
        /** Cuerda y traste (cuerda * 100 + traste) que hay ahí, o -1. */
        int placeAt (juce::Point<float> p) const;
        int lastPlace = -1;
        std::vector<int> tuning = theory::standardGuitar();
        std::map<int, std::string> nameByPc;
        int root = -1;
        int frets = 15;
    };
}
