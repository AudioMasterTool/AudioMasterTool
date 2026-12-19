#pragma once

#include "library/ContentCatalog.h"

#include <juce_core/juce_core.h>

#include <vector>

namespace amt::library
{
    /**
        Buscador de instrumentos gratuitos en GitHub (repositorios con bibliotecas
        SFZ o SoundFont). Las licencias son las que declara cada repositorio en
        GitHub: el programa las muestra tal cual, sin revisarlas a mano.
        Las funciones bloquean: llamarlas desde un hilo de trabajo.
    */
    namespace online
    {
        enum class Kind { sfz, soundFont };

        struct Outcome
        {
            std::vector<ContentItem> items;
            juce::String error;
            int totalCount = 0;
        };

        /** Busca repositorios. La consulta se limpia (solo letras, cifras y espacios). */
        Outcome search (const juce::String& query, Kind kind);

        /** Convierte la respuesta JSON de la API de búsqueda de GitHub en contenidos (separado para poder probarlo). */
        Outcome parseSearchResponse (const juce::String& json, Kind kind);

        /** Commit actual de una rama (40 hexadecimales) o mensaje de error en 'error'. */
        std::string resolveCommit (const std::string& repository, const std::string& branch, juce::String& error);

        /** Texto de búsqueda seguro para la URL. */
        juce::String cleanQuery (const juce::String& query);
    }
}
