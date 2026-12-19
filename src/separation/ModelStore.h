#pragma once

#include <juce_core/juce_core.h>

#include <functional>

namespace amt::separation
{
    /**
        Descarga y guarda el modelo HT-Demucs en ONNX (Hugging Face, StemSplitio/htdemucs-onnx,
        licencia MIT). Se fija el commit que haya en ese momento y se comprueba la huella
        SHA-256 que publica Hugging Face para el archivo: si no coincide, no se guarda.
    */
    struct ModelSource
    {
        juce::String server = "https://huggingface.co";
        juce::String repository = "StemSplitio/htdemucs-onnx";
        juce::StringArray preferredFiles { "htdemucs_fp16weights.onnx", "htdemucs.onnx" };
    };

    juce::File modelsFolder();

    /** El modelo instalado, o File() si no lo hay. */
    juce::File installedModel();

    /** Datos del modelo instalado (archivo, commit, tamaño) para mostrar. */
    juce::String installedModelDescription();

    /**
        Descarga el modelo (bloquea: hilo de trabajo). progress (0..1, texto) devuelve false
        para cancelar. Devuelve el error o vacío.
    */
    juce::String downloadModel (const ModelSource& source, const std::function<bool (double, const juce::String&)>& progress);

    /** Borra el modelo instalado. */
    bool removeModel();
}
