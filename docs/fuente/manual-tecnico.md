# Preparación
## Cómo usar este manual
Este manual es para quien graba, mezcla o masteriza con AudioMasterTool y quiere saber qué ocurre con la señal en cada punto. Contiene todas las funciones del programa. Las instrucciones de uso son las mismas que las de la ayuda del programa; a ellas se añaden el orden exacto del proceso, los valores fijos que no se ven en pantalla, los límites y los procedimientos de trabajo.

- Los recuadros **Dato técnico** dan el comportamiento interno: puntos de toma, constantes de tiempo, retardos y normas de medida. Salen del código de la versión que figura en la portada.
- Los recuadros **Atención** señalan lo que puede estropear una sesión o dar un resultado distinto del que esperas.
- Las tablas de pedales (nombres, rangos y valores iniciales) las escribe el propio programa.
- Dentro del programa, **Alt** + ratón explica cualquier control y **F1** deja la explicación fija.

!! Hay partes que todavía no se han probado con equipos reales: interfaces ASIO, controladores MIDI, plugins VST3 de terceros y la medida automática de latencia. Haz una prueba completa con tu equipo antes de una sesión con músicos. La lista entera está en *Límites conocidos*.

### Resumen de especificaciones
| Concepto | Valor |
|---|---|
| Sistema | Windows 10 u 11 de 64 bits |
| Controladores de audio | ASIO, Windows Audio (WASAPI), DirectSound |
| Canales seleccionables | Hasta 16 entradas y 8 salidas |
| Frecuencia de trabajo | La del dispositivo de audio |
| Formato interno | 32 bits en coma flotante |
| Tomas | WAV de 32 bits en coma flotante (inicial) o 24 bits |
| Pistas por proyecto | 256, buses incluidos |
| Envíos por pista | 8, antes o después del volumen |
| Pedales incluidos | 32, más plugins VST3 de efecto |
| Duración máxima de una toma | 2 horas |
| Tempo | 30 a 300 BPM; hasta 200 cambios por canción |
| Deshacer en el estudio | 100 pasos |
| Exportación | WAV 16, 24 o 32 bits, FLAC y MP3 de 320 kbps; 44,1, 48 o 96 kHz o la del proyecto |
| Medida de sonoridad | ITU-R BS.1770-4 y EBU R128 |

## Arranque
### La primera vez
@ayuda Primeros pasos > La primera vez
@captura tec-programa | Configuración inicial: los atajos y el sitio de los paneles, como en el programa que se elija
### La pantalla de arranque
@ayuda Primeros pasos > La pantalla de arranque
@captura tec-arranque | Pantalla de arranque: plantillas, canciones recientes y la última canción
### Elegir qué herramientas se ven
@ayuda Primeros pasos > Elegir qué herramientas se ven
!> **Plantilla «Grupo con varias entradas».** Bombo en la entrada 1, caja en la 2, aéreos en 3-4 (estéreo), bajo en la 5, guitarras en 6 y 7 y voz en la 8. La batería sale por su bus y la escucha a través del programa está apagada en todas.

## Ajustes de audio y dispositivos
@ayuda Ajustes
!> **Canales.** La página deja activar hasta 16 entradas y 8 salidas, por pares. La mezcla del estudio sale siempre por las salidas 1-2; el metrónomo puede ir a la 3-4, 5-6 o 7-8, y los auriculares de la mesa de DJ, a la 3-4.
!> **Frecuencia de muestreo.** El proyecto trabaja a la frecuencia del dispositivo. Si la cambias, las tomas se vuelven a cargar convertidas (sinc con ventana de Kaiser, unos 100 dB de rechazo). Decídela antes de grabar.
### Retardo que añade el búfer
Tiempo de un búfer, en milisegundos. Al escuchar la entrada a través del programa hay que contar al menos dos (entrada y salida), más los conversores de la interfaz y los pedales con retardo.

| Búfer (muestras) | 44,1 kHz | 48 kHz | 96 kHz |
|---|---|---|---|
| 64 | 1,45 | 1,33 | 0,67 |
| 128 | 2,90 | 2,67 | 1,33 |
| 256 | 5,80 | 5,33 | 2,67 |
| 512 | 11,61 | 10,67 | 5,33 |
| 1024 | 23,22 | 21,33 | 10,67 |

### Dispositivos
@ayuda Dispositivos

## Flujo de señal
Conocer este orden evita la mayoría de las sorpresas al mezclar. Vale igual al reproducir, al congelar y al exportar.
@diagrama flujo
### Orden exacto en cada pista
1. **Tomas** (con su volumen, sus fundidos y los fundidos cruzados) o el instrumento de la pista MIDI. Si la pista está armada y con los auriculares encendidos, se suma la entrada en directo.
2. **Grabación**: se toma de la entrada, antes de cualquier pedal. Siempre queda en seco.
3. **Pedalera**, de izquierda a derecha.
4. **Toma para sidechain**: la señal que siguen otras pistas sale de aquí, después de los pedales y antes del volumen y del silencio.
5. **Envíos PRE**: antes del volumen y del panorama, pero después del silencio.
6. **Volumen y panorama**, con la ley de panorama del proyecto.
7. **Envíos normales** (después del volumen y del panorama).
8. **Salida** al máster o a un bus.

### Orden exacto en el máster
1. Suma de las pistas y los buses que salen al máster.
2. Pedalera del máster.
3. Volumen **GENERAL**.
4. Medidores de pico y sonoridad.
5. **Correlación**, **MONO** y **DIM**: solo en la escucha.
6. **Metrónomo**: se suma a la salida después de todo. No entra en las tomas, en los medidores ni en la exportación.
7. Protección de salida: nada pasa de 0 dBFS hacia los altavoces, y un valor no válido se cambia por silencio. La barra de estado avisa si hay saturación o cortes de audio.

!> **Pedales antes del volumen.** Un compresor o una saturación de la pista no cambian de comportamiento al mover el volumen de la pista. Los del bus y los del máster sí, porque les llega más o menos señal.
!! El volumen **GENERAL** va detrás del limitador del máster. Si lo subes por encima de 0 dB, la mezcla puede pasar del techo que fijaste en el limitador. Déjalo en 0 dB y ajusta la ganancia dentro del limitador.

### Dónde mide cada medidor
| Medidor | Punto de medida |
|---|---|
| Pista armada (entrada) | Lo que se va a grabar, antes de pedales y volumen. La marca roja aparece a partir de 0,995 del máximo y se queda 3 segundos |
| Pista (reproducción) | Después de pedales, volumen, panorama y silencio |
| Pico y LUFS del transporte | Después de la pedalera del máster y del volumen general |
| Reducción del sidechain | Dentro del pedal, en dB |
| Correlación del transporte | Salida del máster, media de unos 300 ms |
| Correlación de Utilidad de canal | Salida de ese pedal, media de unos 300 ms |

### Estructura de ganancia
- El volumen de una pista nueva empieza en **-1,9 dB** y llega a **+3,5 dB**. El volumen general empieza en 0 dB.
- Dentro del programa la señal va en coma flotante: un bus por encima de 0 dBFS no recorta por sí mismo. Sí recortan el conversor de la interfaz, los pedales con techo y los archivos de 16 y 24 bits.
- Graba con picos entre -18 y -10 dBFS. Con tomas de 32 bits el archivo no recorta, pero el conversor de entrada sí: el nivel se ajusta en el previo.
- El **Compresor** se inserta con +6 dB de ganancia de salida. Si solo quieres controlar picos, bájala antes de comparar.
- Para entrar con buen nivel en una cadena, pon **Utilidad de canal** la primera y usa su **Ganancia**.

### Ley de panorama
| Ley | Centro | A un lado | Cuándo |
|---|---|---|---|
| Potencia constante, 0 dB en el centro | 0 dB | +3 dB en ese lado | Proyectos nuevos |
| Potencia constante, -3 dB en el centro | -3 dB | 0 dB en ese lado | Compatibilidad con mezclas hechas con esa ley |
| Balance | 0 dB | 0 dB en ese lado, el otro se apaga | Proyectos anteriores a la 0.28 |

!! Con la ley de 0 dB en el centro, una pista llevada del todo a un lado sube 3 dB en ese canal. Tenlo en cuenta si su pico ya estaba cerca del límite. Cambiar la ley con la mezcla hecha altera el equilibrio de todas las pistas con panorama.

### Compensación de retardo
- El retardo que declara cada pedal o plugin se compensa al reproducir y al exportar: la pista se lee adelantada esa cantidad.
- Con buses, cada camino más corto espera al más largo, así que la pista directa y su envío llegan a la vez. Hasta 65.536 muestras.
- Un pedal apagado mantiene su retardo, para que nada se mueva al compararlo.
- **La entrada en directo no se puede compensar**: con pedales que retrasan, se oye tarde.

| Pedal | Retardo | A 48 kHz |
|---|---|---|
| Limitador | 1,5 ms | 72 muestras |
| Recortador | 64 muestras | 1,3 ms |
| Saturación | 48 muestras | 1,0 ms |
| Overdrive, Distorsión, Fuzz y Amplificador | 15 muestras | 0,3 ms |
| Afinador y Armonizador, voz grave | 50 ms | 2.416 muestras |
| Afinador y Armonizador, voz media | 38 ms | 1.816 muestras |
| Afinador y Armonizador, voz aguda | 25 ms | 1.216 muestras |
| Plugins VST3 | El que declare el plugin | |
| Los demás | No declaran retardo | |

Desde la v0.42 también se compensa el sobremuestreo ×2 de Overdrive, Distorsión, Fuzz y Amplificador, así que se puede mezclar en paralelo la misma señal limpia y saturada con ellos sin filtro de peine por retardo. Sus filtros de tono sí giran la fase, como los de un pedal de verdad; si eso molesta, usa **Saturación**, que lleva su propia mezcla.

# Grabación
## La ventana del Estudio
@ayuda Estudio > Cómo está colocado
### Explorador
@ayuda Estudio > Explorador: arrastra a la canción
### Herramientas
@ayuda Estudio > Herramientas
### Mezclador
@ayuda Estudio > Mezclador
## Proyectos y archivos
@ayuda Estudio > Proyectos
### Qué hay en la carpeta de un proyecto
| Archivo o carpeta | Contenido |
|---|---|
| project.xml | La sesión: pistas, tomas, mezcla, pedales, automatización y tempo |
| project.autosave.xml | Autoguardado de los cambios sin guardar. Se borra al guardar |
| Copias de seguridad | Las 10 últimas versiones guardadas de project.xml |
| Audio | Tomas WAV, tomas MIDI, audio congelado y tomas derivadas (afinadas, invertidas o estiradas) |
| .amttoma junto a un WAV | Ficha de una toma que aún no está en el proyecto guardado. Sirve para recuperarla |
| .amtpitch junto a un WAV | Notas y cambios de **Afinar a mano**, para volver a editarlos |

### Compartir una canción
@ayuda Estudio > Compartir una canción
### Pasar una canción a otro programa, o traerla
@ayuda Estudio > Pasar una canción a otro programa, o traerla
### Cómo se guarda la ubicación de un instrumento
| En project.xml | Dónde se busca al abrir |
|---|---|
| library:paquete/archivo.sfz | En *Documentos\AudioMasterTool\Biblioteca* y en las carpetas añadidas en **Instrumentos** |
| project:carpeta/archivo.sfz | Dentro de la carpeta del proyecto |
| home:carpeta/archivo.sfz | En la carpeta personal de quien lo abre |
| Ruta completa | Solo en ese sitio (otro disco, fuera de la biblioteca) |

- Los plugins VST3 no van dentro: tienen que estar instalados en el otro equipo. Se reconocen aunque estén en otra carpeta.
- Un proyecto con buses, envíos, automatización, pistas congeladas o cambios de tempo no se abre en versiones anteriores a la 0.30.0. Con instrumentos de la biblioteca, necesita la 0.36.0.
### Qué lleva el zip para compartir
| Va dentro | No va dentro |
|---|---|
| project.xml de lo último guardado | Copias de seguridad y autoguardado |
| Solo el audio y el MIDI que usa la canción | Tomas ya borradas |
| Tus instrumentos SFZ y SoundFont, si lo marcas | Instrumentos del catálogo (se ofrecen al abrir) y plugins VST3 |

### Plantillas y presets de pista
@ayuda Estudio > Plantillas y presets de pista
!> **Memoria.** Las tomas de más de 30 segundos se leen del disco con unos 4 segundos de adelanto: unos 4 MB por pista estéreo que esté sonando, dure lo que dure. Las cortas se cargan enteras (unos 23 MB por minuto estéreo a 48 kHz). Con *Leer las tomas largas desde el disco* quitado (**Transporte → Latencia...**), todas se cargan enteras.

!> **Copias para leer.** Un archivo comprimido o a otra frecuencia que la tarjeta se convierte a un WAV aparte, en *%LOCALAPPDATA%\AudioMasterTool\cache\tomas*, junto con el dibujo de las ondas. Es audio de tus canciones fuera de su carpeta: se borra solo a los 30 días sin usarse, y puedes borrar esa carpeta cuando quieras con el programa cerrado.

## Pistas
@ayuda Estudio > Pistas
### Menú de la pista (engranaje)
- **Importar audio** o, en una pista MIDI, **Importar MIDI**.
- **Sonido**, **Abrir la ventana del plugin**, **Tocar por el canal 10** y **Nueva toma MIDI vacía** (solo en pistas MIDI).
- **Entrada MIDI**, **Salida MIDI** y **Salidas del instrumento** (solo en pistas MIDI).
- **Congelar** y **Descongelar**, **Salida y envíos**, **Automatización**.
- **Preset de pista**: guardar esta pista como preset, o poner uno en ella.
- **Subir**, **Bajar**, **Color** y **Eliminar pista**.
!> **Solo.** Es un solo en el sitio: conserva el panorama y la parte de los buses que corresponde a la pista. En un bus, deja pasar lo que le llega. No afecta a la exportación por pistas separadas.

## Latencia de grabación
@ayuda Estudio > Latencia
### Procedimiento de medida
1. Elige en **Ajustes** el controlador, la frecuencia y el búfer con los que vas a grabar.
2. Conecta con un cable una salida de línea a una entrada de línea. Baja el volumen de los altavoces.
3. Abre **Latencia → Medir la latencia automáticamente**. Suenan tres ráfagas de ruido y el programa busca su retorno por correlación en las entradas activas, con una espera de hasta medio segundo.
4. Acepta el ajuste propuesto y comprueba: graba el metrónomo por ese mismo cable y mira si los golpes caen en la rejilla.
5. Repite la medida si cambias el controlador, la frecuencia o el búfer.
!> El ajuste manual va de -30 a +30 ms en pasos fijos, y se añade el valor medido. Afecta a las pistas de entrada de audio. En las pistas de instrumento y MIDI solo se descuenta el retardo de salida, porque quien toca reacciona a lo que oye.
!! Medir con un micrófono delante del altavoz suma el tiempo que tarda el sonido en el aire: unos 3 ms por metro. Con cable la medida es la del equipo.

## Grabar
@ayuda Estudio > Grabar
### Grabar el audio de un vídeo o del navegador
@ayuda Estudio > Grabar el audio de un vídeo o del navegador
### Grabar un tramo o por tomas
@ayuda Estudio > Grabar un tramo o por tomas
### Escucha de los músicos
- La mezcla sale por las salidas 1-2. **No hay mezclas de auriculares independientes** por músico: si las necesitas, hazlas en el mezclador de la interfaz de audio.
- Para que el batería oiga el metrónomo sin que salga por la sala, usa **Transporte → Latencia... → Salidas del metrónomo**.
- Para escuchar sin retardo, apaga los auriculares de la pista y usa la escucha directa de la interfaz.
- Con el afinador en la pista, quítalo durante la toma: retrasa entre 25 y 50 ms.
!> **Seguridad de la toma.** Cada toma tiene 20 segundos de margen si el disco se atasca. Si aun así se pierde algo, ese trozo queda en silencio y el resto conserva su sitio. El archivo se pone al día cada segundo. Si la interfaz se desconecta, la grabación se cierra sola y guarda lo grabado.
### Lista de comprobación antes de grabar
1. Proyecto creado, con el tempo y el compás definitivos: si los cambias después el audio se estira, y cuanto menos haga falta, mejor suena.
2. Controlador ASIO, frecuencia y búfer elegidos; latencia medida.
3. Cada pista con su entrada, armada y con nombre.
4. Nivel ajustado en el previo con el pasaje más fuerte; sin marca roja.
5. Metrónomo solo en auriculares y cuenta previa de 1 o 2 compases.
6. Sitio libre en el disco: unos 11,5 MB por minuto y canal a 48 kHz y 32 bits.
7. Prueba de 10 segundos: grabar, parar, escuchar y comprobar la sincronía.

## Instrumentos virtuales
@ayuda Instrumentos
!> **Formatos.** SFZ (motor sfizz), SoundFont 2 (TinySoundFont) y VST3. No se cargan plugins CLAP ni VST2. Una pista de **instrumento virtual** graba como audio la suma de todas las capas; una pista **MIDI** tiene un solo instrumento propio.
### Biblioteca descargable
@ayuda Biblioteca descargable

## Pistas MIDI y piano roll
@ayuda Estudio > Pistas MIDI y piano roll
### Varios teclados, equipos de fuera y salidas separadas
@ayuda Estudio > Varios teclados, equipos de fuera y salidas separadas
!> Cada mensaje MIDI guarda la hora a la que llega y cae en su muestra, un bloque de audio después. Las tomas grabadas descuentan ese retraso. Las notas para equipos de fuera y el reloj MIDI (24 por negra, con arranque, parada, continuación y posición) salen cuando se oye la canción, con un error de alrededor de un milisegundo. Las salidas de más salen del plugin antes de los pedales y el volumen de la pista, y esperan lo que retrasen esos pedales.
### Tocar a la vez que otros programas (Ableton Link)
@ayuda Estudio > Tocar a la vez que otros programas (Ableton Link)
!> Mientras suena, la canción va al paso de la tarjeta de sonido y el audio no se estira nunca: lo que se corrige es la sesión, en menos de un 0,02 %.
### Arpegiador, acordes y escala
@captura tec-arpegio | Efectos MIDI de una pista: acordes de la escala y arpegio a semicorcheas
@ayuda Estudio > Arpegiador, acordes y escala
!> El orden es escala, acordes y arpegiador. El dibujo «Al azar» depende del sitio de la canción: al exportar suena lo mismo que al escuchar.
### Sintetizador con mandos
@captura tec-sinte | Los mandos del sintetizador, con el sonido «Bajo Reese»
@ayuda Estudio > Sintetizador con mandos
!> Osciladores sin aliasing (PolyBLEP) y filtro de estado variable de 12 o 24 dB por octava. Hasta 16 voces de 7 osciladores al unísono. Cada nota arranca con la misma fase: el grave pega igual en todos los golpes.
### El piano roll
@captura tec-piano | Piano roll: teclado, notas con su inflexión y, abajo, la curva de modulación
@ayuda Estudio > El piano roll
!> Una toma MIDI guarda notas: altura, fuerza, principio y duración. El pedal de sostenido se convierte en duración. La rueda de tono se guarda como inflexión de cada nota y la modulación, la expresión y los demás controles, como curvas: se ven y se cambian en el carril de abajo (*Debajo*).
!> Los archivos se exportan en formato 0, a 960 partes por negra, con los cambios de tempo y de compás del proyecto.

## Caja de ritmos
@ayuda Caja de ritmos
!> El kit interno se sintetiza, sin muestras. Los demás kits reciben notas General MIDI por el canal 10 (36 bombo, 38 caja, 42 charles cerrado); la nota se cambia en el menú de cada carril. Una pista de caja de ritmos se graba alineada con el transporte, sin latencia. Como todo el kit sale por un par estéreo, para procesar cada pieza por separado exporta el ritmo a MIDI y usa una pista por pieza.

# Edición
## Tomas
@ayuda Estudio > Tomas
### Recortar, dividir y fundidos
@ayuda Estudio > Editar tomas
!> **Edición no destructiva.** Recortes, fundidos y volumen no tocan el archivo. El volumen de toma admite de -24 a +12 dB (el menú ofrece de +6 a -12, y **Normalizar** puede usar todo el margen). Los fundidos son de potencia constante. **Dar la vuelta** y **Afinar a mano** crean un WAV nuevo y dejan el original en su sitio.
### Audio elástico
@captura tec-elastico | Audio elástico: los golpes detectados y cada tramo coloreado según se estira o se encoge
@ayuda Estudio > Audio elástico: cuantizar lo tocado
!> Los golpes se buscan por la subida de energía en cuatro bandas y se afinan hasta donde la onda empieza a crecer. Entre dos marcas el audio se estira como mucho cuatro veces. Con **Conservar los ataques**, los primeros 45 ms de cada golpe y los 40 ms de antes son los originales.
### Elegir la mejor toma
@ayuda Estudio > Elegir la mejor toma (comping)
### Carriles de tomas
@ayuda Estudio > Carriles de tomas
### Varias tomas a la vez
@ayuda Estudio > Varias tomas a la vez
### Ripple
@ayuda Estudio > Ripple: cerrar y abrir hueco
### Pedales de una toma
@ayuda Estudio > Pedales de una toma
!> Orden de la señal en una pista de audio: toma (volumen y fundidos) → pedales de la toma → pedales de la pista → volumen y panorama → salida. El retardo de los pedales de la toma se compensa leyendo la toma por adelantado.
### Copiar, cortar y pegar
@ayuda Estudio > Copiar, cortar y pegar
| Fundido automático | Duración |
|---|---|
| Una toma tapa a otra (grabar encima) | 10 ms, cruzado |
| Cortes del comping | 5 ms |
| Bordes de un tramo copiado o cortado | 2 ms |
| Arrancar, parar, saltar y vuelta del bucle | 5 ms |

### Deshacer
@ayuda Estudio > Deshacer

## Navegación, marcadores y tempo
### Bucle
@ayuda Estudio > Bucle
### Marcadores
@ayuda Estudio > Marcadores
### Cambios de tempo y de compás
@ayuda Estudio > Cambios de tempo y de compás
!> Tempo de 30 a 300 BPM y compases de 2 a 12 tiempos. La duración que se cuenta es siempre la negra. Hasta 500 marcadores por proyecto. Los cambios de tempo viajan en el MIDI exportado, pero no en los WAV: al entregar pistas separadas, indica el tempo por escrito.

## Afinar a mano
@ayuda Voz: afinación y efectos > Afinar a mano
!> El análisis detecta el tono cada 5 ms y separa una nota cuando el cambio pasa de 0,75 semitonos durante 30 ms. El cambio de tono se hace por periodos de la propia onda (PSOLA), así que conserva los formantes y la duración. Los tramos sin cambios se copian tal cual.

## Editor de audio
@ayuda Editor de audio
!> **Quitar ruido** es una resta espectral con ganancia de Wiener (ventana de 2048 muestras, solape del 75 %). Necesita un perfil de ruido constante.
!> **Espectro** trabaja con ventanas de 512, 2048 u 8192 muestras y solape del 75 %. Solo se suma al audio la diferencia: lo que queda fuera de lo elegido es idéntico, muestra a muestra.
!> **Quitar la reverberación** combina una predicción lineal por frecuencias (WPE) con una resta de la cola según lo que tarda en apagarse la sala.
!> **Quitar la continua** resta la media y aplica un paso alto de 5 Hz en las dos direcciones, sin desfase. **Normalizar a sonoridad** solo aplica ganancia y el limitador de pico real.
!! El editor trabaja con archivos de hasta 20 minutos. Guardar encima de un MP3 lo vuelve a comprimir: trabaja en WAV y convierte al final.

@captura editor-espectro | Vista de espectro: dos rectángulos sobre un pitido y su armónico, listos para rellenar

# Mezcla
## Escucha y control
@ayuda Estudio > Escuchar en mono, bajar la escucha y ver la fase
### Leer la correlación
| Lectura | Significado | Qué hacer |
|---|---|---|
| Cerca de +1 | Casi mono | Nada, salvo que quieras más anchura |
| Entre 0 y +0,7 | Estéreo normal | Comprobar con MONO |
| Cerca de 0 | Muy abierto, poco en común | Escuchar en mono qué se pierde |
| Por debajo de 0 | Cancelación al sumar | Revisar la fase de los micrófonos, el Doblador y la anchura |

### Medidores del máster
| Medidor | Cómo mide |
|---|---|
| Espectro | FFT de 8192 muestras con ventana de Hann. Muestra la media de energía de los dos canales, uno solo, el centro o los lados. La inclinación (0, 3 o 4,5 dB por octava) gira la curva alrededor de 1 kHz |
| Vectorscopio | Los dos canales girados 45°: arriba y abajo, lo común; a los lados, lo que difiere |
| Sonoridad | ITU-R BS.1770: momentánea, a corto plazo, integrada y pico real |

## Buses y envíos
@ayuda Estudio > Buses y envíos: grupos y una reverb para todas
!> Un envío nuevo empieza en -6 dB y llega a +3,5 dB. El envío normal lleva el volumen y el panorama de la pista; el PRE, ninguno de los dos. Silenciar la pista calla los dos tipos. El programa no deja cerrar un círculo entre buses ni entre sidechains.
!! **Señal directa en las reverbs y el Delay.** En un bus de envío enciende **Solo el efecto** en el pedal: sin él, la señal directa sale también por el bus, se suma a la de la pista y la sube de volumen. Con la **Mezcla** al 100 % la **Reverb** todavía deja pasar la señal directa a -6 dB, y el **Delay**, a 0 dB.
### Compresión en paralelo
1. Crea un bus y ponle un **Compresor** con ratio alto (8:1 o más), ataque corto y el umbral bajo.
2. Manda a él la batería con un envío. En **PRE** si quieres que la compresión no cambie al mover los volúmenes.
3. Sube el volumen del bus hasta que aporte cuerpo. Los retardos ya están igualados.

@captura tec-ruta | Botón BUS de una pista: por dónde sale, sus envíos, PRE y la automatización del envío

## Carpetas, grupos y VCA
@ayuda Estudio > Carpetas, grupos y VCA
!> El volumen de una pista se multiplica por el de las carpetas que la contienen, el del VCA que sigue y los que manden en ellos. Si llega al mismo mando por dos caminos, cuenta una sola vez. Los envíos PRE no cambian con una carpeta ni con un VCA, salvo al silenciarlos. El volumen de una carpeta y el de un VCA se pueden automatizar.

## Automatización
@ayuda Estudio > Automatización: que los mandos se muevan solos
!> La curva se aplica cada 256 muestras (5,3 ms a 48 kHz) y el volumen se interpola dentro de cada trozo. Los mandos en Hz y en ms se dibujan en escala logarítmica: un barrido de filtro suena uniforme. Los interruptores y las listas saltan. Con una curva encendida y **Escribir** apagado, manda la curva.
!! Mientras se graban tomas no se escribe automatización.

## Congelar
@ayuda Estudio > Congelar una pista
## Masterizar la mezcla o una pista
@ayuda Estudio > Masterizar desde el Estudio
!> Congelar ahorra procesador, no memoria. Los buses no se congelan.

## Pedalera
@ayuda Pedalera y efectos > Manejo
!> Al encender o apagar un pedal con la canción sonando, el cambio lleva un fundido de 10 ms. Si un plugin VST3 no se encuentra, su sitio queda como «No disponible», deja pasar el sonido y conserva sus ajustes. Si un plugin devuelve valores no válidos, ese trozo se cambia por silencio.
### Orden de trabajo recomendado
1. **Utilidad de canal**: ganancia, fase y alineación.
2. **Puerta de ruido**, si hace falta.
3. **EQ paramétrico** para limpiar.
4. **Compresor**.
5. **Saturación** y **EQ** de color.
6. **Recortador** en percusión.
7. Modulación, **Delay** y **Reverb** (o en un bus).
8. **Sidechain**, siempre al final: los pedales con retardo que vayan detrás lo hacen llegar tarde.

## Sidechain
@ayuda Pedalera y efectos > Sidechain: que una pista deje sitio a otra
@pedal sidechain
!> Detector de pico con caída de 10 ms, codo suave de 6 dB y filtros de clave de 12 dB por octava. La clave se toma después de los pedales y antes del volumen y del silencio de la pista que manda. Los plugins VST3 con entrada de sidechain reciben la misma clave, por su primera entrada auxiliar.
### Puntos de partida
| Uso | Ratio | Ataque | Retención | Suelta | Máx. reducción |
|---|---|---|---|---|---|
| Bajo que deja sitio al bombo | 4:1 | 1-3 ms | 20 ms | 80-120 ms | 6 dB |
| Bombeo de música electrónica | 10:1 | 1 ms | 20 ms | Hasta el siguiente bombo | 18-24 dB |
| Música bajo la voz | 3:1 | 20 ms | 200 ms | 400-600 ms | 8-10 dB |

A 120 BPM hay 500 ms entre bombos de negra. Resta a ese tiempo el ataque y la retención para saber cuánta suelta cabe.

# Referencia de efectos
@cubre Pedalera y efectos > Los efectos incluidos
## Dinámica
@pedal compressor
!> Detector de pico enlazado en estéreo (manda el lado más fuerte), codo de 0 a 24 dB (0, duro), sin anticipación. **Escuchar desde** es un paso alto solo en la detección. No añade retardo.
- **Voz**: 3:1, ataque 5-10 ms, suelta 100-150 ms, 3 a 6 dB de reducción.
- **Bajo**: 4:1, ataque 15-30 ms para conservar la pulsación, suelta 150 ms.
- **Bus de mezcla**: 2:1, ataque 30 ms, suelta 150-300 ms, 1 a 2 dB de reducción.
@pedal multiband
!> Cruces Linkwitz-Riley de 4.º orden con la fase igualada: sin comprimir, las tres bandas suman plano. Detector de pico enlazado en estéreo por banda y codo de 6 dB. No añade retardo.
@pedal limiter
!> Limitador de pico de muestra, enlazado en estéreo, con 1,5 ms de anticipación. Ninguna muestra supera el techo, pero **no mide el pico real** entre muestras. Para una entrega con límite en dBTP usa **Masterizar** o la exportación ajustada a LUFS, que sí lo comprueban.
@pedal clipper
!> Recorte con sobremuestreo ×4. Lo que queda por debajo del codo sale exacto, y ninguna muestra pasa del techo. Retardo de 64 muestras.
@pedal gate
!> Apertura fija de 1 ms. Cierra del todo: no tiene atenuación parcial, retención ni histéresis. Si parpadea con las colas, alarga el **Cierre** o baja el **Umbral**.
@pedal deesser
@ayuda Voz: afinación y efectos > De-esser
!> Divide la señal en la frecuencia elegida y baja solo la parte alta. El detector usa un paso alto de 4.º orden, relación 4:1, ataque de 0,8 ms y suelta de 60 ms. Sin actuar, reconstruye la señal exacta.
## Ecualización y filtros
@pedal peq
!> Fase mínima y sin retardo. La respuesta sigue a la analógica también cerca de la mitad de la frecuencia de muestreo. Los cortes son Butterworth de 12, 24 o 48 dB por octava. Los mandos se suavizan unos 20 ms, y el cambio de pendiente lleva un fundido de 10 ms. La ventana **Curva** muestra el espectro de lo que sale del pedal.
@captura tec-eq | Ventana «Curva» del EQ paramétrico, con sus ocho bandas. Al reproducir se ve detrás el espectro de salida
@pedal eq
!> Estante de graves en 110 Hz, campana de medios con Q de 0,9 y estante de agudos en 7 kHz.
@pedal dyneq
!> Dos campanas de fase mínima. Cada una escucha solo su zona (paso banda en su frecuencia) y llega a todo su cambio 12 dB por encima del umbral. Los coeficientes se calculan cada 16 muestras. No añade retardo.
@pedal mseq
!> Centro = (I + D) / 2; lados = (I − D) / 2. **Lados: desde** es un paso alto de 24 dB por octava. Fase mínima y sin retardo; en una pista mono, los lados no existen y sus mandos no hacen nada.
@pedal treble
!> Corte de orden 1 a 8 (6 a 48 dB por octava) con realce opcional y estante de brillo. **Oír lo quitado** reproduce la diferencia exacta entre entrada y salida.
@pedal wah
!> Barrido de 350 Hz a 2,4 kHz. En automático sigue el nivel de entrada, con ataque de 4 ms y caída de 120 ms.
## Saturación
@pedal saturation
!> Sobremuestreo ×4 solo de lo que añade la curva. Con la **Cantidad** a 0 sale exactamente lo que entra, y lo que queda por debajo de **Respetar hasta** no se satura. Cinta y Transistor dan armónicos impares; Válvula, también pares.
@pedal overdrive
!> Paso alto de 400 Hz antes de saturar y recorte suave asimétrico. **Tono** es un paso bajo de 700 Hz a 8,4 kHz.
@pedal distortion
!> Paso alto de 200 Hz y recorte simétrico más duro. Mismo control de tono que el Overdrive.
@pedal fuzz
!> Entre 20 y 60 dB de ganancia, paso alto de 90 Hz y recorte asimétrico casi cuadrado.
@pedal amp
!> Dos etapas de previo, control de tono (±12 dB en 120 Hz, 650 Hz y 3,2 kHz) y etapa de potencia. **Pantalla** es un filtro: paso alto de 90 Hz, +4 dB en 1,8 kHz y caída por encima de unos 5 kHz. Para usar una respuesta al impulso (IR), apágala y pon detrás el pedal **Pantalla (IR)**.
@pedal cabinet
!> Convolución sin retardo añadido, así que se puede mezclar en paralelo con la señal directa. Las cinco pantallas incluidas son calculadas, no grabadas de altavoces reales. La pantalla elegida no se automatiza; los demás mandos, sí.
## Modulación
@pedal chorus
!> Retardo de 12 a 18 ms con los dos lados desfasados un cuarto de ciclo.
@pedal flanger
!> Retardo de 0,5 a 7 ms. La realimentación negativa cambia el color del barrido.
@pedal phaser
!> Seis etapas paso todo entre 200 Hz y 1,6 kHz.
@pedal tremolo
!> **Forma** va de senoidal a casi cuadrada. Mueve los dos lados a la vez.
## Tiempo y espacio
@pedal delay
!> El tiempo se pone en milisegundos o, con **Al tempo**, en una figura que sigue los cambios de tempo de la canción. **Tono** es un paso bajo de 1 a 12 kHz dentro de la realimentación: cada repetición es más oscura. En ping-pong la entrada se suma a mono. La señal directa sale a 0 dB, salvo con **Solo el efecto**.
### Tiempos de delay por tempo
Milisegundos = 60.000 / BPM para la negra.

| BPM | Negra | Corchea con puntillo | Corchea | Semicorchea |
|---|---|---|---|---|
| 70 | 857 | 643 | 429 | 214 |
| 80 | 750 | 563 | 375 | 188 |
| 90 | 667 | 500 | 333 | 167 |
| 100 | 600 | 450 | 300 | 150 |
| 110 | 545 | 409 | 273 | 136 |
| 120 | 500 | 375 | 250 | 125 |
| 128 | 469 | 352 | 234 | 117 |
| 140 | 429 | 321 | 214 | 107 |

@pedal reverb
!> Reverb algorítmica de tipo Schroeder-Moorer: 8 filtros peine y 4 paso todo por canal. **Retardo previo** de 0 a 250 ms. Con **Duración** distinta de 0, la cola tarda esos segundos en caer 60 dB y **Sala** deja de decidirla. La señal directa pasa de 0 dB a -6 dB al llevar la **Mezcla** de 0 a 100 %.
@pedal convolution
!> No retrasa el sonido: las primeras 128 muestras se calculan una a una y el resto, por trozos con el gasto repartido. Los espacios incluidos son calculados, no medidos en salas reales. Admite respuestas propias de hasta 12 segundos; al exportar se espera a que la respuesta esté lista.
## Canal e imagen
@pedal utility
!> El **Retardo** es del sonido y no se compensa, para que sirva para alinear. **Mono hasta** quita graves solo de la señal lateral. Con todo en su valor inicial no toca la señal.
### Alinear dos micrófonos
1. Deja como referencia el micrófono **más lejano**. El cercano llega antes y es el que hay que retrasar.
2. Mide la diferencia de distancia: 1 ms son unos 34 cm. También puedes medirla en la onda, ampliando un golpe.
3. Pon **Utilidad de canal** la primera en la pista del micrófono cercano y escribe el **Retardo** con el botón derecho.
4. Pulsa **MONO** e invierte la fase de esa pista. Quédate con la posición que tenga más graves.

| Diferencia de distancia | Retardo |
|---|---|
| 10 cm | 0,29 ms |
| 25 cm | 0,73 ms |
| 50 cm | 1,46 ms |
| 1 m | 2,92 ms |
| 2 m | 5,83 ms |

## Voz
@pedal autotune
@ayuda Voz: afinación y efectos > Afinador automático (modo avanzado)
!> Detecta el tono con el algoritmo YIN y lo cambia por periodos (PSOLA).
!! **Afinador** y **Armonizador** suman la entrada a mono. No los pongas en una pista estéreo cuya imagen quieras conservar.
@pedal harmonizer
@ayuda Voz: afinación y efectos > Armonizador
@pedal doubler
@ayuda Voz: afinación y efectos > Doblador
!> Dos copias retrasadas (la segunda, 1,37 veces más que la primera) y repartidas a los lados. Al sumar a mono, la diferencia entre las copias se cancela: comprueba con **MONO**.
### El asistente «Voz fácil»
@ayuda Voz: afinación y efectos > Modo fácil: el asistente «Voz fácil»
### Cantar con letra
@ayuda Voz: afinación y efectos > Cantar con letra: una voz de IA
### Música con IA
@ayuda Voz: afinación y efectos > Música con IA: desde cero, con tus pistas o con un archivo
!> El audio de las pistas se calcula sin el máster y se pasa al motor audio.cpp, un programa aparte. Cada toma se compara con el original por sus ataques: si llega tarde o pronto entre 5 y 250 ms se corrige.
### Orden de la cadena y consejos
@ayuda Voz: afinación y efectos > Consejos
## Efectos especiales
@pedal ringmod
!> **Movimiento** sube y baja la frecuencia hasta una octava, con un ciclo de unos 3 segundos.
@pedal lofi
!> Reduce el muestreo sin filtro previo: el aliasing forma parte del sonido.
## Presets de fábrica
@presets

# Máster y entrega
## Medición de sonoridad
| Medida | Qué es | Dónde se ve |
|---|---|---|
| LUFS a corto plazo | Media de los últimos 3 segundos | Transporte del estudio |
| LUFS integrada | Media de todo, con puertas de -70 LUFS y -10 LU | Estudio, Analizar, Masterizar |
| LRA | Rango entre partes suaves y fuertes (EBU Tech 3342) | Analizar, Masterizar |
| Pico real (dBTP) | Pico entre muestras | Analizar, Masterizar, aviso al exportar |
| PLR | Pico real menos sonoridad integrada | Masterizar |

!> El pico real se mide con sobremuestreo ×8 y un filtro de 128 coeficientes, más fino que el ×4 que pide la BS.1770-4. La integrada del estudio empieza de cero cada vez que das a reproducir: para una medida válida, reproduce la canción entera.

## Máster del estudio y exportación
@ayuda Estudio > Máster y volumen final
### Exportar
@ayuda Estudio > Exportar
!> La exportación empieza en el 0 del proyecto, alineada a la muestra, y sigue hasta que la mezcla queda por debajo de -90 dBFS durante medio segundo, con un máximo de 20 segundos de cola. El tramado de 16 bits es triangular (TPDF). Al ajustar a LUFS se mide, se aplica la ganancia y se limita con pico real a -1 dBTP.
### Qué entregar
| Destino | Formato | Volumen del archivo |
|---|---|---|
| Estudio de masterización | WAV de 32 o 24 bits, a la frecuencia del proyecto, sin limitador en el máster | Tal cual |
| Otro técnico de mezcla | Pistas por separado, sin el máster, con el tempo por escrito | |
| Plataformas de música | WAV de 24 bits | -14 LUFS |
| Pódcast | MP3 de 320 kbps o WAV | -16 LUFS |
| Televisión y radio europeas | WAV de 24 bits a 48 kHz | -23 LUFS |
| CD | WAV de 16 bits a 44,1 kHz, con tramado | El del máster |

!! Comprueba siempre las especificaciones de quien recibe el archivo: mandan sobre esta tabla.
### Comprobar unas pistas separadas
1. Expórtalas **sin el máster** y ponlas en un proyecto nuevo, todas en el 0 y con el volumen a 0 dB.
2. Exporta la mezcla original sin pedales en el máster y con el volumen general a 0 dB.
3. Importa esa mezcla en otra pista e invierte sus dos lados con **Utilidad de canal**.
4. Al reproducir todo junto debe quedar silencio o un resto muy bajo. Si se oye algo, falta una pista o hay un volumen distinto.

## Masterizar
@ayuda Masterizar
@captura tec-master-avanzado | Modo avanzado: cada etapa con sus valores
@captura mastering | Masterizar: ajustes, medidas de antes y después y comparación A/B
### Estilos y su punto de partida
| Estilo | Volumen final | Paso alto | Graves mono | Anchura |
|---|---|---|---|---|
| Transparente | -14 LUFS | 25 Hz | No | 100 % |
| Pop / rock | -11 LUFS | 30 Hz | 120 Hz | 110 % |
| Electrónica / club | -9 LUFS | 28 Hz | 150 Hz | 115 % |
| Hip hop | -10 LUFS | 28 Hz | 140 Hz | 105 % |
| Acústico / jazz | -14 LUFS | 25 Hz | No | 105 % |
| Clásica / orquesta | -18 LUFS | 20 Hz | No | 100 % |
| Voz / pódcast | -16 LUFS | 80 Hz | No | 100 % |

Todos parten de un techo de -1 dBTP.
!> **Cadena.** Paso alto Butterworth; igualación a la referencia por tercios de octava con un filtro de fase lineal de 4097 coeficientes; ecualización; multibanda con cruces Linkwitz-Riley de 4.º orden (150 Hz y 3 kHz en el modo sencillo); compresor de bus; saturación con sobremuestreo ×4; medio/lados; **Recorte** opcional con sobremuestreo ×4; y limitador de pico real con 1,5 ms de anticipación. La ganancia se ajusta en varias pasadas hasta llegar a la sonoridad pedida.
!> **Umbrales automáticos.** El del multibanda sale del percentil 95 del nivel de cada banda, y el del compresor de bus, del percentil 90. Por eso el mismo estilo se adapta a cada canción.
### Rangos del modo avanzado
| Bloque | Mandos |
|---|---|
| Paso alto | 0 a 300 Hz; 12 o 24 dB por octava |
| Ecualizador (4 bandas) | 20 Hz a 20 kHz; ±12 dB; Q de 0,1 a 10 |
| Cruces | Grave de 40 a 1000 Hz; agudo de 500 Hz a 16 kHz |
| Compresores | Umbral -60 a 0 dB o automático; ratio 1 a 20; ataque 0,1 a 300 ms; liberación 5 a 3000 ms; rodilla 0 a 24 dB; ganancia ±12 dB |
| Anchura por banda | 0 a 200 % |
| Filtro en la detección del bus | 0 a 500 Hz |
| Saturación | Empuje 0 a 18 dB; mezcla 0 a 100 % |
| Graves en mono | 0 a 300 Hz |
| Limitador | Anticipación 0,5 a 10 ms; liberación 0 (automática) a 2000 ms; -30 a -5 LUFS; techo de -6 a 0 dBTP |

### Señales de que te has pasado
- El limitador trabaja más de 3 o 4 dB de media: baja el volumen final.
- El PLR cae por debajo de unos 8 dB: los golpes han perdido su pegada.
- Con **Igualar volumen al comparar** encendido, prefieres el original.

## Conversor y etiquetas
@ayuda Conversor
### Etiquetas
@ayuda Etiquetas

# Análisis y preparación
## Analizar
@ayuda Analizar
!> Los porcentajes de acierto se han medido con audio sintético, no con grabaciones reales. Usa el resultado como punto de partida y comprueba de oído. Solo se distinguen compases de 4/4 y 3/4.
## Separar pistas
@ayuda Separar pistas
!> El modelo trabaja a 44,1 kHz y en estéreo, por trozos con un solape de una cuarta parte. Una separación deja restos de los demás instrumentos: funciona mejor para bajar o subir un elemento en la mezcla que para usarlo solo.
### Rebajar un elemento de una mezcla cerrada
1. Separa la canción y pulsa el envío al estudio: queda una pista por elemento.
2. Mueve los volúmenes unos pocos dB. Cambios de hasta 3 o 4 dB suelen disimular los restos.
3. Comprueba en mono y exporta a la frecuencia original.
## Descargas
@ayuda Descargas
## Práctica
@ayuda Práctica
## Afinador
@ayuda Afinador
## Metrónomo
@ayuda Metrónomo

# Composición y partituras
## Composición
@ayuda Composición
## Partituras y transcripción
@ayuda Partituras

# Directo: mesa de DJ
## Mesa de DJ
@captura dj | Mesa de DJ: ondas en paralelo, platos, mezclador y biblioteca
@captura dj4 | Cuatro platos, con los efectos y las muestras a la vista
@ayuda Mesa de DJ
### Datos técnicos de la mesa
!> **Recorrido por canal**: ganancia → ecualizador → color → medidor → CUE → fader y crossfader → efecto del pad → unidades de efectos. Después, las muestras, el máster, la salida de cabina, el micrófono y el limitador a -0,3 dB.
!> **SYNC**: tempo del maestro, también al doble o a la mitad. Corrige la fase si se aparta más de 6 ms, con hasta un ±3 % de velocidad, y para a 1,5 ms.
!> **Rejilla**: recta por la mayoría de los pulsos detectados, con la fase en los graves. Tempo entre 70 y 190 BPM.
!> **Ecualizador**: aislador de tres bandas con cruces Linkwitz-Riley de 4.º orden en 250 Hz y 2,5 kHz. Con los mandos en el centro es plano (±0,05 dB medidos). A la izquierda del todo corta por completo.
!> **Filtro** (mando de color): paso bajo hasta 60 Hz hacia la izquierda, paso alto hasta 10 kHz hacia la derecha, de 4.º orden.
!> **Grabación**: WAV de 24 bits del máster, después del limitador. Si el programa se cierra a mitad de sesión, el archivo se repara al volver a abrir la mesa.
### Comprobación antes de una sesión
1. Activa las salidas 3-4 (y la 5-6 si usas cabina) en **Ajustes** y comprueba el CUE en los auriculares.
2. Pulsa **Analizar todo** con antelación, revisa la rejilla de los temas que vayas a mezclar con **SYNC** y separa las pistas de los que las necesiten.
3. Prueba el controlador entero: cada marca envía los mensajes a su manera.
4. Graba dos minutos y escucha el archivo.

# Trabajar con una IA
## Servidor MCP y línea de órdenes
@ayuda Usar con una IA
!> Al humanizar, ninguna nota sale de su compás. Las exportaciones en segundo plano se hacen de una en una, y los plugins VST3 no suenan en ellas.

# Procedimientos
## Batería con varios micrófonos
1. Crea una pista por micrófono (bombo, caja, aéreos en estéreo, sala) y un bus **Batería**. En **BUS → Sale por**, manda todas al bus.
2. Graba y, antes de mezclar, alinea los micrófonos cercanos con los aéreos usando **Utilidad de canal**.
3. En los aéreos, **EQ paramétrico** con paso altos entre 80 y 150 Hz si el bombo ya tiene su micrófono.
4. En bombo y caja, **Puerta de ruido** suave y **Compresor** con ataque de 10 a 20 ms.
5. En el bus, el preset **Batería con pegada** (EQ, saturación y recortador). Vigila que el recortador no pase de 3 dB.
6. Comprueba con **MONO** y mira la correlación.
## Voz principal
1. Graba en seco. Haz varias pasadas en modo **Por tomas** y elige lo mejor de cada una.
2. Corrige solo las notas que lo pidan con **Afinar a mano**.
3. Cadena: puerta, EQ con paso altos en 80-100 Hz, de-esser, compresor.
4. Reverb y delay en buses, con envíos. Automatiza el envío de delay para que solo se oiga en los finales de frase.
5. Automatiza el volumen de la voz frase a frase en vez de comprimir más.
## Bajo y bombo
1. En el bajo, el preset **Bajo con cuerpo**: satura por encima de la zona grave y la deja intacta.
2. Añade **Sidechain** al final de la cadena, siguiendo al bombo.
3. Decide quién manda por debajo de 60 Hz y corta al otro con el paso altos del **EQ paramétrico**.
4. Graves en mono con **Mono hasta** entre 100 y 150 Hz.
## Pódcast o locución
1. Una pista por micrófono. Preset **Locución / podcast** en cada una.
2. Música en otra pista, con el preset **Música bajo la voz**. Si hay varias voces, mándalas a un bus y sigue al bus.
3. Quita el ruido de fondo constante antes, en el **Editor de audio**.
4. Máster con el preset **Máster podcast** y exporta a -16 LUFS.
## Preparar una mezcla para masterizar
1. Quita el limitador del máster. Deja la compresión de bus solo si forma parte del sonido.
2. Comprueba que los picos quedan por debajo de 0 dBFS; con -3 a -6 dB vas sobrado.
3. Exporta en WAV de 24 o 32 bits, **Tal cual**, a la frecuencia del proyecto.
4. Ábrela en **Masterizar**, elige estilo y volumen, y compara siempre con el volumen igualado.

# Referencia
## Atajos de teclado
@ayuda Atajos de teclado
@cubre Estudio > Teclas
## Problemas frecuentes
@ayuda Problemas frecuentes
### Problemas de mezcla
| Síntoma | Causa probable | Solución |
|---|---|---|
| La pista sube al añadir un envío de reverb o delay | La señal directa del pedal se suma | Enciende **Solo el efecto** en el pedal del bus |
| Un pedal suena más fuerte solo por añadirlo | Ganancia inicial (el Compresor, +6 dB) | Iguala el volumen antes de juzgar |
| Un mando no se deja mover | Lo mueve una curva | Apaga la curva o enciende **Escribir** |
| La mezcla pasa del techo | Volumen general por encima de 0 dB | Déjalo en 0 dB |
| Una pista estéreo queda en mono | Lleva Afinador o Armonizador | Quítalos o úsalos en una copia mono |
| El sidechain llega tarde | Hay pedales con retardo detrás | Ponlo al final |
| La voz se escucha con retraso al grabar | Afinador en la pista | Quítalo durante la toma |
| Las tomas quedan desplazadas | Latencia sin medir | Mide la latencia con un cable |

## Límites conocidos
@limites
## Dónde se guarda todo
@ayuda Dónde se guarda todo
## Actualizaciones
@ayuda Actualizaciones
!! No actualices el programa a mitad de un proyecto con fecha de entrega. Desmarca la instalación automática en **Acerca de** y hazlo entre trabajos.
## Curso y ayuda
@ayuda Aprender
### Ayuda con Alt y F1
@ayuda Ayuda con Alt y F1
## Licencias
@ayuda Licencias
## Glosario
| Término | Significado |
|---|---|
| Aliasing | Tonos falsos que aparecen al generar o convertir frecuencias por encima de la mitad de la de muestreo |
| Clave | La señal que escucha un sidechain para decidir cuánto baja |
| Comping | Montar una toma con los mejores trozos de varias |
| dBFS | Decibelios respecto al máximo digital |
| dBTP | Pico real: el máximo de la onda entre muestras |
| Enlace estéreo | Los dos lados bajan lo mismo para no mover la imagen |
| LU | Unidad de sonoridad; 1 LU equivale a 1 dB de ganancia |
| LUFS | Sonoridad respecto al máximo digital |
| PDC | Compensación automática del retardo de los pedales |
| PLR | Diferencia entre el pico real y la sonoridad integrada |
| Punch | Grabar solo dentro de un tramo marcado |
| Stem | Pista o grupo exportado por separado |
| TPDF | Tramado triangular: ruido muy bajo que evita la distorsión al reducir bits |
