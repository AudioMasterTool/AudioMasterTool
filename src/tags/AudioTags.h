#pragma once

#include <juce_core/juce_core.h>

#include <array>
#include <vector>

namespace amt::tags
{
    /** Campos que se editan (el resto de etiquetas del archivo se conservan tal cual). */
    enum class Field
    {
        title, artist, album, albumArtist, year, track, trackTotal, disc, discTotal,
        genre, composer, bpm, comment, lyrics,
        count
    };
    constexpr int numFields = static_cast<int> (Field::count);

    /** Nombre del campo para la interfaz (UTF-8). */
    const char* fieldLabel (Field f) noexcept;

    /** Imagen guardada en el archivo (carátula, contraportada...). */
    struct Picture
    {
        juce::MemoryBlock data;
        juce::String mimeType;          // image/jpeg, image/png
        juce::String description;
        juce::String type = "Front Cover";

        bool operator== (const Picture& o) const { return data == o.data && mimeType == o.mimeType && description == o.description && type == o.type; }
    };

    /** Etiquetas de un archivo. Los valores múltiples (varios artistas o géneros) van separados por "; ". */
    struct TagSet
    {
        std::array<juce::String, static_cast<size_t> (numFields)> values;
        std::vector<Picture> pictures;

        const juce::String& get (Field f) const noexcept { return values[static_cast<size_t> (f)]; }
        void set (Field f, const juce::String& v) { values[static_cast<size_t> (f)] = v.trim(); }
        /** La carátula delantera (o la primera imagen), nullptr si no hay. */
        const Picture* frontCover() const noexcept;
        bool operator== (const TagSet& o) const { return values == o.values && pictures == o.pictures; }
        bool operator!= (const TagSet& o) const { return ! (*this == o); }
    };

    /** Lo que se lee de un archivo. */
    struct FileInfo
    {
        juce::File file;
        bool ok = false;
        juce::String error;
        TagSet tags;
        juce::String format;             // "MP3", "FLAC"...
        bool picturesSupported = false;  // el formato guarda imágenes
        double seconds = 0.0;
        int bitrateKbps = 0, sampleRate = 0, channels = 0;
    };

    /** Extensiones que se pueden etiquetar (en minúsculas, con punto). */
    const juce::StringArray& supportedExtensions();
    bool isSupported (const juce::File& f);
    /** Patrón para los diálogos de abrir ("*.mp3;*.flac;..."). */
    juce::String filePatterns();

    FileInfo read (const juce::File& file);

    /**
        Escribe las etiquetas. Se trabaja sobre una copia junto al original que se comprueba
        leyéndola de nuevo y solo entonces sustituye al original: si algo falla, el archivo queda
        como estaba. Las etiquetas que no son de los campos editables se conservan.
        Con 'writePictures' a false, las imágenes del archivo no se tocan.
        Devuelve un error (vacío si todo va bien).
    */
    juce::String write (const juce::File& file, const TagSet& tags, bool writePictures = true);

    /**
        Copia las etiquetas y las imágenes de un archivo a otro (el conversor). Si 'replacementCover'
        tiene datos, se pone esa carátula en vez de las del original; con 'dropPictures', ninguna.
    */
    juce::String copy (const juce::File& from, const juce::File& to, const Picture* replacementCover = nullptr, bool dropPictures = false);

    /** Lee una imagen JPEG o PNG para usarla de carátula (error si no lo es o pasa de 20 MB). */
    juce::String loadPicture (const juce::File& image, Picture& out);
    /** Extensión de archivo para una imagen (".jpg" o ".png"). */
    juce::String extensionFor (const Picture& p);

    // --- Patrones de nombre: {titulo} {artista} {album} {artistaalbum} {año} {pista} {disco} {genero} {compositor}
    /** Nombre de archivo a partir de las etiquetas (sin extensión, con caracteres no válidos quitados). */
    juce::String nameFromPattern (const juce::String& pattern, const TagSet& tags);
    /** Rellena campos a partir del nombre (sin extensión). Devuelve false si el nombre no encaja con el patrón. */
    bool parseFileName (const juce::String& pattern, const juce::String& fileName, TagSet& tags);
    /** Las claves que entiende el patrón, para la ayuda. */
    juce::String patternHelp();

    /** Géneros habituales para la lista desplegable. */
    const juce::StringArray& commonGenres();
}
