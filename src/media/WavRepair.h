#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

namespace amt::media
{
    /** Resultado de reparar la cabecera de un WAV. */
    enum class WavRepair
    {
        notWav,       // no es un RIFF/RF64 WAVE (o no se encuentra el bloque de datos)
        alreadyOk,    // los tamaños de la cabecera ya coinciden con el archivo
        repaired,     // se han corregido los tamaños
        failed        // no se pudo leer o escribir el archivo
    };

    /**
        Corrige los tamaños de la cabecera de un WAV que se quedó a medias (el programa se cerró
        mientras grababa): el tamaño del bloque de datos pasa a ser lo que hay de verdad en el
        archivo (en tramas completas) y el del RIFF, lo que corresponde.

        Entiende RIFF y RF64 (ds64). Solo toca el bloque «data», que tiene que ser el último del
        archivo (así los escribe el programa); los datos de audio no se modifican.
    */
    WavRepair repairWavLength (const std::filesystem::path& file);

    /** Lo mismo sobre bytes en memoria (para las pruebas). Cambia 'bytes' si hace falta. */
    WavRepair repairWavLength (std::string& bytes);
}
