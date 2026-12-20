#pragma once

#include <optional>
#include <utility>
#include <string>
#include <string_view>
#include <vector>

namespace amt::help
{
    /**
        Documento de ayuda en un Markdown reducido (sin JUCE, con tests):
          "# Tema"      empieza un tema
          "## Apartado" título dentro del tema
          "- texto"     viñeta
          otra línea    párrafo
        Dentro del texto, **negrita**. Las líneas vacías se ignoran.
    */
    enum class BlockKind { heading, bullet, paragraph };

    struct Block
    {
        BlockKind kind = BlockKind::paragraph;
        std::string text;            // UTF-8, con las marcas ** de negrita
    };

    struct Topic
    {
        std::string title;
        std::vector<Block> blocks;
    };

    std::vector<Topic> parse (std::string_view markdown);

    /** Texto sin las marcas de negrita. */
    std::string stripMarks (std::string_view text);

    /** Para buscar: minúsculas, sin tildes ni diéresis, ñ = n y sin marcas. */
    std::string fold (std::string_view utf8);

    /** true si todas las palabras de la búsqueda aparecen en el texto (sin distinguir mayúsculas ni tildes). */
    bool contains (std::string_view text, std::string_view query);

    /** El tema contiene todas las palabras de la búsqueda (en el título o en el texto). Búsqueda vacía = sí. */
    bool matches (const Topic& topic, std::string_view query);

    /** Primer párrafo del tema, sin marcas (para el cuadro de ayuda de cada página). */
    std::string summary (const Topic& topic);

    const Topic* findTopic (const std::vector<Topic>& topics, std::string_view title);

    /**
        Práctica de una lección del curso: un párrafo "> destino | texto". El destino es el id
        de una herramienta (studio, mastering...) o "ayuda:<tema de la ayuda>".
    */
    struct Practice
    {
        std::string target;
        std::string text;
        bool isHelpTopic() const { return target.rfind ("ayuda:", 0) == 0; }
        std::string helpTopic() const { return isHelpTopic() ? target.substr (6) : std::string(); }
    };
    std::optional<Practice> practiceOf (const Block& block);

    /** Las lecciones del curso cuyo título empieza por "Bloque" son portadas de bloque (no cuentan en el progreso). */
    bool isSectionTitle (std::string_view title);

    /**
        Apartado avanzado de una lección: "## Para saber más" ("## Going deeper" en inglés). Va
        plegado en la página Aprender y llega hasta el apartado de prácticas o el final.
    */
    bool isDeeperHeading (std::string_view heading);
    /** Apartado de prácticas de una lección: "## Practica" ("## Practice"). */
    bool isPracticeHeading (std::string_view heading);

    /** Bloques de la lección que forman su apartado avanzado: [primero, último) en topic.blocks; vacío si no tiene. */
    std::pair<size_t, size_t> deeperRange (const Topic& lesson);
}
