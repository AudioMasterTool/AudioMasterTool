#include "app/DataFolderChooser.h"

#include "core/DataFolder.h"
#include "i18n/I18n.h"

#include <memory>

namespace amt::app
{
    namespace
    {
        juce::String u (const char* text) { return juce::String::fromUTF8 (amt::i18n::tr (text)); }

        void confirm (juce::Component* parent, const juce::File& target, std::function<void()> changed)
        {
            const auto title = u ("Carpeta de datos");
            if (target == folders::root())
            {
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, title, u ("Ya se guarda todo en ") + target.getFullPathName(), {}, parent);
                return;
            }
            const auto text = u ("Desde ahora, todo lo nuevo se guardará en:") + "\n" + target.getFullPathName() + "\n\n"
                              + u ("Instrumentos y plugins descargados, canciones, exportaciones, modelos de IA y voces.\n\nLo que ya tienes no se mueve: se queda donde está y sigue funcionando.");
            juce::AlertWindow::showOkCancelBox (juce::MessageBoxIconType::QuestionIcon, title, text, u ("Usar esta carpeta"), u ("Cancelar"), parent,
                juce::ModalCallbackFunction::create ([target, title, changed = std::move (changed)] (int ok)
                {
                    if (ok == 0)
                        return;
                    if (const auto problem = folders::setRoot (target); problem.isNotEmpty())
                    {
                        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, title,
                                                                u ("No se puede escribir en ") + problem + u (". Elige otra carpeta."));
                        return;
                    }
                    if (changed != nullptr)
                        changed();
                }));
        }
    }

    void chooseDataFolder (juce::Component* parent, std::function<void()> changed)
    {
        auto chooser = std::make_shared<juce::FileChooser> (u ("Dónde guardar instrumentos, canciones y modelos"), folders::root());
        juce::Component::SafePointer<juce::Component> safe (parent);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                              [chooser, safe, changed = std::move (changed)] (const juce::FileChooser& fc)
        {
            const auto picked = fc.getResult();
            if (safe == nullptr || ! picked.isDirectory())
                return;
            const auto program = juce::File::getSpecialLocation (juce::File::currentExecutableFile).getParentDirectory();
            confirm (safe, picked == folders::root() ? picked : folders::folderFor (picked, program), changed);
        });
    }

    void restoreDataFolder (juce::Component* parent, std::function<void()> changed)
    {
        confirm (parent, folders::defaultRoot(), std::move (changed));
    }

    void warnIfDataFolderMissing()
    {
        const auto root = folders::root();
        if (! folders::isCustom() || root.isDirectory() || root.createDirectory())
            return;
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, u ("Carpeta de datos"),
            u ("No se encuentra la carpeta donde se guardan tus canciones e instrumentos:") + "\n" + root.getFullPathName() + "\n\n"
                + u ("Si está en un disco externo, conéctalo. También puedes elegir otra en Ajustes."));
    }
}
