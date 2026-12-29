#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

/** El estado de un VST3 en su formato de intercambio (.vstpreset), que es el que entienden los demás programas. */
namespace amt::plugins
{
    /** Lo cumple un plugin que vive en otro proceso: su clase no se le puede preguntar a él. */
    struct Vst3Class
    {
        virtual ~Vst3Class() = default;
        virtual juce::String getVst3ClassId() const = 0;
    };

    /** Las 32 cifras hexadecimales con las que se identifica el plugin en cualquier programa. Vacío si no es un VST3. */
    juce::String vst3ClassIdOf (juce::AudioPluginInstance& plugin);

    /** El final del identificador que le da JUCE («...-1a2b3c4d») a partir de esas cifras. Vacío si no son válidas. */
    juce::String juceIdForClass (const juce::String& classId);

    /** Del estado que guarda el programa a un .vstpreset. Vacío si no es de un VST3. */
    juce::MemoryBlock toVstPreset (const juce::String& classId, const juce::MemoryBlock& state);
    /** Al revés. 'classId' recibe la clase del plugin al que pertenece. */
    juce::MemoryBlock fromVstPreset (const juce::MemoryBlock& preset, juce::String& classId);
}
