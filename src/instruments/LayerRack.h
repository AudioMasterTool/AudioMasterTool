#pragma once

#include "instruments/InstrumentHost.h"
#include "midi/MidiEventQueue.h"

#include <array>
#include <atomic>

namespace amt::instruments
{
    /**
        Varios instrumentos que se tocan a la vez con el mismo teclado. Cada capa tiene su
        instrumento, su tramo de teclas y su octava: con tramos separados el teclado queda
        dividido; si se solapan, las capas suenan juntas.

        Las teclas se reparten antes de llegar a cada InstrumentHost. Se recuerda con qué nota
        sonó cada tecla en cada capa, así que cambiar el tramo o la octava con teclas pulsadas
        no deja notas colgadas. El pedal, la rueda de tono y los demás controles van a todas.
    */
    class LayerRack
    {
    public:
        static constexpr int maxLayers = 8;
        static constexpr int maxOctaveShift = 4;

        LayerRack();

        /** El dispositivo de audio va a arrancar (no se está procesando). */
        void prepare (double sampleRate, int maxBlockSize);

        /** Hilo de audio: suma todas las capas a las salidas. */
        void process (float* const* outputs, int numOutputs, int numSamples, const juce::MidiBuffer& midi) noexcept;

        InstrumentHost& host (int layer) noexcept             { return layers[index (layer)].host; }
        const InstrumentHost& host (int layer) const noexcept { return layers[index (layer)].host; }

        // --- Ajustes de cada capa (hilo de interfaz) ---------------------------
        void setRange (int layer, int lowKey, int highKey) noexcept;
        int  getLowKey (int layer) const noexcept  { return layers[index (layer)].low.load(); }
        int  getHighKey (int layer) const noexcept { return layers[index (layer)].high.load(); }

        /** Octavas que se suman a lo que se toca (-maxOctaveShift..maxOctaveShift). */
        void setOctave (int layer, int octaves) noexcept;
        int  getOctave (int layer) const noexcept  { return layers[index (layer)].octave.load(); }

        /** Una capa silenciada no recibe notas nuevas y corta lo que sonara. */
        void setMuted (int layer, bool shouldBeMuted) noexcept;
        bool isMuted (int layer) const noexcept    { return layers[index (layer)].muted.load(); }

        /** Vacía la capa y la deja con todo el teclado, sin octava y sin silenciar. Devuelve su instrumento. */
        std::unique_ptr<Instrument> clearLayer (int layer);

        /** Toca una nota del instrumento de una capa, sin mirar su tramo ni su octava (para probar sonidos). */
        void playDirect (int layer, int note, int velocity);

        /** Corta todas las notas de todas las capas. */
        void panic() noexcept;

        /** Pico más alto de las capas desde la última lectura (hilo de interfaz). */
        float consumeOutputPeak() noexcept;

    private:
        struct Layer
        {
            InstrumentHost host;
            std::atomic<int> low { 0 }, high { 127 }, octave { 0 };
            std::atomic<bool> muted { false }, forgetNotes { false };
            midi::MidiEventQueue direct;

            // Solo hilo de audio: nota con la que suena cada tecla pulsada (-1: ninguna).
            std::array<std::array<std::int8_t, 128>, 16> sounding {};
        };

        static std::size_t index (int layer) noexcept
        {
            jassert (layer >= 0 && layer < maxLayers);
            return static_cast<std::size_t> (juce::jlimit (0, maxLayers - 1, layer));
        }

        void route (Layer& layer, const juce::MidiBuffer& midi) noexcept;

        std::array<Layer, maxLayers> layers;
        juce::MidiBuffer routed;        // reservado en el constructor (hilo de audio)

        JUCE_DECLARE_NON_COPYABLE (LayerRack)
    };
}
