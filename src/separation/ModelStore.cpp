#include "separation/ModelStore.h"
#include "i18n/I18n.h"

#include "library/ContentCatalog.h"

#include <juce_cryptography/juce_cryptography.h>

#include <algorithm>

namespace amt::separation
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }
        constexpr juce::int64 maxModelBytes = 1024ll * 1024 * 1024;

        bool allowed (const juce::String& url)
        {
            return library::isAllowedDownloadUrl (url.toStdString());
        }

        bool isRepositoryName (const juce::String& s)
        {
            return library::isValidRepositoryName (s.toStdString());
        }

        bool isSafeFileName (const juce::String& s)
        {
            return s.isNotEmpty() && s.length() < 120 && s.containsOnly ("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-.")
                && ! s.startsWithChar ('.') && s.endsWithIgnoreCase (".onnx");
        }

        bool isHex (const juce::String& s, int length)
        {
            return s.length() == length && s.toLowerCase().containsOnly ("0123456789abcdef");
        }
    }

    const std::vector<ModelInfo>& modelCatalog()
    {
        static const std::vector<ModelInfo> catalog {
            { "htdemucs", "HT-Demucs (4 pistas)",
              "Batería, bajo, voz y otros. El más rápido y el que había hasta ahora.",
              "StemSplitio/htdemucs-onnx", { { "htdemucs_fp16weights.onnx", "htdemucs.onnx" } }, 4 },
            { "htdemucs_ft", "HT-Demucs afinado (4 pistas, mejor calidad)",
              "Cuatro especialistas, uno por pista. Según sus autores, tarda unas cuatro veces más y puede que separe algo mejor. Ocupa cuatro veces más.",
              "StemSplitio/htdemucs-ft-onnx",
              { { "htdemucs_ft_drums_fp16weights.onnx", "htdemucs_ft_drums.onnx" },
                { "htdemucs_ft_bass_fp16weights.onnx", "htdemucs_ft_bass.onnx" },
                { "htdemucs_ft_other_fp16weights.onnx", "htdemucs_ft_other.onnx" },
                { "htdemucs_ft_vocals_fp16weights.onnx", "htdemucs_ft_vocals.onnx" } }, 4 },
            { "htdemucs_6s", "HT-Demucs de 6 pistas (con guitarra y piano)",
              "Además de batería, bajo, voz y otros, separa la guitarra y el piano. Sus autores avisan de que la guitarra sale aceptable, pero el piano todavía no funciona bien (se cuela mucho de lo demás).",
              "StemSplitio/htdemucs-6s-onnx", { { "htdemucs_6s_fp16weights.onnx", "htdemucs_6s.onnx" } }, 6 },
        };
        return catalog;
    }

    const ModelInfo* findModel (const juce::String& id)
    {
        for (const auto& m : modelCatalog())
            if (m.id == id)
                return &m;
        return nullptr;
    }

    const ModelInfo& defaultModel()
    {
        return modelCatalog().front();
    }

    juce::File modelsFolder (const ModelInfo& model)
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("AudioMasterTool").getChildFile ("Modelos").getChildFile (model.id);
    }

    namespace
    {
        juce::File markerFile (const ModelInfo& model) { return modelsFolder (model).getChildFile ("modelo.json"); }

        struct InstalledFile { juce::String name; juce::int64 size = 0; };

        /** Lo que dice el marcador (también el formato antiguo, de un solo archivo). */
        std::vector<InstalledFile> markerFiles (const juce::var& marker)
        {
            std::vector<InstalledFile> files;
            if (const auto* list = marker.getProperty ("files", {}).getArray())
            {
                for (const auto& f : *list)
                    files.push_back ({ f.getProperty ("file", {}).toString(), static_cast<juce::int64> (f.getProperty ("size", 0)) });
            }
            else if (marker.hasProperty ("file"))
            {
                files.push_back ({ marker.getProperty ("file", {}).toString(), static_cast<juce::int64> (marker.getProperty ("size", 0)) });
            }
            return files;
        }
    }

    std::vector<juce::File> installedModelFiles (const ModelInfo& model)
    {
        return installedModelFiles (model, modelsFolder (model));
    }

    std::vector<juce::File> installedModelFiles (const ModelInfo& model, const juce::File& folder)
    {
        const auto marker = juce::JSON::parse (folder.getChildFile ("modelo.json"));
        const auto files = markerFiles (marker);
        if (files.size() != model.files.size())
            return {};
        std::vector<juce::File> out;
        for (const auto& f : files)
        {
            if (! isSafeFileName (f.name))
                return {};
            const auto file = folder.getChildFile (f.name);
            if (! file.existsAsFile() || file.getSize() != f.size)
                return {};
            out.push_back (file);
        }
        return out;
    }

    bool isInstalled (const ModelInfo& model)
    {
        return ! installedModelFiles (model).empty();
    }

    juce::String installedModelDescription (const ModelInfo& model)
    {
        const auto files = installedModelFiles (model);
        if (files.empty())
            return {};
        juce::int64 total = 0;
        for (const auto& f : files)
            total += f.getSize();
        const auto marker = juce::JSON::parse (markerFile (model));
        const auto names = files.size() == 1 ? files.front().getFileName() : juce::String (static_cast<int> (files.size())) + u (" archivos");
        return names + u ("  ·  ") + juce::File::descriptionOfSizeInBytes (total)
             + u ("  ·  ") + marker.getProperty ("repository", {}).toString()
             + " @ " + marker.getProperty ("commit", {}).toString().substring (0, 10);
    }

    bool removeModel (const ModelInfo& model)
    {
        return modelsFolder (model).deleteRecursively();
    }

    juce::String downloadModel (const ModelInfo& model, const std::function<bool (double, const juce::String&)>& progress,
                                const juce::String& server)
    {
        if (! isRepositoryName (model.repository) || ! allowed (server + "/"))
            return u ("Origen del modelo no válido.");

        auto report = [&progress] (double p, const juce::String& text) { return ! progress || progress (p, text); };
        if (! report (-1.0, u ("Consultando Hugging Face...")))
            return u ("Cancelado.");

        // 1. Commit actual y huellas de los archivos
        int status = 0;
        juce::String body;
        {
            const juce::URL api (server + "/api/models/" + model.repository + "?blobs=true");
            auto in = api.createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                                                 .withConnectionTimeoutMs (20000)
                                                 .withNumRedirectsToFollow (5)
                                                 .withStatusCode (&status)
                                                 .withExtraHeaders ("User-Agent: AudioMasterTool\r\n"));
            if (in == nullptr || status != 200)
                return status == 0 ? u ("No se pudo conectar con Hugging Face.")
                                   : u ("Hugging Face respondió con el código ") + juce::String (status) + ".";
            body = in->readEntireStreamAsString();
        }
        const auto info = juce::JSON::parse (body);
        const auto commit = info.getProperty ("sha", {}).toString();
        if (! isHex (commit, 40))
            return u ("Respuesta de Hugging Face no válida.");

        struct Wanted { juce::String fileName, sha256; juce::int64 size = 0; };
        std::vector<Wanted> wanted;
        const auto* siblings = info.getProperty ("siblings", {}).getArray();
        for (const auto& choices : model.files)
        {
            Wanted w;
            for (const auto& name : choices)
            {
                if (siblings == nullptr)
                    break;
                for (const auto& s : *siblings)
                {
                    if (s.getProperty ("rfilename", {}).toString() != name)
                        continue;
                    const auto lfs = s.getProperty ("lfs", {});
                    const auto hash = lfs.getProperty ("sha256", lfs.getProperty ("oid", {})).toString().fromLastOccurrenceOf (":", false, false);
                    const auto bytes = static_cast<juce::int64> (lfs.getProperty ("size", s.getProperty ("size", 0)));
                    if (isHex (hash, 64) && bytes > 0)
                        w = { name, hash.toLowerCase(), bytes };
                }
                if (w.fileName.isNotEmpty())
                    break;
            }
            if (! isSafeFileName (w.fileName))
                return u ("No se encontró el modelo (con su huella SHA-256) en el repositorio.");
            if (w.size > maxModelBytes)
                return u ("El modelo es mayor de lo esperado; no se descarga.");
            wanted.push_back (w);
        }

        const auto folder = modelsFolder (model);
        if (! folder.createDirectory())
            return u ("No se puede crear la carpeta ") + folder.getFullPathName();

        auto matches = [] (const juce::File& f, const Wanted& w)
        {
            if (! f.existsAsFile() || f.getSize() != w.size)
                return false;
            juce::FileInputStream in (f);
            return in.openedOk() && juce::SHA256 (in).toHexString().equalsIgnoreCase (w.sha256);
        };

        juce::int64 total = 0, needed = 0;
        for (const auto& w : wanted)
        {
            total += w.size;
            if (! folder.getChildFile (w.fileName).existsAsFile())
                needed += w.size;
        }
        const auto spaceNeeded = needed + 64ll * 1024 * 1024;
        if (folder.getBytesFreeOnVolume() > 0 && folder.getBytesFreeOnVolume() < spaceNeeded)
            return u ("No hay espacio suficiente en el disco (hacen falta ") + juce::File::descriptionOfSizeInBytes (spaceNeeded) + ").";

        // 2. Descarga de cada archivo del commit fijado (los que ya están bien se dejan)
        juce::int64 before = 0;
        for (size_t index = 0; index < wanted.size(); ++index)
        {
            const auto& w = wanted[index];
            const auto target = folder.getChildFile (w.fileName);
            const juce::String counter = wanted.size() > 1 ? " (" + juce::String (static_cast<int> (index + 1)) + "/" + juce::String (static_cast<int> (wanted.size())) + ")" : juce::String();
            if (! report (static_cast<double> (before) / static_cast<double> (total), u ("Comprobando la huella SHA-256...") + counter))
                return u ("Cancelado.");
            if (matches (target, w))
            {
                before += w.size;
                continue;
            }

            const auto url = server + "/" + model.repository + "/resolve/" + commit + "/" + w.fileName;
            if (! allowed (url))
                return u ("Dirección de descarga no válida.");
            const auto part = folder.getChildFile (w.fileName + ".part");
            {
                status = 0;
                auto in = juce::URL (url).createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                                                                 .withConnectionTimeoutMs (30000)
                                                                 .withNumRedirectsToFollow (10)
                                                                 .withStatusCode (&status)
                                                                 .withExtraHeaders ("User-Agent: AudioMasterTool\r\n"));
                if (in == nullptr || status != 200)
                    return u ("No se pudo descargar el modelo (código ") + juce::String (status) + ").";
                part.deleteFile();
                juce::FileOutputStream out (part);
                if (! out.openedOk())
                    return u ("No se puede escribir en ") + part.getFullPathName();
                juce::HeapBlock<char> buffer (1 << 18);
                juce::int64 done = 0;
                while (! in->isExhausted())
                {
                    const int n = in->read (buffer.get(), 1 << 18);
                    if (n < 0)
                        return u ("Error de red durante la descarga.");
                    if (n == 0)
                    {
                        if (in->isExhausted())
                            break;
                        juce::Thread::sleep (5);
                        continue;
                    }
                    if (! out.write (buffer.get(), static_cast<size_t> (n)))
                    {
                        out.flush();
                        part.deleteFile();
                        return u ("No se pudo escribir la descarga (¿disco lleno?).");
                    }
                    done += n;
                    if (done > w.size)
                    {
                        part.deleteFile();
                        return u ("La descarga es mayor de lo anunciado; se ha detenido por seguridad.");
                    }
                    if (! report (static_cast<double> (before + done) / static_cast<double> (total),
                                  u ("Descargando ") + juce::File::descriptionOfSizeInBytes (before + done) + " / "
                                      + juce::File::descriptionOfSizeInBytes (total) + counter))
                    {
                        out.flush();
                        part.deleteFile();
                        return u ("Cancelado.");
                    }
                }
                out.flush();
                if (out.getStatus().failed())
                {
                    part.deleteFile();
                    return u ("Error al escribir la descarga.");
                }
            }

            // 3. Comprobación
            if (! report (static_cast<double> (before + w.size) / static_cast<double> (total), u ("Comprobando la huella SHA-256...") + counter))
            {
                part.deleteFile();
                return u ("Cancelado.");
            }
            if (part.getSize() != w.size)
            {
                part.deleteFile();
                return u ("La descarga está incompleta.");
            }
            {
                juce::FileInputStream in (part);
                const auto hash = juce::SHA256 (in).toHexString();
                if (! hash.equalsIgnoreCase (w.sha256))
                {
                    part.deleteFile();
                    return u ("El archivo descargado no coincide con su huella SHA-256. No se ha guardado.");
                }
            }
            target.deleteFile();
            if (! part.moveFileTo (target))
                return u ("No se pudo guardar el modelo.");
            before += w.size;
        }

        // 4. Instalación: solo quedan los archivos de este modelo y su marcador
        for (const auto& f : folder.findChildFiles (juce::File::findFiles, false, "*.onnx"))
            if (std::none_of (wanted.begin(), wanted.end(), [&f] (const Wanted& w) { return w.fileName == f.getFileName(); }))
                f.deleteFile();
        auto* marker = new juce::DynamicObject();
        marker->setProperty ("repository", model.repository);
        marker->setProperty ("commit", commit);
        juce::Array<juce::var> files;
        for (const auto& w : wanted)
        {
            auto* f = new juce::DynamicObject();
            f->setProperty ("file", w.fileName);
            f->setProperty ("sha256", w.sha256);
            f->setProperty ("size", w.size);
            files.add (juce::var (f));
        }
        marker->setProperty ("files", files);
        if (! markerFile (model).replaceWithText (juce::JSON::toString (juce::var (marker))))
            return u ("No se pudo guardar la información del modelo.");
        return {};
    }
}
