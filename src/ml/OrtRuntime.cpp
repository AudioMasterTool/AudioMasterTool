#include "ml/OrtRuntime.h"
#include "i18n/I18n.h"


namespace amt::ml
{
#if AMT_HAS_ONNXRUNTIME
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

        struct Loader
        {
            juce::DynamicLibrary directML;   // antes que onnxruntime: así Windows ya no busca el de System32
            juce::DynamicLibrary library;
            Runtime rt;

            Loader()
            {
                const auto exeFolder = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory();
               #if JUCE_WINDOWS
                // onnxruntime.dll carga DirectML.dll por su nombre al usar la tarjeta. Si ya hay un
                // módulo con ese nombre cargado, Windows usa ese: se carga primero el de la versión
                // que exige ONNX Runtime 1.22 (1.15.4), por su ruta completa.
                const auto dml = exeFolder.getChildFile ("DirectML.dll");
                rt.bundledDirectML = dml.existsAsFile() && directML.open (dml.getFullPathName());
               #endif
               #if JUCE_WINDOWS
                const juce::String name ("onnxruntime.dll");
               #elif JUCE_MAC
                const juce::String name ("libonnxruntime.dylib");
               #else
                const juce::String name ("libonnxruntime.so");
               #endif
                juce::StringArray candidates { exeFolder.getChildFile (name).getFullPathName() };
                const auto custom = juce::SystemStats::getEnvironmentVariable ("AMT_ONNXRUNTIME", {});
                if (custom.isNotEmpty())
                    candidates.insert (0, custom);
                bool opened = false;
                for (const auto& c : candidates)
                    if (juce::File::isAbsolutePath (c) && juce::File (c).existsAsFile() && library.open (c))
                    {
                        opened = true;
                        break;
                    }
                if (! opened)
                {
                    rt.error = u ("No se encuentra ") + name + u (" junto al programa.");
                    return;
                }
                using GetApiBase = const OrtApiBase* (ORT_API_CALL*) ();
                auto getBase = reinterpret_cast<GetApiBase> (library.getFunction ("OrtGetApiBase"));
                const OrtApiBase* base = getBase != nullptr ? getBase() : nullptr;
                rt.api = base != nullptr ? base->GetApi (ORT_API_VERSION) : nullptr;
                if (rt.api == nullptr)
                {
                    rt.error = u ("La versión de ONNX Runtime no es compatible.");
                    return;
                }
                rt.version = base->GetVersionString();
                Ort::InitApi (rt.api);
                rt.appendDml = reinterpret_cast<Runtime::DmlAppend> (library.getFunction ("OrtSessionOptionsAppendExecutionProvider_DML"));
            }
        };

        Loader& loader()
        {
            static Loader instance;   // inicialización a prueba de hilos (C++11)
            return instance;
        }
    }

    const Runtime& runtime()
    {
        return loader().rt;
    }

    Ort::Env& environment()
    {
        jassert (runtime().api != nullptr);
        static Ort::Env env (ORT_LOGGING_LEVEL_ERROR, "AudioMasterTool");
        return env;
    }

    juce::String runtimeStatus (bool& available)
    {
        const auto& rt = runtime();
        available = rt.api != nullptr;
        if (! available)
            return rt.error;
        juce::String text = juce::String ("ONNX Runtime ") + rt.version;
        if (rt.appendDml != nullptr)
            text << (rt.bundledDirectML ? juce::String::fromUTF8 (amt::i18n::tr (" (DirectML 1.15.4 incluido)")) : juce::String::fromUTF8 (amt::i18n::tr (" (DirectML de Windows)")));
        return text;
    }
#else
    juce::String runtimeStatus (bool& available)
    {
        available = false;
        return juce::String::fromUTF8 (amt::i18n::tr ("La IA no está disponible en este sistema (falta ONNX Runtime)."));
    }
#endif
}
