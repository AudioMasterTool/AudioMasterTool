#pragma once

#include "ui/Widgets.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <vector>

namespace amt::ui
{
    /**
        Reproductor pequeño de la barra de estado: si algo sigue sonando en otra página (práctica,
        estudio, mesa de DJ...), dice qué es y de dónde viene, y deja pausarlo, reanudarlo, pararlo
        o ir a su página. Lo que se pausa desde aquí sigue apareciendo para poder reanudarlo.
    */
    class MiniPlayer final : public juce::Component
    {
    public:
        struct Source
        {
            juce::String moduleId;                    // página de la que viene
            juce::String label;                       // «Práctica», «Estudio»...
            std::function<bool()> isPlaying;
            std::function<juce::String()> describe;   // qué suena (nombre de la canción...); puede faltar
            std::function<void()> pause;              // detener sin perder el punto
            std::function<void()> resume;             // seguir (nullptr: no se puede reanudar desde aquí)
            std::function<void()> stop;               // parar del todo
            std::function<bool()> isRecording;        // puede faltar
        };

        MiniPlayer();

        void addSource (Source s);
        /** Página a la vista: lo que suena en ella no aparece aquí (ya tiene sus mandos). */
        void setCurrentModule (const juce::String& id);
        /** Llamar a menudo (temporizador de la ventana). Devuelve true si cambió la visibilidad. */
        bool update();

        std::function<void (const juce::String& moduleId)> onGoTo;

        void paint (juce::Graphics&) override;
        void resized() override;

        /** Fuentes que se ven ahora (para las pruebas). */
        int numShown() const noexcept { return static_cast<int> (shown.size()); }
        juce::String shownText() const { return text.getText(); }
        void pressPause() { pauseOrResume(); }
        void pressStop() { stopAll(); }

    private:
        void pauseOrResume();
        void stopAll();

        struct Entry
        {
            Source source;
            bool pausedHere = false;
        };
        std::vector<Entry> sources;
        std::vector<size_t> shown;
        juce::String currentModule;

        juce::Label text;
        IconTextButton pauseButton { {}, Icon::stop }, stopButton { {}, Icon::stop };
        juce::TextButton goButton;
        bool anyPlaying = false;
    };
}
