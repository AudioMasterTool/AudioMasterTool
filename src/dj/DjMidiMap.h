#pragma once

#include <juce_core/juce_core.h>

#include <array>
#include <optional>
#include <string_view>
#include <vector>

namespace amt::dj
{
    /** Lo que puede manejar un controlador MIDI en la mesa de DJ. */
    enum class Control
    {
        play, cue, sync, keyLock, pfl, load,
        fader, trim, eqHigh, eqMid, eqLow, filter, pitch,
        hotCue1, hotCue2, hotCue3, hotCue4,
        loop1, loop2, loop4, loop8, loopOff,
        nudgeDown, nudgeUp,
        crossfader, master, cueMix, cueVolume, record, browse,
        loopHalve, loopDouble, fxAmount, fxSelect,
        jog, jogTouch, brake, spinback, echoOut, roll, sweep, buildUp, autoMix,
        hotCue5, hotCue6, hotCue7, hotCue8,
        pad1, pad2, pad3, pad4, pad5, pad6, pad7, pad8, padMode,
        loopIn, loopOut, reloop, beatJumpBack, beatJumpForward,
        slip, reverse, censor, tempoMaster, quantize,
        stemVocals, stemDrums, stemBass, stemOther,
        fx1On, fx2On, fx1Amount, fx2Amount, fx1Select, fx2Select,
        micOn, preview, prepare,
        count
    };
    constexpr int numControls = static_cast<int> (Control::count);

    /** ¿Es de un plato (A/B) o general? */
    bool isDeckControl (Control c) noexcept;
    /** ¿Es continuo (fader, mando) o un botón? */
    bool isContinuous (Control c) noexcept;
    /** Nombre para la interfaz (UTF-8). */
    const char* controlName (Control c) noexcept;
    /** Clave estable para guardar. */
    const char* controlKey (Control c) noexcept;
    /** Mando y plato de una orden de los atajos de teclado: «a.play», «d.hotCue1», «record»... */
    bool controlFromCommand (std::string_view command, Control& control, int& deck);

    /** Una asignación: un mensaje MIDI (nota, CC o rueda de tono, canal y número) → un mando. */
    struct Binding
    {
        Control control = Control::play;
        int deck = 0;            // 0 = A ... 3 = D (los generales usan 0)
        int type = 0xB0;         // 0x90 nota, 0xB0 control (CC), 0xE0 rueda de tono (algunos faders)
        int channel = 0;         // 0..15
        int number = 0;          // nota o número de CC
        bool invert = false;
        bool relative = false;   // codificador sin fin (64 ± pasos), p. ej. para recorrer la lista
        bool fine = false;       // 14 bits: el CC 'number' (0..31) trae la parte gruesa y el CC number + 32, la fina

        bool matches (int status, int data1) const noexcept;
        juce::String describe() const;     // «CC 7 canal 1», «Nota 36 canal 2»
        bool operator== (const Binding& o) const noexcept = default;
    };

    /** Lo que significa un mensaje para la mesa: valor 0..1 (continuo) o pulsado/soltado. */
    struct Action
    {
        Control control;
        int deck = 0;
        float value = 0.0f;      // 0..1 (continuo) o paso (-n..+n) si es relativo
        bool pressed = false;    // botón: true al pulsar, false al soltar
        bool relative = false;
    };

    /** Asignaciones de un controlador (por el nombre del dispositivo). */
    class MidiMap
    {
    public:
        const std::vector<Binding>& bindings() const noexcept { return list; }
        void add (const Binding& b);                  // sustituye lo que hubiera para el mismo mensaje o mando
        void remove (Control c, int deck);
        void clear() { list.clear(); }
        const Binding* find (Control c, int deck) const;
        /**
            Lo que hay que hacer con un mensaje de 2 o 3 bytes (nada si no está asignado). Los mandos de 14 bits se
            reconocen solos: si detrás de su CC llega siempre el de 32 más arriba, los dos forman un valor de 0 a 16383.
        */
        std::optional<Action> translate (const juce::uint8* data, int size) const;

        juce::String deviceName;

        std::unique_ptr<juce::XmlElement> toXml() const;
        static MidiMap fromXml (const juce::XmlElement& xml);

        /**
            Lee un mapeo de Mixxx (.midi.xml): las asignaciones directas de reproducir, CUE, SYNC,
            faders, ecualizador, filtro, tempo, memorias, bucles, crossfader... Las que dependen de
            un guion de Mixxx (platos de jog, capas con SHIFT) no se pueden usar y se cuentan aparte.
        */
        static MidiMap fromMixxx (const juce::XmlElement& xml, int* imported = nullptr, int* skipped = nullptr, juce::String* name = nullptr);

    private:
        /** Lo último que ha dicho un mando de 14 bits (o que puede serlo). */
        struct Pair { juce::uint8 high = 0, low = 0, streak = 0; };
        static constexpr int sureAfter = 3;         // veces seguidas que llegan los dos para darlo por bueno

        const Binding* findFor (int status, int data1) const noexcept;
        static float valueOf (const Binding& b, int high, int low) noexcept;

        std::vector<Binding> list;
        mutable std::array<Pair, 16 * 32> pairs {};
        mutable int lastControl = -1;               // canal y número del último CC
    };

    /** Asignación de un mensaje recibido mientras se «aprende» un mando. */
    std::optional<Binding> learnFrom (const juce::uint8* data, int size, Control c, int deck);
}
