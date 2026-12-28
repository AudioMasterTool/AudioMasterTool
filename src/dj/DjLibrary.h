#pragma once

#include "dj/DjWave.h"

#include <juce_core/juce_core.h>

#include <array>
#include <functional>
#include <map>
#include <vector>

namespace amt::dj
{
    constexpr int numHotCues = 8, numSavedLoops = 8;

    /** Punto de memoria de una canción. */
    struct HotCue
    {
        double at = -1.0;                 // segundos; negativo = vacío
        juce::String name;
        juce::uint32 colour = 0;          // ARGB; 0 = el de su número
        bool isSet() const noexcept { return at >= 0.0; }
        bool operator== (const HotCue&) const = default;
    };

    /** Bucle guardado. */
    struct SavedLoop
    {
        double a = -1.0, b = -1.0;
        juce::String name;
        bool isSet() const noexcept { return a >= 0.0 && b > a; }
        bool operator== (const SavedLoop&) const = default;
    };

    /** Lo que se sabe de una canción: etiquetas, análisis, marcas y uso. */
    struct TrackRecord
    {
        juce::int64 size = 0, modified = 0;          // para saber si el archivo ha cambiado
        juce::int64 added = 0, lastPlayed = 0;       // milisegundos (0 = nunca)
        bool tagsRead = false, analysed = false;
        juce::String title, artist, album, genre, year, comment;
        double duration = 0.0;
        double bpm = 0.0, lufs = -100.0;
        std::vector<double> beats;
        juce::String key, camelot, mini;             // 'mini': onda en miniatura (DjWave)
        double cue = 0.0;
        std::array<HotCue, numHotCues> hot;
        std::array<SavedLoop, numSavedLoops> loops;
        int rating = 0;                              // 0..5
        juce::uint32 colour = 0;                     // ARGB; 0 = sin color
        int plays = 0;
    };

    /** Condiciones de una lista inteligente; las vacías no cuentan. */
    struct SmartRule
    {
        juce::String text;                           // en título, artista, álbum o comentario
        juce::String genre;
        double bpmFrom = 0.0, bpmTo = 0.0;
        juce::String camelot;                        // compatible con este código
        int minRating = 0;
        int addedDays = 0;                           // añadida en los últimos días
        bool neverPlayed = false;
        bool operator== (const SmartRule&) const = default;
    };

    struct Playlist
    {
        juce::String name;
        std::vector<juce::String> paths;
    };
    struct SmartList
    {
        juce::String name;
        SmartRule rule;
    };
    /** Una sesión: lo que ha sonado desde que se abrió la mesa. */
    struct Session
    {
        juce::int64 started = 0;
        std::vector<std::pair<juce::int64, juce::String>> plays;       // cuándo y qué archivo
    };

    /**
        Biblioteca de la mesa de DJ: datos de las canciones, listas, listas inteligentes, lista de preparación e
        historial. Todo en memoria y en dos XML junto a los ajustes. No es segura entre hilos: hilo de interfaz.
    */
    class Library
    {
    public:
        // --- Canciones ----------------------------------------------------------------------
        /** Datos de un archivo; si ha cambiado desde el análisis, se olvida lo analizado (las marcas se quedan). */
        TrackRecord& touch (const juce::String& path, juce::int64 size, juce::int64 modified);
        TrackRecord& touch (const juce::File& f) { return touch (f.getFullPathName(), f.getSize(), f.getLastModificationTime().toMilliseconds()); }
        TrackRecord* find (const juce::String& path);
        const TrackRecord* find (const juce::String& path) const;
        const std::map<juce::String, TrackRecord>& tracks() const noexcept { return records; }
        /** Título para enseñar: el de las etiquetas o el nombre del archivo. */
        static juce::String displayTitle (const juce::String& path, const TrackRecord* r);
        /** ¿Están todas las palabras en el título, el artista, el álbum, el género, el comentario o el nombre? */
        static bool matches (const juce::String& path, const TrackRecord* r, const juce::StringArray& lowerCaseWords);
        bool matches (const TrackRecord& r, const SmartRule& rule, const juce::String& path, juce::int64 now) const;

        // --- Listas ----------------------------------------------------------------------------
        std::vector<Playlist> playlists;
        std::vector<SmartList> smartLists;
        std::vector<juce::String> prepare;
        std::vector<Session> history;                // la última es la de ahora
        juce::String uniqueListName (const juce::String& wanted) const;
        std::vector<juce::String> smartTracks (const SmartRule& rule, juce::int64 now) const;
        /** Apunta una canción en el historial de la sesión 'started' y le suma una vez. */
        void logPlay (const juce::String& path, juce::int64 now, juce::int64 sessionStarted);
        static constexpr size_t maxSessions = 200;

        // --- Archivos ------------------------------------------------------------------------
        /** Entiende también el archivo de las versiones anteriores (cuatro memorias, sin etiquetas). */
        void loadTracks (const juce::File& xml);
        bool saveTracks (const juce::File& xml) const;
        void loadLists (const juce::File& xml);
        bool saveLists (const juce::File& xml) const;

        /** Importa la colección que exporta rekordbox (XML): datos, rejillas, marcas, bucles y listas. */
        struct ImportResult { int tracks = 0, missing = 0, lists = 0; juce::String error; };
        ImportResult importRekordbox (const juce::File& xml);
        /** Lista M3U o M3U8. Las rutas relativas parten de la carpeta del archivo. */
        ImportResult importM3u (const juce::File& file);
        bool exportM3u (const juce::File& file, const std::vector<juce::String>& paths) const;

    private:
        std::map<juce::String, TrackRecord> records;
    };

    /**
        Rejilla para mezclar: si la canción va a tempo fijo (casi todo lo hecho con máquina o con claqueta), la recta que
        pasa por la mayoría de los pulsos detectados, aunque el análisis se despiste en las partes sin batería. Cubre la
        canción entera y empieza en un primero de compás (el pulso 0 de lo detectado lo era). Si el tempo cambia de
        verdad (grabado en directo), se deja lo detectado y devuelve false.
        El análisis salta a veces al contratiempo durante un trozo: con 'wave', el pulso es donde pegan los graves (el
        bombo); sin ella, donde cayó la mayoría.
    */
    bool steadyGrid (std::vector<double>& beats, double& bpm, double duration, const BandWave* wave = nullptr);
    /** Deja el tempo entre 70 y 190, como los programas de DJ: un tema a 124 no se cuenta a 62. */
    void usualTempo (std::vector<double>& beats, double& bpm);

    /** Rejilla recta que cubre la canción, con un pulso en 'anchor' que es primero de compás. */
    std::vector<double> straightGrid (double anchor, double period, double duration);
}
