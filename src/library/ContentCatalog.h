#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace amt::library
{
    /**
        Qué permite la licencia de un contenido a la hora de publicar música hecha con él.
        Es una orientación para el usuario, no asesoramiento legal: el texto completo
        de cada licencia manda (se enlaza en el catálogo y se guarda junto al contenido).
    */
    enum class LicenseUse
    {
        free,          // Uso libre: también comercial, sin obligaciones (CC0, dominio público, Unlicense, MIT, GPL de plugins...)
        attribution,   // Libre citando al autor (CC-BY)
        conditions,    // Con condiciones (comparte igual, no redistribuir las muestras, uso no comercial de la librería...)
        unknown        // Contenido añadido por el usuario: licencia desconocida
    };

    const char* licenseUseLabel (LicenseUse use) noexcept;        // texto corto (insignia), UTF-8
    const char* licenseUseExplanation (LicenseUse use) noexcept;  // una frase, UTF-8

    enum class ContentKind
    {
        sampleRepository,   // repositorio de GitHub con muestras SFZ (zip de codeload en un commit fijo)
        soundFontFile,      // archivo .sf2 suelto
        pluginArchive,      // zip con plugins VST3
        sampleArchive       // zip con instrumentos SFZ publicado por el proyecto (huella SHA-256)
    };

    struct ContentItem
    {
        std::string id;              // carpeta de instalación, estable
        std::string name;
        std::string category;        // "Pianos", "Teclados", "Guitarras", "Bajos", "Baterías y percusión", "Cuerdas", "Vientos", "Otros", "Plugins"
        std::string description;
        ContentKind kind = ContentKind::sampleRepository;
        std::string url;             // descarga (vacía en búsquedas de Internet hasta fijar el commit)
        std::string repository;      // "propietario/repositorio" en GitHub (repositorios)
        std::string branch;          // rama de la que se fija el commit (búsquedas de Internet)
        bool fromSearch = false;     // encontrado en Internet: licencia según GitHub, sin revisar a mano
        std::string homepage;        // página del proyecto
        std::string commit;          // sampleRepository: commit esperado (comentario del zip)
        std::string sha256;          // soundFontFile / pluginArchive: huella del archivo descargado
        std::string fileName;        // soundFontFile: nombre del archivo instalado
        std::vector<std::string> extractPrefixes;  // pluginArchive: rutas del zip que se extraen ("" = todo)
        std::uint64_t approxBytes = 0;
        std::string author;
        std::string license;         // nombre de la licencia
        std::string licenseUrl;
        LicenseUse use = LicenseUse::unknown;
        std::string licenseNotes;    // condiciones concretas, en español
        bool recommended = false;    // forma parte del pack recomendado
        std::vector<std::string> aliases;   // otros nombres de carpeta con los que puede aparecer en un proyecto

        // Ajustes del proyecto que se ponen encima al instalar (un zip pequeño con SFZ corregidos o añadidos)
        std::string adjustUrl, adjustSha256;
    };

    /** Catálogo de contenido descargable (verificado a mano: URL, commit o huella, y licencia). */
    const std::vector<ContentItem>& contentCatalog();
    const ContentItem* findContent (std::string_view id);

    /** El contenido que se instala en esa carpeta de la biblioteca, por su identificador o por otro de sus nombres. */
    const ContentItem* findContentForFolder (std::string_view folderName);

    /** Todos los nombres de carpeta de un mismo contenido, empezando por el que se pasa (solo ese si no es del catálogo). */
    std::vector<std::string> equivalentContentIds (std::string_view folderName);

    /** El contenido del catálogo que trae un plugin, por el nombre del plugin («Surge XT», «Dragonfly Hall Reverb»). */
    const ContentItem* findContentForPlugin (std::string_view pluginName);

    /** URL de codeload para un repositorio ("propietario/repositorio") en un commit concreto. */
    std::string codeloadZipUrl (std::string_view repository, std::string_view commit);

    /** true si es "propietario/repositorio" con los caracteres que admite GitHub (sin "..", sin barras extra). */
    bool isValidRepositoryName (std::string_view fullName);

    /** Solo https, salvo el propio equipo (http://127.0.0.1 o http://localhost), que no sale a la red. */
    bool isAllowedDownloadUrl (std::string_view url);

    /** true si es un hash de commit de 40 caracteres hexadecimales. */
    bool isCommitHash (std::string_view text);

    /** Identificador de carpeta seguro (minúsculas, cifras y guiones; máximo 60). */
    std::string makeContentId (std::string_view text);

    /**
        Uso permitido según el identificador SPDX que da GitHub. Orientativo: para muestras,
        las licencias de software (MIT, BSD...) se consideran de uso libre; las GPL, "con condiciones";
        sin licencia o "NOASSERTION", desconocida.
    */
    LicenseUse licenseUseForSpdx (std::string_view spdx);

    /**
        Comentario del zip (GitHub pone ahí el commit del que sale el archivo).
        @param tail  los últimos bytes del archivo (con 65 557 bytes basta siempre).
        @returns     el comentario, o nada si no se encuentra el final del directorio central.
    */
    std::optional<std::string> zipCommentFromTail (const std::uint8_t* tail, std::size_t size);

    /**
        Ruta relativa segura para extraer una entrada de un zip: quita la carpeta
        raíz si stripTopFolder es true, normaliza las barras y rechaza rutas
        absolutas, con unidad o con "..". Devuelve vacío si hay que saltarla.
    */
    std::string safeRelativePath (std::string_view entryName, bool stripTopFolder);

    /**
        Dónde se extrae una entrada del zip de un contenido (ruta relativa a su carpeta
        de instalación) o vacío si no se extrae: repositorios sin la carpeta raíz,
        plugins solo desde su carpeta .vst3 (o todo, según extractPrefixes).
    */
    std::string archiveTargetPath (const ContentItem& item, std::string_view entryName);

    /** "73 MB", "1,2 GB" (formato español). */
    std::string formatBytes (std::uint64_t bytes);

    /** Texto de atribución listo para copiar en la descripción de una canción. */
    std::string attributionText (const ContentItem& item);
}
