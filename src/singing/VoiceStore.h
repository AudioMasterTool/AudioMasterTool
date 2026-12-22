#pragma once

#include "singing/Lyrics.h"

#include <juce_core/juce_core.h>

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <set>

namespace amt::singing
{
    /**
        La voz cantada que ofrece el programa: CHiAKi (Suzukaze Chiaki), un banco de voz DiffSinger.
        No va dentro del programa: se descarga una vez de su página oficial, con la versión y la huella
        SHA-256 fijadas aquí, después de que el usuario acepte sus condiciones de uso.

        Las condiciones piden enseñar el crédito y la versión, y dar las condiciones o un enlace a ellas.
        Prohíben repartir los archivos sueltos y sacar los pesos de los modelos: el programa solo los ejecuta.
    */
    struct VoiceInfo
    {
        const char* id;
        const char* name;               // "CHiAKi"
        const char* version;
        const char* credit;             // lo que hay que poner al publicar
        const char* page;               // página oficial
        const char* termsUrl;
        const char* downloadUrl;
        const char* sha256;             // del zip
        const char* rootFolder;         // carpeta dentro del zip
        int lowestPitch, highestPitch;  // tesitura que recomienda la autora (MIDI)
    };

    const VoiceInfo& chiaki();

    /** %APPDATA%/AudioMasterTool/Voces/<id>. */
    juce::File voiceFolder (const VoiceInfo& voice);

    /** Un banco de voz abierto: rutas y tablas (los modelos se cargan aparte, en Singer). */
    struct VoiceBank
    {
        juce::File folder;
        std::map<std::string, std::int64_t> tokens;         // fonema -> número
        std::map<std::string, std::int64_t> languages;
        std::set<std::string> vowels;
        juce::File vocoder;
        float genderUp = 0.01f, genderDown = 0.01f;         // de -100..100 a la entrada del modelo
        juce::String version;                               // "v1.8.2" o lo que diga character.yaml

        PhonemeInfo phonemes() const;

        /** Lee y comprueba un banco. nullptr y 'error' si falta algo o no es compatible. */
        static std::shared_ptr<const VoiceBank> open (const juce::File& folder, juce::String& error);
    };

    /** El banco instalado (nullptr si no lo está o está incompleto). */
    std::shared_ptr<const VoiceBank> installedVoice (const VoiceInfo& voice);

    /** progress (0..1 o -1, texto): devuelve false para cancelar. */
    using StoreProgress = std::function<bool (double, const juce::String&)>;

    /**
        Descarga la voz, la comprueba y la instala. Llamar solo si el usuario ha aceptado sus condiciones.
        Bloquea (hilo de trabajo). Devuelve el error o vacío.
    */
    juce::String downloadVoice (const VoiceInfo& voice, const StoreProgress& progress);

    /** Instala un zip ya descargado (tiene que ser exactamente la versión fijada). 'target' solo cambia en las pruebas. */
    juce::String installVoiceZip (const VoiceInfo& voice, const juce::File& zip, const StoreProgress& progress, const juce::File& target = {});

    bool removeVoice (const VoiceInfo& voice);

    /** Diccionario de pronunciación inglés que va dentro del programa (CMUdict). Se carga la primera vez. */
    const EnglishDictionary& englishDictionary();
}
