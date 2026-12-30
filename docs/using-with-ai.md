# Using AudioMasterTool with an AI

**English** · [Español](uso-con-ia.md) · [Back to the start](../README.md)

`AudioMasterToolCLI` (built with the application and copied to its folder) exposes **49 tools** without an interface, with
JSON arguments and results, from the command line or as an **MCP server** for an AI assistant.

## Connecting it to an assistant (Claude Desktop, Claude Code...)

**The easy way (Claude Desktop on Windows)**: tick *Connect to Claude Desktop* when installing AudioMasterTool.
If it is already installed, close Claude and run the script that comes in the program's folder:

```powershell
powershell -ExecutionPolicy Bypass -File conectar-con-claude.ps1
```

It adds the entry without touching the rest of the settings (it keeps a copy) and uses `Music\IA` as the allowed folder;
`-Carpeta` chooses another one.

**By hand**, in *Settings → Developer → Edit config* (`claude_desktop_config.json`):

```json
{ "mcpServers": { "audiomastertool": {
    "command": "C:\\Users\\me\\AppData\\Local\\Programs\\AudioMasterTool\\AudioMasterToolCLI.exe",
    "args": ["--mcp", "--allow", "C:\\Users\\me\\Music\\AI"] } } }
```

Change the paths to yours: `command` is where `AudioMasterToolCLI.exe` is (next to `AudioMasterTool.exe`) and
`--allow`, the folder where the AI may read and write (it can be repeated).

Restart the assistant and ask it, for example:

> Make me a pop ballad in C major at 92 BPM with piano, bass, strings and drums, with an intro, a verse and a chorus, and
> export the mastered mix.

## Tools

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

## Command line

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
