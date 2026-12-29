#pragma once

#include "studio/AudioClip.h"

namespace amt::studio
{
    /**
        Lo que se guarda aparte para abrir antes las tomas largas: su dibujo y, si el archivo está a otra frecuencia que
        la tarjeta o comprimido, una copia que se pueda leer del disco. Está en este equipo, fuera del proyecto; se puede
        borrar entera sin perder nada, y lo que lleva 30 días sin usarse se borra solo.
    */
    class ClipCache
    {
    public:
        static juce::File folder();
        /** Otra carpeta (las pruebas). Vacía: la de siempre. */
        static void setFolder (const juce::File& other);

        /** La copia en WAV de 32 bits a esa frecuencia, haciéndola si no está. juce::File() si no se puede. */
        static juce::File converted (juce::AudioFormatManager& formats, const juce::File& file, double sampleRate);

        static bool loadPeaks (ClipData& clip);
        static void savePeaks (const ClipData& clip);

        /** Borra lo que lleva sin usarse más de esos días. */
        static void clean (int days = 30);

    private:
        static juce::File entry (const juce::File& file, double sampleRate, const char* extension);
        static juce::String describe (const juce::File& file, double sampleRate);
    };
}
