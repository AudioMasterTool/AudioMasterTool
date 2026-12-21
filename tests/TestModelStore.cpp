// Catálogo de modelos del separador y lectura de lo que hay instalado.
#include "TestFramework.h"
#include "separation/ModelStore.h"

#include <set>

using namespace amt::separation;

namespace
{
    void writeFile (const juce::File& f, int bytes)
    {
        juce::MemoryBlock block (static_cast<size_t> (bytes), true);
        f.replaceWithData (block.getData(), block.getSize());
    }

    struct TempFolder
    {
        juce::File folder = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                .getNonexistentChildFile ("amt_modelos", "", false);
        TempFolder() { folder.createDirectory(); }
        ~TempFolder() { folder.deleteRecursively(); }
    };
}

TEST_CASE ("ModelStore: el catálogo tiene los tres modelos, sin repetir carpeta")
{
    const auto& catalog = modelCatalog();
    CHECK (catalog.size() == 3);
    std::set<juce::String> ids;
    for (const auto& m : catalog)
    {
        ids.insert (m.id);
        CHECK (m.stems == 4 || m.stems == 6);
        CHECK (! m.files.empty());
        // Un archivo con todas las pistas o un especialista por pista
        CHECK (m.files.size() == 1 || static_cast<int> (m.files.size()) == m.stems);
        for (const auto& choices : m.files)
            for (const auto& name : choices)
                CHECK (name.endsWith (".onnx"));
    }
    CHECK (ids.size() == catalog.size());
    CHECK (defaultModel().id == "htdemucs");   // la carpeta de siempre: lo ya descargado sigue valiendo
    CHECK (findModel ("htdemucs_6s") != nullptr && findModel ("htdemucs_6s")->stems == 6);
    CHECK (findModel ("htdemucs_ft") != nullptr && findModel ("htdemucs_ft")->files.size() == 4);
    CHECK (findModel ("no-existe") == nullptr);
}

TEST_CASE ("ModelStore: entiende el marcador antiguo de un solo archivo")
{
    TempFolder t;
    writeFile (t.folder.getChildFile ("htdemucs.onnx"), 1000);
    t.folder.getChildFile ("modelo.json").replaceWithText (
        R"({"repository":"StemSplitio/htdemucs-onnx","commit":"0123456789012345678901234567890123456789","file":"htdemucs.onnx","sha256":"x","size":1000})");
    const auto files = installedModelFiles (defaultModel(), t.folder);
    CHECK (files.size() == 1);
    CHECK (files.size() == 1 && files[0].getFileName() == "htdemucs.onnx");
}

TEST_CASE ("ModelStore: un modelo de varios archivos solo cuenta si están todos y con su tamaño")
{
    TempFolder t;
    const auto& ft = *findModel ("htdemucs_ft");
    juce::Array<juce::var> list;
    for (const auto& choices : ft.files)
    {
        writeFile (t.folder.getChildFile (choices[0]), 500);
        auto* o = new juce::DynamicObject();
        o->setProperty ("file", choices[0]);
        o->setProperty ("size", 500);
        list.add (juce::var (o));
    }
    auto* marker = new juce::DynamicObject();
    marker->setProperty ("files", list);
    t.folder.getChildFile ("modelo.json").replaceWithText (juce::JSON::toString (juce::var (marker)));

    const auto files = installedModelFiles (ft, t.folder);
    CHECK (files.size() == 4);
    // El orden es el del catálogo (batería, bajo, otros, voz): el especialista k da la pista k
    CHECK (files.size() == 4 && files[3].getFileName().contains ("vocals"));

    // Un archivo truncado invalida la instalación
    writeFile (t.folder.getChildFile (ft.files[1][0]), 10);
    CHECK (installedModelFiles (ft, t.folder).empty());

    // Y un marcador con un número de archivos distinto del modelo, también
    CHECK (installedModelFiles (defaultModel(), t.folder).empty());
}

TEST_CASE ("ModelStore: no acepta nombres de archivo con rutas en el marcador")
{
    TempFolder t;
    writeFile (t.folder.getParentDirectory().getChildFile ("fuera.onnx"), 100);
    t.folder.getChildFile ("modelo.json").replaceWithText (R"({"file":"../fuera.onnx","size":100})");
    CHECK (installedModelFiles (defaultModel(), t.folder).empty());
    t.folder.getParentDirectory().getChildFile ("fuera.onnx").deleteFile();
}

TEST_CASE ("ModelStore: cada modelo tiene su versión y la huella de todos sus archivos fijadas")
{
    for (const auto& m : modelCatalog())
    {
        CHECK (m.commit.length() == 40 && m.commit.containsOnly ("0123456789abcdef"));
        for (const auto& choices : m.files)
            for (const auto& name : choices)
            {
                const auto* pin = pinnedFile (m, name);
                REQUIRE (pin != nullptr);
                CHECK (juce::String (pin->sha256).length() == 64 && juce::String (pin->sha256).containsOnly ("0123456789abcdef"));
                CHECK (pin->size > 1000000);
            }
        // La huella es de ese modelo: el nombre de otro no vale
        CHECK (pinnedFile (m, "otro.onnx") == nullptr);
    }
    CHECK (pinnedFile (*findModel ("htdemucs"), "htdemucs_6s.onnx") == nullptr);
}
