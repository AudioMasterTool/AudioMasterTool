#pragma once

#include "i18n/I18n.h"

#include <juce_data_structures/juce_data_structures.h>

namespace amt::i18n
{
    /** Clave de los ajustes con el idioma ("es" o "en"). */
    constexpr const char* languageSettingKey = "app.language";

    /** Idioma del sistema operativo: español si es español, inglés para cualquier otro. */
    Language systemLanguage();

    /** Idioma guardado en los ajustes o, si no hay ninguno, el del sistema. */
    Language savedLanguage (juce::PropertiesFile* settings);

    /**
        Aplica el idioma y carga sus traducciones (incluidas en el programa). Se llama una
        vez al arrancar, antes de crear la interfaz. Devuelve el número de textos cargados.
    */
    int applyLanguage (Language language);

    /** savedLanguage + applyLanguage; la primera vez guarda el idioma elegido en los ajustes. */
    Language setupLanguage (juce::PropertiesFile* settings);
}
