#pragma once

#include "studio/AudioWarp.h"
#include "studio/StudioEngine.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

namespace amt::modules
{
    /**
        Audio elástico de una toma: los golpes encontrados, marcas que se arrastran para mover el audio sin cambiar de tono,
        cuantizar a la rejilla y dividir por los golpes. Si la toma va en un grupo (una batería con varios micros), las
        demás del grupo que empiezan y acaban con ella se mueven igual y no se desfasan.

        «Aplicar» guarda una toma nueva con un archivo .amtwarp al lado: al volver a abrirla se parte del audio original.
    */
    class ElasticEditor final : public juce::Component
    {
    public:
        using Work = std::function<juce::String (const std::function<bool (double)>&)>;
        using RunJob = std::function<void (const juce::String& title, Work, std::function<void (const juce::String& error)>)>;

        ElasticEditor (studio::StudioEngine& studio, int trackIndex, int clipIndex, RunJob runJob);
        ~ElasticEditor() override;

        void paint (juce::Graphics&) override;
        void resized() override;
        bool keyPressed (const juce::KeyPress&) override;

        std::function<void()> onClose;

        juce::String getError() const { return error; }
        const std::vector<studio::WarpMarker>& getMarkers() const noexcept { return markers; }
        const std::vector<dsp::Transient>& getHits() const noexcept { return hits; }
        void quantize();
        void resetMarkers();
        bool undoEdit();
        void apply (bool thenPlay);
        void splitAtHits();

        static juce::File sidecarFor (const juce::File& audioFile) { return audioFile.withFileExtension (".amtwarp"); }

    private:
        class View;

        /** Una toma del grupo: de qué audio sale y desde dónde. */
        struct Member
        {
            int uid = 0;
            studio::TrackClip placed;
            std::shared_ptr<const studio::ClipData> source;
            juce::File sourceFile;
            std::int64_t offset = 0;
        };
        bool loadMember (int track, const studio::TrackClip& clip, Member& member, std::vector<studio::WarpMarker>* saved);
        void findHits();
        void pushHistory();
        void refresh();
        double gridBeats() const;
        void loadPeaks();
        void showInfo (const juce::String& extra = {});
        /** Las tomas siguen donde estaban al abrir la ventana. */
        bool stillThere() const;

        studio::StudioEngine& studio;
        RunJob runJob;
        std::vector<Member> members;                // la primera, la que se abrió
        std::int64_t start = 0, length = 0;         // muestras
        double sampleRate = 48000.0;
        std::vector<float> mono;                    // la mezcla de todas, para buscar y dibujar
        std::vector<float> peakLow, peakHigh;
        static constexpr int samplesPerPeak = 64;
        std::vector<dsp::Transient> hits;
        std::vector<studio::WarpMarker> markers;
        std::vector<std::vector<studio::WarpMarker>> history;
        int selected = -1;                          // marca
        juce::String error;
        bool busy = false;

        std::unique_ptr<View> view;
        juce::Viewport viewport;
        juce::Label title, info, sensitivityLabel, gridLabel, strengthLabel, swingLabel, zoomLabel;
        juce::Slider sensitivity { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight }, strength { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight },
                     swing { juce::Slider::LinearHorizontal, juce::Slider::TextBoxRight }, zoom { juce::Slider::LinearHorizontal, juce::Slider::NoTextBox };
        juce::ComboBox gridBox;
        juce::ToggleButton keepAttacks;
        juce::TextButton quantizeButton, resetButton, splitButton, applyButton, playButton, closeButton;
        std::shared_ptr<bool> alive = std::make_shared<bool> (true);

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ElasticEditor)
    };
}
