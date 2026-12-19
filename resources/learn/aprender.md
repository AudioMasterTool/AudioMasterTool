# Bloque 0 · Empieza aquí
Este curso te lleva de una idea a una canción publicada, hecha por ti en casa. Cada lección explica una cosa, te dice cómo se hace con AudioMasterTool y termina con una práctica.
## Cómo usar el curso
- Ve en orden la primera vez: cada bloque se apoya en el anterior. Después vuelve a la lección que necesites.
- Los recuadros **Practica** tienen un botón que abre la herramienta. Haz la práctica: se aprende produciendo, no leyendo.
- Cuando entiendas una lección, pulsa **Marcar como aprendida**. Arriba a la izquierda ves cuánto llevas.
- Si buscas algo concreto (por ejemplo «compresor» o «LUFS»), escríbelo en el buscador.
- La **Ayuda** explica cada botón del programa; este curso explica el oficio. Se complementan.
## Una advertencia honesta
- Producir bien lleva tiempo. Tus primeras mezclas sonarán peor que tus canciones favoritas, y es normal: los profesionales llevan años y tienen salas tratadas.
- La regla más útil de todo el curso: **termina canciones**. Diez canciones acabadas enseñan más que una pulida durante un año.

# 0.1 · Qué es autoproducirse
Autoproducirse es hacer tú todos los papeles que en un disco clásico hacen personas distintas: compositor, arreglista, músico, técnico de grabación, editor, técnico de mezcla, de masterización y sello.
## El camino de una canción
- **Idea y composición**: letra, melodía, acordes. Herramientas: Composición, Partituras.
- **Arreglo**: qué instrumentos suenan, cuándo y cómo. Herramientas: Caja de ritmos, Instrumentos, Estudio.
- **Grabación**: capturar cada parte con la mejor calidad posible. Herramienta: Estudio.
- **Edición**: elegir las mejores tomas, limpiar, ajustar el tiempo y la afinación. Herramientas: Estudio, Editor de audio.
- **Mezcla**: equilibrar todo para que se entienda y emocione. Herramienta: Estudio (pedalera y máster).
- **Masterización**: el último retoque de volumen y tono para publicar. Herramienta: Masterizar.
- **Publicación**: archivos, etiquetas, carátula y plataformas. Herramientas: Conversor, Etiquetas.
## La idea clave
- Cada paso depende del anterior. Una mala grabación no se arregla en la mezcla, y una mala mezcla no se arregla en el máster. Por eso merece la pena hacer bien cada paso **en su momento**.
## Practica
> home | Mira la pantalla de Inicio: cada tarjeta es una herramienta. Localiza las de cada paso del camino.

# Bloque 1 · Fundamentos del sonido
Antes de tocar mandos conviene entender tres cosas: cuánto suena algo (nivel), en qué zona suena (frecuencia) y cómo lo percibimos (sonoridad). Con eso, el resto del curso tiene sentido.

# 1.1 · Volumen: decibelios, picos y saturación
En el ordenador, el nivel se mide en **dBFS** (decibelios respecto al máximo digital). **0 dBFS es el techo**: no se puede representar nada más fuerte. Todo lo que intente pasar de ahí se recorta y suena a distorsión fea.
## Lo que tienes que saber
- Los valores son negativos: -6 dBFS es más flojo que -3 dBFS. Cada 6 dB, la amplitud de la onda se divide (o multiplica) aproximadamente por dos.
- El **pico** es el punto más alto de la onda. Lo que vigilan los medidores al grabar.
- El **margen** (headroom) es lo que queda entre tus picos y 0 dBFS. Al grabar y mezclar conviene dejar margen: no ganas nada grabando «al límite».
- **Saturar** en digital (pasar de 0 dBFS) no es como saturar un amplificador: no suena cálido, suena roto. Si una toma satura, se repite.
## En AudioMasterTool
- La barra de estado avisa con **¡SATURA!** si la salida pasa de 0 dB.
- En el Estudio, una pista armada muestra lo que entra y deja una **marca roja** unos segundos si la entrada llega al máximo.
## Practica
> metronome | Pon el metrónomo y sube y baja el volumen general de tu equipo: fíjate en que el nivel digital no cambia, solo lo que oyes.
> ayuda:Estudio | Lee en la Ayuda cómo se arma una pista y dónde está su medidor.

# 1.2 · Frecuencias: graves, medios y agudos
El oído humano oye, más o menos, de **20 Hz** (muy grave) a **20 000 Hz** (muy agudo), y con la edad se pierden los agudos. Cada instrumento ocupa unas zonas; mezclar es, en gran parte, repartirlas.
## El mapa
- **Subgraves (20-60 Hz)**: se sienten más que se oyen. Bombo electrónico, bajos de sintetizador. En altavoces pequeños no existen.
- **Graves (60-250 Hz)**: cuerpo del bombo y del bajo, base de la guitarra y del piano.
- **Medios bajos (250-500 Hz)**: el «barro». Si hay demasiado, todo suena apelotonado.
- **Medios (500 Hz-2 kHz)**: donde vive casi todo: voz, guitarras, teclados. Si falta, suena hueco.
- **Medios altos (2-5 kHz)**: presencia e inteligibilidad. El oído es muy sensible aquí: un poco de más cansa.
- **Agudos (5-20 kHz)**: brillo, platos, las «eses» de la voz, y por encima de 10 kHz el «aire».
## Por qué importa
- Dos instrumentos en la misma zona se tapan. Si el bajo y el bombo pelean, o la guitarra tapa la voz, la solución suele estar en la ecualización o en el arreglo, no en subir volumen.
## Practica
> analysis | Abre una canción que te guste en Analizar y escúchala fijándote en quién ocupa los graves, quién los medios y quién los agudos.

# 1.3 · Sonoridad: por qué el volumen engaña
Dos canciones con el mismo pico pueden sonar a volúmenes muy distintos. La **sonoridad** mide lo fuerte que se percibe, y se expresa en **LUFS** (unidades de sonoridad respecto al máximo digital).
## Lo que tienes que saber
- **Lo más fuerte siempre parece mejor**: es una trampa del oído. Por eso, para comparar dos versiones, hay que igualar su sonoridad.
- Las plataformas de música **normalizan**: bajan las canciones más fuertes que su objetivo. Spotify y YouTube trabajan en torno a **-14 LUFS**; Apple Music, en torno a **-16 LUFS**. Subir más tu canción no la hace sonar más fuerte allí: solo la aplasta.
- La **sonoridad integrada** es la media de toda la canción; la de **corto plazo**, la de los últimos 3 segundos.
- El **pico real** (dBTP) mide también los picos entre muestras, que aparecen al convertir a MP3 o AAC. Se recomienda dejarlo por debajo de **-1 dBTP**.
## En AudioMasterTool
- El máster del Estudio muestra la sonoridad al reproducir. Masterizar tiene **Igualar volumen al comparar** para no caer en la trampa.
## Practica
> mastering | Abre una canción en Masterizar, sube el volumen final y compara con «Igualar volumen al comparar» encendido y apagado. Fíjate en cómo cambia tu opinión.

# 1.4 · Formatos y calidad
Un archivo de audio digital guarda la onda como una lista de números. Dos datos definen su calidad: cuántos números por segundo (**frecuencia de muestreo**) y con cuánta precisión (**bits**).
## Lo que tienes que saber
- **44,1 kHz** es la frecuencia del CD y de la música; **48 kHz**, la del vídeo. Cualquiera de las dos sobra para el oído humano. Elige una al empezar el proyecto y no la cambies.
- **24 bits** para grabar y mezclar: dan muchísimo margen y el ruido de cuantización queda muy por debajo de lo audible. **16 bits** es el formato final del CD.
- **WAV, AIFF y FLAC** no pierden calidad (FLAC comprime sin pérdidas). **MP3, AAC y Ogg** descartan información para ocupar menos: bien para compartir, no para trabajar.
- Convertir un MP3 a WAV no recupera lo perdido.
## En AudioMasterTool
- El Estudio graba en WAV de 24 bits. El Conversor pasa entre formatos por lotes.
## Practica
> audio | Mira en Ajustes de audio a qué frecuencia trabaja tu tarjeta.
> converter | Convierte una canción a MP3 de 128 kbps y compárala con la original en buenos auriculares: escucha los platos y la reverb.

# Bloque 2 · Tu estudio en casa
No hace falta mucho dinero, pero sí saber dónde poner el dinero y cómo aprovechar la habitación que tienes.

# 2.1 · Lo mínimo para empezar
Con un ordenador, una **interfaz de audio**, unos **auriculares cerrados** y un **micrófono** puedes grabar una canción entera.
## Qué necesitas y para qué
- **Interfaz de audio**: convierte el micrófono o la guitarra en señal digital y al revés, con mucho menos retraso que la tarjeta del ordenador. Con dos entradas tienes de sobra para empezar.
- **Auriculares cerrados**: para grabar, porque no dejan que el sonido de lo que escuchas se cuele en el micrófono.
- **Micrófono**: uno de condensador de diafragma grande es versátil para voz e instrumentos acústicos; uno dinámico aguanta mejor una habitación ruidosa o un amplificador fuerte.
- **Teclado MIDI** (opcional): para tocar instrumentos virtuales y escribir partes.
## La latencia
- La **latencia** es el retraso entre que tocas y lo oyes. Depende del **tamaño del búfer**: más pequeño, menos retraso pero más trabajo para el ordenador.
- Para grabar, usa un búfer pequeño (128 o 256 muestras). Para mezclar, uno más grande. Si oyes cortes o chasquidos, súbelo.
- En Windows, el tipo de dispositivo **ASIO** de tu interfaz es el que menos retraso da.
## Practica
> audio | Elige tu interfaz en Ajustes de audio y prueba varios tamaños de búfer.
> devices | Conecta tu teclado o tu interfaz y comprueba que aparecen en Dispositivos.

# 2.2 · La habitación
La habitación suena tanto como tus aparatos. En una sala vacía de paredes lisas el sonido rebota y se graba ese rebote, que luego no se puede quitar.
## Para grabar
- Cuanto más «muerta» suene la zona del micrófono, mejor: alfombras, cortinas gruesas, un sofá, estanterías con libros desordenados.
- Un truco que funciona: grabar la voz delante de un armario abierto lleno de ropa, o con mantas gruesas colgadas detrás y a los lados.
- Evita el centro exacto de la habitación y las esquinas, y apaga lo que haga ruido (ventilador, nevera cercana, ordenador si puedes alejarlo).
## Para escuchar
- Los primeros rebotes en las paredes laterales y en el techo, entre tú y los altavoces, son los que más engañan. Un panel absorbente o una estantería en esos puntos ayuda mucho.
- Las esquinas acumulan graves: si tus altavoces están pegados a una, oirás más graves de los que hay (y mezclarás con pocos).
## Practica
> studio | Graba unos segundos hablando en dos sitios distintos de casa (una sala vacía y junto a un armario con ropa) y compáralos en auriculares.

# 2.3 · Escuchar bien
Mezclas lo que oyes. Si lo que oyes está deformado, tu mezcla saldrá deformada al revés.
## Altavoces y auriculares
- Los **monitores de estudio** buscan sonar planos. Colócalos formando un triángulo equilátero con tu cabeza, con los altavoces de agudos a la altura de las orejas.
- Los **auriculares** muestran detalles que en altavoces se escapan, pero exageran la separación estéreo y engañan con los graves. Si mezclas con auriculares, comprueba en altavoces.
- Escucha a volumen moderado, más o menos el de una conversación. Muy alto cansa, engaña y daña el oído.
## Referencias
- Ten a mano dos o tres canciones de tu estilo que suenen como quieres que suene la tuya. Escúchalas a menudo durante la mezcla, a la misma sonoridad.
- Comprueba tu mezcla en varios sitios: auriculares, altavoz del móvil, coche. Si suena bien en todos, está bien.
## Descansa
- El oído se acostumbra en pocos minutos. Descansa cada hora y decide lo importante con el oído fresco, mejor al día siguiente.
## Practica
> practice | Carga tu canción de referencia en Práctica y escúchala en tres sitios distintos. Anota qué cambia en cada uno.

# 2.4 · Afinar y llevar el tempo
Dos costumbres que ahorran horas de edición: afinar antes de cada toma y grabar siempre con metrónomo.
## Afinar
- Las cuerdas se desafinan con el calor y con el uso. Afina antes de cada toma, no solo al empezar la sesión.
- Toca todos los instrumentos con la misma referencia (La a 440 Hz, salvo que la canción pida otra).
## Tempo
- Decide el tempo antes de grabar. Si no lo sabes, toca la canción y usa el **tap tempo** del metrónomo.
- Grabar con metrónomo permite cortar, copiar y pegar compases, usar la caja de ritmos y alinear tomas. Sin él, todo eso se complica mucho.
## Practica
> tuner | Afina tu instrumento con el afinador.
> metronome | Busca el tempo de una canción tuya con el tap tempo y tócala con el metrónomo.

# Bloque 3 · Componer y arreglar
Una buena producción no salva una canción floja, pero una canción bien arreglada se produce casi sola.

# 3.1 · Tonalidad y acordes
La **tonalidad** es el conjunto de notas en el que se mueve una canción. En una tonalidad mayor hay siete acordes «de la casa» que suenan bien juntos.
## Lo que tienes que saber
- En Do mayor, los acordes de la casa son Do, Rem, Mim, Fa, Sol, Lam y Si disminuido. Se numeran con romanos: **I, ii, iii, IV, V, vi, vii°**.
- El **I** es casa (reposo), el **V** pide volver a casa (tensión) y el **IV** es un paso intermedio. Con I, IV, V y vi se han hecho miles de canciones.
- Cada tonalidad mayor tiene una **relativa menor** con las mismas notas (Do mayor y La menor): sirve para cambiar el color sin salir de la casa.
- El **círculo de quintas** ordena las tonalidades: las vecinas comparten casi todas las notas, por eso modular a una vecina suena natural.
## Practica
> compose | En Composición, genera una progresión en un estilo que te guste, escúchala y prueba a cambiar un acorde por otro de la casa.

# 3.2 · La estructura de una canción
La estructura organiza la energía: preparar, soltar, descansar y volver con más fuerza.
## Las partes típicas
- **Intro**: presenta el ambiente. Corta: el oyente decide en segundos si sigue.
- **Estrofa**: cuenta la historia. Energía contenida.
- **Pre-estribillo** (opcional): sube la tensión hacia el estribillo.
- **Estribillo**: la idea principal, lo que se recuerda. Más energía, más instrumentos, voz más arriba.
- **Puente**: algo nuevo (acordes, ritmo o melodía distintos) para que el último estribillo vuelva a sorprender.
- **Final**: cierre claro o fundido.
## Contraste
- Que cada parte se distinga: quita instrumentos en las estrofas para que el estribillo crezca. El silencio también arregla.
## Practica
> studio | Crea un proyecto y marca con el bucle cada parte de tu canción para ensayarlas por separado.
> score | Escribe la letra y los acordes de tu canción como partitura con cifrado.

# 3.3 · El ritmo
La base rítmica sostiene todo. Un ritmo sencillo y firme funciona mejor que uno complicado e inestable.
## Lo que tienes que saber
- En un compás de 4/4, el **bombo** suele marcar los tiempos fuertes (1 y 3, o los cuatro en música de baile) y la **caja** los débiles (2 y 4).
- El **charles** o los platos marcan la subdivisión (corcheas o semicorcheas) y dan el carácter.
- El **swing** retrasa las notas pares de cada pulso: va de recto (50 %) a muy saltado (75 %). Un poco de swing hace que un ritmo programado respire.
- Varía la **fuerza** de los golpes: un ritmo con todos los golpes iguales suena a máquina.
- Cambia el patrón en cada parte (más sencillo en estrofas, más lleno en estribillos) y usa redobles para anunciar los cambios.
## Practica
> drums | Programa en la Caja de ritmos un patrón de estrofa y otro de estribillo, prueba distintos swings y monta la canción con el modo canción.

# 3.4 · Arreglar: cada cosa en su sitio
Arreglar es decidir qué suena en cada momento. Un buen arreglo deja espacio a la voz y evita que los instrumentos se pisen.
## Tres formas de dejar espacio
- **Registro**: si la guitarra rasguea en la misma altura que canta la voz, tápala; súbela una octava, pásala a acordes con cejilla más arriba o simplifica.
- **Tiempo**: si la voz canta, el resto acompaña; en los huecos de la voz, un instrumento puede responder.
- **Densidad**: no todo a la vez. Pocas partes bien elegidas suenan más grandes que muchas.
## Capas
- Una canción típica tiene: base rítmica (batería y bajo), armonía (guitarras, teclados), melodía (voz) y adornos (coros, efectos, contramelodías). Revisa que cada capa tenga un papel.
## Practica
> instruments | Toca con un instrumento virtual una parte de acompañamiento que deje los huecos de la melodía.
> studio | En una pista MIDI, escribe en el piano roll una línea de bajo que siga al bombo.

# 3.5 · Aprender de las canciones que te gustan
Los productores aprenden copiando: analizando cómo están hechas las canciones que admiran.
## Cómo escuchar una canción como productor
- ¿Qué tempo y tonalidad tiene? ¿Qué acordes usa?
- ¿Cuántas partes tiene y cuánto dura cada una? ¿Qué entra y qué sale en cada parte?
- ¿Dónde está cada instrumento a izquierda y derecha? ¿Qué está delante y qué al fondo?
- ¿Cómo suena la voz: seca o con reverb, doblada, con coros?
## Herramientas para estudiarla
- **Analizar** saca tempo, tonalidad y acordes, y los lleva a una partitura.
- **Separar pistas** aísla voz, batería, bajo y resto para escucharlos por separado.
- **Práctica** ralentiza un pasaje sin cambiar el tono.
## Practica
> analysis | Analiza una canción que te guste y apunta su tempo, tonalidad y progresión.
> separator | Separa sus pistas y escucha solo la batería y el bajo: así se ve cómo se entienden.

# Bloque 4 · Grabar
La grabación decide el techo de calidad de tu canción. Lo que se graba bien apenas necesita arreglos después.

# 4.1 · Preparar la sesión
Diez minutos de preparación evitan una tarde de problemas.
## Antes de grabar
- Crea el proyecto con un nombre claro y decide **tempo** y **compás**.
- Graba primero una **pista guía**: la canción entera, sencilla (voz y guitarra o piano), con metrónomo. Sobre ella se graba lo demás y luego se borra o se sustituye.
- Ordena las pistas y ponles nombre. Dentro de un mes no recordarás qué era «Pista 7».
- Activa la **cuenta previa** para tener un compás o dos antes de entrar.
## Durante la sesión
- Escucha con auriculares para que el metrónomo y la mezcla no entren en el micrófono.
- Graba **en seco**: el Estudio lo hace siempre. Los efectos se ponen después y se cambian cuando quieras.
## Practica
> studio | Crea un proyecto, fija el tempo y graba una pista guía de tu canción con cuenta previa.

# 4.2 · El nivel de entrada justo
El nivel de grabación se ajusta con la **ganancia** de la interfaz, no con el fader de la pista.
## La regla
- Ajusta la ganancia para que, en las partes más fuertes, los picos queden más o menos entre **-12 y -6 dBFS**. Con 24 bits sobra margen y el ruido queda muy lejos.
- Si se enciende la marca roja, baja la ganancia y repite: la saturación digital no se arregla.
- Ajusta con la interpretación real: la gente canta y toca más fuerte en la toma buena que en la prueba.
## Errores típicos
- Grabar muy bajo «por si acaso»: no es grave con 24 bits, pero tampoco hace falta exagerar.
- Subir el fader de la pista para «grabar más fuerte»: el fader solo cambia lo que oyes, no lo que se graba.
## Practica
> studio | Arma una pista, canta o toca la parte más fuerte de tu canción y ajusta la ganancia de la interfaz hasta que los picos queden en esa zona sin marca roja.

# 4.3 · Grabar la voz
La voz es lo que más escucha la gente. Merece la mejor toma posible.
## Colocación
- Un palmo (15-20 cm) entre la boca y el micrófono es un buen punto de partida. Más cerca, más graves y más íntimo; más lejos, más sala.
- Usa un **filtro antipop** (o una media sobre un aro) para frenar las «p» y las «b».
- Mantén siempre la misma distancia durante la toma.
## La interpretación
- Calienta la voz y bebe agua. Canta de pie si puedes.
- Que el cantante oiga bien en los auriculares: una mezcla cómoda, con un poco de reverb solo en la escucha, mejora la interpretación.
- Graba varias tomas completas y luego elige lo mejor de cada una (lección 4.6). Pero no infinitas: la emoción se pierde en la toma veinte.
## Practica
> studio | Graba tres tomas de la voz de una estrofa a la misma distancia y otra más cerca. Compara cómo cambia el sonido.
> ayuda:Voz: afinación y efectos | Lee qué puedes hacer con la voz después de grabarla.

# 4.4 · Grabar guitarra y bajo
Puedes grabar con micrófono delante del amplificador o conectando el instrumento directamente a la interfaz.
## Directo a la interfaz
- Conecta la guitarra o el bajo a la entrada de instrumento (alta impedancia, «Hi-Z» o «Inst») de tu interfaz.
- Se graba limpio y en la pedalera pones el **Amplificador** (con su pantalla encendida) y los pedales que quieras. Como se graba en seco, puedes cambiar de sonido después.
- Para el bajo, un **Compresor** suave iguala las notas y un **Ecualizador** ordena los graves.
## Con micrófono
- Un micrófono dinámico pegado a la rejilla del altavoz, apuntando cerca del centro del cono, da un sonido brillante; hacia el borde, más oscuro. Prueba unos centímetros a un lado y a otro.
- La guitarra acústica: el micrófono a unos 20-30 cm, apuntando hacia donde el mástil se une con la caja, no a la boca (que retumba).
## Siempre
- Cuerdas en buen estado y afinación antes de cada toma.
## Practica
> studio | Graba la guitarra directa, ponle el preset de guitarra que más te guste en la pedalera y prueba después otros presets sobre la misma toma.

# 4.5 · Teclados e instrumentos virtuales
Una pista MIDI no graba sonido: graba qué notas tocaste, cuándo y con qué fuerza. Eso permite corregirlas y cambiar de instrumento sin volver a tocar.
## Lo que tienes que saber
- Graba la parte en una pista MIDI y elige después su sonido: el sintetizador incluido, la batería, un SFZ, un SoundFont o un plugin VST3.
- **Cuantizar** lleva las notas a la rejilla. Al 100 % todo queda exacto y puede sonar robótico; al 50 % se corrige a medias y se conserva el toque humano.
- Revisa la **fuerza** de las notas en el piano roll: las variaciones de fuerza son la expresión.
- Si no tocas teclado, puedes escribir las notas con el lápiz del piano roll.
## Practica
> studio | Graba una parte de piano en una pista MIDI, cuantízala al 50 % y prueba dos sonidos distintos.
> content | Descarga de la Biblioteca un piano o una batería gratuitos para tus pistas MIDI.

# 4.6 · Varias tomas y elegir la mejor
Casi ninguna toma perfecta sale entera. Se graban varias y se monta la buena con trozos de cada una: es el **comping**.
## Cómo hacerlo
- Graba la misma parte varias veces seguidas en la misma pista, con el bucle marcado si quieres.
- Escucha cada toma frase a frase y apunta cuál es la mejor en cada tramo.
- Monta la toma final eligiendo la pasada de cada trozo. Los cortes llevan un fundido muy corto para que no se oigan.
## Criterio
- Elige primero por **emoción e interpretación**, después por afinación y tiempo. Una pequeña desafinación se corrige; una toma sin intención, no.
## Practica
> studio | Graba tres pasadas de una estrofa y monta la mejor eligiendo toma en cada trozo.
> ayuda:Estudio | Repasa en la Ayuda el apartado «Elegir la mejor toma (comping)».

# Bloque 5 · Editar
La edición prepara las pistas para la mezcla: limpias, en su sitio y afinadas. Bien hecha, no se nota.

# 5.1 · Limpiar las pistas
Ruidos, respiraciones fuertes, chasquidos en los cortes y silencios con zumbido se acumulan y ensucian la mezcla.
## Lo que se hace
- Recorta el principio y el final de cada toma y borra los tramos donde el instrumento no toca.
- Pon **fundidos** cortos en los bordes de cada trozo para evitar chasquidos.
- Las respiraciones de la voz: no las quites todas (suena artificial), baja las que molestan con el volumen de la toma.
- Para un ruido constante (zumbido, ventilador), el **Editor de audio** tiene **Quitar ruido**: aprende el ruido en un trozo donde solo hay ruido y lo resta del resto.
- La **Puerta de ruido** de la pedalera silencia lo que queda por debajo de un umbral entre frase y frase.
## Practica
> editor | Abre una toma con ruido de fondo en el Editor de audio, aprende el ruido en un silencio y quítalo. Compara antes y después.

# 5.2 · Ajustar el tiempo
Una toma un poco adelantada o retrasada respecto al resto quita pegada a la canción.
## Lo que se hace
- Mueve las tomas con la **rejilla** activada para que encajen en el compás. Con Mayús se mueven libres para ajustes finos.
- Divide una toma donde una frase entra tarde y mueve solo esa frase.
- En las pistas MIDI, **cuantiza** (lección 4.5).
- No lo cuadres todo a la perfección: el pequeño desajuste humano es parte del estilo. Corrige lo que se nota.
## Practica
> studio | Divide una toma en el punto donde se adelanta y ajusta ese trozo a la rejilla.

# 5.3 · Afinar la voz
Corregir la afinación es normal en casi toda la música que escuchas. La cuestión es si quieres que se note o no.
## Dos formas
- **Natural**: corrección lenta y suave, que deja pasar el vibrato. Con el afinador automático, velocidad alta (50-150 ms); o nota a nota con **Afinar a mano**.
- **Efecto**: corrección instantánea (velocidad 0 ms), el sonido robótico del pop y el trap.
## Lo que tienes que saber
- Indica la **tonalidad**: así la voz nunca va a una nota que no pega. Si no la sabes, detéctala en tu toma o usa la escala cromática.
- El afinador funciona con una sola voz o un instrumento que toque nota a nota, no con acordes.
- Afinar no arregla una toma sin intención: primero elige la mejor interpretación.
## Practica
> studio | Abre «Voz fácil» en la pedalera de tu voz y prueba un estilo natural y otro de efecto.
> ayuda:Voz: afinación y efectos | Lee cómo se usa «Afinar a mano» para corregir solo las notas que fallan.

# Bloque 6 · Mezclar
Mezclar es equilibrar todo para que se entienda, tenga fuerza y transmita lo que la canción quiere decir. No hay recetas fijas, pero sí un orden y unos principios.

# 6.1 · El orden de trabajo
Sin orden, se pasan horas moviendo mandos en círculo.
## Un orden que funciona
- **Prepara**: nombra y ordena las pistas, quita lo que no suena, comprueba que nada satura.
- **Niveles y panorama** con todos los efectos apagados. Si la mezcla funciona solo con volumen y posición, lo demás es mejorar.
- **Ecualización**: primero quitar lo que sobra, luego realzar lo que falta.
- **Compresión**: donde haga falta controlar o dar carácter.
- **Espacio**: reverb y delay.
- **Revisa** con referencias, en varios sistemas y con el oído fresco.
## Una limitación del programa
- El Estudio aún no tiene automatización (mover mandos solos a lo largo de la canción) ni envíos a un bus de efectos. Para cambiar el volumen de un tramo, **divide la toma** y usa **Volumen de la toma**; para la reverb, ponla en la pedalera de cada pista con la misma configuración.
## Practica
> studio | Haz una primera mezcla de tu canción solo con volumen y panorama, sin ningún pedal.

# 6.2 · Niveles y panorama
El 80 % de una buena mezcla está en los niveles y la posición de cada cosa.
## Niveles
- Empieza por lo más importante (normalmente la voz, o el bombo y la caja en música de baile) y construye alrededor.
- Baja en lugar de subir: si algo no se oye, prueba a bajar lo que lo tapa.
- Deja margen en el máster: que los picos de la mezcla queden bastante por debajo de 0 dB antes de masterizar.
## Panorama
- Al **centro**: lo más importante y lo grave (voz principal, bombo, caja, bajo).
- A los **lados**: guitarras, teclados, coros, percusiones. Dos guitarras que tocan lo mismo, una a cada lado, abren mucho la mezcla.
- Equilibra: si cargas un lado, compensa con algo en el otro.
## Practica
> studio | Coloca las pistas con el panorama siguiendo estas reglas y compara con todo al centro.

# 6.3 · Ecualizar: quitar antes que poner
El ecualizador sube o baja zonas de frecuencia. Se usa para que cada instrumento ocupe su sitio y para corregir lo que suena mal.
## Principios
- **Quita primero**: bajar lo que sobra suena más natural que subir lo que falta.
- **Quita graves a lo que no los necesita**: voces, guitarras y teclados acumulan graves inútiles que embarran. Bájalos con el mando de **Graves** del ecualizador.
- Si suena apelotonado, revisa los **medios bajos** (250-500 Hz). Si suena chillón, los **medios altos** (2-5 kHz).
- Para encontrar una zona molesta: sube mucho los medios, barre la **frecuencia** hasta que lo molesto destaque y entonces bájala.
- Ecualiza escuchando **con toda la mezcla**, no la pista sola: lo que importa es cómo encaja.
## Practica
> studio | Pon un Ecualizador en la guitarra, baja sus graves hasta que el bajo se oiga más claro y compara con el pedal apagado.

# 6.4 · Comprimir sin aplastar
El compresor baja el volumen de lo que pasa de un umbral. Iguala las diferencias de volumen y, según cómo se ajuste, da pegada o suavidad.
## Los mandos
- **Umbral**: desde dónde actúa. **Ratio**: cuánto baja lo que pasa (2-4:1 suave, 8:1 o más muy fuerte).
- **Ataque**: lo que tarda en actuar. Corto controla los golpes; largo deja pasar el ataque y da pegada.
- **Suelta**: lo que tarda en dejar de actuar. **Ganancia**: compensa lo que ha bajado.
## Un punto de partida para la voz
- Ratio 3-4:1, ataque medio, suelta media, y umbral bajado hasta que en las partes fuertes reduzca unos pocos decibelios.
## Errores típicos
- Comprimir por costumbre. Si una pista ya es pareja, no lo necesita.
- Comparar sin igualar el volumen: el compresor con ganancia parece «mejor» solo porque suena más fuerte.
## Practica
> studio | Pon un Compresor en la voz y ajústalo para que las frases fuertes y las suaves queden más parejas sin perder vida.

# 6.5 · Espacio: reverb y delay
La reverb y el delay colocan los sonidos en un espacio: delante o al fondo, en una sala pequeña o en una catedral.
## Reverb
- Más reverb, más lejos suena. Lo que quieres delante (voz principal) lleva menos o una sala corta; lo de fondo, más.
- Usa espacios parecidos en toda la canción para que parezca tocada en el mismo sitio.
- Demasiada reverb emborrona; si notas que sobra, baja su mezcla hasta que casi no la oigas y deja ahí.
## Delay
- Repite el sonido. Ajustado al tempo, da profundidad sin emborronar: una negra son **60 000 ÷ BPM** milisegundos (a 120 BPM, 500 ms; una corchea, la mitad).
- Un delay corto y único (slapback) engorda voces y guitarras de rock clásico.
## Practica
> studio | Pon una Reverb en la voz y en la guitarra con el mismo tamaño de sala y distinta mezcla, para que la voz quede delante.

# 6.6 · Voces que se entienden
La letra tiene que entenderse sin esfuerzo. Es el objetivo número uno de la mezcla de casi cualquier canción con voz.
## Una cadena típica
- Puerta de ruido (si hace falta) → afinación → ecualizador (menos graves, quizá algo de presencia) → **de-esser** → compresor → doblador o armonías → delay → reverb.
- El **de-esser** baja las «eses» que el compresor y el brillo han realzado.
- Si la voz no se oye, antes de subirla mira qué la tapa en sus mismas frecuencias (guitarras, teclados) y bájalo o ecualízalo.
## Coros y dobles
- Los coros, más bajos que la voz principal y abiertos a los lados. El **Doblador** simula una segunda toma; una segunda toma real suena aún mejor.
## Practica
> studio | Aplica a tu voz la cadena típica con los pedales de la pedalera y escucha la letra con la mezcla a volumen bajo: debería entenderse.

# 6.7 · Escuchar con perspectiva
Tras horas mezclando, el oído se adapta y ya no juzga bien.
## Hábitos
- Compara cada poco con tus referencias, a la misma sonoridad.
- Escucha a volumen bajo: si a volumen bajo se entiende todo, está equilibrada.
- Exporta y escucha en el móvil, el coche y otros auriculares. Apunta lo que falla y vuelve.
- Descansa: lo que parecía perfecto a las dos de la madrugada no lo es por la mañana.
## Practica
> studio | Exporta tu mezcla a MP3 y escúchala en tres sitios distintos. Haz una lista de tres cosas que cambiar.

# Bloque 7 · Masterizar
La masterización es el último paso técnico: ajustar volumen, tono y dinámica de la mezcla terminada para que suene bien en cualquier sitio y al nivel de su destino.

# 7.1 · Qué hace (y qué no) el máster
Un buen máster pule; no arregla.
## Lo que hace
- Ajusta la **sonoridad** final al destino (streaming, CD, radio) sin pasarse de pico.
- Corrige el **tono** general con ecualización suave (unos pocos decibelios como mucho).
- **Une** la mezcla con compresión suave y controla los picos con el limitador.
- Hace que las canciones de un disco suenen coherentes entre sí.
## Lo que no hace
- No arregla una voz tapada, un bajo que retumba o una mezcla desequilibrada. Si al masterizar necesitas cambios grandes, vuelve a la mezcla.
## Antes de masterizar
- Exporta la mezcla en WAV de 24 bits, sin limitador en el máster del Estudio y con los picos por debajo de 0 dB.
## Practica
> studio | Exporta tu mezcla en WAV «Tal cual» para masterizarla.

# 7.2 · Masterizar en AudioMasterTool
Masterizar trae estilos de partida y deja retocar cada paso, comparando siempre con el original.
## Paso a paso
- Abre la mezcla y elige el **estilo** más cercano a tu música.
- Fija el **volumen final** y el **techo** (lección 7.3).
- Si tienes una canción de referencia, usa **Igualar a una referencia** para acercar el tono general.
- Compara **Original / Masterizada** con **Igualar volumen al comparar** encendido: así juzgas el sonido, no el volumen.
- Mira el aviso del limitador: si trabaja mucho, baja el volumen final.
## Practica
> mastering | Masteriza tu mezcla con dos estilos distintos y quédate con el que mejor suene a igual volumen.
> ayuda:Masterizar | Lee qué hace cada paso de la cadena del máster.

# 7.3 · Sonoridad para cada destino
Cada destino tiene su volumen de referencia. Pasarse no te hace sonar más fuerte: te bajan y pierdes pegada.
## Objetivos habituales
- **Streaming (Spotify, YouTube)**: en torno a **-14 LUFS** integrados.
- **Apple Music y pódcast**: en torno a **-16 LUFS**.
- **Televisión y radio en Europa (EBU R128)**: **-23 LUFS**.
- **Pico real**: por debajo de **-1 dBTP** para que no distorsione al convertirse a MP3 o AAC.
- Para CD, el archivo final va a **16 bits con tramado** (dither): Masterizar lo hace al exportar en WAV de 16 bits.
## Una opinión de oficio
- Mucha música actual se masteriza más fuerte que -14 LUFS por estética. Es una decisión válida, pero tómala comparando a igual sonoridad: con frecuencia, la versión menos aplastada suena mejor en las plataformas.
## Practica
> mastering | Exporta tu canción a -14 LUFS y a -9 LUFS y compáralas con «Igualar volumen al comparar». ¿Cuál tiene más pegada?

# Bloque 8 · Publicar
Tu canción está terminada. Falta que llegue a la gente con la mejor calidad y sin problemas legales.

# 8.1 · Exportar los archivos finales
Guarda siempre una versión de máxima calidad y saca de ella las demás.
## Lo que conviene tener
- **Máster en WAV de 24 bits**: el archivo bueno, el que se sube a las distribuidoras que lo admiten.
- **WAV de 16 bits con tramado**: para CD y para las distribuidoras que lo piden así.
- **MP3 de 320 kbps**: para compartir y escuchar en cualquier sitio.
- Guarda también el proyecto del Estudio y las pistas: quizá quieras remezclar o hacer una versión instrumental.
## Practica
> converter | Saca un MP3 de 320 kbps de tu máster con el Conversor.

# 8.2 · Etiquetas y carátula
Las etiquetas (metadatos) dicen qué es el archivo: título, artista, álbum, año, número de pista, género y carátula.
## Lo que tienes que saber
- Cuando subes a una distribuidora, los datos se escriben en su formulario; las etiquetas sirven para los archivos que compartes directamente (MP3, FLAC).
- La carátula: cuadrada y grande. Las distribuidoras suelen pedir unas dimensiones mínimas (a menudo 3000 × 3000 píxeles); mira los requisitos de la tuya.
- Escribe los nombres siempre igual (mayúsculas, tildes, «feat.»): así tus canciones aparecen juntas.
## Practica
> tags | Pon título, artista, álbum, año, número de pista y carátula a tu MP3 con Etiquetas.

# 8.3 · Derechos y licencias
Lo que creas es tuyo, pero lo que usas de otros tiene sus reglas.
## Lo que tienes que saber
- Tu canción (letra y música) es tuya desde que la creas. En muchos países puedes registrarla en una entidad de gestión de autores (en España, por ejemplo, la SGAE) para cobrar cuando suena en radio, televisión o conciertos.
- **Muestras y bucles**: usa solo los que tengan licencia para publicar. Un trozo de otra canción sin permiso puede hacer que retiren la tuya.
- **Versiones** (covers): la grabación es tuya, pero la canción no; para publicarla hace falta licencia (muchas distribuidoras la gestionan).
- **Instrumentos y plugins**: la Biblioteca marca la licencia de cada uno. La GPL de un plugin afecta a su código, no a la música que hagas con él.
- Las pistas sacadas de canciones ajenas con **Separar pistas** o de **Descargas** son para estudiar; publicarlas necesita permiso de sus autores.
## Practica
> content | Revisa en la Biblioteca la licencia de los instrumentos que has usado.

# 8.4 · Subir tu música
Para estar en Spotify, Apple Music, Amazon y compañía se pasa por una **distribuidora** digital (por ejemplo DistroKid, CD Baby o TuneCore; hay muchas, con precios y condiciones distintas).
## Lo que tienes que saber
- La distribuidora te pide el archivo, la carátula y los datos, y lo envía a las plataformas. Suele asignar el **ISRC**, el código que identifica cada grabación.
- Sube con tiempo: varias semanas antes de la fecha de salida te dan margen para preparar la promoción y, en algunas plataformas, para proponer la canción a listas.
- También puedes publicar directamente en plataformas como Bandcamp, SoundCloud o YouTube.
- Promociona con fragmentos cortos en redes y con un vídeo sencillo: la gente llega a la canción por ahí.
## Practica
> tags | Prepara los datos de tu lanzamiento (título, artista, año, carátula) y elige una fecha de salida con varias semanas de margen.

# Bloque 9 · Más allá
Con lo aprendido puedes producir tus canciones de principio a fin. Estas lecciones abren otras puertas.

# 9.1 · Pinchar y tocar en directo
Mezclar canciones en directo enseña mucho sobre energía, estructura y sonoridad.
## Lo que tienes que saber
- Un DJ ordena canciones para llevar la energía de una sala: tempos y tonalidades compatibles, entradas en el compás, transiciones limpias.
- La **Mesa de DJ** analiza tempo y tonalidad, marca en verde lo que encaja (rueda Camelot) y puede mezclar sola para que veas cómo se hace.
- Grabar tus sesiones y escucharlas después es la mejor forma de mejorar.
## Practica
> dj | Carga dos canciones compatibles, pulsa MEZCLAR y fíjate en qué hace con los graves y el crossfader. Luego hazlo tú a mano.

# 9.2 · Componer con una IA
Un asistente de IA puede hacer una canción entera con AudioMasterTool: tú pones la idea y el criterio, y la IA escribe las partes en un proyecto del Estudio que luego es tuyo.
## Lo que tienes que saber
- Junto al programa está **AudioMasterToolCLI**, un servidor **MCP** que se conecta a asistentes como Claude. Con él, la IA crea el proyecto, elige instrumentos, escribe acordes, bajo, batería y melodía, monta la estructura, mezcla, exporta y comprueba el resultado con el análisis.
- Cuanto más concreto pidas, mejor: estilo, tempo, tonalidad, instrumentos, estructura (intro, estrofa, estribillo, puente) y cómo quieres que acabe. Por ejemplo: *«balada pop en Do mayor a 92 BPM, con piano y cuerdas, intro de 4 compases, estrofa, estribillo y final»*.
- Abre el proyecto en el **Estudio** mientras trabaja: verás aparecer cada cambio. Después escúchalo con oído crítico (lección 3.5) y pide cambios concretos: *«el bajo en corcheas en el estribillo»*, *«la melodía una tercera más alta»*.
- La IA es una herramienta, no un sustituto de tu gusto: úsala para probar ideas rápido y quédate con lo que te emocione. Las voces las grabas tú (lección 4.3) sobre la guía que deja.
- Para sonidos realistas descarga **GeneralUser GS** en la **Biblioteca** antes de empezar.
## Practica
> ayuda:Usar con una IA | Lee cómo conectar el servidor a tu asistente y pídele una canción corta con la estructura que quieras.
> studio | Abre en el Estudio el proyecto que haga la IA, cambia una parte a mano en el piano roll y exporta tu versión.

# 9.3 · Seguir aprendiendo
La producción se aprende produciendo. Algunas costumbres que aceleran el camino:
## Hábitos
- **Termina** cada canción, aunque no te convenza. Publica o comparte, aprende y empieza la siguiente.
- **Escucha activamente**: cada semana analiza una canción que te guste (lección 3.5).
- **Copia para aprender**: rehaz una canción conocida intentando que suene igual. Descubrirás muchas decisiones que no se oyen a primera vista.
- **Pide opinión** a gente que escuche tu estilo, y escucha sin defenderte.
- Repite las prácticas de este curso con cada canción: cada vez saldrán mejor.
## Practica
> help | Explora la Ayuda: cada herramienta tiene más posibilidades de las que se ven a primera vista.
