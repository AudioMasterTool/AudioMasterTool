#include "generation/MusicModelStore.h"
#include "i18n/I18n.h"

#include "library/ContentCatalog.h"

#include <juce_cryptography/juce_cryptography.h>

#include <algorithm>
#include <memory>

namespace amt::generation
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }
        constexpr const char* engineFolderName = "motor";
        constexpr juce::int64 spareSpace = 512ll * 1024 * 1024;
        constexpr juce::int64 maxUnpackedEngine = 600ll * 1024 * 1024;

        juce::File engineFolder (const juce::File& root) { return root.getChildFile (engineFolderName); }
        juce::File markerIn (const juce::File& folder) { return folder.getChildFile ("instalado.json"); }

        bool markerSays (const juce::File& folder, const char* sha256)
        {
            return juce::JSON::parse (markerIn (folder)).getProperty ("sha256", {}).toString() == sha256;
        }

        juce::String writeMarker (const juce::File& folder, const juce::String& name, const juce::String& url, const juce::String& sha256, const juce::String& licence)
        {
            auto* o = new juce::DynamicObject();
            const juce::var json (o);
            o->setProperty ("name", name);
            o->setProperty ("source", url);
            o->setProperty ("sha256", sha256);
            o->setProperty ("licence", licence);
            o->setProperty ("installed", juce::Time::getCurrentTime().toISO8601 (true));
            return markerIn (folder).replaceWithText (juce::JSON::toString (json)) ? juce::String() : u ("No se puede escribir en ") + folder.getFullPathName();
        }

        /** Lee para calcular la huella y va diciendo cuánto lleva; se corta si se cancela. */
        class HashingInput final : public juce::InputStream
        {
        public:
            HashingInput (const juce::File& f, std::function<bool (double)> r) : in (f), report (std::move (r)) {}
            bool openedOk() const { return in.openedOk(); }
            bool wasCancelled() const noexcept { return cancelled; }
            juce::int64 getTotalLength() override { return in.getTotalLength(); }
            juce::int64 getPosition() override { return in.getPosition(); }
            bool setPosition (juce::int64 p) override { return in.setPosition (p); }
            bool isExhausted() override { return cancelled || in.isExhausted(); }
            int read (void* data, int bytes) override
            {
                if (cancelled)
                    return 0;
                const int n = in.read (data, bytes);
                since += n;
                if (since >= (32 << 20))
                {
                    since = 0;
                    cancelled = ! report (static_cast<double> (in.getPosition()) / static_cast<double> (std::max<juce::int64> (1, in.getTotalLength())));
                }
                return n;
            }

        private:
            juce::FileInputStream in;
            std::function<bool (double)> report;
            int since = 0;
            bool cancelled = false;
        };
    }

    // =====================================================================================
    const std::vector<MusicModel>& musicModels()
    {
        // Commit, tamaño y huella (Git LFS) de cada archivo en Hugging Face, comprobados el 28-12-2026.
        // Para cambiar de versión hay que probarla antes con el motor fijado.
        static const std::vector<MusicModel> models {
            { "ace-step-turbo", "ACE-Step 1.5 Turbo",
              "El normal: rápido y con memoria de sobra en tarjetas de 12 GB o más.",
              "https://huggingface.co/audio-cpp/audio.cpp-gguf/resolve/6f45df32f8fb283e4cfce3d3e1cb7688986fcbe6/ACE-Step1.5-GGUF/turbo/ace-step-1.5-turbo-q8_0.gguf",
              "ace-step-1.5-turbo-q8_0.gguf",
              "1f0015f81c10a1182531e6207c7aeaa060b8cad3470a2f88daa3cb74ed636e63", 6185468096ll, 8.0,
              "MIT", "https://github.com/ace-step/ACE-Step-1.5", "ACE-Step 1.5 (ACE Studio, StepFun)" },
            { "ace-step-xl-turbo", "ACE-Step 1.5 XL Turbo",
              "El grande: según sus autores suena mejor, pero ocupa casi el doble y va justo en tarjetas de 16 GB.",
              "https://huggingface.co/CaptainArni/audio.cpp-gguf/resolve/ac4d11eda6855ddedb16e42632e1a9376bfcfa81/ACE-Step1.5-GGUF/xl-turbo-q8dit/ace-step-1.5-xl-turbo-q8dit.gguf",
              "ace-step-1.5-xl-turbo-q8dit.gguf",
              "60ddf6d4ebec685c89fb451af8a7983aca65c58baa6aa6e5e25d168b4b7613f8", 10710565056ll, 16.0,
              "MIT", "https://github.com/ace-step/ACE-Step-1.5", "ACE-Step 1.5 XL (ACE Studio, StepFun)" },
        };
        return models;
    }

    const MusicModel* findMusicModel (const juce::String& id)
    {
        for (const auto& m : musicModels())
            if (id == m.id)
                return &m;
        return nullptr;
    }

    const MusicEngineInfo& musicEngine()
    {
        // El «portable»: elige las instrucciones del procesador al arrancar. El otro paquete (vulkan.zip) lleva
        // AVX-512 fijo y se cierra (0xC000001D) en los procesadores que no lo tienen, como los Ryzen 5000
        static const MusicEngineInfo engine {
            "audio.cpp", "0.9.9",
            "https://github.com/0xShug0/audio.cpp/releases/download/v0.9.9/audio-v0.9.9-bin-windows-x64-vulkan-portable.zip",
            "99e8a05111441e504b9c3df7a4f8c4a3d79abc3fd2c4ea14e50d09e11718295f", 59411087ll,
            "Apache 2.0", "https://github.com/0xShug0/audio.cpp" };
        return engine;
    }

    juce::String engineFileName()
    {
       #if JUCE_WINDOWS
        return "audiocpp_cli.exe";
       #else
        return "audiocpp_cli";
       #endif
    }

    juce::File musicFolder()
    {
       #if JUCE_WINDOWS
        const auto base = juce::File::getSpecialLocation (juce::File::windowsLocalAppData);
       #else
        const auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
       #endif
        return base.getChildFile ("AudioMasterTool").getChildFile ("Musica IA");
    }

    // =====================================================================================
    juce::File installedEngine (const juce::File& root)
    {
        const bool own = root == juce::File();
        const auto folder = engineFolder (own ? musicFolder() : root);
        const auto exe = folder.getChildFile (engineFileName());
        return exe.existsAsFile() && (! own || markerSays (folder, musicEngine().sha256)) ? exe : juce::File();
    }

    juce::File installedModel (const MusicModel& model, const juce::File& root)
    {
        const bool own = root == juce::File();
        const auto folder = (own ? musicFolder() : root).getChildFile (model.id);
        const auto file = folder.getChildFile (model.fileName);
        return file.existsAsFile() && (! own || (file.getSize() == model.size && markerSays (folder, model.sha256))) ? file : juce::File();
    }

    std::optional<MusicInstall> findInstall (const juce::String& id, juce::String& error, const juce::File& root, juce::int64 memoryBytes)
    {
        const auto* wanted = id.isNotEmpty() ? findMusicModel (id) : nullptr;
        if (id.isNotEmpty() && wanted == nullptr)
        {
            juce::StringArray ids;
            for (const auto& m : musicModels())
                ids.add (m.id);
            error = u ("No existe el modelo «") + id + u ("». Hay: ") + ids.joinIntoString (", ") + ".";
            return std::nullopt;
        }
        MusicInstall found;
        found.engine = installedEngine (root);
        for (const auto& m : musicModels())
        {
            if (wanted != nullptr && wanted != &m)
                continue;
            const auto file = installedModel (m, root);
            if (file == juce::File())
                continue;
            // De los instalados, el último (el mayor) que quepa. 0,5 GB de margen: una tarjeta «de 16» enseña algo menos
            const bool fits = memoryBytes <= 0 || static_cast<double> (memoryBytes) >= (m.memoryGb - 0.5) * 1024.0 * 1024.0 * 1024.0;
            if (found.info == nullptr || wanted != nullptr || fits)
            {
                found.info = &m;
                found.model = file;
            }
        }
        if (found.engine == juce::File() || found.info == nullptr)
        {
            error = (wanted != nullptr ? u ("El modelo «") + wanted->name + u ("» no está instalado. ") : u ("No hay ningún modelo de música instalado. "))
                    + u ("Lo instala el usuario en el programa (son varios GB): Estudio → Pista → «Música con IA...» → «Descargar».");
            return std::nullopt;
        }
        return found;
    }

    bool removeMusicModel (const MusicModel& model)
    {
        const auto folder = musicFolder().getChildFile (model.id);
        bool removed = ! folder.exists() || folder.deleteRecursively();
        // Sin ningún modelo, el motor no sirve de nada
        const auto& all = musicModels();
        if (std::none_of (all.begin(), all.end(), [] (const auto& m) { return musicFolder().getChildFile (m.id).exists(); }))
        {
            const auto engine = engineFolder (musicFolder());
            removed = (! engine.exists() || engine.deleteRecursively()) && removed;
        }
        return removed;
    }

    juce::int64 musicDiskUse()
    {
        juce::int64 total = 0;
        for (const auto& f : musicFolder().findChildFiles (juce::File::findFiles, true))
            total += f.getSize();
        return total;
    }

    // =====================================================================================
    juce::String downloadPinned (const juce::String& url, const juce::String& sha256, juce::int64 size, const juce::File& target, const StoreProgress& progress)
    {
        const auto report = [&progress] (double p, const juce::String& text) { return ! progress || progress (p, text); };
        if (! library::isAllowedDownloadUrl (url.toStdString()))
            return u ("Dirección de descarga no válida.");
        if (! target.getParentDirectory().createDirectory())
            return u ("No se puede crear la carpeta ") + target.getParentDirectory().getFullPathName();
        const auto part = target.getSiblingFile (target.getFileName() + ".part");
        // La ventana y la línea de órdenes podrían bajar lo mismo a la vez sobre el mismo archivo
        juce::InterProcessLock lock ("AudioMasterTool-" + sha256.substring (0, 24));
        if (! lock.enter (0))
            return u ("Ya se está descargando en otra ventana del programa.");

        if (part.getSize() > size)
            part.deleteFile();
        const auto needed = size - part.getSize() + spareSpace;
        if (const auto free = target.getParentDirectory().getBytesFreeOnVolume(); free > 0 && free < needed)
            return u ("No hay espacio suficiente en el disco (hacen falta ") + juce::File::descriptionOfSizeInBytes (needed) + ").";

        // Cada intento sigue donde se quedó el anterior: en varios GB es normal que se corte alguna vez
        juce::String problem;
        for (int attempt = 0; attempt < 5 && part.getSize() < size; ++attempt)
        {
            const auto have = part.getSize();
            if (attempt > 0)
                for (int i = 0; i < 20 * attempt; ++i)
                {
                    if (! report (static_cast<double> (have) / static_cast<double> (size), u ("Se ha cortado la conexión: volviendo a intentarlo...")))
                        return u ("Cancelado.");
                    juce::Thread::sleep (100);
                }
            int status = 0;
            juce::String headers = "User-Agent: AudioMasterTool\r\n";
            if (have > 0)
                headers << "Range: bytes=" << have << "-\r\n";
            const auto in = juce::URL (url).createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                                                                   .withConnectionTimeoutMs (30000)
                                                                   .withNumRedirectsToFollow (10)
                                                                   .withStatusCode (&status)
                                                                   .withExtraHeaders (headers));
            if (in == nullptr || (status != 200 && status != 206))
            {
                problem = u ("No se pudo descargar (código ") + juce::String (status) + u ("). Comprueba la conexión.");
                if (status >= 400 && status < 500 && status != 408 && status != 429)
                    return problem;                     // no se arregla repitiendo
                continue;
            }
            if (status == 200 && have > 0)
                part.deleteFile();                      // el servidor no sabe continuar: desde el principio
            juce::FileOutputStream out (part);          // añade al final
            if (! out.openedOk())
                return u ("No se puede escribir en ") + part.getFullPathName();
            juce::HeapBlock<char> buffer (1 << 18);
            auto done = part.getSize();
            problem = u ("Error de red durante la descarga.");
            auto lastData = juce::Time::getMillisecondCounter();
            while (done < size)
            {
                const int n = in->read (buffer.get(), 1 << 18);
                if (n < 0)
                    break;
                if (n == 0)
                {
                    if (in->isExhausted() || juce::Time::getMillisecondCounter() - lastData > 60000)
                        break;
                    juce::Thread::sleep (5);
                }
                else
                {
                    lastData = juce::Time::getMillisecondCounter();
                    if (done + n > size)
                    {
                        out.flush();
                        part.deleteFile();
                        return u ("La descarga es mayor de lo anunciado; se ha detenido por seguridad.");
                    }
                    if (! out.write (buffer.get(), static_cast<size_t> (n)))
                        return u ("No se pudo escribir la descarga (¿disco lleno?).");
                    done += n;
                }
                if (! report (static_cast<double> (done) / static_cast<double> (size),
                              u ("Descargando ") + juce::File::descriptionOfSizeInBytes (done) + " / " + juce::File::descriptionOfSizeInBytes (size)))
                {
                    out.flush();
                    return u ("Cancelado.");            // lo bajado se queda para seguir otro día
                }
            }
            out.flush();
            if (out.getStatus().failed())
                return u ("Error al escribir la descarga.");
        }
        if (part.getSize() != size)
            return problem.isNotEmpty() ? problem : u ("La descarga está incompleta.");

        const auto checking = u ("Comprobando la huella SHA-256...");
        if (! report (-1.0, checking))
            return u ("Cancelado.");
        {
            HashingInput in (part, [&] (double p) { return report (p, checking); });
            const auto hash = in.openedOk() ? juce::SHA256 (in).toHexString() : juce::String();
            if (in.wasCancelled())
                return u ("Cancelado.");
            if (! hash.equalsIgnoreCase (sha256))
            {
                part.deleteFile();
                return u ("El archivo descargado no coincide con su huella SHA-256. No se ha guardado.");
            }
        }
        target.deleteFile();
        return part.moveFileTo (target) ? juce::String() : u ("No se puede escribir en ") + target.getFullPathName();
    }

    juce::String unpackEngine (const juce::File& zipFile, const juce::File& target)
    {
        const auto staging = target.getSiblingFile (target.getFileName() + ".nuevo");
        staging.deleteRecursively();
        if (! staging.createDirectory())
            return u ("No se puede crear ") + staging.getFullPathName();
        struct Cleaner { juce::File folder; ~Cleaner() { folder.deleteRecursively(); } } cleaner { staging };
        juce::ZipFile zip (zipFile);
        juce::int64 total = 0;
        for (int i = 0; i < zip.getNumEntries(); ++i)
        {
            const auto* entry = zip.getEntry (i);
            const auto name = juce::String (library::safeRelativePath (entry->filename.toStdString(), false));
            // Solo lo que se usa: el programa, sus DLL, la licencia y la ficha del modelo (no el servidor web ni el resto)
            const bool wanted = name == engineFileName() || name == "LICENSE" || name == "model_specs/ace_step.json"
                             || (! name.containsChar ('/') && name.endsWithIgnoreCase (".dll"));
            if (! wanted || entry->isSymbolicLink)
                continue;
            total += entry->uncompressedSize;
            if (total > maxUnpackedEngine)
                return u ("El archivo descargado no es un zip válido.");
            const auto file = staging.getChildFile (name);
            if (! file.isAChildOf (staging) || ! file.getParentDirectory().createDirectory())
                return u ("No se puede crear ") + file.getFullPathName();
            const std::unique_ptr<juce::InputStream> in (zip.createStreamForEntry (i));
            juce::FileOutputStream out (file);
            if (in == nullptr || ! out.openedOk() || out.writeFromInputStream (*in, -1) != entry->uncompressedSize)
                return u ("Error al extraer ") + entry->filename + u (" (¿disco lleno?).");
            out.flush();
            if (out.getStatus().failed())
                return u ("Error al extraer ") + entry->filename + u (" (¿disco lleno?).");
        }
        const auto exe = staging.getChildFile (engineFileName());
        if (! exe.existsAsFile())
            return u ("El archivo descargado no es un zip válido.");
        exe.setExecutePermission (true);
        const auto& engine = musicEngine();
        if (const auto error = writeMarker (staging, juce::String (engine.name) + " " + engine.version, engine.url, engine.sha256, engine.licence); error.isNotEmpty())
            return error;
        if (target.exists() && ! target.deleteRecursively())
            return u ("No se puede sustituir el motor anterior: puede que se esté usando.");
        return staging.moveFileTo (target) ? juce::String() : u ("No se puede crear ") + target.getFullPathName();
    }

    juce::String installMusicModel (const MusicModel& model, const StoreProgress& progress)
    {
       #if ! JUCE_WINDOWS
        juce::ignoreUnused (model, progress);
        return u ("La música con IA solo se puede instalar en Windows.");
       #else
        const auto root = musicFolder();
        const auto& engine = musicEngine();
        if (installedEngine() == juce::File())
        {
            const auto zip = root.getChildFile ("motor.zip");
            const auto part = [&progress] (double p, const juce::String& text) { return ! progress || progress (p < 0.0 ? p : 0.02 * p, u ("Motor: ") + text); };
            if (const auto error = downloadPinned (engine.url, engine.sha256, engine.size, zip, part); error.isNotEmpty())
                return error;
            const auto error = unpackEngine (zip, engineFolder (root));
            zip.deleteFile();
            if (error.isNotEmpty())
                return error;
        }
        if (installedModel (model) != juce::File())
            return {};
        const auto folder = root.getChildFile (model.id);
        const auto part = [&progress] (double p, const juce::String& text) { return ! progress || progress (p < 0.0 ? p : 0.02 + 0.98 * p, text); };
        if (const auto error = downloadPinned (model.url, model.sha256, model.size, folder.getChildFile (model.fileName), part); error.isNotEmpty())
            return error;
        return writeMarker (folder, model.name, model.url, model.sha256, model.licence);
       #endif
    }
}
