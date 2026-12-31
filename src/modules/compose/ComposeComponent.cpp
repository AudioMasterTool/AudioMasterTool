#include "modules/compose/ComposeComponent.h"
#include "keys/Shortcuts.h"
#include "modules/compose/ComposePanels.h"

#include "core/Paths.h"
#include "modules/compose/TheoryViews.h"
#include "score/Score.h"
#include "ui/AmtLookAndFeel.h"
#include "ui/Drawing.h"
#include "ui/Help.h"

#include <algorithm>
#include <cmath>
#include <random>

namespace amt::modules
{
    using namespace compose_detail;

    // =====================================================================================
    ComposeComponent::ComposeComponent (AudioEngine& e, juce::PropertiesFile& s)
        : engine (e), settings (s), player (e.getSequencePlayer())
    {
        setWantsKeyboardFocus (true);
        const char* names[numTabs] = { "Progresiones", "Círculo de quintas", "Acordes", "Escalas" };
        const char* tips[numTabs] = { "Progresiones de acordes: estilos conocidos o nuevas, para escuchar y llevar al estudio",
                                      "Las tonalidades, sus armaduras y sus acordes",
                                      "Diccionario de acordes para piano y guitarra (y reconocer un acorde por sus notas)",
                                      "Escalas en el piano y en el mástil, con sus acordes" };
        for (int i = 0; i < numTabs; ++i)
        {
            tabButtons[i].setButtonText (u (names[i]));
            tabButtons[i].setTooltip (u (tips[i]));
            tabButtons[i].setWantsKeyboardFocus (false);
            tabButtons[i].onClick = [this, i] { showTab (i); };
            addAndMakeVisible (tabButtons[i]);
        }
        ui::styleCaption (namingCaption, u ("Notas"));
        addAndMakeVisible (namingCaption);
        namingBox.addItem ("C D E F G A B", 1);
        namingBox.addItem ("Do Re Mi Fa Sol La Si", 2);
        // Por defecto, como en el afinador
        const int savedNaming = settings.getIntValue (Keys::naming, settings.getIntValue ("tuner.naming", 1));
        namingBox.setSelectedId (savedNaming == 2 ? 2 : 1, juce::dontSendNotification);
        namingBox.onChange = [this]
        {
            settings.setValue (Keys::naming, namingBox.getSelectedId());
            refreshAll();
        };
        namingBox.setWantsKeyboardFocus (false);
        addAndMakeVisible (namingBox);

        progressions = std::make_unique<ProgressionPanel> (*this);
        circle = std::make_unique<CirclePanel> (*this);
        chords = std::make_unique<ChordPanel> (*this);
        scales = std::make_unique<ScalePanel> (*this);
        addChildComponent (*progressions);
        addChildComponent (*circle);
        addChildComponent (*chords);
        addChildComponent (*scales);
        showTab (juce::jlimit (0, numTabs - 1, settings.getIntValue (Keys::tab, 0)));
        startTimerHz (15);
    }

    ComposeComponent::~ComposeComponent()
    {
        *alive = false;
        stopTimer();
        player.stop();
    }

    void ComposeComponent::saveOnExit()
    {
        progressions->save();
    }

    theory::NoteNaming ComposeComponent::naming() const
    {
        return namingBox.getSelectedId() == 2 ? theory::NoteNaming::Solfege : theory::NoteNaming::English;
    }

    void ComposeComponent::showTab (int tab)
    {
        currentTab = juce::jlimit (0, numTabs - 1, tab);
        progressions->setVisible (currentTab == progressionsTab);
        circle->setVisible (currentTab == circleTab);
        chords->setVisible (currentTab == chordsTab);
        scales->setVisible (currentTab == scalesTab);
        for (int i = 0; i < numTabs; ++i)
            ui::setPrimary (tabButtons[i], i == currentTab);
        settings.setValue (Keys::tab, currentTab);
    }

    void ComposeComponent::showScale (int root, const char* scaleId)
    {
        scales->setScale (root, scaleId);
        showTab (scalesTab);
    }

    bool ComposeComponent::addToProgression (const theory::Chord& chord)
    {
        const int at = static_cast<int> (progressions->progression.size());
        progressions->insertChord (at, chord);
        return static_cast<int> (progressions->progression.size()) > at;
    }

    void ComposeComponent::refreshAll()
    {
        progressions->namingChanged();
        circle->refresh();
        chords->fillBoxes();
        chords->refresh();
        scales->namingChanged();
    }

    void ComposeComponent::timerCallback()
    {
        if (currentTab == progressionsTab)
        {
            progressions->updatePlayButton();
            progressions->followTempo();
            if (player.isPlaying())
                progressions->cards.repaint();
        }
    }

    void ComposeComponent::visibilityChanged()
    {
        if (! isVisible())
            player.stop();       // al cambiar de página no sigue sonando
    }

    bool ComposeComponent::keyPressed (const juce::KeyPress& key)
    {
        const auto command = keys::find ("compose", key);
        if (command.empty())
            return false;
        if (command != "play")
            return currentTab == progressionsTab && progressions->perform (command);
        if (currentTab == progressionsTab)
            progressions->togglePlay();
        else if (currentTab == chordsTab)
            chords->play();
        else if (currentTab == circleTab)
            circle->play (0, false);
        else if (currentTab == scalesTab)
            scales->play();
        return true;
    }

    void ComposeComponent::paint (juce::Graphics& g)
    {
        ui::drawPlate (g, getLocalBounds().reduced (16, 10).toFloat(), true, 10.0f);
    }

    void ComposeComponent::resized()
    {
        auto r = getLocalBounds().reduced (34, 24);
        auto top = r.removeFromTop (34);
        namingBox.setBounds (top.removeFromRight (200));
        top.removeFromRight (6);
        namingCaption.setBounds (top.removeFromRight (50));
        const int w = std::min (190, (top.getWidth() - 3 * 6) / numTabs);
        for (auto& b : tabButtons)
        {
            b.setBounds (top.removeFromLeft (w));
            top.removeFromLeft (6);
        }
        r.removeFromTop (14);
        for (juce::Component* p : { static_cast<juce::Component*> (progressions.get()), static_cast<juce::Component*> (circle.get()),
                                    static_cast<juce::Component*> (chords.get()), static_cast<juce::Component*> (scales.get()) })
            p->setBounds (r);
    }
}
