<img src="packaging/icono/icono-256.png" alt="AudioMasterTool icon" width="96" align="right">

# AudioMasterTool

**English** · [Español](README.es.md)

**A complete music studio for Windows, free and open source.** Record, compose, mix, master, practise and DJ without
leaving the program, with artificial intelligence that runs on your own computer.

[![Latest version](https://img.shields.io/github/v/release/AudioMasterTool/AudioMasterTool?label=version&color=c9963a)](https://github.com/AudioMasterTool/AudioMasterTool/releases/latest)
[![Build](https://github.com/AudioMasterTool/AudioMasterTool/actions/workflows/build-windows.yml/badge.svg?branch=main)](https://github.com/AudioMasterTool/AudioMasterTool/actions/workflows/build-windows.yml)
[![AGPLv3 license](https://img.shields.io/badge/license-AGPLv3-3f8f83)](LICENSE)

### [⬇ Download for Windows](https://github.com/AudioMasterTool/AudioMasterTool/releases/latest/download/AudioMasterTool-Setup.exe) · [📘 User guide (PDF)](https://github.com/AudioMasterTool/AudioMasterTool/raw/main/docs/User-Guide-AudioMasterTool.pdf) · [📚 All the documentation](#documentation)

![The Studio with a song open: tracks, automation, mixer and browser](docs/fuente/capturas-en/studio.jpg)

**On this page**: [Documentation](#documentation) · [Install](#install) · [First steps](#first-steps) ·
[What you can do](#what-you-can-do) · [All the tools](#all-the-tools) · [Status and limits](#status-and-limits) ·
[For developers](#for-developers) · [License](#license-and-credits)

## Documentation

The links download the file directly.

| Document | What is inside | Download |
|---|---|---|
| **📘 User guide** | How to do everything, tool by tool. **Start here.** 64 pages. | [**⬇ English** (PDF, 5.6 MB)](https://github.com/AudioMasterTool/AudioMasterTool/raw/main/docs/User-Guide-AudioMasterTool.pdf)<br>[⬇ Español](https://github.com/AudioMasterTool/AudioMasterTool/raw/main/docs/Guia-de-Uso-AudioMasterTool.pdf) |
| **🎚️ Technical manual** | For sound engineers: signal path, internal values, the 32 effects with their ranges and working procedures. 89 pages. | [**⬇ English** (PDF, 5.2 MB)](https://github.com/AudioMasterTool/AudioMasterTool/raw/main/docs/Technical-Manual-AudioMasterTool.pdf)<br>[⬇ Español](https://github.com/AudioMasterTool/AudioMasterTool/raw/main/docs/Manual-Tecnico-AudioMasterTool.pdf) |
| **📄 Brochure** | Everything the program does, at a glance. 12 pages. | [**⬇ English** (PDF, 2.7 MB)](https://github.com/AudioMasterTool/AudioMasterTool/raw/main/docs/Brochure-AudioMasterTool.pdf)<br>[⬇ Español](https://github.com/AudioMasterTool/AudioMasterTool/raw/main/docs/Folleto-AudioMasterTool.pdf) |
| **🔎 Interactive manual** | The guide, every effect and the whole course in one page with search, to open in the browser. | [English](docs/Manual-AudioMasterTool-EN.html) · [Español](docs/Manual-AudioMasterTool.html)<br>On that page, press **⬇ Download raw file** |

The same texts are inside the program: the **Help** page (with search), **Alt** over any button to see what it does, and
**Learn**, a course with 53 lessons.

## Install

1. Download **[AudioMasterTool-Setup.exe](https://github.com/AudioMasterTool/AudioMasterTool/releases/latest/download/AudioMasterTool-Setup.exe)** and open it. It does
   not ask for administrator rights or install anything else.
2. If Windows shows "Windows protected your PC", press **More info → Run anyway**. It appears because the installer is not
   digitally signed yet ([signing policy](POLITICA-DE-FIRMA.md)).
3. Open AudioMasterTool. The first time it asks for the language, what you will do, which program you know and what it
   should sound through.

**Requirements**: 64-bit Windows 10 or 11. An interface with an ASIO driver reduces the delay when playing. With a
DirectX 12 graphics card, separating stems is faster. AI music needs a graphics card with Vulkan.

**Portable version**: download [AudioMasterTool-windows-x64.zip](https://github.com/AudioMasterTool/AudioMasterTool/releases/latest/download/AudioMasterTool-windows-x64.zip),
unzip it into a folder of yours (not *Program Files*) and open `AudioMasterTool.exe`.

**Updates**: the program looks for them once a day, checks their fingerprint and installs them when it closes. Your songs
and settings are not touched. What is new in each version is in [Releases](https://github.com/AudioMasterTool/AudioMasterTool/releases).

> This page describes version 0.52.0. If the one published in *Releases* is older, the newest features will arrive with the next one.

## First steps

1. In **New song**, choose a template, give it a name and press **Create song**.
2. On the track, choose your microphone's or guitar's input and press its red button to arm it.
3. Press the round button at the bottom to record, and again to stop. **Space** plays.
4. Add effects in **Pedalboard** and set the volumes in **Mixer**.
5. **File → Export the mix** saves the song as WAV, FLAC or MP3.

Coming from another program? The shortcuts and the position of the panels can match Studio One, Cubase, Pro Tools, Ableton
Live, Logic Pro, FL Studio or REAPER.

| Start screen | Initial setup |
|---|---|
| ![New song, with templates and recent songs](docs/fuente/capturas-en/tec-arranque.jpg) | ![Choosing the shortcuts and layout of the program you already know](docs/fuente/capturas-en/tec-programa.jpg) |

## What you can do

### Record and compose

- Up to **256 tracks** of audio, MIDI and drum machine. Takes are recovered if the program closes while recording.
- **Several passes, and keep the best** of each, with take lanes, folders, groups and VCAs.
- **Piano roll** with pitch bends and controllers, plus a live arpeggiator, chords and scale.
- **Elastic audio**: quantize what you played or move one hit by hand.
- **SFZ, SoundFont and VST3** instruments, a built-in synthesizer and 51 free libraries and plugins to download.

| Notes below the tracks | Elastic audio |
|---|---|
| ![Piano roll in the Studio](docs/fuente/capturas-en/studio-notas.jpg) | ![Hits found and quantized](docs/fuente/capturas-en/tec-elastico.jpg) |

### Mix and master

- **32 effects** and 56 presets in pedalboards per track, per take and on the master, plus your VST3 plugins.
- **Buses, sends, sidechain (VST3 plugins too) and automation** of any control, with delays compensated.
- **Keyboard, external MIDI gear and separate outputs** per track, MIDI clock and **Ableton Link** to play with other programs.
- **Vocals**: automatic or note-by-note tuning, harmonizer, de-esser and the "Easy voice" assistant.
- **Mastering** to the loudness each platform asks for, matching a reference song and comparing at equal volume.
- **To and from other programs**: DAWproject (Bitwig, Studio One, Cubase) and AAF (Pro Tools, Premiere, Resolve).

| Pedalboard | Mastering |
|---|---|
| ![A track's pedalboard with the parametric EQ](docs/fuente/capturas-en/studio-pedales.jpg) | ![Mastering, with before and after measurements](docs/fuente/capturas-en/mastering.jpg) |

### Repair and edit audio

- Cut, fade, normalize, change tempo and pitch, and process batches of files.
- Remove **noise, clicks, mains hum and reverb**.
- **Spectral editor**: mark a beep, a cough or a knock and erase it without touching the rest.

![Spectral editor with a beep and its harmonic selected](docs/fuente/capturas-en/editor-espectro.jpg)

### Use artificial intelligence

The program's models run on your computer: your songs never leave it. The largest ones are downloaded once from the program.

- **Separate stems**: vocals, drums, bass and the rest, and also guitar and piano.
- **Audio to score** or to MIDI, also with all the separated stems at once.
- **AI music**: from a description, from your tracks or from a file, with lyrics or instrumental.
- **A voice that sings your lyrics**, in Spanish or English.
- **Ask your assistant for a song** (Claude, for example): it works on a Studio project and you see every change appear.
  The assistant is an external service: it receives the project data (notes, names and measurements), not the audio.
  [How to connect it](docs/using-with-ai.md).

<p align="center"><img src="docs/fuente/capturas-en/tec-musica.jpg" alt="AI music window, with description and lyrics" width="640"></p>

### Practise, analyze and write

- **Practice**: slow down a solo without changing the pitch and loop the hard part, faster on each pass.
- **Analyze**: tempo, key and chords of any song while it plays.
- **Scores and tablature** with playback, MusicXML, MIDI and PDF. **Compose**: progressions, chords and scales.
- **Tuner** and **metronome**.

| Analyze | Scores |
|---|---|
| ![Chords, tempo and key of a song](docs/fuente/capturas-en/analysis.jpg) | ![Score with chord symbols](docs/fuente/capturas-en/score.jpg) |

### DJ

- **Two or four decks** with parallel waveforms, locked SYNC, scratch, loops and 8 pads per deck.
- Remove the vocals or the drums **while it plays**, two tempo-synced effect units, samples and a microphone.
- A library with smart playlists, rekordbox import, **Auto DJ** and session recording.

![DJ decks with two decks, mixer and library](docs/fuente/capturas-en/dj.jpg)

## All the tools

| Group | Tools |
|---|---|
| **Compose and record** | Studio · Drum machine · Compose · Scores · Instruments · Library |
| **Work on audio** | Audio editor · Mastering · Analyze · Stem separator · Converter · Tags · Downloads |
| **Play and DJ** | DJ decks · Practice · Metronome · Tuner |
| **Program** | Learn · Help · Devices · Settings · About |

In *Home → Choose tools* you can keep only the ones you use in view. The program is in English and Spanish.

## Status and limits

The project is under active development and runs hundreds of automatic tests on every change. Some parts **have not been
tested with real equipment yet**: ASIO interfaces, MIDI controllers, commercial VST3 plugins and opening the exported files
in other programs. Run a test before an important session.

- [Limitations and known issues](KNOWN-ISSUES.md)
- Something wrong? [Open an issue](https://github.com/AudioMasterTool/AudioMasterTool/issues) with the steps to repeat it, or use *About → Report a bug*.

## For developers

Made in **C++20 with JUCE 8**.

- [Building, code structure, publishing versions and generating the manuals](docs/development.md)
- [MCP server and command-line tool](docs/using-with-ai.md): 49 tools in JSON

## License and credits

Free software under the **GNU Affero General Public License v3** ([`LICENSE`](LICENSE)): you may use, study, modify and
redistribute it; if you distribute a version, you must offer its source under the same license. **The music you make is
yours**: the license covers the code, not your recordings. The downloadable instruments and the AI voices and models each
have their own license, shown in the program.

A project by **Carlos** ([@ccorderodev](https://github.com/ccorderodev)), programmed with the help of **Claude** (Anthropic),
on top of the work of JUCE, sfizz, FFmpeg, ONNX Runtime, Demucs, Basic Pitch and many other free projects. The complete
list, with authors and licenses, is in [`CREDITS.md`](CREDITS.md).
