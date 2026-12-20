#include "separation/ModelStore.h"
#include "i18n/I18n.h"

#include "library/ContentCatalog.h"

#include <juce_cryptography/juce_cryptography.h>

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

        juce::File markerFile() { return modelsFolder().getChildFile ("modelo.json"); }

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

    juce::File modelsFolder()
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("AudioMasterTool").getChildFile ("Modelos").getChildFile ("htdemucs");
    }

    juce::File installedModel()
    {
        const auto marker = juce::JSON::parse (markerFile());
        const auto name = marker.getProperty ("file", {}).toString();
        if (! isSafeFileName (name))
            return {};
        const auto f = modelsFolder().getChildFile (name);
        if (! f.existsAsFile() || f.getSize() != static_cast<juce::int64> (marker.getProperty ("size", 0)))
            return {};
        return f;
    }

    juce::String installedModelDescription()
    {
        const auto f = installedModel();
        if (f == juce::File())
            return {};
        const auto marker = juce::JSON::parse (markerFile());
        return f.getFileName() + u ("  ·  ") + juce::File::descriptionOfSizeInBytes (f.getSize())
             + u ("  ·  ") + marker.getProperty ("repository", {}).toString()
             + " @ " + marker.getProperty ("commit", {}).toString().substring (0, 10);
    }

    bool removeModel()
    {
        return modelsFolder().deleteRecursively();
    }

    juce::String downloadModel (const ModelSource& source, const std::function<bool (double, const juce::String&)>& progress)
    {
        if (! isRepositoryName (source.repository) || ! allowed (source.server + "/"))
            return u ("Origen del modelo no válido.");

        auto report = [&progress] (double p, const juce::String& text) { return ! progress || progress (p, text); };
        if (! report (-1.0, u ("Consultando Hugging Face...")))
            return u ("Cancelado.");

        // 1. Commit actual y huellas de los archivos
        int status = 0;
        juce::String body;
        {
            const juce::URL api (source.server + "/api/models/" + source.repository + "?blobs=true");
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

        juce::String fileName, sha256;
        juce::int64 size = 0;
        if (const auto* siblings = info.getProperty ("siblings", {}).getArray())
        {
            for (const auto& wanted : source.preferredFiles)
            {
                for (const auto& s : *siblings)
                {
                    if (s.getProperty ("rfilename", {}).toString() != wanted)
                        continue;
                    const auto lfs = s.getProperty ("lfs", {});
                    const auto hash = lfs.getProperty ("sha256", lfs.getProperty ("oid", {})).toString().fromLastOccurrenceOf (":", false, false);
                    const auto bytes = static_cast<juce::int64> (lfs.getProperty ("size", s.getProperty ("size", 0)));
                    if (isHex (hash, 64) && bytes > 0)
                    {
                        fileName = wanted;
                        sha256 = hash.toLowerCase();
                        size = bytes;
                    }
                }
                if (fileName.isNotEmpty())
                    break;
            }
        }
        if (! isSafeFileName (fileName))
            return u ("No se encontró el modelo (con su huella SHA-256) en el repositorio.");
        if (size > maxModelBytes)
            return u ("El modelo es mayor de lo esperado; no se descarga.");

        const auto folder = modelsFolder();
        if (! folder.createDirectory())
            return u ("No se puede crear la carpeta ") + folder.getFullPathName();
        const auto spaceNeeded = size + 64ll * 1024 * 1024;
        if (folder.getBytesFreeOnVolume() > 0 && folder.getBytesFreeOnVolume() < spaceNeeded)
            return u ("No hay espacio suficiente en el disco (hacen falta ") + juce::File::descriptionOfSizeInBytes (spaceNeeded) + ").";

        // 2. Descarga del commit fijado
        const auto url = source.server + "/" + source.repository + "/resolve/" + commit + "/" + fileName;
        if (! allowed (url))
            return u ("Dirección de descarga no válida.");
        const auto part = folder.getChildFile (fileName + ".part");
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
                if (done > size)
                {
                    part.deleteFile();
                    return u ("La descarga es mayor de lo anunciado; se ha detenido por seguridad.");
                }
                if (! report (static_cast<double> (done) / static_cast<double> (size),
                              u ("Descargando ") + juce::File::descriptionOfSizeInBytes (done) + " / " + juce::File::descriptionOfSizeInBytes (size)))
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
        if (! report (1.0, u ("Comprobando la huella SHA-256...")))
        {
            part.deleteFile();
            return u ("Cancelado.");
        }
        if (part.getSize() != size)
        {
            part.deleteFile();
            return u ("La descarga está incompleta.");
        }
        {
            juce::FileInputStream in (part);
            const auto hash = juce::SHA256 (in).toHexString();
            if (! hash.equalsIgnoreCase (sha256))
            {
                part.deleteFile();
                return u ("El archivo descargado no coincide con su huella SHA-256. No se ha guardado.");
            }
        }

        // 4. Instalación
        for (const auto& f : folder.findChildFiles (juce::File::findFiles, false, "*.onnx"))
            f.deleteFile();
        const auto target = folder.getChildFile (fileName);
        if (! part.moveFileTo (target))
            return u ("No se pudo guardar el modelo.");
        auto* marker = new juce::DynamicObject();
        marker->setProperty ("repository", source.repository);
        marker->setProperty ("commit", commit);
        marker->setProperty ("file", fileName);
        marker->setProperty ("sha256", sha256);
        marker->setProperty ("size", size);
        if (! markerFile().replaceWithText (juce::JSON::toString (juce::var (marker))))
            return u ("No se pudo guardar la información del modelo.");
        return {};
    }
}
