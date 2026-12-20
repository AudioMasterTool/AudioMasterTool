#include "tags/AudioTags.h"
#include "i18n/I18n.h"

#include <fileref.h>
#include <id3v2.h>
#include <mpegfile.h>
#include <tpropertymap.h>
#include <tvariant.h>

#include <map>
#include <regex>

namespace amt::tags
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

        TagLib::String toTag (const juce::String& s) { return TagLib::String (s.toStdString(), TagLib::String::UTF8); }
        juce::String fromTag (const TagLib::String& s) { return juce::String::fromUTF8 (s.toCString (true)); }

        juce::String joined (const TagLib::StringList& list)
        {
            juce::StringArray parts;
            for (const auto& s : list)
                if (const auto v = fromTag (s).trim(); v.isNotEmpty())
                    parts.add (v);
            return parts.joinIntoString ("; ");
        }

#if JUCE_WINDOWS
        TagLib::FileRef openRef (const juce::File& f, bool readProperties = true)
        {
            return TagLib::FileRef (TagLib::FileName (f.getFullPathName().toWideCharPointer()), readProperties);
        }
#else
        TagLib::FileRef openRef (const juce::File& f, bool readProperties = true)
        {
            return TagLib::FileRef (f.getFullPathName().toRawUTF8(), readProperties);
        }
#endif

        /** Claves de la tabla de propiedades de TagLib para los campos de texto «simples». */
        const char* keyFor (Field f) noexcept
        {
            switch (f)
            {
                case Field::title:       return "TITLE";
                case Field::artist:      return "ARTIST";
                case Field::album:       return "ALBUM";
                case Field::albumArtist: return "ALBUMARTIST";
                case Field::year:        return "DATE";
                case Field::genre:       return "GENRE";
                case Field::composer:    return "COMPOSER";
                case Field::bpm:         return "BPM";
                case Field::comment:     return "COMMENT";
                case Field::lyrics:      return "LYRICS";
                case Field::track: case Field::trackTotal: case Field::disc: case Field::discTotal: case Field::count: break;
            }
            return nullptr;
        }

        juce::String extensionOf (const juce::File& f) { return f.getFileExtension().toLowerCase(); }

        /** FLAC y Ogg guardan el total en su propia clave; ID3, MP4... como "3/12". */
        bool usesVorbisComments (const juce::File& f)
        {
            const auto e = extensionOf (f);
            return e == ".flac" || e == ".ogg" || e == ".oga" || e == ".opus" || e == ".spx";
        }

        juce::String numberPart (const juce::String& s) { return s.upToFirstOccurrenceOf ("/", false, false).trim(); }
        juce::String totalPart (const juce::String& s) { return s.contains ("/") ? s.fromFirstOccurrenceOf ("/", false, false).trim() : juce::String(); }

        /** Número limpio (sin ceros a la izquierda ni texto); vacío si no es un número. */
        juce::String cleanNumber (const juce::String& s)
        {
            const auto digits = s.trim().retainCharacters ("0123456789");
            if (digits.isEmpty() || digits.length() != s.trim().length())
                return s.trim();       // se respeta lo que haya (p. ej. "A1" en un vinilo)
            return juce::String (digits.getLargeIntValue());
        }

        TagSet tagsFrom (const TagLib::PropertyMap& props, const juce::File& f)
        {
            TagSet t;
            auto get = [&props] (const char* key) -> juce::String
            {
                const auto it = props.find (key);
                return it != props.end() ? joined (it->second) : juce::String();
            };
            for (int i = 0; i < numFields; ++i)
                if (const auto* key = keyFor (static_cast<Field> (i)))
                    t.set (static_cast<Field> (i), get (key));

            const auto trackRaw = get ("TRACKNUMBER"), discRaw = get ("DISCNUMBER");
            t.set (Field::track, cleanNumber (numberPart (trackRaw)));
            t.set (Field::disc, cleanNumber (numberPart (discRaw)));
            auto trackTotal = totalPart (trackRaw), discTotal = totalPart (discRaw);
            if (trackTotal.isEmpty()) trackTotal = get ("TRACKTOTAL");
            if (trackTotal.isEmpty()) trackTotal = get ("TOTALTRACKS");
            if (discTotal.isEmpty()) discTotal = get ("DISCTOTAL");
            if (discTotal.isEmpty()) discTotal = get ("TOTALDISCS");
            t.set (Field::trackTotal, cleanNumber (trackTotal));
            t.set (Field::discTotal, cleanNumber (discTotal));
            juce::ignoreUnused (f);
            return t;
        }

        std::vector<Picture> picturesFrom (const TagLib::FileRef& ref)
        {
            std::vector<Picture> out;
            for (const auto& m : ref.complexProperties ("PICTURE"))
            {
                Picture p;
                if (const auto it = m.find ("data"); it != m.end())
                {
                    const auto bytes = it->second.value<TagLib::ByteVector>();
                    p.data.replaceAll (bytes.data(), bytes.size());
                }
                if (p.data.isEmpty())
                    continue;
                if (const auto it = m.find ("mimeType"); it != m.end()) p.mimeType = fromTag (it->second.value<TagLib::String>());
                if (const auto it = m.find ("description"); it != m.end()) p.description = fromTag (it->second.value<TagLib::String>());
                if (const auto it = m.find ("pictureType"); it != m.end()) p.type = fromTag (it->second.value<TagLib::String>());
                if (p.type.isEmpty()) p.type = "Front Cover";
                out.push_back (std::move (p));
            }
            return out;
        }

        TagLib::List<TagLib::VariantMap> toComplex (const std::vector<Picture>& pictures)
        {
            TagLib::List<TagLib::VariantMap> list;
            for (const auto& p : pictures)
            {
                TagLib::VariantMap m;
                m.insert ("data", TagLib::ByteVector (static_cast<const char*> (p.data.getData()), static_cast<unsigned int> (p.data.getSize())));
                m.insert ("mimeType", toTag (p.mimeType.isNotEmpty() ? p.mimeType : juce::String ("image/jpeg")));
                m.insert ("description", toTag (p.description));
                m.insert ("pictureType", toTag (p.type.isNotEmpty() ? p.type : juce::String ("Front Cover")));
                list.append (m);
            }
            return list;
        }

        /** Pone un campo en la tabla (vacío = se quita la clave). */
        void putKey (TagLib::PropertyMap& props, const char* key, const juce::String& value)
        {
            if (value.trim().isEmpty())
                props.erase (key);
            else
                props.replace (key, TagLib::StringList (toTag (value.trim())));
        }

        /** Escribe solo lo que cambia respecto a lo que hay (así se conservan los valores múltiples y el resto). */
        void applyFields (TagLib::PropertyMap& props, const TagSet& wanted, const juce::File& f)
        {
            const auto current = tagsFrom (props, f);
            for (int i = 0; i < numFields; ++i)
            {
                const auto field = static_cast<Field> (i);
                if (const auto* key = keyFor (field); key != nullptr && current.get (field) != wanted.get (field))
                    putKey (props, key, wanted.get (field));
            }
            auto numbers = [&] (Field number, Field total, const char* key, const char* totalKey, const char* altTotalKey)
            {
                if (current.get (number) == wanted.get (number) && current.get (total) == wanted.get (total))
                    return;
                const auto& n = wanted.get (number);
                const auto& t = wanted.get (total);
                if (usesVorbisComments (f))
                {
                    putKey (props, key, n);
                    const bool alt = props.contains (altTotalKey) && ! props.contains (totalKey);
                    putKey (props, alt ? altTotalKey : totalKey, t);
                }
                else
                {
                    putKey (props, key, n.isEmpty() ? juce::String() : (t.isEmpty() ? n : n + "/" + t));
                }
            };
            numbers (Field::track, Field::trackTotal, "TRACKNUMBER", "TRACKTOTAL", "TOTALTRACKS");
            numbers (Field::disc, Field::discTotal, "DISCNUMBER", "DISCTOTAL", "TOTALDISCS");
        }

        /** Guarda (en MP3, ID3v2.3: lo leen el Explorador de Windows, los coches y los móviles antiguos). */
        bool saveRef (TagLib::FileRef& ref)
        {
            if (auto* mp3 = dynamic_cast<TagLib::MPEG::File*> (ref.file()))
            {
                const int which = TagLib::MPEG::File::ID3v2 | (mp3->hasID3v1Tag() ? TagLib::MPEG::File::ID3v1 : 0);
                return mp3->save (which, TagLib::File::StripNone, TagLib::ID3v2::v3, TagLib::File::DoNotDuplicate);
            }
            return ref.save();
        }

        juce::String formatName (const juce::File& f)
        {
            const auto e = extensionOf (f).substring (1).toUpperCase();
            if (e == "M4A" || e == "MP4" || e == "M4B") return "M4A (MP4)";
            if (e == "OGG" || e == "OGA") return "Ogg Vorbis";
            if (e == "AIF" || e == "AIFF") return "AIFF";
            return e;
        }
    }

    // =====================================================================================
    const char* fieldLabel (Field f) noexcept
    {
        switch (f)
        {
            case Field::title:       return "Título";
            case Field::artist:      return "Artista";
            case Field::album:       return "Álbum";
            case Field::albumArtist: return "Artista del álbum";
            case Field::year:        return "Año";
            case Field::track:       return "Pista";
            case Field::trackTotal:  return "Total de pistas";
            case Field::disc:        return "Disco";
            case Field::discTotal:   return "Total de discos";
            case Field::genre:       return "Género";
            case Field::composer:    return "Compositor";
            case Field::bpm:         return "BPM";
            case Field::comment:     return "Comentario";
            case Field::lyrics:      return "Letra";
            case Field::count:       break;
        }
        return "";
    }

    const Picture* TagSet::frontCover() const noexcept
    {
        for (const auto& p : pictures)
            if (p.type.equalsIgnoreCase ("Front Cover"))
                return &p;
        return pictures.empty() ? nullptr : &pictures.front();
    }

    const juce::StringArray& supportedExtensions()
    {
        static const juce::StringArray list { ".mp3", ".flac", ".ogg", ".oga", ".opus", ".m4a", ".m4b", ".mp4", ".aac",
                                              ".wav", ".aif", ".aiff", ".wma", ".ape", ".wv", ".mpc", ".spx", ".dsf", ".mka" };
        return list;
    }

    bool isSupported (const juce::File& f)
    {
        return supportedExtensions().contains (extensionOf (f));
    }

    juce::String filePatterns()
    {
        juce::StringArray p;
        for (const auto& e : supportedExtensions())
            p.add ("*" + e);
        return p.joinIntoString (";");
    }

    FileInfo read (const juce::File& file)
    {
        FileInfo info;
        info.file = file;
        info.format = formatName (file);
        if (! file.existsAsFile())
        {
            info.error = u ("El archivo no existe.");
            return info;
        }
        if (! isSupported (file))
        {
            info.error = u ("Este tipo de archivo no lleva etiquetas que se puedan editar.");
            return info;
        }
        auto ref = openRef (file);
        if (ref.isNull())
        {
            info.error = u ("No se pueden leer las etiquetas (el archivo está dañado o no es lo que dice su extensión).");
            return info;
        }
        // TagLib abre algunos archivos que no son audio (un texto con extensión .mp3): sin datos de audio, se rechaza
        const auto* props = ref.audioProperties();
        if (props == nullptr || (props->lengthInMilliseconds() <= 0 && props->sampleRate() <= 0))
        {
            info.error = u ("No parece un archivo de audio válido.");
            return info;
        }
        info.tags = tagsFrom (ref.properties(), file);
        info.tags.pictures = picturesFrom (ref);
        const auto e = extensionOf (file);
        info.picturesSupported = e != ".aac" && e != ".mka" && e != ".dsf" && e != ".spx";
        if (const auto* ap = ref.audioProperties())
        {
            info.seconds = ap->lengthInMilliseconds() / 1000.0;
            info.bitrateKbps = ap->bitrate();
            info.sampleRate = ap->sampleRate();
            info.channels = ap->channels();
        }
        info.ok = true;
        return info;
    }

    juce::String write (const juce::File& file, const TagSet& tags, bool writePictures)
    {
        if (! file.existsAsFile())
            return u ("El archivo ya no existe.");
        if (! isSupported (file))
            return u ("Este tipo de archivo no lleva etiquetas que se puedan editar.");
        if (! file.hasWriteAccess())
            return u ("El archivo es de solo lectura.");
        if (const auto original = read (file); ! original.ok)
            return original.error;

        // Copia de trabajo junto al original (misma extensión, para que TagLib reconozca el formato)
        auto temp = file.getSiblingFile (file.getFileNameWithoutExtension() + ".amtpart" + file.getFileExtension());
        for (int i = 2; temp.exists(); ++i)
            temp = file.getSiblingFile (file.getFileNameWithoutExtension() + ".amtpart" + juce::String (i) + file.getFileExtension());
        if (! file.copyFileTo (temp))
            return u ("No se puede escribir en la carpeta del archivo.");

        auto fail = [&temp] (const juce::String& message)
        {
            temp.deleteFile();
            return message;
        };
        {
            auto ref = openRef (temp, false);
            if (ref.isNull())
                return fail (u ("No se pueden leer las etiquetas del archivo."));
            auto props = ref.properties();
            applyFields (props, tags, file);
            ref.setProperties (props);
            if (writePictures && ! ref.setComplexProperties ("PICTURE", toComplex (tags.pictures)) && ! tags.pictures.empty())
                return fail (u ("Este formato no guarda imágenes."));
            if (! saveRef (ref))
                return fail (u ("No se han podido guardar las etiquetas."));
        }

        // Comprobación: se vuelve a leer la copia
        const auto check = read (temp);
        if (! check.ok)
            return fail (u ("La comprobación ha fallado: ") + check.error);
        for (int i = 0; i < numFields; ++i)
        {
            const auto f = static_cast<Field> (i);
            const bool numberField = f == Field::track || f == Field::disc || f == Field::trackTotal || f == Field::discTotal;
            const auto want = numberField ? cleanNumber (tags.get (f)) : tags.get (f);
            if (check.tags.get (f) != want)
                return fail (u ("La comprobación ha fallado en «") + u (fieldLabel (f)) + u ("»: este formato no guarda ese dato tal cual."));
        }
        if (writePictures && check.tags.pictures.size() != tags.pictures.size())
            return fail (u ("La comprobación de la carátula ha fallado."));

        if (! temp.replaceFileIn (file))
            return fail (u ("No se ha podido sustituir el archivo (¿está abierto en otro programa?). El original no ha cambiado."));
        return {};
    }

    juce::String copy (const juce::File& from, const juce::File& to, const Picture* replacementCover, bool dropPictures)
    {
        if (! isSupported (to))
            return u ("El formato de destino no lleva etiquetas.");
        const bool withCover = replacementCover != nullptr && ! replacementCover->data.isEmpty();
        // El original puede no tener etiquetas legibles (un vídeo, un WAV sin etiquetas...): entonces solo va la imagen
        TagLib::FileRef src;
        if (isSupported (from))
            src = openRef (from, false);
        if (src.isNull() && ! withCover)
            return {};
        auto dst = openRef (to, false);
        if (dst.isNull())
            return u ("No se pueden escribir las etiquetas en el resultado.");
        if (! src.isNull())
        {
            auto props = src.properties();
            const auto wanted = tagsFrom (props, from);
            // Totales de pista y disco al estilo del formato de destino
            if (! usesVorbisComments (to))
                for (const char* k : { "TRACKTOTAL", "TOTALTRACKS", "DISCTOTAL", "TOTALDISCS" })
                    props.erase (k);
            auto dstProps = dst.properties();
            for (const auto& [key, values] : props)
                dstProps.replace (key, values);
            applyFields (dstProps, wanted, to);
            dst.setProperties (dstProps);
        }
        std::vector<Picture> pictures;
        if (! dropPictures)
        {
            if (withCover)
                pictures.push_back (*replacementCover);
            else if (! src.isNull())
                pictures = picturesFrom (src);
        }
        dst.setComplexProperties ("PICTURE", toComplex (pictures));
        if (! saveRef (dst))
            return u ("No se han podido guardar las etiquetas en el resultado.");
        return {};
    }

    juce::String loadPicture (const juce::File& image, Picture& out)
    {
        if (! image.existsAsFile())
            return u ("La imagen no existe.");
        if (image.getSize() > 20 * 1024 * 1024)
            return u ("La imagen pasa de 20 MB.");
        juce::MemoryBlock data;
        if (! image.loadFileAsData (data) || data.getSize() < 8)
            return u ("No se puede leer la imagen.");
        const auto* b = static_cast<const unsigned char*> (data.getData());
        if (b[0] == 0xFF && b[1] == 0xD8)
            out.mimeType = "image/jpeg";
        else if (b[0] == 0x89 && b[1] == 'P' && b[2] == 'N' && b[3] == 'G')
            out.mimeType = "image/png";
        else
            return u ("La carátula tiene que ser JPEG o PNG.");
        out.data = std::move (data);
        out.type = "Front Cover";
        out.description = {};
        return {};
    }

    juce::String extensionFor (const Picture& p)
    {
        return p.mimeType.containsIgnoreCase ("png") ? ".png" : ".jpg";
    }

    // =====================================================================================
    namespace
    {
        struct PatternKey { const char* name; Field field; bool numeric; };
        const std::vector<PatternKey>& patternKeys()
        {
            static const std::vector<PatternKey> keys {
                { "titulo", Field::title, false }, { "artista", Field::artist, false }, { "album", Field::album, false },
                { "artistaalbum", Field::albumArtist, false }, { "año", Field::year, true }, { "ano", Field::year, true },
                { "pista", Field::track, true }, { "disco", Field::disc, true }, { "genero", Field::genre, false },
                { "compositor", Field::composer, false },
                // Las mismas claves en inglés (la interfaz en inglés las muestra así)
                { "title", Field::title, false }, { "artist", Field::artist, false },
                { "albumartist", Field::albumArtist, false }, { "year", Field::year, true },
                { "track", Field::track, true }, { "disc", Field::disc, true }, { "genre", Field::genre, false },
                { "composer", Field::composer, false },
            };
            return keys;
        }

        /** Clave sin tildes ni mayúsculas ("Título" -> "titulo"; la ñ se queda). */
        juce::String normaliseKey (juce::String k)
        {
            k = k.trim().toLowerCase();
            const char* from[] = { "á", "é", "í", "ó", "ú", "ü" };
            const char* to[] = { "a", "e", "i", "o", "u", "u" };
            for (size_t i = 0; i < std::size (from); ++i)
                k = k.replace (juce::String::fromUTF8 (from[i]), to[i]);
            return k.removeCharacters (" _-");
        }

        const PatternKey* findKey (const juce::String& raw)
        {
            const auto k = normaliseKey (raw);
            for (const auto& pk : patternKeys())
                if (k == normaliseKey (juce::String::fromUTF8 (pk.name)))
                    return &pk;
            return nullptr;
        }
    }

    juce::String nameFromPattern (const juce::String& pattern, const TagSet& tags)
    {
        juce::String out;
        int i = 0;
        while (i < pattern.length())
        {
            const auto open = pattern.indexOfChar (i, '{');
            const auto close = open >= 0 ? pattern.indexOfChar (open, '}') : -1;
            if (open < 0 || close < 0)
            {
                out << pattern.substring (i);
                break;
            }
            out << pattern.substring (i, open);
            const auto keyText = pattern.substring (open + 1, close);
            if (const auto* key = findKey (keyText))
            {
                auto v = tags.get (key->field);
                if ((key->field == Field::track || key->field == Field::disc) && v.containsOnly ("0123456789") && v.isNotEmpty())
                    v = v.paddedLeft ('0', key->field == Field::track ? 2 : 1);
                out << v;
            }
            else
            {
                out << "{" << keyText << "}";
            }
            i = close + 1;
        }
        // Sin caracteres que Windows no admite ni puntos o espacios al final
        out = juce::File::createLegalFileName (out.replaceCharacters ("/\\", "--")).trim();
        while (out.endsWithChar ('.'))
            out = out.dropLastCharacters (1).trim();
        return out;
    }

    bool parseFileName (const juce::String& pattern, const juce::String& fileName, TagSet& tags)
    {
        std::string regex = "^";
        std::vector<Field> fields;
        int i = 0;
        auto escape = [] (const juce::String& literal)
        {
            std::string r;
            for (const char c : literal.toStdString())
            {
                if (std::string ("\\^$.|?*+()[]{}").find (c) != std::string::npos)
                    r += '\\';
                r += c;
            }
            return r;
        };
        while (i < pattern.length())
        {
            const auto open = pattern.indexOfChar (i, '{');
            const auto close = open >= 0 ? pattern.indexOfChar (open, '}') : -1;
            if (open < 0 || close < 0)
            {
                regex += escape (pattern.substring (i));
                break;
            }
            regex += escape (pattern.substring (i, open));
            const auto* key = findKey (pattern.substring (open + 1, close));
            if (key == nullptr)
                return false;
            regex += key->numeric ? "\\s*(\\d+)\\s*" : "(.+?)";
            fields.push_back (key->field);
            i = close + 1;
        }
        regex += "$";
        if (fields.empty())
            return false;
        try
        {
            const std::regex re (regex);
            std::smatch m;
            const auto name = fileName.toStdString();
            if (! std::regex_match (name, m, re))
                return false;
            for (size_t k = 0; k < fields.size(); ++k)
            {
                auto v = juce::String::fromUTF8 (m[k + 1].str().c_str()).trim();
                if (fields[k] == Field::track || fields[k] == Field::disc)
                    v = cleanNumber (v);
                tags.set (fields[k], v);
            }
            return true;
        }
        catch (const std::regex_error&)
        {
            return false;
        }
    }

    juce::String patternHelp()
    {
        return u ("{titulo} {artista} {album} {artistaalbum} {año} {pista} {disco} {genero} {compositor}");
    }

    const juce::StringArray& commonGenres()
    {
        static const juce::StringArray list {
            "Alternative", "Ambient", "Audiobook", "Blues", "Bossa Nova", "Chill-out", "Classical", "Country", "Cumbia", "Dance",
            "Disco", "Drum & Bass", "Dubstep", "Electronic", "Flamenco", "Folk", "Funk", "Gospel", "Hard Rock", "Heavy Metal",
            "Hip-Hop", "House", "Indie", "Jazz", "Latin", "Lo-fi", "Metal", "New Age", "Podcast", "Pop", "Punk", "R&B",
            "Rap", "Reggae", "Reggaeton", "Rock", "Rumba", "Salsa", "Soul", "Soundtrack", "Tango", "Techno", "Trance",
            "Trap", "World"
        };
        return list;
    }
}
