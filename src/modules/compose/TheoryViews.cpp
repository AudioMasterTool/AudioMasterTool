#include "modules/compose/TheoryViews.h"

#include "ui/AmtLookAndFeel.h"

#include <algorithm>
#include <cmath>

namespace amt::modules
{
    namespace
    {
        bool isBlack (int note)
        {
            const int pc = ((note % 12) + 12) % 12;
            return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
        }
    }

    juce::Colour functionColour (theory::Function f)
    {
        switch (f)
        {
            case theory::Function::tonic:       return ui::Colours::verdigris;
            case theory::Function::subdominant: return ui::Colours::amber;
            case theory::Function::dominant:    return ui::Colours::bad;
        }
        return ui::Colours::textDim;
    }

    // =====================================================================================
    void paintChordDiagram (juce::Graphics& g, juce::Rectangle<float> area, const theory::GuitarVoicing& v,
                            const juce::String& title, bool showFingers)
    {
        const int strings = static_cast<int> (v.frets.size());
        if (strings < 2)
            return;
        if (title.isNotEmpty())
        {
            g.setColour (ui::Colours::text);
            g.setFont (ui::makeFont (std::min (16.0f, area.getHeight() * 0.11f), true));
            g.drawFittedText (title, area.removeFromTop (std::min (20.0f, area.getHeight() * 0.14f)).toNearestInt(), juce::Justification::centred, 1);
        }
        constexpr int shownFrets = 4;
        // Primer traste que se dibuja: la cejuela si todo cabe en los 4 primeros
        int maxFret = 0;
        for (int f : v.frets)
            maxFret = std::max (maxFret, f);
        const int first = maxFret <= shownFrets ? 1 : std::max (1, v.lowestFret);
        const bool nut = first == 1;

        const float top = area.getY() + area.getHeight() * 0.13f;
        auto grid = juce::Rectangle<float> (area.getX() + area.getWidth() * 0.16f, top,
                                            area.getWidth() * 0.7f, area.getBottom() - top - 2.0f);
        const float dx = grid.getWidth() / static_cast<float> (strings - 1);
        const float dy = grid.getHeight() / static_cast<float> (shownFrets);

        g.setColour (ui::Colours::textDim);
        for (int s = 0; s < strings; ++s)
            g.fillRect (grid.getX() + dx * static_cast<float> (s) - 0.5f, grid.getY(), 1.0f, grid.getHeight());
        for (int f = 0; f <= shownFrets; ++f)
            g.fillRect (grid.getX(), grid.getY() + dy * static_cast<float> (f) - 0.5f, grid.getWidth(), f == 0 && nut ? 3.5f : 1.0f);
        if (! nut)
        {
            g.setFont (ui::makeFont (std::max (9.0f, dy * 0.5f)));
            g.drawText (juce::String (first) + "", juce::Rectangle<float> (area.getX(), grid.getY(), grid.getX() - area.getX() - 3.0f, dy).toNearestInt(),
                        juce::Justification::centredRight);
        }
        const float dot = std::min (dx, dy) * 0.62f;
        // Cejilla
        if (v.barreFret > 0 && v.barreFrom >= 0)
        {
            const float y = grid.getY() + dy * (static_cast<float> (v.barreFret - first) + 0.5f);
            g.setColour (ui::Colours::brassLight);
            g.fillRoundedRectangle (grid.getX() + dx * static_cast<float> (v.barreFrom) - dot * 0.5f, y - dot * 0.42f,
                                    dx * static_cast<float> (v.barreTo - v.barreFrom) + dot, dot * 0.84f, dot * 0.42f);
        }
        g.setFont (ui::makeFont (std::max (8.0f, dot * 0.7f), true));
        for (int s = 0; s < strings; ++s)
        {
            const float x = grid.getX() + dx * static_cast<float> (s);
            const int f = v.frets[static_cast<size_t> (s)];
            if (f <= 0)
            {
                const auto mark = juce::Rectangle<float> (x - dot * 0.4f, grid.getY() - dot * 1.05f, dot * 0.8f, dot * 0.8f);
                g.setColour (f < 0 ? ui::Colours::bad.withAlpha (0.85f) : ui::Colours::text);
                if (f < 0)
                {
                    g.drawLine (mark.getX(), mark.getY(), mark.getRight(), mark.getBottom(), 1.5f);
                    g.drawLine (mark.getRight(), mark.getY(), mark.getX(), mark.getBottom(), 1.5f);
                }
                else
                {
                    g.drawEllipse (mark, 1.3f);
                }
                continue;
            }
            const float y = grid.getY() + dy * (static_cast<float> (f - first) + 0.5f);
            const bool inBarre = v.barreFret > 0 && f == v.barreFret && s >= v.barreFrom && s <= v.barreTo;
            if (! inBarre)
            {
                g.setColour (ui::Colours::brassLight);
                g.fillEllipse (x - dot * 0.5f, y - dot * 0.5f, dot, dot);
            }
            const int finger = s < static_cast<int> (v.fingers.size()) ? v.fingers[static_cast<size_t> (s)] : 0;
            if (showFingers && finger > 0 && (! inBarre || s == v.barreFrom))
            {
                g.setColour (ui::Colours::textOnBrass);
                g.drawText (juce::String (finger), juce::Rectangle<float> (x - dot * 0.5f, y - dot * 0.5f, dot, dot).toNearestInt(),
                            juce::Justification::centred);
            }
        }
    }

    // =====================================================================================
    KeyboardView::KeyboardView() { setRepaintsOnMouseActivity (false); }

    void KeyboardView::setRange (int lowestNote, int highestNote)
    {
        low = juce::jlimit (0, 120, lowestNote);
        high = juce::jlimit (low + 11, 127, highestNote);
        repaint();
    }

    void KeyboardView::setHighlighted (const std::vector<int>& notes, bool byPitchClass, int rootPitchClass)
    {
        highlighted = notes;
        pitchClasses = byPitchClass;
        root = rootPitchClass;
        repaint();
    }

    void KeyboardView::setLabels (bool show, theory::NoteNaming n, bool useFlats)
    {
        labels = show;
        naming = n;
        flats = useFlats;
        repaint();
    }

    juce::Rectangle<float> KeyboardView::keyRect (int note) const
    {
        int whites = 0;
        for (int n = low; n <= high; ++n)
            if (! isBlack (n))
                ++whites;
        const float w = static_cast<float> (getWidth()) / static_cast<float> (std::max (1, whites));
        int index = 0;
        for (int n = low; n < note; ++n)
            if (! isBlack (n))
                ++index;
        if (! isBlack (note))
            return { w * static_cast<float> (index), 0.0f, w, static_cast<float> (getHeight()) };
        return { w * static_cast<float> (index) - w * 0.32f, 0.0f, w * 0.64f, static_cast<float> (getHeight()) * 0.62f };
    }

    void KeyboardView::paint (juce::Graphics& g)
    {
        auto lit = [this] (int n)
        {
            for (int h : highlighted)
                if (pitchClasses ? theory::wrap12 (h) == theory::wrap12 (n) : h == n)
                    return true;
            return false;
        };
        for (int pass = 0; pass < 2; ++pass)
            for (int n = low; n <= high; ++n)
            {
                if (isBlack (n) != (pass == 1))
                    continue;
                const auto r = keyRect (n).reduced (pass == 0 ? 0.5f : 0.0f, 0.0f);
                const bool on = lit (n);
                const bool isRoot = on && root >= 0 && theory::wrap12 (n) == theory::wrap12 (root);
                juce::Colour c = pass == 0 ? juce::Colour (0xffe9e1d0) : juce::Colour (0xff1a1612);
                if (on)
                    c = isRoot ? ui::Colours::amberDeep : ui::Colours::amber.withAlpha (pass == 0 ? 0.85f : 1.0f);
                if (n == pressed)
                    c = c.darker (0.3f);
                g.setColour (c);
                g.fillRoundedRectangle (r, 2.5f);
                g.setColour (juce::Colours::black.withAlpha (0.5f));
                g.drawRoundedRectangle (r, 2.5f, 1.0f);
                if (labels && (on || (pass == 0 && theory::wrap12 (n) == 0)))
                {
                    g.setColour (pass == 0 || on ? juce::Colour (0xff2a2018) : ui::Colours::text);
                    g.setFont (ui::makeFont (std::min (12.0f, r.getWidth() * 0.42f), on));
                    auto name = juce::String::fromUTF8 (theory::pitchName (n, naming, flats).c_str());
                    if (! on)
                        name << juce::String (n / 12 - 1);
                    g.drawFittedText (name, r.withTrimmedTop (r.getHeight() * 0.62f).toNearestInt(), juce::Justification::centred, 1, 0.6f);
                }
            }
    }

    int KeyboardView::noteAt (juce::Point<float> p) const
    {
        for (int n = low; n <= high; ++n)
            if (isBlack (n) && keyRect (n).contains (p))
                return n;
        for (int n = low; n <= high; ++n)
            if (! isBlack (n) && keyRect (n).contains (p))
                return n;
        return -1;
    }

    void KeyboardView::mouseDown (const juce::MouseEvent& e)
    {
        press (noteAt (e.position));
    }

    void KeyboardView::mouseDrag (const juce::MouseEvent& e)
    {
        if (const int note = noteAt (e.position); glide && note != pressed)
            press (note);
    }

    void KeyboardView::mouseUp (const juce::MouseEvent&) { press (-1); }

    void KeyboardView::press (int note)
    {
        if (pressed >= 0 && onNoteUp)
            onNoteUp (pressed);
        pressed = note;
        if (pressed >= 0 && onNoteDown)
            onNoteDown (pressed);
        repaint();
    }

    // =====================================================================================
    void FretboardView::setTuning (const std::vector<int>& lowToHigh)
    {
        if (lowToHigh.size() >= 2)
            tuning = lowToHigh;
        repaint();
    }

    void FretboardView::setNotes (const std::vector<int>& pcs, int rootPc, const std::vector<std::string>& names)
    {
        nameByPc.clear();
        for (size_t i = 0; i < pcs.size(); ++i)
            nameByPc[theory::wrap12 (pcs[i])] = i < names.size() ? names[i] : std::string();
        root = rootPc;
        repaint();
    }

    void FretboardView::paint (juce::Graphics& g)
    {
        const int strings = static_cast<int> (tuning.size());
        auto area = getLocalBounds().toFloat().reduced (4.0f);
        const float labelW = 26.0f;
        area.removeFromLeft (labelW);
        const float bottomLabels = 16.0f;
        auto board = area.withTrimmedBottom (bottomLabels);
        const float openW = std::min (34.0f, board.getWidth() / static_cast<float> (frets + 2));
        const float fretW = (board.getWidth() - openW) / static_cast<float> (frets);
        const float dy = board.getHeight() / static_cast<float> (strings);
        g.setColour (juce::Colour (0xff3a2a1c));
        g.fillRoundedRectangle (board.withTrimmedLeft (openW), 3.0f);
        // Marcas de traste
        g.setColour (ui::Colours::brassDark.withAlpha (0.6f));
        for (int f : { 3, 5, 7, 9, 12, 15, 17, 19, 21 })
            if (f <= frets)
            {
                const float x = board.getX() + openW + fretW * (static_cast<float> (f) - 0.5f);
                g.fillEllipse (x - 4.0f, board.getCentreY() - 4.0f, 8.0f, 8.0f);
            }
        for (int f = 0; f <= frets; ++f)
        {
            const float x = board.getX() + openW + fretW * static_cast<float> (f);
            g.setColour (f == 0 ? ui::Colours::brassLight : ui::Colours::textDim.withAlpha (0.7f));
            g.fillRect (x - (f == 0 ? 2.0f : 0.5f), board.getY(), f == 0 ? 4.0f : 1.0f, board.getHeight());
            if (f > 0)
            {
                g.setColour (ui::Colours::textDim);
                g.setFont (ui::makeFont (10.0f));
                g.drawText (juce::String (f), juce::Rectangle<float> (x - fretW, board.getBottom() + 1.0f, fretW, bottomLabels).toNearestInt(),
                            juce::Justification::centred);
            }
        }
        // Cuerdas: la más aguda arriba (como se ve al mirar el mástil)
        for (int s = 0; s < strings; ++s)
        {
            const int stringIndex = strings - 1 - s;
            const float y = board.getY() + dy * (static_cast<float> (s) + 0.5f);
            g.setColour (ui::Colours::textDim);
            g.fillRect (board.getX(), y - 0.5f, board.getWidth(), 1.0f + static_cast<float> (stringIndex) * 0.25f);
            g.setFont (ui::makeFont (11.0f));
            const int open = tuning[static_cast<size_t> (stringIndex)];
            g.drawText (juce::String::fromUTF8 (theory::pitchName (open, theory::NoteNaming::English, false).c_str()),
                        juce::Rectangle<float> (getLocalBounds().toFloat().getX(), y - 8.0f, labelW, 16.0f).toNearestInt(), juce::Justification::centred);
            for (int f = 0; f <= frets; ++f)
            {
                const int pc = theory::wrap12 (open + f);
                const auto it = nameByPc.find (pc);
                if (it == nameByPc.end())
                    continue;
                const float x = f == 0 ? board.getX() + openW * 0.5f : board.getX() + openW + fretW * (static_cast<float> (f) - 0.5f);
                const float d = std::min (dy * 0.82f, fretW * 0.8f);
                const bool isRoot = pc == theory::wrap12 (root);
                g.setColour (isRoot ? ui::Colours::amberDeep : ui::Colours::amber.withAlpha (0.85f));
                g.fillEllipse (x - d * 0.5f, y - d * 0.5f, d, d);
                g.setColour (juce::Colour (0xff2a2018));
                g.setFont (ui::makeFont (std::min (11.0f, d * 0.55f), isRoot));
                g.drawFittedText (juce::String::fromUTF8 (it->second.c_str()), juce::Rectangle<float> (x - d * 0.5f, y - d * 0.5f, d, d).toNearestInt(),
                                  juce::Justification::centred, 1, 0.5f);
            }
        }
    }

    void FretboardView::mouseDown (const juce::MouseEvent& e)
    {
        lastPlace = -1;
        mouseDrag (e);
    }

    void FretboardView::mouseDrag (const juce::MouseEvent& e)
    {
        const int place = placeAt (e.position);
        if (place != lastPlace && place >= 0 && onNoteClick)
            onNoteClick (tuning[static_cast<size_t> (place / 100)] + place % 100);
        lastPlace = place;
    }

    int FretboardView::placeAt (juce::Point<float> p) const
    {
        const int strings = static_cast<int> (tuning.size());
        auto area = getLocalBounds().toFloat().reduced (4.0f);
        area.removeFromLeft (26.0f);
        auto board = area.withTrimmedBottom (16.0f);
        const float openW = std::min (34.0f, board.getWidth() / static_cast<float> (frets + 2));
        const float fretW = (board.getWidth() - openW) / static_cast<float> (frets);
        const float dy = board.getHeight() / static_cast<float> (strings);
        if (! board.contains (p))
            return -1;
        const int row = juce::jlimit (0, strings - 1, static_cast<int> ((p.y - board.getY()) / dy));
        const int stringIndex = strings - 1 - row;
        const float x = p.x - board.getX();
        const int fret = x < openW ? 0 : juce::jlimit (1, frets, static_cast<int> ((x - openW) / fretW) + 1);
        return stringIndex * 100 + fret;
    }
}
