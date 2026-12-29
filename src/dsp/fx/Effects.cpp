#include "dsp/fx/Bands.h"
#include "dsp/fx/Clipper.h"
#include "dsp/fx/Effect.h"
#include "dsp/fx/Filters.h"
#include "dsp/fx/ImpulseEffect.h"
#include "dsp/fx/Impulses.h"
#include "dsp/fx/ParametricEq.h"
#include "dsp/fx/Saturation.h"
#include "dsp/fx/Sidechain.h"
#include "dsp/fx/TrebleFilter.h"
#include "dsp/fx/Utility.h"
#include "dsp/PitchCorrector.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <utility>

namespace amt::dsp::fx
{
    namespace
    {
        constexpr float twoPi = 2.0f * std::numbers::pi_v<float>;

        std::vector<const char*> keyNames()
        {
            return { "Do", "Do#", "Re", "Mib", "Mi", "Fa", "Fa#", "Sol", "Lab", "La", "Sib", "Si" };
        }

        std::vector<const char*> scaleNames()
        {
            std::vector<const char*> names;
            for (int i = 0; i < numScaleTypes; ++i)
                names.push_back (scaleTypeName (static_cast<ScaleType> (i)));
            return names;
        }

        std::vector<const char*> voiceNames()
        {
            return { "Grave", "Media", "Aguda" };
        }

        std::vector<const char*> intervalNames()
        {
            return { "3ª arriba", "4ª arriba", "5ª arriba", "6ª arriba", "Octava arriba", "3ª abajo", "4ª abajo", "Octava abajo" };
        }

        /** Las respuestas propias y, al final, la del usuario. */
        std::vector<const char*> withOwnFile (std::vector<const char*> names)
        {
            names.push_back ("Archivo propio");
            return names;
        }

        /** Catálogo de pedales. Los textos están en UTF-8 (MSVC compila con /utf-8). */
        const std::vector<EffectDescriptor>& buildCatalog()
        {
            static const std::vector<EffectDescriptor> catalog {
                { EffectType::gate, "gate", "Puerta de ruido", "Dinámica", 0xff3a4a46,
                  { { "threshold", "Umbral", -90.0f, 0.0f, -60.0f, "dB" },
                    { "release",   "Cierre", 5.0f, 500.0f, 80.0f, "ms" } } },

                { EffectType::compressor, "compressor", "Compresor", "Dinámica", 0xff2f5d7c,
                  { { "threshold", "Umbral", -60.0f, 0.0f, -22.0f, "dB" },
                    { "ratio",     "Ratio", 1.0f, 20.0f, 4.0f, ":1" },
                    { "attack",    "Ataque", 0.1f, 100.0f, 8.0f, "ms" },
                    { "release",   "Suelta", 10.0f, 1000.0f, 150.0f, "ms" },
                    { "makeup",    "Ganancia", 0.0f, 24.0f, 6.0f, "dB" },
                    { "knee",      "Codo", 0.0f, 24.0f, 0.0f, "dB" },
                    { "keyLowCut", "Escuchar desde", 20.0f, 500.0f, 20.0f, "Hz" },
                    { "mix",       "Mezcla", 0.0f, 1.0f, 1.0f, "%" } } },

                { EffectType::multiband, "multiband", "Compresor multibanda", "Dinámica", 0xff2a4f6e,
                  { { "lowFreq",       "Cruce grave", 40.0f, 1000.0f, 150.0f, "Hz" },
                    { "highFreq",      "Cruce agudo", 1000.0f, 12000.0f, 3000.0f, "Hz" },
                    { "lowThreshold",  "Umbral graves", -60.0f, 0.0f, -24.0f, "dB" },
                    { "lowRatio",      "Ratio graves", 1.0f, 20.0f, 2.5f, ":1" },
                    { "lowGain",       "Graves", -18.0f, 18.0f, 0.0f, "dB" },
                    { "midThreshold",  "Umbral medios", -60.0f, 0.0f, -24.0f, "dB" },
                    { "midRatio",      "Ratio medios", 1.0f, 20.0f, 2.0f, ":1" },
                    { "midGain",       "Medios", -18.0f, 18.0f, 0.0f, "dB" },
                    { "highThreshold", "Umbral agudos", -60.0f, 0.0f, -28.0f, "dB" },
                    { "highRatio",     "Ratio agudos", 1.0f, 20.0f, 2.0f, ":1" },
                    { "highGain",      "Agudos", -18.0f, 18.0f, 0.0f, "dB" },
                    { "attack",        "Ataque", 0.1f, 200.0f, 12.0f, "ms" },
                    { "release",       "Suelta", 10.0f, 1000.0f, 140.0f, "ms" },
                    { "mix",           "Mezcla", 0.0f, 1.0f, 1.0f, "%" },
                    { "output",        "Salida", -18.0f, 18.0f, 0.0f, "dB" } } },

                { EffectType::limiter, "limiter", "Limitador", "Dinámica", 0xff7c2f3a,
                  { { "gain",      "Ganancia", 0.0f, 24.0f, 0.0f, "dB" },
                    { "ceiling",   "Techo", -12.0f, 0.0f, -1.0f, "dB" },
                    { "release",   "Suelta", 10.0f, 1000.0f, 120.0f, "ms" } } },

                { EffectType::clipper, "clipper", "Recortador", "Dinámica", 0xff8a4a2a,
                  { { "input",     "Entrada", -24.0f, 24.0f, 0.0f, "dB" },
                    { "ceiling",   "Techo", -24.0f, 0.0f, -1.0f, "dB" },
                    { "hardness",  "Dureza", 0.0f, 1.0f, 0.7f, "%" } } },

                { EffectType::sidechain, "sidechain", "Sidechain", "Dinámica", 0xff2f6a5a,
                  { { "threshold",  "Umbral", -60.0f, 0.0f, -30.0f, "dB" },
                    { "ratio",      "Ratio", 1.0f, 20.0f, 6.0f, ":1" },
                    { "attack",     "Ataque", 0.1f, 100.0f, 3.0f, "ms" },
                    { "hold",       "Retención", 0.0f, 500.0f, 20.0f, "ms" },
                    { "release",    "Suelta", 10.0f, 1000.0f, 180.0f, "ms" },
                    { "range",      "Máx. reducción", 0.0f, 48.0f, 24.0f, "dB" },
                    { "keyLowCut",  "Clave: desde", 20.0f, 2000.0f, 20.0f, "Hz" },
                    { "keyHighCut", "Clave: hasta", 60.0f, 20000.0f, 20000.0f, "Hz" },
                    { "mix",        "Mezcla", 0.0f, 1.0f, 1.0f, "%" },
                    { "listen",     "Oír clave", 0.0f, 1.0f, 0.0f, "", true } } },

                { EffectType::utility, "utility", "Utilidad de canal", "Mezcla", 0xff6a6458,
                  { { "gain",        "Ganancia", -36.0f, 24.0f, 0.0f, "dB" },
                    { "delay",       "Retardo", 0.0f, 100.0f, 0.0f, "ms" },
                    { "width",       "Anchura", 0.0f, 2.0f, 1.0f, "%" },
                    { "monoBelow",   "Mono hasta", 20.0f, 500.0f, 20.0f, "Hz" },
                    { "invertLeft",  "Invertir izq.", 0.0f, 1.0f, 0.0f, "", true },
                    { "invertRight", "Invertir der.", 0.0f, 1.0f, 0.0f, "", true },
                    { "swapSides",   "Cambiar lados", 0.0f, 1.0f, 0.0f, "", true } } },

                { EffectType::saturation, "saturation", "Saturación", "Saturación", 0xff9a5a2a,
                  { { "amount",    "Cantidad", 0.0f, 1.0f, 0.3f, "%" },
                    { "character", "Carácter", 0.0f, 2.0f, 0.0f, "", false, { "Cinta", "Válvula", "Transistor" } },
                    { "keepBelow", "Respetar hasta", 20.0f, 500.0f, 20.0f, "Hz" },
                    { "mix",       "Mezcla", 0.0f, 1.0f, 1.0f, "%" },
                    { "output",    "Salida", -24.0f, 12.0f, 0.0f, "dB" },
                    { "autoGain",  "Igualar volumen", 0.0f, 1.0f, 1.0f, "", true } } },

                { EffectType::overdrive, "overdrive", "Overdrive", "Saturación", 0xff3f7a3a,
                  { { "drive", "Drive", 0.0f, 40.0f, 18.0f, "dB" },
                    { "tone",  "Tono", 0.0f, 1.0f, 0.5f, "%" },
                    { "level", "Nivel", -24.0f, 12.0f, -4.0f, "dB" } } },

                { EffectType::distortion, "distortion", "Distorsión", "Saturación", 0xffb9461f,
                  { { "gain",  "Ganancia", 0.0f, 50.0f, 30.0f, "dB" },
                    { "tone",  "Tono", 0.0f, 1.0f, 0.55f, "%" },
                    { "level", "Nivel", -30.0f, 6.0f, -12.0f, "dB" } } },

                { EffectType::fuzz, "fuzz", "Fuzz", "Saturación", 0xff7a3b8c,
                  { { "fuzz",  "Fuzz", 0.0f, 1.0f, 0.7f, "%" },
                    { "tone",  "Tono", 0.0f, 1.0f, 0.5f, "%" },
                    { "level", "Nivel", -30.0f, 6.0f, -14.0f, "dB" } } },

                { EffectType::amp, "amp", "Amplificador", "Saturación", 0xff5a4026,
                  { { "gain",     "Ganancia", 0.0f, 1.0f, 0.45f, "%" },
                    { "bass",     "Graves", 0.0f, 1.0f, 0.5f, "%" },
                    { "mid",      "Medios", 0.0f, 1.0f, 0.5f, "%" },
                    { "treble",   "Agudos", 0.0f, 1.0f, 0.55f, "%" },
                    { "master",   "Master", -30.0f, 6.0f, -8.0f, "dB" },
                    { "cabinet",  "Pantalla", 0.0f, 1.0f, 1.0f, "", true } } },

                { EffectType::cabinet, "cabinet", "Pantalla (IR)", "Saturación", 0xff46382a,
                  { { "model",   "Pantalla", 0.0f, static_cast<float> (cabinetNames().size()), 0.0f, "", false, withOwnFile (cabinetNames()), true },
                    { "lowCut",  "Quitar graves", 20.0f, 500.0f, 20.0f, "Hz" },
                    { "highCut", "Quitar agudos", 1000.0f, 20000.0f, 20000.0f, "Hz" },
                    { "level",   "Nivel", -24.0f, 24.0f, 0.0f, "dB" },
                    { "mix",     "Mezcla", 0.0f, 1.0f, 1.0f, "%" } } },

                { EffectType::eq, "eq", "Ecualizador", "Filtro", 0xff4d5560,
                  { { "low",     "Graves", -15.0f, 15.0f, 0.0f, "dB" },
                    { "midFreq", "Frec. medios", 200.0f, 5000.0f, 900.0f, "Hz" },
                    { "mid",     "Medios", -15.0f, 15.0f, 0.0f, "dB" },
                    { "high",    "Agudos", -15.0f, 15.0f, 0.0f, "dB" },
                    { "output",  "Salida", -18.0f, 18.0f, 0.0f, "dB" } } },

                { EffectType::parametricEq, "peq", "EQ paramétrico", "Filtro", 0xff3d5a66,
                  { { "hpSlope",  "Paso altos", 0.0f, 3.0f, 0.0f, "", false, { "Apagado", "12 dB/oct", "24 dB/oct", "48 dB/oct" } },
                    { "hpFreq",   "Frec. P. altos", 20.0f, 1000.0f, 80.0f, "Hz" },
                    { "lowFreq",  "Frec. graves", 20.0f, 1000.0f, 100.0f, "Hz" },
                    { "lowGain",  "Graves", -18.0f, 18.0f, 0.0f, "dB" },
                    { "b1Freq",   "Frec. 1", 20.0f, 20000.0f, 250.0f, "Hz" },
                    { "b1Gain",   "Banda 1", -18.0f, 18.0f, 0.0f, "dB" },
                    { "b1Q",      "Q 1", 0.1f, 10.0f, 1.0f, "" },
                    { "b2Freq",   "Frec. 2", 20.0f, 20000.0f, 1000.0f, "Hz" },
                    { "b2Gain",   "Banda 2", -18.0f, 18.0f, 0.0f, "dB" },
                    { "b2Q",      "Q 2", 0.1f, 10.0f, 1.0f, "" },
                    { "b3Freq",   "Frec. 3", 20.0f, 20000.0f, 4000.0f, "Hz" },
                    { "b3Gain",   "Banda 3", -18.0f, 18.0f, 0.0f, "dB" },
                    { "b3Q",      "Q 3", 0.1f, 10.0f, 1.0f, "" },
                    { "b4Freq",   "Frec. 4", 20.0f, 20000.0f, 8000.0f, "Hz" },
                    { "b4Gain",   "Banda 4", -18.0f, 18.0f, 0.0f, "dB" },
                    { "b4Q",      "Q 4", 0.1f, 10.0f, 1.0f, "" },
                    { "highFreq", "Frec. agudos", 1000.0f, 20000.0f, 10000.0f, "Hz" },
                    { "highGain", "Agudos", -18.0f, 18.0f, 0.0f, "dB" },
                    { "lpSlope",  "Paso bajos", 0.0f, 3.0f, 0.0f, "", false, { "Apagado", "12 dB/oct", "24 dB/oct", "48 dB/oct" } },
                    { "lpFreq",   "Frec. P. bajos", 20.0f, 20000.0f, 18000.0f, "Hz" },
                    { "output",   "Salida", -18.0f, 18.0f, 0.0f, "dB" } } },

                { EffectType::dynamicEq, "dyneq", "EQ dinámico", "Filtro", 0xff35606a,
                  { { "aFreq",      "Frec. A", 20.0f, 20000.0f, 300.0f, "Hz" },
                    { "aQ",         "Q A", 0.1f, 10.0f, 1.2f, "" },
                    { "aThreshold", "Umbral A", -80.0f, 0.0f, -30.0f, "dB" },
                    { "aRange",     "Cambio A", -18.0f, 18.0f, 0.0f, "dB" },
                    { "bFreq",      "Frec. B", 20.0f, 20000.0f, 3500.0f, "Hz" },
                    { "bQ",         "Q B", 0.1f, 10.0f, 1.2f, "" },
                    { "bThreshold", "Umbral B", -80.0f, 0.0f, -30.0f, "dB" },
                    { "bRange",     "Cambio B", -18.0f, 18.0f, 0.0f, "dB" },
                    { "attack",     "Ataque", 0.1f, 200.0f, 5.0f, "ms" },
                    { "release",    "Suelta", 10.0f, 1000.0f, 120.0f, "ms" },
                    { "output",     "Salida", -18.0f, 18.0f, 0.0f, "dB" } } },

                { EffectType::midSideEq, "mseq", "EQ centro y lados", "Filtro", 0xff50586e,
                  { { "midLowFreq",   "Centro: frec. graves", 20.0f, 1000.0f, 100.0f, "Hz" },
                    { "midLowGain",   "Centro: graves", -18.0f, 18.0f, 0.0f, "dB" },
                    { "midFreq",      "Centro: frec.", 20.0f, 20000.0f, 1000.0f, "Hz" },
                    { "midGain",      "Centro: campana", -18.0f, 18.0f, 0.0f, "dB" },
                    { "midQ",         "Centro: Q", 0.1f, 10.0f, 1.0f, "" },
                    { "midHighFreq",  "Centro: frec. agudos", 1000.0f, 20000.0f, 10000.0f, "Hz" },
                    { "midHighGain",  "Centro: agudos", -18.0f, 18.0f, 0.0f, "dB" },
                    { "sideLowCut",   "Lados: desde", 20.0f, 1000.0f, 20.0f, "Hz" },
                    { "sideFreq",     "Lados: frec.", 20.0f, 20000.0f, 1000.0f, "Hz" },
                    { "sideGain",     "Lados: campana", -18.0f, 18.0f, 0.0f, "dB" },
                    { "sideQ",        "Lados: Q", 0.1f, 10.0f, 1.0f, "" },
                    { "sideHighFreq", "Lados: frec. agudos", 1000.0f, 20000.0f, 10000.0f, "Hz" },
                    { "sideHighGain", "Lados: agudos", -18.0f, 18.0f, 0.0f, "dB" },
                    { "sideLevel",    "Lados: nivel", -24.0f, 12.0f, 0.0f, "dB" },
                    { "output",       "Salida", -18.0f, 18.0f, 0.0f, "dB" } } },

                { EffectType::treble, "treble", "Filtro de agudos", "Filtro", 0xff5a6a8a,
                  { { "cutSlope",  "Corte", 0.0f, 6.0f, 2.0f, "", false,
                      { "Apagado", "6 dB/oct", "12 dB/oct", "18 dB/oct", "24 dB/oct", "36 dB/oct", "48 dB/oct" } },
                    { "cutFreq",   "Frec. corte", 1000.0f, 20000.0f, 16000.0f, "Hz" },
                    { "cutPeak",   "Realce", 0.0f, 12.0f, 0.0f, "dB" },
                    { "shelfFreq", "Frec. brillo", 1500.0f, 16000.0f, 8000.0f, "Hz" },
                    { "shelfGain", "Brillo", -12.0f, 12.0f, 0.0f, "dB" },
                    { "listen",    "Oír lo quitado", 0.0f, 1.0f, 0.0f, "", true } } },

                { EffectType::wah, "wah", "Wah", "Filtro", 0xff8a6a1d,
                  { { "mode",        "Auto", 0.0f, 1.0f, 1.0f, "", true },
                    { "position",    "Pedal", 0.0f, 1.0f, 0.5f, "%" },
                    { "sensitivity", "Sensibilidad", 0.0f, 1.0f, 0.6f, "%" },
                    { "resonance",   "Resonancia", 0.0f, 1.0f, 0.6f, "%" },
                    { "mix",         "Mezcla", 0.0f, 1.0f, 1.0f, "%" } } },

                { EffectType::chorus, "chorus", "Chorus", "Modulación", 0xff2f8a8a,
                  { { "rate",  "Velocidad", 0.05f, 5.0f, 0.8f, "Hz" },
                    { "depth", "Profundidad", 0.0f, 1.0f, 0.5f, "%" },
                    { "mix",   "Mezcla", 0.0f, 1.0f, 0.5f, "%" },
                    { "sync",  "Al tempo", 0.0f, 14.0f, 0.0f, "", false, syncNames() } } },

                { EffectType::flanger, "flanger", "Flanger", "Modulación", 0xff2c5e9a,
                  { { "rate",     "Velocidad", 0.05f, 5.0f, 0.3f, "Hz" },
                    { "depth",    "Profundidad", 0.0f, 1.0f, 0.7f, "%" },
                    { "feedback", "Realim.", -0.95f, 0.95f, 0.5f, "" },
                    { "mix",      "Mezcla", 0.0f, 1.0f, 0.5f, "%" },
                    { "sync",     "Al tempo", 0.0f, 14.0f, 0.0f, "", false, syncNames() } } },

                { EffectType::phaser, "phaser", "Phaser", "Modulación", 0xffa0602a,
                  { { "rate",     "Velocidad", 0.05f, 5.0f, 0.5f, "Hz" },
                    { "depth",    "Profundidad", 0.0f, 1.0f, 0.8f, "%" },
                    { "feedback", "Realim.", 0.0f, 0.9f, 0.4f, "%" },
                    { "mix",      "Mezcla", 0.0f, 1.0f, 0.5f, "%" },
                    { "sync",     "Al tempo", 0.0f, 14.0f, 0.0f, "", false, syncNames() } } },

                { EffectType::tremolo, "tremolo", "Trémolo", "Modulación", 0xff6e7a2a,
                  { { "rate",  "Velocidad", 0.5f, 15.0f, 5.0f, "Hz" },
                    { "depth", "Profundidad", 0.0f, 1.0f, 0.6f, "%" },
                    { "shape", "Forma", 0.0f, 1.0f, 0.0f, "%" },
                    { "sync",  "Al tempo", 0.0f, 14.0f, 0.0f, "", false, syncNames() } } },

                { EffectType::delay, "delay", "Delay", "Tiempo", 0xff2d3a6e,
                  { { "time",     "Tiempo", 20.0f, 2000.0f, 380.0f, "ms" },
                    { "feedback", "Repeticiones", 0.0f, 0.95f, 0.35f, "%" },
                    { "tone",     "Tono", 0.0f, 1.0f, 0.6f, "%" },
                    { "mix",      "Mezcla", 0.0f, 1.0f, 0.3f, "%" },
                    { "pingpong", "Ping-pong", 0.0f, 1.0f, 0.0f, "", true },
                    { "sync",     "Al tempo", 0.0f, 14.0f, 0.0f, "", false, syncNames() },
                    { "lowCut",   "Quitar graves", 20.0f, 1000.0f, 20.0f, "Hz" },
                    { "wetOnly",  "Solo el efecto", 0.0f, 1.0f, 0.0f, "", true } } },

                { EffectType::reverb, "reverb", "Reverb", "Tiempo", 0xff4a3a6a,
                  { { "size",    "Sala", 0.0f, 1.0f, 0.6f, "%" },
                    { "damping", "Brillo", 0.0f, 1.0f, 0.5f, "%" },
                    { "width",   "Anchura", 0.0f, 1.0f, 1.0f, "%" },
                    { "mix",     "Mezcla", 0.0f, 1.0f, 0.25f, "%" },
                    { "predelay", "Retardo previo", 0.0f, 250.0f, 0.0f, "ms" },
                    { "decay",    "Duración", 0.0f, 20.0f, 0.0f, "s" },
                    { "lowCut",   "Quitar graves", 20.0f, 1000.0f, 20.0f, "Hz" },
                    { "wetOnly",  "Solo el efecto", 0.0f, 1.0f, 0.0f, "", true } } },

                { EffectType::convolution, "convolution", "Reverb de convolución", "Tiempo", 0xff3a3f6e,
                  { { "space",    "Espacio", 0.0f, static_cast<float> (spaceNames().size()), 2.0f, "", false, withOwnFile (spaceNames()), true },
                    { "size",     "Tamaño", 0.5f, 2.0f, 1.0f, "%", false, {}, true },
                    { "length",   "Duración", 0.05f, 1.0f, 1.0f, "%", false, {}, true },
                    { "predelay", "Retardo previo", 0.0f, 250.0f, 0.0f, "ms" },
                    { "lowCut",   "Quitar graves", 20.0f, 1000.0f, 20.0f, "Hz" },
                    { "highCut",  "Quitar agudos", 1000.0f, 20000.0f, 20000.0f, "Hz" },
                    { "width",    "Anchura", 0.0f, 1.5f, 1.0f, "%" },
                    { "mix",      "Mezcla", 0.0f, 1.0f, 0.25f, "%" },
                    { "wetOnly",  "Solo el efecto", 0.0f, 1.0f, 0.0f, "", true } } },

                // --- Voz -----------------------------------------------------------------
                { EffectType::autotune, "autotune", "Afinador automático", "Voz", 0xff8a2f5e,
                  { { "key",       "Tonalidad", 0.0f, 11.0f, 0.0f, "", false, keyNames() },
                    { "scale",     "Escala", 0.0f, 6.0f, 0.0f, "", false, scaleNames() },
                    { "speed",     "Velocidad", 0.0f, 400.0f, 25.0f, "ms" },
                    { "amount",    "Intensidad", 0.0f, 1.0f, 1.0f, "%" },
                    { "transpose", "Transponer", -12.0f, 12.0f, 0.0f, "st" },
                    { "formant",   "Formante", -6.0f, 6.0f, 0.0f, "st" },
                    { "voice",     "Tipo de voz", 0.0f, 2.0f, 1.0f, "", false, voiceNames() } } },

                { EffectType::harmonizer, "harmonizer", "Armonizador", "Voz", 0xff5e3a8a,
                  { { "key",      "Tonalidad", 0.0f, 11.0f, 0.0f, "", false, keyNames() },
                    { "scale",    "Escala", 0.0f, 6.0f, 1.0f, "", false, scaleNames() },
                    { "interval", "Intervalo", 0.0f, 7.0f, 0.0f, "", false, intervalNames() },
                    { "level",    "Armonía", 0.0f, 1.0f, 0.6f, "%" },
                    { "dry",      "Voz original", 0.0f, 1.0f, 1.0f, "%" },
                    { "width",    "Anchura", 0.0f, 1.0f, 0.5f, "%" },
                    { "voice",    "Tipo de voz", 0.0f, 2.0f, 1.0f, "", false, voiceNames() } } },

                { EffectType::deesser, "deesser", "De-esser", "Voz", 0xff3a6a7a,
                  { { "frequency", "Frecuencia", 2000.0f, 10000.0f, 6000.0f, "Hz" },
                    { "threshold", "Umbral", -60.0f, 0.0f, -30.0f, "dB" },
                    { "range",     "Reducción", 0.0f, 24.0f, 10.0f, "dB" },
                    { "listen",    "Solo eses", 0.0f, 1.0f, 0.0f, "", true } } },

                { EffectType::doubler, "doubler", "Doblador", "Voz", 0xff6a5a2a,
                  { { "spread",    "Separación", 8.0f, 40.0f, 16.0f, "ms" },
                    { "variation", "Variación", 0.0f, 1.0f, 0.5f, "%" },
                    { "mix",       "Mezcla", 0.0f, 1.0f, 0.5f, "%" },
                    { "width",     "Anchura", 0.0f, 1.0f, 1.0f, "%" } } },

                { EffectType::ringmod, "ringmod", "Modulador en anillo", "Especial", 0xff3a7a4a,
                  { { "frequency", "Frecuencia", 10.0f, 2000.0f, 60.0f, "Hz" },
                    { "motion",    "Movimiento", 0.0f, 1.0f, 0.0f, "%" },
                    { "mix",       "Mezcla", 0.0f, 1.0f, 1.0f, "%" } } },

                { EffectType::lofi, "lofi", "Lo-fi", "Especial", 0xff5a5a62,
                  { { "bits",      "Bits", 2.0f, 16.0f, 8.0f, "bits" },
                    { "rate",      "Muestreo", 1000.0f, 24000.0f, 8000.0f, "Hz" },
                    { "mix",       "Mezcla", 0.0f, 1.0f, 1.0f, "%" } } },
            };
            return catalog;
        }

        // =====================================================================
        // Utilidades
        // =====================================================================
        struct Smoothed
        {
            float current = 0.0f, coeff = 0.999f;
            void prepare (double sampleRate, float initial) { current = initial; coeff = static_cast<float> (std::exp (-1.0 / (0.02 * sampleRate))); }
            float next (float target) noexcept { current = target + coeff * (current - target); return current; }
        };

        /** Seno rápido para LFO (fase 0..1). */
        inline float lfoSine (float phase) noexcept { return std::sin (twoPi * phase); }

        /** Fase de un LFO: libre, o clavada a los pulsos de la canción. */
        struct LfoClock
        {
            double phase = 0.0, increment = 0.0;
            void start (double sampleRate, double hz, int sync, double tempo, double songBeat) noexcept
            {
                const double beats = syncBeats (sync);
                if (beats > 0.0)
                {
                    hz = tempo / 60.0 / beats;
                    if (songBeat >= 0.0)
                        phase = songBeat / beats - std::floor (songBeat / beats);
                }
                increment = hz / sampleRate;
            }
            float next() noexcept
            {
                phase += increment;
                if (phase >= 1.0)
                    phase -= std::floor (phase);
                return static_cast<float> (phase);
            }
            void advance (double seconds, double hz) noexcept { phase += seconds * hz; phase -= std::floor (phase); }
        };

        inline float softClip (float x) noexcept { return std::tanh (x); }

        // =====================================================================
        class Gate final : public Effect
        {
        public:
            Gate() : Effect (descriptorFor (EffectType::gate)) {}

            void prepare (double sr, int) override { sampleRate = sr; reset(); }
            void reset() noexcept override { envelope = 0.0f; gain = 0.0f; }

            void process (float* l, float* r, int n) noexcept override
            {
                const float threshold = dbToGain (param (0));
                const float attack = std::exp (-1.0f / (0.001f * static_cast<float> (sampleRate)));
                const float release = std::exp (-1.0f / (param (1) * 0.001f * static_cast<float> (sampleRate)));
                const float detect = std::exp (-1.0f / (0.005f * static_cast<float> (sampleRate)));

                for (int i = 0; i < n; ++i)
                {
                    const float level = std::max (std::abs (l[i]), std::abs (r[i]));
                    envelope = level > envelope ? level : level + detect * (envelope - level);
                    const float target = envelope > threshold ? 1.0f : 0.0f;
                    gain = target + (target > gain ? attack : release) * (gain - target);
                    l[i] *= gain;
                    if (r != l) r[i] *= gain;
                }
            }

        private:
            double sampleRate = 44100.0;
            float envelope = 0.0f, gain = 0.0f;
        };

        // =====================================================================
        class Compressor final : public Effect
        {
        public:
            Compressor() : Effect (descriptorFor (EffectType::compressor)) {}

            void prepare (double sr, int) override { sampleRate = sr; reset(); }
            void reset() noexcept override { envelopeDb = 0.0f; for (auto& s : keyState) s.reset(); }

            void process (float* l, float* r, int n) noexcept override
            {
                const float knee = param (5), mix = param (7);
                const bool filtered = param (6) > 20.5f;
                if (filtered)
                    keyCut = designMatched (EqShape::highPass, sampleRate, static_cast<double> (param (6)), 0.7071, 0.0);
                const float slope = 1.0f - 1.0f / std::max (1.0f, param (1));
                const float threshold = param (0);
                const float attack = std::exp (-1.0f / (param (2) * 0.001f * static_cast<float> (sampleRate)));
                const float release = std::exp (-1.0f / (param (3) * 0.001f * static_cast<float> (sampleRate)));
                const float makeup = dbToGain (param (4));

                for (int i = 0; i < n; ++i)
                {
                    const float keyL = filtered ? keyState[0].process (keyCut, l[i]) : l[i];
                    const float keyR = filtered ? keyState[1].process (keyCut, r[i]) : r[i];
                    const float levelDb = gainToDb (std::max (std::abs (keyL), std::abs (keyR)));
                    // Codo: alrededor del umbral la compresión entra poco a poco
                    const float over = levelDb - threshold;
                    const float reductionDb = over >= 0.5f * knee ? std::max (0.0f, over) * slope
                                            : over > -0.5f * knee ? slope * (over + 0.5f * knee) * (over + 0.5f * knee) / (2.0f * knee) : 0.0f;
                    envelopeDb = reductionDb > envelopeDb ? reductionDb + attack * (envelopeDb - reductionDb)
                                                          : reductionDb + release * (envelopeDb - reductionDb);
                    envelopeDb = std::max (0.0f, envelopeDb);
                    const float g = 1.0f + mix * (dbToGain (-envelopeDb) * makeup - 1.0f);
                    l[i] *= g;
                    if (r != l) r[i] *= g;
                }
            }

            float gainReductionDb() const noexcept { return envelopeDb; }

        private:
            double sampleRate = 44100.0;
            float envelopeDb = 0.0f;
            BiquadCoeffs keyCut;
            BiquadState keyState[2];
        };

        // =====================================================================
        /** Base de las saturaciones: filtro de entrada, curva sobremuestreada, tono y nivel. */
        class Drive : public Effect
        {
        public:
            using Effect::Effect;

            void prepare (double sr, int) override
            {
                sampleRate = sr;
                for (auto& f : preFilter) f.set (Biquad::Kind::highPass, sr, preHighPassHz(), 0.5);
                reset();
            }

            void reset() noexcept override
            {
                for (int c = 0; c < 2; ++c)
                {
                    preFilter[c].reset();
                    toneFilter[c].reset();
                    oversampler[c].reset();
                    dcBlock[c].reset();
                }
            }

            void process (float* l, float* r, int n) noexcept override
            {
                const float tone = param (1);
                if (std::abs (tone - lastTone) > 1.0e-4f)
                {
                    lastTone = tone;
                    const double cutoff = 700.0 * std::pow (12.0, static_cast<double> (tone));   // 700 Hz .. 8,4 kHz
                    for (auto& f : toneFilter) f.set (Biquad::Kind::lowPass, sampleRate, cutoff, 0.707);
                }
                for (auto& f : dcBlock) f.set (Biquad::Kind::highPass, sampleRate, 20.0, 0.707);

                const int channels = r == l ? 1 : 2;
                float* data[2] = { l, r };
                const float inputGain = drive();
                const float out = dbToGain (param (2));

                for (int c = 0; c < channels; ++c)
                {
                    for (int i = 0; i < n; ++i)
                    {
                        float x = preFilter[c].process (data[c][i]) * inputGain;
                        float up[2];
                        oversampler[c].up (x, up);
                        up[0] = shape (up[0]);
                        up[1] = shape (up[1]);
                        x = oversampler[c].down (up);
                        x = toneFilter[c].process (dcBlock[c].process (x));
                        data[c][i] = x * out;
                    }
                }
            }

            int latencySamples() const noexcept override { return Oversampler2x::latency; }

        protected:
            virtual float drive() const noexcept = 0;
            virtual float shape (float x) const noexcept = 0;
            virtual double preHighPassHz() const noexcept { return 300.0; }

            double sampleRate = 44100.0;

        private:
            Biquad preFilter[2], toneFilter[2], dcBlock[2];
            Oversampler2x oversampler[2];
            float lastTone = -1.0f;
        };

        class Overdrive final : public Drive
        {
        public:
            Overdrive() : Drive (descriptorFor (EffectType::overdrive)) {}
        protected:
            float drive() const noexcept override { return dbToGain (param (0)); }
            double preHighPassHz() const noexcept override { return 400.0; }   // realza los medios antes de saturar
            float shape (float x) const noexcept override
            {
                // Recorte suave asimétrico (diodos de silicio en la realimentación)
                return x >= 0.0f ? softClip (x) : softClip (x * 0.85f) / 0.85f * 0.9f;
            }
        };

        class Distortion final : public Drive
        {
        public:
            Distortion() : Drive (descriptorFor (EffectType::distortion)) {}
        protected:
            float drive() const noexcept override { return dbToGain (param (0)); }
            double preHighPassHz() const noexcept override { return 200.0; }
            float shape (float x) const noexcept override
            {
                // Recorte duro redondeado
                return std::clamp (x * 1.5f - 0.5f * x * x * x, -1.0f, 1.0f);
            }
        };

        class Fuzz final : public Drive
        {
        public:
            Fuzz() : Drive (descriptorFor (EffectType::fuzz)) {}
        protected:
            float drive() const noexcept override { return dbToGain (20.0f + 40.0f * param (0)); }
            double preHighPassHz() const noexcept override { return 90.0; }
            float shape (float x) const noexcept override
            {
                // Transistor polarizado: recorte asimétrico casi cuadrado
                const float biased = x + 0.25f;
                return std::clamp (biased, -0.6f, 1.0f) - 0.2f;
            }
        };

        // =====================================================================
        class Amp final : public Effect
        {
        public:
            Amp() : Effect (descriptorFor (EffectType::amp)) {}

            void prepare (double sr, int) override
            {
                sampleRate = sr;
                for (int c = 0; c < 2; ++c)
                {
                    inputHp[c].set (Biquad::Kind::highPass, sr, 80.0, 0.707);
                    interstage[c].set (Biquad::Kind::highPass, sr, 150.0, 0.707);
                    cabHp[c].set (Biquad::Kind::highPass, sr, 90.0, 0.8);
                    cabPeak[c].set (Biquad::Kind::peak, sr, 1800.0, 1.2, 4.0);
                    cabLp1[c].set (Biquad::Kind::lowPass, sr, 4800.0, 0.7);
                    cabLp2[c].set (Biquad::Kind::lowPass, sr, 5500.0, 0.6);
                }
                lastBass = lastMid = lastTreble = -1.0f;
                reset();
            }

            void reset() noexcept override
            {
                for (int c = 0; c < 2; ++c)
                {
                    for (auto* b : { &inputHp[c], &interstage[c], &bass[c], &mid[c], &treble[c], &cabHp[c], &cabPeak[c], &cabLp1[c], &cabLp2[c] })
                        b->reset();
                    oversampler[c].reset();
                }
            }

            void process (float* l, float* r, int n) noexcept override
            {
                updateToneStack();

                const float g = param (0);
                const float preGain = dbToGain (6.0f + 42.0f * g);
                const float master = dbToGain (param (4));
                const bool cabinet = param (5) >= 0.5f;
                const int channels = r == l ? 1 : 2;
                float* data[2] = { l, r };

                for (int c = 0; c < channels; ++c)
                {
                    for (int i = 0; i < n; ++i)
                    {
                        float x = inputHp[c].process (data[c][i]) * preGain;
                        float up[2];
                        oversampler[c].up (x, up);
                        for (auto& s : up)
                        {
                            s = softClip (s + 0.1f) - softClip (0.1f);                 // primera válvula (asimétrica)
                            s = interstage[c].process (s) * 3.0f;
                            s = softClip (s);                                         // segunda etapa
                        }
                        x = oversampler[c].down (up);

                        x = treble[c].process (mid[c].process (bass[c].process (x)));
                        x = softClip (x * 1.2f) * 0.85f;                              // etapa de potencia

                        if (cabinet)
                            x = cabLp2[c].process (cabLp1[c].process (cabPeak[c].process (cabHp[c].process (x))));

                        data[c][i] = x * master;
                    }
                }
            }

            int latencySamples() const noexcept override { return Oversampler2x::latency; }

        private:
            void updateToneStack() noexcept
            {
                const float b = param (1), m = param (2), t = param (3);
                if (b == lastBass && m == lastMid && t == lastTreble)
                    return;
                lastBass = b; lastMid = m; lastTreble = t;
                for (int c = 0; c < 2; ++c)
                {
                    bass[c].set (Biquad::Kind::lowShelf, sampleRate, 120.0, 0.7, (b - 0.5) * 24.0);
                    mid[c].set (Biquad::Kind::peak, sampleRate, 650.0, 0.8, (m - 0.5) * 24.0);
                    treble[c].set (Biquad::Kind::highShelf, sampleRate, 3200.0, 0.7, (t - 0.5) * 24.0);
                }
            }

            double sampleRate = 44100.0;
            Biquad inputHp[2], interstage[2], bass[2], mid[2], treble[2], cabHp[2], cabPeak[2], cabLp1[2], cabLp2[2];
            Oversampler2x oversampler[2];
            float lastBass = -1.0f, lastMid = -1.0f, lastTreble = -1.0f;
        };

        // =====================================================================
        class Equalizer final : public Effect
        {
        public:
            Equalizer() : Effect (descriptorFor (EffectType::eq)) {}

            void prepare (double sr, int) override
            {
                sampleRate = sr;
                smoothing = static_cast<float> (1.0 - std::exp (-static_cast<double> (chunk) / (0.020 * sr)));
                first = true;
                reset();
            }
            void reset() noexcept override { for (int c = 0; c < 2; ++c) { low[c].reset(); mid[c].reset(); high[c].reset(); } }

            void process (float* l, float* r, int n) noexcept override
            {
                const int channels = r == l ? 1 : 2;
                float* data[2] = { l, r };
                for (int offset = 0; offset < n; offset += chunk)
                {
                    const int count = std::min (chunk, n - offset);
                    const float previousOut = out;
                    update();
                    for (int c = 0; c < channels; ++c)
                        for (int i = 0; i < count; ++i)
                        {
                            const float g = previousOut + (out - previousOut) * static_cast<float> (i + 1) / static_cast<float> (count);
                            auto& x = data[c][offset + i];
                            x = high[c].process (mid[c].process (low[c].process (x))) * g;
                        }
                }
            }

        private:
            static constexpr int chunk = 32;

            /** Mandos suavizados (unos 20 ms): moverlos sonando no hace ruido de «cremallera». */
            void update() noexcept
            {
                bool changed = first;
                for (int p = 0; p < 5; ++p)
                {
                    const float target = param (p);
                    auto& v = now[static_cast<size_t> (p)];
                    if (first)
                        v = target;
                    else if (v != target)
                    {
                        v += (target - v) * smoothing;
                        if (std::abs (v - target) < 1.0e-3f)
                            v = target;
                        changed = true;
                    }
                }
                first = false;
                if (! changed)
                    return;
                for (int c = 0; c < 2; ++c)
                {
                    low[c].set (Biquad::Kind::lowShelf, sampleRate, 110.0, 0.7, now[0]);
                    mid[c].set (Biquad::Kind::peak, sampleRate, now[1], 0.9, now[2]);
                    high[c].set (Biquad::Kind::highShelf, sampleRate, 7000.0, 0.7, now[3]);
                }
                out = dbToGain (now[4]);
            }

            double sampleRate = 44100.0;
            Biquad low[2], mid[2], high[2];
            std::array<float, 5> now {};
            float out = 1.0f, smoothing = 0.1f;
            bool first = true;
        };

        // =====================================================================
        /** Filtro de estado variable (Chamberlin) para el wah. */
        struct Svf
        {
            float low = 0.0f, band = 0.0f;
            float bandPass (float x, float f, float q) noexcept
            {
                low += f * band;
                const float high = x - low - q * band;
                band += f * high;
                return band;
            }
            void reset() noexcept { low = band = 0.0f; }
        };

        class Wah final : public Effect
        {
        public:
            Wah() : Effect (descriptorFor (EffectType::wah)) {}

            void prepare (double sr, int) override { sampleRate = sr; position.prepare (sr, 0.5f); reset(); }
            void reset() noexcept override { envelope = 0.0f; svf[0].reset(); svf[1].reset(); }

            void process (float* l, float* r, int n) noexcept override
            {
                const bool automatic = param (0) >= 0.5f;
                const float manual = param (1), sens = param (2), mix = param (4);
                const float q = 1.0f - 0.85f * param (3);    // amortiguamiento: menos = más resonante
                const float attack = std::exp (-1.0f / (0.004f * static_cast<float> (sampleRate)));
                const float release = std::exp (-1.0f / (0.12f * static_cast<float> (sampleRate)));
                const int channels = r == l ? 1 : 2;

                for (int i = 0; i < n; ++i)
                {
                    const float level = std::max (std::abs (l[i]), std::abs (r[i]));
                    envelope = level > envelope ? level + attack * (envelope - level) : level + release * (envelope - level);
                    const float target = automatic ? std::clamp (envelope * (2.0f + 30.0f * sens), 0.0f, 1.0f) : manual;
                    const float pos = position.next (target);
                    const float freq = 350.0f * std::pow (7.0f, pos);                                  // 350 Hz .. 2,4 kHz
                    const float f = std::min (0.95f, 2.0f * std::sin (std::numbers::pi_v<float> * freq / static_cast<float> (sampleRate)));

                    float* data[2] = { l, r };
                    for (int c = 0; c < channels; ++c)
                    {
                        const float dry = data[c][i];
                        const float wet = svf[c].bandPass (dry, f, q) * 2.5f;
                        data[c][i] = dry + (wet - dry) * mix;
                    }
                }
            }

        private:
            double sampleRate = 44100.0;
            float envelope = 0.0f;
            Smoothed position;
            Svf svf[2];
        };

        // =====================================================================
        class Chorus final : public Effect
        {
        public:
            Chorus() : Effect (descriptorFor (EffectType::chorus)) {}

            void prepare (double sr, int) override
            {
                sampleRate = sr;
                for (auto& d : lines) d.setMaxDelay (static_cast<int> (0.05 * sr));
                reset();
            }
            void reset() noexcept override { for (auto& d : lines) d.reset(); lfo.phase = 0.0; }
            void advance (double seconds) noexcept override { lfo.advance (seconds, static_cast<double> (param (0))); }

            void process (float* l, float* r, int n) noexcept override
            {
                const float depth = param (1), mix = param (2);
                const float sr = static_cast<float> (sampleRate);
                lfo.start (sampleRate, static_cast<double> (param (0)), static_cast<int> (param (3)), tempo, songBeat);
                const float base = 0.012f * sr, sweep = 0.006f * sr * depth;
                const bool mono = r == l;

                for (int i = 0; i < n; ++i)
                {
                    const float phase = lfo.next();

                    const float inL = l[i], inR = mono ? inL : r[i];
                    lines[0].push (inL);
                    lines[1].push (inR);
                    const float wetL = lines[0].read (base + sweep * (0.5f + 0.5f * lfoSine (phase)));
                    const float wetR = lines[1].read (base + sweep * (0.5f + 0.5f * lfoSine (phase + 0.25f)));

                    l[i] = inL + (wetL - inL) * mix * 0.7f;
                    if (! mono) r[i] = inR + (wetR - inR) * mix * 0.7f;
                }
            }

        private:
            double sampleRate = 44100.0;
            DelayLine lines[2];
            LfoClock lfo;
        };

        // =====================================================================
        class Flanger final : public Effect
        {
        public:
            Flanger() : Effect (descriptorFor (EffectType::flanger)) {}

            void prepare (double sr, int) override
            {
                sampleRate = sr;
                for (auto& d : lines) d.setMaxDelay (static_cast<int> (0.02 * sr));
                reset();
            }
            void reset() noexcept override { for (auto& d : lines) d.reset(); lfo.phase = 0.0; feedbackState[0] = feedbackState[1] = 0.0f; }
            void advance (double seconds) noexcept override { lfo.advance (seconds, static_cast<double> (param (0))); }

            void process (float* l, float* r, int n) noexcept override
            {
                const float depth = param (1), feedback = param (2), mix = param (3);
                const float sr = static_cast<float> (sampleRate);
                lfo.start (sampleRate, static_cast<double> (param (0)), static_cast<int> (param (4)), tempo, songBeat);
                const float minDelay = 0.0005f * sr, sweep = 0.0065f * sr * depth;
                const int channels = r == l ? 1 : 2;
                float* data[2] = { l, r };

                for (int i = 0; i < n; ++i)
                {
                    const float phase = lfo.next();

                    for (int c = 0; c < channels; ++c)
                    {
                        const float wave = 0.5f + 0.5f * lfoSine (phase + (c == 1 ? 0.25f : 0.0f));
                        const float in = data[c][i];
                        lines[c].push (in + feedbackState[c] * feedback);
                        const float wet = lines[c].read (minDelay + sweep * wave);
                        feedbackState[c] = wet;
                        data[c][i] = in + (wet - in) * mix;
                    }
                }
            }

        private:
            double sampleRate = 44100.0;
            DelayLine lines[2];
            LfoClock lfo;
            float feedbackState[2] {};
        };

        // =====================================================================
        class Phaser final : public Effect
        {
        public:
            Phaser() : Effect (descriptorFor (EffectType::phaser)) {}

            void prepare (double sr, int) override { sampleRate = sr; reset(); }
            void reset() noexcept override
            {
                for (auto& ch : stages) ch.fill (0.0f);
                feedbackState[0] = feedbackState[1] = 0.0f;
                lfo.phase = 0.0;
            }
            void advance (double seconds) noexcept override { lfo.advance (seconds, static_cast<double> (param (0))); }

            void process (float* l, float* r, int n) noexcept override
            {
                const float depth = param (1), feedback = param (2), mix = param (3);
                const float sr = static_cast<float> (sampleRate);
                lfo.start (sampleRate, static_cast<double> (param (0)), static_cast<int> (param (4)), tempo, songBeat);
                const int channels = r == l ? 1 : 2;
                float* data[2] = { l, r };

                for (int i = 0; i < n; ++i)
                {
                    const float phase = lfo.next();

                    for (int c = 0; c < channels; ++c)
                    {
                        const float wave = 0.5f + 0.5f * lfoSine (phase + (c == 1 ? 0.2f : 0.0f));
                        const float freq = 200.0f * std::pow (8.0f, wave * depth);       // 200 Hz .. 1,6 kHz
                        const float t = std::tan (std::numbers::pi_v<float> * freq / sr);
                        const float a = (t - 1.0f) / (t + 1.0f);

                        const float in = data[c][i];
                        float x = in + feedbackState[c] * feedback;
                        for (auto& z : stages[c])
                        {
                            const float y = a * x + z;      // paso todo de primer orden
                            z = x - a * y;
                            x = y;
                        }
                        feedbackState[c] = x;
                        data[c][i] = in + (x - in) * mix;
                    }
                }
            }

        private:
            double sampleRate = 44100.0;
            std::array<std::array<float, 6>, 2> stages {};
            float feedbackState[2] {};
            LfoClock lfo;
        };

        // =====================================================================
        class Tremolo final : public Effect
        {
        public:
            Tremolo() : Effect (descriptorFor (EffectType::tremolo)) {}

            void prepare (double sr, int) override { sampleRate = sr; reset(); }
            void reset() noexcept override { lfo.phase = 0.0; }
            void advance (double seconds) noexcept override { lfo.advance (seconds, static_cast<double> (param (0))); }

            void process (float* l, float* r, int n) noexcept override
            {
                const float depth = param (1), shape = param (2);
                lfo.start (sampleRate, static_cast<double> (param (0)), static_cast<int> (param (3)), tempo, songBeat);

                for (int i = 0; i < n; ++i)
                {
                    const float phase = lfo.next();
                    const float sine = 0.5f + 0.5f * lfoSine (phase);
                    const float square = 0.5f + 0.5f * std::tanh (8.0f * lfoSine (phase));
                    const float wave = sine + (square - sine) * shape;
                    const float g = 1.0f - depth * wave;
                    l[i] *= g;
                    if (r != l) r[i] *= g;
                }
            }

        private:
            double sampleRate = 44100.0;
            LfoClock lfo;
        };

        // =====================================================================
        /**
            Limitador con anticipación (1,5 ms): ninguna muestra pasa del techo. La ganancia necesaria
            se toma como el mínimo de la ventana de anticipación y se suaviza con una media de la
            misma longitud, así que llega a su valor antes de que pase el pico; luego se recupera
            con la suelta. Es el último pedal de un máster.
        */
        class Limiter final : public Effect
        {
        public:
            Limiter() : Effect (descriptorFor (EffectType::limiter)) {}

            void prepare (double sr, int) override
            {
                sampleRate = sr;
                lookahead = std::max (1, static_cast<int> (std::lround (sr * 0.0015)));
                for (auto& d : delayed)
                    d.assign (static_cast<size_t> (lookahead + 1), 0.0f);
                required.assign (static_cast<size_t> (lookahead + 1), 1.0f);
                held.assign (static_cast<size_t> (lookahead + 1), 1.0f);
                reset();
            }

            void reset() noexcept override
            {
                for (auto& d : delayed)
                    std::fill (d.begin(), d.end(), 0.0f);
                std::fill (required.begin(), required.end(), 1.0f);
                std::fill (held.begin(), held.end(), 1.0f);
                heldSum = static_cast<double> (held.size());
                pos = 0;
                gain = 1.0f;
            }

            int latencySamples() const noexcept override { return lookahead; }

            void process (float* l, float* r, int n) noexcept override
            {
                const float input = std::pow (10.0f, param (0) / 20.0f);
                const float ceiling = std::pow (10.0f, param (1) / 20.0f);
                const float release = static_cast<float> (std::exp (-1.0 / (std::max (1.0, static_cast<double> (param (2))) * 0.001 * sampleRate)));
                const bool mono = r == l;
                const int size = lookahead + 1;

                for (int i = 0; i < n; ++i)
                {
                    const float inL = l[i] * input, inR = mono ? inL : r[i] * input;
                    const float level = std::max (std::abs (inL), std::abs (inR));
                    const auto p = static_cast<size_t> (pos);

                    delayed[0][p] = inL;
                    delayed[1][p] = inR;
                    required[p] = level > ceiling ? ceiling / level : 1.0f;
                    // Sale la más antigua de la ventana (hace 'lookahead' muestras)
                    const auto oldest = static_cast<size_t> ((pos + 1) % size);
                    const float outL = delayed[0][oldest], outR = delayed[1][oldest];

                    // Mínimo de lo necesario en la ventana (la muestra que sale y las siguientes)
                    float windowMin = 1.0f;
                    for (float v : required)
                        windowMin = std::min (windowMin, v);
                    heldSum += static_cast<double> (windowMin) - static_cast<double> (held[p]);
                    held[p] = windowMin;
                    const auto smoothed = static_cast<float> (heldSum / size);

                    gain = smoothed < gain ? smoothed : smoothed + release * (gain - smoothed);
                    l[i] = outL * gain;
                    if (! mono)
                        r[i] = outR * gain;

                    pos = (pos + 1) % size;
                }
            }

        private:
            double sampleRate = 48000.0;
            int lookahead = 72, pos = 0;
            std::array<std::vector<float>, 2> delayed;
            std::vector<float> required, held;
            double heldSum = 0.0;
            float gain = 1.0f;
        };

        // =====================================================================
        /** Modulador en anillo: multiplica por una senoidal. Con frecuencias graves, la voz de robot. */
        class RingModulator final : public Effect
        {
        public:
            RingModulator() : Effect (descriptorFor (EffectType::ringmod)) {}

            void prepare (double sr, int) override
            {
                sampleRate = sr;
                frequency.prepare (sr, param (0));
                reset();
            }
            void reset() noexcept override { phase = 0.0; motionPhase = 0.0f; }

            void process (float* l, float* r, int n) noexcept override
            {
                const float motion = param (1), mix = param (2);
                const double sr = sampleRate;
                for (int i = 0; i < n; ++i)
                {
                    motionPhase += 0.35f / static_cast<float> (sr);
                    if (motionPhase >= 1.0f) motionPhase -= 1.0f;
                    // Movimiento: la frecuencia sube y baja hasta una octava, despacio
                    const double f = frequency.next (param (0)) * std::pow (2.0, static_cast<double> (motion * lfoSine (motionPhase)));
                    phase += f / sr;
                    phase -= std::floor (phase);
                    const auto carrier = static_cast<float> (std::sin (2.0 * std::numbers::pi * phase));
                    const float g = 1.0f - mix + mix * carrier;
                    l[i] *= g;
                    if (r != l) r[i] *= g;
                }
            }

        private:
            double sampleRate = 44100.0, phase = 0.0;
            float motionPhase = 0.0f;
            Smoothed frequency;
        };

        // =====================================================================
        /** Lo-fi: menos bits y menos muestras por segundo (sonido de juguete, walkie-talkie o 8 bits). */
        class LoFi final : public Effect
        {
        public:
            LoFi() : Effect (descriptorFor (EffectType::lofi)) {}

            void prepare (double sr, int) override { sampleRate = sr; reset(); }
            void reset() noexcept override { holdL = holdR = 0.0f; counter = 1.0; }

            void process (float* l, float* r, int n) noexcept override
            {
                const int bits = std::clamp (static_cast<int> (std::lround (param (0))), 2, 16);
                const float levels = static_cast<float> ((1 << (bits - 1)) - 1);
                const double step = std::clamp (static_cast<double> (param (1)), 500.0, sampleRate) / sampleRate;
                const float mix = param (2);
                const bool mono = r == l;
                auto crush = [levels] (float x) { return std::round (std::clamp (x, -1.0f, 1.0f) * levels) / levels; };
                for (int i = 0; i < n; ++i)
                {
                    counter += step;
                    if (counter >= 1.0)
                    {
                        counter -= std::floor (counter);
                        holdL = crush (l[i]);
                        holdR = mono ? holdL : crush (r[i]);
                    }
                    l[i] += (holdL - l[i]) * mix;
                    if (! mono) r[i] += (holdR - r[i]) * mix;
                }
            }

        private:
            double sampleRate = 44100.0, counter = 1.0;
            float holdL = 0.0f, holdR = 0.0f;
        };

        // =====================================================================
        class Delay final : public Effect
        {
        public:
            Delay() : Effect (descriptorFor (EffectType::delay)) {}

            void prepare (double sr, int) override
            {
                sampleRate = sr;
                for (auto& d : lines) d.setMaxDelay (static_cast<int> (maxSeconds * sr));
                time.prepare (sr, param (0));
                reset();
            }

            void reset() noexcept override
            {
                for (auto& d : lines) d.reset();
                for (auto& t : tone) t.reset();
                for (auto& s : lowCutState) s.reset();
                settled = false;
            }

            void process (float* l, float* r, int n) noexcept override
            {
                const float feedback = param (1), mix = param (3), dry = param (7) >= 0.5f ? 0.0f : 1.0f;
                // Con el tempo: la figura elegida (si no cabe en la línea de retardo, la mitad las veces que haga falta)
                double wanted = static_cast<double> (param (0));
                if (const double beats = syncBeats (static_cast<int> (param (5))); beats > 0.0)
                    for (wanted = beats * 60000.0 / tempo; wanted > (maxSeconds - 0.1) * 1000.0;)
                        wanted *= 0.5;
                if (! std::exchange (settled, true))
                    time.current = static_cast<float> (wanted);
                const bool cutLows = param (6) > 20.5f;
                if (cutLows)
                    lowCut = designMatched (EqShape::highPass, sampleRate, static_cast<double> (param (6)), 0.7071, 0.0);
                const bool pingPong = param (4) >= 0.5f;
                for (auto& t : tone) t.setCutoff (sampleRate, 1000.0 * std::pow (12.0, static_cast<double> (param (2))));
                const bool mono = r == l;
                const float sr = static_cast<float> (sampleRate);

                for (int i = 0; i < n; ++i)
                {
                    const float delaySamples = time.next (static_cast<float> (wanted)) * 0.001f * sr;
                    const float inL = l[i], inR = mono ? inL : r[i];
                    const float sendL = cutLows ? lowCutState[0].process (lowCut, inL) : inL;
                    const float sendR = cutLows ? lowCutState[1].process (lowCut, inR) : inR;
                    const float wetL = lines[0].read (delaySamples);
                    const float wetR = lines[1].read (delaySamples);

                    if (pingPong)
                    {
                        lines[0].push (tone[0].lowPass (0.5f * (sendL + sendR) + wetR * feedback));
                        lines[1].push (tone[1].lowPass (wetL * feedback));
                    }
                    else
                    {
                        lines[0].push (tone[0].lowPass (sendL + wetL * feedback));
                        lines[1].push (tone[1].lowPass (sendR + wetR * feedback));
                    }

                    l[i] = inL * dry + wetL * mix;
                    if (! mono) r[i] = inR * dry + wetR * mix;
                }
            }

        private:
            static constexpr double maxSeconds = 6.2;       // una redonda con puntillo... a 40 BPM, 1/1
            BiquadCoeffs lowCut;
            BiquadState lowCutState[2];
            bool settled = false;
            double sampleRate = 44100.0;
            DelayLine lines[2];
            OnePole tone[2];
            Smoothed time;
        };

        // =====================================================================
        /** Reverb de Schroeder-Moorer (Freeverb): 8 filtros peine y 4 paso todo por canal. */
        class Reverb final : public Effect
        {
        public:
            Reverb() : Effect (descriptorFor (EffectType::reverb)) {}

            void prepare (double sr, int) override
            {
                static constexpr int combTuning[8]    = { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617 };
                static constexpr int allpassTuning[4] = { 556, 441, 341, 225 };
                const double scale = sr / 44100.0;

                for (int c = 0; c < 2; ++c)
                {
                    const int spread = c == 0 ? 0 : 23;
                    for (int k = 0; k < 8; ++k)
                        combs[c][k].buffer.assign (static_cast<std::size_t> ((combTuning[k] + spread) * scale), 0.0f);
                    for (int k = 0; k < 4; ++k)
                        allpasses[c][k].buffer.assign (static_cast<std::size_t> ((allpassTuning[k] + spread) * scale), 0.0f);
                }
                sampleRate = sr;
                before.setMaxDelay (static_cast<int> (0.26 * sr));
                reset();
            }

            void reset() noexcept override
            {
                for (auto& ch : combs) for (auto& cb : ch) { std::fill (cb.buffer.begin(), cb.buffer.end(), 0.0f); cb.pos = 0; cb.store = 0.0f; }
                for (auto& ch : allpasses) for (auto& ap : ch) { std::fill (ap.buffer.begin(), ap.buffer.end(), 0.0f); ap.pos = 0; }
                before.reset();
                lowCutState.reset();
            }

            void process (float* l, float* r, int n) noexcept override
            {
                const float roomSize = 0.7f + 0.28f * param (0);
                const float damp = 0.4f * (1.0f - param (1)) + 0.05f;
                const float width = param (2), mix = param (3);
                // Con una duración en segundos (lo que tarda en bajar 60 dB), cada peine realimenta lo justo para su largo
                const float seconds = param (5);
                std::array<std::array<float, 8>, 2> feedback;
                for (std::size_t c = 0; c < 2; ++c)
                    for (std::size_t k = 0; k < 8; ++k)
                        feedback[c][k] = seconds > 0.05f ? static_cast<float> (std::pow (10.0, -3.0 * static_cast<double> (combs[c][k].buffer.size()) / (static_cast<double> (seconds) * sampleRate))) : roomSize;
                const float delaySamples = param (4) * 0.001f * static_cast<float> (sampleRate);
                const bool cutLows = param (6) > 20.5f;
                if (cutLows)
                    lowCut = designMatched (EqShape::highPass, sampleRate, static_cast<double> (param (6)), 0.7071, 0.0);
                const float dry = param (7) >= 0.5f ? 0.0f : 1.0f - mix * 0.5f;
                const float wet1 = mix * (0.5f + 0.5f * width), wet2 = mix * (0.5f - 0.5f * width);
                const bool mono = r == l;

                for (int i = 0; i < n; ++i)
                {
                    const float inL = l[i], inR = mono ? inL : r[i];
                    float input = (inL + inR) * 0.015f;
                    if (cutLows)
                        input = lowCutState.process (lowCut, input);
                    if (delaySamples >= 1.0f)
                    {
                        const float now = input;
                        input = before.read (delaySamples);
                        before.push (now);
                    }
                    float outs[2] = { 0.0f, 0.0f };

                    for (int c = 0; c < 2; ++c)
                    {
                        for (std::size_t k = 0; k < 8; ++k)
                            outs[c] += combs[c][k].process (input, feedback[static_cast<std::size_t> (c)][k], damp);
                        for (auto& ap : allpasses[c])
                            outs[c] = ap.process (outs[c]);
                    }

                    l[i] = inL * dry + outs[0] * wet1 + outs[1] * wet2;
                    if (! mono) r[i] = inR * dry + outs[1] * wet1 + outs[0] * wet2;
                }
            }

        private:
            double sampleRate = 44100.0;
            DelayLine before;                    // retardo previo
            BiquadCoeffs lowCut;
            BiquadState lowCutState;
            struct Comb
            {
                std::vector<float> buffer;
                std::size_t pos = 0;
                float store = 0.0f;
                float process (float x, float feedback, float damp) noexcept
                {
                    const float y = buffer[pos];
                    store = y * (1.0f - damp) + store * damp;
                    buffer[pos] = x + store * feedback;
                    if (++pos >= buffer.size()) pos = 0;
                    return y;
                }
            };

            struct Allpass
            {
                std::vector<float> buffer;
                std::size_t pos = 0;
                float process (float x) noexcept
                {
                    const float b = buffer[pos];
                    buffer[pos] = x + b * 0.5f;
                    if (++pos >= buffer.size()) pos = 0;
                    return b - x;
                }
            };

            Comb combs[2][8];
            Allpass allpasses[2][4];
        };

        // =====================================================================
        // Voz
        // =====================================================================
        /** Bloques mono de una señal estéreo (la voz se trata en mono). */
        constexpr int voiceBlock = 512;

        class AutoTune final : public Effect
        {
        public:
            AutoTune() : Effect (descriptorFor (EffectType::autotune)) {}

            void prepare (double sr, int) override
            {
                corrector.setSettings (currentSettings());
                corrector.prepare (sr, voiceBlock);
            }
            void reset() noexcept override { corrector.reset(); }
            int latencySamples() const noexcept override { return corrector.latencySamples(); }

            void process (float* l, float* r, int n) noexcept override
            {
                corrector.setSettings (currentSettings());
                for (int start = 0; start < n; start += voiceBlock)
                {
                    const int count = std::min (voiceBlock, n - start);
                    for (int i = 0; i < count; ++i)
                        mono[static_cast<size_t> (i)] = l == r ? l[start + i] : 0.5f * (l[start + i] + r[start + i]);
                    corrector.process (mono.data(), mono.data(), count);
                    for (int i = 0; i < count; ++i)
                    {
                        l[start + i] = mono[static_cast<size_t> (i)];
                        if (r != l)
                            r[start + i] = mono[static_cast<size_t> (i)];
                    }
                }
            }

        private:
            PitchCorrector::Settings currentSettings() const noexcept
            {
                PitchCorrector::Settings s;
                s.key = static_cast<int> (param (0));
                s.scale = static_cast<ScaleType> (static_cast<int> (param (1)));
                s.speedMs = param (2);
                s.amount = param (3);
                s.transpose = param (4);
                s.formant = param (5);
                s.voice = static_cast<VoiceType> (static_cast<int> (param (6)));
                return s;
            }

            PitchCorrector corrector;
            std::array<float, voiceBlock> mono {};
        };

        class Harmonizer final : public Effect
        {
        public:
            Harmonizer() : Effect (descriptorFor (EffectType::harmonizer)) {}

            void prepare (double sr, int) override
            {
                corrector.setSettings (currentSettings());
                corrector.prepare (sr, voiceBlock);
            }
            void reset() noexcept override { corrector.reset(); }
            int latencySamples() const noexcept override { return corrector.latencySamples(); }

            void process (float* l, float* r, int n) noexcept override
            {
                corrector.setSettings (currentSettings());
                const float level = param (3), dry = param (4), width = param (5);
                const float harmonyLeft = 1.0f - 0.5f * width, harmonyRight = 1.0f;
                for (int start = 0; start < n; start += voiceBlock)
                {
                    const int count = std::min (voiceBlock, n - start);
                    for (int i = 0; i < count; ++i)
                        mono[static_cast<size_t> (i)] = l == r ? l[start + i] : 0.5f * (l[start + i] + r[start + i]);
                    corrector.process (mono.data(), harmony.data(), count, delayed.data());
                    for (int i = 0; i < count; ++i)
                    {
                        const float d = dry * delayed[static_cast<size_t> (i)];
                        const float h = level * harmony[static_cast<size_t> (i)];
                        if (r != l)
                        {
                            l[start + i] = d + h * harmonyLeft;
                            r[start + i] = d + h * harmonyRight;
                        }
                        else
                        {
                            l[start + i] = d + h;
                        }
                    }
                }
            }

        private:
            PitchCorrector::Settings currentSettings() const noexcept
            {
                // Intervalos: en las escalas de 7 notas, grados de la escala; en las demás, semitonos
                static constexpr int degrees[] { 2, 3, 4, 5, 7, -2, -3, -7 };
                static constexpr int majorSemitones[] { 4, 5, 7, 9, 12, -3, -5, -12 };
                static constexpr int minorSemitones[] { 3, 5, 7, 8, 12, -4, -5, -12 };
                PitchCorrector::Settings s;
                s.key = static_cast<int> (param (0));
                s.scale = static_cast<ScaleType> (static_cast<int> (param (1)));
                const auto interval = static_cast<size_t> (std::clamp (static_cast<int> (param (2)), 0, 7));
                switch (s.scale)
                {
                    case ScaleType::major:
                    case ScaleType::naturalMinor:
                    case ScaleType::harmonicMinor:   s.harmonySteps = degrees[interval]; break;
                    case ScaleType::minorPentatonic:
                    case ScaleType::blues:           s.harmonySemitones = minorSemitones[interval]; break;
                    case ScaleType::chromatic:
                    case ScaleType::majorPentatonic: s.harmonySemitones = majorSemitones[interval]; break;
                }
                s.speedMs = 15.0;   // la segunda voz, afinada y estable
                s.amount = 1.0;
                s.voice = static_cast<VoiceType> (static_cast<int> (param (6)));
                return s;
            }

            PitchCorrector corrector;
            std::array<float, voiceBlock> mono {}, harmony {}, delayed {};
        };

        /**
            De-esser: rebaja solo los agudos (por encima de la frecuencia) cuando las eses pasan
            del umbral. Graves + agudos reconstruyen la señal exacta cuando no actúa.
        */
        class DeEsser final : public Effect
        {
        public:
            DeEsser() : Effect (descriptorFor (EffectType::deesser)) {}

            void prepare (double sr, int) override { sampleRate = sr; lastFrequency = -1.0f; reset(); }
            void reset() noexcept override
            {
                for (auto* f : { &highL, &highR, &detect, &detect2 })
                    f->reset();
                envelope = 0.0f;
                gain = 1.0f;
            }

            void process (float* l, float* r, int n) noexcept override
            {
                const float frequency = param (0);
                if (frequency != lastFrequency)
                {
                    for (auto* f : { &highL, &highR })
                        f->set (Biquad::Kind::highPass, sampleRate, frequency, 0.7071);
                    // Detector de 4º orden: solo las sibilantes, no los graves fuertes
                    detect.set (Biquad::Kind::highPass, sampleRate, frequency, 0.5412);
                    detect2.set (Biquad::Kind::highPass, sampleRate, frequency, 1.3066);
                    lastFrequency = frequency;
                }
                const float threshold = dbToGain (param (1));
                const float maxReduction = param (2);
                const bool listen = param (3) >= 0.5f;
                const auto sr = static_cast<float> (sampleRate);
                const float attack = std::exp (-1.0f / (0.0008f * sr));
                const float release = std::exp (-1.0f / (0.06f * sr));
                const float smoothing = std::exp (-1.0f / (0.002f * sr));

                for (int i = 0; i < n; ++i)
                {
                    const float inL = l[i];
                    const float inR = r[i];
                    const float side = detect2.process (detect.process (l == r ? inL : 0.5f * (inL + inR)));
                    const float level = std::abs (side);
                    envelope = level > envelope ? level + attack * (envelope - level) : level + release * (envelope - level);
                    float targetDb = 0.0f;
                    if (envelope > threshold)
                        targetDb = -std::min (maxReduction, 0.75f * gainToDb (envelope / threshold));   // 4:1
                    gain = dbToGain (targetDb) + smoothing * (gain - dbToGain (targetDb));

                    const float hl = highL.process (inL);
                    l[i] = listen ? hl * gain : (inL - hl) + hl * gain;
                    if (r != l)
                    {
                        const float hr = highR.process (inR);
                        r[i] = listen ? hr * gain : (inR - hr) + hr * gain;
                    }
                }
            }

            /** Reducción actual (dB, para las pruebas). */
            float reductionDb() const noexcept { return gainToDb (gain); }

        private:
            double sampleRate = 48000.0;
            float lastFrequency = -1.0f;
            Biquad highL, highR, detect, detect2;
            float envelope = 0.0f, gain = 1.0f;
        };

        /** Doblador: dos copias con un poco de retardo y desafinación variables, una a cada lado. */
        class Doubler final : public Effect
        {
        public:
            Doubler() : Effect (descriptorFor (EffectType::doubler)) {}

            void prepare (double sr, int) override
            {
                sampleRate = sr;
                for (auto* d : { &voiceA, &voiceB })
                    d->setMaxDelay (static_cast<int> (sr * 0.07));
                reset();
            }
            void reset() noexcept override
            {
                voiceA.reset();
                voiceB.reset();
                phaseA = 0.0f;
                phaseB = 0.37f;
            }

            void process (float* l, float* r, int n) noexcept override
            {
                const auto sr = static_cast<float> (sampleRate);
                const float spread = param (0) * 0.001f * sr;
                const float variation = param (1);
                const float mix = param (2);
                const float width = param (3);
                // Las copias van más bajas que la voz para no tapar el centro
                const float copyGain = 0.7f * mix;
                const float depth = variation * 0.0015f * sr;   // hasta ±1,5 ms: desafinación de unos cents
                const float rateA = 0.13f / sr, rateB = 0.21f / sr;

                for (int i = 0; i < n; ++i)
                {
                    const float in = l == r ? l[i] : 0.5f * (l[i] + r[i]);
                    voiceA.push (in);
                    voiceB.push (in);
                    phaseA += rateA; phaseA -= std::floor (phaseA);
                    phaseB += rateB; phaseB -= std::floor (phaseB);
                    const float a = voiceA.read (spread + depth * (0.5f + 0.5f * lfoSine (phaseA)));
                    const float b = voiceB.read (spread * 1.37f + depth * (0.5f + 0.5f * lfoSine (phaseB)));
                    const float side = 0.5f * (a - b) * width;
                    const float centre = 0.5f * (a + b);
                    if (r != l)
                    {
                        l[i] += copyGain * (centre + side);
                        r[i] += copyGain * (centre - side);
                    }
                    else
                    {
                        l[i] += copyGain * centre;
                    }
                }
            }

        private:
            double sampleRate = 48000.0;
            DelayLine voiceA, voiceB;
            float phaseA = 0.0f, phaseB = 0.37f;
        };
    }

    // =========================================================================
    Oversampler2x::Oversampler2x()
        : coeffs (static_cast<std::size_t> (taps))
    {
        // Paso bajo de media banda (corte en fs/4 de la frecuencia sobremuestreada) con ventana de Blackman.
        const int mid = taps / 2;
        double sum = 0.0;
        for (int i = 0; i < taps; ++i)
        {
            const int k = i - mid;
            const double sinc = k == 0 ? 0.5 : std::sin (std::numbers::pi * k * 0.5) / (std::numbers::pi * k);
            const double w = 0.42 - 0.5 * std::cos (2.0 * std::numbers::pi * i / (taps - 1))
                           + 0.08 * std::cos (4.0 * std::numbers::pi * i / (taps - 1));
            coeffs[static_cast<std::size_t> (i)] = static_cast<float> (sinc * w);
            sum += sinc * w;
        }
        for (auto& c : coeffs)
            c = static_cast<float> (c / sum);
    }

    void Oversampler2x::reset() noexcept
    {
        std::fill (std::begin (upHistory), std::end (upHistory), 0.0f);
        std::fill (std::begin (downHistory), std::end (downHistory), 0.0f);
        upPos = downPos = 0;
    }

    void Oversampler2x::up (float x, float* out2) noexcept
    {
        for (int s = 0; s < 2; ++s)
        {
            upHistory[upPos] = s == 0 ? 2.0f * x : 0.0f;   // relleno con ceros y compensación de ganancia
            float acc = 0.0f;
            for (int i = 0; i < taps; ++i)
                acc += coeffs[static_cast<std::size_t> (i)] * upHistory[(upPos - i + taps) % taps];
            out2[s] = acc;
            upPos = (upPos + 1) % taps;
        }
    }

    float Oversampler2x::down (const float* in2) noexcept
    {
        float acc = 0.0f;
        for (int s = 0; s < 2; ++s)
        {
            downHistory[downPos] = in2[s];
            // Con la primera de las dos el retardo total es entero; con la segunda serían 14,5 muestras, y media no se puede compensar
            if (s == 0)
                for (int i = 0; i < taps; ++i)
                    acc += coeffs[static_cast<std::size_t> (i)] * downHistory[(downPos - i + taps) % taps];
            downPos = (downPos + 1) % taps;
        }
        return acc;
    }

    // =========================================================================
    namespace
    {
        struct Figure { const char* name; double beats; };
        constexpr std::array<Figure, 15> figures { {
            { "Libre", 0.0 }, { "4/1", 16.0 }, { "2/1", 8.0 }, { "1/1", 4.0 }, { "1/2.", 3.0 }, { "1/2", 2.0 }, { "1/4.", 1.5 }, { "1/4", 1.0 }, { "1/4T", 2.0 / 3.0 },
            { "1/8.", 0.75 }, { "1/8", 0.5 }, { "1/8T", 1.0 / 3.0 }, { "1/16.", 0.375 }, { "1/16", 0.25 }, { "1/16T", 1.0 / 6.0 } } };
    }

    double syncBeats (int choice) noexcept
    {
        return figures[static_cast<std::size_t> (std::clamp (choice, 0, static_cast<int> (figures.size()) - 1))].beats;
    }

    std::vector<const char*> syncNames()
    {
        std::vector<const char*> names;
        for (const auto& f : figures)
            names.push_back (f.name);
        return names;
    }

    const std::vector<EffectDescriptor>& effectCatalog() { return buildCatalog(); }

    const EffectDescriptor* findEffect (std::string_view id)
    {
        for (const auto& d : effectCatalog())
            if (id == d.id)
                return &d;
        return nullptr;
    }

    const EffectDescriptor& descriptorFor (EffectType type)
    {
        for (const auto& d : effectCatalog())
            if (d.type == type)
                return d;
        return effectCatalog().front();
    }

    Effect::Effect (const EffectDescriptor& d)
        : desc (d), values (d.params.size())
    {
        for (std::size_t i = 0; i < d.params.size(); ++i)
            values[i].store (d.params[i].defaultValue);
    }

    void Effect::setParam (int index, float value) noexcept
    {
        if (index < 0 || index >= numParams())
            return;
        const auto& p = desc.params[static_cast<std::size_t> (index)];
        if (! std::isfinite (value))
            return;
        value = std::clamp (value, p.min, p.max);
        if (p.toggle)
            value = value >= 0.5f ? 1.0f : 0.0f;
        if (! p.choices.empty())
            value = std::round (value);
        values[static_cast<std::size_t> (index)].store (value, std::memory_order_relaxed);
    }

    float Effect::getParam (int index) const noexcept
    {
        return index >= 0 && index < numParams() ? param (index) : 0.0f;
    }

    int Effect::paramIndex (std::string_view id) const noexcept
    {
        for (int i = 0; i < numParams(); ++i)
            if (id == desc.params[static_cast<std::size_t> (i)].id)
                return i;
        return -1;
    }

    std::unique_ptr<Effect> createEffect (EffectType type)
    {
        switch (type)
        {
            case EffectType::gate:       return std::make_unique<Gate>();
            case EffectType::compressor: return std::make_unique<Compressor>();
            case EffectType::multiband:  return std::make_unique<MultibandCompressor>();
            case EffectType::dynamicEq:  return std::make_unique<DynamicEq>();
            case EffectType::midSideEq:  return std::make_unique<MidSideEq>();
            case EffectType::overdrive:  return std::make_unique<Overdrive>();
            case EffectType::distortion: return std::make_unique<Distortion>();
            case EffectType::fuzz:       return std::make_unique<Fuzz>();
            case EffectType::amp:        return std::make_unique<Amp>();
            case EffectType::eq:         return std::make_unique<Equalizer>();
            case EffectType::wah:        return std::make_unique<Wah>();
            case EffectType::chorus:     return std::make_unique<Chorus>();
            case EffectType::flanger:    return std::make_unique<Flanger>();
            case EffectType::phaser:     return std::make_unique<Phaser>();
            case EffectType::tremolo:    return std::make_unique<Tremolo>();
            case EffectType::delay:      return std::make_unique<Delay>();
            case EffectType::reverb:     return std::make_unique<Reverb>();
            case EffectType::autotune:   return std::make_unique<AutoTune>();
            case EffectType::harmonizer: return std::make_unique<Harmonizer>();
            case EffectType::deesser:    return std::make_unique<DeEsser>();
            case EffectType::doubler:    return std::make_unique<Doubler>();
            case EffectType::ringmod:    return std::make_unique<RingModulator>();
            case EffectType::lofi:       return std::make_unique<LoFi>();
            case EffectType::limiter:    return std::make_unique<Limiter>();
            case EffectType::parametricEq: return std::make_unique<ParametricEq>();
            case EffectType::sidechain:  return std::make_unique<SidechainCompressor>();
            case EffectType::treble:     return std::make_unique<TrebleFilter>();
            case EffectType::utility:    return std::make_unique<Utility>();
            case EffectType::saturation: return std::make_unique<Saturation>();
            case EffectType::convolution:
            case EffectType::cabinet:    return std::make_unique<ImpulseEffect> (type);
            case EffectType::clipper:    return std::make_unique<Clipper>();
        }
        return nullptr;
    }

    std::unique_ptr<Effect> createEffect (std::string_view id)
    {
        if (const auto* d = findEffect (id))
            return createEffect (d->type);
        return nullptr;
    }
}
