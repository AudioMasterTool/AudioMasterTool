#include "dsp/SubSynth.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

namespace amt::dsp
{
    namespace
    {
        constexpr int controlBlock = 16;             // cada cuántas muestras se recalculan tono y filtro
        constexpr float pi = std::numbers::pi_v<float>;

        std::vector<const char*> waveNames() { return { "Sierra", "Cuadrada", "Triángulo", "Seno" }; }

        float polyBlep (double phase, double increment) noexcept
        {
            if (phase < increment)
            {
                const double t = phase / increment;
                return static_cast<float> (t + t - t * t - 1.0);
            }
            if (phase > 1.0 - increment)
            {
                const double t = (phase - 1.0) / increment;
                return static_cast<float> (t * t + t + t + 1.0);
            }
            return 0.0f;
        }

        float coefficient (double sampleRate, float ms) noexcept
        {
            return static_cast<float> (std::exp (-1.0 / (std::max (0.02, static_cast<double> (ms)) * 0.001 * sampleRate)));
        }
    }

    const std::vector<fx::ParamInfo>& SubSynth::parameters()
    {
        static const std::vector<fx::ParamInfo> list {
            { "osc1Wave",  "Onda 1", 0.0f, 3.0f, 0.0f, "", false, waveNames() },
            { "osc1Level", "Nivel 1", 0.0f, 1.0f, 0.8f, "%" },
            { "osc1Pitch", "Tono 1", -36.0f, 36.0f, 0.0f, "st" },
            { "osc1Fine",  "Afinación 1", -100.0f, 100.0f, 0.0f, "cent" },
            { "osc2Wave",  "Onda 2", 0.0f, 3.0f, 0.0f, "", false, waveNames() },
            { "osc2Level", "Nivel 2", 0.0f, 1.0f, 0.0f, "%" },
            { "osc2Pitch", "Tono 2", -36.0f, 36.0f, 0.0f, "st" },
            { "osc2Fine",  "Afinación 2", -100.0f, 100.0f, 7.0f, "cent" },
            { "osc3Wave",  "Onda 3", 0.0f, 3.0f, 1.0f, "", false, waveNames() },
            { "osc3Level", "Nivel 3", 0.0f, 1.0f, 0.0f, "%" },
            { "osc3Pitch", "Tono 3", -36.0f, 36.0f, -12.0f, "st" },
            { "osc3Fine",  "Afinación 3", -100.0f, 100.0f, -5.0f, "cent" },
            { "pulseWidth", "Ancho de pulso", 0.05f, 0.95f, 0.5f, "%" },
            { "unison",    "Unísono", 1.0f, 7.0f, 1.0f, "" },
            { "detune",    "Desafinar", 0.0f, 100.0f, 18.0f, "cent" },
            { "spread",    "Anchura", 0.0f, 1.0f, 0.6f, "%" },
            { "sub",       "Sub", 0.0f, 1.0f, 0.0f, "%" },
            { "noise",     "Ruido", 0.0f, 1.0f, 0.0f, "%" },
            { "drive",     "Saturar", 0.0f, 36.0f, 0.0f, "dB" },
            { "filterType", "Filtro", 0.0f, 3.0f, 1.0f, "", false, { "Paso bajos 12", "Paso bajos 24", "Paso banda", "Paso altos" } },
            { "cutoff",    "Corte", 20.0f, 20000.0f, 8000.0f, "Hz" },
            { "resonance", "Resonancia", 0.0f, 1.0f, 0.1f, "%" },
            { "keyTrack",  "Seguir teclado", 0.0f, 1.0f, 0.3f, "%" },
            { "filterEnv", "Env. al filtro", -8.0f, 8.0f, 0.0f, "oct" },
            { "filterVelocity", "Fuerza al filtro", 0.0f, 1.0f, 0.2f, "%" },
            { "filterAttack",  "Ataque filtro", 0.1f, 10000.0f, 2.0f, "ms" },
            { "filterDecay",   "Caída filtro", 1.0f, 10000.0f, 300.0f, "ms" },
            { "filterSustain", "Sostén filtro", 0.0f, 1.0f, 0.3f, "%" },
            { "filterRelease", "Suelta filtro", 1.0f, 10000.0f, 200.0f, "ms" },
            { "attack",    "Ataque", 0.1f, 10000.0f, 3.0f, "ms" },
            { "decay",     "Caída", 1.0f, 10000.0f, 400.0f, "ms" },
            { "sustain",   "Sostén", 0.0f, 1.0f, 0.8f, "%" },
            { "release",   "Suelta", 1.0f, 10000.0f, 120.0f, "ms" },
            { "velocity",  "Fuerza", 0.0f, 1.0f, 0.7f, "%" },
            { "pitchEnv",  "Env. al tono", -48.0f, 48.0f, 0.0f, "st" },
            { "pitchDecay", "Caída del tono", 1.0f, 2000.0f, 40.0f, "ms" },
            { "lfoWave",   "Onda LFO", 0.0f, 4.0f, 0.0f, "", false, { "Seno", "Triángulo", "Sierra", "Cuadrada", "Al azar" } },
            { "lfoSync",   "LFO al tempo", 0.0f, 14.0f, 0.0f, "", false, fx::syncNames() },
            { "lfoRate",   "Velocidad LFO", 0.02f, 30.0f, 5.0f, "Hz" },
            { "lfoPitch",  "LFO al tono", 0.0f, 12.0f, 0.0f, "st" },
            { "lfoFilter", "LFO al filtro", 0.0f, 5.0f, 0.0f, "oct" },
            { "lfoVolume", "LFO al volumen", 0.0f, 1.0f, 0.0f, "%" },
            { "mode",      "Voces", 0.0f, 2.0f, 0.0f, "", false, { "Polifónico", "Una nota", "Una nota, ligada" } },
            { "glide",     "Portamento", 0.0f, 2000.0f, 0.0f, "ms" },
            { "level",     "Nivel", -36.0f, 12.0f, -6.0f, "dB" }
        };
        return list;
    }

    int SubSynth::parameterIndex (std::string_view id) noexcept
    {
        const auto& list = parameters();
        for (std::size_t i = 0; i < list.size(); ++i)
            if (id == list[i].id)
                return static_cast<int> (i);
        return -1;
    }

    const std::vector<SubSynth::Preset>& SubSynth::presets()
    {
        static const std::vector<Preset> list {
            { "Inicial", "Básico", {} },
            { "808 largo", "Bajos", { { osc1Wave, 3 }, { osc1Level, 1.0f }, { drive, 8 }, { cutoff, 2500 }, { filterType, 0 }, { resonance, 0 }, { pitchEnv, 24 }, { pitchDecay, 18 },
                                      { attack, 0.5f }, { decay, 2600 }, { sustain, 0 }, { release, 180 }, { mode, 2 }, { glide, 60 }, { level, -3 } } },
            { "Sub limpio", "Bajos", { { osc1Wave, 3 }, { osc1Level, 1.0f }, { cutoff, 400 }, { resonance, 0 }, { sustain, 1 }, { release, 60 }, { mode, 1 }, { level, -4 } } },
            { "Bajo ácido", "Bajos", { { osc1Wave, 0 }, { cutoff, 260 }, { resonance, 0.75f }, { filterEnv, 3.5f }, { filterDecay, 220 }, { filterSustain, 0 }, { filterVelocity, 0.6f }, { drive, 10 },
                                       { decay, 500 }, { sustain, 0.5f }, { release, 40 }, { mode, 2 }, { glide, 50 }, { level, -8 } } },
            { "Bajo Reese", "Bajos", { { osc1Wave, 0 }, { osc1Pitch, -12 }, { osc1Level, 0.7f }, { osc2Level, 0.7f }, { osc2Pitch, -12 }, { osc2Fine, 18 }, { sub, 0.4f }, { cutoff, 700 }, { resonance, 0.2f },
                                       { lfoFilter, 0.5f }, { lfoRate, 0.25f }, { drive, 8 }, { sustain, 1 }, { mode, 1 }, { level, -9 } } },
            { "Bajo redondo", "Bajos", { { osc1Wave, 1 }, { osc1Level, 0.6f }, { sub, 0.5f }, { cutoff, 450 }, { filterEnv, 2 }, { filterDecay, 160 }, { filterSustain, 0.1f }, { decay, 700 }, { sustain, 0.6f }, { release, 70 }, { level, -5 } } },
            { "Supersaw", "Leads", { { osc1Level, 0.8f }, { osc2Level, 0.5f }, { osc2Pitch, 12 }, { unison, 7 }, { detune, 28 }, { spread, 1 }, { cutoff, 9000 }, { sustain, 0.9f }, { release, 250 }, { level, -9 } } },
            { "Lead con portamento", "Leads", { { osc1Wave, 0 }, { osc1Level, 0.7f }, { osc2Wave, 1 }, { osc2Level, 0.5f }, { osc2Fine, 9 }, { cutoff, 3500 }, { filterEnv, 1 }, { resonance, 0.25f }, { sustain, 0.9f }, { release, 120 },
                                                 { mode, 2 }, { glide, 90 }, { lfoRate, 5.5f }, { lfoPitch, 0.12f }, { level, -8 } } },
            { "Lead cuadrado", "Leads", { { osc1Wave, 1 }, { pulseWidth, 0.35f }, { cutoff, 6000 }, { sustain, 0.8f }, { release, 80 }, { level, -9 } } },
            { "Pluck", "Teclas", { { osc1Level, 0.7f }, { osc2Wave, 1 }, { osc2Level, 0.4f }, { osc2Pitch, 12 }, { cutoff, 500 }, { filterEnv, 4 }, { filterDecay, 180 }, { filterSustain, 0 }, { filterVelocity, 0.5f },
                                   { decay, 350 }, { sustain, 0 }, { release, 200 }, { unison, 3 }, { detune, 12 }, { level, -6 } } },
            { "Acordes stab", "Teclas", { { osc1Level, 0.7f }, { osc2Level, 0.6f }, { osc3Level, 0.4f }, { unison, 5 }, { detune, 20 }, { cutoff, 1800 }, { filterEnv, 2.5f }, { filterDecay, 250 }, { filterSustain, 0.1f },
                                          { decay, 400 }, { sustain, 0.2f }, { release, 150 }, { level, -9 } } },
            { "Órgano house", "Teclas", { { osc1Wave, 3 }, { osc1Level, 0.8f }, { osc2Wave, 3 }, { osc2Level, 0.5f }, { osc2Pitch, 19 }, { osc2Fine, 0 }, { osc3Wave, 3 }, { osc3Level, 0.4f }, { osc3Pitch, 24 }, { osc3Fine, 0 }, { drive, 5 },
                                          { decay, 300 }, { sustain, 0.5f }, { release, 60 }, { level, -8 } } },
            { "Pad cálido", "Pads", { { osc1Level, 0.6f }, { osc2Level, 0.6f }, { osc2Fine, 9 }, { osc3Wave, 2 }, { osc3Level, 0.4f }, { unison, 5 }, { detune, 16 }, { spread, 1 }, { cutoff, 1300 }, { resonance, 0.1f }, { lfoFilter, 0.4f },
                                      { lfoRate, 0.12f }, { attack, 900 }, { decay, 2000 }, { sustain, 0.8f }, { release, 1800 }, { filterVelocity, 0 }, { level, -10 } } },
            { "Pad con aire", "Pads", { { osc1Wave, 2 }, { osc1Level, 0.6f }, { osc2Wave, 0 }, { osc2Level, 0.25f }, { osc2Pitch, 12 }, { noise, 0.08f }, { unison, 7 }, { detune, 25 }, { spread, 1 }, { cutoff, 5000 }, { attack, 1400 },
                                        { sustain, 0.9f }, { release, 2500 }, { level, -10 } } },
            { "Pad rítmico", "Pads", { { osc1Level, 0.7f }, { osc2Level, 0.6f }, { unison, 5 }, { cutoff, 3000 }, { lfoSync, 10 }, { lfoWave, 3 }, { lfoVolume, 0.9f }, { attack, 60 }, { sustain, 1 }, { release, 400 }, { level, -10 } } },
            { "Subida de ruido", "Efectos", { { osc1Level, 0 }, { noise, 0.8f }, { filterType, 2 }, { cutoff, 250 }, { resonance, 0.45f }, { filterEnv, 6 }, { filterAttack, 8000 }, { filterSustain, 1 }, { keyTrack, 0 }, { attack, 6000 },
                                              { sustain, 1 }, { release, 300 }, { level, -8 } } },
            { "Bajada", "Efectos", { { osc1Level, 0.4f }, { noise, 0.5f }, { pitchEnv, 36 }, { pitchDecay, 1500 }, { cutoff, 600 }, { filterEnv, 5 }, { filterDecay, 2500 }, { filterSustain, 0 }, { decay, 3000 }, { sustain, 0 }, { release, 1500 }, { level, -8 } } },
            { "Sirena", "Efectos", { { osc1Wave, 1 }, { lfoWave, 1 }, { lfoPitch, 7 }, { lfoRate, 0.6f }, { cutoff, 4000 }, { sustain, 1 }, { mode, 1 }, { level, -10 } } }
        };
        return list;
    }

    // =====================================================================================
    SubSynth::SubSynth()
    {
        loadPreset (0);
    }

    void SubSynth::setParam (int index, float value) noexcept
    {
        if (index < 0 || index >= numParameters || ! std::isfinite (value))
            return;
        const auto& info = parameters()[static_cast<std::size_t> (index)];
        value = std::clamp (value, info.min, info.max);
        if (! info.choices.empty() || index == unison)
            value = std::round (value);
        values[static_cast<std::size_t> (index)].store (value, std::memory_order_relaxed);
    }

    float SubSynth::getParam (int index) const noexcept
    {
        return index >= 0 && index < numParameters ? p (static_cast<Param> (index)) : 0.0f;
    }

    void SubSynth::loadPreset (int index) noexcept
    {
        const auto& list = parameters();
        for (std::size_t i = 0; i < list.size(); ++i)
            values[i].store (list[i].defaultValue, std::memory_order_relaxed);
        if (index >= 0 && index < static_cast<int> (presets().size()))
            for (const auto& [param, value] : presets()[static_cast<std::size_t> (index)].values)
                setParam (param, value);
    }

    void SubSynth::prepare (double sr) noexcept
    {
        sampleRate = sr > 0.0 ? sr : 48000.0;
        allSoundOff();
        levelNow = -1.0f;
        counter = 0;
    }

    float SubSynth::noiseSample() noexcept
    {
        random ^= random << 13;
        random ^= random >> 17;
        random ^= random << 5;
        return static_cast<float> (static_cast<std::int32_t> (random)) / 2147483648.0f;
    }

    float SubSynth::step (Envelope& e, const EnvelopeRates& r) noexcept
    {
        switch (e.stage)
        {
            case Envelope::Stage::idle: return 0.0f;
            case Envelope::Stage::attack:
                e.value += r.attack;
                if (e.value >= 1.0f)
                {
                    e.value = 1.0f;
                    e.stage = Envelope::Stage::decay;
                }
                break;
            case Envelope::Stage::decay:
                e.value = r.sustain + r.decay * (e.value - r.sustain);
                break;
            case Envelope::Stage::release:
                e.value *= r.release;
                if (e.value < 1.0e-4f)
                {
                    e.value = 0.0f;
                    e.stage = Envelope::Stage::idle;
                }
                break;
        }
        return e.value;
    }

    // --- Notas ---------------------------------------------------------------------------
    SubSynth::Voice& SubSynth::allocate (int note) noexcept
    {
        for (auto& v : voices)
            if (v.note == note && v.fading == 0)
                return v;
        for (auto& v : voices)
            if (v.note < 0)
                return v;
        // Se quita la más floja de las soltadas y, si no hay, la más antigua
        Voice* best = nullptr;
        for (auto& v : voices)
            if (! v.held && ! v.sustained && (best == nullptr || v.amp.value < best->amp.value))
                best = &v;
        if (best == nullptr)
            for (auto& v : voices)
                if (best == nullptr || v.startedAt < best->startedAt)
                    best = &v;
        return *best;
    }

    void SubSynth::trigger (Voice& v, int note, float vel, bool legato) noexcept
    {
        bool sounding = v.note >= 0 && v.amp.stage != Envelope::Stage::idle;
        if (sounding && ! legato)
            // La nueva arranca de cero, siempre igual (los graves pegan igual en cada golpe y un tramo suelto suena como en
            // la canción); la de antes se apaga en tres milésimas en otro sitio para que no chasquee
            for (auto& free : voices)
                if (free.note < 0)
                {
                    free = v;
                    free.fading = std::max (1, static_cast<int> (0.003 * sampleRate));
                    releaseVoice (free);
                    const float pitchNow = v.pitch;
                    v = Voice {};
                    lastPitch = pitchNow;           // el portamento sale de donde iba
                    sounding = false;
                    break;
                }
        v.note = note;
        v.held = true;
        v.sustained = false;
        v.target = static_cast<float> (note);
        const bool slides = p (glide) > 0.0f && lastPitch >= 0.0f;
        if (! slides)
            v.pitch = v.target;
        else if (! sounding)
            v.pitch = lastPitch;
        lastPitch = v.target;
        if (legato && sounding)
            return;                     // ligada: solo cambia el tono
        v.velocity = vel;
        v.startedAt = ++counter;
        v.amp.start();
        v.filter.start();
        v.pitchEnvelope = 1.0f;
        if (! sounding)
        {
            // Los osciladores no arrancan juntos (sonaría un golpe), salvo sin unísono: ahí, siempre igual
            for (std::size_t o = 0; o < 3; ++o)
                for (std::size_t u = 0; u < maxUnison; ++u)
                {
                    v.phase[o][u] = u == 0 ? 0.0 : std::fmod (0.61803398875 * static_cast<double> (u * 3 + o + 1), 1.0);
                    v.triangle[o][u] = 0.0f;
                }
            v.subPhase = 0.0;
            v.svf = {};
            v.cutoffNow = 0.0f;
            v.amp.value = v.filter.value = 0.0f;
        }
    }

    void SubSynth::releaseVoice (Voice& v) noexcept
    {
        v.held = v.sustained = false;
        v.amp.stop();
        v.filter.stop();
    }

    void SubSynth::noteOn (int note, float vel) noexcept
    {
        if (note < 0 || note > 127)
            return;
        if (vel <= 0.0f)
        {
            noteOff (note);
            return;
        }
        pressedVelocity[static_cast<std::size_t> (note)] = vel;
        const auto end = std::remove (pressed.begin(), pressed.begin() + numPressed, note);
        numPressed = static_cast<int> (end - pressed.begin());
        const bool another = numPressed > 0;
        pressed[static_cast<std::size_t> (numPressed++)] = note;

        const int voicing = static_cast<int> (p (mode));
        if (voicing == 0)
        {
            trigger (allocate (note), note, vel, false);
            return;
        }
        for (std::size_t i = 1; i < voices.size(); ++i)
            if (voices[i].note >= 0)
                releaseVoice (voices[i]);
        trigger (voices[0], note, vel, voicing == 2 && another);
    }

    void SubSynth::noteOff (int note) noexcept
    {
        const auto end = std::remove (pressed.begin(), pressed.begin() + numPressed, note);
        numPressed = static_cast<int> (end - pressed.begin());
        for (auto& v : voices)
        {
            if (v.note != note || ! v.held)
                continue;
            if (static_cast<int> (p (mode)) != 0 && &v == voices.data() && numPressed > 0)
            {
                const int back = pressed[static_cast<std::size_t> (numPressed - 1)];        // vuelve a la que seguía pulsada
                trigger (v, back, pressedVelocity[static_cast<std::size_t> (back)], static_cast<int> (p (mode)) == 2);
            }
            else if (pedal)
            {
                v.held = false;
                v.sustained = true;
            }
            else
                releaseVoice (v);
        }
    }

    void SubSynth::setSustain (bool on) noexcept
    {
        pedal = on;
        if (! on)
            for (auto& v : voices)
                if (v.sustained)
                    releaseVoice (v);
    }

    void SubSynth::setNoteBend (int note, float semitones) noexcept
    {
        if (note >= 0 && note < 128)
            noteBends[static_cast<std::size_t> (note)] = semitones;
    }

    void SubSynth::allNotesOff() noexcept
    {
        numPressed = 0;
        for (auto& v : voices)
            if (v.note >= 0)
                releaseVoice (v);
    }

    void SubSynth::allSoundOff() noexcept
    {
        numPressed = 0;
        pedal = false;
        for (auto& v : voices)
            v = Voice {};
        noteBends.fill (0.0f);
        lastPitch = -1.0f;
        lfoPhase = 0.0;
        random = 0x1234567u;            // el ruido y el LFO empiezan siempre igual: dos exportaciones dan lo mismo
        wheel = modulation = 0.0f;
        expression = expressionNow = 1.0f;
    }

    void SubSynth::advance (double seconds) noexcept
    {
        const double beats = fx::syncBeats (static_cast<int> (p (lfoSync)));
        // Se guarda para el siguiente render(): antes llega el «todo apagado» con el que empieza una exportación
        pendingPhase = seconds * (beats > 0.0 ? tempo / 60.0 / beats : static_cast<double> (p (lfoRate)));
    }

    int SubSynth::activeVoices() const noexcept
    {
        return static_cast<int> (std::count_if (voices.begin(), voices.end(), [] (const Voice& v) { return v.note >= 0; }));
    }

    // --- Sonido --------------------------------------------------------------------------
    void SubSynth::renderVoice (Voice& v, float* left, float* right, int n, float lfo) noexcept
    {
        const auto sr = static_cast<float> (sampleRate);
        // Tono: portamento, envolvente, LFO, ruedas e inflexión de la nota
        if (const float ms = p (glide); ms > 0.0f)
            v.pitch = v.target + (v.pitch - v.target) * std::pow (coefficient (sampleRate, ms * 0.3f), static_cast<float> (n));
        else
            v.pitch = v.target;
        const float pitchEnvelope = v.pitchEnvelope;
        v.pitchEnvelope *= std::pow (coefficient (sampleRate, p (pitchDecay)), static_cast<float> (n));
        const float semitones = v.pitch + pitchEnvelope * p (pitchEnv) + lfo * (p (lfoPitch) + 0.5f * modulation) + wheel + noteBends[static_cast<std::size_t> (v.note)];

        struct Oscillator { int wave; float level; std::array<double, maxUnison> increment; };
        std::array<Oscillator, 3> oscillators;
        const int count = std::clamp (static_cast<int> (p (unison)), 1, maxUnison);
        const float width = p (pulseWidth), cents = p (detune), open = p (spread);
        std::array<float, maxUnison> gainL {}, gainR {}, offset {};
        for (int u = 0; u < count; ++u)
        {
            const float place = count > 1 ? 2.0f * static_cast<float> (u) / static_cast<float> (count - 1) - 1.0f : 0.0f;       // -1..1
            const float pan = place * open * ((u & 1) != 0 ? 1.0f : 0.8f);
            const float norm = 1.0f / std::sqrt (static_cast<float> (count));
            gainL[static_cast<std::size_t> (u)] = norm * std::cos ((pan + 1.0f) * pi * 0.25f) * std::numbers::sqrt2_v<float>;
            gainR[static_cast<std::size_t> (u)] = norm * std::sin ((pan + 1.0f) * pi * 0.25f) * std::numbers::sqrt2_v<float>;
            offset[static_cast<std::size_t> (u)] = place * cents * 0.01f;
        }
        for (int o = 0; o < 3; ++o)
        {
            auto& osc = oscillators[static_cast<std::size_t> (o)];
            const int base = osc1Wave + 4 * o;
            osc.wave = static_cast<int> (p (static_cast<Param> (base)));
            osc.level = p (static_cast<Param> (base + 1));
            const float tuned = semitones + p (static_cast<Param> (base + 2)) + 0.01f * p (static_cast<Param> (base + 3));
            for (int u = 0; u < count; ++u)
                osc.increment[static_cast<std::size_t> (u)] = std::min (0.45, 440.0 * std::exp2 ((static_cast<double> (tuned + offset[static_cast<std::size_t> (u)]) - 69.0) / 12.0) / sampleRate);
        }
        const double subIncrement = std::min (0.45, 440.0 * std::exp2 ((static_cast<double> (semitones) - 12.0 - 69.0) / 12.0) / sampleRate);
        const float subLevel = p (sub), noiseLevel = p (noise);

        // Envolventes
        const EnvelopeRates ampRates { 1.0f / std::max (1.0f, p (attack) * 0.001f * sr), coefficient (sampleRate, p (decay) * 0.35f), p (sustain), coefficient (sampleRate, p (release) * 0.35f) };
        const EnvelopeRates filterRates { 1.0f / std::max (1.0f, p (filterAttack) * 0.001f * sr), coefficient (sampleRate, p (filterDecay) * 0.35f), p (filterSustain), coefficient (sampleRate, p (filterRelease) * 0.35f) };

        // Filtro: el corte va en recta desde el del trozo anterior
        const int type = static_cast<int> (p (filterType));
        const float octaves = p (keyTrack) * (semitones - 60.0f) / 12.0f + p (filterEnv) * v.filter.value + lfo * p (lfoFilter) + p (filterVelocity) * (v.velocity - 1.0f) * 3.0f;
        const float wantedCutoff = std::clamp (p (cutoff) * std::exp2 (octaves), 16.0f, sr * 0.45f);
        const float startCutoff = v.cutoffNow > 0.0f ? v.cutoffNow : wantedCutoff;
        v.cutoffNow = wantedCutoff;
        const float gFrom = std::tan (pi * startCutoff / sr), gTo = std::tan (pi * wantedCutoff / sr);
        const float damping = 2.0f - 1.93f * p (resonance);          // 1/Q
        const int stages = type == 1 ? 2 : 1;
        const float driveDb = p (drive);
        const float driveGain = std::pow (10.0f, driveDb / 20.0f), driveMakeup = driveDb > 0.0f ? 1.0f / std::pow (driveGain, 0.6f) : 1.0f;
        const float tremolo = 1.0f - p (lfoVolume) * 0.5f * (1.0f - lfo);
        const float loudness = 0.5f * (1.0f - p (velocity) + p (velocity) * v.velocity * v.velocity) * tremolo;

        const auto fadeLength = static_cast<float> (std::max (1, static_cast<int> (0.003 * sampleRate)));
        for (int i = 0; i < n; ++i)
        {
            float l = 0.0f, r = 0.0f;
            for (std::size_t o = 0; o < 3; ++o)
            {
                const auto& osc = oscillators[o];
                if (osc.level <= 0.0f)
                    continue;
                for (std::size_t u = 0; u < static_cast<std::size_t> (count); ++u)
                {
                    auto& phase = v.phase[o][u];
                    const double inc = osc.increment[u];
                    float x = 0.0f;
                    if (osc.wave == 0)
                        x = static_cast<float> (2.0 * phase - 1.0) - polyBlep (phase, inc);
                    else if (osc.wave == 3)
                        x = std::sin (2.0f * pi * static_cast<float> (phase));
                    else
                    {
                        const double duty = osc.wave == 1 ? static_cast<double> (width) : 0.5;
                        double second = phase + 1.0 - duty;
                        second -= std::floor (second);
                        x = (phase < duty ? 1.0f : -1.0f) + polyBlep (phase, inc) - polyBlep (second, inc);
                        if (osc.wave == 1)
                            x -= static_cast<float> (2.0 * duty - 1.0);          // sin continua
                        else
                        {
                            // Triángulo: la cuadrada integrada (con una fuga mínima para que no derive)
                            auto& t = v.triangle[o][u];
                            t = 0.9995f * t + static_cast<float> (4.0 * inc) * x;
                            x = t;
                        }
                    }
                    phase += inc;
                    if (phase >= 1.0)
                        phase -= 1.0;
                    l += x * osc.level * gainL[u];
                    r += x * osc.level * gainR[u];
                }
            }
            if (subLevel > 0.0f)
            {
                const float s = std::sin (2.0f * pi * static_cast<float> (v.subPhase)) * subLevel;
                l += s;
                r += s;
                v.subPhase += subIncrement;
                if (v.subPhase >= 1.0)
                    v.subPhase -= 1.0;
            }
            if (noiseLevel > 0.0f)
            {
                l += noiseSample() * noiseLevel;
                r += noiseSample() * noiseLevel;
            }
            if (driveDb > 0.0f)
            {
                l = std::tanh (l * driveGain) * driveMakeup;
                r = std::tanh (r * driveGain) * driveMakeup;
            }

            const float g = gFrom + (gTo - gFrom) * static_cast<float> (i) / static_cast<float> (n);
            const float a1 = 1.0f / (1.0f + g * (g + damping));
            for (std::size_t c = 0; c < 2; ++c)
            {
                float x = c == 0 ? l : r;
                for (int s = 0; s < stages; ++s)
                {
                    // La segunda etapa del de 24 dB no resuena: la resonancia la pone la primera
                    const float k = s == 0 ? damping : std::max (damping, 1.2f);
                    const float a = s == 0 ? a1 : 1.0f / (1.0f + g * (g + k));
                    auto& state = v.svf[c][static_cast<std::size_t> (s)];
                    const float high = (x - (g + k) * state.s1 - state.s2) * a;
                    const float band = g * high + state.s1;
                    state.s1 = g * high + band;
                    const float low = g * band + state.s2;
                    state.s2 = g * band + low;
                    x = type == 2 ? band * k : type == 3 ? high : low;
                }
                (c == 0 ? l : r) = x;
            }

            step (v.filter, filterRates);
            float gain = step (v.amp, ampRates) * loudness;
            if (v.fading > 0)
                gain *= static_cast<float> (std::max (0, v.fading - i)) / fadeLength;
            left[i] += l * gain;
            right[i] += r * gain;
        }
        const bool faded = v.fading > 0 && v.fading <= n;
        v.fading = std::max (0, v.fading - n);
        if (faded || v.amp.stage == Envelope::Stage::idle || (! v.held && ! v.sustained && v.amp.value < 1.0e-4f) || (v.amp.stage == Envelope::Stage::decay && v.amp.value < 1.0e-5f))
            v = Voice {};
    }

    void SubSynth::render (float* left, float* right, int numSamples) noexcept
    {
        std::fill (left, left + numSamples, 0.0f);
        std::fill (right, right + numSamples, 0.0f);
        lfoPhase += std::exchange (pendingPhase, 0.0);
        lfoPhase -= std::floor (lfoPhase);
        const double beats = fx::syncBeats (static_cast<int> (p (lfoSync)));
        const double rate = beats > 0.0 ? tempo / 60.0 / beats : static_cast<double> (p (lfoRate));
        if (beats > 0.0 && songBeat >= 0.0)
        {
            lfoPhase = songBeat / beats - std::floor (songBeat / beats);     // clavado a la canción
            songBeat += numSamples * tempo / (60.0 * sampleRate);
        }
        for (int done = 0; done < numSamples;)
        {
            const int n = std::min (controlBlock, numSamples - done);
            float lfo = 0.0f;
            const auto phase = static_cast<float> (lfoPhase);
            switch (static_cast<int> (p (lfoWave)))
            {
                case 1:  lfo = phase < 0.25f ? 4.0f * phase : phase < 0.75f ? 2.0f - 4.0f * phase : 4.0f * phase - 4.0f; break;
                case 2:  lfo = 1.0f - 2.0f * phase; break;
                case 3:  lfo = phase < 0.5f ? 1.0f : -1.0f; break;
                case 4:  lfo = lfoHeld; break;
                default: lfo = std::sin (2.0f * pi * phase); break;
            }
            for (auto& v : voices)
                if (v.note >= 0)
                    renderVoice (v, left + done, right + done, n, lfo);
            lfoPhase += rate * n / sampleRate;
            if (lfoPhase >= 1.0)
            {
                lfoPhase -= std::floor (lfoPhase);
                lfoHeld = noiseSample();
            }
            done += n;
        }
        const float target = std::pow (10.0f, p (level) / 20.0f);
        if (levelNow < 0.0f)
            levelNow = target;
        const float smooth = coefficient (sampleRate, 5.0f);
        for (int i = 0; i < numSamples; ++i)
        {
            levelNow = target + smooth * (levelNow - target);
            expressionNow = expression + smooth * (expressionNow - expression);
            left[i] *= levelNow * expressionNow;
            right[i] *= levelNow * expressionNow;
        }
    }
}
