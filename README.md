<img src="packaging/icono/icono-256.png" alt="AudioMasterTool icon" width="96" align="right">

# AudioMasterTool

**English** · [Español](README.es.md)

**Audio workshop for Windows: record, write, practise, master and DJ in a single program.**
Made in C++ with JUCE, with free instruments and effects, artificial intelligence that runs on your own computer,
a built-in self-production course and a studio interface inspired by audio hardware.

![AudioMasterTool home screen](docs/fuente/capturas-en/home.jpg)

- **Interactive manual**: [`docs/Manual-AudioMasterTool-EN.html`](docs/Manual-AudioMasterTool-EN.html) (download it and open it in your browser) · in Spanish: [`docs/Manual-AudioMasterTool.html`](docs/Manual-AudioMasterTool.html)
- **Brochure**: [`docs/Brochure-AudioMasterTool.pdf`](docs/Brochure-AudioMasterTool.pdf) · in Spanish: [`docs/Folleto-AudioMasterTool.pdf`](docs/Folleto-AudioMasterTool.pdf)
- **Manual for sound engineers** (PDF): [`docs/Technical-Manual-AudioMasterTool.pdf`](docs/Technical-Manual-AudioMasterTool.pdf) · in Spanish: [`docs/Manual-Tecnico-AudioMasterTool.pdf`](docs/Manual-Tecnico-AudioMasterTool.pdf)
- **Credits**: [`CREDITS.md`](CREDITS.md) · **License**: [AGPLv3](LICENSE)
- **Known limitations and issues**: [`KNOWN-ISSUES.md`](KNOWN-ISSUES.md)
- The program is in **English and Spanish** (interface, help, course, manuals and command-line tool); choose it in *Settings*.

## Contents

1. [What it does](#what-it-does)
2. [Download and install](#download-and-install)
3. [Status of each module](#current-status--v0252)
4. [Details of each tool](#interface)
5. [Composing with an AI](#using-it-with-ai-audiomastertoolcli-and-mcp-server) · [Building](#building-on-windows) · [Updates](#updates) · [GitHub Actions](#automatic-builds-github-actions)
6. [Code structure](#structure) · [Saved data](#saved-data) · [License and credits](#license)

## What it does

| Area | Tools |
|---|---|
| **Making music** | Multitrack **Studio** with audio and MIDI tracks, piano roll, comping, a pedalboard per track and on the master (32 effects, including a parametric EQ and sidechain between tracks, and 56 presets), automatic and note-by-note vocal tuning. **Drum machine** with any time signature and swing. **Scores** and tablature. **Compose** (progressions, circle of fifths, chords and scales). SFZ, SoundFont and VST3 **Instruments**, and a **Library** of 43 free instruments and plugins with their license in plain sight. |
| **Practise and analyse** | **Practice** (tempo and pitch separately, A-B loop), **Analyze** (tempo, time signature, key, chords and loudness), AI **Stem separator** (vocals, drums, bass and the rest), AI audio to score (separated stems too, drums included), **Tuner** and **Metronome**. |
| **Edit and release** | **Audio editor** (cut, fades, effects, noise removal), **Mastering** (styles, LUFS loudness, matching a reference, multiband, true-peak limiter, A/B at equal volume), batch **Converter**, **Tags** and cover art, **Downloads**. |
| **DJing** | **DJ decks**, two or four: parallel waveforms, locked SYNC, pads (hot cues, loops, rolls, slicer, stems...), tempo-synced effects, sampler, microphone, a library with playlists, Auto DJ, recording and MIDI controllers. |
| **Learning** | A 53-lesson **self-production course**, from sound basics to release, with practice tasks that open each tool. **Help** with search and an explanation of whatever is under the mouse (Alt). |
| **Composing with AI** | An AI assistant (Claude, for example) can **make a song from start to finish** with the **MCP server**: it creates the project, chooses instruments, writes chords, bass, drums and melody, builds the structure, mixes with the pedals, exports, checks the result with the analysis and masters it. The project opens in the Studio and you can watch it change live while the AI works. |
| **The program** | In **English and Spanish**. It **updates itself** from the versions published here (checked with SHA-256), protects your speakers from clipping, and comes with a command-line tool (`AudioMasterToolCLI`) with 49 JSON tools. |

## Download and install

**[⬇ Download AudioMasterTool for Windows](https://github.com/AudioMasterTool/AudioMasterTool/releases/latest/download/AudioMasterTool-Setup.exe)** (latest version)

1. Open `AudioMasterTool-Setup.exe` and follow the wizard (next, next, install). Nothing else needs to be installed and
   no administrator rights are needed: it installs for your user (`%LOCALAPPDATA%\Programs\AudioMasterTool`), with a
   Start menu shortcut and, if you want, one on the desktop. If you have Claude Desktop, a checkbox connects it to
   compose with AI.
2. Open AudioMasterTool. The first time it opens in the Windows language (Spanish if Windows is in Spanish, English
   otherwise); you can change it in **Settings**, where you also choose your sound card or interface (ASIO if it has it).

The program updates itself with each new version. Uninstall it from *Settings → Apps*; your settings, projects and
libraries stay where they were.

Windows may show "Windows protected your PC" because the installer is not signed yet: press **More info → Run anyway**. Signing is set up and
pending application: see the [code signing policy](POLITICA-DE-FIRMA.md).

**Portable version** (no installation): download `AudioMasterTool-windows-x64.zip` from the
[Releases](https://github.com/AudioMasterTool/AudioMasterTool/releases/latest) tab, unzip it into a folder of your own (not
in *Program Files*, so it can update itself) and open `AudioMasterTool.exe`.

Requirements: 64-bit Windows 10 or 11. Optional: a DirectX 12 compatible graphics card to separate stems faster.

## Authorship

A project by **Carlos** ([@ccorderodev](https://github.com/ccorderodev)), programmed with the help of **Claude** (Anthropic).
It uses the work of many people and free projects: JUCE, sfizz, TinySoundFont, Signalsmith Stretch, ONNX Runtime,
TagLib, FFmpeg, yt-dlp, Demucs, Basic Pitch, the Chakra Petch, Cinzel Decorative, Share Tech Mono and Bravura fonts,
and the authors of the library instruments. The full list, with authors and licenses, is in [`CREDITS.md`](CREDITS.md).

## Current status — v0.49.0

| Module | Status |
|---|---|
| Audio engine (ASIO, WASAPI / DirectSound), persistent device settings | ✅ |
| Interface size (80-250 %) and text size (90-130 %), applied right away, with the keyboard too | ✅ |
| Languages: English and Spanish in the interface, help, course, manuals and command-line tool; the Windows language the first time, changed in *Settings* (with a restart) | ✅ |
| Stem separator: vocals, drums, bass and the rest with AI (4-stem HT-Demucs, the fine-tuned one with a specialist per stem or the 6-stem one, which adds guitar and piano; on your own computer, with the graphics card via DirectML or with the processor); karaoke, vocals only, no drums...; to Practice, to the studio, to WAV or to a score | ✅ |
| Downloads: audio (MP3 / WAV) or MP4 video from web pages with yt-dlp; extracting the audio of a video on your computer | ✅ |
| Analyze: tempo and beats, time signature (4/4 or 3/4) and the "1", key, tuning (A4), chords (basic or with sevenths, sus4, diminished and inversions) and loudness (LUFS, true peak, LRA); playback with the current and next chord, transposing (the audio too), speed, tuning to 440, suggested capo; chord sheet, .lab and a score with chord symbols, piano and bass | ✅ |
| Mastering: styles, final loudness (EBU R128) and true-peak ceiling; high-pass, equalization, matching a reference song (linear-phase FIR), 3-band multiband (Linkwitz-Riley), bus compressor, x4 oversampled saturation, width and mono bass, true-peak limiter with lookahead; A/B comparison at the same loudness; WAV 24/16 (with dither), FLAC or MP3, one song or a batch | ✅ |
| Compose: progression generator (functional harmony rules or 14 well-known styles, with sevenths, editable chord by chord, transposed when the key changes), loop playback (chords, pulse or arpeggio, with bass), to the studio as a MIDI track, to a score with chord symbols or to .mid; interactive circle of fifths; dictionary of 23 chord types with guitar shapes worked out for 10 tunings and a chord identifier; 16 scales on piano and neck | ✅ |
| DJ decks: two or four decks with parallel zoomed waveforms (three colour bands, grid, markers and zoom); spinning turntable with scratch; tempo ±8/16/50 % with key lock; SYNC locked to a master deck; quantize; slip, reverse and censor; manual, automatic (1/16 to 64 beats) and saved loops; beat jumps; 8 pads per deck with 11 modes (hot cues with name and colour, loops, roll, jump, slicer, sampler, stems, effects, saved loops, tricks and key); live separation of vocals, drums, bass and other; two tempo-synced effects units (13 effects) per deck or on the master and a colour knob with 5 effects; 16 samples; microphone with talkover; mixer with LUFS-based auto gain, EQ with full kill, per-channel crossfader assign, limiter, headphones on 3-4 (aligned with the master) or split and booth on 5-6; library with tags, columns, playlists, smart playlists, prepare list, history, headphone preview and matches by tempo and Camelot wheel; importing the rekordbox collection (XML) and M3U playlists; 24-bit WAV recording with a track list (.txt and .cue) and "polishing" to -14 or -9 LUFS; MIX (automatic transition in phase and on the bar) and Auto DJ; MIDI controllers (learn, invert, importing Mixxx mappings, jog and lights) | ✅ |
| Tags (TagLib): title, artist, album, year, track and disc with totals, genre, composer, BPM, comment, lyrics and cover art for MP3, FLAC, Ogg, Opus, M4A, WAV, AIFF and more; several files at once, numbering tracks, filling in from the name, renaming from the tags; verified saving with no risk to the original. Converter: keeps tags and cover art, or sets another image | ✅ |
| Audio editor: spectrum (change only some frequencies with a rectangle, lasso or brush), repairing clicks, dropouts, mains hum and reverb, selection with zoom down to the sample, cut, copy, paste (also between files, with sample-rate conversion), delete, trim, silence, fades (3 curves), normalize to peak or loudness (LUFS with a true-peak limiter), reverse, polarity, DC offset, mono/stereo, noise removal with a learned profile; Process panel with volume, pan, tempo, pitch, fine tune and speed, and an effects pedalboard (the 32 pedals, presets and VST3) with preview and applying to the selection; monitor volume; undo and redo; saving to WAV 24/16, FLAC or MP3 with no risk to the original; batches | ✅ |
| Practice: opens a song (WAV, MP3, FLAC, OGG, M4A, video...), changes the tempo (25–200 %) without changing the pitch and the pitch (±12 semitones and cents) without changing the tempo, A-B loop with the tempo rising on each pass, saving to WAV or to the studio | ✅ |
| Scores: staff, tablature (guitar, bass, ukulele...), drums and chord symbols; writing with the mouse, the computer keyboard or a MIDI keyboard, recording by playing; playback with the instrument you choose for each part; opening and saving MusicXML and MIDI; exporting to PDF, WAV or the studio | ✅ |
| Transcribing a recording to a score or MIDI with AI (Spotify's Basic Pitch, included): detected tempo and first beat, likely key, two-handed piano, guitar, bass or melody; removes ghost harmonics and joins split notes; the separated stems at once, each into its own part with the same tempo, drums included (bass drum, snare, closed and open hi-hat and cymbals) | ✅ |
| Metronome: 20–300 BPM, 1–16 beats, beat note value, subdivisions (2, 3, 4), accent / normal / silent per beat, 3 sounds, volume, tap tempo, keyboard shortcuts | ✅ |
| Tuner: chromatic + 11 tunings (guitar, 4/5-string bass, ukulele, violin, viola, cello…), A4 from 415 to 466 Hz, C D E or Do Re Mi notation, input meter | ✅ |
| Batch converter (FFmpeg): any audio or video and headerless PCM (.raw/.pcm) to WAV, AIFF, FLAC, ALAC, MP3, AAC, Ogg Vorbis, Opus or RAW; quality, sample rate and channels; several conversions at once | ✅ |
| Instruments: library of VST3 plugins, SFZ libraries (sfizz engine) and SoundFont 2 (TinySoundFont), search and favourites, programs, plugin window, built-in electric piano, on-screen and computer keyboard | ✅ |
| Devices: MIDI keyboards and controllers over USB or Bluetooth (detected when plugged in and enabled automatically), connection notices, a meter for each audio input, automatic recovery of the chosen interface | ✅ |
| Tuner: choosing the audio input where the instrument is | ✅ |
| Studio: MIDI tracks with their own instrument (built-in, SFZ, SoundFont or VST3), recording notes from the MIDI keyboard (with sustain pedal and latency compensation), arpeggiator, chords and scale per track, piano roll (add, move, lengthen, velocity, pitch bends, controllers, quantize at 100/50 %, transpose, copy and duplicate), importing and exporting .mid, drums on channel 10 with General MIDI names | ✅ |
| Multitrack studio: layered recording from any input or the virtual instrument, a metronome that is never recorded (also only on outputs 3-4, 5-6 or 7-8), count-in, punch in/out or loop takes, markers, buses and sends with every path aligned, automation of volume, pan, sends, pedals and master (written by moving the controls or drawn), track freezing, tempo and time signature changes, mono monitoring and phase correlation, latency compensation (with automatic measurement), takes in 32-bit floating-point WAV (or 24-bit) that are recovered by themselves if the program closes while recording, crossfades when recording over and no clicks when starting, stopping, jumping or looping, audio import with alias-free sample-rate conversion, trim, split, fades, comping, loop, undo, selectable pan law, master with LUFS meter, export to 16-bit (dithered), 24-bit or 32-bit WAV / FLAC / MP3, at another sample rate and normalized, and of each track or group separately (stems); project autosave and backups | ✅ |
| Exchange with other programs: export and import of **DAWproject** (Bitwig, Studio One, Cubase...) with tracks, notes, mix, automation and VST3 plugins with their settings, and of **AAF** (Pro Tools, Premiere, Resolve...) with the audio edit | ✅ |
| VST3 plugins in a separate process: if one fails or hangs, the program goes on and the plugin is reopened with its settings | ✅ |
| Studio workflow: tap tempo, capturing what you just played on the MIDI keyboard even if you were not recording, stretching and transposing takes, project templates and full track presets, save as, packing the song into a .zip to share it, track height, configurable keyboard shortcuts, and a spectrum analyzer and vectorscope for the master | ✅ |
| Studio laid out like a DAW: side browser to drag instruments (marked as audio or MIDI), effects, beats and files; mixer; pedalboard and notes below the tracks; tools; shortcuts and panel positions like Studio One, Cubase, Pro Tools, Ableton Live, Logic Pro, FL Studio or REAPER; mastering the mix or a track without leaving; audio follows the tempo | ✅ |
| Start screen with new song (templates), recent songs and tools; initial setup (language, purpose, which program you come from, sound); choosing which tools are shown; configurable keyboard shortcuts throughout the program, also like rekordbox or Serato DJ, saved to a file | ✅ |
| Editing in the studio: selecting ranges on one or several tracks, copy, cut, paste (chained), duplicate, delete, remove time, insert silence, move takes between tracks, normalize and reverse a take, grid (bar, beat, 1/2, 1/4 or free), edit bar, context menu and shortcuts (Ctrl+C/X/V/D/A, Del, Esc) | ✅ |
| Pedalboard per track and on the master: 32 effects (convolution reverb and cabinet with your own impulse responses, gate, compressor, multiband, limiter, sidechain that follows another track, channel utility with phase, width and delay, tape, tube or transistor saturation, clipper, overdrive, distortion, fuzz, amplifier with cabinet, equalizer, studio parametric EQ with curve and spectrum, dynamic EQ, mid/side EQ, precision treble filter, wah, chorus, flanger, phaser, tremolo, delay, reverb, auto-tune, harmonizer, de-esser, doubler, ring modulator and lo-fi), VST3 effect plugins, presets | ✅ |
| Vocals: auto-tune (from natural to the Cher / robot effect) and manual note-by-note tuning, harmonizer, de-esser and doubler; 35 vocal presets in five sections and the three-step "Easy voice" assistant with key detection from the take | ✅ |
| Mini player in the status bar: says which tool is still playing when you change page, with pause / resume, stop and go to it | ✅ |
| Using it with AI: AudioMasterToolCLI with 49 JSON tools and an MCP server over stdio (older versions and 2026-07-28), with allowed folders and never overwriting: 8 audio tools (analyse, measure, master, convert, tags) and 41 to compose a whole song in a Studio project (tracks and instruments, chords with voice leading in 8 styles, bass in 7 styles, drums with 42 beats or patterns of its own, melodies note by note, copying and clearing bars, changing the tempo without displacing the notes, mixing with pedals, presets, buses, sends and automation, tempo and time signature changes, normalized export, importing audio, and singing lyrics) | ✅ |
| Live studio: if another program (an AI with the MCP server) changes the open project, the Studio reloads it by itself; if there are unsaved changes, it asks | ✅ |
| Help: a detailed guide with search and help for what is under the mouse while holding Alt (F1 makes it sticky) | ✅ |
| Learn: a 53-lesson self-production course in 10 blocks, each lesson with a foldable "Going deeper" section (basics, home studio, writing, recording, editing, mixing, mastering, releasing...), search, saved progress and practice tasks with a button that opens the tool or the help topic | ✅ |
| Songs you can share: the project stores no paths from your computer and, when opened on another one, the program offers to download the missing instruments | ✅ |
| Downloadable library: 51 verified free instruments and plugins (including our own MC packs: afro, club, house, flamenco and Latin percussion), with their license marked, and a search for SFZ and SoundFont libraries on GitHub | ✅ |
| Updates from the versions published on GitHub, checked with SHA-256 and with an Ed25519 signature (once the repository has a key), downloaded in the background and installed automatically when the program closes, rolling back if they fail | ✅ |
| Bug reports: a log that survives an unexpected close; on reopening, the program offers to send it by email or as a GitHub issue, with a preview, no personal data and the computer details only if ticked | ✅ |
| Output protection: nothing goes over 0 dBFS and no broken value (NaN) goes out to the speakers; clipping and audio dropout warnings in the status bar | ✅ |
| Manual: interactive HTML (every tool in detail, a reference of the 32 pedals with their controls, ranges and values, the 56 presets, usage recipes and the full course) a 12-page PDF brochure and a technical PDF manual with the signal path and the internal values (`docs/`), in English and Spanish, generated from the program's help, course and pedal catalogue | ✅ |
| Drum machine: 16 patterns in any time signature (1–16 / 2, 4, 8, 16), grid note value, 1–8 bars and swing; song mode; 42 factory beats, each with its tempo; synthesized kit (acoustic, 808, 909) or library kits (SFZ, SoundFont, VST3); recording into the studio, in sync; export to WAV, MIDI or a studio track | ✅ |

## Interface

Studio style with steampunk touches: riveted metal plates, brass, glass displays
with glowing nixie-style digits and coloured pilot lights.

- **Home**: one card per tool.
- **Sidebar**: direct access to each tool; the button at the bottom collapses it to show only the icons.
- The fonts are included in the program (Chakra Petch, Cinzel Decorative and Share Tech Mono,
  SIL Open Font License 1.1; see `resources/fonts`).

## Metronome shortcuts

| Key | Action |
|---|---|
| Space | Start / stop |
| ↑ / ↓ | ±1 BPM |
| Page Up / Page Down | ±5 BPM |
| T | Tap tempo |

## Instruments and devices

- **MIDI keyboards**: plug them in over USB and they appear in *Devices* without doing anything else. Over Bluetooth
  (Windows 10/11) you have to pair them first in the Windows Bluetooth settings. What you play sounds on the instrument
  chosen in *Instruments*, whatever page you are on.
- **Guitars, basses, microphones** (jack, XLR…): they connect to the audio interface. In *Devices* each active input
  has its meter: the one that moves when you play is your instrument's. The tuner can listen to just that input.
- If you unplug the audio interface, the program carries on with the Windows one and, when you plug it back in, picks it up by itself.
- **Library**: in *Instruments → Folders…* say where you keep SFZ or SoundFont (.sf2) libraries and press
  *Scan*. VST3 plugins installed in the standard folders are found with *Scan → samples and plugins*.
  If a plugin crashes while being scanned, it is set aside and the scan goes on (it can be tried again from *Folders…*).
- **Several instruments at once** (*Add* button, up to 8): each with its own keyboard range, octave and volume, to split
  the keyboard or layer sounds.
- **Keys** (in *Instruments*, with an SFZ loaded): change which keys play each sound without modifying the original file
  (the changes go in an `.amtteclas` file next to it and apply across the whole program).
- SFZ files that are only parts of others (`#include`) are not listed. Do not delete them: the instrument that uses them needs them.
- Free libraries: download them from the *Library* page (see below).
- CLAP plugins cannot be loaded yet: JUCE can only host VST3 on Windows.

## Studio

- **Project**: *New* creates a folder in `Documents\AudioMasterTool\Proyectos\<name>` with `project.xml` and the
  `Audio` subfolder with the takes (24-bit WAV, or 32-bit floating point if you choose it in *Latency*). Takes are saved automatically when you finish recording; other
  changes, with *Save* (and also when you change project or close the program).
- **Tracks**: each one records an audio input (mono or a stereo pair) or the **virtual instrument** (whatever is
  loaded in *Instruments*, played with the MIDI keyboard or the on-screen one; it also works for SFZ drums).
  Buttons: red dot = arm for recording, headphones = monitor the input with the effects, M mute, S solo, FX pedalboard.
- **Recording** (round button or Ctrl+Space): records on all the armed tracks over what is already recorded. The new take covers the previous one
  only in the recorded section, coming in and out with a 10 ms crossfade. Starting, stopping, jumping and the loop
  wrap use a 5 ms fade, with no clicks. With *Count-in*, 1 or 2 bars of metronome play before it starts. If the disk
  cannot keep up (each take has a 20 s buffer), the lost section is left silent and the rest of the take stays in place.
- **Metronome**: heard while you play back or record, but it never goes into the takes or the export.
  Use headphones when recording with a microphone so it does not leak in through the air.
- **Latency**: compensated automatically with what the audio interface reports. If a take ends up early or late,
  adjust it in *Transport → Latency...* (±5 to ±30 ms) or use *Measure the latency automatically* there: with a cable from an
  output to an input (or the microphone in front of the speaker) three noise bursts play, the time they take to come
  back is measured and the adjustment is proposed. The pedals' own delay (auto-tune and the harmonizer, about
  38 ms with a medium voice at 48 kHz, and whatever VST3 plugins declare) is also compensated on playback and export, so
  the track stays in place; when monitoring the input live that delay is heard.
- **Effects**: it always records dry; the pedalboard is applied on playback, when monitoring the input and on export,
  so it can be changed afterwards. Bypassing or enabling a pedal while playing uses a 10 ms crossfade and keeps its
  delay, so the track does not jump. Double-clicking a knob returns it to its initial value. VST3 effect plugins
  from the library can also go on the pedalboard.
- **Takes**: drag them to move them (they snap to the beat; with Shift they move freely), Del deletes the selected one.
  Drag an audio file (WAV, AIFF, FLAC, OGG) onto a track to import it.
- **Editing**: trim by dragging the edges (what is trimmed can be recovered), split with the split tool, Alt+X or right-click,
  fades with the handles at the top of the selected take and per-take volume. With Ctrl, the right edge stretches the take without changing its pitch. The original audio is never touched.
- **Several takes (comping)**: when recording on top, the earlier passes stay underneath. Right-click → *Choose the
  take for this section*: the chosen pass plays in that section, across the whole loop or whole, with click-free cuts.
- **Loop**: by dragging over the ruler; L turns it on. Only on playback (recording goes straight through).
- **Undo / redo** (Ctrl+Z / Ctrl+Y, 100 steps): tracks, takes, controls, sends, pedals, automation and tempo.
- **Buses and sends** (*Track → Bus* and each track's **BUS** button): track groups and shared effects, with pre- or post-fader sends.
  Delay lines keep the paths aligned even when they carry pedals that delay the sound.
- **Automation**: **Write** (K) records whatever you move while it plays; the **A** button opens lanes below the track so you can draw it, with
  straight lines, curves and steps. Live
  playback and export are the same.
- **Freeze** (track gear): the track plays already rendered and frees the processor; unfreeze it whenever you like.
- **Tempo and time signature changes**: right-click the ruler. Tracks follow the tempo: notes stay in their bar and
  audio stretches without changing pitch, always from the original take (chosen in *Transport → When the tempo changes*).
- **Mastering** (on the mixer and in each track's menu): opens the mastering panel with the mix or with one track. *Put on the track*
  makes the result play; unfreezing takes it back to its takes and pedals.
- **Master**: pedalboard for the whole mix with presets that end in a limiter (ceiling -1 dB) and an
  ITU-R BS.1770 / EBU R128 loudness meter (short-term, integrated LUFS and true peak).
- **Export**: mixes everything down to 24-bit WAV, FLAC or 320 kbps MP3 (with the included FFmpeg) in `Documents\AudioMasterTool\Exportaciones`,
  as it is or adjusted to -14, -16 or -23 LUFS (two passes: it measures, adjusts the volume and limits to -1 dB).
- Up to 256 tracks. Takes longer than 30 seconds are read from disk as they play (about 4 MB per stereo track); each take can be up to 2 hours.
- **Several takes at once** (Ctrl or Shift + click), take groups and **ripple** editing on the track or on the whole song.
- **Take lanes**: each pass on its own row; drag over the one you want to hear in each section.
- **Folders**, **VCAs** and **track groups**, and **pedals for a single take**, with their tail.
- **Elastic audio**: quantize recordings to the grid, move hits by hand and split at them, with several microphones at once.
- **Drag and drop**: tracks (also into folders, buses and VCAs), instruments, effects, pedals, presets and files, onto the song, the mixer or the pedalboard. A label says what will happen.

| Key (Studio) | Action |
|---|---|
| Space | Play / stop |
| Ctrl+Space (or Num *) | Record / stop |
| Home (or ,) | Go to the start |
| L (or Num /) | Turn the loop on / off |
| C | Metronome |
| 1, 2, 3, 4, 5 | Arrow, range, split, eraser, pencil |
| N | Snap to grid |
| Alt+X | Split the take at the cursor |
| D (or Ctrl+D) | Duplicate |
| Ctrl+G / Ctrl+Shift+G | Group / ungroup the selected takes or tracks |
| Ctrl+Alt+R | Ripple |
| Del | Delete |
| Ctrl+Z / Ctrl+Y | Undo / redo |
| T | Add a track |
| M, S, R, U | Mute, solo, arm and monitor the selected track |
| A / K | Show / write automation |
| Shift+T | Tap tempo |
| Shift+R | Capture what was played on the MIDI keyboard |
| F2, F3, F11, F5 | Notes, mixer, pedalboard, browser |
| E / W | Zoom in / out |
| Ctrl+E | Export the mix |
| Ctrl+S / Ctrl+Shift+S | Save / save as |

These are Studio One's. *View → Keyboard shortcuts* can switch to Cubase's, Pro Tools', Ableton Live's, Logic Pro's, FL Studio's or REAPER's, and change them one by one.

## Vocals

- **Easy voice** (button on the track's pedalboard): three steps. 1) Style: one of the 35 vocal presets, in sections
  (Tuning, Harmonies, Ambience, Character and Specials). 2) Key:
  "I don't know" (corrects to the nearest note), *Detect it in my take* (analyses up to 90 s of what is recorded on the track) or
  choosing it. 3) How noticeable the tuning is (from soft to robotic) and voice type. It is heard straight away; *Go back to how it was*
  leaves the pedalboard as it was. Afterwards each pedal can be fine-tuned.
- **Auto-tune**: key and scale (chromatic, major, natural minor, harmonic minor, pentatonics and blues),
  speed (0 ms = Cher effect; 50–150 ms natural, lets the vibrato through), strength, transposition ±12 semitones,
  formant ±6 (timbre without changing the note) and voice type (low, medium, high). It detects the pitch with YIN and changes it with
  PSOLA, inside the program. The analysis marks follow the real period of the voice (measured by correlation in each
  grain), so at speed 0 the note comes out flat even if the voice has vibrato or slides. It works with a single voice
  or an instrument playing one note at a time.
- **Harmonizer**: a second voice at a 3rd, 4th, 5th, 6th or octave (up or down) within the scale.
- **De-esser**: lowers the s's above the chosen frequency; *Listen to s's* to adjust it by ear.
- **Manual tuning** (right-click on a take): the sung notes over a semitone grid; they can be dragged,
  moved to the nearest semitone or flattened (vibrato and drift). A new take is created (PSOLA synchronised with the
  period, it keeps timbre and length) with an `.amtpitch` next to it to edit it again; the original is not touched.
- **Doubler**: two slightly shifted copies left and right.
- **Ring modulator** (robot, alien voice) and **Lo-fi** (bits and sample rate: telephone, walkie-talkie, 8-bit).
- Since recording is always dry, all of this can be changed afterwards without singing again.

## Help

- **Help** page: one topic per tool, keyboard shortcuts and troubleshooting, with search (accents and capitals
  do not matter). The *Help* button at the top of each page opens its topic.
- **Alt + mouse**: while you hold Alt, a box explains what is under the mouse (buttons, each pedal's
  controls, areas of the page). **F1** makes it sticky without holding Alt; F1 or Esc remove it.
- The help text is in `resources/help/ayuda.md` (Spanish) and `resources/help/help-en.md` (English), inside the executable.

## Practice

- Open a song with the button or by dragging it onto the page. WAV, AIFF, FLAC, OGG and MP3 are read directly; M4A/AAC,
  Opus, WMA and the audio of videos (MP4, MKV, WEBM, MOV, AVI) are read with the converter's FFmpeg. Up to 20 minutes.
- **Tempo** from 25 to 200 % without changing the pitch, and **pitch** from −12 to +12 semitones (plus ±50 cents to tune
  to an out-of-tune recording) without changing the tempo. Engine: Signalsmith Stretch (MIT).
- **A-B loop**: drag over the waveform, or press A and B (keys `[` and `]`) while it plays. *Raise the tempo on each
  pass* starts slow and speeds up by itself (+1, +2 or +5 % per pass) up to 100 %.
- Click the waveform to go to that point. Keys: Space play, ←→ 5 seconds, ↑↓ tempo ±5 %, `+`/`-` semitone,
  L loop, Home back to the start (or to A).
- **Save**: WAV with the chosen tempo and pitch (the song or just the A-B section) or as a new studio track.

## Analyze

- Open a song (the same formats as Practice) and it is analysed on your own computer in a few seconds:
  - **Loudness** per ITU-R BS.1770-4 / EBU R128: integrated, true peak and loudness range (LRA, EBU Tech 3342).
  - **Tuning**: average deviation of the spectral peaks from A4 = 440 Hz.
  - Tuned **chromagram** (highs and lows separately, with logarithmic compression and without each octave's
    local mean to keep the notes and not the percussion).
  - **Tempo and beats**: spectral flux, autocorrelation and dynamic-programming tracking (Ellis, 2007).
  - **Chords**: templates with harmonics per beat and a hidden Markov model (Viterbi) that favours a chord
    lasting several beats and the chords of the key; the bass decides the root and the inversions.
  - **Key**: Krumhansl and Kessler profiles plus the chords (how much the key's chords and the tonic chord sound).
  - **Time signature**: where the chord changes and the strong beats fall (3/4 only with clear evidence).
- Tested with synthetic songs of known chords, tempo, time signature and tuning (pop in C, A minor with
  dominant, sevenths in Eb tuned +35 cents, a waltz in 3/4, changes every two beats, noise and silence): correct tempo,
  key and time signature and more than 99 % of the chords. **It has not been measured with annotated real recordings**: with
  real songs (distortion, vocals, complex harmonies) it will be less accurate; the chords are a starting point.
- It plays with its own player (speed without changing the pitch, transposing the audio, tuning to 440).
- It exports the chord sheet (.txt), the chords with times (MIREX .lab) or a chord score (chord symbols,
  piano and bass) to the Scores page.

## Mastering

- Offline chain (`src/dsp/Mastering`, pure C++, with tests): 4th-order Butterworth high-pass, linear-phase
  FIR (4097 coefficients) to match the average third-octave spectrum to a reference (±6 dB, without
  changing the level), four-band equalization, three-band multiband with 4th-order Linkwitz-Riley crossovers
  (flat sum) and a threshold taken from the song itself (95th percentile), bus compressor (90th percentile), tanh saturation
  with x4 oversampling, mid/side with mono bass, and a true-peak limiter (x4 detection, 1.5 ms lookahead,
  program-dependent release). The gain is adjusted over several passes to the requested loudness and
  the true peak is checked with the BS.1770 meter.
- Tested with test signals: it reaches the requested loudness (±0.3 LU) without going over the ceiling in all seven styles;
  with everything off the output is identical to the input; it sees the peaks between samples; the high-pass, air, mono
  bass and reference matching do what they say (measured). When re-reading the exported files, WAV and FLAC give the
  same loudness and peak; MP3, as is normal, raises the true peak somewhat (a few tenths).
- A/B comparison at the same loudness (the louder one is lowered), waveforms of both versions and a before-and-after
  report (LUFS, true peak, LRA, PLR, limiter reduction) with warnings.
- Exports to 24-bit WAV, 16-bit WAV with TPDF dither, 24-bit FLAC or 320 kbps MP3 (FFmpeg); batches of songs.
- **Advanced mode**: every parameter by hand (`dsp::mastering::Advanced`): 12/24 dB/oct high-pass, 4-band parametric EQ,
  multiband crossovers, threshold (fixed or automatic), ratio, attack, release, knee, gain and width per
  band, bus compressor with a sidechain filter, saturation (drive and mix), stereo image and limiter
  (lookahead, release, loudness and ceiling). Simple mode is a way of filling in those parameters: with the
  same values, both give exactly the same audio (tested). User presets in JSON (`.amtmaster`).
- Speed (optimized build, one core of the test environment): 2 to 6 seconds per minute of song depending on
  the style; the result is computed in the background while the knobs are moved.

## MIDI tracks and piano roll

- `studio/MidiSequence` (pure C++, with tests): notes in seconds from the start of the take (like audio:
  changing the tempo does not move what was recorded), notes from recorded messages (sustain pedal, repeated notes,
  notes left hanging at the end), quantizing with strength and note ends, transposing, velocity, events of a placed section
  (notes starting before the section do not play; those going past the end are cut off at the end) and .mid files
  (type 0, 960 PPQ, with the project tempo and time signature; when reading, all tracks and channels together with their tempo
  map and the length up to the last event). Round trip through a file: error under 1 ms.
- `StudioEngine`: `TrackSource::midi` with a `MidiInstrument` per track (its `InstrumentHost`, the reference to
  reload it, channel 10 and a queue for the interface's notes). MIDI takes are `ClipData` with `midi` instead of
  audio, so moving, trimming, splitting, copying, pasting, comping and undo are the same as for audio. When
  building the arrangement the events are computed in project samples; the audio thread looks them up with
  `lower_bound`, turns notes off when stopping or jumping and does not allocate memory (MIDI buffer reserved when the track is created).
  Recording: messages in a vector reserved at the start (131,072), minus the output latency. The .mid files are written when
  the project is saved (only the ones in use). The library instrument is reloaded with a loader provided by the
  interface; plugins save their state in the project.
- Tested (with the built-in instrument): the recorded note starts where it was played minus the output latency (sample-
  exact), plays back and goes silent when stopping in the middle of a note, is exported in the mix, survives saving and
  opening, and a drum .mid switches to the built-in drums. Not tested with real MIDI keyboards or VST3 plugins
  (the test environment has none).

## Compose

- `theory/MusicTheory` (pure C++, with tests): 23 chord types and 16 scales; names with the correct spelling
  (E# in F# major, Cb, Bbb), key signatures, diatonic chords with Roman numerals and function, circle of fifths and
  chord identification from their notes (exact first, then allowing the fifth to be omitted; inversions
  score lower).
- Progression generator: weighted functional movements (tonic → subdominant → dominant → tonic, with
  variants), the penultimate chord has to be able to lead to IV, V or vii and the last one is V, IV or vii (it wants to return to the
  tonic in the loop). In minor, V and vii° come from harmonic minor and VII from natural minor. Deterministic by seed
  (tested with 200 seeds). 14 fixed styles (9 major and 5 minor).
- Guitar shapes: a search in 4-fret windows plus open strings for any tuning, with rules (no
  muted strings in the middle, correct bass except for re-entrant tunings, the fifth can be omitted, barre, at most
  4 fingers) and a cost that favours low position, little stretch, few fingers and open strings. The tests check the
  textbook shapes (C x32010, G 320003, F 133211 with a barre, Bm x24432, A7 x02020, ukulele C 0003, D in Drop D
  000232). They are computed shapes: among the 8 shown there may be an unusual but playable one.
- `SequencePlayer`: its own player with the built-in synth, sample-exact (a note at 0.25 s starts at
  sample 12,000 ± 1 at 48 kHz), loop and strummed single notes. It does not allocate memory on the audio thread.
- To the studio: `StudioEngine::addMidiSequence` creates a MIDI track with the progression at the project tempo, at the cursor's
  bar. To a score: the progression goes through the same MIDI import as scores and gets its chord symbols.
- Not tested by ear on Windows or with users: the tests are automatic on Linux.

## DJ decks

- `dsp/DjEq` (pure C++, with tests): 3-band isolator with 4th-order Linkwitz-Riley crossovers (250 Hz and 2.5 kHz;
  the low band goes through the same phase rotation as the rest, so at the centre it is flat: ±0.05 dB measured) and full kill
  (-60 dB = 0); one-knob filter (low-pass down to 60 Hz / high-pass up to 10 kHz, 4th order with some resonance).
  Controls smoothed every 32 samples.
- `dj/DjEngine` (in the `AudioEngine`): each deck is a `PracticePlayer` (with KEY, the tempo goes through Signalsmith
  Stretch; without KEY, direct resampling like vinyl). Gain → EQ → colour → meter → CUE → fader × crossfader
  (constant power or fast cut; each channel on one side, the other or straight through) → pad effect → effects units →
  master (+ sampler) → booth (5-6) → + microphone → true-peak limiter (-0.3 dB). Headphones: outputs 3-4 or split.
  Recording with a `ThreadedWriter` (6 s queue) and hand-over to the audio thread without locks.
- Analysis on load with `analyseSong` (basic chords). The grid (`dj::steadyGrid`) is the straight line that explains most of
  the detected beats, even if the analysis slips onto the off-beat at times: where the lows hit decides the phase. The tempo
  is kept between 70 and 190. With 12 generated songs from 96 to 134 BPM, all 12 come out with their exact tempo. If the
  tempo really changes, what was detected is kept.
- **Locked SYNC**, on the audio thread: the deck follows the master's tempo (also at double or half) and, if it drifts more
  than 6 ms, corrects the phase with up to ±3 % speed until it is within 1.5 ms.
- **Slip** (`slipBegin` / `slipReturn`): the song keeps counting underneath; rolls, the slicer, censor and scratching with
  return come from it. **Stems** (`StemSet`): 16 bits in memory; what plays is the song minus what is muted, so with all of
  them on it is the original file. `separation/StemSeparator` splits them in the background and they are kept as FLAC
  (`dj-pistas`, up to 4 GB).
- **Effects** (`dsp/DjFx`): 13 tempo-synced ones, with the tail separate from the switch, and 5 colour ones. One instance
  per deck and unit; those not sounding use no CPU.
- **Library** (`dj/DjLibrary`, with tests): `dj-canciones.xml` (it understands earlier versions') and `dj-listas.xml`; it
  imports rekordbox XML (tags, grid, hot cues, loops, playlists) and M3U. Folders and tags are read in the background.
- **Interface** (`modules/dj`): `DjComponent` holds the logic; `DjWaves`, `DjDeck`, `DjMixer`, `DjPanels` and
  `DjLibraryView`, the views; `DjMoves`, tricks and automatic mixing; `DjMidi`, controllers and lights. Waveforms are written
  pixel by pixel into an image and the position is smoothed between audio blocks.
- Tested: crossfader, bass kill (only the other deck remains, 0.1245 against 0.1250 RMS), CUE on 3-4 and
  split, tempo 110 % on vinyl (exact advance), the recording matches what comes out (difference 1·10⁻⁷, 24 bits).
- MIDI controllers (`dj/DjMidiMap`): learning any button, fader, knob or relative encoder per device,
  inverting, saving in `dj-midi.xml` next to the settings and importing the direct assignments of a Mixxx mapping
  (`.midi.xml`; the control names were checked against the Mixxx 2.4 manual). A device marked as a
  controller does not send notes to the instrument or the studio (`DeviceHub::setControllerDevices`); its messages arrive through
  their own queue that the page reads every 5 ms. Lights are the same note with velocity 127 or 0. The jog is assigned with Learn (relative
  wheel + touch sensor; in Mixxx the jog wheels go through scripts and are not imported).
- Turntable and tricks: `PracticePlayer` has a **vinyl mode** (direct reading at variable speed,
  also backwards or stopped, smoothed over 8 ms and with the signal attenuated below 10 % speed so that the
  stopped record leaves no DC). Scratch = playback chases the position of the hand (30 ms); brake and rewind
  = speed ramps on the audio thread. Echo out cuts with a performance gain separate from the fader
  (before the effects, so the tail continues). Roll and build-up set loops on the grid and when they finish jump to where
  the song would be. Tests in `amt_dj_tests` (engine and vinyl mode) and by ear by recording the session: the echo tail falls from
  -18 to -90 dB in 5 s, the sweep and the build-up remove the lows (0-3 % of the energy below 200 Hz) and come back on the hit.
- MIX: it picks the deck that is playing (the most audible if both are), matches the other's tempo (±12 % at most,
  also at double or half), starts it silently at its CUE or first bar beat with sound, aligned so
  that its bar falls on the next bar of the one playing, and automates fader, crossfader, lows/highs or filter
  every 10 ms. Auto DJ: loads the next one in the list, mixes with a margin before the real end (without the silence or the
  tail) and brings the tempo back to the original over 32 beats.
- Not tested: with a real 4 or 6-output interface, with a microphone, with headphones and with a real DJ controller,
  lights included (the assignments
  and the Mixxx import are tested with simulated messages). The band order of the Mixxx equalizer
  (parameter1/2/3 = low/mid/high) is not in its manual: if it comes out swapped on a controller, fix it with
  Learn.

## Tags

- `tags/AudioTags` on TagLib 2.3.2 (static, without zlib): reads and writes with the common property table
  (TITLE, ARTIST, ALBUM, ALBUMARTIST, DATE, TRACKNUMBER, DISCNUMBER, GENRE, COMPOSER, BPM, COMMENT, LYRICS) and the
  images with the complex "PICTURE" properties, the same for every format. Track and disc: "3/12" in ID3 and MP4;
  TRACKTOTAL / DISCTOTAL in FLAC and Ogg. Only the keys that change are rewritten (multiple values
  and tags that are not edited are kept). MP3 in ID3v2.3.
- Saving: a copy next to the original with the same extension, writing, reading back and comparing field by field and the
  images, and only then `File::replaceFileIn` (ReplaceFile on Windows). If it fails, the copy is deleted.
- Tested with MP3, FLAC, Ogg Vorbis, Opus, M4A (AAC), WAV and AIFF: the 14 fields and the cover art come back the same and the
  audio length does not change; a file that is not audio is rejected without touching it.
- Filename patterns accept the keys in English ({title} {artist} {album} {albumartist} {year} {track} {disc} {genre}
  {composer}) and in Spanish ({titulo} {artista}...).
- Converter: FFmpeg copies the text (`-map_metadata 0`) but not the cover art (it only takes the audio track); when
  each file finishes, `tags::copy` passes the tags and images from the original to the result (or the chosen image).

## Audio editor

- Operations in `src/dsp/AudioEdit` (pure C++, with tests): copy, remove, insert (mono and stereo adapt),
  trim, silence, linear / equal-power / logarithmic fades, volume, normalize to peak, reverse,
  polarity, remove DC offset (subtracts the mean and a 5 Hz high-pass in both directions, with no phase shift), channels,
  removing silence at the ends and batch processing.
- Normalizing to loudness uses the mastering chain without filters, tone or compression: only gain and the
  true-peak limiter. Tested: from −20 to exactly −16 LUFS, and the waveform is the same multiplied by a number (without limiting).
- Noise removal: spectral subtraction with Wiener gain (2048 STFT with a Hann window and 75 % overlap, a reduction
  floor, smoothing across bins and over time, rising faster than it falls). In the test (a note with harmonics
  and white noise), the signal-to-noise ratio goes from 18.5 to 30.4 dB, the noise alone goes down from −34 to −54 dBFS and the note
  loses 0.1 dB. With changing noise (people, traffic) it does much less; it is not an AI voice cleaner.
- Speed (optimized build, one core of the test environment): noise removal, about 2 s per minute of
  stereo audio; normalizing to loudness, about 2 s per minute.
- The document is a shared immutable buffer: each change creates a new one and the previous one goes onto the undo stack
  (up to 1.5 GB and 200 steps) without copies for the player.
- Saving writes to a temporary file next to the destination and replaces it at the end (`src/media/AudioFileWriter`,
  shared with Mastering).
- Process panel (`modules/editor/EditorProcessing`, `EditorProcessPanel`): the editor's player is a
  `PracticePlayer` that reads the document's shared audio without copies and, with tempo 1 and pitch 0, directly
  (Hermite interpolation, exact at integer positions); with tempo or pitch it goes through Signalsmith Stretch, and
  speed is added to both. After the player, the editor's effects chain (`AudioEngine::getEditorChain`,
  the same `EffectChain` as the studio) and the gain and pan, only with the preview on and the page
  visible. Apply does the same offline on a thread: tempo and pitch with the same stretcher (`PracticePlayer::render`),
  speed only with resampling, effects with the chain taken exclusively (`EditorChainLease`: the audio thread stops
  using it and the device does not re-prepare it meanwhile), pedal delay compensated and a tail down to -90 dB if
  processing up to the end. Tested: limiter without gain = the same waveform in place (error 0); speed 200 % = exactly
  half the samples and twice the frequency; tempo 50 % = twice as long at 440 Hz; pitch +12 = 880.5 Hz.
- Its own resampling (pasting between sample rates and speed): sinc with a Kaiser window of 48 taps per side, an
  anti-aliasing filter when reducing. Maximum error 3·10⁻⁶ for 44.1 → 48 kHz; 23 kHz when going from 96 to 44.1 kHz is at -100 dB.
  It replaces JUCE's `WindowedSincInterpolator`, which delayed what was pasted by 100 samples, lost the end and had an
  error of about -40 dB.

## Stem separator

- Open a song or a video (or drag it) and press **Separate**. It comes out in four stems (drums, bass, others
  and vocals) or six with the 6-stem model (also guitar and piano), which are saved automatically as WAV in `Documents\AudioMasterTool\Separaciones\<song>`.
- Check the stems you want to hear (or choose *No vocals (karaoke)*, *Vocals only*, *No drums*...) and take them to
  **Practice** (tempo, pitch and loop), to the **studio** (one track for each), to a WAV with the mix or to a score
  (**Checked ones to score**, see [Scores](#transcribing-the-separated-stems-and-the-drums)).
- Models: Meta's **HT-Demucs** in ONNX format, exported by StemSplitio on Hugging Face (MIT license). Chosen in the
  *Model* list:
  - *HT-Demucs (4 stems)* (`StemSplitio/htdemucs-onnx`): the fastest.
  - *Fine-tuned HT-Demucs* (`StemSplitio/htdemucs-ft-onnx`): one specialist per stem; according to the Demucs authors it
    takes about four times longer and may separate a bit better.
  - *6-stem HT-Demucs* (`StemSplitio/htdemucs-6s-onnx`): adds guitar and piano; the authors warn that guitar comes out
    acceptable but piano does not work well yet.
  They do not come with the program: each one is downloaded once with the *Download model* button, pinned to a specific
  version of the repository and checking the SHA-256 fingerprint of each file. They are saved in `%APPDATA%\AudioMasterTool\Modelos`.
- It runs with **ONNX Runtime 1.22** (MIT), which comes next to the executable. With *Use the graphics card*
  **DirectML** is used (AMD, Intel or NVIDIA cards with DirectX 12); if it is not available or fails, the processor is used, which
  is quite a lot slower (several minutes per song), also if the card fails halfway: it continues from that section.
  It comes with **DirectML 1.15.4** (the version ONNX Runtime 1.22 requires), not the older one Windows includes.
- **High quality**: three passes with the song shifted (0, 1/6 and 1/3 of a second) and averaging the results, Demucs'
  "shift trick" (their 2019 paper measured almost +0.3 dB SDR with 10 passes on the original Demucs; it has not been
  measured here with HT-Demucs). It takes about three times longer.
- The song never leaves your computer. Respect the copyright of what you separate.

## Downloads

- **From a web page**: paste the page's address and choose MP3 audio, WAV audio or MP4 video. What is downloaded goes to `Documents\AudioMasterTool\Descargas` and can be opened
  directly in Practice or in the Stem separator.
- It uses **yt-dlp** (public domain), which does not come with the program: the *Install yt-dlp* button downloads it from its
  releases on GitHub checking its SHA-256 fingerprint (`SHA2-256SUMS`) and saves it in `%APPDATA%\AudioMasterTool\Herramientas`.
  Sites change often; if one stops working, press *Update yt-dlp*. It needs the converter's FFmpeg.
- **From a video on your computer**: choose or drag the video and its audio is extracted to MP3 (320 kbps) or WAV (24 bits),
  without touching the original. (The converter does it too, in batches and to more formats.)
- **Legal notice**: only download your own content, content with a free license or with its author's permission. The terms of
  many sites forbid downloading without an authorised download button; how you use it is your responsibility.

## Scores

- **Parts**: each one with its notation (staff, tablature or percussion), clef, tuning (standard guitar, Drop D,
  DADGAD, 7 strings, 4- and 5-string bass, ukulele...), transposition (instruments in B♭, E♭, F) and instrument: the built-in
  sound or any SFZ, SoundFont (with its General MIDI program) or VST3 from the library. Volume, M (mute) and S (solo).
- **Writing** (*Write* button or N key): click on the staff to place the note with the chosen note value.
  Keyboard: A–G notes (Shift+letter = add to the chord), 1–7 note values (1 sixty-fourth … 5 quarter … 7 whole), `.` dot,
  Ctrl+3 triplet, 0 rest, ↑↓ semitone, Ctrl+↑↓ octave, J enharmonic, `+` tie, V voice 1/2, Del delete,
  ←→ move, Ctrl+Z / Ctrl+Y undo and redo, Space play. Long notes that do not fit are tied automatically to the
  next bar.
- **Tablature**: the digits are frets (two digits in a row, e.g. 1 and 2 = fret 12), Shift+↑↓ chooses the string,
  Alt+↑↓ moves the note to another string, X rest; note values with Alt+1–7 or the buttons.
- **Drums**: B bass drum, S snare, A rim, H hi-hat, O open hi-hat, P pedal hi-hat, C crash, R ride, G bell,
  X splash, T / M / L toms, F floor tom, W cowbell (Shift = at the same time). Clicking on the staff works too.
- **MIDI keyboard**: *MIDI step entry* writes each note or chord you play. *Record* (●) records into the part at the cursor from
  its bar, with click and a one-bar count-in; when you stop it is quantized (sixteenths or triplets, whichever fits best).
- **Chord symbols**, **time signature**, **key signature** and **tempo** from the cursor's bar (buttons or right-click).
- **Files**: saves as MusicXML (`Documents\AudioMasterTool\Partituras`), which MuseScore opens; opens MusicXML, `.mxl`
  and MIDI. Each part's instrument, volume and pan are saved in the file itself.
- **Export**: vector PDF (A4), MusicXML, MIDI, WAV audio with the chosen instruments and *To the studio* (new track).
- **Import from the drum machine**: adds the beat (pattern or song) as a written drum part.
- Bravura music font (SIL OFL), included in the program.

### Transcribing a recording (AI)

- *Import → Transcribe a recording with AI*: choose an audio or video file. Also from the stem separator, with
  *To score...* on one stem or *Checked ones to score* for several at once (see below).
- It is analysed on your computer with Spotify's **Basic Pitch** (230 KB model included in the program, Apache-2.0) and
  ONNX Runtime: a few seconds per song. It detects the **tempo** and where the **first beat** falls, and the likely
  **key** from the notes.
- In the panel you choose the instrument (two-handed piano, guitar, bass, voice or melody, other), the sensitivity, the
  attacks and the shortest note (recomputed instantly), the tempo (with /2 and x2 if it comes out double or half),
  the first beat, the time signature and the key signature. Then: **new score**, **add the parts to the current one** (with its
  tempo) or **save an unquantized MIDI** (real timings and pitch bends, for another program).
- It works best with a single instrument: if the song has several, separate it first. With very bright sounds
  it may add a harmonic (a note an octave or a fifth above, quieter): lower the sensitivity.

### Transcribing the separated stems (and the drums)

- In the *Stem separator*, **Checked ones to score** takes all the checked stems at once: a panel with one row per
  stem (whether it goes in, its instrument and its sensitivity) and a shared tempo, first beat, time signature and key signature, so
  the parts line up bar by bar. Each stem goes into a part of the same score (up to 16), or into a type 1
  MIDI with one track for each (drums on channel 10).
- The tempo comes from the mix of all the stems; the key, from the notes of all of them except the drums.
- **Drums** (`src/transcription/DrumTranscription`, pure C++, with tests): semi-adaptive non-negative matrix factorization
  (NMF with KL divergence, Dittmar and Gärtner 2014) over 48 logarithmic bands from 30 Hz to 16 kHz every 5 ms, with
  bass drum, snare, hi-hat and cymbal templates taken from the program's synthesized drums and two free components
  for everything else. Hits are found in the rise of each activation (adaptive threshold with a moving median),
  with low-end checks for the bass drum and body checks for the snare, and without echoes of one hit in another instrument; the open
  hi-hat and the crash are told apart by how long the sound lasts. Out come bass drum, snare, closed and open hi-hat and crash.
- Tested with synthetic beats from the program's three kits: F1 of 0.95 or more for bass drum, snare and hi-hat. With the
  detuned kit and bass bleed, 0.9 or more for snare and hi-hat and about 0.79 for the 808 bass drum. Known limitations:
  it does not recognise toms or ride; when the snare and hi-hat sound together it may write a hi-hat that was not there.
  **It has not been measured with real separated recordings**: it is a starting point to check by ear.

## Drum machine

- **Grid**: click a step = normal hit; more clicks = accent → soft → nothing. Right-click (or Ctrl) clears; dragging
  paints or clears several. ▶ on each lane plays it; M mutes, S solos; the bar sets the volume;
  click the name to change the sound, MIDI note, pan or name.
- **Patterns A–P**: each with its time signature (for example 7/8 or 5/4), steps per beat (eighths, sixteenths, triplets,
  sextuplets, thirty-seconds), number of bars and swing (50 % straight, 66 % ≈ shuffle). If it is playing, the pattern change
  happens when the current pattern ends. *Beats* loads a factory beat and sets its tempo (it can be changed afterwards):
  rock, hard rock, punk, metal, pop, ballad, Motown, soul, funk, shuffle, 12/8 blues, swing, hip hop, trap, reggaeton,
  house, techno, disco, breakbeat, drum and bass, dubstep, reggae, son clave, bossa nova, samba, cumbia, flamenco
  rumba, country, march, polka, waltz, 6/8, 5/4, 7/8, 9/8, stick count-in, fills and an ending with a crash. If the
  beat uses a sound that is not in your lanes, it is added automatically.
- **Song**: in *Song* mode the sequence of blocks plays (pattern × repeats); click a block to change it.
- **Sound**: built-in synthesized kit (no samples, no licenses) or any instrument from the library. The
  instruments receive the notes on channel 10 with General MIDI numbering (36 bass drum, 38 snare, 42 hi-hat...),
  that of General MIDI SoundFonts such as GeneralUser GS. If an SFZ kit or a plugin uses other notes, change them in the
  menu of each lane (*MIDI note*).
- **With the studio**: each has its own player and tempo. To record it, create a *Drum machine* track in the studio,
  arm it and record: only then does it play along, at the studio's tempo and from bar 1 (silent during the count-in), and the take ends up aligned with no latency. You can also use *To the studio*, which renders the beat and adds it as a new track
  (if the project is empty, the studio takes its tempo).
- **Files**: *File* saves and opens beats (`.amtritmo` in `Documents\AudioMasterTool\Ritmos`); the session is
  saved automatically when closing. *Export* produces 24-bit WAV or MIDI (type 0, channel 10, with tempo and time signature changes).

| Key (Drum machine) | Action |
|---|---|
| Space | Play / stop |

## Downloadable library

In *Library* there are pianos, electric pianos, guitars, basses, drums, strings, winds, a complete General MIDI
SoundFont (GeneralUser GS) and the Dexed, Dragonfly Reverb and Surge XT plugins. They are installed in
`Documents\AudioMasterTool\Biblioteca` (instruments) and `Documents\AudioMasterTool\Plugins` (plugins) and are added automatically
to the *Instruments* library and to the pedalboard.

- Each download is verified before installing: the SHA-256 fingerprint (files and plugins) or the exact commit of the repository
  (GitHub libraries). If it does not match, nothing is installed. Extraction is done in a temporary folder and can never
  write outside the installation folder.
- A `LICENCIA.txt` with the author, the license and the attribution text is saved next to each item.
- Labels: **Free use** (CC0, public domain, Unlicense, plugin GPL, GeneralUser GS: you can release and sell
  what you make), **Free with credit** (CC BY: credit the author, *Attribution* button), **With conditions** (CC BY-SA,
  Rickenbacker 4001: read their conditions) and **Unknown license** (what you add yourself). In *Instruments* each entry
  shows its label. It is a guide: the text of each license is what counts.

### Search the Internet

The *Search the Internet* tab searches GitHub for repositories with SFZ or SoundFont libraries (for example *piano*,
*guitar*, *drums*, *strings*). The *Reviewed catalogue* tab filters the catalogue by name, author or type.

- Exactly the commit that is there at that moment is downloaded and checked before installing, as in the catalogue.
- What is not usable is rejected: repositories without `.sfz` or `.sf2` files, or with the samples in **Git LFS** (GitHub does not
  include them in the download; in that case you are told to download it from its page).
- **The license is the one the repository declares on GitHub and nobody has reviewed it by hand.** Without a declared license it is
  marked *Unknown license*: use it only privately until you check it on its page (*Page* button).
- The search uses GitHub's public API without an account, which allows about 10 searches per minute.

## Converter

- Drag files or folders onto the list (or use *Add files…* / *Add folder…*).
- Choose the format and quality, and press **Convert**. Double-click a finished file to show it in its folder.
- While converting it writes to `name.ext.amtpart` and only renames it when it finishes successfully: an error or
  a cancellation never leaves half-written files or damages one that already existed. The original file is never overwritten.
- `.raw` / `.pcm` files have no header: their format, sample rate and channels are set in *RAW input*.
- MP3 (up to 48 kHz), AAC (up to 96 kHz) and Opus (8–48 kHz) only accept some sample rates; if you choose another, the nearest is used.

FFmpeg goes in the `ffmpeg` folder next to the `.exe` (it is downloaded and copied automatically when building). If it is missing,
the converter says so and lets you point to another folder with `ffmpeg.exe` and `ffprobe.exe`.

## Using it with AI: AudioMasterToolCLI and MCP server

`AudioMasterToolCLI` (built with the application and copied to its folder) exposes **49 tools** without an interface, with
JSON arguments and results, from the command line or as an **MCP server** for an AI assistant.

### Connecting it to an assistant (Claude Desktop, Claude Code...)

In Claude Desktop, *Settings → Developer → Edit config* (`claude_desktop_config.json`):

```json
{ "mcpServers": { "audiomastertool": {
    "command": "C:\\Program Files\\AudioMasterTool\\AudioMasterToolCLI.exe",
    "args": ["--mcp", "--allow", "C:\\Users\\me\\Music\\IA"] } } }
```

On Windows `conectar-con-claude.ps1` does it for you (in `packaging/` and in the package, next to the program): with Claude
closed, `powershell -ExecutionPolicy Bypass -File conectar-con-claude.ps1` adds the entry without touching the rest of the
configuration (it keeps a copy), uses `Music\IA` as the allowed folder (`-Carpeta` for another one) and checks that the
program is a version with the composing tools. By hand:

Change the paths to yours: `command` is where `AudioMasterToolCLI.exe` is (next to `AudioMasterTool.exe`) and
`--allow` the folder where the AI can read and write (it can be repeated). Restart the assistant and ask it, for example:
*"Make me a pop ballad in C major at 92 BPM with piano, bass, strings and drums, with an intro, verse and chorus, and
export the mastered mix"*.

### Tools

| Group | Tools |
|---|---|
| Audio | `audio_info`, `analyze_audio` (tempo, time signature, key, chords, loudness), `measure_loudness`, `list_mastering_presets`, `master_audio`, `convert_audio`, `read_tags`, `write_tags` |
| Catalogues | `list_instruments` (built-in, SoundFont/SFZ from the library and the General MIDI list), `list_effects` (32 pedals with their controls and 56 presets), `list_styles` (chord and bass styles, 42 drum beats, drum names) |
| Project | `create_project`, `get_project`, `set_project` (tempo, time signature, overall volume, title, key, notes and lyrics) |
| Export | `render_mix` (the mix) and `render_stems` (separate tracks or groups, aligned from second 0), in the background: they return an identifier; `render_status` (progress and result) and `render_cancel` |
| Automate | `write_automation`, `read_automation`, `clear_automation` (volume, pan, sends, pedals and master, by bars and beats) |
| Tracks | `add_track` (midi, drums or audio, with instrument), `set_track` (name, volume, pan, mute, solo, instrument, effects), `remove_track`, `set_master` |
| Writing | `write_chords` (progression → notes in 8 styles: block, pad, eighths, offbeat, arpeggios, strum, ballad), `write_bass` (7 styles: sustained, quarters, eighths, root-fifth, octaves, walking, syncopated), `write_drums` (factory beat or a pattern of its own `x...x...`, fill and cymbal), `write_notes` (melodies note by note), `humanize_notes` (vary the timing and velocity of what is already written), `edit_notes` (delete, move, transpose or change velocity by filter), `write_controls` (expression, modulation, pedal), `read_notes` |
| Structure | `copy_bars` (repeating verses and choruses), `clear_bars`, `set_sections` (names and energy), `import_audio` (for example a recorded vocal), `edit_clip` (trim, fade, stretch, transpose, reverse, split) |
| Review | `measure_mix` (each track by section and what covers the lead), `compare_audio` (with a reference, at equal loudness), `check_song` (clashes, monotony, gaps, registers) |
| Working safely | `batch` (several commands, all or none), `undo`, `duplicate_project`, and `simulate: true` in those that change the project |
| Library | `scan_library` (looks for new instruments) |

How it works:

- Times are in **bars and beats**: `bar` (from 1) says where what is written starts and the notes have
  `start` and `length` in beats from there. Notes are written `"C4"` (middle C), `"F#3"`, `"Sib2"` or with their MIDI number.
- Progressions are written as in a songbook: `"Am F C G"` (one chord per bar), `"Am | F G | C"` (bar lines),
  `"Am:2 F:2"` (beats); English or Spanish chord names (`Lam`, `Sol7`, `Do/Mi`). The chords are voice-led (each in
  the inversion closest to the previous one) and, if the song has a key, the answer gives their degrees (`Am (vi)`).
- Writing in a range **replaces** whatever was there (or keeps it with `mode: "merge"`); `humanize` adds
  small variations of velocity and timing so it does not sound mechanical, and `timing_ms`, `velocity_variation` and `step_offsets_ms` give them
  in units. No note leaves its bar and the same `seed` always gives the same result.
- `copy_bars` and `clear_bars` leave the automation alone unless called with `automation: true` (and they warn if there is any). If `set_track`
  changes the effect chain, the curves of the pedals that remain are kept and the others are removed, with a warning (`removed_automation`).
- Changing the tempo with `set_project` moves and stretches the notes so they stay in their bars. If there is audio, `audio` is asked for: `stretch`
  (stretched without changing the pitch) or `keep` (it stays at the same seconds).
- Notes accept `bend` (points in semitones), `vibrato` and `articulation` (the key that selects it in an SFZ, by name). The synthesizer
  (`{"source":"synth"}`) has 45 controls, set with `params` and automated as `synth.cutoff`.
- `render_mix` and `render_stems` accept `from_bar` and `bars`: they compute only that part, with echoes and compressors already running. Wherever a
  bar is asked for, a section name also works (`"Chorus 2"`).
- Library instruments are measured once and level-matched (`gain_db` changes it), and new tracks start at -10 dB.
- The project is a normal Studio project: it opens in the program (*Studio → Open*) to listen to it and carry on
  by hand. **If it is open while the AI works, the Studio loads each change by itself** (if you have unsaved
  changes, it asks first). The song's details (title, artist, key, notes and lyrics) are kept in
  `cancion.json`, inside the project folder.
- To check its work, the AI can export with `render_mix`, wait for it with `render_status` and run `analyze_audio` on it (tempo, key and
  chords of what actually sounds) and `measure_loudness`; then, `master_audio`.
- Tool names, their arguments and the names of instruments, styles and presets are the same in both languages
  (they are identifiers). Descriptions and messages follow the program language; `--lang es|en` chooses it.

Sounds: with nothing installed there is a simple synth and synthesized drums. For realistic piano, bass, strings, winds and
drums, download **GeneralUser GS** in *Library* (inside the program): the AI uses it with
`{"source":"library","name":"GeneralUser GS","gm_program":N}` (the 128 General MIDI programs). The server only reads
the SoundFonts and SFZs in the program's library (`library.xml`) or, by path (`path`), in the allowed folders; VST3 plugins are used from the program.
**Singing**: `sing_lyrics` sings lyrics to the melody of a MIDI track and `list_voices` tells whether the voice is installed. It uses CHiAKi, which
the user installs once from the Studio (*Sing with lyrics...*), with the installer or with `AudioMasterToolCLI install-voice --accept-terms`.
When publishing, give the credit: *Vocal: CHiAKi (DiffSinger)*.

**AI music**: `generate_music` makes a model (ACE-Step 1.5, MIT) play some tracks again with a more real sound, or create instrumental music from a description.
`list_music_models` tells whether it is installed and which graphics card there is. It runs on the computer with Vulkan (AMD, NVIDIA or Intel), on Windows only. The user installs
the model from the Studio (*Track → AI music...*, which also starts from scratch or from an audio file) or with `AudioMasterToolCLI install-music [ace-step-turbo|ace-step-xl-turbo]` (6.2 or 10.7 GB).

### Command line

- `AudioMasterToolCLI analyze <file>` (also `info`, `loudness`, `tags`, `presets`), `call <tool> '<json>'`
  and `--list-tools` (definitions with JSON Schema). `--library <file>` uses another `library.xml`.
  `--lang es|en` sets the language of descriptions and messages (by default, the one chosen in the program, or the
  Windows one if it has never been opened).
- `AudioMasterToolCLI --mcp [--allow <folder>]...`: MCP server over stdio (`src/ai/McpServer`), JSON-RPC 2.0 with one
  line per message. It serves older clients (`initialize` handshake, versions 2025-11-25, 2025-06-18, 2025-03-26 and
  2024-11-05) and those of the 2026-07-28 revision (no handshake, version in each request's `_meta`, `server/discover`,
  `resultType`, error -32022 with the supported versions). Tools run on their own thread, one at a
  time (queue of 8): it supports `notifications/cancelled` and sends `notifications/progress` if the request carries
  `progressToken`. The server instructions explain the composing workflow to the AI.
- Safety: full paths; with `--allow` it only reads and writes inside those folders (links and `..` are resolved);
  without `--allow` nothing is written. The original is never overwritten or touched (if the destination exists a free
  name is used and returned). `write_tags` is the only one that modifies an audio file, and it does so on a copy that
  is checked. Projects are only created in new folders and only accept takes from inside their folder. Unknown
  arguments and out-of-range values are rejected.
- Tests: `python tests/cli/mcp_smoke.py <AudioMasterToolCLI>` (handshake, versions, errors, progress, cancellation,
  allowed folders, no overwriting, tags and conversion) and `python tests/cli/compose_e2e.py <AudioMasterToolCLI>`
  (composes a whole song, mixes it, exports it and checks with the analysis that the tempo and key are the
  ones written). GitHub Actions runs them on Windows on every build.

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

## Automatic builds (GitHub Actions)

The `.github/workflows/build-windows.yml` file tells GitHub what to do. Each `push` to `main` and each *pull request*
starts a Windows machine on GitHub's servers that downloads the code, builds it, runs all the tests
(`amt_tests`, `amt_dj_tests`, `amt_i18n_tests` and the MCP server ones) and leaves the installer and the complete package (`Setup.exe`, `.zip` and `SHA256SUMS.txt`) in the repository's **Actions** tab
(*Artifacts* section of the run, 30 days). It also tests the MCP server:
`tests/cli/compose_e2e.py` composes a song with its tools, as an AI would, exports it and checks its
tempo and key with the analysis. If something does not build or a test fails, the run shows up in
red and GitHub sends an email. Pushing a `vX.Y.Z` tag also publishes the *Release* that the
automatic updates use.

## Manual

`docs/Manual-AudioMasterTool-EN.html` (interactive, with search; a single file that opens in any browser) and
`docs/Brochure-AudioMasterTool.pdf` (a brochure with everything the program does), and their Spanish versions
`docs/Manual-AudioMasterTool.html` and `docs/Folleto-AudioMasterTool.pdf`. The manual for sound engineers is
`docs/Technical-Manual-AudioMasterTool.pdf` (`docs/Manual-Tecnico-AudioMasterTool.pdf` in Spanish). All six are generated with
`python docs/fuente/generar_manuales.py` (`--idioma en` or `--idioma es` for just one) from:

- the program's help (`resources/help/help-en.md` and `ayuda.md`) and course (`resources/learn/learn-en.md` and
  `aprender.md`), the same texts the "Help" and "Learn" pages show;
- the pedal and preset catalogue (`docs/fuente/pedales-en.json` and `pedales.json`, written by the program itself with
  `AudioMasterTool --lang en --export-pedals docs/fuente/pedales-en.json` and `--lang es ... pedales.json`: real names,
  ranges and values);
- the recipes in `docs/fuente/posibilidades-en.md` (and `posibilidades.md`), the `plantilla-*-en.html` templates (and the
  Spanish ones), the tool list in `src/app/ToolCatalog.cpp` (translated with `resources/i18n/en.json`), the screenshots in
  `docs/fuente/capturas-en` and `capturas` (`--lang en|es --snapshot folder`) and the icons (`--export-icons folder`).

- `docs/fuente/manual-tecnico-en.md` (and `manual-tecnico.md`) for the technical manual, which also takes passages from the help and `KNOWN-ISSUES.md`.

The PDFs need Google Chrome or Microsoft Edge installed; with `pip install pypdf`, the technical manual's contents show page numbers.

## Structure

```
src/dsp/        Pure C++ algorithms (no JUCE), covered by tests
src/convert/    Converter logic without JUCE (FFmpeg arguments, progress, names), with tests
src/midi/       Lock-free MIDI queue to the audio thread, with tests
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
src/transcription/ Transcription with Basic Pitch and drum transcription: windows, decoding to notes, key, score and MIDI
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

## Saved data

Settings are saved in `%APPDATA%\AudioMasterTool\AudioMasterTool.settings` (the language in `app.language`: `es` or `en`).
The open score is saved when closing in `sesion-partitura.musicxml`, next to the settings.
Projects, scores, the downloaded library, plugins, pedalboard presets (`Presets`) and exports go in
`Documents\AudioMasterTool`. The folder names inside it (`Proyectos`, `Exportaciones`, `Separaciones`...) are the same in both languages.
Downloaded updates go in `%APPDATA%\AudioMasterTool\Actualizaciones` (it can be deleted).
The separator model goes in `%APPDATA%\AudioMasterTool\Modelos` and yt-dlp in `%APPDATA%\AudioMasterTool\Herramientas`
(they can be deleted; they are downloaded again from the program). Separations and downloads, in `Documents\AudioMasterTool`.
To go back to the initial configuration, just delete the settings file.

## License

AudioMasterTool is free software under the **GNU Affero General Public License v3** ([`LICENSE`](LICENSE)).
Copyright © 2026 Carlos (ccorderodev). You can use, study, modify and redistribute it; if you distribute a
version (modified or not), you must offer its source code under the same license. JUCE is used under its AGPLv3 option.
The music you make with the program is yours: the license covers the code, not your recordings.

Third-party authors, libraries, models, fonts and instruments, with their licenses: [`CREDITS.md`](CREDITS.md)
(in Spanish: [`CREDITOS.md`](CREDITOS.md)).

Next to the executable go `LICENCIAS-TERCEROS.txt` with the licenses of sfizz (BSD-2), TinySoundFont (MIT) and the rest
of the included libraries, `ONNXRUNTIME-TERCEROS.txt` with ONNX Runtime's third-party notices (MIT) and `DIRECTML-LICENCIA.txt` with the
DirectML license (Microsoft; it may be redistributed inside machine-learning applications for Windows).
The Basic Pitch model (Apache-2.0) is inside the program and its license and NOTICE are in `LICENCIAS-TERCEROS.txt`.
The HT-Demucs model (MIT) and yt-dlp (Unlicense) are downloaded separately from the program.

The included fonts use the SIL Open Font License 1.1 (texts in `resources/fonts/OFL-*.txt`).

FFmpeg is included as a separate program under LGPLv3 (a build without GPL components). The
`ffmpeg` folder contains its license and `FFMPEG-LEEME.txt` with the exact version and where to download its source code.
