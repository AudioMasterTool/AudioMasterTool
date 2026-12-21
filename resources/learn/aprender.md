# Bloque 0 · Empieza aquí
Este curso te lleva de una idea a una canción publicada, hecha por ti en casa. Cada lección explica una cosa, te dice cómo se hace con AudioMasterTool y termina con una práctica.
## Cómo usar el curso
- Ve en orden la primera vez: cada bloque se apoya en el anterior. Después vuelve a la lección que necesites.
- Cada lección tiene tres partes: lo esencial, que conviene leer entero; un apartado plegado **Para saber más**, con el porqué de las cosas, valores concretos y técnicas de nivel avanzado; y la **práctica**.
- Los recuadros **Practica** tienen un botón que abre la herramienta. Haz la práctica: se aprende produciendo, no leyendo.
- Cuando entiendas una lección, pulsa **Marcar como aprendida**. Arriba a la izquierda ves cuánto llevas.
- Si buscas algo concreto (por ejemplo «compresor» o «LUFS»), escríbelo en el buscador: encuentra también lo que está dentro de los apartados plegados y los despliega.
- La **Ayuda** explica cada botón del programa; este curso explica el oficio. Se complementan.
## Una advertencia honesta
- Producir bien lleva tiempo. Tus primeras mezclas sonarán peor que tus canciones favoritas, y es normal: los profesionales llevan años y tienen salas tratadas.
- La regla más útil de todo el curso: **termina canciones**. Diez canciones acabadas enseñan más que una pulida durante un año.
- Los valores que verás (decibelios, milisegundos, frecuencias) son puntos de partida, no recetas. Lo que decide siempre es lo que oyes.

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
- Al hacerlo todo tú, el mayor riesgo es no salir nunca de un paso: retocar la mezcla eternamente o grabar la voz cien veces. Ponte plazos.
## Cambiar de sombrero
- Cuando compones, no pienses en la mezcla. Cuando mezclas, no reescribas la canción. Separar los papeles en sesiones distintas evita dar vueltas en círculo.
- Un truco práctico: dedica cada sesión de trabajo a un solo papel y apúntalo al empezar («hoy solo grabo voces»).
## Para saber más
- En un disco profesional el **productor** es quien toma las decisiones artísticas de conjunto: qué canción entra, qué arreglo, qué toma se queda. Al autoproducirte, ese papel también es tuyo, y es el más importante: decide pensando en la canción, no en la técnica.
- La calidad final depende mucho más de la canción, la interpretación y el arreglo que del equipo. Un buen micrófono mejora una buena interpretación; no salva una mala.
- Escucha con oído crítico la música que te gusta preguntándote qué decisión tomó cada persona del camino. Es la forma más rápida de aprender (lo verás en la lección 3.5).
- Una referencia de tiempos realista para una primera canción completa: varias sesiones de composición, una o dos de grabación por instrumento, y mezcla repartida en días distintos para descansar el oído.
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
## Cómo se lee un medidor
- La barra sube con el nivel de cada momento; la marca que se queda arriba un rato es el **pico** reciente.
- Un sonido puede tener picos altos y sonar flojo (un golpe de baqueta) o picos moderados y sonar fuerte (un acorde de guitarra distorsionada). Por eso el pico no basta para saber lo fuerte que se oye: eso lo mide la sonoridad (lección 1.3).
## En AudioMasterTool
- La barra de estado avisa con **¡SATURA!** si la salida pasa de 0 dB.
- En el Estudio, una pista armada muestra lo que entra y deja una **marca roja** unos segundos si la entrada llega al máximo.
- El programa protege la salida: nada que pase de 0 dB llega a tus altavoces, pero eso no arregla una toma que se grabó saturada.
## Errores típicos
- Subir todo hasta que el medidor «llegue arriba» pensando que suena mejor. Lo único que se consigue es perder margen.
- Confundir el volumen de tus altavoces con el nivel digital: el mando de tus cascos no cambia lo que se graba ni lo que se exporta.
## Para saber más
- El decibelio es una escala logarítmica: compara dos niveles. +6 dB duplica la amplitud; +10 dB se percibe, de forma aproximada, como «el doble de fuerte»; 1 dB es más o menos el cambio más pequeño que se nota con comodidad en música.
- Al sumar dos señales iguales y en fase, el pico sube 6 dB. Al sumar dos señales sin relación (dos guitarras distintas), el nivel medio sube unos 3 dB. Por eso, al añadir pistas a una mezcla, el máster sube aunque no toques ningún fader.
- Entre muestra y muestra la onda real puede pasar por encima del valor de las muestras: es el **pico real** (true peak). Un archivo con picos de muestra a -0,1 dBFS puede superar 0 dB al convertirse a MP3. Por eso los objetivos de entrega hablan de **dBTP** y piden dejarlo por debajo de -1.
- Un medidor de **pico** responde al instante; uno **RMS** o de sonoridad promedia en una ventana de tiempo y se parece más a lo que percibes. Necesitas los dos: el de pico para no saturar, el de sonoridad para comparar.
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
## Fundamental y armónicos
- Una nota tiene una frecuencia **fundamental** (el La4 son 440 Hz) y **armónicos** a 2, 3, 4... veces esa frecuencia. Los armónicos deciden el timbre: un La de piano y un La de guitarra tienen la misma fundamental y suenan distinto por sus armónicos.
- Por eso un bajo con fundamental de 41 Hz (Mi grave) se puede seguir oyendo en un móvil: lo que oyes son sus armónicos de 82, 123, 164 Hz...
## Por qué importa
- Dos instrumentos en la misma zona se tapan. Si el bajo y el bombo pelean, o la guitarra tapa la voz, la solución suele estar en la ecualización o en el arreglo, no en subir volumen.
## Palabras que vas a oír
- **Barro** o «embarrado»: exceso de medios bajos. **Nasal** o «de caja»: exceso alrededor de 800 Hz-1,5 kHz. **Chillón** o «duro»: exceso de 2-5 kHz. **Opaco**: faltan agudos. **Aire**: lo que hay por encima de 10 kHz.
## Para saber más
- Cada vez que una frecuencia se duplica subes una **octava**. Del grave al agudo, el oído escucha unas 10 octavas; por eso los ecualizadores usan escalas logarítmicas: 100 → 200 Hz es tanto «paso» como 5 → 10 kHz.
- El oído no oye igual todas las frecuencias: a volumen bajo pierde sensibilidad en graves y en agudos (curvas de igual sonoridad, la norma ISO 226). Si mezclas muy bajo, tenderás a poner demasiados graves; si mezclas muy alto, demasiados pocos.
- **Enmascaramiento**: un sonido fuerte tapa a los más débiles de frecuencias cercanas, sobre todo por encima de él. Por eso a veces quitar un poco de una pista en una zona hace que otra aparezca sin tocarla.
- Las referencias de rango de cada instrumento son orientativas: un bombo puede tener su golpe a 2-4 kHz y su cuerpo a 50-80 Hz; una voz masculina tiene su fundamental a unos 100-200 Hz pero su inteligibilidad a 2-4 kHz.
## Practica
> analysis | Abre una canción que te guste en Analizar y escúchala fijándote en quién ocupa los graves, quién los medios y quién los agudos.
> editor | Abre una canción en el Editor de audio, pon en el panel Procesar la pedalera con un Ecualizador y escucha qué pasa al quitar del todo los graves o los agudos.

# 1.3 · Sonoridad: por qué el volumen engaña
Dos canciones con el mismo pico pueden sonar a volúmenes muy distintos. La **sonoridad** mide lo fuerte que se percibe, y se expresa en **LUFS** (unidades de sonoridad respecto al máximo digital).
## Lo que tienes que saber
- **Lo más fuerte siempre parece mejor**: es una trampa del oído. Por eso, para comparar dos versiones, hay que igualar su sonoridad.
- Las plataformas de música **normalizan**: bajan las canciones más fuertes que su objetivo. Spotify y YouTube trabajan en torno a **-14 LUFS**; Apple Music, en torno a **-16 LUFS**. Subir más tu canción no la hace sonar más fuerte allí: solo la aplasta.
- La **sonoridad integrada** es la media de toda la canción; la de **corto plazo**, la de los últimos 3 segundos.
- El **pico real** (dBTP) mide también los picos entre muestras, que aparecen al convertir a MP3 o AAC. Se recomienda dejarlo por debajo de **-1 dBTP**.
## Las medidas que verás
- **LUFS integrados**: la cifra que comparan las plataformas.
- **LRA** (rango de sonoridad): cuánto cambia la sonoridad entre las partes suaves y las fuertes. Una balada con mucha dinámica puede pasar de 10 LU; un tema de electrónica muy comprimido puede quedarse en 3-5.
- **PLR** (pico menos sonoridad): cuánto espacio queda para los golpes. Cuanto más bajo, más aplastada está la canción.
## En AudioMasterTool
- El máster del Estudio muestra la sonoridad al reproducir. Masterizar tiene **Igualar volumen al comparar** para no caer en la trampa.
- Analizar mide la sonoridad integrada, el pico real y el LRA de cualquier canción: úsalo con tus referencias.
## Para saber más
- Los LUFS siguen la norma ITU-R BS.1770: aplican un filtro (ponderación K) que imita la sensibilidad del oído, con algo más de peso en los agudos y menos en los graves profundos, y promedian la energía. La integrada además ignora los silencios y las partes mucho más suaves que la media (puertas de -70 LUFS y de -10 LU relativas).
- Un LU es una diferencia de sonoridad; 1 LU equivale a 1 dB. Si tu canción mide -10 LUFS y la plataforma normaliza a -14, la bajará 4 dB.
- La normalización no es igual en todas partes ni siempre está activada: algunos servicios suben las canciones flojas solo si hay margen de pico, y otros dejan que el oyente la desactive. Por eso no tiene sentido perseguir un número exacto: tiene sentido no pasarse.
- Para comparar mezclas propias con referencias de forma justa, iguala su sonoridad integrada (o la de las partes equivalentes, por ejemplo los dos estribillos) antes de opinar.
## Practica
> mastering | Abre una canción en Masterizar, sube el volumen final y compara con «Igualar volumen al comparar» encendido y apagado. Fíjate en cómo cambia tu opinión.
> analysis | Analiza dos canciones de estilos muy distintos (por ejemplo una balada acústica y un tema de electrónica) y compara sus LUFS, su pico real y su LRA.

# 1.4 · Formatos y calidad
Un archivo de audio digital guarda la onda como una lista de números. Dos datos definen su calidad: cuántos números por segundo (**frecuencia de muestreo**) y con cuánta precisión (**bits**).
## Lo que tienes que saber
- **44,1 kHz** es la frecuencia del CD y de la música; **48 kHz**, la del vídeo. Cualquiera de las dos sobra para el oído humano. Elige una al empezar el proyecto y no la cambies.
- **24 bits** para grabar y mezclar: dan muchísimo margen y el ruido de cuantización queda muy por debajo de lo audible. **16 bits** es el formato final del CD.
- **WAV, AIFF y FLAC** no pierden calidad (FLAC comprime sin pérdidas). **MP3, AAC y Ogg** descartan información para ocupar menos: bien para compartir, no para trabajar.
- Convertir un MP3 a WAV no recupera lo perdido.
## Qué formato usar en cada momento
- **Grabar y editar**: WAV de 24 bits.
- **Guardar tu máster**: WAV de 24 bits (y una copia en FLAC si quieres ocupar menos).
- **CD**: WAV de 16 bits y 44,1 kHz con tramado.
- **Compartir**: MP3 de 320 kbps o AAC. Para vídeo, lo que pida la plataforma (normalmente AAC a 48 kHz).
## En AudioMasterTool
- El Estudio graba en WAV de 32 bits coma flotante (o de 24, si lo eliges en *Latencia*). El Conversor pasa entre formatos por lotes y conserva las etiquetas.
- Masterizar y el Editor exportan a WAV de 24 o 16 bits (con tramado), FLAC o MP3 de 320 kbps.
## Para saber más
- La frecuencia de muestreo marca la frecuencia más alta que se puede guardar: la mitad (teorema de Nyquist). A 44,1 kHz caben hasta 22 050 Hz, por encima de lo que oye casi nadie.
- Cada bit añade unos 6 dB de rango dinámico: 16 bits dan unos 96 dB y 24 bits unos 144 dB, más de lo que permite cualquier micrófono o previo. Por eso a 24 bits puedes grabar con picos a -12 dBFS sin miedo al ruido.
- **Tramado** (dither): al pasar de 24 a 16 bits se añade un ruido muy bajo que evita que el redondeo produzca distorsión en las colas suaves (finales de reverb, fundidos). Solo se aplica una vez, en el último paso.
- Trabajar a 88,2 o 96 kHz puede ayudar a algunos procesos que generan armónicos (saturaciones) a costa de más disco y más proceso; la mayoría de efectos modernos ya sobremuestrean por dentro. Para empezar, 44,1 o 48 kHz es lo sensato.
- Un MP3 a 128 kbps suele delatarse en los platos (suenan «a agua» o metálicos) y en las colas de reverb. A 320 kbps, en escucha normal, es muy difícil distinguirlo del original.
## Practica
> audio | Mira en Ajustes a qué frecuencia trabaja tu tarjeta.
> converter | Convierte una canción a MP3 de 128 kbps y compárala con la original en buenos auriculares: escucha los platos y la reverb.

# 1.5 · Fase, polaridad y estéreo
Dos copias de un mismo sonido pueden sumarse o restarse según cómo estén alineadas en el tiempo. Entender la fase evita sonidos «huecos» que ningún ecualizador arregla.
## Lo que tienes que saber
- **Polaridad**: dar la vuelta a la onda (arriba por abajo). Si sumas un sonido con su copia de polaridad invertida, se anula por completo.
- **Fase**: el desfase en el tiempo entre dos señales parecidas. Si dos micrófonos captan la misma guitarra a distancias distintas, el sonido llega a cada uno en un momento diferente y, al sumarlos, unas frecuencias se refuerzan y otras se cancelan: suena hueco, como a través de un tubo (efecto «filtro peine»).
- **Estéreo**: dos canales, izquierdo y derecho. Lo que suena igual en los dos parece estar en el centro; lo que suena más en uno, se va a ese lado.
- **Mono**: muchos sitios reproducen en mono (altavoces de móvil, bares, algunos altavoces inteligentes). Tu mezcla tiene que seguir funcionando cuando los dos canales se suman.
## En AudioMasterTool
- El Editor de audio permite **invertir la polaridad** y **pasar a mono o a estéreo** (en **Más...**). Úsalo para comprobar cómo suena tu mezcla en mono.
- En Masterizar, **Graves mono** lleva al centro lo que está por debajo de la frecuencia elegida, y **Anchura** abre o cierra la imagen estéreo.
- El efecto **Doblador** y el **Chorus** ensanchan con pequeños retardos: si te pasas, en mono pueden sonar huecos.
## Para saber más
- La cancelación depende de la frecuencia: un retardo de 1 ms cancela del todo los 500 Hz (media onda) y refuerza los 1 000 Hz. Con micrófonos, una diferencia de distancia de unos 34 cm equivale a 1 ms de retardo.
- La regla de 3 a 1 al grabar con dos micrófonos: el segundo micro debe estar al menos tres veces más lejos de la primera fuente que el primero, para que lo que capta de ella llegue mucho más bajo y el filtro peine apenas se note.
- Al grabar un bajo por la caja directa y con micrófono al amplificador a la vez, las dos señales llegan desfasadas unos milisegundos: si suenan delgadas al juntarlas, prueba a invertir la polaridad de una o a mover una de las tomas unas décimas de milisegundo.
- Un ensanchador agresivo genera mucha información en los **lados** (la diferencia entre canales), que desaparece al sumar a mono. Comprueba siempre en mono después de ensanchar.
## Practica
> editor | Abre tu última mezcla en el Editor de audio, pásala a mono con Más... y compárala con la original. Deshaz después con Ctrl+Z.

# Bloque 2 · Tu estudio en casa
No hace falta mucho dinero, pero sí saber dónde poner el dinero y cómo aprovechar la habitación que tienes.

# 2.1 · Lo mínimo para empezar
Con un ordenador, una **interfaz de audio**, unos **auriculares cerrados** y un **micrófono** puedes grabar una canción entera.
## Qué necesitas y para qué
- **Interfaz de audio**: convierte el micrófono o la guitarra en señal digital y al revés, con mucho menos retraso que la tarjeta del ordenador. Con dos entradas tienes de sobra para empezar.
- **Auriculares cerrados**: para grabar, porque no dejan que el sonido de lo que escuchas se cuele en el micrófono.
- **Micrófono**: uno de condensador de diafragma grande es versátil para voz e instrumentos acústicos; uno dinámico aguanta mejor una habitación ruidosa o un amplificador fuerte.
- **Teclado MIDI** (opcional): para tocar instrumentos virtuales y escribir partes.
- **Cables y soporte**: un buen pie de micrófono y cables decentes evitan ruidos y golpes. Un filtro antipop para la voz.
## Qué mirar al elegir una interfaz
- **Entradas**: cuántas cosas vas a grabar a la vez. Para una persona sola, dos entradas (una de micrófono con alimentación **phantom de 48 V** para condensadores y una de instrumento **Hi-Z**) cubren casi todo.
- **Controlador ASIO** en Windows: imprescindible para tocar con poco retraso.
- **Salidas**: dos para los monitores; si quieres pinchar con auriculares aparte en la Mesa de DJ, cuatro.
## La latencia
- La **latencia** es el retraso entre que tocas y lo oyes. Depende del **tamaño del búfer**: más pequeño, menos retraso pero más trabajo para el ordenador.
- Para grabar, usa un búfer pequeño (128 o 256 muestras). Para mezclar, uno más grande. Si oyes cortes o chasquidos, súbelo.
- En Windows, el tipo de dispositivo **ASIO** de tu interfaz es el que menos retraso da.
## En AudioMasterTool
- **Ajustes** muestra el tipo de dispositivo, la tarjeta, las entradas y salidas activas y el tamaño del búfer. La barra de estado de abajo indica la latencia en milisegundos.
- **Dispositivos** te deja comprobar que cada entrada recibe señal: toca y mira qué medidor se mueve.
## Para saber más
- Cálculo de la latencia de un búfer: muestras ÷ frecuencia. 256 muestras a 48 kHz son 5,3 ms; 128 son 2,7 ms. La latencia total de ida y vuelta suma la entrada, la salida y lo que añade el controlador, así que suele ser algo más del doble.
- Con menos de unos 10 ms de ida y vuelta casi nadie nota el retraso al tocar; por encima de 20 ms tocar con efectos en directo se vuelve incómodo.
- La **monitorización directa** de muchas interfaces (un mando que mezcla la entrada con lo que sale del ordenador) da latencia cero, pero sin los efectos del programa. Es la mejor opción para grabar voz si el ordenador no da para búferes pequeños.
- Lo que más mejora una grabación casera, por orden: la interpretación, la habitación, la colocación del micrófono, el micrófono y, al final, la interfaz.
## Practica
> audio | Elige tu interfaz en Ajustes y prueba varios tamaños de búfer.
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
- Coloca la mesa de forma simétrica respecto a las paredes laterales: si un altavoz está junto a una pared y el otro al aire, la imagen estéreo se tuerce.
## Cómo comprobarlo con tus oídos
- Da una palmada fuerte en el sitio donde vas a grabar. Si oyes un «zumbido» metálico o un eco que tarda en morir, esa zona necesita absorción.
- Habla a un palmo del micrófono y graba unos segundos; escucha en auriculares. Si suena a «cuarto de baño», coloca mantas o muévete.
## Para saber más
- Los materiales blandos y finos (cortinas, mantas) absorben sobre todo medios y agudos; los graves necesitan materiales gruesos (paneles de 10 cm o más, trampas de graves en las esquinas). Por eso una habitación llena de espuma fina suena «apagada» pero sigue retumbando en graves.
- Absorber no es lo mismo que aislar: los paneles mejoran cómo suena la sala, pero no impiden que entre el ruido de la calle ni que salga el tuyo. Aislar exige masa y paredes estancas.
- Las **ondas estacionarias** (modos de sala) hacen que en ciertos puntos de la habitación algunas notas graves suenen mucho más fuertes y otras casi desaparezcan. Moverte medio metro puede cambiar los graves que oyes; busca el punto de escucha donde el bajo suene más parejo.
- Para mezclar, unos buenos auriculares abiertos en una habitación mala suelen dar mejores resultados que unos altavoces en esa misma habitación; lo ideal es combinar los dos (lección 2.3).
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
## En AudioMasterTool
- Abre tus referencias en **Práctica** o en **Analizar** mientras mezclas, y compáralas con tu exportación a la misma sonoridad (Masterizar tiene **Igualar a una referencia** y comparación a igual volumen).
## Para saber más
- Un volumen de escucha habitual para mezclar ronda los 75-85 dB SPL en el punto de escucha; trabajar muchas horas por encima de 85 dB daña el oído y además cambia tu percepción de graves y agudos (lección 1.2).
- Los auriculares cerrados suelen tener más graves y una imagen más cerrada; los abiertos son más naturales pero se oyen fuera, así que no sirven para grabar con micrófono.
- Una buena costumbre: elige un volumen de referencia, márcalo en el mando de tu interfaz y vuelve siempre a él. Así tus decisiones de equilibrio son comparables de un día a otro.
- Escucha tu mezcla desde la puerta de la habitación o desde otra sala: lo que «sobresale» desde lejos (una voz muy alta, unos platos chillones) suele ser lo que sobresale de verdad.
## Practica
> practice | Carga tu canción de referencia en Práctica y escúchala en tres sitios distintos. Anota qué cambia en cada uno.

# 2.4 · Afinar y llevar el tempo
Dos costumbres que ahorran horas de edición: afinar antes de cada toma y grabar siempre con metrónomo.
## Afinar
- Las cuerdas se desafinan con el calor y con el uso. Afina antes de cada toma, no solo al empezar la sesión.
- Toca todos los instrumentos con la misma referencia (La a 440 Hz, salvo que la canción pida otra).
- En guitarra, afina subiendo hasta la nota (si te pasas, baja un poco y vuelve a subir): la cuerda se queda más estable.
## Tempo
- Decide el tempo antes de grabar. Si no lo sabes, toca la canción y usa el **tap tempo** del metrónomo.
- Grabar con metrónomo permite cortar, copiar y pegar compases, usar la caja de ritmos y alinear tomas. Sin él, todo eso se complica mucho.
- Un metrónomo con subdivisiones (corcheas o semicorcheas) ayuda en tempos lentos, donde es fácil adelantarse entre clic y clic.
## En AudioMasterTool
- El **Afinador** tiene afinaciones preparadas y La4 ajustable de 415 a 466 Hz. Si vas a tocar encima de una grabación que no está a 440, **Analizar** te dice a qué está.
- El **Metrónomo** tiene acentos por tiempo, subdivisiones y tap tempo; el del Estudio suena al grabar y nunca entra en la toma.
## Para saber más
- Cada cent es una centésima de semitono. Diferencias de 5-10 cents entre instrumentos ya se notan como un sonido «sucio» en los acordes, sobre todo con distorsión.
- La afinación de la guitarra se mueve también al tocar: si aprietas mucho los trastes o usas cuerdas nuevas, los acordes suben ligeramente. Afina en la postura en la que vas a tocar.
- Si una canción va «con sentimiento» y el clic te agobia, graba una pista guía libre, mide su tempo y luego graba el resto contra el metrónomo; o simplemente graba todo sin clic y renuncia a la edición por compases. Las dos opciones son válidas, pero decídelo antes.
- Tempos típicos orientativos: balada 60-80 BPM, pop medio 90-120, rock 110-140, house 120-128, drum and bass 170-175. Son referencias, no reglas.
## Practica
> tuner | Afina tu instrumento con el afinador.
> metronome | Busca el tempo de una canción tuya con el tap tempo y tócala con el metrónomo.

# 2.5 · Organizar el trabajo y no perder nada
Perder una toma buena por un disco que falla o por no encontrar un archivo es de las peores experiencias del músico casero. Un poco de orden lo evita.
## Lo que tienes que saber
- Una carpeta por canción, con nombre claro y fecha si hace falta. Dentro, el proyecto y nada más mezclado.
- Nombra las pistas y las exportaciones de forma que se entiendan dentro de un año: «Cancion - mezcla 3 - voz mas alta.wav» dice mucho más que «final_final2.wav».
- **Copias de seguridad**: la regla 3-2-1 es una buena guía: tres copias, en dos soportes distintos, una de ellas fuera de casa (en la nube o en casa de alguien).
- Guarda las versiones importantes de la mezcla en vez de sobrescribir: si mañana la de ayer suena mejor, querrás tenerla.
## En AudioMasterTool
- Todo tu trabajo va en **Documentos\AudioMasterTool**: proyectos, partituras, ritmos, exportaciones, separaciones. Copiar esa carpeta es hacer la copia de seguridad.
- Cada proyecto del Estudio es una carpeta con su **project.xml** y la subcarpeta **Audio** con las tomas. Para llevar un proyecto a otro ordenador, copia la carpeta entera.
- Las tomas se guardan solas al terminar de grabar; el resto de cambios, con **Guardar**.
## Para saber más
- Los ajustes del programa van aparte, en %APPDATA%\AudioMasterTool; no hace falta copiarlos para no perder trabajo, pero sí si quieres conservar tus preferencias.
- Los instrumentos de la biblioteca descargable se pueden volver a descargar; tus grabaciones no. Prioriza en las copias lo que no se puede repetir.
- Antes de una sesión larga de edición, duplica la carpeta del proyecto: si algo sale mal (por ejemplo borras una toma y guardas), tendrás el estado anterior.
## Practica
> studio | Crea un proyecto con un nombre claro, graba unos segundos y localiza la carpeta del proyecto y sus tomas en Documentos\AudioMasterTool\Proyectos.
> ayuda:Dónde se guarda todo | Lee en la Ayuda dónde guarda cada cosa el programa.

# Bloque 3 · Componer y arreglar
Una buena producción no salva una canción floja, pero una canción bien arreglada se produce casi sola.

# 3.1 · Tonalidad y acordes
La **tonalidad** es el conjunto de notas en el que se mueve una canción. En una tonalidad mayor hay siete acordes «de la casa» que suenan bien juntos.
## Lo que tienes que saber
- En Do mayor, los acordes de la casa son Do, Rem, Mim, Fa, Sol, Lam y Si disminuido. Se numeran con romanos: **I, ii, iii, IV, V, vi, vii°**.
- El **I** es casa (reposo), el **V** pide volver a casa (tensión) y el **IV** es un paso intermedio. Con I, IV, V y vi se han hecho miles de canciones.
- Cada tonalidad mayor tiene una **relativa menor** con las mismas notas (Do mayor y La menor): sirve para cambiar el color sin salir de la casa.
- El **círculo de quintas** ordena las tonalidades: las vecinas comparten casi todas las notas, por eso modular a una vecina suena natural.
## Cómo se construye un acorde
- Un acorde básico (tríada) apila notas saltando una: en Do mayor, Do-Mi-Sol. Si la distancia de la primera a la segunda es de 4 semitonos, el acorde es **mayor**; si es de 3, **menor**.
- La **séptima** añade otra nota más arriba (Do-Mi-Sol-Si = Do maj7; Sol-Si-Re-Fa = Sol7). Da color jazzístico o más tensión.
- Un acorde con otra nota en el bajo se escribe con barra: **Do/Mi** es Do con Mi en el bajo (una inversión).
## Progresiones que funcionan
- **I - V - vi - IV** (Do - Sol - Lam - Fa): la base de muchísimo pop.
- **vi - IV - I - V** (Lam - Fa - Do - Sol): la misma con otro punto de partida, más melancólica.
- **I - IV - V - I**: rock, folk y country clásicos.
- **ii - V - I** (Rem7 - Sol7 - Do maj7): el motor del jazz.
## En AudioMasterTool
- **Composición** genera progresiones por estilo o con reglas de armonía, te enseña los grados y el color de cada acorde (verde reposo, ámbar se aleja, rojo pide volver) y cómo se toca en guitarra y piano. El **círculo de quintas** muestra la armadura, la escala y los siete acordes de cada tonalidad.
## Para saber más
- En menor, los acordes de la casa (La menor natural) son Lam, Si°, Do, Rem, Mim, Fa y Sol. Es habitual cambiar Mim por **Mi mayor** (de la menor armónica): con él el V vuelve a pedir resolver a la tónica con fuerza.
- Función tonal: los acordes se agrupan por lo que hacen. Tónica (I, vi, iii), subdominante (IV, ii) y dominante (V, vii°). Sustituir un acorde por otro de su misma función cambia el color sin romper el camino de la progresión.
- Las inversiones suavizan el movimiento del bajo: Do - Sol/Si - Lam hace que el bajo baje por grados (Do, Si, La) en vez de saltar.
- El **ritmo armónico** (cada cuánto cambia el acorde) es tan importante como los acordes: el mismo I-V-vi-IV cambiando cada compás o cada dos pulsos da canciones con energía muy distinta.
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
## Estructuras habituales
- **Pop**: intro - estrofa - estribillo - estrofa - estribillo - puente - estribillo - final.
- **Canción con pre-estribillo**: estrofa - pre - estribillo, dos veces, y puente.
- **Electrónica de baile**: intro - subida (build) - drop - parte tranquila (breakdown) - subida - drop - final, en bloques de 8 o 16 compases.
## Contraste
- Que cada parte se distinga: quita instrumentos en las estrofas para que el estribillo crezca. El silencio también arregla.
- La segunda estrofa suele llevar algo más que la primera (un instrumento nuevo, un ritmo más lleno) para que la canción avance.
## En AudioMasterTool
- En el **Estudio**, marca con el bucle cada parte para ensayarla; con **Copiar** y **Pegar** por tramos puedes repetir un estribillo entero en todas las pistas a la vez.
- En la **Caja de ritmos**, un patrón por sección y el modo **Canción** para encadenarlos.
## Para saber más
- Las partes suelen durar 4, 8 o 16 compases porque el oído agrupa en potencias de dos. Romperlo a propósito (una estrofa de 6 compases, un compás de 2/4 suelto antes del estribillo) sorprende, pero úsalo con intención.
- El «gancho» debería aparecer pronto: en el pop actual es frecuente que el estribillo llegue antes del primer minuto.
- Una forma útil de planificar la energía: puntúa del 1 al 10 cada sección y dibuja la curva. Si es plana, falta contraste; si el pico llega al principio, la canción se desinfla.
- Las transiciones (un redoble, un platillo al revés, un corte de un pulso en silencio) avisan al oyente de que algo cambia. Una transición clara hace que el estribillo «entre» aunque no cambie tanto.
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
## Patrones de partida
- **Rock/pop**: bombo en 1 y 3, caja en 2 y 4, charles en corcheas.
- **Four on the floor** (house, disco): bombo en los cuatro tiempos, charles abierto a contratiempo.
- **Medio tiempo** (balada, trap): la caja solo en el 3; el tempo «se siente» a la mitad.
- **Shuffle / blues**: subdivisión en tresillos, con la nota del medio en silencio.
## En AudioMasterTool
- La **Caja de ritmos** tiene 42 ritmos de fábrica con su tempo, golpes normales, acentuados y suaves, swing de 50 a 75 % y cualquier compás. Con **Seguir al estudio** suena sincronizada con el proyecto.
## Para saber más
- Un **groove** humano no es solo swing: el bombo suele ir clavado, la caja un pelo por detrás («laid back») y el charles con fuerzas que suben y bajan. Imita eso con las fuerzas: charles alternando acento y suave, caja siempre fuerte.
- **Notas fantasma**: golpes de caja muy suaves entre los fuertes. Son la diferencia entre un ritmo funk y uno plano.
- Las **síncopas** (golpes en contratiempo) crean empuje: un bombo en la «y» del 2 antes de la caja hace que el compás avance.
- En compases irregulares (7/8, 5/4), agrupa los pulsos en bloques de 2 y 3 (7/8 = 2+2+3) y pon el bombo al inicio de cada grupo: así se entienden.
- El ritmo de la batería y el del bajo deben encajar: el bajo suele reforzar los bombos (lección 3.4).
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
## El bajo
- El bajo une el ritmo y la armonía: suele tocar la fundamental de cada acorde y seguir los golpes del bombo.
- En las estrofas puede limitarse a notas largas; en el estribillo, corcheas o un patrón más movido. Un paso por la nota de al lado justo antes del cambio de acorde da movimiento sin estorbar.
## En AudioMasterTool
- Escribe partes en **pistas MIDI** con el piano roll: es fácil probar a subir una parte de octava o quitar notas.
- **Instrumentos** y la **Biblioteca** te dan pianos, cuerdas, vientos y bajos gratuitos para probar timbres.
## Para saber más
- **Voicings**: la misma armonía con las notas repartidas de otra forma cambia mucho el espacio. Un piano con acordes en el centro del teclado choca con la voz; con la mano izquierda solo en octavas graves y la derecha por encima de la voz, deja sitio.
- Las **contramelodías** funcionan mejor cuando se mueven al revés que la voz: si la voz sube, la contramelodía baja; si la voz hace notas largas, la otra se mueve.
- Doblar una línea en octavas (guitarra y piano tocando lo mismo a una octava) la hace más grande sin enturbiar; doblarla al unísono con timbres muy distintos puede sonar desafinado.
- Un arreglo se puede «restar»: graba o escribe más de lo necesario y quita hasta que lo que quede sea imprescindible.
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
- **Separar pistas** aísla voz, batería, bajo y resto para escucharlos por separado, y **A partitura las marcadas** los transcribe a la vez.
- **Práctica** ralentiza un pasaje sin cambiar el tono.
## Un método
- Haz un mapa de la canción con los segundos de cada parte. Debajo, una fila por instrumento marcando dónde suena. Verás el arreglo de un vistazo.
- Copia la estructura y la densidad para tu siguiente canción, no la melodía: aprender de otros es legítimo; copiar su obra no.
## Para saber más
- Los análisis automáticos se equivocan a veces: el tempo puede salir al doble o a la mitad, y los acordes con mucha distorsión o voces muy fuertes fallan. Contrasta siempre con tu oído y con el instrumento en la mano.
- Escucha en mono y a volumen muy bajo: lo que queda es lo esencial de la mezcla (normalmente voz, bombo, caja y bajo).
- Separar las pistas permite estudiar detalles que antes solo oían los técnicos: cuánto reverb lleva la voz, qué hace el bajo bajo el estribillo, dónde están los coros. Usa el karaoke para cantar o tocar encima y comparar tu toma.
## Practica
> analysis | Analiza una canción que te guste y apunta su tempo, tonalidad y progresión.
> separator | Separa sus pistas y escucha solo la batería y el bajo: así se ve cómo se entienden.

# 3.6 · Melodía y letra
La melodía es lo que la gente tararea. Una buena melodía sobre una progresión sencilla vale más que una progresión brillante sin melodía.
## Lo que tienes que saber
- **Notas del acorde** en los tiempos fuertes y notas de paso entre medias: así la melodía suena «dentro» de la armonía.
- **Repetición con variación**: repite una frase corta (un motivo) y cambia el final la segunda vez. Es lo que hace que una melodía se recuerde.
- **Registro**: el estribillo suele ir más agudo que la estrofa; eso, por sí solo, da energía.
- **Ritmo de la melodía**: frases que empiezan a contratiempo o con silencios suenan más naturales que las que empiezan siempre en el 1.
- **Respiraciones**: deja huecos para respirar y para que los instrumentos respondan.
## La letra
- Que se entienda al cantarla: las sílabas fuertes de las palabras deben caer en los tiempos fuertes de la música.
- Las vocales abiertas (a, o) se cantan mejor en notas largas y agudas que las cerradas (i, u).
- El estribillo resume la idea; las estrofas cuentan los detalles.
## En AudioMasterTool
- Escribe la melodía en **Partituras** o en una pista MIDI del **Estudio** y escúchala sobre la progresión.
- Usa el **Metrónomo** o un bucle de la progresión y canta encima grabando ideas: la mayoría de las buenas melodías salen improvisando.
## Para saber más
- **Contorno**: dibuja la melodía como una línea. Las que tienen un punto culminante claro (la nota más aguda) cerca del final de la frase suelen funcionar.
- **Tensión y resolución**: una nota fuera del acorde en un tiempo fuerte (una apoyatura) que resuelve a la nota del acorde da emoción; es un recurso muy usado en baladas.
- **Rango cómodo**: comprueba la tesitura del cantante antes de fijar la tonalidad. Cambiar la tonalidad uno o dos semitonos puede convertir un estribillo forzado en uno que suena fácil.
- **Prosodia**: si la letra habla de algo que sube («volar», «gritar»), que la melodía suba ahí. Parece ingenuo, pero el oyente lo nota.
## Practica
> compose | Pon una progresión en bucle en Composición y canta encima tres melodías distintas; quédate con la que recuerdes al día siguiente.
> score | Escribe en Partituras la melodía elegida y escúchala con el piano.

# 3.7 · Armonía más allá de lo básico
Con los acordes de la casa se puede escribir casi todo, pero unos pocos recursos más dan color y sorpresa.
## Recursos que funcionan
- **Acordes prestados**: tomar un acorde de la tonalidad paralela menor estando en mayor. En Do mayor, **Fa menor** (iv) o **Si bemol** (bVII) dan un color nostálgico o épico.
- **Dominantes secundarias**: el V de otro acorde. En Do mayor, **La7** lleva con fuerza a Rem (es el V de ii); **Mi7** lleva a Lam.
- **Suspensiones**: cambiar la tercera por la cuarta (sus4) o la segunda (sus2) deja el acorde «en el aire»; resolver luego a la tercera da movimiento.
- **Pedal**: mantener una nota grave mientras cambian los acordes por encima crea tensión creciente.
## Cambiar de tonalidad
- **Modular a una vecina** del círculo de quintas suena natural.
- **Subir un semitono o un tono** el último estribillo es un clásico del pop para dar un empujón final. Prepáralo con el V de la nueva tonalidad.
## En AudioMasterTool
- En **Composición**, el botón derecho sobre un acorde ofrece cambiarlo por otro de la tonalidad, con séptima, suspendido o **prestado del modo contrario**. El **círculo de quintas** te enseña las tonalidades vecinas.
## Para saber más
- **Modos**: la escala mayor empezando en otro grado. Dórico (desde el ii) es un menor con la sexta mayor, muy usado en funk y rock; mixolidio (desde el V) es un mayor con la séptima menor, muy del rock y el blues. Composición tiene todas estas escalas.
- **Sustitución tritonal** (jazz): cambiar un V7 por el acorde de séptima que está a un tritono (Sol7 por Reb7) da un bajo cromático hacia la tónica.
- **Cadencia andaluza**: Lam - Sol - Fa - Mi, con el Mi mayor final. Es el corazón de mucha música española y del flamenco.
- No todo recurso sirve en todos los estilos: un dominante secundario en un tema de trap puede sonar fuera de lugar. Escucha cómo armonizan las canciones del estilo que haces.
## Practica
> compose | En una progresión de Composición, cambia un acorde por uno prestado del modo menor y compara las dos versiones.

# 3.8 · Producir según el estilo
Cada estilo tiene unas convenciones de tempo, instrumentos, sonido y estructura. Conocerlas te ayuda a cumplirlas o a romperlas a propósito.
## Algunas convenciones
- **Pop**: estructura clara, estribillo pronto, voz muy delante y limpia, batería con pegada, 90-120 BPM habitualmente.
- **Rock**: guitarras dobladas a izquierda y derecha, batería con sala, bajo saturado que empasta con las guitarras.
- **Urbano / trap**: medio tiempo (caja en el 3), charles en semicorcheas y tresillos rápidos, bajo 808 largo que hace de bombo y de bajo a la vez, voz con afinación marcada.
- **Electrónica de baile**: bombo en negras, bajo que deja sitio al bombo, estructura de subidas y drops, todo pensado para sonar en un equipo grande.
- **Acústico / cantautor**: pocas pistas, interpretación y sala natural; compresión suave para no perder la dinámica.
## En AudioMasterTool
- La **Caja de ritmos** tiene ritmos de fábrica por estilos; la **Voz fácil** tiene estilos como «Pop moderno», «Trap / urbano» o «Balada»; **Masterizar** tiene estilos de partida por género.
## Para saber más
- El bajo de 808 es una onda casi senoidal con la afinación de la nota: tiene que ir **afinado con la tonalidad** de la canción. Si el bombo y el 808 suenan a la vez, uno de los dos debe ceder (quita graves a uno o hazlos coincidir en la misma nota).
- En rock, doblar la guitarra rítmica (grabar dos tomas distintas y panoramizarlas a izquierda y derecha) suena mucho más ancho que copiar la misma toma a los dos lados, que suena a mono.
- En electrónica, la energía se gestiona quitando y poniendo elementos, no subiendo volumen: un drop impacta porque antes se quitaron el bombo y los graves.
- Elige dos o tres canciones de referencia del estilo y analízalas (lección 3.5) antes de empezar: tempo, tonalidad, instrumentos, estructura y sonoridad final.
## Practica
> drums | Carga en la Caja de ritmos dos ritmos de fábrica de estilos distintos al mismo tempo y escucha cómo cambia la sensación.
> analysis | Analiza una canción de referencia de tu estilo y anota su tempo, tonalidad y sonoridad.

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
- Apunta qué toma salió bien mientras grabas: luego no tendrás que escucharlas todas.
## Orden habitual
- Guía → batería (o caja de ritmos) → bajo → guitarras y teclados → voz principal → coros y adornos. La sección rítmica primero, porque todo lo demás se apoya en ella.
## En AudioMasterTool
- En el **Estudio**: **Nuevo**, fija tempo y compás, añade una pista por cosa que grabes, ármala y graba con **R**. La **Latencia** se compensa sola.
## Para saber más
- Si vas a usar la Caja de ritmos, programa la batería antes de grabar el resto, aunque sea provisional: tocar sobre una batería da mejor groove que tocar sobre un clic.
- Graba la guía con la estructura definitiva. Cambiar la estructura después obliga a mover todas las pistas (se puede hacer con **Quitar tiempo** e **Insertar silencio**, pero mejor evitarlo).
- Prepara la escucha del músico (aunque seas tú): metrónomo a un volumen que se oiga sin molestar, la voz un poco por encima, y nada de efectos que despisten.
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
- Dejar el pad de la interfaz o el limitador interno activados sin saberlo: pueden dejar la señal floja o aplastada.
## En AudioMasterTool
- La pista armada muestra el nivel de entrada y deja una **marca roja** unos segundos si llega al máximo.
## Para saber más
- El ruido de fondo de una buena interfaz está por debajo de -100 dBFS; con picos a -12 dBFS tienes unos 90 dB de distancia, muchísimo más que la diferencia entre la parte más suave y la más fuerte de cualquier canción.
- Los instrumentos con transitorios muy rápidos (caja, percusión, guitarra acústica rasgueada) tienen picos mucho más altos que lo que parece: deja más margen con ellos (picos hacia -10/-12) que con un sintetizador o una guitarra distorsionada (que ya viene comprimida).
- Si cantas con grandes cambios de intensidad (susurros y gritos), ajusta para los gritos y acepta que los susurros queden bajos: se subirán en la mezcla.
## Practica
> studio | Arma una pista, canta o toca la parte más fuerte de tu canción y ajusta la ganancia de la interfaz hasta que los picos queden en esa zona sin marca roja.

# 4.3 · Grabar la voz
La voz es lo que más escucha la gente. Merece la mejor toma posible.
## Colocación
- Un palmo (15-20 cm) entre la boca y el micrófono es un buen punto de partida. Más cerca, más graves y más íntimo; más lejos, más sala.
- Usa un **filtro antipop** (o una media sobre un aro) para frenar las «p» y las «b».
- Mantén siempre la misma distancia durante la toma.
- En notas muy fuertes, el cantante puede apartarse un poco: compensa el exceso de nivel de forma natural.
## La interpretación
- Calienta la voz y bebe agua. Canta de pie si puedes.
- Que el cantante oiga bien en los auriculares: una mezcla cómoda, con un poco de reverb solo en la escucha, mejora la interpretación.
- Graba varias tomas completas y luego elige lo mejor de cada una (lección 4.6). Pero no infinitas: la emoción se pierde en la toma veinte.
## En AudioMasterTool
- La voz se graba en seco; la **Voz fácil** de la pedalera aplica después estilos de afinación, ambiente y carácter, y todo se puede cambiar sin volver a cantar.
## Para saber más
- **Efecto proximidad**: los micrófonos direccionales realzan los graves cuanto más cerca está la fuente. Útil para voces finas; en voces graves, aléjate o quita graves después.
- Apunta el micrófono a la boca pero ligeramente desviado (unos grados hacia la nariz o la barbilla) para reducir los golpes de aire sin perder claridad.
- Un micrófono de condensador capta mucha sala; en una habitación sin tratar, un dinámico a poca distancia puede sonar más profesional.
- **Dobles y coros**: si quieres doblar la voz, graba una segunda toma real cantando exactamente igual; el Doblador la simula, pero la toma real suena más natural. Para coros, cambia ligeramente la distancia o el micrófono para que no suenen idénticos a la principal.
- Graba primero las estrofas, cuando la voz está fresca para lo íntimo, y los estribillos fuertes al final de la sesión, o al revés si el cantante necesita calentar; lo importante es no agotar la voz antes de la parte clave.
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
- Toca con la misma intensidad en todas las tomas que vayas a combinar.
## En AudioMasterTool
- Los presets de **Guitarra** y **Bajo** de la pedalera son buenos puntos de partida. Escucha la entrada con los efectos con el botón de auriculares de la pista; recuerda que se graba en seco.
## Para saber más
- Grabar en directo a la interfaz y «reamplificar» después con efectos es la forma más flexible: puedes cambiar de amplificador cuando la mezcla esté avanzada y sepas qué hace falta.
- Una guitarra distorsionada suena más grande con menos ganancia de la que crees: demasiada saturación comprime y quita definición. Prueba a bajar la ganancia y doblar la toma (lección 3.8).
- Para el bajo, tocar con dedos o con púa cambia mucho el ataque. La púa se oye mejor en mezclas densas de rock; los dedos dan un sonido más redondo para pop y soul.
- Ruidos de cables y zumbidos: aleja la guitarra del monitor y del ordenador, y gira el cuerpo; las pastillas simples captan más zumbido de la red que las dobles (humbuckers).
## Practica
> studio | Graba la guitarra directa, ponle el preset de guitarra que más te guste en la pedalera y prueba después otros presets sobre la misma toma.

# 4.5 · Teclados e instrumentos virtuales
Una pista MIDI no graba sonido: graba qué notas tocaste, cuándo y con qué fuerza. Eso permite corregirlas y cambiar de instrumento sin volver a tocar.
## Lo que tienes que saber
- Graba la parte en una pista MIDI y elige después su sonido: el sintetizador incluido, la batería, un SFZ, un SoundFont o un plugin VST3.
- **Cuantizar** lleva las notas a la rejilla. Al 100 % todo queda exacto y puede sonar robótico; al 50 % se corrige a medias y se conserva el toque humano.
- Revisa la **fuerza** de las notas en el piano roll: las variaciones de fuerza son la expresión.
- Si no tocas teclado, puedes escribir las notas con el lápiz del piano roll.
## En AudioMasterTool
- **Pista → Pista MIDI**, elige el sonido en el engranaje, arma y graba. Doble clic en la toma abre el **piano roll**: **Q** cuantiza, las flechas transponen y la franja de abajo cambia la fuerza.
- El pedal de sostenido se convierte en notas más largas al grabar.
## Para saber más
- Cuantiza a la figura más pequeña que hayas tocado: si cuantizas a negras una parte con corcheas, las notas se amontonan en el sitio equivocado.
- Muchas piezas suenan mejor sin cuantizar la mano izquierda (o el bajo) y cuantizando solo lo que se nota desplazado.
- Las cuerdas y los vientos virtuales suenan más reales si escribes como tocaría un músico: notas con principio y final que se solapan un poco (ligado), respiraciones en los vientos y cambios de fuerza a lo largo de la frase.
- Para la batería escrita a mano, varía las fuerzas (lección 3.3) y no pongas en la misma posición exacta golpes que un batería no podría hacer a la vez (tres platos y dos toms con dos manos).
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
## En AudioMasterTool
- Botón derecho sobre el trozo → **Elegir toma para este trozo**: suena la pasada elegida en ese trozo, en todo el bucle o entera.
## Para saber más
- Corta en las respiraciones o justo antes de una consonante fuerte (una «t», una «p»): ahí los empalmes no se notan.
- Cuidado con mezclar tomas con distinta intensidad o distancia al micrófono: aunque cada frase sea buena, el conjunto suena «a parches».
- Tres o cuatro tomas completas suelen bastar. Si después de seis no sale, el problema suele ser la preparación (la parte no está ensayada o la tonalidad no le va al cantante), no la toma.
## Practica
> studio | Graba tres pasadas de una estrofa y monta la mejor eligiendo toma en cada trozo.
> ayuda:Estudio | Repasa en la Ayuda el apartado «Elegir la mejor toma (comping)».

# 4.7 · La batería: programarla o grabarla
La batería define el sonido y la energía de casi cualquier canción moderna. En casa lo más práctico es programarla; grabarla bien exige sala y muchos micrófonos.
## Programarla para que suene humana
- Empieza por un patrón sencillo de fábrica y modifícalo: es más rápido que partir de cero.
- **Fuerzas**: charles alternando fuerte y suave, caja siempre fuerte, notas fantasma suaves.
- **Variaciones**: un patrón distinto cada 4 u 8 compases, redobles antes de cada sección, platillo en el primer tiempo del estribillo.
- **Swing**: un 52-58 % basta para quitar rigidez en muchos estilos.
## Si la grabas
- Con pocos micrófonos: uno de bombo, uno de caja y un par por encima (overheads) dan una batería creíble. Los overheads son la base; los demás refuerzan.
- Afina los parches antes; ningún ecualizador arregla una caja desafinada.
## En AudioMasterTool
- La **Caja de ritmos** tiene 16 patrones por canción, modo canción, swing y kits (sintetizados o de la biblioteca). Con una pista **Caja de ritmos** en el Estudio se graba alineada, o con **Al estudio** se añade como pista.
- En una pista MIDI con la batería incluida (o una de la biblioteca) puedes escribir la batería nota a nota en el piano roll, con los nombres de cada pieza.
## Para saber más
- Los kits de la biblioteca (Big Rusty Drums, Muldjord Kit y otros) se cargan como instrumento de la Caja de ritmos o de una pista MIDI; usan las notas General MIDI (36 bombo, 38 caja, 42 charles...).
- En una batería grabada, la fase entre micrófonos importa: si el bombo pierde cuerpo al subir los overheads, prueba a invertir la polaridad de un micrófono (lección 1.5).
- Para mezclas de rock, mucho del «tamaño» de la batería sale de la sala. Con una batería programada, una Reverb corta en la caja ayuda a crear esa sensación.
## Practica
> drums | Carga un ritmo de fábrica, cambia las fuerzas del charles para que alterne fuerte y suave y añade un redoble en el último compás.
> studio | Lleva la batería al Estudio con Al estudio y graba encima un bajo.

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
## En AudioMasterTool
- En el **Estudio**: arrastra los bordes de la toma para recortar, **S** para dividir, las asas ámbar de arriba para los fundidos y botón derecho → **Volumen de la toma** para bajar un trozo (por ejemplo una respiración que has separado).
- En el **Editor de audio**: selecciona el ruido, **Quitar ruido... → Aprender el ruido de la selección**, y aplícalo al resto.
## Para saber más
- Un chasquido en un corte aparece cuando la onda salta de golpe de un valor a otro. Un fundido de pocos milisegundos (2-10 ms) lo elimina sin que se note el fundido.
- La reducción de ruido es un compromiso: cuanta más reducción, más se nota en el sonido («a agua», metálico). Mejor quitar 6-10 dB de ruido y que no se note que 20 dB y estropear la voz.
- Una puerta de ruido con el umbral demasiado alto se come el final de las notas y los principios suaves. Ajusta el umbral escuchando las colas, y usa un cierre (release) suficiente (100-200 ms en voz) para que no corte de golpe.
- Limpiar silencios a mano (dividir y borrar) es más lento que una puerta, pero nunca se equivoca: en voces principales suele merecer la pena.
## Practica
> editor | Abre una toma con ruido de fondo en el Editor de audio, aprende el ruido en un silencio y quítalo. Compara antes y después.

# 5.2 · Ajustar el tiempo
Una toma un poco adelantada o retrasada respecto al resto quita pegada a la canción.
## Lo que se hace
- Mueve las tomas con la **rejilla** activada para que encajen en el compás. Con Mayús se mueven libres para ajustes finos.
- Divide una toma donde una frase entra tarde y mueve solo esa frase.
- En las pistas MIDI, **cuantiza** (lección 4.5).
- No lo cuadres todo a la perfección: el pequeño desajuste humano es parte del estilo. Corrige lo que se nota.
## Cómo saber qué está desplazado
- Escucha la pista sola con el metrónomo: los golpes que no coinciden se oyen como «flam» (dos golpes casi juntos).
- Haz zoom en la onda: los ataques (el principio de cada nota) deberían caer sobre las líneas de la rejilla o muy cerca.
## En AudioMasterTool
- En el **Estudio**, elige en **Rejilla** si las tomas se ajustan al compás, al tiempo o a medio o cuarto de tiempo; **Mayús** mueve sin rejilla.
## Para saber más
- Desplazamientos de menos de 10 ms rara vez se notan como «fuera de tiempo»; entre 10 y 30 ms empiezan a sentirse como que la parte va «delante» o «detrás»; más de 30 ms suele sonar a error.
- Al mover un trozo de una toma, deja un pequeño fundido en los dos cortes y comprueba que no queda un hueco ni un solapamiento audible.
- Las partes que van «detrás» del tiempo de forma constante (algo muy habitual en el bajo y la voz de soul o hip hop) son estilo, no error. Corrige solo los golpes que se salen de ese carácter.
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
## En AudioMasterTool
- **Voz fácil** en la pedalera: estilo, tonalidad (o detectarla en la toma) y cuánto se nota.
- **Afinar a mano** (botón derecho sobre la toma): las notas cantadas sobre una rejilla de semitonos, con colores según lo afinadas que estén. Se arrastran, se llevan al semitono más cercano o se aplana el vibrato, y se crea una toma nueva sin tocar el original.
## Para saber más
- **Velocidad** del afinador automático: es el tiempo que tarda en llevar la voz a la nota. Con 20-40 ms la corrección se nota en las notas largas pero respeta los adornos; con más de 100 ms solo corrige notas sostenidas y desafinadas de forma constante.
- El vibrato natural oscila unos ±20-50 cents de 5 a 7 veces por segundo; un afinador rápido lo «aplasta». Si quieres afinar sin perder el vibrato, usa Afinar a mano y no apliques el aplanado.
- **Deslizamientos**: al empezar una nota, muchos cantantes «entran» desde abajo. Ese gesto es expresivo; si la corrección lo elimina, la voz suena artificial. A mano puedes corregir solo el centro de la nota.
- **Formante**: cambiar la altura sin corregir el formante hace que la voz suene a ardilla (hacia arriba) o a monstruo (hacia abajo). El afinador conserva el timbre al corregir; el mando Formante sirve para cambiarlo a propósito.
- Detectar la tonalidad en la toma funciona mejor con frases largas. Si la canción cambia de tonalidad, ponla a mano en cada tramo o usa la escala cromática.
## Practica
> studio | Abre «Voz fácil» en la pedalera de tu voz y prueba un estilo natural y otro de efecto.
> ayuda:Voz: afinación y efectos | Lee cómo se usa «Afinar a mano» para corregir solo las notas que fallan.

# 5.4 · Encajar la sección rítmica
Batería y bajo bien encajados son la base de una mezcla con pegada. Si no van juntos, ningún compresor lo arregla.
## Lo que tienes que saber
- El bajo debería atacar casi a la vez que el bombo cuando tocan juntos. Unos pocos milisegundos de diferencia ya «ablandan» el golpe.
- Si el bajo va un poco por detrás de forma constante, puede ser estilo; si va unas veces delante y otras detrás, es un problema.
- Las notas largas del bajo que se solapan con la nota siguiente embarran los graves: córtalas un poco antes del siguiente golpe.
## Cómo se hace
- Divide la toma de bajo en las notas que se van y llévalas a la rejilla, o muévelas a mano mirando el ataque del bombo.
- Si el bajo es MIDI, cuantízalo y ajusta la duración de las notas en el piano roll para que no se pisen.
- Revisa los finales de frase: que bajo y batería paren a la vez.
## En AudioMasterTool
- En el **Estudio**, la **Rejilla** y **S** para dividir; en el piano roll, cuantizar con **Q** y alargar o acortar notas arrastrando su borde.
## Para saber más
- Una prueba sencilla: escucha solo el bombo y el bajo a volumen bajo. Si suenan como un solo instrumento, están encajados.
- En estilos con 808, el bajo y el bombo pueden ser la misma nota: muchas producciones afinan el bombo a la tónica para que no choquen.
- Cuidado con cuantizar el bajo al 100 % si la batería es una toma real: quedará más «recto» que la batería y se notará. Encaja el bajo con la batería, no con la rejilla.
## Practica
> studio | Graba o escribe un bajo sobre la batería, escucha solo los dos y ajusta las notas que no coinciden con el bombo.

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
- El Estudio aún no tiene automatización (mover mandos solos a lo largo de la canción) ni envíos a un bus de efectos. Para cambiar el volumen de un tramo, **divide la toma** y usa **Volumen de la toma**; para la reverb, ponla en la pedalera de cada pista con la misma configuración. La lección 6.9 explica más técnicas.
## Trabaja por partes
- Empieza por la sección más densa (normalmente el último estribillo): si ahí cabe todo, el resto será fácil.
- Escucha las pistas solas lo justo: las decisiones se toman con toda la mezcla sonando.
## Para saber más
- Pon un límite de tiempo a cada fase (por ejemplo 30 minutos para niveles). La mayoría de los cambios importantes se deciden pronto; lo demás son retoques.
- Guarda una versión exportada al final de cada sesión con un nombre que la describa. Comparar mañana la versión de hoy con la de ayer es la mejor forma de saber si has mejorado.
- Si una mezcla «no sale», casi siempre es un problema de arreglo (demasiadas cosas en la misma zona) o de grabación. Vuelve un paso atrás antes de añadir más efectos.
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
## En AudioMasterTool
- Cada pista del Estudio tiene volumen y panorama; **M** y **S** para silenciar o escuchar sola. El medidor del máster muestra la sonoridad mientras suena.
## Para saber más
- Una forma de empezar: todos los faders abajo, sube la voz hasta un nivel cómodo, luego la batería y el bajo alrededor de ella, y después el resto «hasta que se oiga lo justo».
- Comprueba el equilibrio a volumen muy bajo: lo que desaparece está demasiado bajo; lo que se sigue oyendo por encima de la voz, demasiado alto.
- Los picos del máster antes de masterizar suelen dejarse entre -6 y -3 dBFS. No hace falta más precisión: lo importante es que no saturen y que no haya limitador en el máster.
- El panorama en extremos (todo a la izquierda o todo a la derecha) suena muy abierto en auriculares pero en altavoces puede parecer que el instrumento «se despega». Prueba posiciones intermedias.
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
## El ecualizador de la pedalera
- Tres bandas: **Graves** (estantería en 110 Hz), **Medios** (campana con su frecuencia de 200 Hz a 5 kHz) y **Agudos** (estantería en 7 kHz), cada una de -15 a +15 dB, y **Salida**.
- Para tareas más precisas, el **Ecualizador** del modo avanzado de **Masterizar** tiene 4 bandas paramétricas con frecuencia, ganancia y Q.
## Puntos de partida orientativos
- **Voz**: quitar algo de graves; si suena nasal, bajar un poco alrededor de 800 Hz-1 kHz; presencia con cuidado en 2-4 kHz.
- **Guitarra acústica**: quitar graves para dejar sitio al bajo; si «retumba», bajar en 200-300 Hz.
- **Bombo**: el cuerpo en 50-100 Hz y el golpe en 2-4 kHz; quitar algo en 300-500 Hz si suena a «cartón».
## Para saber más
- Un ecualizador cambia también la fase cerca de las frecuencias que toca. No suele importar en pistas sueltas, pero es una razón más para no apilar muchas correcciones grandes.
- Corte grande y estrecho para quitar un problema concreto (un zumbido, una resonancia); subida suave y ancha para dar carácter. Las subidas estrechas suenan artificiales.
- Si subes una banda, el volumen general sube y la pista parece «mejor» solo por eso: compensa con la Salida para comparar a igual nivel.
- Más de 6 dB de corrección en una pista suele indicar un problema de grabación o de arreglo. Pregúntate si el sonido es el adecuado antes de forzarlo.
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
## Otros puntos de partida
- **Bajo**: ratio 4:1, ataque 10-30 ms, suelta 100-200 ms; iguala las notas sin quitarles el golpe.
- **Batería programada o caja**: ataque largo (20-30 ms) para dejar pasar el golpe y dar pegada.
- **Guitarra acústica**: ratio 2-3:1, reducción ligera; mantiene el rasgueo parejo.
## Errores típicos
- Comprimir por costumbre. Si una pista ya es pareja, no lo necesita.
- Comparar sin igualar el volumen: el compresor con ganancia parece «mejor» solo porque suena más fuerte.
## Para saber más
- La ratio dice cuánto entra por cada decibelio que sale por encima del umbral: con 4:1, si la señal pasa 8 dB del umbral, a la salida pasa solo 2 dB (6 dB de reducción).
- Ataques muy cortos (menos de 1-2 ms) recortan el principio de cada nota y pueden sonar planos o distorsionados en graves; suelta muy corta hace que el volumen «bombee».
- Dos compresores suaves seguidos (cada uno reduciendo 2-3 dB) suenan más naturales que uno solo reduciendo 6 dB.
- **Compresión en paralelo** (mezclar la señal sin comprimir con una muy comprimida) da cuerpo sin perder los golpes. El Estudio aún no tiene envíos, pero puedes hacerla duplicando la toma en otra pista, comprimiendo mucho la copia y mezclándola por debajo de la original.
- El limitador es un compresor muy rápido y de ratio infinita: no deja pasar nada por encima del techo. Se usa al final de la cadena del máster, no para dar carácter.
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
## En AudioMasterTool
- **Reverb** con Sala, Brillo, Anchura y Mezcla; **Delay** con Tiempo (20 a 2000 ms), Repeticiones, Tono, Mezcla y Ping-pong. Los presets de voz de **Ambiente** (habitación, balada, eco, slapback, estadio...) son buenos puntos de partida.
## Para saber más
- Una reverb con poco **brillo** se aleja más que una brillante: los agudos se pierden con la distancia en una sala real.
- En la voz, una reverb que empieza un poco tarde respecto a la voz (predelay) la mantiene delante. Sin control de predelay, un truco es combinar un delay corto (20-40 ms) con poca reverb.
- Para que el delay no emborrone la voz, reduce su Tono (más oscuro) y baja la Mezcla: se siente más que se oye.
- Al no haber envíos, pon la misma reverb (mismo preset) en las pistas que quieras situar en el mismo espacio y varía solo la Mezcla: así suena coherente.
- Las reverbs largas en graves embarran: pon la reverb en pistas sin graves o quítale graves a la pista antes.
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
## Para saber más
- La inteligibilidad vive sobre todo en las consonantes (2-5 kHz). Una voz con muchos graves y poca presencia suena «grande» pero no se entiende.
- Si la voz sube y baja de volumen dentro de una frase, el compresor solo no basta: divide la toma y ajusta el **Volumen de la toma** en las palabras que se pierden. Es lo que los técnicos hacen con la automatización.
- El **De-esser** se ajusta con **Solo eses** encendido: escucha qué está quitando y bájalo hasta que las eses dejen de molestar sin sonar a ceceo.
- Coros: si están en la misma nota que la principal, bájalos más y quítales graves para que no compitan; si son armonías, pueden ir algo más altos.
## Practica
> studio | Aplica a tu voz la cadena típica con los pedales de la pedalera y escucha la letra con la mezcla a volumen bajo: debería entenderse.

# 6.7 · Escuchar con perspectiva
Tras horas mezclando, el oído se adapta y ya no juzga bien.
## Hábitos
- Compara cada poco con tus referencias, a la misma sonoridad.
- Escucha a volumen bajo: si a volumen bajo se entiende todo, está equilibrada.
- Exporta y escucha en el móvil, el coche y otros auriculares. Apunta lo que falla y vuelve.
- Descansa: lo que parecía perfecto a las dos de la madrugada no lo es por la mañana.
## Para saber más
- Haz una lista de comprobación final: ¿se entiende la letra?, ¿el bombo y el bajo se oyen en el móvil?, ¿algo chilla a volumen alto?, ¿suena bien en mono?, ¿hay saturación o ruidos en los cortes?
- Pide a alguien que escuche sin decirle qué has cambiado: lo primero que comente suele ser lo más evidente.
- Escuchar la mezcla una vez de principio a fin sin parar (como un oyente) detecta problemas de estructura y energía que no se notan trabajando por trozos.
## Practica
> studio | Exporta tu mezcla a MP3 y escúchala en tres sitios distintos. Haz una lista de tres cosas que cambiar.

# 6.8 · Los graves: bombo y bajo
Los graves son lo más difícil de mezclar en casa: las habitaciones engañan y los altavoces pequeños no los reproducen. Son también lo que da peso a la canción.
## Lo que tienes que saber
- Decide quién manda en los subgraves: el bombo o el bajo. Si los dos llenan la misma zona a la vez, el resultado es un graves borroso.
- Lo habitual: el bombo con su punto más grave por debajo (50-70 Hz) y el bajo algo por encima (80-120 Hz), o al revés según el estilo. Quita en cada uno un poco de donde manda el otro.
- Los graves siempre en el **centro**.
- Comprueba los graves en auriculares y en un altavoz pequeño: en el pequeño deben oírse sus armónicos (el bajo debería seguir oyéndose como notas).
## En AudioMasterTool
- **Ecualizador** en el bajo y en el bombo para repartir la zona; **Compresor** en el bajo para igualar las notas.
- En **Masterizar**, **Graves mono** asegura que lo que está por debajo de la frecuencia elegida va al centro.
- **Analizar** una referencia de tu estilo y escucharla en los mismos auriculares te da una idea de cuántos graves «caben».
## Para saber más
- Si el bajo se pierde en altavoces pequeños, no subas los graves: realza un poco sus armónicos (alrededor de 700 Hz-1,5 kHz) o añade algo de saturación (Overdrive con poco drive) para generarlos.
- Las notas graves de un bajo afinado no suenan todas igual de fuertes en una habitación (lección 2.2). Antes de comprimir mucho, comprueba en auriculares si la nota que «salta» lo hace de verdad.
- En mezclas con 808, el «golpe» lo da el principio del 808 o un bombo corto encima; el cuerpo, la nota larga. Corta el 808 antes de la siguiente nota para que los graves no se amontonen.
- Quitar subgraves inútiles (por debajo de 30-40 Hz) en pistas que no los necesitan libera margen en el máster y deja el bombo más limpio.
## Practica
> studio | Escucha solo el bombo y el bajo, decide quién manda en los subgraves y quita un poco de esa zona al otro con un Ecualizador.

# 6.9 · Movimiento en la mezcla
Una mezcla estática suena plana. En los programas grandes se usa la automatización; en AudioMasterTool se consigue con otras herramientas.
## Técnicas
- **Volumen por tramos**: divide la toma en el punto donde quieres que suba o baje y cambia el **Volumen de la toma** de ese trozo (de +6 a -12 dB). Con **fundidos** cortos en los cortes no se nota el paso.
- **Fundidos largos**: un fundido de entrada de varios compases hace que un instrumento «aparezca» poco a poco; uno de salida al final de una sección lo retira.
- **Cambiar de pedalera por sección**: duplica la pista, pon en la copia otra pedalera (más reverb, más distorsión) y reparte los trozos: las estrofas en una pista y los estribillos en la otra.
- **Arreglo**: añadir o quitar instrumentos es la forma más clara de mover la energía (lección 3.2).
## En AudioMasterTool
- En el **Estudio**: **S** para dividir, botón derecho → **Volumen de la toma** y **Fundidos**, y las asas ámbar para ajustar los fundidos a mano.
## Para saber más
- Los técnicos «cabalgan» la voz: suben o bajan palabras sueltas unos pocos dB para que todas se entiendan. Dividir la toma en las palabras que se pierden y subirlas 1-3 dB tiene el mismo efecto.
- Subir un par de decibelios el último estribillo (o sumarle un instrumento) da sensación de final sin tocar el máster.
- Para un efecto en un solo tramo (por ejemplo más eco en la última palabra de una frase), exporta la pista en solo, ábrela en el Editor de audio, aplica el efecto solo a esa selección y vuelve a importarla desde el principio de la canción, en lugar de la original.
## Practica
> studio | Divide la voz en el estribillo y súbela 2 dB solo ahí, con fundidos cortos en los cortes. Compara con la versión sin cambios.

# 6.10 · Grupos y pistas combinadas (stems)
Procesar varias pistas juntas (todas las voces, toda la batería) da cohesión. El Estudio todavía no tiene buses, pero se puede conseguir con exportaciones parciales.
## Lo que tienes que saber
- Un **stem** es la suma de un grupo de pistas en un solo archivo: batería, voces, instrumentos...
- Procesar un grupo con un compresor suave lo «pega»; ponerle una reverb común lo sitúa en el mismo espacio.
- Los stems también sirven para entregar tu canción a otra persona (para mezclar, masterizar o hacer un remix) o para tocar en directo con pistas.
## Cómo hacerlo en AudioMasterTool
- Pon en **solo** (S) las pistas del grupo y **exporta**: el archivo contiene solo lo que suena. Repite con cada grupo.
- Para sacar **cada pista en su archivo** de una vez: *Exportar → Pistas por separado*. Todas empiezan en el 0 y duran lo mismo.
- En un proyecto nuevo (o en el mismo, silenciando las originales), **importa** cada stem a una pista arrastrando el archivo y pon en ella la pedalera del grupo.
## Para saber más
- Exporta los stems sin normalizar y sin limitador en el máster, todos desde el principio de la canción: así, al importarlos, quedan alineados.
- Si sumas todos los stems, deberías obtener la mezcla completa. Si suena distinta, algún efecto del máster o alguna pista se quedó fuera.
- Comprimir el grupo de batería con un ataque lento y poca reducción (2-3 dB) es de las técnicas más usadas para dar pegada sin perder naturalidad.
## Practica
> studio | Exporta tu batería como stem (solo en sus pistas), impórtala en una pista nueva y ponle un compresor suave. Compara con las pistas sueltas.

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
- Deja unos segundos de silencio al principio y al final, y que la cola de reverb del final no se corte.
## Para saber más
- Masterizar tu propia mezcla tiene un riesgo: oyes lo mismo que al mezclar. Deja pasar al menos un día y escucha en otros sistemas antes de empezar.
- Si en Masterizar te ves subiendo mucho una banda (por ejemplo los graves 4 dB), es señal de que la mezcla necesita ese cambio en origen, en una pista concreta.
- Masterizar no es «subir el volumen»: el limitador sube la sonoridad a costa de los picos. Pasado cierto punto, la canción pierde pegada aunque suene más fuerte.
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
## La cadena, en orden
- **Paso alto** (quita subgraves inútiles) → **Graves, Barro, Presencia y Aire** (ecualización suave) → **igualar a referencia** → **multibanda** → **pegamento** (compresor de toda la mezcla) → **calidez** (saturación) → **anchura y graves mono** → **limitador**.
## Para saber más
- El **modo avanzado** da acceso a todos los parámetros: ecualizador paramétrico de 4 bandas, cruces y umbrales del multibanda, ataque y suelta del compresor de bus, anticipación del limitador. **Partir del modo sencillo** copia lo que el sencillo hizo para esta canción: buen punto de partida para afinar.
- El **multibanda** actúa solo sobre lo que sobresale en cada zona: útil para controlar un bajo que salta en algunas notas o unos platos que molestan en el estribillo, sin tocar el resto.
- El **PLR** (pico menos sonoridad) del informe te dice cuánto espacio queda para los golpes: por debajo de 8 dB la mezcla empieza a sonar aplastada en la mayoría de estilos acústicos; la música electrónica muy fuerte puede estar más baja a propósito.
- Igualar a una referencia corrige el tono medio (como un ecualizador automático), no la sonoridad ni la dinámica. Elige una referencia con un arreglo parecido: igualar una balada de piano a un tema de rock la estropea.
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
## Para saber más
- Los objetivos de las plataformas cambian con el tiempo y no siempre son públicos con detalle; trátalos como referencias aproximadas y comprueba la información actual de cada una si necesitas precisión.
- Para pódcast, además de -16 LUFS, cuenta la voz: que la diferencia entre la parte más suave y la más fuerte no sea enorme (comprime la voz antes) para que se entienda en el coche o con ruido.
- Si vas a publicar en vídeo, la sonoridad final la puede cambiar la plataforma de vídeo; exporta tu máster de audio con el objetivo de streaming y deja que el vídeo lo use tal cual.
- -1 dBTP es lo habitual; para canciones muy fuertes (por encima de -10 LUFS) algunos técnicos dejan -1,5 o -2 dBTP, porque los códecs generan más picos cuanto más densa es la señal.
## Practica
> mastering | Exporta tu canción a -14 LUFS y a -9 LUFS y compáralas con «Igualar volumen al comparar». ¿Cuál tiene más pegada?

# 7.4 · Masterizar un disco o un EP
Cuando publicas varias canciones juntas, además de que cada una suene bien, tienen que sonar como un conjunto.
## Lo que tienes que saber
- La sonoridad no tiene que ser idéntica en todas: una balada puede quedar 1-2 LU por debajo de un tema rápido y sonar natural en el orden del disco.
- El tono general debe ser coherente: si una canción suena mucho más brillante que las demás, se notará al pasar de una a otra.
- El orden de las canciones importa: piensa en la energía del conjunto, como en la estructura de una canción.
## En AudioMasterTool
- **Lote...** en Masterizar aplica los mismos ajustes a varias canciones, cada una hasta la sonoridad pedida; con referencia, cada una se iguala a ella. Al terminar ves la sonoridad y el pico de cada una.
- Después escucha los finales y principios seguidos (el último medio minuto de una y el primero de la siguiente) para comprobar que encajan.
## Para saber más
- Un lote es un punto de partida: si una canción se aparta del resto, masterízala sola con ajustes propios y compárala con las demás a igual volumen.
- Guarda tus ajustes con **Guardar preset** para usarlos en el lote y en futuras canciones del mismo proyecto (van a *Documentos\AudioMasterTool\Presets de máster*).
- Etiqueta todos los archivos del disco igual (álbum, artista, año, número de pista y total) antes de distribuirlos (lección 8.2).
## Practica
> mastering | Masteriza con Lote... tres de tus canciones y escúchalas seguidas: anota cuál se aparta en tono o volumen.

# Bloque 8 · Publicar
Tu canción está terminada. Falta que llegue a la gente con la mejor calidad y sin problemas legales.

# 8.1 · Exportar los archivos finales
Guarda siempre una versión de máxima calidad y saca de ella las demás.
## Lo que conviene tener
- **Máster en WAV de 24 bits**: el archivo bueno, el que se sube a las distribuidoras que lo admiten.
- **WAV de 16 bits con tramado**: para CD y para las distribuidoras que lo piden así.
- **MP3 de 320 kbps**: para compartir y escuchar en cualquier sitio.
- Guarda también el proyecto del Estudio y las pistas: quizá quieras remezclar o hacer una versión instrumental.
## Versiones útiles
- **Instrumental** y **a capela**: sirven para vídeos, directos, remezclas o licencias. Se sacan silenciando la voz o dejando solo la voz y exportando.
- **Versión corta** (radio edit): si la canción es larga, una versión de 3-3,5 minutos con la intro recortada.
## Para saber más
- Comprueba el archivo final de principio a fin antes de enviarlo: un clic en un corte, un final cortado o un silencio al principio de varios segundos son errores frecuentes.
- Nombra los archivos con artista, título y versión («Artista - Cancion (instrumental).wav»): evita confusiones al enviarlos.
- Guarda junto al máster una nota con la sonoridad, el pico real, el tempo y la tonalidad: te la pedirán más de una vez.
## Practica
> converter | Saca un MP3 de 320 kbps de tu máster con el Conversor.

# 8.2 · Etiquetas y carátula
Las etiquetas (metadatos) dicen qué es el archivo: título, artista, álbum, año, número de pista, género y carátula.
## Lo que tienes que saber
- Cuando subes a una distribuidora, los datos se escriben en su formulario; las etiquetas sirven para los archivos que compartes directamente (MP3, FLAC).
- La carátula: cuadrada y grande. Las distribuidoras suelen pedir unas dimensiones mínimas (a menudo 3000 × 3000 píxeles); mira los requisitos de la tuya.
- Escribe los nombres siempre igual (mayúsculas, tildes, «feat.»): así tus canciones aparecen juntas.
## En AudioMasterTool
- **Etiquetas** edita varios archivos a la vez, numera pistas, rellena datos desde el nombre del archivo y renombra archivos desde las etiquetas. El Conversor conserva las etiquetas al cambiar de formato.
## Para saber más
- Las distribuidoras suelen rechazar carátulas con logotipos de plataformas, direcciones web, texto borroso o imágenes que no son tuyas. Lee sus normas antes de diseñarla.
- El campo **compositor** y la letra se pueden guardar en el archivo; algunas plataformas y reproductores los muestran.
- Para MP3, el programa guarda ID3v2.3, que leen el Explorador de Windows, los coches y los móviles antiguos.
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
## Para saber más
- Hay dos derechos distintos en una canción grabada: el de la **obra** (letra y música, de los autores) y el de la **grabación** (de quien la produjo y la paga, el «máster»). Al autoproducirte sueles tener los dos.
- Si colaboras con otras personas, dejad por escrito antes de publicar qué parte corresponde a cada uno. Evita problemas cuando la canción empiece a generar ingresos.
- Las licencias Creative Commons tienen variantes: BY (citar al autor), SA (compartir igual), NC (no comercial), ND (sin obras derivadas). Una muestra NC no se puede usar en música que vendas.
- Esto es una guía general, no asesoramiento legal: para dudas concretas, consulta a tu entidad de gestión o a un profesional.
## Practica
> content | Revisa en la Biblioteca la licencia de los instrumentos que has usado.

# 8.4 · Subir tu música
Para estar en Spotify, Apple Music, Amazon y compañía se pasa por una **distribuidora** digital (por ejemplo DistroKid, CD Baby o TuneCore; hay muchas, con precios y condiciones distintas).
## Lo que tienes que saber
- La distribuidora te pide el archivo, la carátula y los datos, y lo envía a las plataformas. Suele asignar el **ISRC**, el código que identifica cada grabación.
- Sube con tiempo: varias semanas antes de la fecha de salida te dan margen para preparar la promoción y, en algunas plataformas, para proponer la canción a listas.
- También puedes publicar directamente en plataformas como Bandcamp, SoundCloud o YouTube.
- Promociona con fragmentos cortos en redes y con un vídeo sencillo: la gente llega a la canción por ahí.
## Para saber más
- Compara las condiciones de las distribuidoras antes de elegir: cuota anual o por lanzamiento, porcentaje que se quedan, qué pasa con tus canciones si dejas de pagar y qué servicios incluyen.
- Revisa los datos antes de enviar: un error en el nombre del artista o en el título es lento de corregir una vez publicado.
- Los ingresos por reproducción son pequeños por cada escucha. Para la mayoría de los músicos independientes la música grabada es también una forma de llegar a conciertos, encargos o seguidores.
## Practica
> tags | Prepara los datos de tu lanzamiento (título, artista, año, carátula) y elige una fecha de salida con varias semanas de margen.

# 8.5 · Plan de lanzamiento
Publicar sin plan hace que una buena canción pase desapercibida. Un plan sencillo multiplica las escuchas de la primera semana.
## Un calendario orientativo
- **4-6 semanas antes**: máster terminado, carátula, datos y subida a la distribuidora.
- **2-4 semanas antes**: contenido corto preparado (fragmentos del estribillo, cómo se hizo la canción, un vídeo sencillo), y si tu distribuidora lo permite, propuesta a listas editoriales.
- **Semana de salida**: publicar el contenido, avisar a tu gente directamente (mensajes personales funcionan mejor que una publicación general).
- **Después**: seguir publicando contenido de la canción unas semanas; una versión acústica o en directo la mantiene viva.
## En AudioMasterTool
- **Separar pistas** y el **Editor de audio** sirven para preparar fragmentos (solo voz, instrumental) para redes; **Descargas** saca el audio de un vídeo de tu equipo, y el **Conversor** pasa tus archivos al formato que pida cada red.
## Para saber más
- Publicar canciones sueltas con regularidad (por ejemplo cada 6-8 semanas) suele funcionar mejor para un artista que empieza que un disco entero de golpe.
- Mide qué funcionó: las plataformas para artistas muestran de dónde llegan las escuchas. Repite lo que funcione en el siguiente lanzamiento.
- Usa solo pistas y fragmentos de tu propia canción en las redes: el material de otros puede bloquear tus publicaciones.
## Practica
> separator | Separa tu propia canción y prepara un fragmento de 15 segundos solo con la voz del estribillo para compartirlo.

# Bloque 9 · Más allá
Con lo aprendido puedes producir tus canciones de principio a fin. Estas lecciones abren otras puertas.

# 9.1 · Pinchar y tocar en directo
Mezclar canciones en directo enseña mucho sobre energía, estructura y sonoridad.
## Lo que tienes que saber
- Un DJ ordena canciones para llevar la energía de una sala: tempos y tonalidades compatibles, entradas en el compás, transiciones limpias.
- La **Mesa de DJ** analiza tempo y tonalidad, marca en verde lo que encaja (rueda Camelot) y puede mezclar sola para que veas cómo se hace.
- Grabar tus sesiones y escucharlas después es la mejor forma de mejorar.
## Mezclar a mano
- Prepara la entrada: busca el primer pulso de un compás con sonido de la canción siguiente y marca ahí el **CUE**.
- Iguala el tempo (con **SYNC** o a mano con el fader de tempo) y lanza la canción en el primer pulso de un compás de la que suena.
- Cambia los graves: baja los graves de la que entra y, en un cambio de frase, intercámbialos con los de la que sale. Dos bombos con graves a la vez suenan mal.
## Para saber más
- Las canciones de baile se organizan en frases de 8, 16 o 32 compases. Mezclar para que los cambios de frase coincidan hace que la transición suene «a propósito».
- En la **rueda Camelot**, encajan el mismo número, uno arriba o abajo con la misma letra y la relativa (mismo número, otra letra). Saltar dos números suele chocar.
- Cambiar el tempo más de un 6-8 % se nota en la voz y los instrumentos aunque tengas el bloqueo de tono (**KEY**) encendido; elige canciones de tempos cercanos o usa las transiciones con eco o corte.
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
## Para saber más
- Pide por partes: primero la progresión y la estructura, luego la batería y el bajo, después la melodía. Revisar paso a paso da mejores resultados que pedir todo de una vez.
- Usa vocabulario musical concreto (grados, estilos de acompañamiento, número de compases): la IA trabaja con esos términos.
- Comprueba lo que entrega con tus oídos y con Analizar: la IA también puede equivocarse con la tonalidad o con el número de compases.
- La IA solo puede leer y escribir en las carpetas que le permitas al conectarla, y nunca sobrescribe archivos. Aun así, trabaja sobre copias si le das acceso a una carpeta con material importante.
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
## Para saber más
- Entrena el oído con ejercicios cortos y frecuentes: con el Ecualizador de la pedalera, sube 6 dB en una frecuencia al azar y trata de adivinar cuál es; con el tiempo reconocerás las zonas a la primera.
- Lleva un cuaderno de producción: qué ajustes funcionaron en cada canción, qué problemas tuviste y cómo los resolviste. Acelera mucho las siguientes.
- Colabora: mezclar canciones de otros (o que otros mezclen las tuyas) enseña más que trabajar siempre con tu propio material.
## Practica
> help | Explora la Ayuda: cada herramienta tiene más posibilidades de las que se ven a primera vista.

# 9.4 · Tocar en directo con pistas
Muchos artistas que se producen en casa tocan en directo acompañados de pistas grabadas: la batería, los coros o los sintetizadores suenan desde un ordenador y ellos tocan o cantan encima.
## Lo que tienes que saber
- Prepara **stems** de cada canción (lección 6.10): lo que no vas a tocar en directo, por grupos, sin lo que tocas tú.
- Deja la sonoridad de las pistas algo por debajo del máster de la canción: en directo necesitas margen y el técnico de sonido lo agradecerá.
- Si tocas con metrónomo en los auriculares (**clic**), todos los músicos van a tempo con las pistas.
- Ensaya con el mismo sistema que vas a usar: el mismo ordenador, la misma interfaz y los mismos cables.
## En AudioMasterTool
- El **Estudio** reproduce los stems de cada canción en un proyecto, con su metrónomo si lo activas.
- La **Mesa de DJ** puede servir para lanzar pistas completas entre canciones o para un set con transiciones.
## Para saber más
- El metrónomo del Estudio sale por las mismas salidas que la mezcla, así que el público también lo oiría. Si necesitas clic solo en tus auriculares, haz una pista de clic con la Caja de ritmos (por ejemplo un cencerro o un charles en negras al tempo de la canción), expórtala a WAV y reprodúcela desde otro dispositivo que vaya solo a tus auriculares, empezando a la vez que las pistas.
- Ten un plan B: una copia de los stems en un móvil o reproductor sencillo por si el ordenador falla.
- Usa un búfer grande para reproducir en directo (no estás grabando): menos riesgo de cortes.
## Practica
> studio | Prepara los stems de una de tus canciones sin la voz, ábrelos en un proyecto nuevo y canta encima como si fuera un concierto.

