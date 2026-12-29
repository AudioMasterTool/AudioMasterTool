#include "ui/Scaling.h"

#include <algorithm>

namespace amt::ui::scaling
{
    namespace
    {
        constexpr const char* interfaceKey = "ui.scale";
        constexpr const char* textKey = "ui.textSize";
        constexpr int titleBarHeight = 40;      // la barra de título del sistema también ocupa

        int chosenInterface = 100, chosenText = 100;

        int nearest (const std::vector<int>& sizes, int wanted)
        {
            return *std::min_element (sizes.begin(), sizes.end(), [wanted] (int a, int b) { return std::abs (a - wanted) < std::abs (b - wanted); });
        }

        /** Las letras que se pusieron al crear cada control no se enteran solas del cambio. */
        void rescaleFonts (juce::Component& c, float ratio)
        {
            if (auto* label = dynamic_cast<juce::Label*> (&c))
            {
                const auto font = label->getFont();
                label->setFont (font.withHeight (font.getHeight() * ratio));
            }
            else if (auto* editor = dynamic_cast<juce::TextEditor*> (&c))
            {
                const auto font = editor->getFont();
                editor->applyFontToAllText (font.withHeight (font.getHeight() * ratio), true);
            }
            for (auto* child : c.getChildren())
                rescaleFonts (*child, ratio);
        }

        void layOutAgain (juce::Component& c)
        {
            c.resized();
            // Por índice: al colocarse, un componente puede crear o quitar otros
            for (int i = 0; i < c.getNumChildComponents(); ++i)
                if (auto* child = c.getChildComponent (i))
                    layOutAgain (*child);
        }

        /** El área útil de la pantalla del programa, medida como si la interfaz estuviera al 100 %. */
        juce::Rectangle<int> screenAt100()
        {
            auto& desktop = juce::Desktop::getInstance();
            const auto* display = desktop.getDisplays().getPrimaryDisplay();
            for (int i = 0; i < desktop.getNumComponents(); ++i)
                if (auto* window = dynamic_cast<juce::ResizableWindow*> (desktop.getComponent (i)); window != nullptr && window->isVisible())
                    if (const auto* own = desktop.getDisplays().getDisplayForRect (window->getScreenBounds()))
                    {
                        display = own;
                        break;
                    }
            if (display == nullptr)
                return {};
            return (display->userBounds.toFloat() * desktop.getGlobalScaleFactor()).toNearestInt();
        }

        void applyInterface()
        {
            juce::Desktop::getInstance().setGlobalScaleFactor (static_cast<float> (std::min (chosenInterface, largestInterfaceSize())) / 100.0f);
        }
    }

    const std::vector<int>& interfaceSizes()
    {
        static const std::vector<int> sizes { 80, 90, 100, 110, 125, 150, 175, 200, 225, 250 };
        return sizes;
    }

    const std::vector<int>& textSizes()
    {
        static const std::vector<int> sizes { 90, 100, 110, 120, 130 };
        return sizes;
    }

    int interfaceSize() noexcept { return chosenInterface; }
    int textSize() noexcept      { return chosenText; }
    float textFactor() noexcept  { return static_cast<float> (chosenText) / 100.0f; }

    int largestThatFits (const std::vector<int>& sizes, juce::Rectangle<int> screen, int neededWidth, int neededHeight)
    {
        int best = sizes.front();
        for (const int s : sizes)
            if (neededWidth * s <= screen.getWidth() * 100 && neededHeight * s <= screen.getHeight() * 100)
                best = std::max (best, s);
        return best;
    }

    int largestInterfaceSize()
    {
        const auto screen = screenAt100();
        return screen.isEmpty() ? 100 : largestThatFits (interfaceSizes(), screen, minWindowWidth, minWindowHeight + titleBarHeight);
    }

    int step (const std::vector<int>& sizes, int current, bool up)
    {
        if (up)
        {
            const auto next = std::upper_bound (sizes.begin(), sizes.end(), current);
            return next != sizes.end() ? *next : sizes.back();
        }
        const auto here = std::lower_bound (sizes.begin(), sizes.end(), current);
        return here != sizes.begin() ? *(here - 1) : sizes.front();
    }

    juce::ChangeBroadcaster& changes()
    {
        static juce::ChangeBroadcaster broadcaster;
        return broadcaster;
    }

    void load (const juce::PropertiesFile& settings)
    {
        chosenInterface = nearest (interfaceSizes(), settings.getIntValue (interfaceKey, 100));
        chosenText = nearest (textSizes(), settings.getIntValue (textKey, 100));
        applyInterface();
    }

    void setInterfaceSize (int percent, juce::PropertiesFile& settings)
    {
        // Nunca más de lo que cabe: con la ventana fuera de la pantalla no se podría volver atrás
        chosenInterface = std::min (nearest (interfaceSizes(), percent), largestInterfaceSize());
        settings.setValue (interfaceKey, chosenInterface);
        applyInterface();

        // La ventana conserva su sitio en la pantalla, así que por dentro puede quedarse por debajo de su mínimo
        auto& desktop = juce::Desktop::getInstance();
        for (int i = 0; i < desktop.getNumComponents(); ++i)
            if (auto* window = dynamic_cast<juce::ResizableWindow*> (desktop.getComponent (i)))
                if (auto* limits = window->getConstrainer(); limits != nullptr && window->isVisible() && ! window->isFullScreen())
                {
                    auto bounds = window->getBounds();
                    bounds.setSize (std::max (bounds.getWidth(), limits->getMinimumWidth()), std::max (bounds.getHeight(), limits->getMinimumHeight()));
                    if (const auto* display = desktop.getDisplays().getDisplayForRect (window->getScreenBounds()))
                        bounds = bounds.constrainedWithin (display->userBounds.toNearestInt());
                    if (bounds != window->getBounds())
                        window->setBounds (bounds);
                }
        changes().sendChangeMessage();
    }

    void setTextSize (int percent, juce::PropertiesFile& settings)
    {
        const int before = chosenText;
        chosenText = nearest (textSizes(), percent);
        settings.setValue (textKey, chosenText);
        if (chosenText != before)
        {
            const float ratio = static_cast<float> (chosenText) / static_cast<float> (before);
            auto& desktop = juce::Desktop::getInstance();
            for (int i = 0; i < desktop.getNumComponents(); ++i)
                if (auto* window = desktop.getComponent (i))
                {
                    rescaleFonts (*window, ratio);
                    window->sendLookAndFeelChange();        // listas y deslizadores rehacen su texto
                    layOutAgain (*window);
                    window->repaint();
                }
        }
        changes().sendChangeMessage();
    }
}
