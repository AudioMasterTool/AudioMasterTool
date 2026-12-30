#pragma once

#include <juce_core/juce_core.h>

#include <functional>
#include <optional>
#include <vector>

namespace amt::generation
{
    /**
        Modelos de IA que hacen música en el propio equipo: ACE-Step 1.5 (ACE Studio y StepFun, MIT), con el
        motor audio.cpp (Apache 2.0), que usa la tarjeta gráfica con Vulkan (AMD, NVIDIA o Intel).

        Ni el motor ni los modelos van en el programa: se descargan una vez cuando el usuario lo pide, con la
        versión, el tamaño y la huella SHA-256 fijados aquí. El motor es un programa aparte: si falla el
        controlador de la tarjeta, no se cierra AudioMasterTool, y al terminar se libera toda su memoria.
    */
    struct MusicModel
    {
        const char* id;                 // carpeta y clave de los ajustes
        const char* name;
        const char* description;        // UTF-8, para la interfaz
        const char* url;                // archivo en un commit fijo
        const char* fileName;
        const char* sha256;
        juce::int64 size;
        double memoryGb;                // memoria de la tarjeta que conviene tener
        const char* licence;
        const char* page;
        const char* credit;             // para los créditos de la canción
    };

    struct MusicEngineInfo
    {
        const char* name;
        const char* version;
        const char* url;
        const char* sha256;
        juce::int64 size;
        const char* licence;
        const char* page;
    };

    const std::vector<MusicModel>& musicModels();       // el primero es el de por defecto
    const MusicModel* findMusicModel (const juce::String& id);
    const MusicEngineInfo& musicEngine();

    /** Carpeta de los datos de este equipo (no la de los ajustes: son varios GB). */
    juce::File musicFolder (const juce::String& part);

    /** Motor y modelo listos para usarse. */
    struct MusicInstall
    {
        juce::File engine, model;
        const MusicModel* info = nullptr;
    };

    /**
        'root' vacío: lo instalado por el programa, que tiene que ser justo la versión fijada. Con otra carpeta
        (pruebas, o quien quiera usar la suya) basta con que estén los archivos.
    */
    juce::File installedEngine (const juce::File& root = {});
    juce::File installedModel (const MusicModel& model, const juce::File& root = {});
    /** El modelo pedido o, sin id, el mejor de los instalados que quepa en 'memoryBytes' (0: no se sabe). */
    std::optional<MusicInstall> findInstall (const juce::String& id, juce::String& error, const juce::File& root = {}, juce::int64 memoryBytes = 0);

    /** progress (0..1 o -1, texto): devuelve false para cancelar. */
    using StoreProgress = std::function<bool (double, const juce::String&)>;

    /**
        Descarga lo que falte (motor y modelo), lo comprueba y lo instala. Bloquea (hilo de trabajo). Si se
        corta, lo ya bajado del modelo se queda y la próxima vez se sigue desde ahí.
    */
    juce::String installMusicModel (const MusicModel& model, const StoreProgress& progress);

    bool removeMusicModel (const MusicModel& model);
    /** Bytes que ocupa lo instalado (motor, modelos y descargas a medias). */
    juce::int64 musicDiskUse();

    // --- Piezas, para las pruebas ---------------------------------------------------------------------
    /** Descarga con continuación en '<target>.part' y comprobación. */
    juce::String downloadPinned (const juce::String& url, const juce::String& sha256, juce::int64 size, const juce::File& target, const StoreProgress& progress);
    juce::String unpackEngine (const juce::File& zip, const juce::File& target);
    juce::String engineFileName();
}
