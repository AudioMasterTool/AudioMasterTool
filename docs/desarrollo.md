# Compilar y desarrollar AudioMasterTool

[English](development.md) · **Español** · [Volver al inicio](../README.es.md)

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

## Estructura

```
src/dsp/        Algoritmos puros en C++ (sin JUCE), cubiertos por tests
src/convert/    Lógica del conversor sin JUCE (argumentos de FFmpeg, progreso, nombres), con tests
src/midi/       MIDI con su hora: cola hacia el hilo de audio (sin bloqueos), salidas a equipos de fuera y reloj, con tests
src/sync/       Ableton Link: la sesión (sin JUCE) y quién manda en el tempo, con tests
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
src/transcription/ Transcripción con Basic Pitch (notas) y Beat This (pulsos y compases): decodificación, tonalidad, manos del piano, partitura y MIDI. El modelo de pulsos se genera con packaging/modelos/reducir-beat-this.py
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

## Compilación automática (GitHub Actions)

El archivo `.github/workflows/build-windows.yml` le dice a GitHub qué hacer. Cada `push` a `main` y cada *pull request*
arranca una máquina Windows en los servidores de GitHub que descarga el código, lo compila, pasa todas las pruebas
(motor, Estudio, mesa de DJ, idiomas, plugins en otro proceso y servidor MCP) y deja el instalador y el paquete completo (`Setup.exe`, `.zip` y `SHA256SUMS.txt`) en la pestaña **Actions** del
repositorio (sección *Artifacts* de la ejecución, 30 días). Otros dos trabajos pasan las pruebas en Linux con AddressSanitizer y UBSan. También prueba el servidor MCP:
`tests/cli/compose_e2e.py` compone una canción con sus herramientas, como lo haría una IA, la exporta y comprueba su
tempo y su tonalidad con el análisis. Si algo no compila o una prueba falla, la ejecución sale en
rojo y GitHub avisa por correo. Al subir una etiqueta `vX.Y.Z` se publica además la *Release* que usan las
actualizaciones automáticas.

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

## Manuales

`docs/Manual-AudioMasterTool.html` (interactivo, con buscador; un solo archivo que se abre en cualquier navegador) y
`docs/Folleto-AudioMasterTool.pdf` (folleto con todo lo que hace el programa), y sus versiones en inglés
`docs/Manual-AudioMasterTool-EN.html` y `docs/Brochure-AudioMasterTool.pdf`. El manual para técnicos de sonido es
`docs/Manual-Tecnico-AudioMasterTool.pdf` (`docs/Technical-Manual-AudioMasterTool.pdf` en inglés) y la guía de uso,
`docs/Guia-de-Uso-AudioMasterTool.pdf` (`docs/User-Guide-AudioMasterTool.pdf`). Se generan los ocho con
`python docs/fuente/generar_manuales.py` (`--idioma es` o `--idioma en` para uno solo) a partir de:

- la ayuda del programa (`resources/help/ayuda.md` y `help-en.md`) y el curso (`resources/learn/aprender.md` y
  `learn-en.md`), los mismos textos que ven las páginas «Ayuda» y «Aprender»;
- el catálogo de pedales y presets (`docs/fuente/pedales.json` y `pedales-en.json`, que escribe el propio programa con
  `AudioMasterTool --lang es --export-pedals docs/fuente/pedales.json` y `--lang en ... pedales-en.json`: nombres,
  rangos y valores reales);
- las recetas de `docs/fuente/posibilidades.md` (y `posibilidades-en.md`), las plantillas `plantilla-*.html` (y `-en`),
  la lista de herramientas de `src/app/ToolCatalog.cpp` (en inglés, con `resources/i18n/en.json`), las capturas de
  `docs/fuente/capturas` y `capturas-en` (`--lang es|en --snapshot carpeta`) y los iconos (`--export-icons carpeta`);
- `docs/fuente/guia.md` (y `guia-en.md`) para la guía de uso: solo dice el orden, los textos salen de la ayuda;
- `docs/fuente/manual-tecnico.md` (y `manual-tecnico-en.md`) para el manual técnico, que además toma trozos de la ayuda y `LIMITACIONES.md`.

Los PDF necesitan Google Chrome o Microsoft Edge instalado; con `pip install pypdf`, los índices llevan los números de página. Vuelve a escribir el
catálogo de pedales en cada versión: el generador avisa si es de otra.

## Datos guardados

Los ajustes se guardan en `%APPDATA%\AudioMasterTool\AudioMasterTool.settings` (el idioma, en `app.language`: `es` o `en`).
La partitura abierta se guarda al cerrar en `sesion-partitura.musicxml`, junto a los ajustes.
Los proyectos, las partituras, la biblioteca descargada, los plugins, los presets de pedalera (`Presets`) y las exportaciones van en
`Documentos\AudioMasterTool`.
Las actualizaciones descargadas van en `%APPDATA%\AudioMasterTool\Actualizaciones` (se puede borrar).
El modelo del separador va en `%APPDATA%\AudioMasterTool\Modelos` y yt-dlp en `%APPDATA%\AudioMasterTool\Herramientas`
(se pueden borrar; se vuelven a descargar desde el programa). Las separaciones y descargas, en `Documentos\AudioMasterTool`.
Si se elige otra carpeta de datos (Ajustes, Biblioteca o el instalador), todo lo de `Documentos` va en ella, y los modelos, voces, yt-dlp y
copias de lectura, en su carpeta `Programa`. La elección está en `%APPDATA%\AudioMasterTool\carpeta-de-datos.txt` (`src/core/DataFolder.h`):
ningún módulo debe pedir `Documentos\AudioMasterTool` por su cuenta, sino `folders::root()` o `folders::programFolder()`.
Para volver a la configuración inicial basta con borrar el archivo de ajustes.
