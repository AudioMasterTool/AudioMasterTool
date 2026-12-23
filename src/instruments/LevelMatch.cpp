#include "instruments/LevelMatch.h"

#include "dsp/Loudness.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace amt::instruments
{
    namespace
    {
        constexpr double rate = 48000.0;
        constexpr int blockSize = 512;

        double loudestMoment (Instrument& instrument, int channel, int note)
        {
            instrument.prepare (rate, blockSize);
            dsp::LoudnessMeter meter;
            meter.prepare (rate);
            meter.setTruePeakEnabled (false);
            juce::AudioBuffer<float> audio (2, blockSize);
            const int blocks = static_cast<int> (1.6 * rate / blockSize), offAt = static_cast<int> (1.2 * rate / blockSize);
            double loudest = dsp::LoudnessMeter::silence;
            for (int b = 0; b < blocks; ++b)
            {
                juce::MidiBuffer midi;
                if (b == 0)
                    midi.addEvent (juce::MidiMessage::noteOn (channel, note, static_cast<juce::uint8> (100)), 0);
                if (b == offAt)
                    midi.addEvent (juce::MidiMessage::noteOff (channel, note), 0);
                instrument.process (audio, midi);
                meter.process (audio.getReadPointer (0), audio.getReadPointer (1), blockSize);
                loudest = std::max (loudest, meter.momentaryLufs());
            }
            instrument.allSoundOff();
            return loudest;
        }
    }

    std::optional<double> measureInstrument (Instrument& instrument, bool drums)
    {
        instrument.setOffline (true);
        std::vector<double> levels;
        for (const int note : drums ? std::vector<int> { 36, 38, 40 } : std::vector<int> { 36, 43, 48, 55, 60, 67, 72, 84 })
            if (const double level = loudestMoment (instrument, drums ? 10 : 1, note); std::isfinite (level) && level > -65.0)
                levels.push_back (level);
        instrument.setOffline (false);
        instrument.prepare (rate, blockSize);
        if (levels.empty())
            return std::nullopt;
        // La mediana: una nota suelta muy fuerte o un registro que casi no suena no mandan
        std::sort (levels.begin(), levels.end());
        return levels[levels.size() / 2];
    }

    std::optional<float> matchGainDb (Instrument& instrument, const juce::File& source, int program, bool drums, const juce::File& cache)
    {
        const auto key = source.getFullPathName() + "|" + juce::String (source.getSize()) + "|" + juce::String (source.getLastModificationTime().toMilliseconds())
                       + "|" + juce::String (program) + (drums ? "|d" : "");
        const juce::Identifier entry ("k" + juce::String::toHexString (key.hashCode64()));
        juce::var known = cache.existsAsFile() && cache.getSize() < 8 * 1024 * 1024 ? juce::JSON::parse (cache) : juce::var();
        std::optional<double> level;
        if (const auto value = known.getProperty (entry, {}); value.isDouble() || value.isInt())
            level = static_cast<double> (value);
        else
        {
            level = measureInstrument (instrument, drums);
            if (! level)
                return std::nullopt;
            if (cache != juce::File() && cache.getParentDirectory().isDirectory())
            {
                if (! known.isObject())
                    known = juce::var (new juce::DynamicObject());
                known.getDynamicObject()->setProperty (entry, std::round (*level * 10.0) / 10.0);
                juce::TemporaryFile temp (cache);           // si no se puede guardar, se vuelve a medir otro día
                if (temp.getFile().replaceWithText (juce::JSON::toString (known), false, false, "\n"))
                    temp.overwriteTargetFileWithTemporary();
            }
        }
        const double gain = (drums ? matchedDrumsLufs : matchedNoteLufs) - *level;
        return static_cast<float> (std::round (std::clamp (gain, -12.0, 18.0) * 10.0) / 10.0);
    }
}
