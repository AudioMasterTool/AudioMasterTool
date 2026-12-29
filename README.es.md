<img src="packaging/icono/icono-256.png" alt="Icono de AudioMasterTool" width="96" align="right">

# AudioMasterTool

[English](README.md) · **Español**

**Taller de audio para Windows: graba, compón, practica, masteriza y pincha en un solo programa.**
Hecho en C++ con JUCE, con instrumentos y efectos gratuitos, inteligencia artificial que funciona en tu propio equipo,
un curso de autoproducción integrado y una interfaz de estudio inspirada en el hardware de audio.

![Pantalla de inicio de AudioMasterTool](docs/fuente/capturas/home.jpg)

- **Manual interactivo**: [`docs/Manual-AudioMasterTool.html`](docs/Manual-AudioMasterTool.html) (descárgalo y ábrelo en el navegador) · en inglés: [`docs/Manual-AudioMasterTool-EN.html`](docs/Manual-AudioMasterTool-EN.html)
- **Folleto**: [`docs/Folleto-AudioMasterTool.pdf`](docs/Folleto-AudioMasterTool.pdf) · en inglés: [`docs/Brochure-AudioMasterTool.pdf`](docs/Brochure-AudioMasterTool.pdf)
- **Manual para técnicos de sonido** (PDF): [`docs/Manual-Tecnico-AudioMasterTool.pdf`](docs/Manual-Tecnico-AudioMasterTool.pdf) · en inglés: [`docs/Technical-Manual-AudioMasterTool.pdf`](docs/Technical-Manual-AudioMasterTool.pdf)
- **Créditos**: [`CREDITOS.md`](CREDITOS.md) · **Licencia**: [AGPLv3](LICENSE)
- **Limitaciones y errores conocidos**: [`LIMITACIONES.md`](LIMITACIONES.md)
- El programa está en **español e inglés** (interfaz, ayuda, curso, manuales y herramienta de consola); se elige en *Ajustes*.

## Índice

1. [Qué hace](#qué-hace)
2. [Descargar e instalar](#descargar-e-instalar)
3. [Estado de cada módulo](#estado-actual--v0252)
4. [Detalles de cada herramienta](#interfaz)
5. [Componer con una IA](#uso-con-ia-audiomastertoolcli-y-servidor-mcp) · [Compilar](#compilar-en-windows) · [Actualizaciones](#actualizaciones) · [GitHub Actions](#compilación-automática-github-actions)
6. [Estructura del código](#estructura) · [Datos guardados](#datos-guardados) · [Licencia y créditos](#licencia)

## Qué hace

| Área | Herramientas |
|---|---|
| **Crear música** | **Estudio** multipista con pistas de audio y MIDI, piano roll, comping, pedalera por pista y de máster (32 efectos, entre ellos un EQ paramétrico y sidechain entre pistas, y 56 presets), afinación de voz automática y nota a nota. **Caja de ritmos** con cualquier compás y swing. **Partituras** y tablaturas. **Composición** (progresiones, círculo de quintas, acordes y escalas). **Instrumentos** SFZ, SoundFont y VST3, y una **Biblioteca** de 43 instrumentos y plugins gratuitos con su licencia a la vista. |
| **Practicar y analizar** | **Práctica** (tempo y tono por separado, bucle A-B), **Analizar** (tempo, compás, tonalidad, acordes y sonoridad), **Separar pistas** con IA (voz, batería, bajo y resto), audio a partitura con IA, **Afinador** y **Metrónomo**. |
| **Editar y publicar** | **Editor de audio** (cortar, fundidos, efectos, quitar ruido), **Masterizar** (estilos, sonoridad LUFS, igualar a una referencia, multibanda, limitador de pico real, A/B a igual volumen), **Conversor** por lotes, **Etiquetas** y carátulas, **Descargas**. |
| **Pinchar** | **Mesa de DJ** de dos o cuatro platos: ondas en paralelo, SYNC enganchado, pads (memorias, bucles, redobles, slicer, pistas separadas...), efectos al tempo, muestras, micrófono, biblioteca con listas, Auto DJ, grabación y controladores MIDI. |
| **Aprender** | **Curso de autoproducción** de 53 lecciones, de los fundamentos del sonido a publicar, con prácticas que abren cada herramienta. **Ayuda** con buscador y explicación de lo que hay bajo el ratón (Alt). |
| **Componer con IA** | Un asistente de IA (Claude, por ejemplo) puede **hacer una canción de principio a fin** con el **servidor MCP**: crea el proyecto, elige instrumentos, escribe acordes, bajo, batería y melodía, monta la estructura, mezcla con los pedales, exporta, comprueba el resultado con el análisis y lo masteriza. El proyecto se abre en el Estudio y se ve cambiar en directo mientras la IA trabaja. |
| **El programa** | En **español e inglés**. Se **actualiza solo** desde las versiones publicadas aquí (comprobadas con SHA-256), protege los altavoces de saturaciones, y trae una herramienta de consola (`AudioMasterToolCLI`) con 49 herramientas en JSON. |

## Descargar e instalar

**[⬇ Descargar AudioMasterTool para Windows](https://github.com/AudioMasterTool/AudioMasterTool/releases/latest/download/AudioMasterTool-Setup.exe)** (la última versión)

1. Abre `AudioMasterTool-Setup.exe` y sigue el asistente (siguiente, siguiente, instalar). No hace falta instalar nada
   más ni permisos de administrador: se instala en tu usuario (`%LOCALAPPDATA%\Programs\AudioMasterTool`), con acceso en
   el menú Inicio y, si quieres, en el escritorio. Si tienes Claude Desktop, una casilla lo conecta para componer con IA.
2. Abre AudioMasterTool. La primera vez se abre en el idioma de Windows (español si Windows está en español, inglés en
   los demás casos); se cambia en **Ajustes**, donde también eliges tu tarjeta o interfaz (ASIO si la tiene).

El programa se actualiza solo con cada versión nueva. Se desinstala desde *Configuración → Aplicaciones*; tus ajustes,
proyectos y bibliotecas se quedan donde estaban.

Windows puede mostrar «Windows protegió su PC» porque el instalador aún no está firmado: pulsa **Más información →
Ejecutar de todas formas**. La firma está preparada y pendiente de solicitar: [política de firma](POLITICA-DE-FIRMA.md) y [guía](packaging/FIRMA-INSTALADOR.md).

**Versión portable** (sin instalar): descarga `AudioMasterTool-windows-x64.zip` de la pestaña
[Releases](https://github.com/AudioMasterTool/AudioMasterTool/releases/latest), descomprímelo en una carpeta tuya (no en
*Archivos de programa*, para que pueda actualizarse solo) y abre `AudioMasterTool.exe`.

Requisitos: Windows 10 u 11 de 64 bits. Opcional: tarjeta gráfica compatible con DirectX 12 para separar pistas más deprisa.

## Autoría

Proyecto de **Carlos** ([@ccorderodev](https://github.com/ccorderodev)), programado con la ayuda de **Claude** (Anthropic).
Usa el trabajo de muchas personas y proyectos libres: JUCE, sfizz, TinySoundFont, Signalsmith Stretch, ONNX Runtime,
TagLib, FFmpeg, yt-dlp, Demucs, Basic Pitch, las tipografías Chakra Petch, Cinzel Decorative, Share Tech Mono y Bravura,
y los autores de los instrumentos de la biblioteca. La lista completa, con autores y licencias, está en [`CREDITOS.md`](CREDITOS.md).

## Estado actual — v0.49.0

| Módulo | Estado |
|---|---|
| Motor de audio (ASIO, WASAPI / DirectSound), ajustes de dispositivo persistentes | ✅ |
| Separar pistas: voz, batería, bajo y resto con IA (HT-Demucs de 4 pistas, el afinado con un especialista por pista o el de 6 pistas, que añade guitarra y piano; en el propio equipo, con la tarjeta gráfica vía DirectML o con el procesador); karaoke, solo voz, sin batería...; a Práctica, al estudio o a WAV | ✅ |
| Descargas: audio (MP3 / WAV) o vídeo MP4 de páginas de internet con yt-dlp; sacar el audio de un vídeo del equipo | ✅ |
| Analizar: tempo y pulsos, compás (4/4 o 3/4) y «1», tonalidad, afinación (La4), acordes (básicos o con séptimas, sus4, disminuidos e inversiones) y sonoridad (LUFS, pico real, LRA); reproducción con el acorde que suena y el siguiente, transporte (también del audio), velocidad, afinar a 440, cejilla sugerida; hoja de acordes, .lab y partitura con cifrado, piano y bajo | ✅ |
| Masterizar: estilos, sonoridad final (EBU R128) y techo de pico real; paso alto, ecualización, igualar a una canción de referencia (FIR de fase lineal), multibanda de 3 bandas (Linkwitz-Riley), compresor de bus, saturación con sobremuestreo x4, anchura y graves en mono, limitador de pico real con anticipación; comparación A/B con la misma sonoridad; WAV 24/16 (con tramado), FLAC o MP3, una canción o un lote | ✅ |
| Composición: generador de progresiones (reglas de armonía funcional o 14 estilos conocidos, con séptimas, editable acorde a acorde, transporte al cambiar de tonalidad), escucha en bucle (acordes, pulso o arpegio, con bajo), al estudio como pista MIDI, a partitura con cifrado o a .mid; círculo de quintas interactivo; diccionario de 23 tipos de acorde con formas de guitarra calculadas para 10 afinaciones e identificador de acordes; 16 escalas en piano y mástil | ✅ |
| Mesa de DJ: dos o cuatro platos con las ondas ampliadas en paralelo (tres bandas de color, rejilla, marcas y zoom); plato giratorio con scratch; tempo ±8/16/50 % con bloqueo de tono; SYNC enganchado a un plato maestro; cuantizar; deslizamiento, marcha atrás y censura; bucles a mano, automáticos (1/16 a 64 pulsos) y guardados; saltos de pulsos; 8 pads por plato con 11 modos (memorias con nombre y color, bucles, redoble, saltos, slicer, muestras, pistas separadas, efectos, bucles guardados, florituras y tono); separación en directo de voz, batería, bajo y otros; dos unidades de efectos al tempo (13 efectos) por plato o en el máster y mando de color con 5 efectos; 16 muestras; micrófono con talkover; mezclador con ganancia automática por LUFS, EQ con corte total, crossfader asignable por canal, limitador, auriculares por 3-4 (alineados con el máster) o divididos y cabina por 5-6; biblioteca con etiquetas, columnas, listas, listas inteligentes, preparación, historial, preescucha por los auriculares y compatibles por tempo y rueda Camelot; importar la colección de rekordbox (XML) y listas M3U; grabación en WAV 24 bits con lista de temas (.txt y .cue) y «pulir» a -14 o -9 LUFS; MEZCLAR (transición automática en fase y en compás) y Auto DJ; controladores MIDI (aprender, invertir, importar mapeos de Mixxx, jog y luces) | ✅ |
| Etiquetas (TagLib): título, artista, álbum, año, pista y disco con totales, género, compositor, BPM, comentario, letra y carátula de MP3, FLAC, Ogg, Opus, M4A, WAV, AIFF y más; varios archivos a la vez, numerar pistas, rellenar desde el nombre, renombrar desde las etiquetas; guardado verificado sin riesgo para el original. Conversor: conserva etiquetas y carátula, o pone otra imagen | ✅ |
| Editor de audio: espectro (cambiar solo unas frecuencias con rectángulo, lazo o pincel), reparar clics, cortes, zumbido de red y reverberación, seleccionar con zoom hasta la muestra, cortar, copiar, pegar (también entre archivos, con conversión de frecuencia), borrar, recortar, silencio, fundidos (3 curvas), normalizar a pico o a sonoridad (LUFS con limitador de pico real), dar la vuelta, polaridad, continua, mono/estéreo, quitar ruido con perfil aprendido; panel Procesar con volumen, panorama, tempo, tono, ajuste fino y velocidad, y pedalera de efectos (los 32 pedales, presets y VST3) con escucha previa y aplicar a la selección; volumen de escucha; deshacer y rehacer; guardar en WAV 24/16, FLAC o MP3 sin riesgo para el original; lotes | ✅ |
| Práctica: abre una canción (WAV, MP3, FLAC, OGG, M4A, vídeo...), cambia el tempo (25–200 %) sin cambiar el tono y el tono (±12 semitonos y cents) sin cambiar el tempo, bucle A-B con subida de tempo en cada vuelta, guardar en WAV o en el estudio | ✅ |
| Partituras: pentagrama, tablatura (guitarra, bajo, ukelele...), batería y cifrado; escribir con ratón, teclado o teclado MIDI, grabar tocando; reproducir con el instrumento que elijas en cada parte; abrir y guardar MusicXML y MIDI; exportar a PDF, WAV o al estudio | ✅ |
| Transcribir una grabación a partitura o MIDI con IA (Basic Pitch de Spotify, incluido): tempo y primer tiempo detectados, tonalidad probable, piano a dos manos, guitarra, bajo o melodía; quita armónicos fantasma y une notas partidas; las pistas separadas a la vez, cada una en su parte y con el mismo tempo, batería incluida (bombo, caja, charles cerrado y abierto y platos) | ✅ |
| Tamaño de la interfaz (80-250 %) y de la letra (90-130 %), al momento y con el teclado | ✅ |
| Idiomas: español e inglés en la interfaz, la ayuda, el curso, los manuales y la herramienta de consola; el de Windows la primera vez y se cambia en *Ajustes* (con reinicio) | ✅ |
| Metrónomo: 20–300 BPM, 1–16 tiempos, figura del pulso, subdivisiones (2, 3, 4), acento / normal / silencio por tiempo, 3 sonidos, volumen, tap tempo, atajos de teclado | ✅ |
| Afinador: cromático + 11 afinaciones (guitarra, bajo 4/5, ukelele, violín, viola, chelo…), La4 de 415 a 466 Hz, notación C D E o Do Re Mi, medidor de entrada | ✅ |
| Conversor por lotes (FFmpeg): cualquier audio o vídeo y PCM sin cabecera (.raw/.pcm) a WAV, AIFF, FLAC, ALAC, MP3, AAC, Ogg Vorbis, Opus o RAW; calidad, frecuencia y canales; varias conversiones a la vez | ✅ |
| Instrumentos: biblioteca de plugins VST3, bibliotecas SFZ (motor sfizz) y SoundFont 2 (TinySoundFont), búsqueda y favoritos, programas, ventana del plugin, piano eléctrico incluido, teclado en pantalla y del ordenador | ✅ |
| Dispositivos: teclados y controladores MIDI por USB o Bluetooth (se detectan al enchufarlos y se activan solos), avisos de conexión, medidor por cada entrada de audio, recuperación automática de la interfaz elegida | ✅ |
| Afinador: elección de la entrada de audio donde está el instrumento | ✅ |
| Estudio: pistas MIDI con su propio instrumento (incluido, SFZ, SoundFont o VST3), grabación de notas desde el teclado MIDI (con pedal de sostenido y compensación de latencia), arpegiador, acordes y escala por pista, piano roll (añadir, mover, alargar, fuerza, inflexiones, controladores, cuantizar al 100/50 %, transponer, copiar y duplicar), importar y exportar .mid, baterías por el canal 10 con nombres General MIDI | ✅ |
| Estudio multipista: grabación por capas desde cualquier entrada o el instrumento virtual, metrónomo que no se graba (también solo por las salidas 3-4, 5-6 o 7-8), cuenta previa, grabar solo un tramo o por tomas en bucle, marcadores, buses y envíos con todos los caminos alineados, automatización de volumen, panorama, envíos, pedales y máster (escrita moviendo los mandos o dibujada), congelar pistas, cambios de tempo y de compás, escucha en mono y correlación de fase, compensación de latencia (con medida automática), tomas en WAV de 32 bits coma flotante (o 24) que se recuperan solas si el programa se cierra grabando, fundidos cruzados al grabar encima y sin chasquidos al arrancar, parar, saltar o en el bucle, importación de audio con conversión de frecuencia sin aliasing, recortar, dividir, fundidos, comping, bucle, deshacer, ley de panorama a elegir, máster con medidor LUFS, exportación a WAV de 16 (con tramado), 24 o 32 bits / FLAC / MP3, a otra frecuencia y normalizada, y de cada pista o grupo por separado (stems); autoguardado y copias de seguridad del proyecto | ✅ |
| Intercambio con otros programas: exportar e importar **DAWproject** (Bitwig, Studio One, Cubase...) con pistas, notas, mezcla, automatización y plugins VST3 con sus ajustes, y **AAF** (Pro Tools, Premiere, Resolve...) con el montaje de audio | ✅ |
| Plugins VST3 en un proceso aparte: si uno falla o se cuelga, el programa sigue y el plugin se vuelve a abrir con sus ajustes | ✅ |
| Comodidad en el estudio: tempo a golpes, capturar lo que acabas de tocar en el teclado MIDI aunque no estuvieras grabando, estirar y transponer tomas, plantillas de proyecto y presets de pista completos, guardar como, empaquetar la canción en un .zip para compartirla, altura de pista, atajos de teclado configurables, y analizador de espectro y vectorscopio del máster | ✅ |
| Estudio con la disposición de un DAW: explorador lateral para arrastrar instrumentos (marcados como audio o MIDI), efectos, ritmos y archivos; mezclador; pedalera y notas debajo de las pistas; herramientas; atajos y sitio de los paneles como en Studio One, Cubase, Pro Tools, Ableton Live, Logic Pro, FL Studio o REAPER; masterizar la mezcla o una pista sin salir; el audio sigue al tempo | ✅ |
| Pantalla de arranque con canción nueva (plantillas), recientes y herramientas; configuración inicial (idioma, para qué, de qué programa vienes, sonido); elegir qué herramientas se ven; atajos de teclado configurables en todo el programa, también como en rekordbox o Serato DJ, que se guardan en un archivo | ✅ |
| Edición en el estudio: seleccionar tramos en una o varias pistas, copiar, cortar, pegar (encadenado), duplicar, borrar, quitar tiempo, insertar silencio, mover tomas entre pistas, normalizar y dar la vuelta a una toma, rejilla (compás, tiempo, 1/2, 1/4 o libre), barra de edición, menú contextual y atajos (Ctrl+C/X/V/D/A, Supr, Esc) | ✅ |
| Pedalera por pista y de máster: 32 efectos (reverb de convolución y pantalla con respuestas al impulso propias, puerta, compresor, multibanda, limitador, sidechain que sigue a otra pista, utilidad de canal con fase, anchura y retardo, saturación de cinta, válvula o transistor, recortador, overdrive, distorsión, fuzz, amplificador con pantalla, ecualizador, EQ paramétrico de estudio con curva y espectro, EQ dinámico, EQ centro/lados, filtro de agudos de precisión, wah, chorus, flanger, phaser, trémolo, delay, reverb, afinador automático, armonizador, de-esser, doblador, modulador en anillo y lo-fi), plugins VST3 de efecto, presets | ✅ |
| Voz: afinación automática (de natural a efecto Cher / robot) y a mano nota a nota, armonizador, de-esser y doblador; 35 presets de voz en cinco apartados y asistente «Voz fácil» en tres pasos con detección de la tonalidad de la toma | ✅ |
| Reproductor pequeño en la barra de estado: dice qué herramienta sigue sonando al cambiar de página, con pausa / seguir, parar e ir a ella | ✅ |
| Uso con IA: AudioMasterToolCLI con 49 herramientas en JSON y servidor MCP por stdio (versiones antiguas y 2026-07-28), con carpetas permitidas y sin sobrescribir nunca: 8 de audio (analizar, medir, masterizar, convertir, etiquetas) y 41 para componer una canción entera en un proyecto del Estudio (pistas e instrumentos, acordes con enlace de voces en 8 estilos, bajo en 7 estilos, batería con 42 ritmos o patrones propios, melodías nota a nota, copiar y borrar compases, cambiar el tempo sin descolocar las notas, mezcla con pedales, presets, buses, envíos y automatización, cambios de tempo y de compás, exportación normalizada, importar audio, y cantar una letra) | ✅ |
| Estudio en directo: si otro programa (una IA con el servidor MCP) cambia el proyecto abierto, el Estudio lo vuelve a cargar solo; si hay cambios sin guardar, pregunta | ✅ |
| Ayuda: guía detallada con buscador y ayuda de lo que hay bajo el ratón manteniendo Alt (F1 la deja fija) | ✅ |
| Aprender: curso de autoproducción de 53 lecciones en 10 bloques, cada una con un apartado plegable «Para saber más» (fundamentos, estudio en casa, componer, grabar, editar, mezclar, masterizar, publicar...), buscador, progreso guardado y prácticas con un botón que abre la herramienta o el tema de la ayuda | ✅ |
| Canciones que se pueden compartir: el proyecto no guarda rutas de tu ordenador y, al abrirlo en otro, el programa ofrece descargar los instrumentos que falten | ✅ |
| Biblioteca descargable: 51 instrumentos y plugins gratuitos verificados (entre ellos los paquetes propios MC: afro, club, house, flamenco y percusión latina), con su licencia marcada, y buscador de bibliotecas SFZ y SoundFont en GitHub | ✅ |
| Actualizaciones desde las versiones publicadas en GitHub, comprobadas con SHA-256 y con firma Ed25519 (cuando el repositorio tiene clave), descargadas en segundo plano e instaladas solas al cerrar el programa, con vuelta atrás si fallan | ✅ |
| Informes de errores: registro que sobrevive a un cierre inesperado; al volver a abrir se ofrece enviarlo por correo o como issue de GitHub, con vista previa, sin datos personales y con los datos del equipo solo si se marcan | ✅ |
| Protección de salida: nada pasa de 0 dBFS ni sale un valor roto (NaN) hacia los altavoces; aviso de saturación y de cortes de audio en la barra de estado | ✅ |
| Manual: HTML interactivo (cada herramienta en detalle, referencia de los 32 pedales con sus mandos, rangos y valores, los 56 presets, recetas de uso y el curso completo) y folleto PDF de 12 páginas y manual técnico PDF con el recorrido de la señal y los valores internos (`docs/`), generados desde la ayuda, el curso y el catálogo de pedales del programa | ✅ |
| Caja de ritmos: 16 patrones con cualquier compás (1–16 / 2, 4, 8, 16), figura de la rejilla, 1–8 compases y swing; modo canción; 42 ritmos de fábrica, cada uno con su tempo; kit sintetizado (acústico, 808, 909) o kits de la biblioteca (SFZ, SoundFont, VST3); grabación en el estudio, en sincronía; exportación a WAV, MIDI o pista del estudio | ✅ |

## Interfaz

Estilo de estudio con toques steampunk: placas metálicas con remaches, latón, pantallas de cristal
con cifras luminosas tipo nixie y pilotos de colores.

- **Inicio**: una tarjeta por herramienta.
- **Barra lateral**: acceso directo a cada herramienta; el botón de abajo la pliega para dejar solo los iconos.
- Las tipografías van incluidas en el programa (Chakra Petch, Cinzel Decorative y Share Tech Mono,
  licencia SIL Open Font License 1.1; ver `resources/fonts`).

## Atajos del metrónomo

| Tecla | Acción |
|---|---|
| Espacio | Iniciar / parar |
| ↑ / ↓ | ±1 BPM |
| Re Pág / Av Pág | ±5 BPM |
| T | Tap tempo |

## Instrumentos y dispositivos

- **Teclados MIDI**: enchúfalos por USB y aparecen en *Dispositivos* sin hacer nada más. Por Bluetooth (Windows 10/11)
  hay que emparejarlos antes en la configuración de Bluetooth de Windows. Lo que toques suena en el instrumento
  elegido en *Instrumentos*, estés en la página que estés.
- **Guitarras, bajos, micrófonos** (jack, XLR…): se conectan a la interfaz de audio. En *Dispositivos* cada entrada
  activa tiene su medidor: la que se mueve al tocar es la de tu instrumento. El afinador puede escuchar solo esa entrada.
- Si desenchufas la interfaz de audio, el programa sigue con la de Windows y, al volver a enchufarla, la recupera sola.
- **Biblioteca**: en *Instrumentos → Carpetas…* indica dónde guardas bibliotecas SFZ o SoundFont (.sf2) y pulsa
  *Escanear*. Los plugins VST3 instalados en las carpetas estándar se encuentran con *Escanear → muestras y plugins*.
  Si un plugin se cierra o se cuelga al escanearlo, se aparta y la búsqueda sigue (se puede volver a probar desde *Carpetas…*).
- **Varios instrumentos a la vez** (botón *Añadir*, hasta 8): cada uno con su tramo de teclado, octava y volumen, para
  dividir el teclado o superponer sonidos.
- **Teclas** (en *Instrumentos*, con un SFZ cargado): cambia en qué teclas suena cada sonido, sin modificar el archivo
  original (los cambios van en un `.amtteclas` a su lado y valen en todo el programa).
- Los SFZ que solo son piezas de otros (`#include`) no se listan. No los borres: el instrumento que los usa los necesita.
- Bibliotecas gratuitas: descárgalas desde la página *Biblioteca* (ver más abajo).
- Los plugins CLAP no se pueden cargar todavía: JUCE solo sabe alojar VST3 en Windows.

## Estudio

- **Proyecto**: *Nuevo* crea una carpeta en `Documentos\AudioMasterTool\Proyectos\<nombre>` con `project.xml` y la
  subcarpeta `Audio` con las tomas (WAV de 24 bits, o de 32 bits en coma flotante si lo eliges en *Latencia*). Las tomas se guardan solas al terminar de grabar; el resto de
  cambios, con *Guardar* (y también al cambiar de proyecto o cerrar el programa).
- **Pistas**: cada una graba una entrada de audio (mono o un par estéreo) o el **instrumento virtual** (lo que esté
  cargado en *Instrumentos*, tocado con el teclado MIDI o el de pantalla; sirve también para baterías SFZ).
  Botones: punto rojo = armar para grabar, auriculares = escuchar la entrada con los efectos, M silencio, S solo, FX pedalera.
- **Grabar** (botón redondo o Ctrl+Espacio): graba en todas las pistas armadas encima de lo ya grabado. La toma nueva tapa a la anterior
  solo en el tramo grabado y entra y sale con un fundido cruzado de 10 ms. Arrancar, parar, saltar y la vuelta del
  bucle llevan un fundido de 5 ms, sin chasquidos. Con *Cuenta previa* suena 1 o 2 compases de metrónomo antes de
  empezar. Si el disco no da abasto (cada toma tiene 20 s de margen), el trozo perdido queda en silencio y el resto de
  la toma sigue en su sitio.
- **Metrónomo**: se oye mientras reproduces o grabas, pero nunca entra en las tomas ni en la exportación.
  Usa auriculares al grabar con micrófono para que no se cuele por el aire.
- **Latencia**: se compensa sola con lo que informa la interfaz de audio. Si una toma queda adelantada o retrasada,
  ajústala en *Transporte → Latencia...* (±5 a ±30 ms) o usa ahí *Medir la latencia automáticamente*: con un cable de una
  salida a una entrada (o el micrófono delante del altavoz) suenan tres ráfagas de ruido, se mide cuánto tardan en
  volver y se propone el ajuste. El retraso propio de los pedales (el afinador automático y el armonizador, unos
  38 ms con voz media a 48 kHz, y el que declaren los plugins VST3) también se compensa al reproducir y exportar, así
  que la pista sigue en su sitio; al escuchar la entrada en directo ese retraso sí se oye.
- **Efectos**: siempre se graba en seco; la pedalera se aplica al reproducir, al escuchar la entrada y al exportar,
  así que se puede cambiar después. Puentear o activar un pedal sonando hace un fundido de 10 ms y mantiene su retardo,
  así que la pista no salta. Doble clic en un mando lo devuelve a su valor inicial. Los plugins VST3 de efecto
  de la biblioteca también se pueden poner en la pedalera.
- **Tomas**: arrástralas para moverlas (se ajustan al tiempo; con Mayús se mueven libres), Supr borra la seleccionada.
  Arrastra un archivo de audio (WAV, AIFF, FLAC, OGG) a una pista para importarlo.
- **Edición**: recortar arrastrando los bordes (lo recortado se puede recuperar), dividir con la tijera, Alt+X o el botón derecho,
  fundidos con las asas de arriba de la toma seleccionada y volumen por toma. Con Ctrl, el borde derecho estira la toma sin cambiar el tono. El audio original nunca se toca.
- **Varias tomas (comping)**: al grabar encima, las pasadas anteriores quedan debajo. Botón derecho → *Elegir toma para
  este trozo*: suena la pasada elegida en ese trozo, en todo el bucle o entera, con cortes sin chasquidos.
- **Bucle**: arrastrando sobre la regla; L lo activa. Solo al reproducir (al grabar se graba de corrido).
- **Deshacer / rehacer** (Ctrl+Z / Ctrl+Y, 100 pasos): pistas, tomas, mandos, envíos, pedales, automatización y tempo.
- **Buses y envíos** (*Pista → Bus* y botón **BUS** de cada pista): grupos de pistas y efectos compartidos, con envíos antes o después
  del volumen. Las líneas de retardo igualan los caminos aunque lleven pedales que retrasan.
- **Automatización**: **Escribir** (K) graba lo que muevas mientras suena; el botón **A** abre carriles debajo de la pista para dibujarla, con rectas,
  curvas y escalones. Igual en directo
  que al exportar.
- **Congelar** (engranaje de la pista): la pista suena ya calculada y libera procesador; se descongela cuando quieras.
- **Cambios de tempo y de compás**: botón derecho en la regla. Las pistas siguen al tempo: las notas
  se quedan en su compás y el audio se estira sin cambiar de tono, siempre desde la toma original (se elige en *Transporte → Al cambiar el tempo*).
- **Masterizar** (en el mezclador y en el menú de cada pista): abre el panel de masterización con la mezcla o con una pista. *Poner en la pista*
  hace que suene el resultado; descongelarla la devuelve a sus tomas y pedales.
- **Máster**: pedalera de toda la mezcla con presets que terminan en un limitador (techo -1 dB) y medidor de sonoridad
  ITU-R BS.1770 / EBU R128 (LUFS a corto plazo, integrada y pico real).
- **Exportar**: mezcla todo a WAV 24 bits, FLAC o MP3 320 kbps (con el FFmpeg incluido) en `Documentos\AudioMasterTool\Exportaciones`,
  tal cual o ajustada a -14, -16 o -23 LUFS (dos pasadas: mide, ajusta el volumen y limita a -1 dB).
- Hasta 256 pistas. Las tomas de más de 30 segundos se leen del disco según suenan (unos 4 MB por pista estéreo); cada toma admite hasta 2 horas.
- **Varias tomas a la vez** (Ctrl o Mayús + clic), grupos de tomas y edición **ripple** en la pista o en toda la canción.
- **Carriles de tomas**: cada pasada en su fila; se arrastra sobre la que se quiere oír en cada trozo.
- **Carpetas**, **VCA** y **grupos de pistas**, y **pedales propios de una toma** con su cola.
- **Audio elástico**: cuantizar lo grabado a la rejilla, mover golpes a mano y dividir por ellos, con varios micrófonos a la vez.
- **Arrastrar y soltar**: pistas (también a carpetas, buses y VCA), instrumentos, efectos, pedales, presets y archivos, sobre la canción, el mezclador o la pedalera. Un cartel dice qué va a pasar.

| Tecla (Estudio) | Acción |
|---|---|
| Espacio | Reproducir / parar |
| Ctrl+Espacio (o Num *) | Grabar / parar |
| Inicio (o ,) | Ir al principio |
| L (o Num /) | Activar / desactivar el bucle |
| C | Metrónomo |
| 1, 2, 3, 4, 5 | Flecha, tramo, tijera, goma, lápiz |
| N | Ajustar a la rejilla |
| Alt+X | Dividir la toma en el cursor |
| D (o Ctrl+D) | Duplicar |
| Ctrl+G / Ctrl+Mayús+G | Agrupar / desagrupar las tomas o las pistas elegidas |
| Ctrl+Alt+R | Ripple |
| Supr | Borrar |
| Ctrl+Z / Ctrl+Y | Deshacer / rehacer |
| T | Añadir una pista |
| M, S, R, U | Silencio, solo, armar y escuchar la pista elegida |
| A / K | Ver / escribir automatización |
| Mayús+T | Tempo a golpes |
| Mayús+R | Capturar lo tocado en el teclado MIDI |
| F2, F3, F11, F5 | Notas, mezclador, pedalera, explorador |
| E / W | Acercar / alejar |
| Ctrl+E | Exportar la mezcla |
| Ctrl+S / Ctrl+Mayús+S | Guardar / guardar como |

Son las de Studio One. En *Ver → Atajos de teclado* se pueden poner las de Cubase, Pro Tools, Ableton Live, Logic Pro, FL Studio o REAPER, y cambiarlas una a una.

## Voz

- **Voz fácil** (botón en la pedalera de la pista): tres pasos. 1) Estilo: uno de los 35 presets de voz, por apartados
  (Afinación, Armonías, Ambiente, Carácter y Especiales). 2) Tonalidad:
  «No lo sé» (corrige a la nota más cercana), *Detectarla en mi toma* (analiza hasta 90 s de lo grabado en la pista) o
  elegirla. 3) Cuánto se nota la afinación (de suave a robótica) y tipo de voz. Suena al momento; *Volver a lo de antes*
  deja la pedalera como estaba. Después se puede retocar cada pedal.
- **Afinador automático**: tonalidad y escala (cromática, mayor, menor natural, menor armónica, pentatónicas y blues),
  velocidad (0 ms = efecto Cher; 50–150 ms natural, deja pasar el vibrato), intensidad, transposición ±12 semitonos,
  formante ±6 (timbre sin cambiar la nota) y tipo de voz (grave, media, aguda). Detecta el tono con YIN y lo cambia con
  PSOLA, en el propio programa. Las marcas de análisis siguen el periodo real de la voz (medido por correlación en cada
  grano), así que con velocidad 0 la nota sale plana aunque la voz tenga vibrato o se deslice. Funciona con una sola voz
  o un instrumento que toque nota a nota.
- **Armonizador**: segunda voz a una 3ª, 4ª, 5ª, 6ª u octava (arriba o abajo) dentro de la escala.
- **De-esser**: rebaja las eses por encima de la frecuencia elegida; *Solo eses* para ajustarlo de oído.
- **Afinar a mano** (botón derecho sobre una toma): las notas cantadas sobre una rejilla de semitonos; se arrastran,
  se llevan al semitono más cercano o se aplanan (vibrato y deriva). Se crea una toma nueva (PSOLA sincronizado con el
  periodo, conserva timbre y duración) con un `.amtpitch` al lado para volver a editarla; el original no se toca.
- **Doblador**: dos copias ligeramente desplazadas a izquierda y derecha.
- **Modulador en anillo** (voz de robot, alienígena) y **Lo-fi** (bits y muestreo: teléfono, walkie-talkie, 8 bits).
- Como siempre se graba en seco, todo esto se puede cambiar después sin volver a cantar.

## Ayuda

- Página **Ayuda**: un tema por herramienta, atajos de teclado y problemas frecuentes, con buscador (no importan las
  tildes ni las mayúsculas). El botón *Ayuda* de la cabecera de cada página abre su tema.
- **Alt + ratón**: mientras mantienes Alt, un cuadro explica lo que hay debajo del ratón (botones, mandos de cada
  pedal, zonas de la página). **F1** lo deja fijo sin mantener Alt; F1 o Esc lo quitan.
- El texto de la ayuda está en `resources/help/ayuda.md` y va dentro del ejecutable.

## Práctica

- Abre una canción con el botón o arrastrándola a la página. WAV, AIFF, FLAC, OGG y MP3 se leen directamente; M4A/AAC,
  Opus, WMA y el audio de vídeos (MP4, MKV, WEBM, MOV, AVI) se leen con el FFmpeg del conversor. Hasta 20 minutos.
- **Tempo** de 25 a 200 % sin que cambie el tono, y **tono** de −12 a +12 semitonos (más ±50 cents para afinar con
  una grabación desafinada) sin que cambie el tempo. Motor: Signalsmith Stretch (MIT).
- **Bucle A-B**: arrastra sobre la onda, o pulsa A y B (teclas `[` y `]`) mientras suena. *Subir el tempo en cada
  vuelta* empieza lento y acelera solo (+1, +2 o +5 % por vuelta) hasta el 100 %.
- Clic en la onda para ir a ese punto. Teclas: Espacio reproducir, ←→ 5 segundos, ↑↓ tempo ±5 %, `+`/`-` semitono,
  L bucle, Inicio volver al principio (o a A).
- **Guardar**: WAV con el tempo y el tono elegidos (la canción o solo el tramo A-B) o como pista nueva del estudio.

## Analizar

- Abre una canción (los mismos formatos que Práctica) y se analiza en el propio equipo en unos segundos:
  - **Sonoridad** según ITU-R BS.1770-4 / EBU R128: integrada, pico real y rango de sonoridad (LRA, EBU Tech 3342).
  - **Afinación**: desviación media de los picos espectrales respecto a La4 = 440 Hz.
  - **Cromagrama** afinado (agudos y graves por separado, con compresión logarítmica y sin la media local de cada
    octava para quedarse con las notas y no con la percusión).
  - **Tempo y pulsos**: flujo espectral, autocorrelación y seguimiento por programación dinámica (Ellis, 2007).
  - **Acordes**: plantillas con armónicos por pulso y modelo oculto de Markov (Viterbi) que favorece que un acorde
    dure varios pulsos y los acordes de la tonalidad; el bajo decide la fundamental y las inversiones.
  - **Tonalidad**: perfiles de Krumhansl y Kessler más los acordes (cuánto suenan los de la tonalidad y el de tónica).
  - **Compás**: dónde caen los cambios de acorde y los golpes fuertes (3/4 solo con pruebas claras).
- Comprobado con canciones sintéticas de acordes, tempo, compás y afinación conocidos (pop en Do, La menor con
  dominante, séptimas en Mib desafinadas +35 cents, vals en 3/4, cambios cada dos pulsos, ruido y silencio): tempo,
  tonalidad y compás correctos y más del 99 % de los acordes. **No se ha medido con grabaciones reales anotadas**: con
  canciones de verdad (distorsión, voces, armonías complejas) acertará menos; los acordes son un punto de partida.
- Se escucha con su propio reproductor (velocidad sin cambiar el tono, transporte del audio, afinar a 440).
- Exporta la hoja de acordes (.txt), los acordes con tiempos (.lab de MIREX) o una partitura de acordes (cifrado,
  piano y bajo) a la página de Partituras.

## Masterizar

- Cadena fuera de tiempo real (`src/dsp/Mastering`, C++ puro, con tests): paso alto Butterworth de 4.º orden, FIR de
  fase lineal (4097 coeficientes) para igualar el espectro medio por tercios de octava a una referencia (±6 dB, sin
  cambiar el nivel), ecualización de cuatro bandas, multibanda de tres bandas con cruces Linkwitz-Riley de 4.º orden
  (suma plana) y umbral sacado de la propia canción (percentil 95), compresor de bus (percentil 90), saturación tanh
  con sobremuestreo x4, medio/lados con graves en mono, y limitador de pico real (detección x4, anticipación de 1,5 ms,
  desvanecimiento que depende del programa). La ganancia se ajusta en varias pasadas hasta la sonoridad pedida y se
  comprueba el pico real con el medidor BS.1770.
- Comprobado con señales de prueba: llega a la sonoridad pedida (±0,3 LU) sin pasar el techo en los siete estilos;
  con todo apagado la salida es idéntica a la entrada; ve los picos entre muestras; el paso alto, el aire, los graves en
  mono y la igualación a referencia hacen lo que dicen (medido). Al releer los archivos exportados, WAV y FLAC dan la
  misma sonoridad y pico; el MP3, como es normal, sube algo el pico real (unas décimas).
- Comparación A/B con la misma sonoridad (se baja la más fuerte), forma de onda de las dos versiones e informe antes y
  después (LUFS, pico real, LRA, PLR, reducción del limitador) con avisos.
- Exporta a WAV 24 bits, WAV 16 bits con tramado TPDF, FLAC 24 bits o MP3 320 kbps (FFmpeg); lotes de canciones.
- **Modo avanzado**: todos los parámetros a mano (`dsp::mastering::Advanced`): paso alto de 12/24 dB/oct, EQ paramétrico de
  4 bandas, cruces del multibanda, umbral (fijo o automático), ratio, ataque, liberación, rodilla, ganancia y anchura por
  banda, compresor de bus con filtro en la detección, saturación (empuje y mezcla), imagen estéreo y limitador
  (anticipación, liberación, sonoridad y techo). El modo sencillo es una forma de rellenar esos parámetros: con los
  mismos valores, los dos dan exactamente el mismo audio (probado). Presets de usuario en JSON (`.amtmaster`).
- Velocidad (compilación optimizada, un núcleo del entorno de pruebas): de 2 a 6 segundos por minuto de canción según
  el estilo; el resultado se calcula en segundo plano mientras se mueven los mandos.

## Pistas MIDI y piano roll

- `studio/MidiSequence` (C++ puro, con tests): notas en segundos desde el principio de la toma (como el audio:
  cambiar el tempo no mueve lo grabado), notas a partir de mensajes grabados (pedal de sostenido, notas repetidas,
  notas colgadas al final), cuantizar con fuerza y finales, transponer, fuerza, eventos de un trozo colocado
  (las notas que empiezan antes del trozo no suenan; las que pasan del final se apagan en el final) y archivos .mid
  (tipo 0, 960 PPQ, con el tempo y el compás del proyecto; al leer, todas las pistas y canales juntos con su mapa de
  tempos y el largo hasta el último evento). Ida y vuelta por archivo: error menor de 1 ms.
- `StudioEngine`: `TrackSource::midi` con `MidiInstrument` por pista (su `InstrumentHost`, la referencia para volver a
  cargarlo, canal 10 y una cola para las notas de la interfaz). Las tomas MIDI son `ClipData` con `midi` en vez de
  audio, así que mover, recortar, dividir, copiar, pegar, comping y deshacer son los mismos que para el audio. Al
  construir el arreglo se calculan los eventos en muestras del proyecto; el hilo de audio los busca con
  `lower_bound`, apaga las notas al parar o saltar y no reserva memoria (búfer MIDI reservado al crear la pista).
  Grabación: mensajes en un vector reservado al empezar (131 072), menos la latencia de salida. Los .mid se escriben al
  guardar el proyecto (solo los que se usan). El instrumento de la biblioteca se recarga con un cargador que pone la
  interfaz; los plugins guardan su estado en el proyecto.
- Probado (con el instrumento incluido): la nota grabada empieza donde se tocó menos la latencia de salida (exacto a la
  muestra), suena al reproducir y calla al parar en mitad de una nota, se exporta en la mezcla, sobrevive a guardar y
  abrir, y un .mid de batería pasa a la batería incluida. No probado con teclados MIDI reales ni con plugins VST3
  (el entorno de pruebas no tiene).

## Composición

- `theory/MusicTheory` (C++ puro, con tests): 23 tipos de acorde y 16 escalas; nombres con la grafía correcta
  (Mi# en Fa# mayor, Dob, Sibb), armaduras, acordes diatónicos con números romanos y función, círculo de quintas e
  identificación de acordes por sus notas (primero exacta, luego permitiendo omitir la quinta; las inversiones
  puntúan menos).
- Generador de progresiones: movimientos funcionales con pesos (tónica → subdominante → dominante → tónica, con
  variantes), el penúltimo acorde tiene que poder llevar a IV, V o vii y el último es V, IV o vii (pide volver a la
  tónica en el bucle). En menor, V y vii° salen de la menor armónica y el VII de la natural. Determinista por semilla
  (probado con 200 semillas). 14 estilos fijos (9 mayores y 5 menores).
- Formas de guitarra: búsqueda en ventanas de 4 trastes más cuerdas al aire para cualquier afinación, con reglas (sin
  cuerdas apagadas en medio, bajo correcto salvo afinaciones reentrantes, se puede omitir la quinta, cejilla, máximo
  4 dedos) y un coste que prima posición baja, poca apertura, pocos dedos y cuerdas al aire. Los tests comprueban las
  formas de manual (C x32010, G 320003, F 133211 con cejilla, Bm x24432, A7 x02020, Do de ukelele 0003, Re en Drop D
  000232). Son formas calculadas: entre las 8 que se muestran puede haber alguna poco habitual pero tocable.
- `SequencePlayer`: reproductor propio con el sintetizador incluido, exacto a la muestra (una nota a 0,25 s empieza en
  la muestra 12 000 ± 1 a 48 kHz), bucle y notas sueltas rasgueadas. No reserva memoria en el hilo de audio.
- Al estudio: `StudioEngine::addMidiSequence` crea una pista MIDI con la progresión al tempo del proyecto, en el compás
  del cursor. A partitura: la progresión pasa por la misma importación MIDI que las partituras y se le pone el cifrado.
- No probado a oído en Windows ni con usuarios: las pruebas son automáticas en Linux.

## Mesa de DJ

- `dsp/DjEq` (C++ puro, con tests): aislador de 3 bandas con cruces Linkwitz-Riley de 4.º orden (250 Hz y 2,5 kHz;
  el grave pasa por el mismo giro de fase que el resto, así que en el centro es plano: ±0,05 dB medido) y corte total
  (-60 dB = 0); filtro de un mando (paso bajo hasta 60 Hz / paso alto hasta 10 kHz, 4.º orden con algo de resonancia).
  Mandos suavizados cada 32 muestras.
- `dj/DjEngine` (en el `AudioEngine`): cada plato es un `PracticePlayer` (con KEY, el tempo pasa por Signalsmith
  Stretch; sin KEY, remuestreo directo como un vinilo). Ganancia → EQ → color → medidor → CUE → fader × crossfader
  (potencia constante o corte rápido; cada canal a un lado, al otro o directo) → efecto del pad → unidades de efectos →
  máster (+ muestras) → cabina (5-6) → + micrófono → limitador de pico real (-0,3 dB). Auriculares: salidas 3-4 o dividido.
  Grabación con `ThreadedWriter` (6 s de cola) y entrega al hilo de audio sin bloqueos.
- Análisis al cargar con `analyseSong` (acordes básicos). La rejilla (`dj::steadyGrid`) es la recta que explica la mayoría
  de los pulsos detectados, aunque el análisis se vaya al contratiempo a ratos: la fase la decide dónde pegan los graves.
  El tempo se deja entre 70 y 190. Con 12 canciones generadas de 96 a 134 BPM, las 12 salen con su tempo exacto. Si el
  tempo cambia de verdad, se queda lo detectado.
- **SYNC enganchado**, en el hilo de audio: el plato sigue el tempo del maestro (también al doble o a la mitad) y, si se
  aparta más de 6 ms, corrige la fase con hasta un ±3 % de velocidad hasta quedar a menos de 1,5 ms.
- **Deslizamiento** (`slipBegin` / `slipReturn`): la canción sigue contando por detrás; de él salen los redobles, el slicer,
  la censura y el scratch con vuelta. **Pistas** (`StemSet`): 16 bits en memoria; suena la canción menos lo que se quita, así
  que con todas puestas es el archivo original. Las separa `separation/StemSeparator` en segundo plano y se guardan en FLAC
  (`dj-pistas`, hasta 4 GB).
- **Efectos** (`dsp/DjFx`): 13 al tempo, con la cola aparte del interruptor, y 5 de color. Una instancia por plato y
  unidad; las que no suenan no gastan procesador.
- **Biblioteca** (`dj/DjLibrary`, con tests): `dj-canciones.xml` (entiende el de versiones anteriores) y `dj-listas.xml`;
  importa el XML de rekordbox (etiquetas, rejilla, memorias, bucles, listas) y M3U. Las carpetas y las etiquetas se leen en
  segundo plano.
- **Interfaz** (`modules/dj`): `DjComponent` tiene la lógica; `DjWaves`, `DjDeck`, `DjMixer`, `DjPanels` y `DjLibraryView`,
  las vistas; `DjMoves`, florituras y mezcla automática; `DjMidi`, controladores y luces. Las ondas se escriben píxel a
  píxel en una imagen y la posición se suaviza entre bloques de audio.
- Probado: crossfader, corte de graves (queda solo el otro plato, 0,1245 frente a 0,1250 RMS), CUE por la 3-4 y
  dividido, tempo 110 % en vinilo (avance exacto), la grabación coincide con lo que sale (diferencia 1·10⁻⁷, 24 bits).
- Controladores MIDI (`dj/DjMidiMap`): aprender cualquier botón, fader, mando o codificador relativo por dispositivo,
  invertir, guardar en `dj-midi.xml` junto a los ajustes e importar las asignaciones directas de un mapeo de Mixxx
  (`.midi.xml`; los nombres de control se comprobaron con el manual de Mixxx 2.4). Un dispositivo marcado como
  controlador no manda notas al instrumento ni al estudio (`DeviceHub::setControllerDevices`); sus mensajes llegan por
  una cola propia que la página lee cada 5 ms. Las luces son la misma nota con velocidad 127 o 0. El jog se asigna con Aprender (rueda
  relativa + sensor de tacto; en Mixxx los platos van por guiones y no se importan).
- Plato giratorio y florituras: `PracticePlayer` tiene un **modo vinilo** (lectura directa con velocidad variable,
  también hacia atrás o parada, suavizada 8 ms y con la señal atenuada por debajo del 10 % de velocidad para que el
  disco parado no deje continua). Scratch = la reproducción persigue la posición de la mano (30 ms); freno y rebobinado
  = rampas de velocidad en el hilo de audio. El eco de salida corta con una ganancia de actuación aparte del fader
  (antes de los efectos, así la cola sigue). Redoble y subida ponen bucles en la rejilla y al terminar saltan a donde
  iría la canción. Pruebas en `amt_dj_tests` (motor y modo vinilo) y a oído grabando la sesión: la cola del eco cae de
  -18 a -90 dB en 5 s, el barrido y la subida dejan sin graves (0-3 % de la energía bajo 200 Hz) y vuelven en el golpe.
- MEZCLAR: elige el plato que suena (el más audible si suenan los dos), iguala el tempo del otro (±12 % como mucho,
  también al doble o la mitad), lo arranca en silencio en su CUE o primer pulso de compás con sonido, alineado para
  que su compás caiga en el siguiente compás del que suena, y automatiza fader, crossfader, graves/agudos o filtro
  cada 10 ms. Auto DJ: carga la siguiente de la lista, mezcla con margen antes del final real (sin el silencio ni la
  cola) y devuelve el tempo al original en 32 pulsos.
- Sin probar: con una interfaz de 4 o 6 salidas real, con micrófono, con auriculares y con un controlador de DJ real, luces
  incluidas (las asignaciones
  y la importación de Mixxx están probadas con mensajes simulados). El orden de bandas del ecualizador de Mixxx
  (parameter1/2/3 = graves/medios/agudos) no viene en su manual: si en un controlador sale cambiado, se corrige con
  Aprender.

## Etiquetas

- `tags/AudioTags` sobre TagLib 2.3.2 (estática, sin zlib): lee y escribe con la tabla de propiedades común
  (TITLE, ARTIST, ALBUM, ALBUMARTIST, DATE, TRACKNUMBER, DISCNUMBER, GENRE, COMPOSER, BPM, COMMENT, LYRICS) y las
  imágenes con las propiedades complejas «PICTURE», igual para todos los formatos. Pista y disco: «3/12» en ID3 y MP4;
  TRACKTOTAL / DISCTOTAL en FLAC y Ogg. Solo se reescriben las claves que cambian (se conservan los valores múltiples
  y las etiquetas que no se editan). MP3 en ID3v2.3.
- Guardar: copia junto al original con la misma extensión, escribir, leer de nuevo y comparar campo a campo y las
  imágenes, y solo entonces `File::replaceFileIn` (ReplaceFile en Windows). Si falla, se borra la copia.
- Probado con MP3, FLAC, Ogg Vorbis, Opus, M4A (AAC), WAV y AIFF: los 14 campos y la carátula vuelven iguales y la
  duración del audio no cambia; un archivo que no es audio se rechaza sin tocarlo.
- Conversor: FFmpeg copia el texto (`-map_metadata 0`) pero no la carátula (solo se lleva la pista de audio); al
  terminar cada archivo, `tags::copy` pasa etiquetas e imágenes del original al resultado (o la imagen elegida).

## Editor de audio

- Operaciones en `src/dsp/AudioEdit` (C++ puro, con tests): copiar, quitar, insertar (mono y estéreo se adaptan),
  recortar, silencio, fundidos lineal / igual potencia / logarítmico, volumen, normalizar a pico, dar la vuelta,
  polaridad, quitar la continua (resta la media y paso alto de 5 Hz en las dos direcciones, sin desfase), canales,
  quitar silencios de los extremos y procesar lotes.
- Normalizar a sonoridad usa la cadena de masterizar sin filtros, tono ni compresión: solo ganancia y el limitador de
  pico real. Probado: de −20 a −16 LUFS exactos, y la onda es la misma multiplicada por un número (sin limitar).
- Quitar ruido: sustracción espectral con ganancia de Wiener (STFT de 2048 con ventana de Hann y solape del 75 %, suelo
  de reducción, suavizado entre bins y en el tiempo, que sube más deprisa que baja). En la prueba (nota con armónicos
  y ruido blanco), la relación señal/ruido pasa de 18,5 a 30,4 dB, el ruido solo baja de −34 a −54 dBFS y la nota
  pierde 0,1 dB. Con ruido que cambia (gente, tráfico) hace mucho menos; no es una IA de limpieza de voz.
- Velocidad (compilación optimizada, un núcleo del entorno de pruebas): quitar ruido, unos 2 s por minuto de audio
  estéreo; normalizar a sonoridad, unos 2 s por minuto.
- El documento es un búfer inmutable compartido: cada cambio crea uno nuevo y el anterior pasa a la pila de deshacer
  (hasta 1,5 GB y 200 pasos) sin copias para el reproductor.
- Guardar escribe en un archivo temporal al lado del destino y lo sustituye al final (`src/media/AudioFileWriter`,
  común con Masterizar).
- Panel Procesar (`modules/editor/EditorProcessing`, `EditorProcessPanel`): el reproductor del editor es un
  `PracticePlayer` que lee el audio compartido del documento sin copias y, con tempo 1 y tono 0, directamente
  (interpolación de Hermite, exacto en posiciones enteras); con tempo o tono pasa por Signalsmith Stretch, y la
  velocidad se suma a los dos. Tras el reproductor, la cadena de efectos del editor (`AudioEngine::getEditorChain`,
  la misma `EffectChain` del estudio) y la ganancia y el panorama, solo con la escucha previa activa y la página a la
  vista. Aplicar hace lo mismo fuera de línea en un hilo: tempo y tono con el mismo estirador (`PracticePlayer::render`),
  solo velocidad con remuestreo, efectos con la cadena tomada en exclusiva (`EditorChainLease`: el hilo de audio deja de
  usarla y el dispositivo no la reprepara mientras tanto), retardo de los pedales compensado y cola hasta -90 dB si se
  procesa hasta el final. Probado: limitador sin ganancia = la misma onda en su sitio (error 0); velocidad 200 % = la
  mitad de muestras y el doble de frecuencia exactos; tempo 50 % = el doble de largo a 440 Hz; tono +12 = 880,5 Hz.
- Remuestreo propio (pegar entre frecuencias y velocidad): sinc con ventana de Kaiser de 48 pasos por lado, filtro
  antiplegado al reducir. Error máximo 3·10⁻⁶ en 44,1 → 48 kHz; 23 kHz al pasar de 96 a 44,1 kHz queda a -100 dB.
  Sustituye al `WindowedSincInterpolator` de JUCE, que retrasaba 100 muestras lo pegado, perdía el final y tenía un
  error de unos -40 dB.

## Separar pistas

- Abre una canción o un vídeo (o arrástralo) y pulsa **Separar**. Sale en cuatro pistas (batería, bajo, otros
  y voz) o en seis con el modelo de 6 pistas (además guitarra y piano), que se guardan solas en WAV en `Documentos\AudioMasterTool\Separaciones\<canción>`.
- Marca las pistas que quieras oír (o elige *Sin voz (karaoke)*, *Solo la voz*, *Sin batería*...) y llévalas a
  **Práctica** (tempo, tono y bucle), al **estudio** (una pista por cada una) o a un WAV con la mezcla.
- Modelos: **HT-Demucs** de Meta en formato ONNX, exportados por StemSplitio en Hugging Face (licencia MIT). Se elige
  en la lista *Modelo*:
  - *HT-Demucs (4 pistas)* (`StemSplitio/htdemucs-onnx`): el más rápido.
  - *HT-Demucs afinado* (`StemSplitio/htdemucs-ft-onnx`): un especialista por pista; según los autores de Demucs tarda
    unas cuatro veces más y puede que separe algo mejor.
  - *HT-Demucs de 6 pistas* (`StemSplitio/htdemucs-6s-onnx`): añade guitarra y piano; los autores avisan de que la
    guitarra sale aceptable pero el piano aún no funciona bien.
  No vienen con el programa: cada uno se descarga una vez con el botón *Descargar modelo*, fijado a una versión concreta
  del repositorio y comprobando la huella SHA-256 de cada archivo. Se guardan en `%APPDATA%\AudioMasterTool\Modelos`.
- Se ejecuta con **ONNX Runtime 1.22** (MIT), que va junto al ejecutable. Con *Usar la tarjeta gráfica* se usa
  **DirectML** (tarjetas AMD, Intel o NVIDIA con DirectX 12); si no está disponible o falla, se usa el procesador, que
  es bastante más lento (varios minutos por canción), también si la tarjeta falla a mitad: se sigue desde ese trozo.
  Va con **DirectML 1.15.4** (la versión que exige ONNX Runtime 1.22), no con la más antigua que trae Windows.
- **Alta calidad**: tres pasadas con la canción desplazada (0, 1/6 y 1/3 de segundo) y promedio de los resultados, el
  "shift trick" de Demucs (su artículo de 2019 midió casi +0,3 dB de SDR con 10 pasadas en el Demucs original; no está
  medido aquí con HT-Demucs). Tarda unas tres veces más.
- La canción no sale de tu equipo. Respeta los derechos de autor de lo que separes.

## Descargas

- **Desde una página web**: pega la dirección de la página y elige audio MP3, audio WAV o vídeo MP4. Lo descargado va a `Documentos\AudioMasterTool\Descargas` y se puede abrir
  directamente en Práctica o en el Separador.
- Usa **yt-dlp** (dominio público), que no viene con el programa: el botón *Instalar yt-dlp* lo baja de sus versiones
  publicadas en GitHub comprobando su huella SHA-256 (`SHA2-256SUMS`) y lo guarda en `%APPDATA%\AudioMasterTool\Herramientas`.
  Las webs cambian a menudo; si una deja de funcionar, pulsa *Actualizar yt-dlp*. Necesita el FFmpeg del conversor.
- **Desde un vídeo de tu equipo**: elige o arrastra el vídeo y se saca su audio a MP3 (320 kbps) o WAV (24 bits),
  sin tocar el original. (El conversor también lo hace, por lotes y a más formatos.)
- **Aviso legal**: descarga solo contenido tuyo, con licencia libre o con permiso de su autor. Las condiciones de
  muchas webs prohíben descargar sin un botón de descarga autorizado; el uso que hagas es responsabilidad tuya.

## Partituras

- **Partes**: cada una con su notación (pentagrama, tablatura o percusión), clave, afinación (guitarra estándar, Drop D,
  DADGAD, 7 cuerdas, bajo de 4 y 5, ukelele...), transposición (instrumentos en Si♭, Mi♭, Fa) e instrumento: el sonido
  incluido o cualquier SFZ, SoundFont (con su programa General MIDI) o VST3 de la biblioteca. Volumen, M (silencio) y S (solo).
- **Escribir** (botón *Escribir* o tecla N): clic en el pentagrama para poner la nota con la figura elegida.
  Teclado: A–G notas (Mayús+letra = añadir al acorde), 1–7 figuras (1 semifusa … 5 negra … 7 redonda), `.` puntillo,
  Ctrl+3 tresillo, 0 silencio, ↑↓ semitono, Ctrl+↑↓ octava, J enarmonía, `+` ligadura, V voz 1/2, Supr borrar,
  ←→ moverse, Ctrl+Z / Ctrl+Y deshacer y rehacer, Espacio reproducir. Las notas largas que no caben se ligan solas al
  compás siguiente.
- **Tablatura**: las cifras son trastes (dos cifras seguidas, p. ej. 1 y 2 = traste 12), Mayús+↑↓ elige la cuerda,
  Alt+↑↓ pasa la nota a otra cuerda, X silencio; las figuras con Alt+1–7 o los botones.
- **Batería**: B bombo, S caja, A aro, H charles, O charles abierto, P charles con pie, C crash, R ride, G campana,
  X splash, T / M / L toms, F timbal base, W cencerro (Mayús = a la vez). Clic en el pentagrama también vale.
- **Teclado MIDI**: *MIDI paso a paso* escribe cada nota o acorde que tocas. *Grabar* (●) graba en la parte del cursor desde
  su compás, con clic y un compás de cuenta previa; al parar se cuantiza (semicorcheas o tresillos, lo que encaje mejor).
- **Cifrado**, **compás**, **armadura** y **tempo** desde el compás del cursor (botones o clic derecho).
- **Archivos**: guarda en MusicXML (`Documentos\AudioMasterTool\Partituras`), que abre MuseScore; abre MusicXML, `.mxl`
  y MIDI. El instrumento, volumen y panorama de cada parte se guardan en el propio archivo.
- **Exportar**: PDF vectorial (A4), MusicXML, MIDI, audio WAV con los instrumentos elegidos y *Al estudio* (pista nueva).
- **Importar de la caja de ritmos**: añade el ritmo (patrón o canción) como parte de batería escrita.
- Tipografía musical Bravura (SIL OFL), incluida en el programa.

### Transcribir una grabación (IA)

- *Importar → Transcribir una grabación con IA*: elige un audio o un vídeo. También desde el separador, con
  *A partitura...* en una pista o *A partitura las marcadas* para varias a la vez (ver abajo).
- Se analiza en tu equipo con **Basic Pitch** de Spotify (modelo de 230 KB incluido en el programa, Apache-2.0) y
  ONNX Runtime: unos segundos por canción. Se detecta el **tempo** y dónde cae el **primer tiempo**, y la
  **tonalidad** probable a partir de las notas.
- En el panel eliges el instrumento (piano a dos manos, guitarra, bajo, voz o melodía, otro), la sensibilidad, los
  ataques y la nota más corta (se vuelve a calcular al momento), el tempo (con /2 y x2 si sale al doble o a la mitad),
  el primer tiempo, el compás y la armadura. Luego: **partitura nueva**, **añadir las partes a la actual** (con su
  tempo) o **guardar un MIDI sin cuantizar** (tiempos reales e inflexiones de tono, para otro programa).
- Funciona mejor con un solo instrumento: si la canción tiene varios, sepárala antes. Con sonidos muy brillantes
  puede añadir algún armónico (una nota una octava o una quinta por encima, más débil): baja la sensibilidad.

### Transcribir las pistas separadas (y la batería)

- En *Separar pistas*, **A partitura las marcadas** lleva todas las pistas marcadas a la vez: un panel con una fila por
  pista (si entra, su instrumento y su sensibilidad) y el tempo, el primer tiempo, el compás y la armadura comunes, para
  que las partes cuadren compás a compás. Cada pista pasa a una parte de la misma partitura (hasta 16), o a un MIDI de
  tipo 1 con una pista por cada una (la batería por el canal 10).
- El tempo sale de la mezcla de todas las pistas; la tonalidad, de las notas de todas menos la batería.
- **Batería** (`src/transcription/DrumTranscription`, C++ puro, con tests): factorización no negativa semiadaptativa
  (NMF con divergencia KL, Dittmar y Gärtner 2014) sobre 48 bandas logarítmicas de 30 Hz a 16 kHz cada 5 ms, con
  plantillas de bombo, caja, charles y platos sacadas de la batería sintetizada del programa y dos componentes libres
  para lo demás. Los golpes se buscan en la subida de cada activación (umbral adaptativo con mediana móvil), con
  comprobaciones de graves para el bombo y de cuerpo para la caja, sin ecos de un golpe en otro instrumento; el charles
  abierto y el crash se distinguen por lo que dura el sonido. Salen bombo, caja, charles cerrado y abierto y crash.
- Probado con ritmos sintéticos de los tres kits del programa: F1 de 0,95 o más en bombo, caja y charles. Con el kit
  desafinado y restos de bajo, 0,9 o más en caja y charles y unos 0,79 en el bombo del 808. Limitaciones
  conocidas: no reconoce toms ni ride; si la caja y el charles suenan a la vez puede escribir un charles que no estaba.
  **No se ha medido con grabaciones reales separadas**: es un punto de partida que hay que revisar de oído.

## Caja de ritmos

- **Rejilla**: clic en un paso = golpe normal; más clics = acento → suave → nada. Clic derecho (o Ctrl) borra; arrastrando
  se pintan o borran varios. ▶ en cada carril lo prueba; M silencia, S deja solo; la barra ajusta el volumen;
  clic en el nombre para cambiar sonido, nota MIDI, panorama o nombre.
- **Patrones A–P**: cada uno con su compás (por ejemplo 7/8 o 5/4), pasos por pulso (corcheas, semicorcheas, tresillos,
  seisillos, fusas), número de compases y swing (50 % recto, 66 % ≈ shuffle). Si está sonando, el cambio de patrón
  se hace al terminar el patrón en curso. *Ritmos* carga uno de fábrica y pone su tempo (se puede cambiar después):
  rock, hard rock, punk, metal, pop, balada, Motown, soul, funk, shuffle, blues 12/8, swing, hip hop, trap, reguetón,
  house, techno, disco, breakbeat, drum and bass, dubstep, reggae, son clave, bossa nova, samba, cumbia, rumba
  flamenca, country, marcha, polka, vals, 6/8, 5/4, 7/8, 9/8, cuenta con baquetas, redobles y final con crash. Si el
  ritmo usa un sonido que no está en tus carriles, se añade solo.
- **Canción**: en modo *Canción* suena la secuencia de fichas (patrón × repeticiones); clic en una ficha para cambiarla.
- **Sonido**: kit sintetizado incluido (sin muestras, sin licencias) o cualquier instrumento de la biblioteca. Los
  instrumentos reciben las notas por el canal 10 con la numeración General MIDI (36 bombo, 38 caja, 42 charles...),
  la de los SoundFont General MIDI como GeneralUser GS. Si un kit SFZ o un plugin usa otras notas, cámbialas en el
  menú de cada carril (*Nota MIDI*).
- **Con el estudio**: cada uno tiene su reproductor y su tempo. Para grabarla, crea una pista *Caja de ritmos* en el
  estudio, ármala y graba: solo entonces toca a la vez, con el tempo del estudio y desde el compás 1 (calla durante la
  cuenta previa), y la toma queda alineada sin latencia. También puedes usar *Al estudio*, que genera el ritmo y lo añade como pista nueva
  (si el proyecto está vacío, el estudio adopta su tempo).
- **Archivos**: *Archivo* guarda y abre ritmos (`.amtritmo` en `Documentos\AudioMasterTool\Ritmos`); la sesión se
  guarda sola al cerrar. *Exportar* genera WAV de 24 bits o MIDI (tipo 0, canal 10, con tempo y cambios de compás).

| Tecla (Caja de ritmos) | Acción |
|---|---|
| Espacio | Reproducir / parar |

## Biblioteca descargable

En *Biblioteca* hay pianos, pianos eléctricos, guitarras, bajos, baterías, cuerdas, vientos, un SoundFont General MIDI
completo (GeneralUser GS) y los plugins Dexed, Dragonfly Reverb y Surge XT. Se instalan en
`Documentos\AudioMasterTool\Biblioteca` (instrumentos) y `Documentos\AudioMasterTool\Plugins` (plugins) y se añaden solos
a la biblioteca de *Instrumentos* y a la pedalera.

- Cada descarga se verifica antes de instalar: la huella SHA-256 (archivos y plugins) o el commit exacto del repositorio
  (bibliotecas de GitHub). Si no coincide, no se instala nada. La extracción se hace en una carpeta temporal y nunca
  puede escribir fuera de la carpeta de instalación.
- Junto a cada contenido se guarda `LICENCIA.txt` con el autor, la licencia y el texto de atribución.
- Etiquetas: **Uso libre** (CC0, dominio público, Unlicense, GPL de plugins, GeneralUser GS: puedes publicar y vender
  lo que hagas), **Libre citando al autor** (CC BY: cita al autor, botón *Atribución*), **Con condiciones** (CC BY-SA,
  Rickenbacker 4001: lee sus condiciones) y **Licencia desconocida** (lo que añades tú). En *Instrumentos* cada entrada
  muestra su etiqueta. Es una guía: el texto de cada licencia es el que vale.

### Buscar en Internet

La pestaña *Buscar en Internet* busca en GitHub repositorios con bibliotecas SFZ o SoundFont (por ejemplo *piano*,
*guitar*, *drums*, *strings*). La pestaña *Catálogo revisado* filtra el catálogo por nombre, autor o tipo.

- Se descarga exactamente el commit que hay en ese momento y se comprueba antes de instalar, igual que en el catálogo.
- Se rechaza lo que no sirve: repositorios sin archivos `.sfz` ni `.sf2`, o con las muestras en **Git LFS** (GitHub no
  las incluye en la descarga; en ese caso se avisa para descargarlo desde su página).
- **La licencia es la que declara el repositorio en GitHub y nadie la ha revisado a mano.** Sin licencia declarada se
  marca *Licencia desconocida*: úsalo solo en privado hasta comprobarla en su página (botón *Página*).
- La búsqueda usa la API pública de GitHub sin cuenta, que admite unas 10 búsquedas por minuto.

## Conversor

- Arrastra archivos o carpetas a la lista (o usa *Añadir archivos…* / *Añadir carpeta…*).
- Elige formato y calidad, y pulsa **Convertir**. Doble clic en un archivo terminado lo muestra en su carpeta.
- Mientras convierte se escribe en `nombre.ext.amtpart` y solo al terminar bien se renombra: un error o
  una cancelación nunca deja archivos a medias ni estropea uno que ya existía. El archivo original nunca se sobrescribe.
- Los `.raw` / `.pcm` no tienen cabecera: su formato, frecuencia y canales se indican en *Entrada RAW*.
- MP3 (hasta 48 kHz), AAC (hasta 96 kHz) y Opus (8–48 kHz) solo admiten algunas frecuencias; si eliges otra se usa la más cercana.

FFmpeg va en la carpeta `ffmpeg` junto al `.exe` (se descarga y copia solo al compilar). Si falta,
el conversor lo avisa y deja indicar otra carpeta con `ffmpeg.exe` y `ffprobe.exe`.

## Uso con IA: AudioMasterToolCLI y servidor MCP

`AudioMasterToolCLI` (se compila con la aplicación y se copia a su carpeta) expone sin interfaz **49 herramientas** con
argumentos y resultados en JSON, desde la línea de órdenes o como **servidor MCP** para un asistente de IA.

### Conectarlo a un asistente (Claude Desktop, Claude Code...)

En Claude Desktop, *Configuración → Desarrollador → Editar configuración* (`claude_desktop_config.json`):

```json
{ "mcpServers": { "audiomastertool": {
    "command": "C:\\Program Files\\AudioMasterTool\\AudioMasterToolCLI.exe",
    "args": ["--mcp", "--allow", "C:\\Users\\yo\\Music\\IA"] } } }
```

En Windows lo hace solo `conectar-con-claude.ps1` (en `packaging/` y en el paquete, junto al programa): con Claude
cerrado, `powershell -ExecutionPolicy Bypass -File conectar-con-claude.ps1` añade la entrada sin tocar el resto de la
configuración (guarda una copia), usa `Música\IA` como carpeta permitida (`-Carpeta` para otra) y comprueba que el
programa es de una versión con las herramientas para componer. A mano:

Cambia las rutas por las tuyas: `command` es donde está `AudioMasterToolCLI.exe` (junto a `AudioMasterTool.exe`) y
`--allow` la carpeta donde la IA puede leer y escribir (se puede repetir). Reinicia el asistente y pídele, por ejemplo:
*«Hazme una balada pop en Do mayor a 92 BPM con piano, bajo, cuerdas y batería, con intro, estrofa y estribillo, y
exporta la mezcla masterizada»*.

### Herramientas

| Grupo | Herramientas |
|---|---|
| Audio | `audio_info`, `analyze_audio` (tempo, compás, tonalidad, acordes, sonoridad), `measure_loudness`, `list_mastering_presets`, `master_audio`, `convert_audio`, `read_tags`, `write_tags` |
| Catálogos | `list_instruments` (incluidos, SoundFont/SFZ de la biblioteca y lista General MIDI), `list_effects` (32 pedales con sus mandos y 56 presets), `list_styles` (estilos de acordes y bajo, 42 ritmos de batería, nombres de la batería) |
| Proyecto | `create_project`, `get_project`, `set_project` (tempo, compás, volumen general, título, tonalidad, notas y letra) |
| Exportar | `render_mix` (la mezcla) y `render_stems` (pistas o grupos por separado, alineados desde el segundo 0), en segundo plano: devuelven un identificador; `render_status` (progreso y resultado) y `render_cancel` |
| Automatizar | `write_automation`, `read_automation`, `clear_automation` (volumen, panorama, envíos, pedales y máster, por compases y pulsos) |
| Pistas | `add_track` (midi, drums o audio, con instrumento), `set_track` (nombre, volumen, panorama, silencio, solo, instrumento, efectos), `remove_track`, `set_master` |
| Escribir | `write_chords` (progresión → notas en 8 estilos: bloque, colchón, corcheas, contratiempo, arpegios, rasgueo, balada), `write_bass` (7 estilos: mantenido, negras, corcheas, fundamental-quinta, octavas, caminante, sincopado), `write_drums` (ritmo de fábrica o patrón propio `x...x...`, redoble y platillo), `write_notes` (melodías nota a nota), `humanize_notes` (variar tiempo y fuerza de lo ya escrito), `edit_notes` (borrar, mover, transportar o cambiar la fuerza por filtro), `write_controls` (expresión, modulación, pedal), `read_notes` |
| Estructura | `copy_bars` (repetir estrofas y estribillos), `clear_bars`, `set_sections` (nombres y energía), `import_audio` (por ejemplo una voz grabada), `edit_clip` (recortar, fundir, estirar, transportar, invertir, dividir) |
| Revisar | `measure_mix` (cada pista por secciones y qué tapa a la protagonista), `compare_audio` (con una referencia, a igual sonoridad), `check_song` (choques, monotonía, huecos, registros) |
| Seguridad del trabajo | `batch` (varias órdenes, todas o ninguna), `undo`, `duplicate_project`, y `simulate: true` en las que cambian el proyecto |
| Biblioteca | `scan_library` (busca instrumentos nuevos) |

Cómo trabaja:

- Los tiempos van en **compases y pulsos**: `bar` (desde 1) dice dónde empieza lo que se escribe y las notas llevan
  `start` y `length` en pulsos desde ahí. Las notas se escriben `"C4"` (Do central), `"F#3"`, `"Sib2"` o con su número MIDI.
- Las progresiones se escriben como en un cancionero: `"Am F C G"` (un acorde por compás), `"Am | F G | C"` (barras de
  compás), `"Am:2 F:2"` (pulsos); cifrado inglés o español (`Lam`, `Sol7`, `Do/Mi`). Los acordes se enlazan (cada uno en
  la inversión más cercana al anterior) y, si la canción tiene tonalidad, la respuesta da sus grados (`Am (vi)`).
- Escribir en un tramo **sustituye** lo que hubiera en él (o lo conserva con `mode: "merge"`); `humanize` añade
  pequeñas variaciones de fuerza y tiempo para que no suene a máquina, y `timing_ms`, `velocity_variation` y `step_offsets_ms` las dan
  con unidades. Ninguna nota sale de su compás y la misma `seed` da siempre lo mismo.
- `copy_bars` y `clear_bars` no tocan la automatización salvo con `automation: true` (y avisan si la hay). Si `set_track` cambia la cadena de
  efectos, las curvas de los pedales que siguen se conservan y las de los demás se quitan, con aviso (`removed_automation`).
- Cambiar el tempo con `set_project` mueve y estira las notas para que sigan en sus compases. Si hay audio, se pide `audio`: `stretch` (se estira
  sin cambiar el tono) o `keep` (se queda en los mismos segundos).
- Las notas admiten `bend` (puntos en semitonos), `vibrato` y `articulation` (la tecla que la elige en un SFZ, por su nombre). El sintetizador
  (`{"source":"synth"}`) tiene 45 mandos que se ponen con `params` y se automatizan como `synth.cutoff`.
- `render_mix` y `render_stems` admiten `from_bar` y `bars`: calculan solo ese trozo, con los ecos y los compresores ya en marcha. Donde se pide un
  compás vale también el nombre de una sección (`"Estribillo 2"`).
- Los instrumentos de la biblioteca se miden una vez y se igualan de nivel (`gain_db` lo cambia), y las pistas nuevas empiezan a -10 dB.
- El proyecto es un proyecto normal del Estudio: se abre en el programa (*Estudio → Abrir*) para escucharlo y seguir
  a mano. **Si está abierto mientras la IA trabaja, el Estudio carga cada cambio solo** (si tú tienes cambios sin
  guardar, pregunta antes). Los datos de la canción (título, artista, tonalidad, notas y letra) quedan en
  `cancion.json`, dentro de la carpeta del proyecto.
- Para comprobar su trabajo, la IA puede exportar con `render_mix`, esperar a que termine con `render_status` y pasarle `analyze_audio` (tempo, tonalidad y
  acordes de lo que suena de verdad) y `measure_loudness`; después, `master_audio`.

Sonidos: sin nada instalado hay un sintetizador sencillo y una batería sintetizada. Para piano, bajo, cuerdas, vientos y
batería realistas, descarga **GeneralUser GS** en *Biblioteca* (dentro del programa): la IA lo usa con
`{"source":"library","name":"GeneralUser GS","gm_program":N}` (los 128 programas General MIDI). El servidor solo lee
los SoundFont y SFZ que están en la biblioteca del programa (`library.xml`) o, por su ruta (`path`), en las carpetas permitidas; los plugins VST3 se usan desde el programa.
**Voz cantada**: `sing_lyrics` canta una letra con la melodía de una pista MIDI y `list_voices` dice si la voz está instalada. Usa CHiAKi, que
el usuario instala una vez desde el Estudio (*Cantar con letra...*), con el instalador o con `AudioMasterToolCLI install-voice --accept-terms`.
Al publicar hay que poner el crédito: *Vocal: CHiAKi (DiffSinger)*.

**Música con IA**: `generate_music` hace que un modelo (ACE-Step 1.5, MIT) vuelva a tocar unas pistas con un sonido más real, o cree música instrumental desde una
descripción. `list_music_models` dice si está instalado y qué tarjeta gráfica hay. Funciona en el equipo con Vulkan (AMD, NVIDIA o Intel) y solo en Windows. El modelo lo
instala el usuario desde el Estudio (*Pista → Música con IA...*, que también parte de cero o de un archivo de audio) o con `AudioMasterToolCLI install-music [ace-step-turbo|ace-step-xl-turbo]` (6,2 o 10,7 GB).

### Línea de órdenes

- `AudioMasterToolCLI analyze <archivo>` (también `info`, `loudness`, `tags`, `presets`), `call <herramienta> '<json>'`
  y `--list-tools` (definiciones con JSON Schema). `--library <archivo>` usa otro `library.xml`.
- `AudioMasterToolCLI --mcp [--allow <carpeta>]...`: servidor MCP por stdio (`src/ai/McpServer`), JSON-RPC 2.0 de una
  línea por mensaje. Sirve a clientes antiguos (saludo `initialize`, versiones 2025-11-25, 2025-06-18, 2025-03-26 y
  2024-11-05) y a los de la revisión 2026-07-28 (sin saludo, versión en `_meta` de cada petición, `server/discover`,
  `resultType`, error -32022 con las versiones admitidas). Las herramientas se ejecutan en un hilo propio, de una en
  una (cola de 8): admite `notifications/cancelled` y manda `notifications/progress` si la petición trae
  `progressToken`. Las instrucciones del servidor explican a la IA el flujo para componer.
- Seguridad: rutas completas; con `--allow` solo se lee y escribe dentro de esas carpetas (se resuelven enlaces y
  `..`); sin `--allow` no se escribe nada. Nunca se sobrescribe ni se toca el original (si el destino existe se usa un
  nombre libre y se devuelve). `write_tags` es la única que modifica un archivo de audio, y lo hace sobre una copia que
  se comprueba. Los proyectos solo se crean en carpetas nuevas y solo aceptan tomas de dentro de su carpeta. Se
  rechazan argumentos desconocidos y valores fuera de rango.
- Pruebas: `python tests/cli/mcp_smoke.py <AudioMasterToolCLI>` (saludo, versiones, errores, progreso, cancelación,
  carpetas permitidas, no sobrescribir, etiquetas y conversión) y `python tests/cli/compose_e2e.py <AudioMasterToolCLI>`
  (compone una canción entera, la mezcla, la exporta y comprueba con el análisis que el tempo y la tonalidad son los
  escritos). GitHub Actions las pasa en Windows en cada compilación.

## Compilar en Windows

Requisitos (gratis):

1. **Visual Studio 2022 o 2026 (Community)** con la carga de trabajo
   **"Desarrollo para el escritorio con C++"** (incluye CMake, Ninja y el compilador).
2. **Git para Windows**.

Pasos:

1. Visual Studio → *Clonar un repositorio* → `https://github.com/AudioMasterTool/AudioMasterTool`.
2. Visual Studio detecta `CMakePresets.json` y configura solo. La primera vez descarga JUCE,
   sfizz, TinySoundFont, Signalsmith Stretch, ONNX Runtime y FFmpeg (unos minutos; necesita Internet). En la ventana **Salida → CMake** debe terminar con
   `CMake generation finished`.
3. En la barra superior elige el preset **Windows x64 Release** (o Debug para depurar).
4. Elige el objetivo **AudioMasterTool.exe** y pulsa ▶.

Tests: menú *Prueba* → *Explorador de pruebas* → *Ejecutar todas*.

Desde la terminal ("Developer PowerShell for VS"):

```powershell
cmake --preset windows-release
cmake --build --preset release
ctest --preset tests
```

El ejecutable queda en `build\windows-release\AudioMasterTool_artefacts\Release\AudioMasterTool.exe`,
con la carpeta `ffmpeg`, `onnxruntime.dll`, las DLL de Visual C++ y los archivos de licencias al lado. Para llevarlo a otro PC copia todo junto.

**ASIO**: con una interfaz de audio que tenga controlador ASIO (o con ASIO4ALL / FlexASIO), elige *ASIO* en *Ajustes*
para tocar con la menor latencia (guitarra con efectos en directo, grabación). Las cabeceras del SDK de ASIO de
Steinberg vienen con JUCE y se usan bajo su licencia GPLv3, compatible con la AGPLv3 del programa (opción de CMake
`AMT_ASIO`, activada).

Opciones de CMake: `AMT_BLUETOOTH_MIDI` (por defecto ON) activa los teclados MIDI por Bluetooth con la API
WinRT de Windows, que JUCE marca como experimental; si diera problemas al compilar, se puede poner a OFF.
`AMT_ONNXRUNTIME` (ON) descarga ONNX Runtime 1.22 con DirectML para el separador de pistas (paquete oficial de
Microsoft, comprobado con SHA-256) y DirectML 1.15.4 (`Microsoft.AI.DirectML` de NuGet, unos 200 MB la primera vez,
también comprobado con SHA-256; solo se usa su `DirectML.dll`); con OFF el programa compila sin separador ni transcriptor.
No necesita instalar nada más: el runtime de C++ va enlazado dentro, y las DLL de Visual C++ que necesita ONNX Runtime
se copian solas junto al ejecutable.

JUCE se descarga en `build\<preset>\_deps\juce-src`. Si esa carpeta existe y tiene `modules\`, la descarga fue bien.

## Actualizaciones

En *Acerca de* se comprueba si hay una versión nueva (y, si se deja marcado, una vez al día al abrir el programa).

**Actualización sola** (opción *Descargar las versiones nuevas e instalarlas solas al cerrar el programa*, marcada de serie):
cuando la comprobación diaria encuentra una versión nueva, la descarga en segundo plano, la comprueba y la deja
preparada; al cerrar el programa se instala y la próxima vez que se abra ya está al día (no se vuelve a abrir solo).
*Descargar e instalar* / *Instalar ya* lo hace en el momento y reabre el programa.

1. Descarga el paquete de la última versión publicada en GitHub (las de prueba y los borradores se ignoran).
2. Comprueba su huella SHA-256 (la que calcula GitHub para cada archivo publicado, o la de `SHA256SUMS.txt`).
   Sin huella o si no coincide, no se instala nada.
3. Lo extrae en `%APPDATA%\AudioMasterTool\Actualizaciones\<versión>` y, al cerrar el programa, un script de PowerShell
   espera a que se cierre y copia los archivos nuevos sobre los del programa, guardando antes una copia de cada uno;
   si algo falla, deja todo como estaba. El registro queda en `Actualizaciones\actualizacion.log`. Las versiones ya
   instaladas se borran de esa carpeta al arrancar.

Ajustes, proyectos, ritmos, presets y bibliotecas están en otras carpetas y no se tocan. Si el programa está en una
carpeta protegida (por ejemplo `Archivos de programa`), no puede actualizarse solo: ponlo en una carpeta tuya. Por eso
el instalador lo pone en la carpeta del usuario (`%LOCALAPPDATA%\Programs\AudioMasterTool`) y no pide administrador.

### Publicar una versión

Requisitos: el repositorio debe ser **público** (la consulta se hace sin cuenta) y `AMT_UPDATE_REPOSITORY`
(en `CMakeLists.txt`) tiene que ser exactamente `usuario/repositorio` de GitHub.

Con GitHub Actions (recomendado):

1. Sube el número en `CMakeLists.txt` (`project(AudioMasterTool VERSION x.y.z ...)`) y escribe las notas en
   `packaging/notas/vx.y.z.md`: la primera línea (`# Título`) es el título de la *Release* y el resto, su descripción
   (el programa la muestra en *Acerca de*). Sin ese archivo, GitHub genera las notas a partir de los cambios. Haz `push`.
2. Crea y sube la etiqueta: `git tag vx.y.z` y `git push origin vx.y.z`. El workflow comprueba que la etiqueta
   coincide con la versión, compila, pasa los tests, ejecuta `packaging\empaquetar.ps1` y `packaging\crear-instalador.ps1`
   y publica la *Release* con `AudioMasterTool-Setup.exe`, `AudioMasterTool-windows-x64.zip` y `SHA256SUMS.txt`.
   Los programas ya instalados la encuentran solos (se actualizan con el `.zip`).

El icono (ejecutable, instalador y accesos) está en `packaging/icono/`. Para cambiarlo, edita y ejecuta
`python packaging/icono/generar-icono.py` (necesita `pip install cairocffi pillow`): genera el `.ico`, los PNG del
ejecutable y las imágenes del asistente del instalador con los colores del programa.

A mano: compila en Release, ejecuta `powershell -ExecutionPolicy Bypass -File packaging\empaquetar.ps1` (deja en
`dist\` el paquete con el programa, la herramienta de consola, DLL, FFmpeg, licencias, README y manuales, y
`SHA256SUMS.txt`), después `powershell -ExecutionPolicy Bypass -File packaging\crear-instalador.ps1` (necesita
[Inno Setup 6](https://jrsoftware.org/isdl.php), gratuito, solo en el equipo que crea el instalador; añade
`AudioMasterTool-Setup.exe` y su huella) y publica una *Release* con la etiqueta `vx.y.z` adjuntando los tres
archivos (sin marcar *pre-release*).

El repositorio y el nombre del paquete se pueden cambiar al configurar CMake (`AMT_UPDATE_REPOSITORY`,
`AMT_UPDATE_PACKAGE`).

## Compilación automática (GitHub Actions)

El archivo `.github/workflows/build-windows.yml` le dice a GitHub qué hacer. Cada `push` a `main` y cada *pull request*
arranca una máquina Windows en los servidores de GitHub que descarga el código, lo compila, pasa todas las pruebas
(`amt_tests`, `amt_dj_tests` y las del servidor MCP) y deja el instalador y el paquete completo (`Setup.exe`, `.zip` y `SHA256SUMS.txt`) en la pestaña **Actions** del
repositorio (sección *Artifacts* de la ejecución, 30 días). También prueba el servidor MCP:
`tests/cli/compose_e2e.py` compone una canción con sus herramientas, como lo haría una IA, la exporta y comprueba su
tempo y su tonalidad con el análisis. Si algo no compila o una prueba falla, la ejecución sale en
rojo y GitHub avisa por correo. Al subir una etiqueta `vX.Y.Z` se publica además la *Release* que usan las
actualizaciones automáticas.

## Manual

`docs/Manual-AudioMasterTool.html` (interactivo, con buscador; un solo archivo que se abre en cualquier navegador) y
`docs/Folleto-AudioMasterTool.pdf` (folleto con todo lo que hace el programa), y sus versiones en inglés
`docs/Manual-AudioMasterTool-EN.html` y `docs/Brochure-AudioMasterTool.pdf`. El manual para técnicos de sonido es
`docs/Manual-Tecnico-AudioMasterTool.pdf` (`docs/Technical-Manual-AudioMasterTool.pdf` en inglés). Se generan los seis con
`python docs/fuente/generar_manuales.py` (`--idioma es` o `--idioma en` para uno solo) a partir de:

- la ayuda del programa (`resources/help/ayuda.md` y `help-en.md`) y el curso (`resources/learn/aprender.md` y
  `learn-en.md`), los mismos textos que ven las páginas «Ayuda» y «Aprender»;
- el catálogo de pedales y presets (`docs/fuente/pedales.json` y `pedales-en.json`, que escribe el propio programa con
  `AudioMasterTool --lang es --export-pedals docs/fuente/pedales.json` y `--lang en ... pedales-en.json`: nombres,
  rangos y valores reales);
- las recetas de `docs/fuente/posibilidades.md` (y `posibilidades-en.md`), las plantillas `plantilla-*.html` (y `-en`),
  la lista de herramientas de `src/app/ToolCatalog.cpp` (en inglés, con `resources/i18n/en.json`), las capturas de
  `docs/fuente/capturas` y `capturas-en` (`--lang es|en --snapshot carpeta`) y los iconos (`--export-icons carpeta`).

- `docs/fuente/manual-tecnico.md` (y `manual-tecnico-en.md`) para el manual técnico, que además toma trozos de la ayuda y `LIMITACIONES.md`.

Los PDF necesitan Google Chrome o Microsoft Edge instalado; con `pip install pypdf`, el índice del manual técnico lleva los números de página.

## Estructura

```
src/dsp/        Algoritmos puros en C++ (sin JUCE), cubiertos por tests
src/convert/    Lógica del conversor sin JUCE (argumentos de FFmpeg, progreso, nombres), con tests
src/midi/       Cola de MIDI hacia el hilo de audio (sin bloqueos), con tests
src/library/    Catálogo de la biblioteca (con tests) y gestor de escaneo y carga
src/instruments/ Instrumentos (incluido, SFZ, SoundFont, VST3) y su alojamiento en el motor
src/dsp/fx/     Efectos de pedal y presets (C++ puro, con tests)
src/plugins/    Plugins VST3 en un proceso aparte: memoria compartida, mensajes y recuperación
src/exchange/   Intercambio con otros programas: DAWproject y AAF, con tests
src/fx/         Cadena de efectos por pista (incluidos y VST3), cambios sin bloquear el audio
src/studio/     Estudio: línea de tiempo (con tests), tomas (en memoria y desde el disco), grabación, proyecto y exportación
src/drums/      Caja de ritmos: patrones, canción, ritmos de fábrica y MIDI (C++ puro, con tests) y su motor
src/practice/   Reproductor de práctica (tempo y tono con Signalsmith Stretch) y carga de canciones
src/separation/ Separador de pistas (HT-Demucs con ONNX Runtime) y descarga verificada del modelo
src/media/      Descargas de webs con yt-dlp y extracción del audio de vídeos
src/ml/         Carga de ONNX Runtime (compartida por el separador y el transcriptor)
src/transcription/ Transcripción con Basic Pitch: ventanas, decodificación a notas, tonalidad, partitura y MIDI
src/help/       Lectura y búsqueda del documento de ayuda (C++ puro, con tests)
src/i18n/       Idiomas: tabla de traducciones (C++ puro, con tests) y elección del idioma al arrancar
src/ai/         Herramientas sin interfaz (JSON): audio, composición en proyectos del Estudio y servidor MCP
src/compose/    Composición en C++ puro (con tests): notas y cifrados escritos, progresiones, acompañamientos, bajo y batería
src/cli/        AudioMasterToolCLI (línea de órdenes y servidor MCP por stdio)
src/dj/         Mesa de DJ: motor de cuatro platos, muestras, biblioteca (con tests), ondas y mapas MIDI de controladores
src/score/      Partituras: modelo, MIDI (C++ puro, con tests), MusicXML, dibujo, PDF y reproductor
src/core/       Motor de audio y comunicación entre hilos
src/update/     Versiones (C++ puro, con tests) y actualizaciones desde GitHub
packaging/      Script para crear el paquete de una versión
src/ui/         Tema visual (colores, tipografías, dibujo de placas, pantallas, pilotos e iconos)
resources/      Tipografías, modelo de transcripción, ayuda (help/), curso (learn/) y traducciones (i18n/) incluidos en el ejecutable
src/modules/learn/ Página «Aprender»: curso de autoproducción con progreso y prácticas
docs/           Manual, folleto, revisión técnica y sus fuentes (docs/fuente)
src/modules/    Un directorio por herramienta (inicio, metrónomo, afinador, conversor, ajustes…)
tests/          Tests unitarios (y tests/cli: prueba del servidor MCP)
```

Reglas de diseño:

- El hilo de audio nunca reserva memoria ni usa bloqueos.
- Toda la lógica de audio va en `src/dsp` y se prueba sin interfaz.
- Los textos de la interfaz se escriben en español con `ui::utf8 ("...")` (o el `u ("...")` de cada archivo), que los
  traduce con `amt::i18n::tr` al idioma elegido. La tabla español → inglés está en `resources/i18n/en.json`; lo que
  no está en ella se queda en español. Los datos (rutas, claves de ajustes, nombres de carpetas, identificadores de las
  herramientas de IA) no se traducen. El idioma se fija al arrancar y cambiarlo pide reiniciar.

## Datos guardados

Los ajustes se guardan en `%APPDATA%\AudioMasterTool\AudioMasterTool.settings` (el idioma, en `app.language`: `es` o `en`).
La partitura abierta se guarda al cerrar en `sesion-partitura.musicxml`, junto a los ajustes.
Los proyectos, las partituras, la biblioteca descargada, los plugins, los presets de pedalera (`Presets`) y las exportaciones van en
`Documentos\AudioMasterTool`.
Las actualizaciones descargadas van en `%APPDATA%\AudioMasterTool\Actualizaciones` (se puede borrar).
El modelo del separador va en `%APPDATA%\AudioMasterTool\Modelos` y yt-dlp en `%APPDATA%\AudioMasterTool\Herramientas`
(se pueden borrar; se vuelven a descargar desde el programa). Las separaciones y descargas, en `Documentos\AudioMasterTool`.
Para volver a la configuración inicial basta con borrar el archivo de ajustes.

## Licencia

AudioMasterTool es software libre bajo la **GNU Affero General Public License v3** ([`LICENSE`](LICENSE)).
Copyright © 2026 Carlos (ccorderodev). Puedes usarlo, estudiarlo, modificarlo y redistribuirlo; si distribuyes una
versión (modificada o no), debes ofrecer su código fuente bajo la misma licencia. JUCE se usa bajo su opción AGPLv3.
La música que hagas con el programa es tuya: la licencia afecta al código, no a tus grabaciones.

Autores, bibliotecas, modelos, tipografías e instrumentos de terceros, con sus licencias: [`CREDITOS.md`](CREDITOS.md).

Junto al ejecutable va `LICENCIAS-TERCEROS.txt` con las licencias de sfizz (BSD-2), TinySoundFont (MIT) y el resto
de bibliotecas incluidas, `ONNXRUNTIME-TERCEROS.txt` con los avisos de terceros de ONNX Runtime (MIT) y `DIRECTML-LICENCIA.txt` con la licencia
de DirectML (Microsoft; se puede redistribuir dentro de aplicaciones de aprendizaje automático para Windows).
El modelo Basic Pitch (Apache-2.0) va dentro del programa y su licencia y NOTICE están en `LICENCIAS-TERCEROS.txt`.
El modelo HT-Demucs (MIT) y yt-dlp (Unlicense) se descargan aparte desde el programa.

Las tipografías incluidas usan la licencia SIL Open Font License 1.1 (textos en `resources/fonts/OFL-*.txt`).

FFmpeg se incluye como programa aparte bajo LGPLv3 (compilación sin componentes GPL). En la carpeta
`ffmpeg` van su licencia y `FFMPEG-LEEME.txt` con la versión exacta y dónde descargar su código fuente.
