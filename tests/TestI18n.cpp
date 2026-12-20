#include "TestFramework.h"
#include "i18n/LanguageSetup.h"

#include <fstream>
#include <sstream>

using namespace amt;

namespace
{
    /** Deja el idioma como estaba al terminar cada prueba (el resto de pruebas esperan español). */
    struct SpanishAfter
    {
        ~SpanishAfter()
        {
            i18n::clearTranslations();
            i18n::setLanguage (i18n::Language::spanish);
        }
    };

    std::string readFile (const char* path)
    {
        std::ifstream in (path, std::ios::binary);
        std::stringstream ss;
        ss << in.rdbuf();
        return ss.str();
    }

    int countOf (const juce::String& s, const juce::String& what)
    {
        int n = 0;
        for (int i = s.indexOf (what); i >= 0; i = s.indexOf (i + what.length(), what))
            ++n;
        return n;
    }
}

TEST_CASE ("Idioma: códigos y traducciones")
{
    SpanishAfter restore;
    CHECK (i18n::languageFromCode ("es") == i18n::Language::spanish);
    CHECK (i18n::languageFromCode ("es-ES") == i18n::Language::spanish);
    CHECK (i18n::languageFromCode ("ES_mx") == i18n::Language::spanish);
    CHECK (i18n::languageFromCode ("en") == i18n::Language::english);
    CHECK (i18n::languageFromCode ("fr") == i18n::Language::english);
    CHECK (i18n::languageFromCode ("") == i18n::Language::english);
    CHECK (std::string (i18n::languageCode (i18n::Language::spanish)) == "es");
    CHECK (std::string (i18n::languageCode (i18n::Language::english)) == "en");

    i18n::clearTranslations();
    i18n::setLanguage (i18n::Language::english);
    i18n::addTranslation ("Guardar", "Save");
    CHECK (i18n::translationCount() == 1);
    CHECK (std::string (i18n::tr ("Guardar")) == "Save");
    CHECK (i18n::tr (std::string ("Guardar")) == "Save");

    // Sin traducción: el mismo puntero
    const char* other = "Texto sin traducir";
    CHECK (i18n::tr (other) == other);
    CHECK (i18n::tr (nullptr) == nullptr);

    // Con contexto: primero "contexto|texto", si no el texto solo
    i18n::addTranslation ("partitura|Silencio", "Rest");
    i18n::addTranslation ("Silencio", "Silence");
    CHECK (std::string (i18n::trc ("partitura", "Silencio")) == "Rest");
    CHECK (std::string (i18n::trc ("editor", "Silencio")) == "Silence");
    CHECK (std::string (i18n::tr ("Silencio")) == "Silence");

    // En español nunca se traduce
    i18n::setLanguage (i18n::Language::spanish);
    CHECK (std::string (i18n::tr ("Guardar")) == "Guardar");
}

TEST_CASE ("Idioma: la tabla en inglés es válida y conserva la forma de cada texto")
{
    const auto text = readFile (AMT_SOURCE_DIR "/resources/i18n/en.json");
    const auto json = juce::JSON::parse (juce::String::fromUTF8 (text.data(), (int) text.size()));
    auto* object = json.getDynamicObject();
    CHECK (object != nullptr);
    if (object == nullptr)
        return;
    const auto& props = object->getProperties();
    CHECK (props.size() > 3000);

    int problems = 0;
    for (const auto& entry : props)
    {
        const auto es = entry.name.toString();
        const auto en = entry.value.toString();
        bool ok = entry.value.isString() && en.isNotEmpty() && en != es;
        // Los espacios de los extremos se conservan (el texto se pega a otros)
        ok = ok && (es.endsWithChar (' ') == en.endsWithChar (' ')) && (es.startsWithChar (' ') == en.startsWithChar (' '));
        // Mismos saltos de línea, mismos formatos printf y mismas claves de patrón
        ok = ok && countOf (es, "\n") == countOf (en, "\n");
        ok = ok && countOf (es, "%") == countOf (en, "%");
        ok = ok && countOf (es, "{") == countOf (en, "{");
        if (! ok)
        {
            ++problems;
            std::printf ("  texto con problemas: \"%s\"\n", es.toRawUTF8());
        }
    }
    CHECK (problems == 0);
}

TEST_CASE ("Idioma: la tabla incluida en el programa se carga y traduce")
{
    SpanishAfter restore;
    CHECK (i18n::applyLanguage (i18n::Language::spanish) == 0);
    CHECK (std::string (i18n::tr ("Guardar")) == "Guardar");

    CHECK (i18n::applyLanguage (i18n::Language::english) > 3000);
    CHECK (i18n::isEnglish());
    CHECK (std::string (i18n::tr ("Guardar")) == "Save");
    CHECK (std::string (i18n::tr ("Ajustes")) == "Settings");
    CHECK (std::string (i18n::tr ("A partitura las marcadas")) != "A partitura las marcadas");
    // Textos que se pegan a otros: conservan el espacio final
    CHECK (std::string (i18n::tr ("Guardado: ")) == "Saved: ");

    // Volver al español borra las traducciones
    CHECK (i18n::applyLanguage (i18n::Language::spanish) == 0);
    CHECK (i18n::translationCount() == 0);
    CHECK (std::string (i18n::tr ("Guardar")) == "Guardar");
}
