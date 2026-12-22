#pragma once

#include <map>
#include <string>
#include <utility>
#include <vector>

/**
    Lectura de archivos SFZ con el mismo analizador que usa el reproductor (sfizz), para
    saber qué zonas tiene un instrumento, en qué teclas suena cada una y qué le falta.
    Sin JUCE. Todas las rutas van en UTF-8.
*/
namespace amt::sfzfile
{
    /** Una región del archivo, con las teclas en las que suena de verdad (note_offset incluido). */
    struct Zone
    {
        std::string sample;             // ruta relativa a la carpeta del SFZ, o generador ("*sine")
        std::string label;              // region_label, group_label o master_label, si hay
        std::string articulation;       // tecla de articulación (sw_last...) que la activa, si hay
        int low  = 0;
        int high = 127;
        int root = 60;
        bool onKeyboard = true;         // false: no la dispara ninguna tecla (hikey=-1)
        bool rootFromSample = false;    // pitch_keycenter=sample
        bool available = true;          // la muestra existe (o es un generador)
        int  keyOffset = 0;             // note_offset + 12 * octave_offset vigentes
        int  transpose = 0;             // transposición que ya lleva la zona
        std::vector<std::pair<std::string, int>> crossfades;    // xfin_lokey, xfout_hikey... tal como las escribe el archivo
    };

    struct Block
    {
        std::string header;
        std::vector<std::pair<std::string, std::string>> opcodes;
    };

    struct Document
    {
        std::vector<Block> blocks;          // con #include y #define ya resueltos
        std::vector<Zone> zones;            // una por <region>, en orden
        std::vector<std::string> includes;  // archivos incluidos (rutas completas)
        std::vector<std::string> missingIncludes;

        int  availableZones() const;
        /** Muestras que no están en el disco, sin repetir y en orden de aparición. */
        std::vector<std::string> missingSamples() const;
    };

    /** Recuerda qué archivos hay en cada carpeta: comprobar miles de muestras así es rápido. */
    class FileCache
    {
    public:
        bool exists (const std::string& path);

    private:
        std::map<std::string, std::vector<std::string>> folders;    // carpeta -> nombres en minúsculas, ordenados
    };

    /**
        Definiciones ($nombre -> valor, sin el '$') que un banco de ARIA (*.bank.xml, junto al SFZ o
        hasta dos carpetas por encima) da a sus archivos. Hay bibliotecas cuya carpeta de muestras
        solo está escrita ahí.
    */
    std::map<std::string, std::string> bankDefinitions (const std::string& sfzPath);

    /** Lee un SFZ (con las definiciones de su banco, si hay). Devuelve false si no se puede abrir. */
    bool read (const std::string& path, Document& document, FileCache& cache);

    /** Ruta normalizada para comparar archivos (separador '/', sin '..', minúsculas ASCII). */
    std::string comparablePath (const std::string& path);

    /** Número de nota de un valor SFZ ("60", "c4", "f#3", "bb2"); -1 si no lo es. Do central = 60 = c4. */
    int noteFromText (const std::string& text);

    // -------------------------------------------------------------------------
    // Teclas cambiadas por el usuario
    // -------------------------------------------------------------------------
    /** Teclas nuevas de una zona. La muestra sirve para comprobar que el SFZ no ha cambiado desde entonces. */
    struct KeyChange
    {
        int zone = 0;
        std::string sample;
        int low  = 0;
        int high = 127;
        int root = 60;
        bool keepRoot = false;          // no se toca la nota original (sigue la del archivo)
        bool onKeyboard = true;
        int  transpose = 0;             // semitonos que se suman (para mover sin cambiar el tono si keepRoot)
    };

    /** Aplica los cambios a las zonas del documento. Devuelve cuántos encajan. */
    int applyChanges (Document& document, const std::vector<KeyChange>& changes);

    /** Texto SFZ completo con los cambios (los que no encajan se ignoran). */
    std::string textWithChanges (const Document& original, const std::vector<KeyChange>& changes);

    /** Lo que el usuario ve como un sonido: las zonas (capas, repeticiones, micrófonos) que comparten teclas. */
    struct Sound
    {
        std::string name;
        std::string articulation;
        std::vector<int> zones;
        int low = 0, high = 127, root = 60;
        bool onKeyboard = true, rootFromSample = false;
    };

    /** Agrupa las zonas con muestra, ordenadas por tecla. */
    std::vector<Sound> groupSounds (const Document& document);

    /** Archivo donde se guardan los cambios de un SFZ (a su lado; el original no se toca). */
    std::string changesFileFor (const std::string& sfzPath);

    std::string changesToText (const std::vector<KeyChange>& changes);
    /** false si el texto no es un archivo de cambios válido. */
    bool changesFromText (const std::string& text, std::vector<KeyChange>& changes);

    /** Cambios guardados de un SFZ; vacío si no hay o no se entienden. */
    std::vector<KeyChange> loadChanges (const std::string& sfzPath);
}
