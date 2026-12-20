#include "i18n/LanguageSetup.h"

#include "AmtI18nData.h"

namespace amt::i18n
{
    Language systemLanguage()
    {
        // getUserLanguage: "es", "es-ES"... según el sistema
        return languageFromCode (juce::SystemStats::getUserLanguage().toStdString());
    }

    Language savedLanguage (juce::PropertiesFile* settings)
    {
        if (settings != nullptr && settings->containsKey (languageSettingKey))
            return languageFromCode (settings->getValue (languageSettingKey).toStdString());
        return systemLanguage();
    }

    int applyLanguage (Language language)
    {
        clearTranslations();
        setLanguage (language);
        if (language == Language::spanish)
            return 0;

        // Tabla español → inglés: {"texto en español": "English text", ...}
        const auto json = juce::JSON::parse (juce::String::fromUTF8 (AmtI18n::en_json, AmtI18n::en_jsonSize));
        if (auto* object = json.getDynamicObject())
            for (const auto& entry : object->getProperties())
                addTranslation (entry.name.toString().toStdString(), entry.value.toString().toStdString());
        return static_cast<int> (translationCount());
    }

    Language setupLanguage (juce::PropertiesFile* settings)
    {
        const auto language = savedLanguage (settings);
        if (settings != nullptr && ! settings->containsKey (languageSettingKey))
            settings->setValue (languageSettingKey, juce::String (languageCode (language)));
        applyLanguage (language);
        return language;
    }
}
