# Building and developing AudioMasterTool

**English** · [Español](desarrollo.md) · [Back to the start](../README.md)

## Building on Windows

Requirements (free):

1. **Visual Studio 2022 or 2026 (Community)** with the
   **"Desktop development with C++"** workload (includes CMake, Ninja and the compiler).
2. **Git for Windows**.

Steps:

1. Visual Studio → *Clone a repository* → `https://github.com/AudioMasterTool/AudioMasterTool`.
2. Visual Studio detects `CMakePresets.json` and configures by itself. The first time it downloads JUCE,
   sfizz, TinySoundFont, Signalsmith Stretch, ONNX Runtime and FFmpeg (a few minutes; it needs the Internet). In the **Output → CMake** window it should end with
   `CMake generation finished`.
3. In the top bar choose the **Windows x64 Release** preset (or Debug for debugging).
4. Choose the **AudioMasterTool.exe** target and press ▶.

Tests: *Test* menu → *Test Explorer* → *Run all*.

From the terminal ("Developer PowerShell for VS"):

```powershell
cmake --preset windows-release
cmake --build --preset release
ctest --preset tests
```

The executable ends up in `build\windows-release\AudioMasterTool_artefacts\Release\AudioMasterTool.exe`,
with the `ffmpeg` folder, `onnxruntime.dll`, the Visual C++ DLLs and the license files next to it. To take it to another PC copy everything together.

**ASIO**: with an audio interface that has an ASIO driver (or with ASIO4ALL / FlexASIO), choose *ASIO* in *Settings*
to play with the lowest latency (guitar with live effects, recording). The headers of Steinberg's ASIO SDK
come with JUCE and are used under its GPLv3 license, compatible with the program's AGPLv3 (CMake option
`AMT_ASIO`, on).

CMake options: `AMT_BLUETOOTH_MIDI` (ON by default) enables Bluetooth MIDI keyboards with Windows' WinRT
API, which JUCE marks as experimental; if it causes build problems, it can be set to OFF.
`AMT_ONNXRUNTIME` (ON) downloads ONNX Runtime 1.22 with DirectML for the stem separator (Microsoft's official
package, checked with SHA-256) and DirectML 1.15.4 (`Microsoft.AI.DirectML` from NuGet, about 200 MB the first time,
also checked with SHA-256; only its `DirectML.dll` is used); with OFF the program builds without the separator or transcriber.
Nothing else needs to be installed: the C++ runtime is linked in, and the Visual C++ DLLs that ONNX Runtime needs
are copied automatically next to the executable.

JUCE is downloaded into `build\<preset>\_deps\juce-src`. If that folder exists and has `modules\`, the download went fine.

## Structure

```
src/dsp/        Pure C++ algorithms (no JUCE), covered by tests
src/convert/    Converter logic without JUCE (FFmpeg arguments, progress, names), with tests
src/midi/       Time-stamped MIDI: lock-free queue to the audio thread, outputs to external gear and clock, with tests
src/sync/       Ableton Link: the session (no JUCE) and who sets the tempo, with tests
src/library/    Library catalogue (with tests) and scanning and loading manager
src/instruments/ Instruments (built-in, SFZ, SoundFont, VST3) and their hosting in the engine
src/dsp/fx/     Pedal effects and presets (pure C++, with tests)
src/plugins/    VST3 plugins in a separate process: shared memory, messages and recovery
src/exchange/   Exchange with other programs: DAWproject and AAF, with tests
src/fx/         Per-track effects chain (built-in and VST3), changes without blocking the audio
src/studio/     Studio: timeline (with tests), takes (in memory and from disk), recording, project and export
src/drums/      Drum machine: patterns, song, factory beats and MIDI (pure C++, with tests) and its engine
src/practice/   Practice player (tempo and pitch with Signalsmith Stretch) and song loading
src/separation/ Stem separator (HT-Demucs with ONNX Runtime) and verified model download
src/media/      Web downloads with yt-dlp and audio extraction from videos
src/ml/         ONNX Runtime loading (shared by the separator and the transcriber)
src/transcription/ Transcription with Basic Pitch (notes), Beat This (beats and bars) and drum transcription: decoding, key, piano hands, score and MIDI. The beat model is generated with packaging/modelos/reducir-beat-this.py
src/help/       Reading and searching the help document (pure C++, with tests)
src/i18n/       Languages: translation table (pure C++, with tests) and choosing the language at start-up
src/ai/         Windowless tools (JSON): audio, composing in Studio projects and the MCP server
src/compose/    Composing in pure C++ (with tests): written notes and chord symbols, progressions, accompaniments, bass and drums
src/cli/        AudioMasterToolCLI (command line and MCP server over stdio)
src/dj/         DJ decks: four-deck engine, sampler, library (with tests), waveforms and controller MIDI maps
src/score/      Scores: model, MIDI (pure C++, with tests), MusicXML, drawing, PDF and player
src/core/       Audio engine and inter-thread communication
src/update/     Versions (pure C++, with tests) and updates from GitHub
packaging/      Script to create a version's package
src/ui/         Visual theme (colours, fonts, drawing of plates, displays, pilot lights and icons)
resources/      Fonts, transcription model, help (help/), course (learn/) and translations (i18n/) included in the executable
src/modules/learn/ "Learn" page: self-production course with progress and practice tasks
docs/           Manuals, brochures, technical review and their sources (docs/fuente)
src/modules/    One folder per tool (home, metronome, tuner, converter, settings…)
tests/          Unit tests (and tests/cli: MCP server test)
```

Design rules:

- The audio thread never allocates memory or uses locks.
- All audio logic goes in `src/dsp` and is tested without an interface.
- Interface texts are written in Spanish with `ui::utf8 ("...")` (or each file's `u ("...")`), which translates them
  with `amt::i18n::tr` into the chosen language. The Spanish → English table is in `resources/i18n/en.json`; anything
  not in it stays in Spanish. Data (paths, settings keys, folder names, AI tool identifiers) is not
  translated. The language is fixed at start-up and changing it requires a restart.

## Automatic builds (GitHub Actions)

The `.github/workflows/build-windows.yml` file tells GitHub what to do. Each `push` to `main` and each *pull request*
starts a Windows machine on GitHub's servers that downloads the code, builds it, runs all the tests
(engine, Studio, DJ decks, languages, plugins in another process and MCP server) and leaves the installer and the complete package (`Setup.exe`, `.zip` and `SHA256SUMS.txt`) in the repository's **Actions** tab
(*Artifacts* section of the run, 30 days). Two more jobs run the tests on Linux with AddressSanitizer and UBSan. It also tests the MCP server:
`tests/cli/compose_e2e.py` composes a song with its tools, as an AI would, exports it and checks its
tempo and key with the analysis. If something does not build or a test fails, the run shows up in
red and GitHub sends an email. Pushing a `vX.Y.Z` tag also publishes the *Release* that the
automatic updates use.

## Updates

In *About* you can check whether there is a new version (and, if left checked, once a day when the program opens).

**Automatic update** (option *Download new versions and install them automatically when the program closes*, checked by default):
when the daily check finds a new version, it downloads it in the background, checks it and leaves it
ready; when the program closes it is installed and the next time it opens it is up to date (it does not reopen by itself).
*Download and install* / *Install now* does it straight away and reopens the program.

1. It downloads the package of the latest version published on GitHub (pre-releases and drafts are ignored).
2. It checks its SHA-256 fingerprint (the one GitHub computes for each published file, or the one in `SHA256SUMS.txt`).
   Without a fingerprint or if it does not match, nothing is installed.
3. It extracts it into `%APPDATA%\AudioMasterTool\Actualizaciones\<version>` and, when the program closes, a PowerShell script
   waits for it to close and copies the new files over the program's, first keeping a copy of each one;
   if something fails, it leaves everything as it was. The log is in `Actualizaciones\actualizacion.log`. Versions already
   installed are deleted from that folder on start-up.

Settings, projects, beats, presets and libraries are in other folders and are not touched. If the program is in a
protected folder (for example `Program Files`), it cannot update itself: put it in a folder of your own. That is why
the installer puts it in the user's folder (`%LOCALAPPDATA%\Programs\AudioMasterTool`) and does not ask for administrator rights.

### Publishing a version

Requirements: the repository must be **public** (the check is done without an account) and `AMT_UPDATE_REPOSITORY`
(in `CMakeLists.txt`) has to be exactly the GitHub `user/repository`.

With GitHub Actions (recommended):

1. Raise the number in `CMakeLists.txt` (`project(AudioMasterTool VERSION x.y.z ...)`) and write the notes in
   `packaging/notas/vx.y.z.md`: the first line (`# Title`) is the *Release* title and the rest its description (the
   program shows it in *About*). Without that file, GitHub generates the notes from the changes. `push`.
2. Create and push the tag: `git tag vx.y.z` and `git push origin vx.y.z`. The workflow checks that the tag
   matches the version, builds, runs the tests, runs `packaging\empaquetar.ps1` and `packaging\crear-instalador.ps1`
   and publishes the *Release* with `AudioMasterTool-Setup.exe`, `AudioMasterTool-windows-x64.zip` and `SHA256SUMS.txt`.
   Installed programs find it by themselves (they update with the `.zip`).

The icon (executable, installer and shortcuts) is in `packaging/icono/`. To change it, edit and run
`python packaging/icono/generar-icono.py` (needs `pip install cairocffi pillow`): it generates the `.ico`, the
executable's PNGs and the installer wizard images in the program's colours.

By hand: build in Release, run `powershell -ExecutionPolicy Bypass -File packaging\empaquetar.ps1` (it leaves in
`dist\` the package with the program, the command-line tool, DLLs, FFmpeg, licenses, READMEs and manuals, and
`SHA256SUMS.txt`), then `powershell -ExecutionPolicy Bypass -File packaging\crear-instalador.ps1` (needs
[Inno Setup 6](https://jrsoftware.org/isdl.php), free, only on the machine that builds the installer; it adds
`AudioMasterTool-Setup.exe` and its checksum) and publish a *Release* with the tag `vx.y.z` attaching the three
files (without ticking *pre-release*).

The repository and package name can be changed when configuring CMake (`AMT_UPDATE_REPOSITORY`,
`AMT_UPDATE_PACKAGE`).

## Manuals

`docs/Manual-AudioMasterTool-EN.html` (interactive, with search; a single file that opens in any browser) and
`docs/Brochure-AudioMasterTool.pdf` (a brochure with everything the program does), and their Spanish versions
`docs/Manual-AudioMasterTool.html` and `docs/Folleto-AudioMasterTool.pdf`. The manual for sound engineers is
`docs/Technical-Manual-AudioMasterTool.pdf` (`docs/Manual-Tecnico-AudioMasterTool.pdf` in Spanish), and the user guide,
`docs/User-Guide-AudioMasterTool.pdf` (`docs/Guia-de-Uso-AudioMasterTool.pdf`). All eight are generated with
`python docs/fuente/generar_manuales.py` (`--idioma en` or `--idioma es` for just one) from:

- the program's help (`resources/help/help-en.md` and `ayuda.md`) and course (`resources/learn/learn-en.md` and
  `aprender.md`), the same texts the "Help" and "Learn" pages show;
- the pedal and preset catalogue (`docs/fuente/pedales-en.json` and `pedales.json`, written by the program itself with
  `AudioMasterTool --lang en --export-pedals docs/fuente/pedales-en.json` and `--lang es ... pedales.json`: real names,
  ranges and values);
- the recipes in `docs/fuente/posibilidades-en.md` (and `posibilidades.md`), the `plantilla-*-en.html` templates (and the
  Spanish ones), the tool list in `src/app/ToolCatalog.cpp` (translated with `resources/i18n/en.json`), the screenshots in
  `docs/fuente/capturas-en` and `capturas` (`--lang en|es --snapshot folder`) and the icons (`--export-icons folder`);
- `docs/fuente/guia-en.md` (and `guia.md`) for the user guide: it only sets the order, the texts come from the help;
- `docs/fuente/manual-tecnico-en.md` (and `manual-tecnico.md`) for the technical manual, which also takes passages from the help and `KNOWN-ISSUES.md`.

The PDFs need Google Chrome or Microsoft Edge installed; with `pip install pypdf`, the tables of contents show page numbers. Write the pedal
catalogue again for each version: the generator warns if it is from another one.

## Saved data

Settings are saved in `%APPDATA%\AudioMasterTool\AudioMasterTool.settings` (the language in `app.language`: `es` or `en`).
The open score is saved when closing in `sesion-partitura.musicxml`, next to the settings.
Projects, scores, the downloaded library, plugins, pedalboard presets (`Presets`) and exports go in
`Documents\AudioMasterTool`. The folder names inside it (`Proyectos`, `Exportaciones`, `Separaciones`...) are the same in both languages.
Downloaded updates go in `%APPDATA%\AudioMasterTool\Actualizaciones` (it can be deleted).
The separator model goes in `%APPDATA%\AudioMasterTool\Modelos` and yt-dlp in `%APPDATA%\AudioMasterTool\Herramientas`
(they can be deleted; they are downloaded again from the program). Separations and downloads, in `Documents\AudioMasterTool`.
If another data folder is chosen (Settings, Library or the installer), everything in `Documents` goes in it, and the models, voices, yt-dlp and
copies for reading go in its `Programa` folder. The choice is stored in `%APPDATA%\AudioMasterTool\carpeta-de-datos.txt` (`src/core/DataFolder.h`):
no module should build `Documents\AudioMasterTool` by itself, but call `folders::root()` or `folders::programFolder()`.
To go back to the initial configuration, just delete the settings file.
