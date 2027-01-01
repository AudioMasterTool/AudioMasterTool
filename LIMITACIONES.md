# Limitaciones y errores conocidos

[English](KNOWN-ISSUES.md) · **Español**

Lo que AudioMasterTool todavía no hace, lo que hace con límites y los fallos que se conocen. Se actualiza en cada
versión. Si encuentras algo que no está aquí, abre una *issue* en GitHub con los pasos para repetirlo.

Última revisión: 31-12-2026 (v0.52.0).

## Sin probar en un equipo real

El programa se desarrolla y se prueba de forma automática en Linux (más de 200 pruebas) y se compila en Windows con
GitHub Actions, pero estas partes **no se han probado todavía con el hardware o el contenido de verdad**:

- Interfaces de audio ASIO reales, y la mesa de DJ con auriculares por las salidas 3-4, cabina por las 5-6 y micrófono.
- Controladores MIDI físicos (DJ y teclados), incluidos los mapeos importados de Mixxx y las luces de los botones.
- Plugins VST3 de terceros (instrumentos y efectos), incluidos el tempo, el sidechain y las salidas separadas: se han probado con plugins propios de prueba.
- La salida MIDI y el reloj con sintetizadores o cajas de ritmos de verdad (se han probado con salidas simuladas), y Ableton Link con Ableton Live u otros
  programas (se ha probado entre dos copias del mismo código en un ordenador).
- El separador de pistas con los modelos reales (los tres que se pueden elegir) y la aceleración por tarjeta gráfica
  (DirectML). El modelo afinado abre cuatro modelos a la vez y gasta más memoria; no se ha medido cuánta.
- La medida automática de la latencia del estudio con interfaces reales (se ha probado con señales simuladas).
- La actualización automática completa con una versión publicada.

## Reconocimiento automático

Todo se ha medido con audio sintético (canciones generadas con acordes, tempo y notas conocidos), no con un conjunto
de grabaciones reales anotadas. En música real los porcentajes serán más bajos.

- **Tempo de baladas lentas.** Canciones de unos 60-85 BPM con corcheas suelen salir al doble (por ejemplo 144 en vez
  de 72). Es una ambigüedad real; corrígelo con los botones ÷2 / ×2 de Analizar, la Mesa de DJ o el panel de
  transcripción.
- **Mayor o su relativa menor.** Una progresión como Lam–Fa–Do–Sol puede salir en Do mayor aunque la canción «se
  sienta» en La menor (o al revés). Las canciones modales (mixolidio, dórico) se dan como su mayor o menor más cercana.
- **Guitarras muy saturadas.** La distorsión añade terceras que nadie toca: con quintas distorsionadas los acordes
  aciertan en torno al 75 % y pueden aparecer séptimas o mayores donde hay menores.
- **Tipos de acorde.** Se reconocen mayor, menor, 7, maj7, m7, disminuido y sus4, con inversiones de 3.ª, 5.ª y 7.ª.
  No se reconocen novenas, sus2, aumentados, semidisminuidos ni acordes con tensiones; salen como el más parecido.
- **Arpegios lentos con séptimas.** Si el tempo sale al doble y el acompañamiento es un arpegio, cada pulso no contiene
  el acorde entero y la séptima se pierde con frecuencia (la fundamental y el modo sí aciertan).
- **Compás.** Solo se distingue entre 4/4 y 3/4. 6/8, 5/4, 7/8 y cambios de compás no se detectan.
- **Tempo variable en Analizar y la Mesa de DJ.** La rejilla sigue un tempo que varía un poco (±5 %), pero no cambios
  bruscos ni rubato marcado.

## Transcripción a partitura

- **Basic Pitch funciona mejor con un instrumento.** Con la mezcla entera mezcla instrumentos y añade notas; separa
  antes las pistas.
- **Batería.** Solo bombo, caja, charles (cerrado y abierto) y platos de choque. No distingue toms ni ride; si caja y
  charles suenan a la vez puede inventar golpes de charles. Con 808 muy desafinados acierta menos (≈79 %).
- **Tempo.** Las notas siguen los pulsos reales solo si usas el tempo detectado (o su doble o mitad). Con otro tempo
  escrito a mano se usa un tempo constante.
- **Compás.** Se busca un solo compás para toda la canción (de 2 a 7 pulsos): si cambia a la mitad o hay un compás
  suelto más corto, las barras se desplazan desde ahí. El 6/8, el 9/8 y el 12/8 salen como 2, 3 o 4 pulsos; elígelos a
  mano. Con el tempo muy libre (rubato) se equivoca más.
- **Dos voces por pentagrama.** Si suenan más de dos líneas a la vez, como un arpegio con el pedal pisado, las notas más
  largas se escriben más cortas de lo que suenan. La partitura no tiene pedal.
- **Manos del piano.** Se reparten por lo que abarca cada una: los cruces de manos salen cambiados.
- **Voz.** La melodía se deja como una sola línea; los glissandos y adornos rápidos se cuantizan y pueden perderse.
- **Limpieza de notas.** Quita las notas débiles una octava (o una octava y quinta) por encima de otra y une la misma
  nota partida. Si de verdad se tocan esas octavas muy suaves, o la misma nota repetida muy deprisa y sin acento,
  desactívala en el panel de transcripción.

## Separar pistas

- El modelo de **6 pistas** separa guitarra y piano, pero sus autores avisan de que el piano todavía no funciona bien
  (se cuela mucho de los demás instrumentos). La pista «otros» de ese modelo es lo que no es guitarra ni piano.
- El modelo **afinado** tarda unas cuatro veces más que el normal.

## Afinación de la voz

- Funciona con una sola voz o un instrumento que toque nota a nota, no con acordes ni con dos voces a la vez.
- Con mucho ruido de fondo, mucha reverb grabada o voz susurrada puede no encontrar la nota (deja ese tramo sin tocar).
- El autotune tiene una latencia de unos 38 ms (voz media a 48 kHz), compensada al reproducir pero no en la escucha en
  directo.

## Estudio

- En la **automatización**, cada tramo es una recta, una curva de una sola panza o un escalón (sin tiradores Bézier). Los mandos se
  actualizan cada 256 muestras (unos 5 ms). Mientras se graban tomas no se escribe automatización.
- Al **congelar** una pista, sus tomas y su instrumento siguen en memoria: ahorra procesador, no RAM. Los buses no se congelan.
- Con los pedales del máster, la suma de las **pistas por separado** no es exactamente la mezcla: un limitador o un compresor reaccionan
  distinto a cada parte. Sin el máster, sí lo es.
- Un proyecto con buses, automatización, pistas congeladas o cambios de tempo no se abre en versiones anteriores a la 0.30.0. Las
  versiones 0.30 a 0.32 abren los tramos curvos y en escalón como rectas, y no conocen los pedales Saturación y Recortador. Uno con el sintetizador con mandos, inflexiones,
  controladores o una batería de SoundFont elegida necesita la 0.35.0. Uno con instrumentos SFZ o SoundFont de la biblioteca, guardado con la 0.36.0,
  necesita la 0.36.0.
- **Canciones de otro ordenador**: solo se ofrecen para descargar los instrumentos del catálogo. Los encontrados con *Buscar en Internet* y los tuyos
  propios se nombran, pero hay que conseguirlos aparte. Un instrumento fuera de la biblioteca, del proyecto y de tu carpeta personal (otro disco)
  se guarda con su ruta completa. Los efectos VST3 que falten se avisan, pero no se ofrecen.
- Las tomas largas se **leen del disco**, pero algunas órdenes necesitan la toma entera en memoria mientras trabajan (unos 23 MB por minuto estéreo): dar la vuelta, estirar o transponer, afinar a mano y masterizar. Con tomas de una o dos horas hace falta mucha RAM.
- Las que se estiran al **cambiar el tempo** siguen enteras en memoria hasta volver a abrir el proyecto.
- Importar o abrir por primera vez una toma muy larga tarda: hay que recorrerla entera para dibujarla (y convertirla, si está a otra frecuencia). Las veces siguientes es inmediato.
- La lectura desde el disco se ha probado en Linux con un SSD. Con un disco duro mecánico, uno USB o uno de red puede no llegar a tiempo si hay muchas pistas.
- **Grabar por tomas** apila las pasadas en la misma pista; los *carriles de tomas* las enseñan por separado. En una pista MIDI, una nota que cruza la
  vuelta del bucle se corta ahí.
- Una **carpeta** manda en el volumen, el silencio y el solo de lo que lleva dentro, pero no suma su sonido: para poner un efecto a todas a la vez hay que
  meterlas en un bus. Los envíos PRE no siguen el volumen de carpetas y VCA.
- **Pedales de una toma**: solo en tomas de audio, sin automatización ni sidechain desde otra pista. La cola no pasa de 20 segundos. Afinar a mano, estirar o dar la vuelta trabajan con la toma original, sin ellos.
- **Ripple**: los cambios de tempo y de compás no se mueven con las tomas, salvo al borrar un tramo en todas las pistas.
- Con varias tomas elegidas se mueven, copian, borran, dividen y cambian de volumen todas; recortar, estirar y los fundidos son de una en una.
- Un proyecto que use carpetas, VCA, grupos, carriles o pedales de toma necesita la 0.45.0. Los demás se siguen abriendo en la 0.44.0.
- **Audio elástico**: mover mucho un golpe se nota en lo que suena sostenido (platos, acordes). En una mezcla entera, los golpes de un instrumento arrastran a los demás. Tomas de hasta 20 minutos.
- **Espectro** (Editor): lo que comparte frecuencias y momento con la música no se puede separar del todo. **Rellenar** imita el nivel de los lados, no inventa la nota que tapaba el ruido.
- **Estirar y transponer** sirve para las tomas de audio (las notas MIDI se transponen en el piano roll). Cada vez se calcula un archivo nuevo a partir de lo
  que suena en ese momento, así que repetirlo pierde algo de calidad. La duración va de la cuarta parte al cuádruple.
- **Capturar lo tocado** guarda las notas, su fuerza y el pedal de sostenido, no la rueda de tono ni otros controladores. Recuerda los últimos 32 768 mensajes desde que se abrió el
  programa o desde la última grabación.
- Los **presets de pista** y las **plantillas** no incluyen automatización.
- El **zip para compartir** no pasa de 4 GB y no lleva plugins VST3.
- **Masterizar una pista** la deja congelada con el resultado: para tocar sus tomas o sus pedales hay que descongelarla y masterizarla otra vez. Los buses no se pueden masterizar. El panel recuerda los últimos ajustes usados, no los de cada pista.
- Los **atajos de otros programas** cubren las órdenes que existen aquí, no todas las suyas, y salen de su documentación: no se han comparado con cada programa abierto. Los de Logic Pro se pasan de Mac a Windows. Los que hacen dos cosas según el contexto (por ejemplo, la barra espaciadora con el ratón encima de una ventana) hacen siempre la misma.
- **La disposición como en otro programa** es el sitio del explorador y del transporte. Los colores, los iconos y las ventanas son los de AudioMasterTool. No hay vista de sesión como la de Ableton Live ni lista de canales como la de FL Studio.
- **Elegir herramientas** las esconde y no las carga, pero siguen instaladas y ocupan lo mismo en el disco.
- Las teclas de la **mesa de DJ** no distinguen el plato activo: cada plato tiene las suyas.
- Una toma de una grabación cortada se recupera con lo grabado hasta un segundo antes del cierre.
- Los **cambios de tempo** son a principio de compás y de golpe (sin rampas). El audio se estira para seguirlos, siempre desde la toma original. Con un cambio de tempo dentro de una toma, esta se estira entera en la misma proporción y por dentro puede no casar con cada compás: divídela antes en el punto del cambio. Más allá de un 20 % se nota, sobre todo en batería y voz. La duración que se cuenta por compás es la negra.
- El **sidechain**: si detrás de él hay pedales que retrasan el sonido (el autotune, unos 38 ms), actúa tarde en esa misma medida: ponlo al final. En un plugin VST3
  solo se usa su primera entrada de sidechain y no hay medidor de reducción: mira el del propio plugin.
- **Salidas separadas de un instrumento**: hasta 64 salidas de más y 128 canales. Mientras vayan a otros buses, la pista no se puede congelar, y DAWproject y AAF no llevan el reparto.
- **Equipos de fuera**: una pista que suena en un equipo externo no va en el archivo exportado si no grabas antes su sonido. No se manda la automatización de los mandos del
  instrumento ni los cambios de programa, solo las notas y los controladores de las tomas. Lo que tarda el equipo en sonar no se mide: se ajusta a mano en Dispositivos.
- **Teclados MIDI**: cada nota cae en su momento exacto a cambio de sonar siempre un bloque de audio después (unos 10 ms con 480 muestras). Capturar guarda lo tocado en todos los teclados, no solo en el de la pista.
- **Reloj MIDI**: solo se manda, no se recibe, y no hay MTC. Un bucle que no dure un número entero de pulsos para y arranca los equipos en cada vuelta. La Mesa de DJ y la página de la caja de ritmos no lo mandan.
- **Ableton Link**: solo en el Estudio. La canción sigue sola el tempo de la sesión si está parada, tiene un solo tempo y no tiene tomas de audio; si no, lo decides tú. Si saltas a otro sitio
  mientras tocas con otros, no se vuelve a cuadrar hasta que pares y reproduzcas. Al grabar, espera al compás antes de la cuenta previa.
- Un proyecto con salidas separadas, o con un teclado o un equipo elegido en una pista, necesita la 0.52.0.
- Deshacer no cubre lo que se cambia en la ventana de un plugin VST3.
- **Plugins en un proceso aparte**: probado con un plugin de prueba propio (cerrarse, colgarse, ir lento) en Linux y en la compilación automática de Windows, no con plugins comerciales ni a mano. Si uno se cierra mientras se exporta, ese trozo sale sin él: hay que exportar otra vez. Lo cambiado en los últimos dos segundos puede perderse. Se añade un plugin por proceso: con muchos sube el uso de memoria.
- **DAWproject**: la escritura cumple el esquema oficial, pero no se ha abierto en Bitwig, Studio One ni Cubase. Los pedales propios (salvo EQ paramétrico, compresor, puerta y limitador), los instrumentos SFZ, SoundFont y sintetizador, los pedales de una toma y los carriles de tomas no van. Al importar, no se traen plugins VST2, CLAP ni AU, los efectos del otro programa, los VCA, las escenas ni las rampas de tempo (van por compases).
- **AAF**: contrastado con 65 archivos de Pro Tools, Resolve, Premiere y Media Composer y con dos lectores independientes, pero no se ha abierto en esos programas. Solo audio; los fundidos cruzados se importan como un corte y no se lee MXF. El tempo y los marcadores no se exportan.
- Los fundidos automáticos (10 ms al grabar encima, 5 ms al arrancar, parar o saltar) tienen una duración fija.
- La medida automática de latencia necesita una entrada que reciba la señal (cable o micrófono) y ajusta las pistas de
  micrófono y guitarra, no las del instrumento virtual.
- La **reverb de convolución** y la **pantalla** incluidas son calculadas, no grabaciones de salas ni de altavoces reales. De una respuesta de cuatro canales (*true stereo*) se usan los dos primeros. Al cambiar de sala con la canción sonando, la cola de la anterior se corta en 50 ms.
- El **arpegiador** no sigue las inflexiones dibujadas en las notas. Con la canción sonando, una tecla que llega tarde (más de un 20 % de la figura) espera al paso siguiente.
- **Quitar clics** confunde a veces con clics los ataques muy secos (claves, palillos) con la sensibilidad alta. **Rehacer** no pasa de 20 ms.
- **Quitar zumbido** baja armónicos fijos: si la frecuencia de la red baila mucho, o el zumbido cambia de volumen, queda algo.
- Al deshacer el cambio de un instrumento, los tres últimos vuelven al momento; los más antiguos se cargan otra vez de su archivo y mientras suena el incluido.
- Dos notas iguales que se solapan en el piano roll suenan como una: la segunda se corta cuando termina la primera.

## Música con IA

- **Sin probar todavía con el modelo de verdad**: la descarga, las tomas y su sitio en el proyecto están probados con un motor de mentira. Faltan la calidad, los tiempos y la memoria en tarjetas reales.
- Solo en **Windows** y con una tarjeta gráfica con Vulkan. No usa el procesador: tardaría demasiado.
- El modelo grande (XL) va justo en 16 GB: con tramos largos puede no caber. Entonces se conservan las tomas que ya estuvieran.
- El resultado depende del azar. Puede cambiar notas, perder la melodía o meter alguna voz aunque se le pida música instrumental.
- El desfase con el original se corrige si es constante. Si la toma se va retrasando poco a poco, solo se mide (`drift_ms`).
- **Ajustar al tempo de la canción** necesita un pulso claro: con un audio sin percusión ni ataques puede no encontrarlo o equivocarse. Desde cero se le pide el tempo, pero el modelo puede no seguirlo exacto.
- La letra puede salir con palabras cambiadas o saltarse versos, sobre todo si hay más de los que caben en la duración.
- Al rehacer un trozo, el modelo oye como mucho 30 segundos a cada lado.

## Voz cantada con IA

- Hay **una sola voz** (CHiAKi 1.8.2) y no va dentro del programa: se descarga una vez (unos 450 MB) tras aceptar sus condiciones.
- Canta en **español e inglés**. Su autora avisa de que en español puede pronunciar algo mal. El reparto en sílabas y la afinación están
  comprobados con la voz 1.8, la anterior a la que se instala (unos 9 cents de error medio); **falta que alguien la escuche** con canciones completas y opine de la pronunciación.
- Usa **solo el procesador**. En un equipo de dos núcleos tarda algo más de lo que dura lo cantado, y ocupa entre 0,8 y 1,4 GB de memoria mientras canta (más cuanto más largas son las frases sin pausa).
- Cada vez que canta sale un poco distinto (los modelos parten de ruido) y no se puede repetir una toma idéntica ni pedirla por una semilla. La IA puede
  pedir varias tomas (`takes`) para elegir.
- No hay voz masculina: falta una con una licencia clara. **Carácter** hacia grave da una voz de chico, no de hombre.
- Al cancelar, puede tardar unos segundos en parar. Al cerrar el servidor MCP, lo que se esté cantando se pierde.
- Las palabras inglesas que no están en el diccionario hay que escribirlas de otra forma o con sus fonemas.
- La **fuerza de las notas** MIDI no cambia el volumen de la voz.
- Si dos frases cantadas aparte se tocan, la segunda corta el final de la primera, como cualquier toma encima de otra.

## Mesa de DJ

- Funciona con tus archivos: no hay **streaming** (Beatport, SoundCloud, TIDAL...), ni enlace con reproductores de club, ni vinilo con código de tiempo (DVS), ni vídeo.
- **Las pistas separadas** no se han probado aquí con el modelo real, solo con pistas preparadas. Separar tarda (varios minutos sin tarjeta gráfica) y una canción de 5 minutos separada ocupa unos 200 MB más de memoria. Cambiar de pista se nota unas décimas después si el tempo no es el original.
- Con **cuatro platos** cargados, cuenta unos 100 MB de memoria por canción de 5 minutos.
- **SYNC** cuadra pulsos, no compases: si dos temas van a pulso pero con el «1» en sitios distintos, muévete con un salto de pulsos.
- **La rejilla** cuenta compases de 4 en 4 (música en 3/4 se ve con compases de 4). Las canciones ya analizadas con una versión anterior conservan su rejilla: **≡ → Tempo y rejilla → Volver a analizar** la rehace.
- **Marcha atrás, scratch y muestras al tempo** cambian el tono con la velocidad, como un vinilo.
- Las valoraciones, colores, listas y memorias se guardan en AudioMasterTool, no en los archivos ni en rekordbox. De rekordbox se importa su XML; no se escribe en su base de datos ni en memorias USB para reproductores.
- **Las luces** de los controladores son encendido y apagado con la misma nota del botón: sin colores, y no valen en los que usan otros mensajes. El jog tiene 256 pasos por vuelta para todos.
- La **preescucha** necesita auriculares separados (4 salidas o «Dividido»).
- Mezcla automática probada en Linux con el reloj real; falta oírla en Windows con música real.

## Archivos y memoria

- Práctica, Analizar, Masterizar y el Editor abren archivos de **hasta 20 minutos** (todo se carga en memoria).
- Una toma del Estudio puede durar hasta 2 horas.
- Algunos formatos (M4A, vídeos…) necesitan FFmpeg, incluido en el paquete de Windows.

## Componer con una IA

- Solo instrumentos incluidos y los SoundFont/SFZ de la Biblioteca o de las carpetas permitidas; los VST3 solo desde el programa.
- **Exportar solo un tramo** calcula 8 segundos antes para que ecos y compresores lleguen llenos. Una reverb de cola más larga puede entrar algo más corta, y un SFZ que
  elige muestras al azar o por turnos puede tocar otras.
- **undo** solo deshace lo hecho en la sesión del servidor, y no si el proyecto ha cambiado por otro lado. Los archivos de audio que ya no usa nadie se quedan en la carpeta *Audio*.
- **check_song** mira las notas escritas, no el audio, y no sabe si un choque es a propósito.
- La **inflexión** de una nota se nota en el sintetizador, los SFZ y los SoundFont. En un plugin VST3 va por la rueda de tono: mueve a la vez todas las notas que suenen y casi siempre se queda en ±2 semitonos.
- La cola de reverb de la exportación puede dejar hasta 20 s casi en silencio al final.

- Las **exportaciones en segundo plano** se hacen de una en una y se olvidan al cerrar el servidor MCP; la que esté a medias se cancela.
  Mientras dura una, sus instrumentos están cargados dos veces en memoria. Los plugins VST3 no suenan.
- **Humanizar** no saca ninguna nota de su compás: lo que se adelantaría a la barra se queda en ella. La primera nota de un compás, por tanto,
  no puede ir adelantada.

## Idiomas

- Algunos textos poco habituales (mensajes de error de bibliotecas externas o del sistema) pueden aparecer en inglés
  con el programa en español, o al revés.
- Las capturas del manual en inglés se hicieron sin contenido de ejemplo.
- Los nombres de las carpetas que crea el programa (*Proyectos*, *Separaciones*…) están en español en los dos idiomas.

## Otros

- **Varios instrumentos a la vez**: al grabarlos en una pista de audio del estudio se graba la mezcla de todos. Una pista MIDI sigue teniendo un solo instrumento propio. El pedal y la rueda de tono actúan sobre todos, y no se reparten por canal MIDI.
- **Teclas de un SFZ**: solo se cambian las de los SFZ, no las de SoundFont ni VST3. Las teclas que cambian de articulación (*key switches*) no se mueven, y los sonidos de una pista ya abierta en el estudio no cambian hasta volver a cargar su instrumento. Si actualizas la biblioteca y una muestra cambia de sitio en el archivo, ese cambio se ignora.
- **SFZ**: el motor (sfizz 1.2.3) es la última versión publicada y su repositorio está archivado, así que las correcciones van en este
  proyecto (`cmake/CorregirSfizz.cmake`): controladores por nota en envolventes flexibles, `varNN`, cc136 y muestras de soltar. Puede haber
  otros opcodes sin implementar.
- Los **mandos de un SFZ** enseñan lo que has elegido tú: si mueves ese controlador desde un teclado MIDI o con las notas de la canción, suena, pero el mando no se mueve en pantalla. En Partituras no se pueden abrir.
- Las **muestras propias de la caja de ritmos** se guardan por su sitio en el disco: al pasar un ritmo a otro ordenador hay que llevar también los archivos. No se afinan ni se recortan ahí (hazlo antes en el Editor de audio).
- La **letra al 130 %** puede cortar algún texto largo con la ventana pequeña. Las ventanas propias de los plugins VST3 no siguen el tamaño de letra; el de interfaz depende de cada plugin y no se ha probado.
- **Actualizaciones**: el programa las busca en este repositorio de GitHub. Si el repositorio no es público, dirá que no
  hay versiones nuevas.
- Solo Windows 10/11 de 64 bits. La versión Lite para Android está planeada, no hecha.
- La caja de ritmos no tiene «humanizar» (las herramientas de la IA sí).
- **Informes de errores**: el programa no los envía por sí mismo. Por correo hace falta un programa de correo
  configurado en Windows (si no lo hay, el informe se copia para pegarlo en el correo web) y adjuntar el archivo del
  informe; por GitHub, una cuenta. Un cierre forzado o un corte de luz se detectan, pero sin detalles del fallo (no hay
  pila de llamadas). En Windows la pila suele salir como direcciones dentro de los módulos, sin nombres de funciones.
