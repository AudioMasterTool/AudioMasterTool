#include "studio/ProjectPackage.h"

#include "core/Paths.h"
#include "i18n/I18n.h"
#include "library/PortablePath.h"
#include "sfz/SfzFile.h"

#include <algorithm>
#include <limits>
#include <map>
#include <memory>
#include <set>
#include <vector>

namespace amt::studio
{
    namespace
    {
        namespace portable = library::portable;

        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

        /** El formato zip de JUCE no pasa de 4 GB. */
        constexpr juce::int64 maxZipBytes = 4'000'000'000;
        /** Límites al abrir un zip de otra persona. */
        constexpr juce::int64 maxUnpackedBytes = 32LL * 1024 * 1024 * 1024;
        constexpr int maxZipEntries = 100000;

        juce::String slashes (const juce::String& path) { return path.replaceCharacter ('\\', '/'); }

        /** Lo que es del programa y no del contenido de la canción. */
        bool belongsToThisCopy (const juce::String& relative)
        {
            const auto path = slashes (relative);
            return path == "project.xml" || path.startsWith ("project.autosave") || path.startsWith ("Copias de seguridad/")
                   || path.endsWith (".amttoma");           // fichas de grabaciones a medias
        }

        /** Copia por trozos: se puede cancelar en mitad de un archivo grande. */
        juce::String copyStream (juce::InputStream& in, juce::OutputStream& out, juce::int64 limit, const std::function<bool (juce::int64)>& copied)
        {
            juce::HeapBlock<char> buffer (1 << 16);
            juce::int64 total = 0;
            while (! in.isExhausted())
            {
                const int n = in.read (buffer, 1 << 16);
                if (n < 0)
                    return u ("No se puede leer el archivo.");
                if (n == 0)
                    break;
                total += n;
                if (total > limit)
                    return u ("El zip está dañado: un archivo ocupa más de lo que dice.");
                if (! out.write (buffer, static_cast<size_t> (n)))
                    return u ("No se pudo escribir (¿queda sitio en el disco?).");
                if (! copied (n))
                    return u ("Cancelado.");
            }
            return {};
        }

        /** Un archivo del zip: cuenta lo leído y, al cancelar, hace fallar la compresión. */
        class CountedFile final : public juce::InputStream
        {
        public:
            CountedFile (const juce::File& f, std::function<bool (int)> onRead) : file (f), read_ (std::move (onRead)) {}

            juce::int64 getTotalLength() override { return open() ? stream->getTotalLength() : 0; }
            bool isExhausted() override           { return ! failed && open() && stream->isExhausted(); }
            juce::int64 getPosition() override    { return stream != nullptr ? stream->getPosition() : 0; }
            bool setPosition (juce::int64 p) override { return open() && stream->setPosition (p); }
            int read (void* dest, int count) override
            {
                if (failed || ! open())
                    return -1;
                const int n = stream->read (dest, count);
                if (n < 0 || ! read_ (n))
                    failed = true;
                return failed ? -1 : n;
            }

        private:
            /** Se abre al llegar su turno: un proyecto puede tener más archivos de los que Windows deja abiertos. */
            bool open()
            {
                if (stream == nullptr && ! failed)
                {
                    stream = file.createInputStream();
                    failed = stream == nullptr;
                }
                return ! failed;
            }
            juce::File file;
            std::function<bool (int)> read_;
            std::unique_ptr<juce::FileInputStream> stream;
            bool failed = false;
        };

        struct Packed
        {
            juce::File file;
            juce::String path;           // dentro de la carpeta del proyecto
        };

        std::string utf8 (const juce::File& file) { return file.getFullPathName().toStdString(); }

        /** Todo lo que necesita un SFZ o un SoundFont para sonar: él, lo que incluye, sus muestras, su banco y sus teclas cambiadas. */
        juce::Array<juce::File> instrumentFiles (const juce::File& instrument, sfzfile::FileCache& cache)
        {
            juce::Array<juce::File> files { instrument };
            if (! instrument.hasFileExtension ("sfz"))
                return files;
            sfzfile::Document document;
            if (! sfzfile::read (utf8 (instrument), document, cache))
                return files;
            const auto add = [&files] (const juce::File& f)
            {
                if (f.existsAsFile())
                    files.addIfNotAlreadyThere (f);
            };
            for (const auto& include : document.includes)
                add (fileFromPath (juce::String::fromUTF8 (include.c_str())));
            std::set<std::string> samples;
            for (const auto& zone : document.zones)
                if (zone.available && ! zone.sample.empty() && zone.sample[0] != '*' && samples.insert (zone.sample).second)
                    add (instrument.getParentDirectory().getChildFile (juce::String::fromUTF8 (zone.sample.c_str()).replaceCharacter ('\\', '/')));
            add (fileFromPath (juce::String::fromUTF8 (sfzfile::changesFileFor (utf8 (instrument)).c_str())));
            // Los bancos (.bank.xml) dan nombres a las carpetas de muestras: hasta dos carpetas por encima, como al leerlos
            auto folder = instrument.getParentDirectory();
            for (int level = 0; level < 3 && ! folder.isRoot(); ++level, folder = folder.getParentDirectory())
                for (const auto& bank : folder.findChildFiles (juce::File::findFiles, false, "*.bank.xml"))
                    add (bank);
            // Su licencia va con él
            for (const auto* name : { "LICENCIA.txt", "LICENSE", "LICENSE.txt", "LICENSE.md", "README.txt", "README.md" })
                add (instrument.getSiblingFile (name));
            return files;
        }

        /** Carpeta más profunda que contiene todos esos archivos. */
        juce::File commonFolder (const juce::Array<juce::File>& files)
        {
            auto folder = files.getFirst().getParentDirectory();
            for (const auto& f : files)
                while (! f.isAChildOf (folder) && ! folder.isRoot())
                    folder = folder.getParentDirectory();
            return folder;
        }
    }

    juce::File freeFolder (const juce::File& wanted)
    {
        auto folder = wanted;
        for (int n = 2; folder.exists(); ++n)
            folder = wanted.getSiblingFile (wanted.getFileName() + " (" + juce::String (n) + ")");
        return folder;
    }

    juce::String copyProjectFiles (const juce::File& from, const juce::File& to, const KeepGoing& keepGoing)
    {
        if (to.exists())
            return u ("Ya existe «") + to.getFullPathName() + u ("»: elige un nombre nuevo.");
        if (to.isAChildOf (from))
            return u ("La copia no puede ir dentro del propio proyecto.");

        juce::Array<juce::File> files;
        juce::int64 total = 0, done = 0;
        for (const auto& entry : juce::RangedDirectoryIterator (from, true, "*", juce::File::findFiles))
            if (! belongsToThisCopy (entry.getFile().getRelativePathFrom (from)))
            {
                files.add (entry.getFile());
                total += entry.getFileSize();
            }
        if (const auto space = to.getParentDirectory().getBytesFreeOnVolume(); space > 0 && space < total)
            return u ("No queda sitio en el disco para la copia.");

        juce::String error;
        if (! to.createDirectory() || ! to.getChildFile ("Audio").createDirectory())
            error = u ("No se puede crear la carpeta ") + to.getFullPathName();
        for (int i = 0; i < files.size() && error.isEmpty(); ++i)
        {
            const auto& source = files.getReference (i);
            const auto target = to.getChildFile (source.getRelativePathFrom (from));
            juce::FileInputStream in (source);
            if (! target.getParentDirectory().createDirectory() || ! in.openedOk())
            {
                error = u ("No se pudo copiar ") + source.getFullPathName();
                break;
            }
            {
                juce::FileOutputStream out (target);
                error = ! out.openedOk() ? u ("No se pudo escribir ") + target.getFullPathName()
                                         : copyStream (in, out, std::numeric_limits<juce::int64>::max(), [&] (juce::int64 n)
                                           {
                                               done += n;
                                               return keepGoing == nullptr || keepGoing (total > 0 ? static_cast<double> (done) / static_cast<double> (total) : 1.0);
                                           });
                out.flush();
                if (error.isEmpty() && out.getStatus().failed())
                    error = u ("No se pudo escribir (¿queda sitio en el disco?).");
            }
            target.setLastModificationTime (source.getLastModificationTime());
        }
        if (error.isNotEmpty())
            to.deleteRecursively();                 // la acaba de crear esta función
        return error;
    }

    juce::String packProject (const juce::File& projectFolder, const juce::File& zipFile, const PackageOptions& options,
                              const KeepGoing& keepGoing, PackageReport& report)
    {
        auto xml = juce::XmlDocument::parse (projectFolder.getChildFile ("project.xml"));
        if (xml == nullptr || ! xml->hasTagName ("AMTPROJECT"))
            return u ("No es un proyecto de AudioMasterTool: ") + projectFolder.getFullPathName();
        if (zipFile.isAChildOf (projectFolder))
            return u ("Guarda el zip fuera de la carpeta del proyecto.");

        std::vector<Packed> files;
        std::set<juce::String> paths;                // en minúsculas: en Windows son el mismo archivo
        const auto add = [&] (const juce::File& file, const juce::String& path)
        {
            if (file.existsAsFile() && paths.insert (slashes (path).toLowerCase()).second)
                files.push_back ({ file, slashes (path) });
        };
        const auto addOfProject = [&] (const juce::String& relative)
        {
            const auto file = projectFolder.getChildFile (relative);
            if (relative.isEmpty() || ! file.isAChildOf (projectFolder))
                return;
            if (! file.existsAsFile())
            {
                report.missing.addIfNotAlreadyThere (relative);
                return;
            }
            add (file, relative);
            // Los datos para volver a afinarla, a cantarla o a generarla, y el audio del que salió
            for (const auto* extension : { ".amtpitch", ".amtvoz", ".amtia", ".amtwarp" })
                add (file.withFileExtension (extension), file.withFileExtension (extension).getRelativePathFrom (projectFolder));
            for (const auto* extension : { ".amtpitch", ".amtwarp" })
                if (const auto edits = juce::XmlDocument::parse (file.withFileExtension (extension)); edits != nullptr)
                {
                    const auto source = projectFolder.getChildFile (edits->getStringAttribute ("source"));
                    if (source.isAChildOf (projectFolder))
                        add (source, source.getRelativePathFrom (projectFolder));
                }
        };

        sfzfile::FileCache cache;
        std::map<juce::String, juce::String> placedInstruments;      // archivo de aquí -> su ruta en el zip
        std::set<juce::String> usedFolders;

        // Las respuestas al impulso de los pedales viajan siempre: son pequeñas y sin ellas la mezcla cambia
        std::map<juce::String, juce::String> placedImpulses;
        const auto addChain = [&] (juce::XmlElement& chain)
        {
            for (auto* pedal : chain.getChildIterator())
            {
                if (pedal->hasTagName ("PLUGIN"))
                    report.notIncluded.addIfNotAlreadyThere (pedal->getStringAttribute ("name") + " (VST3)");
                const auto stored = pedal->getStringAttribute ("file");
                if (stored.isEmpty())
                    continue;
                const auto file = fileFromPath (portable::resolve (stored, projectFolder));
                if (file == juce::File() || ! file.existsAsFile())
                {
                    report.missing.addIfNotAlreadyThere (stored.fromLastOccurrenceOf ("/", false, false));
                    continue;
                }
                if (file.isAChildOf (projectFolder))
                {
                    add (file, file.getRelativePathFrom (projectFolder));
                    pedal->setAttribute ("file", portable::toPortable (file.getFullPathName(), projectFolder));
                    continue;
                }
                auto& placed = placedImpulses[file.getFullPathName()];
                for (int i = 1; placed.isEmpty(); ++i)
                {
                    const auto path = "Respuestas/" + file.getFileNameWithoutExtension() + (i > 1 ? " " + juce::String (i) : juce::String()) + file.getFileExtension();
                    if (paths.count (path.toLowerCase()) != 0 || projectFolder.getChildFile (path).exists())
                        continue;
                    add (file, path);
                    placed = "project:" + path;
                }
                pedal->setAttribute ("file", placed);
            }
        };
        for (auto* fx : xml->getChildWithTagNameIterator ("CLIPFX"))
            if (auto* chain = fx->getChildByName ("CHAIN"))
                addChain (*chain);
        for (auto* tx : xml->getChildWithTagNameIterator ("TRACK"))
        {
            std::vector<const juce::XmlElement*> placed;
            for (auto* cx : tx->getChildIterator())
            {
                placed.push_back (cx);
                if (cx->hasTagName ("LANE"))            // las tomas alternativas también van
                    for (auto* child : cx->getChildIterator())
                        placed.push_back (child);
            }
            for (const auto* cx : placed)
                if (cx->hasTagName ("CLIP") || cx->hasTagName ("FROZEN"))
                {
                    addOfProject (cx->getStringAttribute ("file"));
                    if (cx->hasAttribute ("source"))
                        addOfProject (cx->getStringAttribute ("source"));       // la original: para estirarla bien si cambia el tempo
                }

            if (auto* chain = tx->getChildByName ("CHAIN"))
                addChain (*chain);

            auto* ix = tx->getChildByName ("INSTRUMENT");
            const auto location = ix != nullptr ? ix->getStringAttribute ("location") : juce::String();
            if (location.isEmpty())
                continue;
            const auto name = ix->getStringAttribute ("name");
            const auto file = fileFromPath (portable::resolve (location, projectFolder));
            const bool sample = file.hasFileExtension ("sfz;sf2") || location.endsWithIgnoreCase (".sfz") || location.endsWithIgnoreCase (".sf2");
            if (! sample)
            {
                report.notIncluded.addIfNotAlreadyThere (name + " (VST3)");
                continue;
            }
            const auto stored = portable::toPortable (location, projectFolder);
            if (options.isDownloadable != nullptr && options.isDownloadable (stored))
            {
                ix->setAttribute ("location", stored);
                report.downloadable.addIfNotAlreadyThere (name);
                continue;
            }
            if (! file.existsAsFile() || (! options.includeInstruments && ! file.isAChildOf (projectFolder)))
            {
                report.notIncluded.addIfNotAlreadyThere (name);
                continue;
            }

            const auto needed = instrumentFiles (file, cache);
            const auto common = commonFolder (needed);
            if (! file.isAChildOf (projectFolder) && common.isRoot())
            {
                report.notIncluded.addIfNotAlreadyThere (name);        // sus muestras están repartidas por el disco: no hay carpeta que copiar
                continue;
            }
            if (file.isAChildOf (projectFolder))
            {
                for (const auto& f : needed)
                    if (f.isAChildOf (projectFolder))
                        add (f, f.getRelativePathFrom (projectFolder));
                ix->setAttribute ("location", stored);
                report.included.addIfNotAlreadyThere (name);
                continue;
            }
            auto& packedAt = placedInstruments[file.getFullPathName()];
            if (packedAt.isEmpty())
            {
                // Con las carpetas tal como están entre ellos: un SFZ busca sus muestras por su sitio
                auto folderName = juce::File::createLegalFileName (file.getFileNameWithoutExtension()).trim();
                if (folderName.isEmpty())
                    folderName = "instrumento";
                auto target = folderName;
                for (int i = 2; ! usedFolders.insert (target.toLowerCase()).second; ++i)
                    target = folderName + " " + juce::String (i);
                for (const auto& f : needed)
                    add (f, "Instrumentos/" + target + "/" + slashes (f.getRelativePathFrom (common)));
                packedAt = "project:Instrumentos/" + target + "/" + slashes (file.getRelativePathFrom (common));
            }
            ix->setAttribute ("location", packedAt);
            if (xml->getIntAttribute ("version", 1) < portable::projectVersionWithPortablePaths)
                xml->setAttribute ("version", portable::projectVersionWithPortablePaths);
            report.included.addIfNotAlreadyThere (name);
        }
        if (auto* master = xml->getChildByName ("MASTER"))
            if (auto* chain = master->getChildByName ("CHAIN"))
                addChain (*chain);
        add (projectFolder.getChildFile ("cancion.json"), "cancion.json");

        juce::int64 total = 0, done = 0;
        for (const auto& f : files)
            total += f.file.getSize();
        if (total > maxZipBytes)
            return u ("La canción ocupa ") + juce::File::descriptionOfSizeInBytes (total)
                   + u (" y un zip no puede pasar de 4 GB. Prueba sin los instrumentos, o comparte la carpeta del proyecto.");

        // Todo cuelga de una carpeta con el nombre de la canción: así, al descomprimirlo a mano, queda ordenado
        const auto root = projectFolder.getFileName() + "/";
        juce::ZipFile::Builder builder;
        const auto text = xml->toString();
        builder.addEntry (std::make_unique<juce::MemoryInputStream> (text.toRawUTF8(), text.getNumBytesAsUTF8(), true), 6, root + "project.xml", juce::Time::getCurrentTime());
        bool cancelled = false;
        for (const auto& f : files)
        {
            const bool packed = f.file.hasFileExtension ("flac;ogg;mp3");           // ya van comprimidos
            builder.addEntry (std::make_unique<CountedFile> (f.file, [&] (int n)
            {
                done += n;
                cancelled = cancelled || (keepGoing != nullptr && ! keepGoing (total > 0 ? static_cast<double> (done) / static_cast<double> (total) : 1.0));
                return ! cancelled;
            }), packed ? 0 : 5, root + f.path, f.file.getLastModificationTime());
        }

        const auto part = zipFile.getSiblingFile (zipFile.getFileName() + ".amtpart");
        part.deleteFile();
        bool good = false;
        {
            juce::FileOutputStream out (part);
            if (! out.openedOk())
                return u ("No se puede escribir en ") + zipFile.getParentDirectory().getFullPathName();
            good = builder.writeToStream (out, nullptr);
            out.flush();
            good = good && out.getStatus().wasOk();
        }
        if (good)
            good = part.replaceFileIn (zipFile);
        if (! good)
        {
            part.deleteFile();
            return cancelled ? u ("Cancelado.") : u ("No se pudo crear el zip (¿queda sitio en el disco?).");
        }
        report.files = static_cast<int> (files.size()) + 1;
        report.bytes = zipFile.getSize();
        return {};
    }

    juce::String unpackProject (const juce::File& zipFile, const juce::File& parent, const KeepGoing& keepGoing, juce::File& projectFolder)
    {
        juce::ZipFile zip (zipFile);
        const int entries = zip.getNumEntries();
        if (entries <= 0 || entries > maxZipEntries)
            return u ("El archivo no es un zip válido.");

        // El project.xml puede estar suelto o dentro de una carpeta. Si hay varios, manda el de más arriba
        juce::String prefix;
        int depth = std::numeric_limits<int>::max();
        juce::int64 total = 0, done = 0;
        for (int i = 0; i < entries; ++i)
        {
            const auto path = slashes (zip.getEntry (i)->filename);
            const int level = juce::StringArray::fromTokens (path, "/", {}).size();
            if ((path == "project.xml" || path.endsWith ("/project.xml")) && level < depth)
            {
                depth = level;
                prefix = path.dropLastCharacters (juce::String ("project.xml").length());
            }
            total += std::max<juce::int64> (0, zip.getEntry (i)->uncompressedSize);
        }
        if (depth == std::numeric_limits<int>::max())
            return u ("Ese zip no lleva ninguna canción de AudioMasterTool (falta project.xml).");
        if (total > maxUnpackedBytes)
            return u ("El zip ocupa demasiado al descomprimirlo.");
        if (const auto space = parent.getBytesFreeOnVolume(); space > 0 && space < total)
            return u ("No queda sitio en el disco para descomprimirlo.");

        auto name = juce::File::createLegalFileName (zipFile.getFileNameWithoutExtension()).trim();
        if (name.isEmpty())
            name = "proyecto";
        const auto target = freeFolder (parent.getChildFile (name));
        juce::String error;
        if (! target.createDirectory())
            return u ("No se puede crear la carpeta ") + target.getFullPathName();
        for (int i = 0; i < entries && error.isEmpty(); ++i)
        {
            const auto* entry = zip.getEntry (i);
            const auto path = slashes (entry->filename);
            if (! path.startsWith (prefix) || path.endsWithChar ('/') || entry->isSymbolicLink)
                continue;
            const auto relative = path.substring (prefix.length());
            // Ni rutas completas, ni «..», ni nada que Windows entienda como otra cosa
            const auto parts = juce::StringArray::fromTokens (relative, "/", {});
            const bool safe = relative.isNotEmpty() && ! relative.containsAnyOf (":*?\"<>|")
                              && std::none_of (parts.begin(), parts.end(), [] (const juce::String& p) { return p.isEmpty() || p == "." || p == ".."; });
            const auto file = target.getChildFile (relative);
            if (! safe || ! file.isAChildOf (target))
            {
                error = u ("El zip lleva una ruta no permitida: ") + entry->filename;
                break;
            }
            const std::unique_ptr<juce::InputStream> in (zip.createStreamForEntry (i));
            if (in == nullptr || ! file.getParentDirectory().createDirectory())
            {
                error = u ("No se puede leer ") + entry->filename + u (" dentro del zip.");
                break;
            }
            juce::FileOutputStream out (file);
            error = ! out.openedOk() ? u ("No se pudo escribir ") + file.getFullPathName()
                                     : copyStream (*in, out, std::max<juce::int64> (0, entry->uncompressedSize), [&] (juce::int64 n)
                                       {
                                           done += n;
                                           return keepGoing == nullptr || keepGoing (total > 0 ? std::min (1.0, static_cast<double> (done) / static_cast<double> (total)) : 1.0);
                                       });
            out.flush();
            if (error.isEmpty() && out.getStatus().failed())
                error = u ("No se pudo escribir (¿queda sitio en el disco?).");
        }
        if (error.isEmpty())
            if (const auto xml = juce::XmlDocument::parse (target.getChildFile ("project.xml")); xml == nullptr || ! xml->hasTagName ("AMTPROJECT"))
                error = u ("Ese zip no lleva ninguna canción de AudioMasterTool (falta project.xml).");
        if (error.isNotEmpty())
        {
            target.deleteRecursively();             // la acaba de crear esta función
            return error;
        }
        projectFolder = target;
        return {};
    }
}
