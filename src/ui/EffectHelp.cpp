#include "ui/EffectHelp.h"
#include "i18n/I18n.h"

#include <map>
#include <string>

namespace amt::ui
{
    namespace
    {
        struct Entry
        {
            const char* text;
            std::map<std::string, const char*> params;
        };

        const std::map<std::string, Entry>& table()
        {
            static const std::map<std::string, Entry> entries {
                { "gate", { "Puerta de ruido: deja pasar el sonido solo cuando supera el umbral. Quita el ruido de fondo, el zumbido del amplificador o la respiración entre frase y frase.",
                    { { "threshold", "Umbral: por debajo de este nivel se silencia. Súbelo hasta que desaparezca el ruido sin cortar el final de las notas." },
                      { "release", "Cierre: cuánto tarda en cerrarse cuando dejas de tocar. Más tiempo = colas de nota más naturales." } } } },
                { "compressor", { "Compresor: baja los golpes más fuertes para que el volumen sea más parejo y el sonido más presente.",
                    { { "threshold", "Umbral: a partir de este nivel empieza a bajar el volumen. Más bajo = comprime más a menudo." },
                      { "ratio", "Ratio: cuánto baja lo que pasa del umbral. 2-4:1 suave, 8:1 o más muy fuerte." },
                      { "attack", "Ataque: lo que tarda en reaccionar. Corto controla los golpes; largo deja pasar el ataque de la nota." },
                      { "release", "Suelta: lo que tarda en volver al volumen normal." },
                      { "makeup", "Ganancia: sube el volumen de salida para compensar lo que el compresor ha bajado." } } } },
                { "limiter", { "Limitador: no deja que el sonido pase del techo, por fuerte que llegue. Va al final del máster para subir el volumen de la mezcla sin que sature.",
                    { { "gain", "Ganancia: sube la señal antes de limitarla. Más ganancia = más volumen y menos diferencia entre lo suave y lo fuerte." },
                      { "ceiling", "Techo: el máximo que puede salir. -1 dB deja margen para MP3 y plataformas de música." },
                      { "release", "Suelta: lo que tarda en volver a la normalidad tras un pico. Corta = más volumen pero puede bombear." } } } },
                { "clipper", { "Recortador: corta la punta de los golpes que pasan del techo, sin bajar el volumen de lo que viene detrás (eso es lo que hace un limitador). En batería y en el máster gana volumen sin bombeo. Pasa de 3 dB recortados con cuidado: ya se oye.",
                    { { "input", "Entrada: sube la señal contra el techo. Más entrada = más recorte y más volumen." },
                      { "ceiling", "Techo: ninguna muestra sale por encima de este nivel." },
                      { "hardness", "Dureza: a 0 % la onda se dobla poco a poco desde muy abajo (más cálido); a 100 % se corta en seco al llegar al techo (más limpio hasta ahí, más áspero al cortar)." } } } },
                { "sidechain", { "Sidechain: baja esta pista cada vez que suena otra. Sirve para que el bajo deje sitio al bombo, para el bombeo de la música electrónica o para que la música se aparte cuando alguien habla. Elige en «Pista que manda» a quién sigue. Ponlo al final de la cadena.",
                    { { "threshold", "Umbral: a partir de qué nivel de la pista que manda empieza a bajar esta. Bájalo hasta que el medidor se mueva con cada golpe." },
                      { "ratio", "Ratio: cuánto baja. 2-4:1 deja sitio sin que se note; 10:1 o más, bombeo claro." },
                      { "attack", "Ataque: lo que tarda en bajar. 1-5 ms para un bombo; 20 ms para una voz. Con graves, un ataque muy corto puede hacer un chasquido." },
                      { "hold", "Retención: cuánto se queda abajo antes de empezar a volver. Evita que suba y baje entre sílabas." },
                      { "release", "Suelta: lo que tarda en volver. Ajústala para que llegue arriba justo antes del siguiente bombo." },
                      { "range", "Máx. reducción: lo más que puede bajar la pista, por fuerte que suene la otra." },
                      { "keyLowCut", "Clave: desde. Quita los graves de lo que escucha el pedal (no de lo que suena). A 20 Hz no quita nada." },
                      { "keyHighCut", "Clave: hasta. Quita los agudos de lo que escucha el pedal. A 150 Hz sigue solo al bombo aunque la pista sea la batería entera. A 20 kHz no quita nada." },
                      { "mix", "Mezcla: 100 % = todo el efecto; menos, se suma parte del sonido sin bajar." },
                      { "listen", "Oír clave: suena lo que escucha el pedal (la otra pista ya filtrada) para ajustar «desde» y «hasta». Apágalo al terminar." } } } },
                { "utility", { "Utilidad de canal: lo que tiene la cabecera de cualquier mesa. Ganancia antes de los pedales, inversión de fase para micrófonos que se cancelan, retardo fino para alinearlos, anchura estéreo y graves en mono, con un medidor de correlación entre los dos lados.",
                    { { "gain", "Ganancia: sube o baja la señal en este punto de la cadena. Ponla la primera para entrar con buen nivel en los pedales siguientes." },
                      { "delay", "Retardo: retrasa la pista a propósito. Sirve para alinear dos micrófonos del mismo instrumento: 1 ms son unos 34 cm de distancia." },
                      { "width", "Anchura: 100 % no cambia nada; 0 % la deja en mono; 200 % la abre el doble. Compruébala con el botón MONO del estudio." },
                      { "monoBelow", "Mono hasta: por debajo de esta frecuencia, los graves van al centro. 100-150 Hz da un bajo firme. A 20 Hz no actúa." },
                      { "invertLeft", "Invertir izq.: da la vuelta a la fase del lado izquierdo. En una pista mono, activa los dos." },
                      { "invertRight", "Invertir der.: da la vuelta a la fase del lado derecho. Si al sumar dos micrófonos el sonido se queda sin cuerpo, invierte los dos lados en una de las pistas." },
                      { "swapSides", "Cambiar lados: lo de la izquierda suena a la derecha y al revés." } } } },
                { "saturation", { "Saturación: añade armónicos (calor, cuerpo, presencia) sin quitar graves ni agudos. Es la que sirve para batería, bajo, voces o la mezcla entera; Overdrive, Distorsión y Fuzz son pedales de guitarra y recortan los graves a propósito.",
                    { { "amount", "Cantidad: cuánto satura. A 0 % no cambia nada; 20-40 % da cuerpo sin que se note como efecto; más, ya suena distorsionado." },
                      { "character", "Carácter: Cinta, redonda y suave; Válvula, más cálida y llena (armónicos pares); Transistor, limpia hasta que rompe de golpe." },
                      { "keepBelow", "Respetar hasta: por debajo de esta frecuencia no satura. 100-150 Hz conserva firme el grave del bajo o del bombo mientras el resto se ensucia. A 20 Hz satura todo." },
                      { "mix", "Mezcla: proporción entre el sonido limpio y el saturado." },
                      { "output", "Salida: volumen después de saturar." },
                      { "autoGain", "Igualar volumen: mantiene el mismo volumen medio al subir la cantidad, para comparar sin que engañe el volumen. Apágalo si lo que quieres es que suba." } } } },
                { "overdrive", { "Overdrive: saturación suave, como un amplificador de válvulas al límite.",
                    { { "drive", "Drive: cantidad de saturación." },
                      { "tone", "Tono: hacia la izquierda más oscuro, hacia la derecha más brillante." },
                      { "level", "Nivel: volumen de salida del pedal." } } } },
                { "distortion", { "Distorsión: saturación más dura, para rock y metal.",
                    { { "gain", "Ganancia: cantidad de distorsión." },
                      { "tone", "Tono: hacia la izquierda más oscuro, hacia la derecha más brillante." },
                      { "level", "Nivel: volumen de salida del pedal." } } } },
                { "fuzz", { "Fuzz: saturación extrema y áspera, de los sesenta.",
                    { { "fuzz", "Fuzz: cantidad de saturación." },
                      { "tone", "Tono: hacia la izquierda más oscuro, hacia la derecha más brillante." },
                      { "level", "Nivel: volumen de salida del pedal." } } } },
                { "amp", { "Amplificador: simula un amplificador de guitarra con su ecualización y, si quieres, su pantalla (altavoz).",
                    { { "gain", "Ganancia: cuánto satura el previo. Bajo = limpio, alto = distorsionado." },
                      { "bass", "Graves del amplificador." },
                      { "mid", "Medios del amplificador." },
                      { "treble", "Agudos del amplificador." },
                      { "master", "Master: volumen de salida." },
                      { "cabinet", "Pantalla: simula el altavoz. Déjala encendida si conectas la guitarra directa a la interfaz; apágala si después usas otro simulador de pantalla." } } } },
                { "eq", { "Ecualizador: sube o baja graves, medios y agudos.",
                    { { "low", "Graves: cuerpo del sonido. Bájalos en voces y guitarras para quitar retumbe." },
                      { "midFreq", "Frec. medios: dónde actúa el mando de medios." },
                      { "mid", "Medios: sube o baja la zona elegida en Frec. medios." },
                      { "high", "Agudos: brillo y aire." },
                      { "output", "Salida: volumen después de ecualizar." } } } },
                { "peq", { "EQ paramétrico: el ecualizador de estudio. Corta graves y agudos que sobran, ajusta estantes y cuatro campanas con su frecuencia, ganancia y anchura (Q). Pulsa «Curva» para verlo y moverlo sobre el espectro de lo que suena.",
                    {
                      { "hpSlope", "Paso altos: quita lo que está por debajo de su frecuencia. 12, 24 o 48 dB por octava (más = corte más brusco). Apagado por defecto." },
                      { "hpFreq", "Frec. P. altos: desde dónde corta el paso altos. Voces: 80-120 Hz; guitarras: 80-100 Hz." },
                      { "lowFreq", "Frec. graves: dónde empieza el estante de graves." },
                      { "lowGain", "Graves: sube o baja todo lo que está por debajo de su frecuencia." },
                      { "b1Freq", "Frec. 1: centro de la primera campana." },
                      { "b1Gain", "Banda 1: cuánto sube o baja la primera campana." },
                      { "b1Q", "Q 1: anchura de la primera campana. Baja = ancha y suave; alta = estrecha (para quitar una resonancia)." },
                      { "b2Freq", "Frec. 2: centro de la segunda campana." },
                      { "b2Gain", "Banda 2: cuánto sube o baja la segunda campana." },
                      { "b2Q", "Q 2: anchura de la segunda campana." },
                      { "b3Freq", "Frec. 3: centro de la tercera campana." },
                      { "b3Gain", "Banda 3: cuánto sube o baja la tercera campana." },
                      { "b3Q", "Q 3: anchura de la tercera campana." },
                      { "b4Freq", "Frec. 4: centro de la cuarta campana." },
                      { "b4Gain", "Banda 4: cuánto sube o baja la cuarta campana." },
                      { "b4Q", "Q 4: anchura de la cuarta campana." },
                      { "highFreq", "Frec. agudos: dónde empieza el estante de agudos." },
                      { "highGain", "Agudos: brillo y aire por encima de su frecuencia." },
                      { "lpSlope", "Paso bajos: quita lo que está por encima de su frecuencia (siseo, agudos ásperos). Apagado por defecto." },
                      { "lpFreq", "Frec. P. bajos: desde dónde corta el paso bajos." },
                      { "output", "Salida: volumen después de ecualizar." } } } },
                { "treble", { "Filtro de agudos: control fino de la parte alta. Corta el siseo o la aspereza con la pendiente que elijas y ajusta el brillo en décimas de dB. Para mover un mando muy despacio, arrastra con Ctrl pulsado.",
                    { { "cutSlope", "Corte: cuánto baja lo que está por encima de la frecuencia. 6 dB/oct apenas se nota; 48 dB/oct corta en seco." },
                      { "cutFreq", "Frec. corte: desde dónde corta. 16-18 kHz limpia sin que se note; 8-10 kHz oscurece." },
                      { "cutPeak", "Realce: sube un poco justo antes del corte, para no perder presencia o para barridos de filtro. No actúa con 6 dB/oct." },
                      { "shelfFreq", "Frec. brillo: centro de la zona que sube o baja el mando Brillo." },
                      { "shelfGain", "Brillo: sube (aire) o baja (suaviza) los agudos por encima de su frecuencia." },
                      { "listen", "Oír lo quitado: suena solo la diferencia entre la entrada y la salida. Si oyes música y no siseo, estás quitando de más. Apágalo al terminar." } } } },
                { "wah", { "Wah: filtro que barre de grave a agudo, el «gua-gua» del funk.",
                    { { "mode", "Auto: encendido, el filtro se abre solo según la fuerza con que tocas. Apagado, lo mueves tú con Pedal." },
                      { "position", "Pedal: posición del pedal en modo manual (talón = grave, punta = agudo)." },
                      { "sensitivity", "Sensibilidad: en modo automático, cuánto se abre con cada nota." },
                      { "resonance", "Resonancia: lo marcado que suena el filtro." },
                      { "mix", "Mezcla: proporción de sonido con efecto." } } } },
                { "chorus", { "Chorus: duplica el sonido con pequeñas variaciones, como si tocaran varios a la vez.",
                    { { "rate", "Velocidad de la ondulación." },
                      { "depth", "Profundidad: cuánto varía." },
                      { "mix", "Mezcla: proporción de sonido con efecto." } } } },
                { "flanger", { "Flanger: barrido metálico tipo «avión».",
                    { { "rate", "Velocidad del barrido." },
                      { "depth", "Profundidad del barrido." },
                      { "feedback", "Realimentación: más intensa y metálica (positiva o negativa cambia el color)." },
                      { "mix", "Mezcla: proporción de sonido con efecto." } } } },
                { "phaser", { "Phaser: barrido suave y giratorio.",
                    { { "rate", "Velocidad del barrido." },
                      { "depth", "Profundidad del barrido." },
                      { "feedback", "Realimentación: más intensa y marcada." },
                      { "mix", "Mezcla: proporción de sonido con efecto." } } } },
                { "tremolo", { "Trémolo: sube y baja el volumen rítmicamente.",
                    { { "rate", "Velocidad de las subidas y bajadas." },
                      { "depth", "Profundidad: cuánto baja el volumen." },
                      { "shape", "Forma: a la izquierda ondulado suave, a la derecha cortes secos." } } } },
                { "delay", { "Delay: repite lo que tocas, como un eco.",
                    { { "time", "Tiempo entre repeticiones." },
                      { "feedback", "Repeticiones: cuántas veces se repite (más = eco más largo)." },
                      { "tone", "Tono de las repeticiones: a la izquierda más oscuras, a la derecha más brillantes." },
                      { "mix", "Mezcla: volumen de las repeticiones." },
                      { "pingpong", "Ping-pong: las repeticiones saltan de un altavoz al otro." } } } },
                { "reverb", { "Reverb: ambiente de sala, de una habitación a una catedral.",
                    { { "size", "Sala: tamaño del espacio (duración de la cola)." },
                      { "damping", "Brillo: a la izquierda una sala apagada, a la derecha más brillante." },
                      { "width", "Anchura: lo abierta que suena entre los dos altavoces." },
                      { "mix", "Mezcla: cantidad de reverb." } } } },
                { "autotune", { "Afinador automático: lleva la voz a la nota correcta más cercana. Desde una corrección natural que no se nota hasta el efecto robótico (Cher). Funciona con una sola voz o un instrumento que toque nota a nota.",
                    { { "key", "Tonalidad de la canción. Con la escala Cromática da igual." },
                      { "scale", "Escala: las notas permitidas. Cromática = cualquier nota (si no sabes la tonalidad)." },
                      { "speed", "Velocidad: lo que tarda en llevar la voz a la nota. 0 ms = efecto Cher; 10-30 ms pop; 50-150 ms natural, deja pasar el vibrato." },
                      { "amount", "Intensidad: cuánta corrección se aplica (100 % = toda)." },
                      { "transpose", "Transponer: sube o baja la voz en semitonos (12 = una octava)." },
                      { "formant", "Formante: cambia el timbre sin cambiar la nota. Arriba más infantil, abajo más grave y oscura." },
                      { "voice", "Tipo de voz: grave, media o aguda. Ayuda a detectar bien la nota; con voz aguda hay menos retraso." } } } },
                { "harmonizer", { "Armonizador: añade una segunda voz que canta contigo a un intervalo de la escala (por ejemplo una tercera por encima).",
                    { { "key", "Tonalidad de la canción, para que la armonía siga sus notas." },
                      { "scale", "Escala de la canción." },
                      { "interval", "Intervalo de la segunda voz respecto a la tuya." },
                      { "level", "Armonía: volumen de la segunda voz." },
                      { "dry", "Voz original: volumen de tu voz." },
                      { "width", "Anchura: separa la armonía hacia un lado." },
                      { "voice", "Tipo de voz: grave, media o aguda." } } } },
                { "deesser", { "De-esser: suaviza las eses y ches demasiado fuertes sin tocar el resto de la voz.",
                    { { "frequency", "Frecuencia: desde dónde actúa (5-8 kHz suele ir bien)." },
                      { "threshold", "Umbral: a partir de qué fuerza actúa. Más bajo = actúa más." },
                      { "range", "Reducción: cuánto puede bajarlas como máximo." },
                      { "listen", "Solo eses: escucha solo lo que se está rebajando, para ajustar Frecuencia. Apágalo al terminar." } } } },
                { "doubler", { "Doblador: simula que la frase se grabó dos veces, una a cada lado. Voz más ancha y gruesa.",
                    { { "spread", "Separación: pequeño retraso entre las copias." },
                      { "variation", "Variación: cuánto varían de tono y tiempo, como dos tomas reales." },
                      { "mix", "Mezcla: volumen de las copias." },
                      { "width", "Anchura: lo separadas que suenan a izquierda y derecha." } } } },
                { "ringmod", { "Modulador en anillo: multiplica el sonido por un tono. Con frecuencias graves (30-80 Hz) da la voz metálica de robot; con agudas, sonidos de campana o de otro mundo.",
                    { { "frequency", "Frecuencia del tono que modula. Grave = zumbido de robot; aguda = metálico y extraño." },
                      { "motion", "Movimiento: hace subir y bajar la frecuencia despacio (hasta una octava), para un sonido que ondula." },
                      { "mix", "Mezcla: proporción de sonido modulado." } } } },
                { "lofi", { "Lo-fi: reduce la calidad a propósito (menos bits y menos muestras por segundo). Sonido de juguete, de walkie-talkie o de videojuego antiguo.",
                    { { "bits", "Bits: menos bits = más ruido y aspereza (16 = sin cambios, 4 = muy sucio)." },
                      { "rate", "Muestreo: menos muestras por segundo = sonido más apagado y metálico (8000 Hz = teléfono)." },
                      { "mix", "Mezcla: proporción de sonido degradado." } } } },
            };
            return entries;
        }
    }

    juce::String effectHelp (const juce::String& effectId)
    {
        const auto& t = table();
        const auto it = t.find (effectId.toStdString());
        if (it == t.end())
            return {};
        return juce::String::fromUTF8 (amt::i18n::tr (it->second.text))
             + juce::String::fromUTF8 (amt::i18n::tr ("\nConmutador de abajo: encender o apagar. Flechas: mover el pedal en la cadena. X: quitarlo."));
    }

    juce::String paramHelp (const juce::String& effectId, const juce::String& paramId)
    {
        const auto& t = table();
        const auto it = t.find (effectId.toStdString());
        if (it == t.end())
            return {};
        const auto p = it->second.params.find (paramId.toStdString());
        if (p == it->second.params.end())
            return {};
        return juce::String::fromUTF8 (amt::i18n::tr (p->second));
    }
}
