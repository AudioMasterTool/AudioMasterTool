#include "app/ToolCatalog.h"

#include <algorithm>

namespace amt::app
{
    namespace
    {
        constexpr const char* hiddenKey = "app.hiddenTools";
    }

    const char* groupName (ToolGroup group) noexcept
    {
        switch (group)
        {
            case ToolGroup::produce: return "Componer y grabar";
            case ToolGroup::audio:   return "Tratar el audio";
            case ToolGroup::perform: return "Tocar y pinchar";
            case ToolGroup::program: return "Programa";
        }
        return "";
    }

    const std::vector<Tool>& tools()
    {
        static const std::vector<Tool> list {
            { "studio", "Estudio", "Graba por pistas con metrónomo y pedalera de efectos",
              "Graba guitarra, voz, teclado o cualquier entrada encima de lo ya grabado, con efectos de pedal y metrónomo que no se graba.",
              ui::Icon::studio, ToolGroup::produce, { "drums", "instruments" } },
            { "drums", "Caja de ritmos", "Patrones, compases irregulares, swing y canciones",
              "Programa ritmos en cualquier compás, con kit incluido o baterías de la biblioteca, y tócalos junto al estudio.",
              ui::Icon::drum, ToolGroup::produce, {} },
            { "compose", "Composición", "Progresiones, círculo de quintas, acordes y escalas",
              "Busca acordes que suenen bien juntos, mira cómo se tocan en guitarra y piano, y lleva la progresión al estudio o a partitura.",
              ui::Icon::compose, ToolGroup::produce, {} },
            { "score", "Partituras", "Pentagrama, tablatura, batería y cifrado",
              "Escribe o importa partituras, tócalas con los instrumentos que elijas y expórtalas a PDF, MusicXML, MIDI o audio.",
              ui::Icon::score, ToolGroup::produce, {} },
            { "instruments", "Instrumentos", "Toca bibliotecas SFZ, SoundFont y plugins VST3",
              "Carga instrumentos de tu biblioteca y tócalos con tu teclado MIDI, el ratón o el teclado del ordenador.",
              ui::Icon::piano, ToolGroup::produce, {} },
            { "content", "Biblioteca", "Instrumentos y plugins gratuitos para descargar",
              "Pianos, guitarras, bajos, baterías, cuerdas, vientos y plugins, con su licencia marcada para saber qué puedes publicar.",
              ui::Icon::library, ToolGroup::produce, {} },
            { "editor", "Editor de audio", "Corta, pega, efectos, tempo, tono y quita ruido",
              "Edita un archivo suelto: recorta, corta y pega, fundidos, volumen, tempo, tono, efectos, normalizar, quitar ruido y lotes, con deshacer.",
              ui::Icon::editor, ToolGroup::audio, {} },
            { "mastering", "Masterizar", "Volumen final, tono y dinámica, con comparación A/B",
              "Deja tu mezcla lista para publicar: estilo, sonoridad final, ecualización, multibanda, igualar a una canción de referencia y lotes.",
              ui::Icon::mastering, ToolGroup::audio, {} },
            { "analysis", "Analizar", "Tempo, compás, tonalidad, acordes y sonoridad",
              "Saca los acordes, el tempo y la tonalidad de una canción, escúchala con los acordes en pantalla y llévalos a una partitura.",
              ui::Icon::analysis, ToolGroup::audio, {} },
            { "separator", "Separar pistas", "Voz, batería, bajo y resto, con IA",
              "Separa una canción en voz, batería, bajo y el resto para quitar la voz, practicar sin un instrumento o remezclar.",
              ui::Icon::stems, ToolGroup::audio, {} },
            { "converter", "Conversor", "Audio y vídeo a cualquier formato, por lotes",
              "WAV, FLAC, MP3, AAC, Ogg, Opus, ALAC, AIFF y RAW. Arrastra archivos o carpetas enteras.",
              ui::Icon::converter, ToolGroup::audio, {} },
            { "tags", "Etiquetas", "Título, artista, álbum, carátula... de tus canciones",
              "Pon o corrige el título, el artista, el álbum, el número de pista y la carátula de MP3, FLAC, M4A, Ogg y WAV, de uno en uno o muchos a la vez.",
              ui::Icon::tag, ToolGroup::audio, {} },
            { "internet", "Descargas", "Audio y vídeo de webs, y el audio de tus vídeos",
              "Baja el audio o el vídeo de una página de internet y sepáralo, o saca el audio de un vídeo de tu equipo.",
              ui::Icon::globe, ToolGroup::audio, {} },
            { "dj", "Mesa de DJ", "Platos con scratch, mezcla automática y grabación de la sesión",
              "Mezcla como un DJ: platos con scratch, SYNC, bucles, efectos y florituras al tempo, mezcla automática en compás o Auto DJ, y graba tu sesión con su lista de temas.",
              ui::Icon::dj, ToolGroup::perform, {} },
            { "practice", "Práctica", "Cambia el tempo y el tono de una canción",
              "Ralentiza un solo sin cambiar el tono, súbelo o bájalo de tono y repite un tramo A-B hasta sacarlo.",
              ui::Icon::practice, ToolGroup::perform, {} },
            { "metronome", "Metrónomo", "Tempo, compás, acentos y subdivisiones",
              "De 20 a 300 BPM, compases de 1 a 16 tiempos, subdivisiones, acentos por tiempo y tap tempo.",
              ui::Icon::metronome, ToolGroup::perform, {} },
            { "tuner", "Afinador", "Cromático y por instrumento",
              "Guitarra, bajo, ukelele, violín y más. La4 ajustable y notación C D E o Do Re Mi.",
              ui::Icon::tuner, ToolGroup::perform, {} },
            { "learn", "Aprender", "Curso de autoproducción: de la idea a publicar",
              "Aprende a producirte tú: fundamentos del sonido, grabar, editar, mezclar, masterizar y publicar, con prácticas en cada herramienta.",
              ui::Icon::learn, ToolGroup::program, {} },
            { "help", "Ayuda", "Cómo se usa cada herramienta, atajos y soluciones",
              "Guía detallada con buscador. Además, mantén Alt sobre cualquier cosa para ver qué hace (F1 la deja fija).",
              ui::Icon::help, ToolGroup::program, {} },
            { "devices", "Dispositivos", "Teclados MIDI e instrumentos conectados al PC",
              "Detecta teclados MIDI (USB, Bluetooth) y muestra en qué entrada está cada instrumento.",
              ui::Icon::plug, ToolGroup::program, {} },
            { "audio", "Ajustes", "Idioma, tarjeta de sonido, canales y latencia",
              "Elige el idioma del programa (español o inglés), la tarjeta de sonido, las entradas y salidas y el tamaño de búfer.",
              ui::Icon::gear, ToolGroup::program, {} },
            { "about", "Acerca de", "Versión, actualizaciones y licencias",
              "Comprueba si hay una versión nueva e instálala sin perder tus ajustes ni proyectos.",
              ui::Icon::refresh, ToolGroup::program, {} },
        };
        return list;
    }

    const Tool* findTool (const juce::String& id)
    {
        for (const auto& t : tools())
            if (id == t.id)
                return &t;
        return nullptr;
    }

    const std::vector<Profile>& profiles()
    {
        static const std::vector<Profile> list {
            { "record", "Grabar y producir canciones", "Grabar voz e instrumentos por pistas, programar baterías, mezclar y masterizar.",
              ui::Icon::studio, { "studio", "drums", "compose", "instruments", "content", "editor", "mastering", "metronome", "tuner" } },
            { "compose", "Componer y escribir partituras", "Acordes y progresiones, partitura y tablatura, e instrumentos para oírlo.",
              ui::Icon::compose, { "studio", "drums", "compose", "score", "instruments", "content", "metronome" } },
            { "dj", "Pinchar", "Dos platos, mezcla automática y tu música ordenada y etiquetada.",
              ui::Icon::dj, { "analysis", "converter", "tags", "internet", "dj" } },
            { "practice", "Practicar y tocar encima de canciones", "Bajar el tempo, repetir tramos, sacar los acordes y quitar un instrumento.",
              ui::Icon::practice, { "score", "analysis", "separator", "practice", "metronome", "tuner" } },
            { "edit", "Editar, limpiar y masterizar audio", "Cortar, quitar ruido, convertir, etiquetar y dejar el volumen final listo.",
              ui::Icon::editor, { "editor", "mastering", "analysis", "separator", "converter", "tags", "internet" } },
        };
        return list;
    }

    juce::StringArray allChoosableTools()
    {
        juce::StringArray all;
        for (const auto& t : tools())
            if (! t.alwaysShown())
                all.add (t.id);
        return all;
    }

    juce::StringArray chosenTools (const juce::PropertiesFile& settings)
    {
        if (! settings.containsKey (hiddenKey))
            return allChoosableTools();
        // Lo guardado es lo que se quitó: así una herramienta nueva, de otra versión, se ve
        const auto removed = juce::StringArray::fromTokens (settings.getValue (hiddenKey), "|", {});
        auto ids = allChoosableTools();
        ids.strings.removeIf ([&removed] (const juce::String& id) { return removed.contains (id); });
        return ids;
    }

    void setChosenTools (juce::PropertiesFile& settings, const juce::StringArray& ids)
    {
        auto removed = allChoosableTools();
        removed.strings.removeIf ([&ids] (const juce::String& id) { return ids.contains (id); });
        settings.setValue (hiddenKey, removed.joinIntoString ("|"));
    }

    juce::StringArray toolsOfProfiles (const juce::StringArray& profileIds)
    {
        auto ids = allChoosableTools();
        ids.strings.removeIf ([&profileIds] (const juce::String& id)
        {
            for (const auto& p : profiles())
                if (profileIds.contains (p.id))
                    for (const auto* tool : p.tools)
                        if (id == tool)
                            return false;
            return true;
        });
        return ids;
    }

    juce::StringArray profilesIn (const juce::StringArray& toolIds)
    {
        juce::StringArray ids;
        for (const auto& p : profiles())
            if (std::all_of (p.tools.begin(), p.tools.end(), [&toolIds] (const char* tool) { return toolIds.contains (tool); }))
                ids.add (p.id);
        return ids;
    }
}
