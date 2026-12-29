#pragma once

#include "dsp/fx/Impulses.h"

#include <juce_core/juce_core.h>

#include <memory>

namespace amt::fx
{
    /** Extensiones que se ofrecen al elegir una respuesta al impulso. */
    juce::String impulsePatterns();

    /**
        Lee una respuesta al impulso (hasta los segundos que se usan). Si otro pedal ya la tiene, la comparte.
        nullptr y 'error' si no se puede. Hilo de interfaz o de trabajo.
    */
    std::shared_ptr<const dsp::fx::Impulse> loadImpulse (const juce::File& file, juce::String& error);
}
