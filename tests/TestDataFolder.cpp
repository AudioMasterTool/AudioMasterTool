#include "TestFramework.h"

#include "core/DataFolder.h"
#include "library/ContentCatalog.h"
#include "library/PortablePath.h"

using namespace amt;

namespace
{
    struct Sandbox
    {
        juce::File base = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("amt-datos-" + juce::Uuid().toString());
        Sandbox()
        {
            base.createDirectory();
            folders::useStoreFile (store());
        }
        ~Sandbox()
        {
            folders::useStoreFile ({});
            base.deleteRecursively();
        }
        juce::File store() const { return base.getChildFile ("ajustes/carpeta.txt"); }
        juce::File file (const juce::String& path) const
        {
            const auto f = base.getChildFile (path);
            f.getParentDirectory().createDirectory();
            f.replaceWithText ("x");
            return f;
        }
    };
}

TEST_CASE ("Carpeta de datos: se elige, se recuerda y se vuelve a la de siempre")
{
    Sandbox box;
    CHECK (! folders::isCustom());
    CHECK (folders::root() == folders::defaultRoot());

    const auto one = box.base.getChildFile ("uno"), two = box.base.getChildFile (juce::String::fromUTF8 ("Música ñ"));
    CHECK (folders::setRoot (one).isEmpty());
    CHECK (folders::setRoot (two).isEmpty());
    CHECK (folders::root() == two);
    folders::useStoreFile (box.store());                    // como al volver a abrir el programa
    CHECK (folders::root() == two);
    CHECK (folders::allRoots().contains (one));             // lo de antes se sigue encontrando
    CHECK (folders::allRoots().contains (folders::defaultRoot()));
    CHECK (folders::allRoots()[0] == two);

    // Donde no se puede escribir no cambia nada
    const auto blocked = box.file ("archivo").getChildFile ("dentro");
    CHECK (folders::setRoot (blocked).isNotEmpty());
    CHECK (folders::root() == two);
}

TEST_CASE ("Carpeta de datos: entiende lo que escribe el instalador")
{
    Sandbox box;
    const auto wanted = box.base.getChildFile (juce::String::fromUTF8 ("Años"));
    box.store().getParentDirectory().createDirectory();
    const auto text = "\xef\xbb\xbf" + wanted.getFullPathName().toStdString() + "\r\n";
    box.store().replaceWithData (text.data(), text.size());
    folders::useStoreFile (box.store());
    CHECK (folders::root() == wanted);
}

TEST_CASE ("Carpeta de datos: los presets se copian y los modelos ya bajados se aprovechan")
{
    Sandbox box;
    const auto one = box.base.getChildFile ("uno"), two = box.base.getChildFile ("dos");
    CHECK (folders::setRoot (one).isEmpty());
    box.file ("uno/Presets/Guitarra/limpio.xml");
    box.file ("uno/Programa/Modelos/a/modelo.onnx");
    const auto sfz = box.file ("uno/Biblioteca/mc-club/kit/kit.sfz");
    CHECK (folders::setRoot (two).isEmpty());
    CHECK (two.getChildFile ("Presets/Guitarra/limpio.xml").existsAsFile());
    CHECK (one.getChildFile ("Presets/Guitarra/limpio.xml").existsAsFile());
    CHECK (folders::programFolder ("Modelos/a") == one.getChildFile ("Programa/Modelos/a"));
    CHECK (folders::programFolder ("Modelos/b") == two.getChildFile ("Programa/Modelos/b"));
    CHECK (folders::newProgramFolder ("cache/tomas", true) == two.getChildFile ("Programa/cache/tomas"));

    // Las canciones siguen encontrando el instrumento de la carpeta anterior
    CHECK (library::portable::contentRoot() == two.getChildFile ("Biblioteca"));
    const auto saved = library::portable::toPortable (sfz.getFullPathName());
    CHECK (saved == "library:mc-club/kit/kit.sfz");
    CHECK (library::portable::resolve (saved) == sfz.getFullPathName());
}

TEST_CASE ("Carpeta de datos: nunca dentro de la del programa, que se borra al desinstalar")
{
    Sandbox box;
    const auto program = box.base.getChildFile ("G/AudioMasterTool");
    program.createDirectory();
    const auto beside = box.base.getChildFile ("G/AudioMasterTool Datos");
    CHECK (folders::folderFor (program, program) == beside);
    CHECK (folders::folderFor (program.getChildFile ("Datos"), program) == beside);
    CHECK (folders::folderFor (box.base.getChildFile ("G"), program) == beside);
    // Vacía o ya de datos: esa misma; con otras cosas, una dentro
    const auto empty = box.base.getChildFile ("vacia");
    empty.createDirectory();
    CHECK (folders::folderFor (empty, program) == empty);
    box.file ("cosas/foto.jpg");
    CHECK (folders::folderFor (box.base.getChildFile ("cosas"), program) == box.base.getChildFile ("cosas/AudioMasterTool"));
    box.file ("mia/Biblioteca/x");
    CHECK (folders::folderFor (box.base.getChildFile ("mia"), program) == box.base.getChildFile ("mia"));
}
