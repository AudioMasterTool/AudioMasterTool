#include "ui/MiniPlayer.h"
#include "i18n/I18n.h"

#include "ui/AmtLookAndFeel.h"
#include "ui/Help.h"

namespace amt::ui
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }
    }

    MiniPlayer::MiniPlayer()
    {
        text.setFont (makeFont (13.0f, true));
        text.setColour (juce::Label::textColourId, Colours::amber);
        text.setMinimumHorizontalScale (0.7f);
        addAndMakeVisible (text);
        pauseButton.setIcon (Icon::pause);
        pauseButton.onClick = [this] { pauseOrResume(); };
        stopButton.onClick = [this] { stopAll(); };
        stopButton.setTooltip (u ("Parar"));
        goButton.setButtonText (u ("Ir"));
        goButton.onClick = [this]
        {
            if (! shown.empty() && onGoTo)
                onGoTo (sources[shown.front()].source.moduleId);
        };
        for (auto* b : std::initializer_list<juce::Button*> { &pauseButton, &stopButton, &goButton })
        {
            b->setWantsKeyboardFocus (false);
            addAndMakeVisible (b);
        }
        setHelp (*this, u ("Sonando en otra página\nPausa, reanuda o para lo que dejaste sonando, o vuelve a su página con «Ir»."));
        setVisible (false);
    }

    void MiniPlayer::addSource (Source s)
    {
        sources.push_back ({ std::move (s), false });
    }

    void MiniPlayer::setCurrentModule (const juce::String& id)
    {
        currentModule = id;
        // Al volver a su página, lo pausado desde aquí deja de recordarse (allí están sus mandos)
        for (auto& e : sources)
            if (e.source.moduleId == id)
                e.pausedHere = false;
        update();
    }

    bool MiniPlayer::update()
    {
        shown.clear();
        anyPlaying = false;
        for (size_t i = 0; i < sources.size(); ++i)
        {
            auto& e = sources[i];
            const bool playing = e.source.isPlaying && e.source.isPlaying();
            if (playing)
                e.pausedHere = false;
            if (e.source.moduleId == currentModule || ! (playing || e.pausedHere))
                continue;
            shown.push_back (i);
            anyPlaying = anyPlaying || playing;
        }
        const bool wasVisible = isVisible();
        setVisible (! shown.empty());
        if (shown.empty())
            return wasVisible;

        const auto& first = sources[shown.front()].source;
        const bool recording = first.isRecording && first.isRecording();
        juce::String t = (recording ? u ("● Grabando: ") : anyPlaying ? u ("Sonando: ") : u ("En pausa: ")) + first.label;
        if (first.describe)
            if (const auto d = first.describe(); d.isNotEmpty())
                t << u (" · ") << d;
        if (shown.size() > 1)
            t << u ("  (+") << juce::String (static_cast<int> (shown.size()) - 1) << u (")");
        text.setText (t, juce::dontSendNotification);
        text.setColour (juce::Label::textColourId, recording ? Colours::bad : anyPlaying ? Colours::amber : Colours::textDim);

        // Pausar si algo suena; reanudar si todo lo de aquí está pausado y se puede reanudar
        bool canResume = false;
        for (auto i : shown)
            canResume = canResume || (sources[i].pausedHere && sources[i].source.resume);
        pauseButton.setIcon (anyPlaying ? Icon::pause : Icon::play);
        pauseButton.setEnabled (anyPlaying || canResume);
        pauseButton.setTooltip (anyPlaying ? (recording ? u ("Parar la grabación") : u ("Pausa")) : u ("Reanudar"));
        goButton.setTooltip (u ("Ir a ") + first.label);
        return ! wasVisible;
    }

    void MiniPlayer::pauseOrResume()
    {
        if (anyPlaying)
        {
            for (auto i : shown)
            {
                auto& e = sources[i];
                if (e.source.isPlaying && e.source.isPlaying())
                {
                    const bool recording = e.source.isRecording && e.source.isRecording();
                    if (recording && e.source.stop)
                        e.source.stop();               // una grabación no se «pausa»: se termina
                    else if (e.source.pause)
                        e.source.pause();
                    e.pausedHere = ! recording && e.source.resume != nullptr;
                }
            }
        }
        else
        {
            for (auto i : shown)
            {
                auto& e = sources[i];
                if (e.pausedHere && e.source.resume)
                {
                    e.source.resume();
                    e.pausedHere = false;
                }
            }
        }
        update();
        repaint();
    }

    void MiniPlayer::stopAll()
    {
        for (auto i : shown)
        {
            auto& e = sources[i];
            if (e.source.stop)
                e.source.stop();
            else if (e.source.pause)
                e.source.pause();
            e.pausedHere = false;
        }
        update();
    }

    void MiniPlayer::paint (juce::Graphics& g)
    {
        auto r = getLocalBounds().toFloat().reduced (1.0f, 3.0f);
        g.setColour (Colours::panelRaised.withAlpha (0.9f));
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (Colours::brassDark);
        g.drawRoundedRectangle (r, 6.0f, 1.0f);
    }

    void MiniPlayer::resized()
    {
        auto r = getLocalBounds().reduced (6, 4);
        goButton.setBounds (r.removeFromRight (44));
        r.removeFromRight (4);
        stopButton.setBounds (r.removeFromRight (30));
        r.removeFromRight (4);
        pauseButton.setBounds (r.removeFromRight (30));
        r.removeFromRight (8);
        text.setBounds (r);
    }
}
