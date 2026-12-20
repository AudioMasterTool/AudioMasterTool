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
                           "Ajustes", "Actualizaciones", "Atajos de teclado", "Problemas frecuentes" })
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

TEST_CASE ("Ayuda y Aprender en inglés: mismos temas y lecciones, en el mismo orden")
{
    auto readFile = [] (const char* path)
    {
        std::ifstream in (path, std::ios::binary);
        std::stringstream ss;
        ss << in.rdbuf();
        return ss.str();
    };
    const auto helpEs = parse (readFile (AMT_SOURCE_DIR "/resources/help/ayuda.md"));
    const auto helpEn = parse (readFile (AMT_SOURCE_DIR "/resources/help/help-en.md"));
    const auto learnEs = parse (readFile (AMT_SOURCE_DIR "/resources/learn/aprender.md"));
    const auto learnEn = parse (readFile (AMT_SOURCE_DIR "/resources/learn/learn-en.md"));

    // El programa busca los temas por su título en español y usa el que ocupa el mismo
    // lugar en inglés, y guarda el progreso del curso con el título en español
    CHECK (helpEn.size() == helpEs.size());
    CHECK (learnEn.size() == learnEs.size());
    if (helpEn.size() != helpEs.size() || learnEn.size() != learnEs.size())
        return;

    for (size_t i = 0; i < helpEs.size(); ++i)
    {
        CHECK (! helpEn[i].blocks.empty());
        CHECK (! summary (helpEn[i]).empty());
        // Mismos apartados
        auto headings = [] (const Topic& t)
        {
            int n = 0;
            for (const auto& b : t.blocks)
                n += b.kind == BlockKind::heading ? 1 : 0;
            return n;
        };
        CHECK (headings (helpEn[i]) == headings (helpEs[i]));
    }

    for (size_t i = 0; i < learnEs.size(); ++i)
    {
        CHECK (isSectionTitle (learnEn[i].title) == isSectionTitle (learnEs[i].title));
        // El apartado plegable «Para saber más» / «Going deeper» ocupa los mismos bloques
        CHECK (deeperRange (learnEn[i]) == deeperRange (learnEs[i]));
        // Las mismas prácticas, en el mismo orden: misma herramienta, o tema de la ayuda
        // que ocupa el mismo lugar en los dos idiomas
        std::vector<Practice> es, en;
        for (const auto& b : learnEs[i].blocks)
            if (auto p = practiceOf (b))
                es.push_back (*p);
        for (const auto& b : learnEn[i].blocks)
            if (auto p = practiceOf (b))
                en.push_back (*p);
        CHECK (es.size() == en.size());
        for (size_t k = 0; k < std::min (es.size(), en.size()); ++k)
        {
            CHECK (es[k].isHelpTopic() == en[k].isHelpTopic());
            if (es[k].isHelpTopic() && en[k].isHelpTopic())
            {
                const auto* topicEs = findTopic (helpEs, es[k].helpTopic());
                const auto* topicEn = findTopic (helpEn, en[k].helpTopic());
                CHECK (topicEs != nullptr && topicEn != nullptr);
                if (topicEs != nullptr && topicEn != nullptr)
                    CHECK (topicEs - helpEs.data() == topicEn - helpEn.data());
            }
            else
            {
                CHECK (es[k].target == en[k].target);
            }
        }
    }
}

TEST_CASE ("Aprender: cada lección tiene su apartado «Para saber más» antes de las prácticas")
{
    std::ifstream in (AMT_SOURCE_DIR "/resources/learn/aprender.md", std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    const auto lessons = parse (ss.str());
    for (const auto& lesson : lessons)
    {
        if (isSectionTitle (lesson.title))
            continue;
        const auto range = deeperRange (lesson);
        CHECK (range.second > range.first + 1);          // la cabecera y al menos un bloque
        if (range.second <= range.first)
            continue;
        // Detrás del apartado avanzado solo quedan las prácticas
        CHECK (range.second == lesson.blocks.size()
               || (lesson.blocks[range.second].kind == BlockKind::heading && isPracticeHeading (lesson.blocks[range.second].text)));
    }

    // Una lección sin apartado avanzado: rango vacío
    const auto plain = parse ("# Lección\nTexto.\n## Practica\n> studio | Hazlo.\n");
    CHECK (deeperRange (plain[0]).first == deeperRange (plain[0]).second);
    const auto deep = parse ("# L\nA.\n## Para saber más\n- B\n- C\n## Practica\n> studio | D\n");
    CHECK (deeperRange (deep[0]).first == 1);
    CHECK (deeperRange (deep[0]).second == 4);
}
