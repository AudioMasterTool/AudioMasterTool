#include "dsp/TestSynth.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace amt::dsp
{
    namespace
    {
        constexpr double twoPi = 2.0 * std::numbers::pi;
        constexpr float  silence = 1.0e-4f;   // -80 dB: la voz se libera

        /** Factor multiplicativo por muestra para caer 60 dB en 'seconds'. */
        float decayFactor (double seconds, double sampleRate)
        {
            return static_cast<float> (std::pow (0.001, 1.0 / (seconds * sampleRate)));
        }
    }

    void TestSynth::prepare (double sr) noexcept
    {
        sampleRate = sr > 0.0 ? sr : 44100.0;
        decayPerSample    = decayFactor (3.2, sampleRate);
        releasePerSample  = decayFactor (0.35, sampleRate);
        modDecayPerSample = decayFactor (0.9, sampleRate);
        attackSamples     = static_cast<float> (0.002 * sampleRate);
        allSoundOff();
    }

    TestSynth::Voice* TestSynth::findVoiceFor (int note) noexcept
    {
        for (auto& v : voices)
            if (v.note == note && ! v.releasing)
                return &v;
        return nullptr;
    }

    TestSynth::Voice& TestSynth::allocateVoice() noexcept
    {
        for (auto& v : voices)
            if (v.note < 0)
                return v;

        // Sin voces libres: se roba la que esté sonando más bajo, prefiriendo las que ya se liberan.
        Voice* best = &voices[0];
        for (auto& v : voices)
        {
            const bool betterState = v.releasing && ! best->releasing;
            const bool sameState = v.releasing == best->releasing;
            if (betterState || (sameState && v.envelope < best->envelope))
                best = &v;
        }
        return *best;
    }

    void TestSynth::startRelease (Voice& v) noexcept
    {
        v.held = false;
        v.sustained = false;
        v.releasing = true;
    }

    void TestSynth::noteOn (int midiNote, float velocity) noexcept
    {
        if (midiNote < 0 || midiNote > 127)
            return;

        if (velocity <= 0.0f)
        {
            noteOff (midiNote);
            return;
        }

        // Repetir una nota que aún suena reutiliza su voz (como un piano).
        Voice* v = nullptr;
        for (auto& candidate : voices)
            if (candidate.note == midiNote)
                v = &candidate;
        if (v == nullptr)
            v = &allocateVoice();

        const float vel = std::clamp (velocity, 0.0f, 1.0f);
        v->note = midiNote;
        v->held = true;
        v->sustained = false;
        v->releasing = false;
        v->baseHz = 440.0 * std::pow (2.0, (midiNote - 69) / 12.0);
        v->velocity = 0.15f + 0.85f * vel * vel;
        v->modIndex = 0.6f + 2.4f * vel;
        v->attackLeft = attackSamples;
        v->envelope = std::max (v->envelope, 0.0f);
        v->carrierPhase = 0.0;
        v->modPhase = 0.0;
        v->startedAt = ++noteCounter;
    }

    void TestSynth::noteOff (int midiNote) noexcept
    {
        for (auto& v : voices)
        {
            if (v.note != midiNote || ! v.held)
                continue;

            if (sustainPedal)
            {
                v.held = false;
                v.sustained = true;
            }
            else
            {
                startRelease (v);
            }
        }
    }

    void TestSynth::setSustain (bool on) noexcept
    {
        sustainPedal = on;
        if (! on)
            for (auto& v : voices)
                if (v.sustained)
                    startRelease (v);
    }

    void TestSynth::setNoteBend (int midiNote, float semitones) noexcept
    {
        if (midiNote >= 0 && midiNote < 128)
            noteBendRatio[static_cast<std::size_t> (midiNote)] = static_cast<float> (std::pow (2.0, std::clamp (semitones, -48.0f, 48.0f) / 12.0));
    }

    void TestSynth::setPitchBend (float semitones) noexcept
    {
        pitchBendRatio = static_cast<float> (std::pow (2.0, std::clamp (semitones, -24.0f, 24.0f) / 12.0));
    }

    void TestSynth::allNotesOff() noexcept
    {
        sustainPedal = false;
        for (auto& v : voices)
            if (v.note >= 0)
                startRelease (v);
    }

    void TestSynth::allSoundOff() noexcept
    {
        sustainPedal = false;
        for (auto& v : voices)
            v = Voice {};
    }

    void TestSynth::render (float* left, float* right, int numSamples) noexcept
    {
        const double bend = static_cast<double> (pitchBendRatio);

        for (auto& v : voices)
        {
            if (v.note < 0)
                continue;

            const double carrierInc = twoPi * v.baseHz * bend * static_cast<double> (noteBendRatio[static_cast<std::size_t> (v.note)]) / sampleRate;
            const double modInc = carrierInc;   // relación 1:1, timbre de piano eléctrico
            const float  decay = v.releasing ? releasePerSample : decayPerSample;
            // Panorama suave según la nota (graves a la izquierda, agudos a la derecha)
            const float pan = std::clamp ((static_cast<float> (v.note) - 36.0f) / 60.0f, 0.0f, 1.0f);
            const float gainL = std::cos (pan * 0.5f * std::numbers::pi_v<float>) * 0.25f;
            const float gainR = std::sin (pan * 0.5f * std::numbers::pi_v<float>) * 0.25f;

            for (int i = 0; i < numSamples; ++i)
            {
                if (v.attackLeft > 0.0f)
                {
                    v.envelope += (1.0f - v.envelope) / v.attackLeft;
                    v.attackLeft -= 1.0f;
                }
                else
                {
                    v.envelope *= decay;
                }

                v.modIndex *= modDecayPerSample;

                const double mod = std::sin (v.modPhase) * static_cast<double> (v.modIndex);
                const auto sample = static_cast<float> (std::sin (v.carrierPhase + mod)) * v.envelope * v.velocity;

                left[i]  += sample * gainL;
                right[i] += sample * gainR;

                v.carrierPhase += carrierInc;
                v.modPhase += modInc;
                if (v.carrierPhase > twoPi) v.carrierPhase -= twoPi;
                if (v.modPhase > twoPi)     v.modPhase -= twoPi;
            }

            if (v.attackLeft <= 0.0f && v.envelope < silence)
                v = Voice {};
        }
    }

    int TestSynth::activeVoiceCount() const noexcept
    {
        return static_cast<int> (std::count_if (voices.begin(), voices.end(), [] (const Voice& v) { return v.note >= 0; }));
    }
}
