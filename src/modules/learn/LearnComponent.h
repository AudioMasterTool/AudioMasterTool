#pragma once

#include "help/HelpDoc.h"

#include <juce_data_structures/juce_data_structures.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <vector>

namespace amt::modules
{
    /** Las lecciones del curso de autoproducción en el idioma elegido (incluidas en el ejecutable). */
    const std::vector<help::Topic>& learnLessons();

    /**
        Clave con la que se guarda si una lección está aprendida y cuál se leyó la última: su
        título en español (los dos documentos tienen las mismas lecciones en el mismo orden),
        para no perder el progreso al cambiar de idioma.
    */
    juce::String lessonKey (int index);

    /**
        Página «Aprender»: un curso de autoproducción por bloques y lecciones, con buscador,
        progreso guardado (lecciones marcadas como aprendidas) y, en cada lección, prácticas
        con un botón que abre la herramienta o el tema de la ayuda.
    */
    class LearnComponent final : public juce::Component,
                                 private juce::ListBoxModel
    {
    public:
        explicit LearnComponent (juce::PropertiesFile& settings);
        ~LearnComponent() override;

        /** Abrir una herramienta por su id (studio, mastering...). */
        std::function<void (const juce::String& toolId)> onOpenTool;
        /** Abrir un tema de la ayuda. */
        std::function<void (const juce::String& topic)> onOpenHelp;

        void paint (juce::Graphics&) override;
        void resized() override;

        bool openLesson (const juce::String& title);
        juce::String getCurrentLesson() const;
        int getNumLessons() const noexcept;      // sin contar las portadas de bloque
        int getNumLearned() const noexcept;

    private:
        class LessonView;

        int getNumRows() override;
        void paintListBoxItem (int row, juce::Graphics&, int width, int height, bool selected) override;
        void selectedRowsChanged (int lastRowSelected) override;

        void refilter();
        void showLesson (int index);
        void step (int direction);
        void toggleLearned();
        void updateButtons();
        bool isLearned (int index) const;
        void saveProgress();

        juce::PropertiesFile& settings;
        bool deeperOpen = false;            // «Para saber más» desplegado (se recuerda entre lecciones)
        juce::StringArray learned;          // títulos de las lecciones aprendidas
        std::vector<int> visible;           // índices de learnLessons() que cumplen la búsqueda
        int current = -1;

        juce::Label progressLabel;
        juce::TextEditor search;
        juce::ListBox list { "Lecciones", this };
        juce::Viewport viewport;
        std::unique_ptr<LessonView> view;
        juce::TextButton previousButton, learnedButton, nextButton;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LearnComponent)
    };
}
