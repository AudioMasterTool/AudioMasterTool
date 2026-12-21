#pragma once

#include <juce_core/juce_core.h>

#include <functional>
#include <vector>

namespace amt::separation
{
    /**
        Modelos de separación que se pueden descargar (HT-Demucs de Meta exportado a ONNX por
        StemSplitio en Hugging Face, licencia MIT). Se fija el commit que haya en ese momento
        y se comprueba la huella SHA-256 que publica Hugging Face para cada archivo: si no
        coincide, no se guarda.
    */
    struct ModelInfo
    {
        juce::String id;                        // carpeta y clave de los ajustes
        const char* name;                       // UTF-8, para la interfaz
        const char* description;                // UTF-8, para la interfaz
        juce::String repository;                // usuario/repositorio en Hugging Face
        std::vector<juce::StringArray> files;   // un archivo por elemento (nombres preferidos, en orden)
        int stems = 4;                          // pistas que da cada archivo
        juce::String commit;                    // versión fijada del repositorio (40 cifras hexadecimales)
    };

    /** Huella y tamaño fijados de un archivo de modelo (lo único que se acepta al descargarlo). */
    struct PinnedFile
    {
        const char* name;
        const char* sha256;
        juce::int64 size;
    };

    /** Huella fijada de un archivo del modelo (nullptr si no está en la lista). */
    const PinnedFile* pinnedFile (const ModelInfo& model, const juce::String& fileName);

    /** Todos los modelos, en el orden en que se ofrecen (el primero es el de siempre). */
    const std::vector<ModelInfo>& modelCatalog();
    const ModelInfo* findModel (const juce::String& id);
    const ModelInfo& defaultModel();

    juce::File modelsFolder (const ModelInfo& model);

    /** Archivos del modelo instalado, en su orden; vacío si no está (o le falta algo). */
    std::vector<juce::File> installedModelFiles (const ModelInfo& model);
    /** Lo mismo, mirando en otra carpeta (pruebas). Entiende también el marcador antiguo de un solo archivo. */
    std::vector<juce::File> installedModelFiles (const ModelInfo& model, const juce::File& folder);
    bool isInstalled (const ModelInfo& model);

    /** Datos del modelo instalado (archivos, tamaño, commit) para mostrar. */
    juce::String installedModelDescription (const ModelInfo& model);

    /**
        Descarga el modelo (bloquea: hilo de trabajo). progress (0..1, texto) devuelve false
        para cancelar. Los archivos que ya estén bien descargados no se vuelven a bajar.
        Devuelve el error o vacío.
    */
    juce::String downloadModel (const ModelInfo& model, const std::function<bool (double, const juce::String&)>& progress,
                                const juce::String& server = "https://huggingface.co");

    /** Borra el modelo instalado. */
    bool removeModel (const ModelInfo& model);
}
