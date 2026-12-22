#pragma once

#include "singing/Singer.h"
#include "studio/StudioEngine.h"

#include <optional>

namespace amt::singing
{
    /** Todo lo que hace falta para volver a cantar una toma: se guarda junto a su WAV (.amtvoz). */
    struct VocalSettings
    {
        juce::String lyrics;
        Language language = Language::spanish;
        int transpose = 0;                      // semitonos sobre la melodía
        SingOptions sound;
    };

    /** La letra repartida en la melodía, con lo que hay que arreglar o conviene saber. */
    struct VocalPlan
    {
        VocalSettings settings;
        Lyrics lyrics;
        std::vector<MelodyNote> melody;         // una nota cada vez, sin transportar
        Assignment assignment;                  // transportada
        PhonemeInfo phonemes;
        juce::StringArray errors;               // con alguno no se puede cantar
        juce::StringArray warnings;

        bool ok() const noexcept { return errors.isEmpty(); }
        /** "Lu·na que..." con la nota de cada sílaba: «Lu (C4) na (D4)». */
        juce::String describe (int maxSyllables = 10000) const;
    };

    /** 'bank' puede faltar (la voz sin instalar): se usan los fonemas de siempre del español y el inglés. */
    VocalPlan planVocal (const VocalSettings& settings, std::vector<MelodyNote> notes, const VoiceBank* bank);

    /** Canta un plan (hilo de trabajo). Recorta el silencio de los extremos. */
    juce::String singPlan (Singer& singer, const VocalPlan& plan, SungAudio& out, const std::function<bool (double)>& keepGoing);

    // --- En el proyecto -----------------------------------------------------------------------------
    juce::File vocalSidecar (const juce::File& audioFile);
    /** Letra, ajustes y melodía de una toma cantada; 'origin': segundos desde el principio del WAV hasta el cero de la melodía. */
    struct VocalRecord
    {
        VocalSettings settings;
        std::vector<MelodyNote> melody;
        double origin = 0.0;
    };
    std::optional<VocalRecord> readVocalRecord (const juce::File& audioFile);

    /**
        Pone una toma cantada en el proyecto (hilo de la interfaz o el de las herramientas): 'melodyStart' es
        la muestra del proyecto donde está el cero de la melodía. En una pista que ya existe sustituye a lo
        cantado antes en el mismo sitio. 'trackIndex' -1: pista nueva con ese nombre, y vuelve su número.
    */
    juce::String placeVocal (studio::StudioEngine& engine, int& trackIndex, const juce::String& name, const VocalPlan& plan,
                             const SungAudio& audio, std::int64_t melodyStart, std::vector<int> replacedClips = {});

    /** Notas que suenan de una toma MIDI (en segundos desde el principio de la toma colocada). */
    std::vector<MelodyNote> melodyOfClip (const studio::StudioEngine& engine, int trackIndex, int clipIndex);
}
