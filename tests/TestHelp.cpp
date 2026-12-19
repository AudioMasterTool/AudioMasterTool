#include "TestFramework.h"
#include "help/HelpDoc.h"

#include <algorithm>
#include <fstream>
#include <sstream>

using namespace amt::help;

TEST_CASE ("Ayuda: temas, apartados, viñetas y párrafos")
{
    const auto topics = parse ("texto suelto\n# Uno\nPrimer **párrafo**.\n\n## Apartado\n- viñeta 1\n* viñeta 2\notro\n# Dos\r\n- x\r\n");
    CHECK (topics.size() == 2);
    if (topics.size() != 2)
        return;
    CHECK (topics[0].title == "Uno");
    CHECK (topics[0].blocks.size() == 5);
    if (topics[0].blocks.size() != 5)
        return;
    CHECK (topics[0].blocks[0].kind == BlockKind::paragraph);
    CHECK (topics[0].blocks[1].kind == BlockKind::heading);
    CHECK (topics[0].blocks[1].text == "Apartado");
    CHECK (topics[0].blocks[2].kind == BlockKind::bullet);
    CHECK (topics[0].blocks[3].text == "viñeta 2");
    CHECK (topics[1].title == "Dos");
    CHECK (topics[1].blocks.size() == 1);
    CHECK (topics[1].blocks[0].text == "x");
    CHECK (summary (topics[0]) == "Primer párrafo.");
    CHECK (summary (topics[1]).empty());
    CHECK (findTopic (topics, "Dos") == &topics[1]);
    CHECK (findTopic (topics, "Tres") == nullptr);
}

TEST_CASE ("Ayuda: búsqueda sin tildes ni mayúsculas")
{
    CHECK (fold ("**Canción** AÑEJA Ñandú ü") == "cancion aneja nandu u");
    CHECK (fold ("Á É Í Ó Ú") == "a e i o u");
    CHECK (contains ("Afinación automática de la voz", "AFINACION voz"));
    CHECK (contains ("Afinación automática de la voz", "  "));
    CHECK (! contains ("Afinación automática de la voz", "afinacion guitarra"));

    const auto topics = parse ("# Voz: afinación\n- El efecto **Cher**\n# Metrónomo\nTap tempo");
    CHECK (matches (topics[0], "cher"));
    CHECK (matches (topics[0], "afinacion"));
    CHECK (! matches (topics[1], "cher"));
    CHECK (matches (topics[1], ""));
}

TEST_CASE ("Ayuda: el documento incluido se lee entero")
{
    std::ifstream in (AMT_SOURCE_DIR "/resources/help/ayuda.md", std::ios::binary);
    CHECK (in.good());
    if (! in.good())
        return;
    std::stringstream ss;
    ss << in.rdbuf();
    const auto topics = parse (ss.str());
    CHECK (topics.size() >= 15);
    for (const char* t : { "Primeros pasos", "Ayuda con Alt y F1", "Estudio", "Pedalera y efectos", "Voz: afinación y efectos",
                           "Caja de ritmos", "Partituras", "Práctica", "Separar pistas", "Descargas", "Conversor",
                           "Metrónomo", "Afinador", "Instrumentos", "Biblioteca descargable", "Dispositivos",
                           "Ajustes de audio", "Actualizaciones", "Atajos de teclado", "Problemas frecuentes" })
    {
        const auto* topic = findTopic (topics, t);
        CHECK (topic != nullptr);
        if (topic != nullptr)
            CHECK (! summary (*topic).empty());
    }
    // Ningún tema vacío ni marcas sin cerrar
    for (const auto& t : topics)
    {
        CHECK (! t.blocks.empty());
        for (const auto& b : t.blocks)
        {
            size_t marks = 0;
            for (size_t i = 0; i + 1 < b.text.size(); ++i)
                if (b.text[i] == '*' && b.text[i + 1] == '*')
                {
                    ++marks;
                    ++i;
                }
            CHECK (marks % 2 == 0);
        }
    }
}

TEST_CASE ("Aprender: el curso se lee entero y cada práctica abre algo que existe")
{
    auto readFile = [] (const char* path)
    {
        std::ifstream in (path, std::ios::binary);
        std::stringstream ss;
        ss << in.rdbuf();
        return ss.str();
    };
    const auto lessons = parse (readFile (AMT_SOURCE_DIR "/resources/learn/aprender.md"));
    const auto helpTopics = parse (readFile (AMT_SOURCE_DIR "/resources/help/ayuda.md"));
    CHECK (lessons.size() >= 30);
    const std::vector<std::string> tools { "home", "studio", "drums", "score", "practice", "analysis", "mastering", "compose",
                                           "editor", "dj", "tags", "separator", "internet", "instruments", "content",
                                           "metronome", "tuner", "converter", "devices", "audio", "about", "help" };
    int sections = 0, practices = 0;
    for (const auto& lesson : lessons)
    {
        CHECK (! lesson.blocks.empty());
        if (isSectionTitle (lesson.title))
        {
            ++sections;
            continue;
        }
        bool hasPractice = false;
        for (const auto& b : lesson.blocks)
        {
            if (b.kind == BlockKind::paragraph && ! b.text.empty() && b.text[0] == '>')
            {
                const auto p = practiceOf (b);
                CHECK (p.has_value());
                if (! p)
                    continue;
                hasPractice = true;
                ++practices;
                if (p->isHelpTopic())
                    CHECK (findTopic (helpTopics, p->helpTopic()) != nullptr);
                else
                    CHECK (std::find (tools.begin(), tools.end(), p->target) != tools.end());
            }
        }
        CHECK (hasPractice);
    }
    CHECK (sections >= 9);
    CHECK (practices >= 30);
}
