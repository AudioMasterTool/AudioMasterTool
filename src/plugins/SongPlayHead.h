#pragma once

#include "studio/SongPlace.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace amt::plugins
{
    /** Le dice a un plugin dónde va la canción. El hilo que lo procesa llama a set() antes de cada processBlock(). */
    class SongPlayHead final : public juce::AudioPlayHead
    {
    public:
        /** 'ahead': muestras que lleva de adelanto lo que entra ahora en el plugin. */
        void set (const studio::SongPlace& song, std::int64_t ahead) noexcept
        {
            const auto now = song.at (ahead);
            PositionInfo info;
            info.setBpm (now.bpm);
            info.setTimeSignature (TimeSignature { now.beatsPerBar, 4 });
            info.setPpqPosition (now.beat);
            info.setPpqPositionOfLastBarStart (now.barBeat);
            info.setTimeInSamples (now.sample);
            info.setTimeInSeconds (song.sampleRate > 0.0 ? static_cast<double> (now.sample) / song.sampleRate : 0.0);
            info.setIsPlaying (song.playing);
            info.setIsRecording (song.recording);
            info.setIsLooping (song.looping);
            if (song.looping && song.map != nullptr && song.sampleRate > 0.0)
                info.setLoopPoints (LoopPoints { song.map->beatAt (song.loopStart, song.sampleRate), song.map->beatAt (song.loopEnd, song.sampleRate) });
            position = info;
        }

        juce::Optional<PositionInfo> getPosition() const override { return position; }

    private:
        PositionInfo position;
    };
}
