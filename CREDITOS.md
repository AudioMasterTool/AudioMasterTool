# Créditos y agradecimientos

[English](CREDITS.md) · **Español**

AudioMasterTool existe gracias a mucha gente que ha publicado su trabajo para que otros puedan usarlo. Esta página reconoce a todos: quién hizo cada parte, de dónde viene y con qué licencia se usa. Los textos completos de las licencias van junto al programa en `LICENCIAS-TERCEROS.txt` (se genera al compilar).

## El proyecto

- **Carlos** ([@ccorderodev](https://github.com/ccorderodev)): idea, dirección del proyecto, diseño de lo que debe hacer cada herramienta, pruebas en Windows y decisiones de producto.
- **Claude** (asistente de IA de Anthropic): programación, documentación, manuales y pruebas automáticas, siguiendo las indicaciones de Carlos.
- Licencia del programa: **GNU Affero General Public License v3** (archivo [`LICENSE`](LICENSE)). Copyright © 2026 Carlos (ccorderodev).

## Bibliotecas que van dentro del programa

| Componente | Para qué se usa | Autores | Licencia |
|---|---|---|---|
| [JUCE](https://juce.com) 8.0.15 | Base del programa: audio, MIDI, interfaz, archivos, plugins | Raw Material Software Ltd. y colaboradores | AGPLv3 (opción de licencia libre de JUCE) |
| SDK de VST3 (incluido en JUCE) | Cargar plugins VST3 | Steinberg Media Technologies GmbH | MIT |
| SDK de ASIO (incluido en JUCE) | Dispositivos ASIO de baja latencia en Windows | Steinberg Media Technologies GmbH | GPLv3 (compatible con la AGPLv3) |
| [sfizz](https://sfz.tools/sfizz) 1.2.3 | Instrumentos SFZ | Paul Ferrand, Andrea Zanellato, Jean-Pierre Cimalando y el resto de colaboradores de sfizz (ver su AUTHORS.md) | BSD-2-Clause |
| ↳ Abseil, ghc::filesystem, SIMDe, atomic_queue, cephes, jsl, st_audiofile, dr_libs, stb_vorbis, WavPack, libaiff | Dependencias internas de sfizz | Sus respectivos autores (avisos de copyright completos en `LICENCIAS-TERCEROS.txt`) | Apache-2.0, MIT, BSD, dominio público y otras (ver `LICENCIAS-TERCEROS.txt`) |
| [Ableton Link](https://github.com/Ableton/link) 4.1.1 | Tocar a la vez que otros programas y aparatos de la red | Ableton AG | GPLv2 o posterior (compatible con la AGPLv3) |
| ↳ [Asio](https://think-async.com/Asio) (la biblioteca de red, no los controladores ASIO) | Dependencia de Ableton Link | Christopher M. Kohlhoff | Boost Software License 1.0 |
| [TinySoundFont](https://github.com/schellingb/TinySoundFont) | Instrumentos SoundFont (SF2) | Bernhard Schelling (basado en SFZero de Steve Folta) | MIT |
| [Signalsmith Stretch](https://github.com/Signalsmith-Audio/signalsmith-stretch) 1.4.0 y [Linear](https://github.com/Signalsmith-Audio/linear) 0.6.6 | Cambiar tempo y tono sin perder calidad (Práctica, Analizar, Editor, Mesa de DJ) | Geraint Luff / Signalsmith Audio Ltd. | MIT |
| [ONNX Runtime](https://onnxruntime.ai) 1.22.0 | Ejecutar los modelos de IA en tu equipo | Microsoft Corporation y colaboradores | MIT |
| [DirectML](https://github.com/microsoft/DirectML) 1.15.4 | Usar la tarjeta gráfica con la IA en Windows | Microsoft Corporation | Licencia de Microsoft (va junto al programa) |
| [TagLib](https://taglib.org) 2.3.2 | Leer y escribir etiquetas y carátulas | Scott Wheeler, Lukas Lalinsky, Tsuda Kageyu, Stephen F. Booth, Urs Fleisch y colaboradores | LGPL-2.1 |
| [pyaaf2](https://github.com/markreidvfx/pyaaf2) | Las definiciones comunes de los AAF (`resources/exchange/aaf-plantilla.bin.gz`) se generan con él | Mark Reid | MIT |
| [utfcpp](https://github.com/nemtrif/utfcpp) 4.2.0 | Texto Unicode (parte de TagLib) | Nemanja Trifunovic | BSL-1.0 |
| [Monocypher](https://monocypher.org) 4.0.2 | Comprobar la firma (Ed25519) de las actualizaciones | Loup Vaillant, Michael Savage, Fabio Scotoni | BSD-2-Clause o CC0 (se usa la BSD-2-Clause) |

## Programas y modelos que se usan aparte

| Componente | Para qué se usa | Autores | Licencia |
|---|---|---|---|
| [FFmpeg](https://ffmpeg.org) (compilación LGPL de [FFmpeg-Builds](https://github.com/FFmpeg-Builds/FFmpeg-Builds)) | Conversor, MP3/AAC/Opus, leer vídeos | Los desarrolladores de FFmpeg | LGPLv3 (programa aparte, no enlazado) |
| [yt-dlp](https://github.com/yt-dlp/yt-dlp) | Descargas (se baja desde el programa) | Los desarrolladores de yt-dlp | Unlicense |
| [Demucs / HT-Demucs](https://github.com/facebookresearch/demucs) | Separar pistas | Simon Rouard, Francisco Massa y Alexandre Défossez (Meta AI Research) | MIT |
| [htdemucs-onnx](https://huggingface.co/StemSplitio/htdemucs-onnx), [htdemucs-ft-onnx](https://huggingface.co/StemSplitio/htdemucs-ft-onnx) y [htdemucs-6s-onnx](https://huggingface.co/StemSplitio/htdemucs-6s-onnx) | Versiones ONNX de los modelos anterior, afinado y de 6 pistas (se bajan desde el programa) | StemSplitio (Hugging Face) | MIT |
| [Basic Pitch](https://github.com/spotify/basic-pitch) | Transcribir audio a notas (va incluido) | Spotify AB (Rachel Bittner, Juan José Bosch, David Rubinstein, Gabriel Meseguer-Brocal y Sebastian Ewert) | Apache-2.0 |
| [Beat This](https://github.com/CPJKU/beat_this) | Encontrar los pulsos y los compases al transcribir (va incluido, reducido a 8 bits) | Francesco Foscarin, Jan Schlüter y Gerhard Widmer (Institute of Computational Perception, JKU Linz); exportación a ONNX de [shiwano](https://github.com/shiwano/beat-this-onnx) | MIT |
| [CHiAKi](https://chiaki.ch/en/character/chiaki) 1.8.2 | Voz que canta (se baja desde el programa) | Voz: Suzukaze Chiaki. Vocoder: Chiaki.C, entrenado con VocalSet (CC BY 4.0) y NIT SONG070 F001 (CC BY 3.0). Motor: Team OpenVPI | [Condiciones propias](https://chiaki.ch/en/character/chiaki#chiaki-terms); vocoder, Apache-2.0. Crédito al publicar: *Vocal: CHiAKi (DiffSinger)* |
| [ACE-Step 1.5](https://github.com/ace-step/ACE-Step-1.5) (Turbo y XL Turbo) | Música con IA (se baja desde el programa) | ACE Studio y StepFun. Conversión a GGUF: proyecto audio.cpp y CaptainArni | MIT |
| [audio.cpp](https://github.com/0xShug0/audio.cpp) 0.9.9 | Motor de la música con IA (se baja desde el programa) | ShugoAI LLC y colaboradores | Apache-2.0 (programa aparte, no enlazado) |
| [CMUdict](https://github.com/cmusphinx/cmudict) | Pronunciación inglesa de la voz cantada (va incluido) | Carnegie Mellon University | BSD de 2 cláusulas |

## Tipografías

| Tipografía | Autores | Licencia |
|---|---|---|
| Chakra Petch | Cadson Demak | SIL Open Font License 1.1 |
| Cinzel Decorative | Natanael Gama | SIL Open Font License 1.1 |
| Share Tech Mono | Carrois Apostrophe | SIL Open Font License 1.1 |
| [Bravura](https://github.com/steinbergmedia/bravura) (símbolos musicales SMuFL) | Daniel Spreadbury / Steinberg Media Technologies GmbH | SIL Open Font License 1.1 |

## Biblioteca descargable

El programa no incluye estos instrumentos: los descarga cuando el usuario lo pide, desde los repositorios de sus autores, y deja su licencia junto a cada uno. Gracias en especial a [sfzinstruments](https://github.com/sfzinstruments) por reunir y mantener tantos instrumentos SFZ libres, y a [Karoryfer Samples](https://www.karoryfer.com) por publicar los suyos en dominio público.

| Instrumento | Tipo | Autores | Licencia |
|---|---|---|---|
| Splendid Grand Piano | Pianos | AKAI (muestras), sfzinstruments (SFZ) | Dominio público |
| Salamander Grand Piano | Pianos | Alexander Holm | CC BY 3.0 |
| Headroom Piano | Pianos | Bengt Nilsson | CC BY 4.0 |
| Osiris Piano | Pianos | sfzinstruments | CC0 1.0 (dominio público) |
| Scary Piano | Pianos | Karoryfer Samples | CC0 1.0 (dominio público) |
| jRhodes3c | Teclados | Jeff Learman | Libre para música; muestras CC BY |
| E-Pianos | Teclados | Greg Sullivan | CC BY 3.0 |
| Black and Green Guitars | Guitarras | Karoryfer Samples | CC0 1.0 (dominio público) |
| Shiny Guitar | Guitarras | Karoryfer Samples | CC0 1.0 (dominio público) |
| Emily Guitar | Guitarras | Karoryfer Samples | CC0 1.0 (dominio público) |
| Black and Blue Basses | Bajos | Karoryfer Samples | CC0 1.0 (dominio público) |
| Meatbass | Bajos | Karoryfer Samples | CC0 1.0 (dominio público) |
| Growlybass | Bajos | Karoryfer Samples | CC0 1.0 (dominio público) |
| Swagbass | Bajos | Karoryfer Samples | CC0 1.0 (dominio público) |
| Sneakybass | Bajos | Karoryfer Samples | CC0 1.0 (dominio público) |
| Double Bass | Bajos | D. Smolken | CC0 1.0 (dominio público) |
| Rickenbacker 4001 | Bajos | Project16 | CC BY-NC-SA 3.0 modificada |
| Virtuosity Drums | Baterías y percusión | sfzinstruments | CC0 1.0 (dominio público) |
| Big Rusty Drums | Baterías y percusión | Karoryfer Samples | CC0 1.0 (dominio público) |
| Swirly Drums | Baterías y percusión | Karoryfer Samples | CC0 1.0 (dominio público) |
| Unruly Drums | Baterías y percusión | Karoryfer Samples | CC0 1.0 (dominio público) |
| Muldjord Kit | Baterías y percusión | Lars Muldjord / DrumGizmo | CC BY 4.0 |
| Sam's Sonor | Baterías y percusión | sfzinstruments | CC BY-SA 4.0 |
| Frankensnare | Baterías y percusión | Karoryfer Samples | CC0 1.0 (dominio público) |
| Steel Drum | Baterías y percusión | Jeff Learman | Unlicense |
| Body Percussion | Baterías y percusión | sfzinstruments | CC0 1.0 (dominio público) |
| Cello | Cuerdas | Karoryfer Samples / Big Cat | CC0 1.0 (dominio público) |
| String Cyborgs | Cuerdas | Karoryfer Samples | CC0 1.0 (dominio público) |
| Hungarian Zither | Cuerdas | sfzinstruments | CC0 1.0 (dominio público) |
| Cithara Barbarica | Cuerdas | sfzinstruments | CC0 1.0 (dominio público) |
| Erhu | Cuerdas | sfzinstruments | CC0 1.0 (dominio público) |
| Solo Sax | Vientos | Music Technology Group (UPF) | CC BY 4.0 |
| Weresax | Vientos | Karoryfer Samples | CC0 1.0 (dominio público) |
| Bear Sax | Vientos | Karoryfer Samples | CC0 1.0 (dominio público) |
| War Tuba | Vientos | Karoryfer Samples | CC0 1.0 (dominio público) |
| Flute | Vientos | Ixox | CC BY 4.0 |
| Squidpipes | Vientos | Karoryfer Samples | CC0 1.0 (dominio público) |
| Cowsynth | Otros | Karoryfer Samples | CC0 1.0 (dominio público) |
| Caveman Cosmonaut | Otros | Karoryfer Samples | CC0 1.0 (dominio público) |
| Virtual Playing Orchestra 3 | Orquesta | Paul Battersby (Sonatina Symphonic Orchestra, Mattias Westlund, No Budget Orchestra, VSCO 2 CE, University of Iowa, stamperadam, Philharmonia Orchestra) | CC BY-SA 3.0 y 4.0, CC Sampling Plus 1.0 y CC0 |
| Naked Drums | Baterías y percusión | Wilkinson Audio | CC BY 4.0 |
| MC Metales, flauta y contrabajo | Orquesta | Versilian Studios (VSCO 2 Community Edition) | CC0 1.0 (dominio público) |
| MC Percusión latina | Baterías y percusión | Versilian Studios (VCSL) | CC0 1.0 (dominio público) |
| MC Afro | Paquetes de AudioMasterTool | Versilian Studios (VCSL), Karoryfer Samples (Gogodze Phu, Shinyguitar), Infinita08 | CC0 1.0 y síntesis propia |
| MC Club | Paquetes de AudioMasterTool | Stargate Sample Pack (Fugue State Audio, microlag, Freesound CC0), Oormi Creations (Naad) | CC0 1.0, MIT y síntesis propia |
| MC House | Paquetes de AudioMasterTool | AudioMasterTool | Síntesis propia, uso libre |
| MC Flamenco | Paquetes de AudioMasterTool | FreePats (Spanish Classical Guitar), Karoryfer Samples, Versilian Studios | CC0 1.0 (dominio público) |
| GeneralUser GS 2.0.3 | Instrumento general | S. Christian Collins | Licencia GeneralUser GS |
| Dexed 1.1.1 | Plugins | Pascal Gauthier y colaboradores | GPL 3.0 |
| Dragonfly Reverb 3.2.10 | Plugins | Michael Willis y Rob van den Berg | GPL 3.0 |
| Surge XT 1.3.4 | Plugins | Surge Synth Team | GPL 3.0 |

Los paquetes **MC** los prepara y publica este proyecto con esas muestras; cada uno lleva `LICENCIAS.txt` con el origen de cada sonido. A Salamander Grand Piano, Solo Sax, Double Bass, Virtual Playing Orchestra 3, Shiny Guitar y Black and Blue Basses se les añaden archivos SFZ corregidos o nuevos, con la misma licencia que cada biblioteca.

## Ideas, algoritmos y estándares

El código de AudioMasterTool es propio, pero se apoya en trabajos publicados por otros:

- **Sonoridad**: recomendación ITU-R BS.1770-4 y EBU R 128 / Tech 3341 (sonoridad integrada, de corto plazo, rango de sonoridad y pico real).
- **Detección de tono**: algoritmo YIN de Alain de Cheveigné y Hideki Kawahara.
- **Cambio de tono de la voz**: PSOLA (solapamiento y suma síncrona con el tono).
- **Tempo y pulsos**: seguimiento de pulsos por programación dinámica de Daniel P. W. Ellis, tal como lo implementa librosa.
- **Tonalidad**: perfiles de Carol L. Krumhansl y Edward J. Kessler.
- **Transcripción**: decodificación de notas portada de la implementación de referencia de Basic Pitch (Spotify); espectrograma y selección de pulsos portados de la de Beat This (JKU Linz).
- **Voz cantada**: la preparación de los datos para los modelos sigue el código de [OpenUtau](https://github.com/openutau/OpenUtau) y OpenUtau-Chiaki (MIT); los modelos son [DiffSinger](https://github.com/openvpi/DiffSinger), de Jinglin Liu y otros, en la versión de Team OpenVPI.
- **Transcripción de batería**: factorización no negativa semiadaptativa (NMF) de Christian Dittmar y Daniel Gärtner (2014).
- **Reverb**: estructura del Freeverb de Jezar at Dreampoint (dominio público).
- **Filtros de cruce**: Linkwitz-Riley (Siegfried Linkwitz y Russ Riley).
- **EQ paramétrico**: filtros de segundo orden ajustados («Matched Second Order Digital Filters», Martin Vicanek, 2016) y Butterworth en cascada para los pasos altos y bajos.
- **Conversión de frecuencia de muestreo**: sinc con ventana de Kaiser (James F. Kaiser).
- **Reducción de ruido**: filtrado de Wiener con perfil de ruido.
- **Tonalidades para DJ**: notación de la rueda Camelot, popularizada por Mark Davis y Mixed In Key.
- **Controladores MIDI**: el importador lee el formato de mapeo de [Mixxx](https://mixxx.org) (los mapeos son de sus autores y de la comunidad de Mixxx).
- **Uso con IA**: [Model Context Protocol](https://modelcontextprotocol.io), especificación abierta.
- **Partituras**: [MusicXML](https://www.w3.org/2021/06/musicxml40/) (W3C Music Notation Community Group) y [SMuFL](https://www.smufl.org).

## Herramientas de desarrollo

CMake, Ninja, Visual Studio / MSVC, GCC y Clang, GitHub y GitHub Actions, Python (para generar los manuales), Google Chrome o Microsoft Edge (para imprimir el folleto) y Playwright (para probar el manual).


## Marcas

Studio One, Cubase, Pro Tools, Ableton Live, Logic Pro, FL Studio, REAPER, rekordbox y Serato DJ son marcas de sus dueños. AudioMasterTool no tiene relación con ellos: se nombran para decir de qué programa son los atajos de teclado. De rekordbox (marca de AlphaTheta) se lee también el XML que él mismo exporta. Mixxx es un programa libre: se leen sus mapeos de controladores, y no se incluye nada suyo.

---

¿Falta alguien o hay un dato mal? Abre una incidencia en el repositorio y se corrige.
