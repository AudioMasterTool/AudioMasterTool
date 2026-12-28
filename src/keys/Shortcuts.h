#pragma once

#include <juce_data_structures/juce_data_structures.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <map>
#include <memory>
#include <string_view>
#include <vector>

/**
    Atajos de teclado de todo el programa.

    Cada herramienta es un «área» con sus órdenes. Las del Estudio y el piano roll cambian según el programa del que
    venga cada uno (Studio One, Cubase...), y las de la mesa de DJ, según el suyo. Sobre el juego elegido se puede
    cambiar cualquier tecla: solo se guarda lo que cambia, así lo que se añada en otra versión llega a todos.

    En el código, una herramienta pregunta con find ("practice", tecla) y recibe el nombre de la orden.
*/
namespace amt::keys
{
    /** Qué elección manda en las teclas de un área. */
    enum class Family { none, daw, dj };

    struct Scheme
    {
        const char* id;              // en los ajustes
        const char* name;            // nombre propio: solo se traduce el del programa
        Family family;
        // Dónde están las cosas en ese programa (solo Estudio)
        bool browserLeft = false;
        bool transportTop = false;
    };
    const std::vector<Scheme>& schemes (Family family);
    /** El que viene de serie (sin elegir ninguno). */
    const Scheme& defaultScheme (Family family);

    struct Command
    {
        const char* id;
        const char* name;            // en español: se traduce al enseñarlo
        const char* group;
        // Teclas de cada esquema, en el orden de schemes(). Con una sola, valen para todos. "Ctrl+Z|Alt+X" son dos teclas
        std::vector<const char*> defaults;
        const char* written = "";    // la tecla que llevan escrita los textos del programa (withKey la cambia)
    };

    struct Area
    {
        const char* id;
        const char* title;
        Family family;
        std::vector<Command> commands;
    };
    const std::vector<Area>& areas();
    const Area* findArea (std::string_view id);
    const Command* findCommand (std::string_view area, std::string_view command);

    using Keys = std::vector<juce::KeyPress>;
    /** «Ctrl+Shift+Z|Num*»: la forma en que se guardan. Lo que no se entiende se salta. */
    Keys parse (const juce::String& text);
    juce::String toText (const Keys& keys);
    bool same (const juce::KeyPress& a, const juce::KeyPress& b);
    /** «Ctrl+Mayús+Z», «Supr», «Espacio»: como se escriben en los menús, en el idioma del programa. */
    juce::String display (const juce::KeyPress& key);
    /** La tecla que se guarda al pulsar una: un signo que sale con AltGr se guarda como el signo. */
    juce::KeyPress normalise (const juce::KeyPress& pressed);

    // =====================================================================================
    class Shortcuts final : public juce::ChangeBroadcaster
    {
    public:
        explicit Shortcuts (juce::PropertiesFile& settings);

        const Scheme& getScheme (Family family) const;
        /** Pone el juego de teclas de ese programa en sus áreas (y quita lo que se hubiera cambiado en ellas). */
        void setScheme (Family family, const juce::String& id);

        /** La orden de esa tecla en esa área, o vacío. */
        std::string_view find (std::string_view area, const juce::KeyPress& key) const;
        const Keys& keysFor (std::string_view area, std::string_view command) const;
        Keys defaultsFor (std::string_view area, std::string_view command) const;
        bool isDefault (std::string_view area, std::string_view command) const;
        bool anyChanged() const;

        /** Pone una tecla (no válida: ninguna) en lugar de las que tuviera, o además. Se la quita a la orden que la tuviera. */
        void set (std::string_view area, std::string_view command, const juce::KeyPress& key, bool keepOthers = false);
        void reset (std::string_view area, std::string_view command);
        void resetArea (std::string_view area);
        void resetAll();

        /** Por qué no se puede usar esa tecla ahí, o vacío. */
        static juce::String reserved (std::string_view area, const juce::KeyPress& key);

        /** La primera tecla de una orden, para enseñarla, o vacío. */
        juce::String text (std::string_view area, std::string_view command) const;
        /** Un texto con órdenes entre llaves («{play}: reproducir») con la tecla que tenga cada una. */
        juce::String fill (std::string_view area, const juce::String& translated) const;
        /**
            Un texto ya traducido que lleva escrita la tecla de siempre («Dividir en el cursor (S)») con la que tiene ahora.
            Sin tecla, desaparece el paréntesis.
        */
        juce::String withKey (const juce::String& translated, std::string_view area, std::string_view command) const;

        /** Toda la configuración en un archivo .amtatajos, para llevarla a otro ordenador o pasarla. */
        std::unique_ptr<juce::XmlElement> toXml() const;
        /** Devuelve el error, o vacío. No cambia nada si el archivo no vale. */
        juce::String fromXml (const juce::XmlElement& xml);
        juce::String saveTo (const juce::File& file) const;
        juce::String loadFrom (const juce::File& file);
        /** Documentos/AudioMasterTool/Atajos */
        static juce::File folder();
        static constexpr const char* extension = ".amtatajos";

    private:
        Keys& entry (std::string_view area, std::string_view command);
        void loadDefaults (Family family, bool all);
        void loadOldStudioKeys();
        /** Quita esas teclas a las demás órdenes del área. */
        void takeFromOthers (std::string_view area, std::string_view command, const Keys& taken);
        void changed();

        juce::PropertiesFile& settings;
        const Scheme* daw = nullptr;
        const Scheme* dj = nullptr;
        std::map<std::string, std::map<std::string, Keys, std::less<>>, std::less<>> keys;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Shortcuts)
    };

    /** Los del programa. Los crea la aplicación al arrancar y duran hasta que se cierra. */
    Shortcuts& shortcuts();
    void setShortcuts (Shortcuts* instance);

    inline std::string_view find (std::string_view area, const juce::KeyPress& key) { return shortcuts().find (area, key); }

    /** Llama a la función ahora y cada vez que cambien los atajos (para los textos que enseñan teclas). */
    class Watcher final : private juce::ChangeListener
    {
    public:
        Watcher() = default;
        ~Watcher() override;
        void watch (std::function<void()> onChange);

    private:
        void changeListenerCallback (juce::ChangeBroadcaster*) override { if (callback) callback(); }
        std::function<void()> callback;
        JUCE_DECLARE_NON_COPYABLE (Watcher)
    };
}
