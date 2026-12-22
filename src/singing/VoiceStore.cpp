#include "singing/VoiceStore.h"
#include "i18n/I18n.h"

#include "AmtLyricsData.h"
#include "library/ContentCatalog.h"

#include <juce_cryptography/juce_cryptography.h>

namespace amt::singing
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }
        constexpr juce::int64 maxZipBytes = 900ll * 1024 * 1024;
        constexpr juce::int64 maxUnpackedBytes = 2048ll * 1024 * 1024;
        constexpr juce::int64 spaceNeeded = 1200ll * 1024 * 1024;       // el zip y los archivos, a la vez

        /** Modelos que usa el programa, dentro de la carpeta del banco. */
        const char* const modelFiles[] = { "files/linguistic-dur.onnx", "files/dur.onnx", "files/linguistic-pitch.onnx", "files/pitch.onnx",
                                           "files/linguistic-variance.onnx", "files/variance.onnx", "files/acoustic.onnx" };
        const char* const embedFiles[] = { "dsdur/embeds/chiaki.emb", "dspitch/embeds/chiaki.emb", "dsvariance/embeds/chiaki.emb", "embeds/chiaki.emb" };

        /** Valor de "clave: valor" en un YAML sencillo (primer nivel). */
        juce::String yamlValue (const juce::StringArray& lines, const juce::String& key)
        {
            for (const auto& line : lines)
                if (line.startsWith (key + ":"))
                    return line.fromFirstOccurrenceOf (":", false, false).trim().unquoted();
            return {};
        }

        bool readTable (const juce::File& file, std::map<std::string, std::int64_t>& out)
        {
            const auto json = juce::JSON::parse (file);
            const auto* o = json.getDynamicObject();
            if (o == nullptr)
                return false;
            for (const auto& p : o->getProperties())
                out[p.name.toString().toStdString()] = static_cast<juce::int64> (p.value);
            return ! out.empty();
        }

        bool sameHash (const juce::File& file, const juce::String& sha256)
        {
            juce::FileInputStream in (file);
            return in.openedOk() && juce::SHA256 (in).toHexString().equalsIgnoreCase (sha256);
        }
    }

    const VoiceInfo& chiaki()
    {
        // Versión, dirección y huella publicadas por la autora (scripts/voicebank.json de chiakich/OpenUtau-chiaki).
        // Para pasar a otra versión hay que probarla antes: si cambian los modelos, puede cambiar lo que piden.
        static const VoiceInfo info {
            "chiaki", "CHiAKi", "1.8.2", "Vocal: CHiAKi (DiffSinger)",
            "https://chiaki.ch/en/character/chiaki",
            "https://chiaki.ch/en/character/chiaki#chiaki-terms",
            "https://huggingface.co/chiakic/chiaki-diffsinger/resolve/v1.8.2/Chiaki.zip",
            "e14b743a197293626a57791ddd7fc0705291ea8d33ba6c3e42e08ca326096087",
            "Chiaki", 48, 79 };
        return info;
    }

    juce::File voiceFolder (const VoiceInfo& voice)
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
                   .getChildFile ("AudioMasterTool").getChildFile ("Voces").getChildFile (voice.id);
    }

    // =====================================================================================
    PhonemeInfo VoiceBank::phonemes() const
    {
        PhonemeInfo info;
        info.isKnown = [table = tokens] (const std::string& p) { return table.count (p) > 0; };
        info.isVowel = [table = vowels] (const std::string& p) { return table.count (p) > 0; };
        return info;
    }

    std::shared_ptr<const VoiceBank> VoiceBank::open (const juce::File& folder, juce::String& error)
    {
        auto bank = std::make_shared<VoiceBank>();
        bank->folder = folder;
        const auto missing = [&error] (const juce::String& name) { error = u ("A la voz le falta el archivo ") + name + "."; return nullptr; };
        for (const auto* name : modelFiles)
            if (! folder.getChildFile (name).existsAsFile())
                return missing (name);
        for (const auto* name : embedFiles)
            if (folder.getChildFile (name).getSize() != 384 * 4)
                return missing (name);

        juce::StringArray config, vocoder, character, dictionary;
        folder.getChildFile ("dsconfig.yaml").readLines (config);
        folder.getChildFile ("dsvocoder").getChildFile ("vocoder.yaml").readLines (vocoder);
        folder.getChildFile ("character.yaml").readLines (character);
        folder.getChildFile ("dsdur").getChildFile ("dsdict.yaml").readLines (dictionary);

        // Lo que se da por hecho al preparar las entradas de los modelos
        for (const auto* lines : { &config, &vocoder })
            if (yamlValue (*lines, "sample_rate") != "44100" || yamlValue (*lines, "hop_size") != "512" || yamlValue (*lines, "num_mel_bins") != "128")
            {
                error = u ("Esta versión de la voz no es compatible con el programa.");
                return nullptr;
            }
        const auto vocoderName = yamlValue (vocoder, "model");
        bank->vocoder = folder.getChildFile ("dsvocoder").getChildFile (juce::File::createLegalFileName (vocoderName));
        if (vocoderName.isEmpty() || ! bank->vocoder.existsAsFile())
            return missing ("dsvocoder/" + vocoderName);
        if (! readTable (folder.getChildFile ("files/phonemes.json"), bank->tokens))
            return missing ("files/phonemes.json");
        if (! readTable (folder.getChildFile ("files/languages.json"), bank->languages))
            return missing ("files/languages.json");
        // Los modelos de duración, tono y expresión tienen su propia tabla: aquí es la misma, y así tiene que ser
        std::map<std::string, std::int64_t> variance;
        if (! readTable (folder.getChildFile ("files/phonemes-variance.json"), variance) || variance != bank->tokens)
        {
            error = u ("Esta versión de la voz no es compatible con el programa.");
            return nullptr;
        }

        // «- {symbol: es/a, type: vowel}»
        for (const auto& line : dictionary)
            if (line.startsWith ("- {symbol:") && line.contains ("type: vowel"))
                bank->vowels.insert (line.fromFirstOccurrenceOf ("symbol:", false, false).upToFirstOccurrenceOf (",", false, false).trim().unquoted().toStdString());
        bank->vowels.insert ({ "SP", "AP" });
        for (const auto* needed : { "SP", "es/a", "en/aa", "cl" })
            if (bank->tokens.count (needed) == 0 || (juce::String (needed).endsWith ("a") && bank->vowels.count (needed) == 0))
            {
                error = u ("Esta versión de la voz no es compatible con el programa.");
                return nullptr;
            }

        // Margen de tono con el que se entrenó: decide cuánto es «género» 100 (una octava de formantes)
        if (const int range = config.indexOf ("    range:"); range >= 0 && range + 2 < config.size())
        {
            const auto low = config[range + 1].fromFirstOccurrenceOf ("-", false, false).trim().getFloatValue();
            const auto high = config[range + 2].fromFirstOccurrenceOf ("-", false, false).trim().getFloatValue();
            if (low < 0.0f && high > 0.0f)
            {
                bank->genderDown = 12.0f / -low / 100.0f;
                bank->genderUp = 12.0f / high / 100.0f;
            }
        }
        bank->version = yamlValue (character, "name").fromLastOccurrenceOf (" ", false, false);
        error.clear();
        return bank;
    }

    std::shared_ptr<const VoiceBank> installedVoice (const VoiceInfo& voice)
    {
        const auto folder = voiceFolder (voice);
        const auto marker = juce::JSON::parse (folder.getChildFile ("voz.json"));
        if (marker.getProperty ("sha256", {}).toString() != voice.sha256)
            return nullptr;                                     // no está, o es de otra versión del programa
        juce::String error;
        const auto bank = VoiceBank::open (folder, error);
        if (bank == nullptr)
            return nullptr;
        auto copy = std::make_shared<VoiceBank> (*bank);
        copy->version = juce::String ("v") + voice.version;
        return copy;
    }

    bool removeVoice (const VoiceInfo& voice)
    {
        const auto folder = voiceFolder (voice);
        return ! folder.exists() || folder.deleteRecursively();
    }

    // =====================================================================================
    juce::String installVoiceZip (const VoiceInfo& voice, const juce::File& zipFile, const StoreProgress& progress, const juce::File& wantedTarget)
    {
        const auto report = [&progress] (double p, const juce::String& text) { return ! progress || progress (p, text); };
        if (! report (-1.0, u ("Comprobando la huella SHA-256...")))
            return u ("Cancelado.");
        if (! zipFile.existsAsFile())
            return u ("No existe el archivo «") + zipFile.getFullPathName() + u ("».");
        if (! sameHash (zipFile, voice.sha256))
            return u ("El archivo no es la versión ") + voice.version + u (" de la voz (su huella SHA-256 no coincide). No se ha instalado nada.");

        const auto target = wantedTarget == juce::File() ? voiceFolder (voice) : wantedTarget;
        const auto staging = target.getSiblingFile (target.getFileName() + ".nueva");
        staging.deleteRecursively();
        if (! staging.createDirectory())
            return u ("No se puede crear ") + staging.getFullPathName();
        struct Cleaner
        {
            juce::File folder;
            ~Cleaner() { folder.deleteRecursively(); }
        } cleaner { staging };

        juce::ZipFile zip (zipFile);
        juce::int64 total = 0, done = 0;
        for (int i = 0; i < zip.getNumEntries(); ++i)
            total += zip.getEntry (i)->uncompressedSize;
        if (total <= 0 || total > maxUnpackedBytes)
            return u ("El archivo descargado no es un zip válido.");

        const auto prefix = juce::String (voice.rootFolder) + "/";
        juce::HeapBlock<char> buffer (1 << 18);
        for (int i = 0; i < zip.getNumEntries(); ++i)
        {
            const auto* entry = zip.getEntry (i);
            const auto name = entry->filename.replaceCharacter ('\\', '/');
            if (! name.startsWith (prefix) || name.endsWithChar ('/') || entry->isSymbolicLink)
                continue;
            const auto file = staging.getChildFile (name.substring (prefix.length()));
            if (! file.isAChildOf (staging))
                continue;                                       // nunca fuera de su carpeta
            if (! file.getParentDirectory().createDirectory())
                return u ("No se puede crear ") + file.getParentDirectory().getFullPathName();
            const std::unique_ptr<juce::InputStream> in (zip.createStreamForEntry (i));
            juce::FileOutputStream out (file);
            if (in == nullptr || ! out.openedOk())
                return u ("No se puede escribir en ") + file.getFullPathName();
            for (;;)
            {
                const int n = in->read (buffer.get(), 1 << 18);
                if (n <= 0)
                    break;
                if (! out.write (buffer.get(), static_cast<size_t> (n)))
                    return u ("Error al extraer ") + entry->filename + u (" (¿disco lleno?).");
                done += n;
                if (! report (juce::jlimit (0.0, 1.0, static_cast<double> (done) / static_cast<double> (total)), u ("Instalando la voz...")))
                    return u ("Cancelado.");
            }
            out.flush();
            if (out.getStatus().failed() || out.getPosition() != entry->uncompressedSize)
                return u ("Error al extraer ") + entry->filename + u (" (¿disco lleno?).");
        }

        juce::String error;
        if (VoiceBank::open (staging, error) == nullptr)
            return error;
        auto* marker = new juce::DynamicObject();
        const juce::var markerVar (marker);
        marker->setProperty ("name", voice.name);
        marker->setProperty ("version", voice.version);
        marker->setProperty ("sha256", voice.sha256);
        marker->setProperty ("source", voice.downloadUrl);
        marker->setProperty ("terms", voice.termsUrl);
        marker->setProperty ("terms_accepted", juce::Time::getCurrentTime().toISO8601 (true));
        if (! staging.getChildFile ("voz.json").replaceWithText (juce::JSON::toString (markerVar)))
            return u ("No se pudo guardar la información de la voz.");
        if (target.exists() && ! target.deleteRecursively())
            return u ("No se puede sustituir la voz anterior: cierra el programa y las IA conectadas que la estén usando.");
        if (! staging.moveFileTo (target))
            return u ("No se puede crear ") + target.getFullPathName();
        return {};
    }

    juce::String downloadVoice (const VoiceInfo& voice, const StoreProgress& progress)
    {
        const auto report = [&progress] (double p, const juce::String& text) { return ! progress || progress (p, text); };
        if (! report (-1.0, u ("Preparando la descarga...")))
            return u ("Cancelado.");
        if (! library::isAllowedDownloadUrl (voice.downloadUrl))
            return u ("Dirección de descarga no válida.");
        const auto target = voiceFolder (voice);
        const auto parent = target.getParentDirectory();
        if (! parent.createDirectory())
            return u ("No se puede crear la carpeta ") + parent.getFullPathName();
        if (parent.getBytesFreeOnVolume() > 0 && parent.getBytesFreeOnVolume() < spaceNeeded)
            return u ("No hay espacio suficiente en el disco (hacen falta ") + juce::File::descriptionOfSizeInBytes (spaceNeeded) + ").";

        // Nombre propio en cada descarga: la ventana y una IA podrían estar bajándola a la vez
        const auto part = parent.getNonexistentChildFile (juce::String (voice.id) + "-descarga", ".part", false);
        struct Cleaner
        {
            juce::File file;
            ~Cleaner() { file.deleteFile(); }
        } cleaner { part };
        {
            int status = 0;
            const auto in = juce::URL (voice.downloadUrl).createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
                                                                                 .withConnectionTimeoutMs (30000)
                                                                                 .withNumRedirectsToFollow (10)
                                                                                 .withStatusCode (&status)
                                                                                 .withExtraHeaders ("User-Agent: AudioMasterTool\r\n"));
            if (in == nullptr || status != 200)
                return u ("No se pudo descargar la voz (código ") + juce::String (status) + u ("). Comprueba la conexión, o descárgala de su página e instala el zip.");
            const auto total = in->getTotalLength();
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
                    return u ("No se pudo escribir la descarga (¿disco lleno?).");
                done += n;
                if (done > maxZipBytes)
                    return u ("La descarga es mayor de lo anunciado; se ha detenido por seguridad.");
                const auto text = u ("Descargando ") + juce::File::descriptionOfSizeInBytes (done)
                                  + (total > 0 ? " / " + juce::File::descriptionOfSizeInBytes (total) : juce::String());
                if (! report (total > 0 ? 0.9 * static_cast<double> (done) / static_cast<double> (total) : -1.0, text))
                    return u ("Cancelado.");
            }
            out.flush();
            if (out.getStatus().failed())
                return u ("Error al escribir la descarga.");
            if (total > 0 && done != total)
                return u ("La descarga está incompleta.");
        }
        return installVoiceZip (voice, part, [&report] (double p, const juce::String& text) { return report (p < 0.0 ? -1.0 : 0.9 + 0.1 * p, text); });
    }

    // =====================================================================================
    const EnglishDictionary& englishDictionary()
    {
        static const EnglishDictionary dictionary = []
        {
            juce::MemoryInputStream compressed (AmtLyrics::cmudict_txt_gz, static_cast<size_t> (AmtLyrics::cmudict_txt_gzSize), false);
            juce::GZIPDecompressorInputStream in (&compressed, false, juce::GZIPDecompressorInputStream::gzipFormat);
            return EnglishDictionary (in.readEntireStreamAsString().toStdString());
        }();
        return dictionary;
    }
}
