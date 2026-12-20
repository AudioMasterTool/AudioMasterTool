#pragma once

#include <cstddef>
#include <string>

namespace amt::i18n
{
    /**
        Idioma de la interfaz (C++ puro, sin JUCE). El programa se escribe en español: los
        textos en español son la clave y tr() devuelve su traducción al idioma elegido, o el
        mismo texto si no hay traducción (o si el idioma es el español).

        El idioma se elige al arrancar, antes de crear la interfaz, y no cambia mientras el
        programa está abierto (cambiarlo pide reiniciar). Las traducciones se cargan una vez,
        también al arrancar; después solo se leen, así que tr() se puede llamar desde
        cualquier hilo (no reserva memoria ni bloquea).
    */
    enum class Language { spanish, english };

    void setLanguage (Language language) noexcept;
    Language getLanguage() noexcept;
    inline bool isEnglish() noexcept { return getLanguage() == Language::english; }

    /** Código del idioma: "es" o "en". */
    const char* languageCode (Language language) noexcept;
    /** "es"/"en" (o "es-ES", "en_GB"...) → idioma; cualquier otro código da inglés. */
    Language languageFromCode (const std::string& code) noexcept;

    /** Añade una traducción (texto en español → texto en el idioma elegido). Solo al arrancar. */
    void addTranslation (const std::string& spanish, const std::string& translated);
    void clearTranslations();
    std::size_t translationCount() noexcept;

    /**
        Traducción de un texto en español (UTF-8). Devuelve el mismo puntero si no hay
        traducción; si la hay, un puntero que vale mientras no se borren las traducciones.
    */
    const char* tr (const char* spanish) noexcept;

    /**
        Traducción que depende del contexto, para palabras con varias traducciones (por ejemplo
        «Silencio» en una partitura es «Rest»). Busca primero "contexto|texto" y, si no está, el
        texto solo.
    */
    const char* trc (const char* context, const char* spanish) noexcept;
    std::string tr (const std::string& spanish);
}
