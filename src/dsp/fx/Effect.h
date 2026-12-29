#pragma once

#include <atomic>
#include <cstdint>
#include <memory>
#include <string_view>
#include <vector>

namespace amt::dsp::fx
{
    /** Parámetro de un efecto (los textos son UTF-8, para la interfaz). */
    struct ParamInfo
    {
        const char* id;
        const char* name;
        float min;
        float max;
        float defaultValue;
        const char* unit;          // "dB", "ms", "Hz", "%"... o "" (los "%" se guardan como 0..1)
        bool  toggle = false;      // interruptor de dos posiciones (0 / 1)
        std::vector<const char*> choices {};   // opciones (UTF-8): el valor es el índice 0..n-1
        bool  fixed = false;       // no se automatiza: cambiarlo obliga a recalcular el efecto (fuera del hilo de audio)
    };

    enum class EffectType
    {
        gate,
        compressor,
        overdrive,
        distortion,
        fuzz,
        amp,
        eq,
        wah,
        chorus,
        flanger,
        phaser,
        tremolo,
        delay,
        reverb,
        autotune,
        harmonizer,
        deesser,
        doubler,
        ringmod,
        lofi,
        limiter,
        parametricEq,
        sidechain,
        treble,
        utility,
        saturation,
        clipper,
        multiband,
        dynamicEq,
        midSideEq,
        convolution,
        cabinet
    };

    struct EffectDescriptor
    {
        EffectType type;
        const char* id;            // clave estable para guardar proyectos y presets
        const char* name;          // nombre del pedal
        const char* category;      // "Dinámica", "Saturación", "Modulación", "Tiempo", "Filtro", "Voz", "Especial"
        std::uint32_t colour;      // color de la carcasa (ARGB)
        std::vector<ParamInfo> params;
    };

    /** Todos los efectos incluidos, en el orden en que se ofrecen. */
    const std::vector<EffectDescriptor>& effectCatalog();
    const EffectDescriptor* findEffect (std::string_view id);
    const EffectDescriptor& descriptorFor (EffectType type);

    /**
        Efecto estéreo. Los parámetros se pueden cambiar desde cualquier hilo
        (atómicos); prepare() y process() los llama un único hilo (el de audio
        o el de exportación). process() no reserva memoria ni bloquea.
    */
    class Effect
    {
    public:
        explicit Effect (const EffectDescriptor& d);
        virtual ~Effect() = default;

        const EffectDescriptor& descriptor() const noexcept { return desc; }
        int   numParams() const noexcept { return static_cast<int> (desc.params.size()); }
        void  setParam (int index, float value) noexcept;
        float getParam (int index) const noexcept;
        int   paramIndex (std::string_view id) const noexcept;

        virtual void prepare (double sampleRate, int maxBlockSize) = 0;
        virtual void reset() noexcept = 0;

        /** Procesa en el sitio. left y right pueden apuntar al mismo búfer (mono). */
        virtual void process (float* left, float* right, int numSamples) noexcept = 0;

        /** Fuera del hilo de audio y antes de exportar: termina lo que se estuviera calculando aparte con los mandos como están. */
        virtual void settle() {}

        /** Retardo que añade (muestras). El estudio lo compensa al reproducir lo grabado. */
        virtual int latencySamples() const noexcept { return 0; }

        /**
            Tempo y pulso de la canción en el que empieza el siguiente process() (negativo: la canción está parada o no
            hay canción). Lo usan los mandos que van con el tempo.
        */
        void setTransport (double beatsPerMinute, double beat) noexcept { tempo = beatsPerMinute > 0.0 ? beatsPerMinute : 120.0; songBeat = beat; }
        /** Como si ya llevara sonando estos segundos (exportar solo un tramo): coloca los LFO donde estarían. */
        virtual void advance (double /*seconds*/) noexcept {}

        /** El efecto puede escuchar otra señal (la «clave» del sidechain). */
        virtual bool hasKeyInput() const noexcept { return false; }
        /**
            Clave para el siguiente process(), con al menos sus mismas muestras (hilo de process()).
            Si no se llama, o con nullptr, el efecto escucha su propia entrada.
        */
        virtual void setKeyInput (const float* /*left*/, const float* /*right*/) noexcept {}

    protected:
        float param (int index) const noexcept { return values[static_cast<std::size_t> (index)].load (std::memory_order_relaxed); }

        double tempo = 120.0, songBeat = -1.0;       // hilo de process()

    private:
        const EffectDescriptor& desc;
        std::vector<std::atomic<float>> values;
    };

    /** Mandos que pueden ir con el tempo: «Libre», «1/1», «1/2.»... (T: tresillo; punto: puntillo). */
    std::vector<const char*> syncNames();
    /** Pulsos que dura la figura elegida (0 = libre). */
    double syncBeats (int choice) noexcept;

    std::unique_ptr<Effect> createEffect (EffectType type);
    std::unique_ptr<Effect> createEffect (std::string_view id);
}
