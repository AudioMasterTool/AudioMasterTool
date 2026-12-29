// Un VST3 mínimo para probar los plugins en un proceso aparte: baja el volumen, toca una nota y, si se le pide, falla.
#include <juce_audio_processors/juce_audio_processors.h>

#include <cstdlib>

namespace
{
    class TestPlugin final : public juce::AudioProcessor
    {
    public:
        TestPlugin()
            : juce::AudioProcessor (BusesProperties().withInput ("In", juce::AudioChannelSet::stereo()).withOutput ("Out", juce::AudioChannelSet::stereo()))
        {
            if (juce::SystemStats::getEnvironmentVariable ("AMT_TEST_PLUGIN_CRASHES", {}).isNotEmpty())
                std::abort();
            addParameter (gain = new juce::AudioParameterFloat ({ "gain", 1 }, "Gain", 0.0f, 1.0f, 0.5f));
            addParameter (crash = new juce::AudioParameterBool ({ "crash", 1 }, "Crash", false));
            addParameter (hang = new juce::AudioParameterBool ({ "hang", 1 }, "Hang", false));
            addParameter (slow = new juce::AudioParameterBool ({ "slow", 1 }, "Slow", false));
        }

        const juce::String getName() const override { return "AMT Test"; }
        void prepareToPlay (double, int) override { setLatencySamples (64); }
        void releaseResources() override {}
        bool isBusesLayoutSupported (const BusesLayout& l) const override { return l.getMainInputChannelSet() == juce::AudioChannelSet::stereo() && l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo(); }

        using juce::AudioProcessor::processBlock;
        void processBlock (juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override
        {
            if (crash->get())
                std::abort();
            while (hang->get())
                juce::Thread::sleep (50);
            if (slow->get())
                juce::Thread::sleep (80);
            audio.applyGain (gain->get());
            int from = 0;
            const auto fill = [&] (int to)
            {
                if (sounding)
                    for (int c = 0; c < audio.getNumChannels(); ++c)
                        for (int i = from; i < to; ++i)
                            audio.addSample (c, i, 0.25f);
                from = to;
            };
            for (const auto m : midi)
            {
                fill (m.samplePosition);
                if (m.getMessage().isNoteOn())  sounding = true;
                if (m.getMessage().isNoteOff()) sounding = false;
            }
            fill (audio.getNumSamples());
        }

        double getTailLengthSeconds() const override { return 1.5; }
        bool acceptsMidi() const override { return true; }
        bool producesMidi() const override { return false; }
        bool hasEditor() const override { return true; }
        juce::AudioProcessorEditor* createEditor() override { return new juce::GenericAudioProcessorEditor (*this); }
        int getNumPrograms() override { return 1; }
        int getCurrentProgram() override { return 0; }
        void setCurrentProgram (int) override {}
        const juce::String getProgramName (int) override { return "Normal"; }
        void changeProgramName (int, const juce::String&) override {}
        // Solo el volumen: que no vuelva a fallar al recuperar sus ajustes
        void getStateInformation (juce::MemoryBlock& state) override { const float g = *gain; state.replaceAll (&g, sizeof (g)); }
        void setStateInformation (const void* data, int size) override
        {
            if (size == static_cast<int> (sizeof (float)))
                *gain = *static_cast<const float*> (data);
        }

    private:
        juce::AudioParameterFloat* gain = nullptr;
        juce::AudioParameterBool *crash = nullptr, *hang = nullptr, *slow = nullptr;
        bool sounding = false;
    };
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TestPlugin(); }
