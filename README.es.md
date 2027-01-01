<img src="packaging/icono/icono-256.png" alt="Icono de AudioMasterTool" width="96" align="right">

# AudioMasterTool

[English](README.md) · **Español**

**Un estudio de música completo para Windows, libre y gratuito.** Graba, compón, mezcla, masteriza, practica y pincha
sin salir del programa, con inteligencia artificial que funciona en tu propio equipo.

[![Última versión](https://img.shields.io/github/v/release/AudioMasterTool/AudioMasterTool?label=versi%C3%B3n&color=c9963a)](https://github.com/AudioMasterTool/AudioMasterTool/releases/latest)
[![Compilación](https://github.com/AudioMasterTool/AudioMasterTool/actions/workflows/build-windows.yml/badge.svg?branch=main)](https://github.com/AudioMasterTool/AudioMasterTool/actions/workflows/build-windows.yml)
[![Licencia AGPLv3](https://img.shields.io/badge/licencia-AGPLv3-3f8f83)](LICENSE)

### [⬇ Descargar para Windows](https://github.com/AudioMasterTool/AudioMasterTool/releases/latest/download/AudioMasterTool-Setup.exe) · [📘 Guía de uso (PDF)](https://github.com/AudioMasterTool/AudioMasterTool/raw/main/docs/Guia-de-Uso-AudioMasterTool.pdf) · [📚 Toda la documentación](#documentación)

![El Estudio con una canción abierta: pistas, automatización, mezclador y explorador](docs/fuente/capturas/studio.jpg)

**En esta página**: [Documentación](#documentación) · [Instalar](#instalar) · [Primeros pasos](#primeros-pasos) ·
[Qué puedes hacer](#qué-puedes-hacer) · [Todas las herramientas](#todas-las-herramientas) · [Estado y límites](#estado-y-límites) ·
[Para desarrolladores](#para-desarrolladores) · [Licencia](#licencia-y-créditos)

## Documentación

Los enlaces descargan el archivo directamente.

| Documento | Qué trae | Descargar |
|---|---|---|
| **📘 Guía de uso** | Cómo se hace cada cosa, herramienta por herramienta. **Empieza por aquí.** 64 páginas. | [**⬇ Español** (PDF, 5,6 MB)](https://github.com/AudioMasterTool/AudioMasterTool/raw/main/docs/Guia-de-Uso-AudioMasterTool.pdf)<br>[⬇ English](https://github.com/AudioMasterTool/AudioMasterTool/raw/main/docs/User-Guide-AudioMasterTool.pdf) |
| **🎚️ Manual técnico** | Para técnicos de sonido: recorrido de la señal, valores internos, los 32 efectos con sus rangos y procedimientos de trabajo. 89 páginas. | [**⬇ Español** (PDF, 5,2 MB)](https://github.com/AudioMasterTool/AudioMasterTool/raw/main/docs/Manual-Tecnico-AudioMasterTool.pdf)<br>[⬇ English](https://github.com/AudioMasterTool/AudioMasterTool/raw/main/docs/Technical-Manual-AudioMasterTool.pdf) |
| **📄 Folleto** | Todo lo que hace el programa, de un vistazo. 12 páginas. | [**⬇ Español** (PDF, 2,7 MB)](https://github.com/AudioMasterTool/AudioMasterTool/raw/main/docs/Folleto-AudioMasterTool.pdf)<br>[⬇ English](https://github.com/AudioMasterTool/AudioMasterTool/raw/main/docs/Brochure-AudioMasterTool.pdf) |
| **🔎 Manual interactivo** | La guía, todos los efectos y el curso entero en una página con buscador, para abrir en el navegador. | [Español](docs/Manual-AudioMasterTool.html) · [English](docs/Manual-AudioMasterTool-EN.html)<br>En esa página, pulsa **⬇ Download raw file** |

Los mismos textos están dentro del programa: página **Ayuda** (con buscador), **Alt** sobre cualquier botón para saber qué
hace y **Aprender**, un curso de 53 lecciones. El manual interactivo también se abre desde el menú Inicio de Windows.

## Instalar

1. Descarga **[AudioMasterTool-Setup.exe](https://github.com/AudioMasterTool/AudioMasterTool/releases/latest/download/AudioMasterTool-Setup.exe)** y ábrelo. No pide
   permisos de administrador ni instala nada más.
2. Si Windows muestra «Windows protegió su PC», pulsa **Más información → Ejecutar de todas formas**. Sale porque el
   instalador todavía no lleva firma digital ([política de firma](POLITICA-DE-FIRMA.md)).
3. Abre AudioMasterTool. La primera vez pregunta el idioma, qué vas a hacer, qué programa conoces y con qué suena.

**Requisitos**: Windows 10 u 11 de 64 bits. Una interfaz con controlador ASIO reduce el retraso al tocar. Con una tarjeta
gráfica compatible con DirectX 12, separar pistas va más deprisa. La música con IA necesita una tarjeta gráfica con Vulkan.

**Versión portable**: descarga [AudioMasterTool-windows-x64.zip](https://github.com/AudioMasterTool/AudioMasterTool/releases/latest/download/AudioMasterTool-windows-x64.zip),
descomprímelo en una carpeta tuya (no en *Archivos de programa*) y abre `AudioMasterTool.exe`.

**Actualizaciones**: el programa las busca una vez al día, comprueba su huella y las instala al cerrarse. Tus canciones y
ajustes no se tocan. Las novedades de cada versión están en [Releases](https://github.com/AudioMasterTool/AudioMasterTool/releases).

> Esta página describe la versión 0.52.0. Si la publicada en *Releases* es anterior, lo más nuevo llegará con la próxima.

## Primeros pasos

1. En **Canción nueva**, elige una plantilla, ponle nombre y pulsa **Crear canción**.
2. En la pista, elige la entrada de tu micrófono o tu guitarra y pulsa su botón rojo para armarla.
3. Pulsa el botón redondo de abajo para grabar y otra vez para parar. **Espacio** reproduce.
4. Añade efectos en **Pedalera** y ajusta los volúmenes en **Mezclador**.
5. **Archivo → Exportar la mezcla** guarda la canción en WAV, FLAC o MP3.

¿Vienes de otro programa? Los atajos y el sitio de los paneles pueden ser como en Studio One, Cubase, Pro Tools, Ableton
Live, Logic Pro, FL Studio o REAPER.

| Pantalla de arranque | Configuración inicial |
|---|---|
| ![Canción nueva, con plantillas y canciones recientes](docs/fuente/capturas/tec-arranque.jpg) | ![Elegir los atajos y la disposición del programa que ya conoces](docs/fuente/capturas/tec-programa.jpg) |

## Qué puedes hacer

### Grabar y componer

- Hasta **256 pistas** de audio, MIDI y caja de ritmos. Las tomas se recuperan solas si el programa se cierra grabando.
- **Varias pasadas y elegir lo mejor** de cada una, con carriles de tomas, carpetas, grupos y VCA.
- **Piano roll** con inflexiones y controladores, arpegiador, acordes y escala en directo.
- **Audio elástico**: cuantiza lo que has tocado o mueve un golpe a mano.
- Instrumentos **SFZ, SoundFont y VST3**, un sintetizador propio y 51 bibliotecas y plugins gratuitos para descargar.

| Notas debajo de las pistas | Audio elástico |
|---|---|
| ![Piano roll en el Estudio](docs/fuente/capturas/studio-notas.jpg) | ![Golpes detectados y cuantizados](docs/fuente/capturas/tec-elastico.jpg) |

### Mezclar y masterizar

- **32 efectos** y 56 presets en pedaleras por pista, por toma y en el máster, más tus plugins VST3.
- **Buses, envíos, sidechain (también en plugins VST3) y automatización** de cualquier mando, con los retardos compensados.
- **Teclado, equipo MIDI externo y salidas separadas** por pista, reloj MIDI y **Ableton Link** para tocar con otros programas.
- **Voz**: afinación automática o nota a nota, armonizador, de-esser y el asistente «Voz fácil».
- **Masterizar** a la sonoridad que pide cada plataforma, igualando a una canción de referencia y comparando a igual volumen.
- **Va y viene de otros programas**: DAWproject (Bitwig, Studio One, Cubase) y AAF (Pro Tools, Premiere, Resolve).

| Pedalera | Masterizar |
|---|---|
| ![Pedalera de una pista con el EQ paramétrico](docs/fuente/capturas/studio-pedales.jpg) | ![Masterizar, con las medidas de antes y después](docs/fuente/capturas/mastering.jpg) |

### Reparar y editar audio

- Cortar, fundir, normalizar, cambiar el tempo y el tono, y tratar lotes de archivos.
- Quitar **ruido, clics, zumbido de red y reverberación**.
- **Editor espectral**: marca un pitido, una tos o un golpe y bórralo sin tocar el resto.

![Editor espectral con un pitido y su armónico seleccionados](docs/fuente/capturas/editor-espectro.jpg)

### Usar la inteligencia artificial

Los modelos del programa funcionan en tu equipo: tus canciones no salen de él. Los más grandes se descargan una vez desde el programa.

- **Separar pistas**: voz, batería, bajo y resto, y también guitarra y piano.
- **Audio a partitura** o a MIDI, también con todas las pistas separadas a la vez.
- **Música con IA**: desde una descripción, desde tus pistas o desde un archivo, con letra o instrumental.
- **Una voz que canta tu letra**, en español o en inglés.
- **Pedirle una canción a tu asistente** (Claude, por ejemplo): trabaja en un proyecto del Estudio y ves aparecer cada
  cambio. El asistente es un servicio externo: recibe los datos del proyecto (notas, nombres y medidas), no el audio.
  [Cómo conectarlo](docs/uso-con-ia.md).

<p align="center"><img src="docs/fuente/capturas/tec-musica.jpg" alt="Ventana Música con IA, con descripción y letra" width="640"></p>

### Practicar, analizar y escribir

- **Práctica**: ralentiza un solo sin cambiar el tono y repite el tramo difícil, más deprisa en cada vuelta.
- **Analizar**: tempo, tonalidad y acordes de cualquier canción mientras suena.
- **Partituras y tablaturas** con reproducción, MusicXML, MIDI y PDF. **Composición**: progresiones, acordes y escalas.
- **Afinador** y **metrónomo**.

| Analizar | Partituras |
|---|---|
| ![Acordes, tempo y tonalidad de una canción](docs/fuente/capturas/analysis.jpg) | ![Partitura con cifrado](docs/fuente/capturas/score.jpg) |

### Pinchar

- **Dos o cuatro platos** con ondas en paralelo, SYNC enganchado, scratch, bucles y 8 pads por plato.
- Quita la voz o la batería **mientras suena**, dos unidades de efectos al tempo, muestras y micrófono.
- Biblioteca con listas inteligentes, importación de rekordbox, **Auto DJ** y grabación de la sesión.

![Mesa de DJ con dos platos, mezclador y biblioteca](docs/fuente/capturas/dj.jpg)

## Todas las herramientas

| Grupo | Herramientas |
|---|---|
| **Componer y grabar** | Estudio · Caja de ritmos · Composición · Partituras · Instrumentos · Biblioteca |
| **Tratar el audio** | Editor de audio · Masterizar · Analizar · Separar pistas · Conversor · Etiquetas · Descargas |
| **Tocar y pinchar** | Mesa de DJ · Práctica · Metrónomo · Afinador |
| **Programa** | Aprender · Ayuda · Dispositivos · Ajustes · Acerca de |

En *Inicio → Elegir herramientas* puedes dejar a la vista solo las que uses. El programa está en español y en inglés.

## Estado y límites

El proyecto está en desarrollo activo y pasa cientos de pruebas automáticas en cada cambio. Hay partes que **todavía no se
han probado con equipos reales**: interfaces ASIO, controladores MIDI, plugins VST3 comerciales y la apertura en otros
programas de los archivos exportados. Haz una prueba antes de una sesión importante.

- [Limitaciones y errores conocidos](LIMITACIONES.md)
- ¿Algo falla? [Abre una *issue*](https://github.com/AudioMasterTool/AudioMasterTool/issues) con los pasos para repetirlo, o usa *Acerca de → Informar de un error*.

## Para desarrolladores

Hecho en **C++20 con JUCE 8**.

- [Compilar, estructura del código, publicar versiones y generar los manuales](docs/desarrollo.md)
- [Servidor MCP y herramienta de consola](docs/uso-con-ia.md): 49 herramientas en JSON

## Licencia y créditos

Software libre bajo la **GNU Affero General Public License v3** ([`LICENSE`](LICENSE)): puedes usarlo, estudiarlo,
modificarlo y redistribuirlo; si distribuyes una versión, tienes que ofrecer su código bajo la misma licencia.
**La música que hagas es tuya**: la licencia afecta al código, no a tus grabaciones. Los instrumentos descargables y las
voces y modelos de IA tienen cada uno su licencia, a la vista en el programa.

Proyecto de **Carlos** ([@ccorderodev](https://github.com/ccorderodev)), programado con la ayuda de **Claude** (Anthropic),
sobre el trabajo de JUCE, sfizz, FFmpeg, ONNX Runtime, Demucs, Basic Pitch y muchos otros proyectos libres. La lista
completa, con autores y licencias, está en [`CREDITOS.md`](CREDITOS.md).
