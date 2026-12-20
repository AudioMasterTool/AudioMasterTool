#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace amt
{
    class AudioEngine;
}

namespace amt::support
{
    /**
        Ventana «Informar de un error»: el usuario cuenta qué ha pasado, decide si incluye los
        datos del equipo y ve exactamente qué se envía antes de enviarlo.

        Envío: por su programa de correo (mailto con el resumen + el informe completo guardado en
        Documentos/AudioMasterTool/Informes para adjuntarlo) o como issue de GitHub (pública).
        El programa no envía nada por su cuenta.
    */
    class ErrorReportDialog final : public juce::Component
    {
    public:
        /** afterUnexpectedClose: se abre sola al arrancar tras un cierre inesperado. */
        ErrorReportDialog (AudioEngine& engine, bool afterUnexpectedClose);
        ~ErrorReportDialog() override;

        void paint (juce::Graphics&) override;
        void resized() override;

        /** Abre la ventana (no modal). */
        static void show (AudioEngine& engine, bool afterUnexpectedClose);

    private:
        void refreshPreview();
        juce::String reportText (bool fullLog) const;
        void sendByEmail();
        void openGitHubIssue();
        void copyReport();
        void dismiss (bool handled);
        juce::File saveReport();

        AudioEngine& engine;
        const bool afterClose;
        bool includesPreviousSession = false;

        juce::Label intro, descriptionCaption, hardwareInfo, previewCaption, status;
        juce::TextEditor description, preview;
        juce::ToggleButton hardwareToggle;
        juce::TextButton emailButton, githubButton, copyButton, laterButton, discardButton;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ErrorReportDialog)
    };
}
