#pragma once

#include <juce_core/juce_core.h>

#if AMT_HAS_ONNXRUNTIME
 // Todas las unidades que usan la API de C++ de ONNX Runtime tienen que verla igual:
 // se inicializa a mano tras cargar la biblioteca (no se enlaza contra ella).
 #define ORT_API_MANUAL_INIT
 #include <onnxruntime_cxx_api.h>
#endif

namespace amt::ml
{
    /**
        ONNX Runtime cargado en tiempo de ejecución (onnxruntime.dll junto al programa, o la
        ruta de la variable de entorno AMT_ONNXRUNTIME para desarrollo). Se carga una sola
        vez para todo el programa; lo comparten el separador de pistas y el transcriptor.
    */

    /** Texto para mostrar ("ONNX Runtime 1.22.0 (con DirectML)" o el motivo del fallo). */
    juce::String runtimeStatus (bool& available);

#if AMT_HAS_ONNXRUNTIME
    struct Runtime
    {
        const OrtApi* api = nullptr;
        juce::String version, error;
        using DmlAppend = OrtStatus* (ORT_API_CALL*) (OrtSessionOptions*, int);
        DmlAppend appendDml = nullptr;
        /** Windows: true si se cargó el DirectML.dll que va con el programa (1.15.4) y no el del sistema. */
        bool bundledDirectML = false;
    };

    /** Carga la biblioteca la primera vez (a prueba de hilos). */
    const Runtime& runtime();

    /** Entorno compartido de ONNX Runtime. Solo si runtime().api != nullptr. */
    Ort::Env& environment();
#endif
}
