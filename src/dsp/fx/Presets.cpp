#include "dsp/fx/Presets.h"

namespace amt::dsp::fx
{
    const std::vector<Preset>& factoryPresets()
    {
        static const std::vector<Preset> presets {
            { "Limpio con chorus", "Guitarra", {
                { "compressor", { { "threshold", -24.0f }, { "ratio", 3.0f }, { "makeup", 5.0f } } },
                { "amp", { { "gain", 0.15f }, { "bass", 0.5f }, { "mid", 0.45f }, { "treble", 0.6f }, { "master", -6.0f } } },
                { "chorus", { { "rate", 0.7f }, { "depth", 0.45f }, { "mix", 0.45f } } },
                { "reverb", { { "size", 0.5f }, { "mix", 0.2f } } } } },

            { "Crunch clásico", "Guitarra", {
                { "gate", { { "threshold", -62.0f } } },
                { "overdrive", { { "drive", 14.0f }, { "tone", 0.55f }, { "level", -2.0f } } },
                { "amp", { { "gain", 0.45f }, { "bass", 0.55f }, { "mid", 0.6f }, { "treble", 0.55f }, { "master", -10.0f } } },
                { "reverb", { { "size", 0.4f }, { "mix", 0.15f } } } } },

            { "Rock con distorsión", "Guitarra", {
                { "gate", { { "threshold", -55.0f } } },
                { "distortion", { { "gain", 32.0f }, { "tone", 0.5f }, { "level", -14.0f } } },
                { "amp", { { "gain", 0.55f }, { "bass", 0.6f }, { "mid", 0.45f }, { "treble", 0.6f }, { "master", -12.0f } } },
                { "eq", { { "low", 2.0f }, { "midFreq", 800.0f }, { "mid", -3.0f }, { "high", 2.0f } } } } },

            { "Solo con delay", "Guitarra", {
                { "gate", { { "threshold", -60.0f } } },
                { "overdrive", { { "drive", 24.0f }, { "tone", 0.6f }, { "level", -4.0f } } },
                { "amp", { { "gain", 0.6f }, { "mid", 0.65f }, { "master", -12.0f } } },
                { "delay", { { "time", 420.0f }, { "feedback", 0.4f }, { "mix", 0.28f }, { "pingpong", 1.0f } } },
                { "reverb", { { "size", 0.65f }, { "mix", 0.22f } } } } },

            { "Fuzz setentero", "Guitarra", {
                { "fuzz", { { "fuzz", 0.8f }, { "tone", 0.45f }, { "level", -16.0f } } },
                { "amp", { { "gain", 0.3f }, { "master", -8.0f } } },
                { "phaser", { { "rate", 0.4f }, { "depth", 0.7f }, { "mix", 0.4f } } } } },

            { "Funk con wah", "Guitarra", {
                { "compressor", { { "threshold", -26.0f }, { "ratio", 5.0f }, { "makeup", 7.0f } } },
                { "wah", { { "mode", 1.0f }, { "sensitivity", 0.7f }, { "resonance", 0.7f } } },
                { "amp", { { "gain", 0.2f }, { "treble", 0.65f }, { "master", -6.0f } } } } },

            { "Surf con trémolo", "Guitarra", {
                { "amp", { { "gain", 0.25f }, { "treble", 0.7f }, { "master", -6.0f } } },
                { "tremolo", { { "rate", 6.0f }, { "depth", 0.55f } } },
                { "reverb", { { "size", 0.85f }, { "damping", 0.7f }, { "mix", 0.35f } } } } },

            { "Bajo limpio", "Bajo", {
                { "compressor", { { "threshold", -20.0f }, { "ratio", 4.0f }, { "attack", 15.0f }, { "makeup", 5.0f } } },
                { "eq", { { "low", 3.0f }, { "midFreq", 700.0f }, { "mid", -2.0f }, { "high", 1.0f } } } } },

            { "Bajo saturado", "Bajo", {
                { "compressor", { { "threshold", -18.0f }, { "ratio", 4.0f }, { "makeup", 4.0f } } },
                { "overdrive", { { "drive", 10.0f }, { "tone", 0.4f }, { "level", -3.0f } } },
                { "eq", { { "low", 4.0f }, { "high", -2.0f } } } } },

            // --- Voz -----------------------------------------------------------------------------
            // Comunes: puerta suave, ecualización de voz (menos graves de proximidad, presencia),
            // de-esser y compresor. Lo que cambia entre presets es claramente distinto a propósito.

            // Afinación
            { "Voz natural", "Voz", {
                { "gate", { { "threshold", -58.0f }, { "release", 150.0f } } },
                { "eq", { { "low", -4.0f }, { "midFreq", 3000.0f }, { "mid", 2.0f }, { "high", 2.0f } } },
                { "deesser", { { "threshold", -32.0f }, { "range", 8.0f } } },
                { "compressor", { { "threshold", -20.0f }, { "ratio", 3.0f }, { "attack", 5.0f }, { "makeup", 5.0f } } },
                { "reverb", { { "size", 0.3f }, { "damping", 0.5f }, { "mix", 0.15f } } } },
              "Afinación", "Limpia y con cuerpo, sin afinar. Si ya cantas afinado." },

            { "Afinación natural", "Voz", {
                { "gate", { { "threshold", -58.0f }, { "release", 150.0f } } },
                { "autotune", { { "speed", 80.0f }, { "amount", 0.8f } } },
                { "eq", { { "low", -4.0f }, { "midFreq", 3000.0f }, { "mid", 2.0f }, { "high", 2.0f } } },
                { "deesser", { { "threshold", -32.0f }, { "range", 8.0f } } },
                { "compressor", { { "threshold", -20.0f }, { "ratio", 3.0f }, { "attack", 5.0f }, { "makeup", 5.0f } } },
                { "reverb", { { "size", 0.35f }, { "mix", 0.15f } } } },
              "Afinación", "Corrige las notas desafinadas sin que se note y respeta el vibrato." },

            { "Afinación de estudio", "Voz", {
                { "gate", { { "threshold", -58.0f }, { "release", 150.0f } } },
                { "autotune", { { "speed", 35.0f }, { "amount", 1.0f } } },
                { "eq", { { "low", -4.0f }, { "midFreq", 3200.0f }, { "mid", 2.5f }, { "high", 3.0f } } },
                { "deesser", { { "threshold", -32.0f }, { "range", 9.0f } } },
                { "compressor", { { "threshold", -22.0f }, { "ratio", 4.0f }, { "attack", 4.0f }, { "makeup", 6.0f } } },
                { "reverb", { { "size", 0.45f }, { "damping", 0.6f }, { "mix", 0.18f } } } },
              "Afinación", "Afinación firme y limpia, como en un disco: se nota poco pero no falla una nota." },

            { "Pop moderno", "Voz", {
                { "gate", { { "threshold", -58.0f }, { "release", 150.0f } } },
                { "autotune", { { "speed", 12.0f }, { "amount", 1.0f } } },
                { "eq", { { "low", -5.0f }, { "midFreq", 3500.0f }, { "mid", 3.0f }, { "high", 5.0f } } },
                { "deesser", { { "threshold", -30.0f }, { "range", 10.0f } } },
                { "compressor", { { "threshold", -26.0f }, { "ratio", 5.0f }, { "attack", 3.0f }, { "makeup", 8.0f } } },
                { "doubler", { { "spread", 14.0f }, { "variation", 0.5f }, { "mix", 0.4f } } },
                { "delay", { { "time", 250.0f }, { "feedback", 0.2f }, { "tone", 0.5f }, { "mix", 0.12f }, { "pingpong", 1.0f } } },
                { "reverb", { { "size", 0.55f }, { "damping", 0.7f }, { "mix", 0.2f } } } },
              "Afinación", "Brillante, afinada y doblada, como en la radio actual." },

            { "Efecto Cher (robot)", "Voz", {
                { "gate", { { "threshold", -55.0f }, { "release", 120.0f } } },
                { "autotune", { { "speed", 0.0f }, { "amount", 1.0f } } },
                { "eq", { { "low", -4.0f }, { "midFreq", 2500.0f }, { "mid", 2.0f }, { "high", 3.0f } } },
                { "compressor", { { "threshold", -24.0f }, { "ratio", 5.0f }, { "makeup", 7.0f } } },
                { "reverb", { { "size", 0.4f }, { "mix", 0.15f } } } },
              "Afinación", "Salta de nota en nota al instante: el sonido robótico de «Believe». Con la tonalidad elegida se nota todavía más." },

            { "Trap / urbano", "Voz", {
                { "gate", { { "threshold", -55.0f }, { "release", 100.0f } } },
                { "autotune", { { "speed", 0.0f }, { "amount", 1.0f } } },
                { "eq", { { "low", -6.0f }, { "midFreq", 4000.0f }, { "mid", 3.0f }, { "high", 6.0f } } },
                { "deesser", { { "threshold", -30.0f }, { "range", 10.0f } } },
                { "compressor", { { "threshold", -28.0f }, { "ratio", 6.0f }, { "attack", 2.0f }, { "makeup", 9.0f } } },
                { "doubler", { { "spread", 12.0f }, { "variation", 0.3f }, { "mix", 0.5f } } },
                { "delay", { { "time", 180.0f }, { "feedback", 0.3f }, { "tone", 0.45f }, { "mix", 0.2f }, { "pingpong", 1.0f } } },
                { "reverb", { { "size", 0.5f }, { "damping", 0.6f }, { "mix", 0.15f } } } },
              "Afinación", "Afinación robótica, voz doblada y ecos cortos de lado a lado, como en el trap y el reguetón." },

            // Armonías
            { "Coro a terceras", "Voz", {
                { "gate", { { "threshold", -58.0f }, { "release", 150.0f } } },
                { "autotune", { { "speed", 30.0f }, { "amount", 1.0f } } },
                { "harmonizer", { { "interval", 0.0f }, { "level", 0.6f }, { "width", 0.7f } } },
                { "compressor", { { "threshold", -22.0f }, { "ratio", 3.0f }, { "makeup", 5.0f } } },
                { "reverb", { { "size", 0.6f }, { "mix", 0.25f } } } },
              "Armonías", "Una segunda voz te acompaña una tercera por encima." },

            { "Dúo a quintas", "Voz", {
                { "gate", { { "threshold", -58.0f }, { "release", 150.0f } } },
                { "autotune", { { "speed", 30.0f }, { "amount", 1.0f } } },
                { "harmonizer", { { "interval", 2.0f }, { "level", 0.55f }, { "width", 0.8f } } },
                { "compressor", { { "threshold", -22.0f }, { "ratio", 3.0f }, { "makeup", 5.0f } } },
                { "reverb", { { "size", 0.55f }, { "mix", 0.22f } } } },
              "Armonías", "Segunda voz una quinta por encima: sonido abierto, de rock y folk." },

            { "Voz y octava grave", "Voz", {
                { "gate", { { "threshold", -58.0f }, { "release", 150.0f } } },
                { "harmonizer", { { "interval", 7.0f }, { "level", 0.55f }, { "width", 0.2f } } },
                { "compressor", { { "threshold", -22.0f }, { "ratio", 4.0f }, { "makeup", 5.0f } } },
                { "reverb", { { "size", 0.5f }, { "mix", 0.18f } } } },
              "Armonías", "Tu voz más la misma una octava por debajo: más grave y con más peso." },

            { "Coro celestial", "Voz", {
                { "gate", { { "threshold", -58.0f }, { "release", 200.0f } } },
                { "autotune", { { "speed", 40.0f }, { "amount", 1.0f } } },
                { "harmonizer", { { "interval", 4.0f }, { "level", 0.45f }, { "width", 1.0f } } },
                { "chorus", { { "rate", 0.3f }, { "depth", 0.5f }, { "mix", 0.4f } } },
                { "compressor", { { "threshold", -22.0f }, { "ratio", 3.0f }, { "makeup", 6.0f } } },
                { "reverb", { { "size", 0.95f }, { "damping", 0.75f }, { "width", 1.0f }, { "mix", 0.55f } } } },
              "Armonías", "Una octava por encima, coro y una reverb enorme: suena a ángeles." },

            { "Voz doblada", "Voz", {
                { "gate", { { "threshold", -58.0f }, { "release", 150.0f } } },
                { "eq", { { "low", -4.0f }, { "midFreq", 3000.0f }, { "mid", 2.0f }, { "high", 2.0f } } },
                { "compressor", { { "threshold", -22.0f }, { "ratio", 4.0f }, { "makeup", 6.0f } } },
                { "doubler", { { "spread", 20.0f }, { "variation", 0.7f }, { "mix", 0.7f }, { "width", 1.0f } } },
                { "reverb", { { "size", 0.4f }, { "mix", 0.12f } } } },
              "Armonías", "Como si hubieras grabado la frase dos veces: más ancha y gruesa." },

            // Ambiente
            { "Habitación", "Voz", {
                { "gate", { { "threshold", -58.0f }, { "release", 150.0f } } },
                { "compressor", { { "threshold", -20.0f }, { "ratio", 3.0f }, { "makeup", 5.0f } } },
                { "reverb", { { "size", 0.05f }, { "damping", 0.35f }, { "width", 0.6f }, { "mix", 0.35f } } } },
              "Ambiente", "Sala pequeña y cercana, como cantar en un cuarto." },

            { "Balada", "Voz", {
                { "gate", { { "threshold", -58.0f }, { "release", 200.0f } } },
                { "autotune", { { "speed", 90.0f }, { "amount", 0.7f } } },
                { "eq", { { "low", -3.0f }, { "midFreq", 3000.0f }, { "mid", 1.5f }, { "high", 3.0f } } },
                { "compressor", { { "threshold", -22.0f }, { "ratio", 3.0f }, { "makeup", 5.0f } } },
                { "delay", { { "time", 450.0f }, { "feedback", 0.25f }, { "tone", 0.35f }, { "mix", 0.15f } } },
                { "reverb", { { "size", 0.75f }, { "damping", 0.8f }, { "mix", 0.35f } } } },
              "Ambiente", "Reverb larga y brillante con un eco suave detrás. Para canciones lentas." },

            { "Con eco", "Voz", {
                { "gate", { { "threshold", -58.0f }, { "release", 150.0f } } },
                { "compressor", { { "threshold", -22.0f }, { "ratio", 4.0f }, { "makeup", 6.0f } } },
                { "delay", { { "time", 380.0f }, { "feedback", 0.45f }, { "tone", 0.5f }, { "mix", 0.45f } } },
                { "reverb", { { "size", 0.2f }, { "mix", 0.1f } } } },
              "Ambiente", "Cada frase se repite varias veces, clara y marcada." },

            { "Slapback años 50", "Voz", {
                { "compressor", { { "threshold", -20.0f }, { "ratio", 4.0f }, { "makeup", 2.0f } } },
                { "eq", { { "low", -6.0f }, { "midFreq", 1800.0f }, { "mid", 4.0f }, { "high", -2.0f } } },
                { "delay", { { "time", 110.0f }, { "feedback", 0.1f }, { "tone", 0.4f }, { "mix", 0.6f } } } },
              "Ambiente", "Un solo rebote muy rápido, el sonido de Elvis y el rockabilly." },

            { "Eco de cañón", "Voz", {
                { "compressor", { { "threshold", -22.0f }, { "ratio", 4.0f }, { "makeup", 5.0f } } },
                { "delay", { { "time", 700.0f }, { "feedback", 0.6f }, { "tone", 0.2f }, { "mix", 0.5f }, { "pingpong", 1.0f } } },
                { "reverb", { { "size", 0.9f }, { "damping", 0.3f }, { "width", 1.0f }, { "mix", 0.35f } } } },
              "Ambiente", "Ecos largos y lejanos que van de un lado a otro, como gritar en un desfiladero." },

            { "Estadio", "Voz", {
                { "gate", { { "threshold", -55.0f }, { "release", 150.0f } } },
                { "compressor", { { "threshold", -26.0f }, { "ratio", 5.0f }, { "makeup", 5.0f } } },
                { "eq", { { "low", -6.0f }, { "midFreq", 2000.0f }, { "mid", 3.0f }, { "high", 2.0f } } },
                { "delay", { { "time", 250.0f }, { "feedback", 0.4f }, { "tone", 0.3f }, { "mix", 0.3f }, { "pingpong", 1.0f } } },
                { "reverb", { { "size", 1.0f }, { "damping", 0.5f }, { "width", 1.0f }, { "mix", 0.6f } } } },
              "Ambiente", "Enorme y lejana, con el rebote de la grada: como por la megafonía de un estadio." },

            { "Catedral", "Voz", {
                { "gate", { { "threshold", -58.0f }, { "release", 250.0f } } },
                { "eq", { { "low", -3.0f }, { "high", -2.0f } } },
                { "reverb", { { "size", 1.0f }, { "damping", 0.2f }, { "width", 1.0f }, { "mix", 0.8f } } } },
              "Ambiente", "Cola de reverb muy larga y oscura que casi tapa la voz: piedra y bóvedas." },

            // Carácter
            { "Radio antigua", "Voz", {
                { "eq", { { "low", -15.0f }, { "midFreq", 1500.0f }, { "mid", 8.0f }, { "high", -12.0f }, { "output", -3.0f } } },
                { "overdrive", { { "drive", 8.0f }, { "tone", 0.4f }, { "level", -6.0f } } },
                { "compressor", { { "threshold", -24.0f }, { "ratio", 6.0f }, { "makeup", 6.0f } } } },
              "Carácter", "Sonido de transistor de los años 40." },

            { "Teléfono", "Voz", {
                { "eq", { { "low", -15.0f }, { "midFreq", 1800.0f }, { "mid", 10.0f }, { "high", -15.0f }, { "output", -4.0f } } },
                { "lofi", { { "bits", 8.0f }, { "rate", 8000.0f }, { "mix", 1.0f } } },
                { "compressor", { { "threshold", -26.0f }, { "ratio", 8.0f }, { "makeup", 7.0f } } } },
              "Carácter", "Como al otro lado de una llamada: estrecha, digital y sin graves." },

            { "Megáfono", "Voz", {
                { "eq", { { "low", -15.0f }, { "midFreq", 2200.0f }, { "mid", 12.0f }, { "high", -8.0f }, { "output", -6.0f } } },
                { "distortion", { { "gain", 18.0f }, { "tone", 0.6f }, { "level", -14.0f } } },
                { "delay", { { "time", 90.0f }, { "feedback", 0.15f }, { "tone", 0.5f }, { "mix", 0.25f } } } },
              "Carácter", "Saturada y chillona, como un altavoz de manifestación." },

            { "Walkie-talkie", "Voz", {
                { "gate", { { "threshold", -45.0f }, { "release", 60.0f } } },
                { "eq", { { "low", -15.0f }, { "midFreq", 1600.0f }, { "mid", 9.0f }, { "high", -15.0f } } },
                { "lofi", { { "bits", 5.0f }, { "rate", 5000.0f }, { "mix", 1.0f } } },
                { "overdrive", { { "drive", 12.0f }, { "tone", 0.5f }, { "level", -8.0f } } } },
              "Carácter", "Radio de policía: comprimida, con ruido digital y cortes al callar." },

            { "Voz rasgada (rock)", "Voz", {
                { "gate", { { "threshold", -55.0f }, { "release", 120.0f } } },
                { "compressor", { { "threshold", -24.0f }, { "ratio", 5.0f }, { "attack", 3.0f }, { "makeup", 7.0f } } },
                { "overdrive", { { "drive", 16.0f }, { "tone", 0.55f }, { "level", -11.0f } } },
                { "eq", { { "low", -4.0f }, { "midFreq", 1500.0f }, { "mid", 4.0f }, { "high", 2.0f } } },
                { "delay", { { "time", 120.0f }, { "feedback", 0.1f }, { "mix", 0.2f } } },
                { "reverb", { { "size", 0.4f }, { "mix", 0.15f } } } },
              "Carácter", "Saturada y con garra, para rock y punk." },

            { "Locución / podcast", "Voz", {
                { "gate", { { "threshold", -55.0f }, { "release", 200.0f } } },
                { "eq", { { "low", -6.0f }, { "midFreq", 3000.0f }, { "mid", 2.0f }, { "high", 1.0f } } },
                { "deesser", { { "threshold", -32.0f }, { "range", 10.0f } } },
                { "compressor", { { "threshold", -24.0f }, { "ratio", 4.0f }, { "attack", 5.0f }, { "makeup", 7.0f } } } },
              "Carácter", "Hablada clara y pareja, sin eses molestas ni ambiente." },

            { "Locutor de radio", "Voz", {
                { "gate", { { "threshold", -55.0f }, { "release", 200.0f } } },
                { "autotune", { { "amount", 0.0f }, { "formant", -1.5f } } },
                { "eq", { { "low", 5.0f }, { "midFreq", 3500.0f }, { "mid", 3.0f }, { "high", 2.0f } } },
                { "deesser", { { "threshold", -32.0f }, { "range", 10.0f } } },
                { "compressor", { { "threshold", -30.0f }, { "ratio", 8.0f }, { "attack", 3.0f }, { "makeup", 11.0f } } } },
              "Carácter", "Voz grave, cercana y muy comprimida, de anuncio de radio." },

            { "Susurro íntimo", "Voz", {
                { "gate", { { "threshold", -62.0f }, { "release", 250.0f } } },
                { "eq", { { "low", -2.0f }, { "midFreq", 2500.0f }, { "mid", -2.0f }, { "high", 6.0f } } },
                { "deesser", { { "threshold", -36.0f }, { "range", 12.0f } } },
                { "compressor", { { "threshold", -32.0f }, { "ratio", 6.0f }, { "attack", 8.0f }, { "makeup", 12.0f } } },
                { "reverb", { { "size", 0.15f }, { "mix", 0.08f } } } },
              "Carácter", "Muy cerca del oído, con aire y detalle. Para cantar o hablar bajito." },

            // Especiales
            { "Ardilla", "Voz", {
                { "autotune", { { "amount", 0.0f }, { "transpose", 7.0f }, { "formant", 5.0f } } },
                { "compressor", { { "threshold", -20.0f }, { "ratio", 3.0f }, { "makeup", 4.0f } } } },
              "Especiales", "Más aguda y graciosa, como en los dibujos animados." },

            { "Voz de niño", "Voz", {
                { "autotune", { { "amount", 0.0f }, { "transpose", 4.0f }, { "formant", 3.5f } } },
                { "eq", { { "low", -6.0f }, { "high", 2.0f } } },
                { "compressor", { { "threshold", -20.0f }, { "ratio", 3.0f }, { "makeup", 4.0f } } } },
              "Especiales", "Más aguda y con timbre infantil, pero sin exagerar." },

            { "Gigante", "Voz", {
                { "autotune", { { "amount", 0.0f }, { "transpose", -5.0f }, { "formant", -3.5f }, { "voice", 0.0f } } },
                { "eq", { { "low", 3.0f }, { "high", -3.0f }, { "output", 4.0f } } },
                { "reverb", { { "size", 0.85f }, { "damping", 0.3f }, { "mix", 0.35f } } } },
              "Especiales", "Grave, lenta y enorme, como un gigante en una cueva." },

            { "Monstruo", "Voz", {
                { "autotune", { { "amount", 0.0f }, { "transpose", -8.0f }, { "formant", -6.0f }, { "voice", 0.0f } } },
                { "distortion", { { "gain", 14.0f }, { "tone", 0.3f }, { "level", -8.0f } } },
                { "reverb", { { "size", 0.8f }, { "damping", 0.2f }, { "mix", 0.35f } } } },
              "Especiales", "Muy grave, áspera y oscura, para dar miedo." },

            { "Robot", "Voz", {
                { "autotune", { { "speed", 0.0f }, { "amount", 1.0f } } },
                { "ringmod", { { "frequency", 50.0f }, { "motion", 0.0f }, { "mix", 0.85f } } },
                { "eq", { { "low", -4.0f }, { "midFreq", 2000.0f }, { "mid", 4.0f } } },
                { "compressor", { { "threshold", -24.0f }, { "ratio", 5.0f }, { "makeup", 8.0f } } },
                { "reverb", { { "size", 0.25f }, { "mix", 0.12f } } } },
              "Especiales", "Metálica y zumbante, de robot de película antigua." },

            { "Alienígena", "Voz", {
                { "autotune", { { "amount", 0.0f }, { "transpose", 3.0f }, { "formant", 4.0f } } },
                { "ringmod", { { "frequency", 420.0f }, { "motion", 0.6f }, { "mix", 0.5f } } },
                { "flanger", { { "rate", 0.25f }, { "depth", 0.8f }, { "feedback", 0.6f }, { "mix", 0.5f } } },
                { "eq", { { "low", -3.0f }, { "output", 12.0f } } },
                { "reverb", { { "size", 0.7f }, { "mix", 0.3f } } } },
              "Especiales", "Extraña, ondulante y metálica, de otro planeta." },

            { "Fantasma", "Voz", {
                { "compressor", { { "threshold", -22.0f }, { "ratio", 3.0f }, { "makeup", 6.0f } } },
                { "harmonizer", { { "interval", 4.0f }, { "level", 0.35f }, { "dry", 0.7f }, { "width", 1.0f } } },
                { "tremolo", { { "rate", 5.0f }, { "depth", 0.3f } } },
                { "delay", { { "time", 550.0f }, { "feedback", 0.55f }, { "tone", 0.25f }, { "mix", 0.4f }, { "pingpong", 1.0f } } },
                { "reverb", { { "size", 1.0f }, { "damping", 0.3f }, { "width", 1.0f }, { "mix", 0.75f } } } },
              "Especiales", "Temblorosa y lejana, rodeada de ecos y reverb." },

            { "Bajo el agua", "Voz", {
                { "eq", { { "low", 4.0f }, { "midFreq", 400.0f }, { "mid", 4.0f }, { "high", -15.0f }, { "output", -4.0f } } },
                { "wah", { { "mode", 0.0f }, { "position", 0.15f }, { "resonance", 0.6f }, { "mix", 1.0f } } },
                { "chorus", { { "rate", 0.4f }, { "depth", 1.0f }, { "mix", 0.6f } } },
                { "reverb", { { "size", 0.6f }, { "damping", 0.1f }, { "mix", 0.4f } } } },
              "Especiales", "Apagada y ondulante, como si cantaras sumergido." },

            { "8 bits", "Voz", {
                { "autotune", { { "speed", 0.0f }, { "amount", 1.0f } } },
                { "lofi", { { "bits", 4.0f }, { "rate", 11000.0f }, { "mix", 1.0f } } },
                { "eq", { { "low", -6.0f }, { "high", -3.0f }, { "output", 3.0f } } } },
              "Especiales", "Afinada al instante y con sonido de videojuego antiguo." },

            // --- Mezcla (pistas y buses) ---------------------------------------------------------
            { "Batería con pegada", "Mezcla", {
                { "peq", { { "hpSlope", 2.0f }, { "hpFreq", 30.0f }, { "b1Freq", 350.0f }, { "b1Gain", -2.5f }, { "b1Q", 1.0f } } },
                { "saturation", { { "amount", 0.3f }, { "character", 0.0f }, { "keepBelow", 90.0f } } },
                { "clipper", { { "input", 3.0f }, { "ceiling", -3.0f }, { "hardness", 0.7f } } } },
              "", "Limpia el subgrave, da cuerpo con cinta y recorta las puntas. Para la batería entera o su bus." },

            { "Bajo con cuerpo", "Mezcla", {
                { "saturation", { { "amount", 0.4f }, { "character", 1.0f }, { "keepBelow", 110.0f } } },
                { "utility", { { "monoBelow", 150.0f } } } },
              "", "Armónicos de válvula para que el bajo se oiga en altavoces pequeños, con el grave intacto y en el centro." },

            { "Estéreo recogido", "Mezcla", {
                { "utility", { { "width", 0.6f }, { "monoBelow", 120.0f } } } },
              "", "Cierra una muestra demasiado abierta y le devuelve el centro. Los graves quedan en mono." },

            // --- Máster (toda la mezcla; terminan siempre en el limitador) ----------------------
            { "Solo limitador", "Máster", {
                { "limiter", { { "gain", 0.0f }, { "ceiling", -1.0f }, { "release", 120.0f } } } },
              "", "Evita que la mezcla pase de -1 dB sin cambiar su sonido." },

            { "Máster suave", "Máster", {
                { "eq", { { "low", 1.0f }, { "midFreq", 2500.0f }, { "mid", 0.0f }, { "high", 1.5f } } },
                { "compressor", { { "threshold", -18.0f }, { "ratio", 2.0f }, { "attack", 30.0f }, { "release", 200.0f }, { "makeup", 2.0f } } },
                { "limiter", { { "gain", 2.0f }, { "ceiling", -1.0f }, { "release", 150.0f } } } },
              "", "Une un poco la mezcla y la sube sin que se note." },

            { "Máster con pegada", "Máster", {
                { "eq", { { "low", 2.0f }, { "midFreq", 2500.0f }, { "mid", -1.0f }, { "high", 2.5f } } },
                { "compressor", { { "threshold", -22.0f }, { "ratio", 3.0f }, { "attack", 20.0f }, { "release", 150.0f }, { "makeup", 3.0f } } },
                { "limiter", { { "gain", 5.0f }, { "ceiling", -1.0f }, { "release", 100.0f } } } },
              "", "Más fuerte y con más brillo y graves, para pop y rock." },

            { "Máster podcast", "Máster", {
                { "eq", { { "low", -3.0f }, { "midFreq", 3000.0f }, { "mid", 1.5f }, { "high", 1.0f } } },
                { "deesser", { { "threshold", -32.0f }, { "range", 8.0f } } },
                { "compressor", { { "threshold", -24.0f }, { "ratio", 4.0f }, { "attack", 10.0f }, { "release", 200.0f }, { "makeup", 4.0f } } },
                { "limiter", { { "gain", 4.0f }, { "ceiling", -1.0f }, { "release", 120.0f } } } },
              "", "Voces igualadas y claras, con el volumen de un podcast." },

            // --- Sidechain (la pista que manda se elige después en el propio pedal) -----------------
            { "Bombeo con el bombo", "Sidechain", {
                { "sidechain", { { "threshold", -36.0f }, { "ratio", 10.0f }, { "attack", 1.0f }, { "hold", 30.0f }, { "release", 240.0f },
                                 { "range", 18.0f }, { "keyHighCut", 150.0f } } } },
              "", "El volumen se hunde con cada bombo y vuelve despacio: el bombeo del house. Para colchones y sintes. Elige en el pedal la pista del bombo." },

            { "Hueco para el bombo", "Sidechain", {
                { "sidechain", { { "threshold", -30.0f }, { "ratio", 4.0f }, { "attack", 2.0f }, { "hold", 15.0f }, { "release", 90.0f },
                                 { "range", 8.0f }, { "keyHighCut", 150.0f } } } },
              "", "El bajo se aparta un momento con cada bombo, casi sin notarse. Elige en el pedal la pista del bombo." },

            { "Música bajo la voz", "Sidechain", {
                { "sidechain", { { "threshold", -36.0f }, { "ratio", 3.0f }, { "attack", 20.0f }, { "hold", 200.0f }, { "release", 600.0f },
                                 { "range", 9.0f }, { "keyLowCut", 120.0f }, { "keyHighCut", 8000.0f } } } },
              "", "La música baja cuando alguien habla o canta y vuelve al callar. Elige en el pedal la pista de la voz." },

            { "Teclado espacioso", "Teclados", {
                { "chorus", { { "rate", 0.5f }, { "depth", 0.4f }, { "mix", 0.35f } } },
                { "reverb", { { "size", 0.75f }, { "mix", 0.3f } } } } },

            { "Piano eléctrico vintage", "Teclados", {
                { "tremolo", { { "rate", 4.5f }, { "depth", 0.35f } } },
                { "overdrive", { { "drive", 6.0f }, { "tone", 0.5f }, { "level", -2.0f } } },
                { "reverb", { { "size", 0.5f }, { "mix", 0.2f } } } } },
        };
        return presets;
    }
}
