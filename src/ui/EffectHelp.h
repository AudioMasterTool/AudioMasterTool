#pragma once

#include <juce_core/juce_core.h>

namespace amt::ui
{
    /** Qué hace un efecto incluido (por su id del catálogo). Vacío si no se conoce. */
    juce::String effectHelp (const juce::String& effectId);

    /** Qué hace un mando de un efecto: "Nombre: explicación". Vacío si no se conoce. */
    juce::String paramHelp (const juce::String& effectId, const juce::String& paramId);
}
