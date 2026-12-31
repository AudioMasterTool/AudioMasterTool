#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <algorithm>

namespace amt::plugins
{
    /** Todos los canales de una disposición, de entrada o de salida. */
    inline int channelsOf (const juce::Array<juce::AudioChannelSet>& buses)
    {
        int total = 0;
        for (const auto& b : buses)
            total += b.size();
        return total;
    }

    /**
        Entradas y salidas con las que se usa un plugin (parado, antes de prepareToPlay):
        - Efecto: el bus principal en estéreo, y el de sidechain, si lo tiene, en estéreo o en mono.
        - Instrumento: todas sus salidas, hasta 'limit' canales en total, para poder llevarlas a buses distintos.
        Si no admite nada de eso, se queda como venía.
    */
    inline void chooseLayout (juce::AudioProcessor& plugin, bool instrument, int limit)
    {
        using Set = juce::AudioChannelSet;
        const auto original = plugin.getBusesLayout();

        if (instrument)
        {
            auto all = original;
            int channels = 0;
            for (int i = 0; i < all.outputBuses.size(); ++i)
            {
                auto& set = all.outputBuses.getReference (i);
                if (set.isDisabled())
                    set = plugin.getBus (false, i)->getLastEnabledLayout();
                if (set.isDisabled())
                    set = Set::stereo();
                if (channels + set.size() > limit)
                    set = Set::disabled();
                channels += set.size();
            }
            if (all != original)
                plugin.setBusesLayout (all);            // si no lo admite, no cambia nada
            return;
        }

        if (original.inputBuses.isEmpty() || original.outputBuses.isEmpty())
            return;
        auto wanted = original;
        wanted.inputBuses.getReference (0) = Set::stereo();
        wanted.outputBuses.getReference (0) = Set::stereo();
        for (int i = 1; i < wanted.outputBuses.size(); ++i)
            wanted.outputBuses.getReference (i) = Set::disabled();
        const auto tryWith = [&] (const Set& key)
        {
            for (int i = 1; i < wanted.inputBuses.size(); ++i)
                wanted.inputBuses.getReference (i) = i == 1 ? key : Set::disabled();
            return plugin.checkBusesLayoutSupported (wanted) && plugin.setBusesLayout (wanted);
        };
        if (wanted.inputBuses.size() > 1 && (tryWith (Set::stereo()) || tryWith (Set::mono())))
            return;
        if (! tryWith (Set::disabled()))
            plugin.setBusesLayout (original);
    }

    /** Canales del sidechain de un efecto (0: no tiene) y el primero de ellos en el búfer de processBlock. */
    struct KeyChannels { int first = 0, count = 0; };
    inline KeyChannels keyChannelsOf (const juce::AudioProcessor& plugin)
    {
        if (plugin.getBusCount (true) < 2)
            return {};
        const auto* bus = plugin.getBus (true, 1);
        if (bus == nullptr || ! bus->isEnabled() || plugin.getMainBusNumInputChannels() <= 0)
            return {};
        return { plugin.getChannelIndexInProcessBlockBuffer (true, 1, 0), bus->getNumberOfChannels() };
    }
}
