#pragma once

#include <functional>
#include <string>

namespace amt::convert
{
    /** Qué hacer si el archivo de salida ya existe. */
    enum class ConflictPolicy
    {
        rename,     // "nombre (1).ext", "nombre (2).ext"...
        overwrite,
        skip
    };

    struct NamingResult
    {
        enum class Kind
        {
            use,      // usar fileName
            skip,     // ya existe y la política es omitir
            failed    // no se encontró un nombre libre
        };

        Kind kind = Kind::failed;
        std::string fileName;
        bool replacesExisting = false;   // true si se sobrescribirá un archivo existente
    };

    /**
        Elige el nombre del archivo de salida.

        @param existsOnDisk   true si ya hay un archivo con ese nombre en la carpeta de destino.
        @param mustAvoid      true si el nombre no se puede usar nunca: es el propio archivo de
                              origen o ya lo ha reservado otro archivo del mismo lote. En ese caso
                              se renombra siempre, sea cual sea la política.
    */
    NamingResult chooseOutputName (const std::string& stem,
                                   const std::string& extensionWithDot,
                                   ConflictPolicy policy,
                                   const std::function<bool (const std::string&)>& existsOnDisk,
                                   const std::function<bool (const std::string&)>& mustAvoid);

    /** "stem (n).ext" */
    std::string numberedFileName (const std::string& stem, const std::string& extensionWithDot, int n);

    constexpr int maxRenameAttempts = 9999;
}
