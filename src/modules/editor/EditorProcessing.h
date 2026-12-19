#pragma once

#include "dsp/AudioEdit.h"
#include "fx/EffectChain.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <functional>

namespace amt::modules::editorfx
{
    /** Ajustes del panel «Procesar» del editor (lo que se oye en la escucha previa y lo que se aplica). */
    struct Settings
    {
        double gainDb = 0.0;      // -24..+24
        double pan = 0.0;         // -1 (izquierda) .. +1 (derecha); solo en estéreo
        double tempo = 1.0;       // 0,5..2: más rápido o más lento sin cambiar el tono
        double semitones = 0.0;   // -12..+12 (con decimales para los cents), sin cambiar el tempo
        double speed = 1.0;       // 0,5..2: como una cinta, cambia tempo y tono a la vez

        static constexpr double minTempo = 0.5, maxTempo = 2.0, maxSemitones = 12.0, minSpeed = 0.5, maxSpeed = 2.0, maxGainDb = 24.0;

        bool timePitchIsNeutral() const noexcept;
        bool levelIsNeutral() const noexcept;
        bool isNeutral() const noexcept { return timePitchIsNeutral() && levelIsNeutral(); }
        /** Ajustes dentro de los límites (los NaN pasan a neutros). */
        Settings clamped() const noexcept;
    };

    using KeepGoing = std::function<bool (double)>;

    /**
        Cambia el número de muestras con un sinc con ventana de Kaiser (48 pasos por lado; al reducir,
        filtro antiplegado). Plano hasta el 90 % de la mitad de la frecuencia de muestreo.
        'ratio' muestras de entrada por cada muestra de salida (2 = la mitad de largo).
        Sin retardo: la salida k corresponde a la entrada k·ratio.
    */
    dsp::edit::Channels resample (const dsp::edit::Channels& in, double ratio);

    /**
        Tempo, tono y velocidad de un tramo. Solo velocidad: remuestreo (exacto, como una cinta).
        Con tempo o tono: Signalsmith Stretch (el mismo que suena en la escucha previa).
        Devuelve un error (vacío si todo va bien). 'out' tiene los mismos canales que 'in'.
    */
    juce::String timePitch (const dsp::edit::Channels& in, double sampleRate, const Settings& s,
                            dsp::edit::Channels& out, const KeepGoing& keepGoing = {});

    /** ¿Hay algún pedal activo (no anulado)? Hilo de interfaz. */
    bool chainIsActive (const fx::EffectChain& chain);

    /**
        Pasa el audio por la cadena (que nadie más puede usar mientras: ver AudioEngine::EditorChainLease).
        Compensa el retardo de los pedales. Con 'withTail', añade al final la cola (reverb, eco) hasta que
        se apaga (-90 dB durante 0,25 s, 30 s como mucho). Un archivo mono se procesa como estéreo y se
        vuelve a mezclar a mono.
    */
    juce::String applyChain (fx::EffectChain& chain, dsp::edit::Channels& audio, double sampleRate, bool withTail,
                             const KeepGoing& keepGoing = {});

    /** Ganancia (dB) y panorama (balance: baja el lado contrario; solo en estéreo). */
    void applyGainPan (dsp::edit::Channels& audio, double gainDb, double pan);

    /** Nombre del paso de deshacer («Procesar: tempo 110 %, Reverb…»). */
    juce::String describe (const Settings& s, const fx::EffectChain* chain);
}
