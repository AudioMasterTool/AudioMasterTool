# Known limitations and issues

**English** · [Español](LIMITACIONES.md)

What AudioMasterTool does not do yet, what it does with limits, and the bugs we know about. It is updated with every
release. If you find something that is not listed here, open an issue on GitHub with the steps to reproduce it.

Last reviewed: 31-12-2026 (v0.52.0).

## Not yet tested on real hardware

The program is developed and tested automatically on Linux (more than 200 tests) and built on Windows with GitHub
Actions, but these parts **have not yet been tested with real hardware or real content**:

- Real ASIO audio interfaces, and the DJ decks with headphones on outputs 3-4, booth on 5-6 and a microphone.
- Physical MIDI controllers (DJ and keyboards), including mappings imported from Mixxx and button lights.
- Third-party VST3 plugins (instruments and effects), including tempo, sidechain and separate outputs: tested with test plugins of our own.
- MIDI output and clock with real synthesizers or drum machines (tested with simulated outputs), and Ableton Link with Ableton Live or other
  programs (tested between two copies of the same code on one computer).
- The stem separator with the real models (the three you can choose) and graphics-card acceleration (DirectML). The
  fine-tuned model opens four models at once and uses more memory; how much has not been measured.
- The studio's automatic latency measurement with real interfaces (tested with simulated signals).
- The complete automatic update with a published release.

## Automatic recognition

Everything has been measured with synthetic audio (generated songs with known chords, tempo and notes), not with a
set of annotated real recordings. With real music the figures will be lower.

- **Tempo of slow ballads.** Songs around 60-85 BPM with eighth notes often come out at double tempo (for example 144
  instead of 72). It is a genuine ambiguity; fix it with the ÷2 / ×2 buttons in Analyze, the DJ decks or the
  transcription panel.
- **Major or its relative minor.** A progression like Am–F–C–G may come out as C major even if the song "feels" like A
  minor (or the other way round). Modal songs (Mixolydian, Dorian) are reported as the nearest major or minor key.
- **Heavily distorted guitars.** Distortion adds thirds that nobody plays: with distorted power chords, chord accuracy
  is around 75 % and sevenths or major chords may appear where there are minor ones.
- **Chord types.** Major, minor, 7, maj7, m7, diminished and sus4 are recognized, with 3rd, 5th and 7th inversions.
  Ninths, sus2, augmented, half-diminished and chords with tensions are not; they come out as the closest one.
- **Slow arpeggios with sevenths.** If the tempo comes out doubled and the accompaniment is an arpeggio, each beat does
  not contain the whole chord and the seventh is often lost (the root and the mode are still right).
- **Time signature.** Only 4/4 and 3/4 are told apart. 6/8, 5/4, 7/8 and meter changes are not detected.
- **Variable tempo in Analyze and the DJ decks.** The grid follows a tempo that varies a little (±5 %), but not sudden
  changes or strong rubato.

## Transcription to score

- **Basic Pitch works best with a single instrument.** With the full mix it blends instruments and adds notes;
  separate the stems first.
- **Drums.** Only kick, snare, hi-hat (closed and open) and crash cymbals. It does not tell toms or ride apart; when
  snare and hi-hat play together it may invent hi-hat hits. With badly detuned 808s it is less accurate (≈79 %).
- **Tempo.** Notes follow the real beats only if you use the detected tempo (or its double or half). With any other
  tempo typed in by hand, a constant tempo is used.
- **Time signature.** A single one is looked for in the whole song (2 to 7 beats): if it changes halfway or there is an
  odd shorter bar, the bar lines are shifted from there on. 6/8, 9/8 and 12/8 come out as 2, 3 or 4 beats; choose them by
  hand. With very free tempo (rubato) it makes more mistakes.
- **Two voices per staff.** When more than two lines sound at once, such as an arpeggio with the pedal down, the longest
  notes are written shorter than they sound. The score has no pedal.
- **Piano hands.** They are divided by what each hand can reach: crossed hands come out swapped.
- **Vocals.** The melody is kept as a single line; glissandos and fast ornaments are quantized and may be lost.
- **Note cleanup.** It removes weak notes an octave (or an octave and a fifth) above another one and joins the same note
  split into pieces. If those very soft octaves are really played, or the same note is repeated very fast without an
  accent, turn it off in the transcription panel.

## Stem separator

- The **6-stem** model separates guitar and piano, but its authors warn that piano does not work well yet (a lot of
  the other instruments bleed in). That model's "others" stem is whatever is not guitar or piano.
- The **fine-tuned** model takes about four times longer than the normal one.

## Vocal tuning

- It works with a single voice or an instrument playing one note at a time, not with chords or two voices at once.
- With a lot of background noise, a lot of recorded reverb or a whispered voice it may not find the note (that stretch
  is left untouched).
- Autotune has a latency of about 38 ms (medium voice at 48 kHz), compensated on playback but not when monitoring live.

## Studio

- In **automation**, each segment is a straight line, a single-bend curve or a step (no Bézier handles). The controls
  update every 256 samples (about 5 ms). No automation is written while takes are being recorded.
- When you **freeze** a track, its takes and its instrument stay in memory: it saves processor time, not RAM. Buses cannot be frozen.
- With the master pedals, the **separate tracks** do not add up exactly to the mix: a limiter or a compressor reacts differently to each
  part. Without the master, they do.
- A project with buses, automation, frozen tracks or tempo changes does not open in versions earlier than 0.30.0. Versions 0.30 to
  0.32 open curved and stepped segments as straight lines, and do not know the Saturation and Clipper pedals. One that uses the synthesizer with controls, note
  bends, controllers or a chosen SoundFont drum kit needs 0.35.0. One with SFZ or SoundFont instruments from the library, saved with 0.36.0,
  needs 0.36.0.
- **Songs from another computer**: only the instruments in the catalog are offered for download. Those found with *Search the Internet* and your
  own are named, but you have to get them separately. An instrument outside the library, the project and your personal folder (another drive)
  is saved with its full path. Missing VST3 effects are reported, but not offered.
- Long takes are **read from disk**, but some commands need the whole take in memory while they work (about 23 MB per stereo minute): reverse, stretch or transpose, manual tuning and mastering. With takes of one or two hours that needs a lot of RAM.
- Takes stretched when **changing the tempo** stay whole in memory until the project is opened again.
- Importing or opening a very long take for the first time takes a while: it has to be read through to draw it (and converted, if it is at another sample rate). After that it is immediate.
- Reading from disk has been tested on Linux with an SSD. A mechanical, USB or network drive may not keep up with many tracks.
- **Loop takes** stack the passes on the same track; *take lanes* show them separately. On a MIDI track, a note held across the
  loop point is cut there.
- A **folder** controls the volume, mute and solo of what is inside, but it does not sum its sound: to put one effect on all of them, put them inside
  a bus. PRE sends do not follow the volume of folders and VCAs.
- **Take pedals**: only on audio takes, without automation or sidechain from another track. The tail does not go beyond 20 seconds. Manual tuning, stretching and reversing work on the original take, without them.
- **Ripple**: tempo and meter changes do not move with the takes, except when you delete a range on all tracks.
- With several takes selected, moving, copying, deleting, splitting and volume act on all of them; trimming, stretching and fades are one at a time.
- A project that uses folders, VCAs, groups, lanes or take pedals needs 0.45.0. The rest still open in 0.44.0.
- **Elastic audio**: moving a hit a lot is noticeable in what is sustained (cymbals, chords). In a full mix, the hits of one instrument drag the others along. Takes of up to 20 minutes.
- **Spectrum** (Editor): what shares frequencies and moment with the music cannot be fully separated. **Heal** imitates the level on both sides, it does not invent the note the noise was covering.
- **Stretching and transposing** are for audio takes (MIDI notes are transposed in the piano roll). Each time, a new file is calculated from what
  is playing at that moment, so repeating it loses some quality. The length goes from a quarter to four times the original.
- **Capture what was played** keeps the notes, their velocity and the sustain pedal, not the pitch wheel or other controllers. It remembers the last 32,768 messages since the
  program was opened or since the last recording.
- **Track presets** and **templates** do not include automation.
- The **zip for sharing** cannot be larger than 4 GB and does not carry VST3 plugins.
- **Mastering a track** leaves it frozen with the result: to touch its takes or pedals you have to unfreeze it and master it again. Buses cannot be mastered. The panel remembers the last settings used, not those of each track.
- **Other programs' shortcuts** cover the commands that exist here, not all of theirs, and come from their documentation: they have not been compared against each program running. Logic Pro's are converted from Mac to Windows. Keys that do two things depending on context (for example, the space bar with the mouse over a window) always do the same one.
- **Layout like another program** means where the browser and the transport go. Colours, icons and windows are AudioMasterTool's. There is no session view like Ableton Live's and no channel rack like FL Studio's.
- **Choosing tools** hides them and does not load them, but they are still installed and take the same disk space.
- The **DJ decks** keys have no active deck: each deck has its own.
- A take from a recording that was cut short is recovered with what was recorded up to one second before the crash.
- **Tempo changes** happen at the start of a bar and at once (no ramps). Audio stretches to follow them, always from the original take. When a tempo change falls inside a take, the whole take is stretched by the same ratio and may not line up with each bar inside: split it at the change first. Beyond about 20 % you can hear it, mostly on drums and vocals. The beat that is counted is the quarter note.
- The **sidechain**: if pedals that delay the sound come after it (auto-tune, about 38 ms), it acts late by that same amount: put it last. In a VST3 plugin
  only its first sidechain input is used, and there is no reduction meter: look at the plugin's own.
- **Separate instrument outputs**: up to 64 extra outputs and 128 channels. While they go to other buses, the track can't be frozen, and DAWproject and AAF don't carry the split.
- **External gear**: a track that plays on external gear doesn't go into the exported file unless you record its sound. Automation of the instrument's controls and
  program changes aren't sent, only the notes and controllers of the takes. The gear's own delay isn't measured: adjust it by hand in Devices.
- **MIDI keyboards**: each note falls on its exact moment in exchange for always sounding one audio block later (about 10 ms with 480 samples). Capture keeps what you play on every keyboard, not just the track's.
- **MIDI clock**: it is only sent, never received, and there is no MTC. A loop that doesn't last a whole number of beats stops and restarts the gear at every pass. The DJ decks and the drum machine page don't send it.
- **Ableton Link**: only in the Studio. The song follows the session's tempo by itself when it is stopped, has a single tempo and no audio takes; otherwise it is up to you. If you jump to
  another place while playing with others, it doesn't line up again until you stop and press play. When recording, it waits for the bar before the count-in.
- A project with separate outputs, or with a chosen keyboard or external gear, needs 0.52.0.
- Undo does not cover what is changed in a VST3 plugin's own window.
- **Plugins in a separate process**: tested with a test plugin of our own (closing, hanging, being slow) on Linux and in the automatic Windows build, not with commercial plugins or by hand. If one closes while exporting, that part comes out without it: export again. What was changed in the last two seconds may be lost. There is one process per plugin: with many, memory use goes up.
- **DAWproject**: what is written complies with the official schema, but it has not been opened in Bitwig, Studio One or Cubase. Our own pedals (except parametric EQ, compressor, gate and limiter), SFZ, SoundFont and synthesizer instruments, single-take pedals and take lanes are not included. When importing, VST2, CLAP and AU plugins, the other program's effects, VCAs, scenes and tempo ramps (they go bar by bar) are not brought in.
- **AAF**: checked against 65 files from Pro Tools, Resolve, Premiere and Media Composer and with two independent readers, but not opened in those programs. Audio only; crossfades are imported as a cut and MXF is not read. Tempo and markers are not exported.
- The automatic fades (10 ms when recording over, 5 ms when starting, stopping or jumping) have a fixed length.
- Automatic latency measurement needs an input that receives the signal (cable or microphone) and adjusts microphone
  and guitar tracks, not virtual-instrument tracks.
- The included **convolution reverb** spaces and **cabinets** are computed, not recordings of real rooms or speakers. Only the first two channels of a four-channel (*true stereo*) response are used. When you change room while the song plays, the previous tail is cut in 50 ms.
- The **arpeggiator** does not follow the pitch bends drawn on the notes. With the song playing, a key that arrives late (more than 20 % of the step) waits for the next step.
- **Remove clicks** sometimes mistakes very dry attacks (claves, sticks) for clicks at high sensitivity. **Rebuild** does not go beyond 20 ms.
- **Remove hum** lowers fixed harmonics: if the mains frequency drifts a lot, or the hum changes in volume, some of it stays.
- When a change of instrument is undone, the last three come back at once; older ones are loaded again from their file, and the built-in sound plays meanwhile.
- Two notes of the same pitch that overlap in the piano roll sound as one: the second one stops when the first one ends.

## AI music

- **Not yet tested with the real model**: the download, the takes and their place in the project are tested with a fake engine. Quality, times and memory on real cards are still to be checked.
- Only on **Windows** and with a graphics card with Vulkan. It does not use the processor: it would take too long.
- The big model (XL) is a tight fit in 16 GB: long passages may not fit. The takes that were already done are then kept.
- The result depends on chance. It may change notes, lose the melody or add some vocals even though instrumental music is asked for.
- The offset from the original is corrected if it is constant. If the take drifts little by little, it is only measured (`drift_ms`).
- **Fit to the song's tempo** needs a clear beat: with audio without percussion or attacks it may not find it or may get it wrong. From scratch the tempo is asked for, but the model may not follow it exactly.
- Lyrics may come out with changed words or skipped lines, above all if there are more than fit in the length.
- When redoing a part, the model hears at most 30 seconds on each side.

## Singing AI voice

- There is **only one voice** (CHiAKi 1.8.2) and it isn't bundled with the program: it is downloaded once (about 450 MB) after accepting its terms.
- It sings in **Spanish and English**. Its author warns that it may mispronounce some Spanish. Syllable layout and tuning have been checked with
  voice 1.8, the one before the version it installs (about 9 cents of average error); **nobody has listened yet** to full songs to judge the pronunciation.
- It uses **the processor only**. On a two-core machine it takes somewhat longer than the length of the vocals, and between 0.8 and 1.4 GB of memory while singing (more the longer the phrases without a pause).
- Every time it sings it comes out slightly different (the models start from noise), so an identical take can't be repeated or requested by seed. The AI can
  ask for several takes (`takes`) to choose from.
- There is no male voice: one with a clear licence is still missing. **Character** towards deep gives a boy's voice, not a man's.
- Cancelling may take a few seconds. When the MCP server closes, whatever is being sung is lost.
- English words that aren't in the dictionary have to be spelled differently or written as phonemes.
- MIDI **note velocity** doesn't change the volume of the voice.
- If two phrases sung separately touch, the second cuts the end of the first, like any take over another.

## DJ decks

- It works with your files: there is no **streaming** (Beatport, SoundCloud, TIDAL...), no link with club players, no timecode vinyl (DVS) and no video.
- **Stems** have not been tested here with the real model, only with prepared stems. Splitting takes time (several minutes without a graphics card) and a split 5-minute song uses about 200 MB more memory. Muting a stem is heard a few tenths of a second later if the tempo isn't the original.
- With **four decks** loaded, allow about 100 MB of memory per 5-minute song.
- **SYNC** lines up beats, not bars: if two songs are in time but with beat 1 in different places, move with a beat jump.
- **The grid** counts bars in fours (music in 3/4 is shown with 4-beat bars). Songs already analyzed with an earlier version keep their grid: **≡ → Tempo and grid → Analyze again** redoes it.
- **Reverse, scratch and tempo-following samples** change pitch with speed, like vinyl.
- Ratings, colours, playlists and hot cues are kept in AudioMasterTool, not in the files or in rekordbox. rekordbox's XML is imported; nothing is written to its database or to USB drives for players.
- Controller **lights** are on and off with the button's own note: no colours, and they don't work on those that use other messages. The jog uses 256 steps per turn for all.
- **Previewing** needs separate headphones (4 outputs or “Split”).
- Automatic mixing has been tested on Linux with the real clock; it still has to be heard on Windows with real music.

## Files and memory

- Practice, Analyze, Mastering and the Editor open files of **up to 20 minutes** (everything is loaded into memory).
- A Studio take can last up to 2 hours.
- Some formats (M4A, videos…) need FFmpeg, which is included in the Windows package.

## Writing songs with an AI

- Only built-in instruments and the SoundFonts/SFZ in the Library or the allowed folders; VST3 plugins only from within the program.
- **Exporting just a part** computes 8 seconds before it so that echoes and compressors arrive already running. A reverb with a longer tail may come in slightly shorter, and an SFZ
  that picks samples at random or in turns may play different ones.
- **undo** only reverts what was done in the server session, and not if the project has changed elsewhere. Audio files nobody uses any more stay in the *Audio* folder.
- **check_song** looks at the written notes, not at the audio, and can't tell whether a clash is on purpose.
- A note's **bend** is heard in the synthesizer, SFZ and SoundFonts. In a VST3 plugin it goes through the pitch wheel: it moves every sounding note at once and almost always stays within ±2 semitones.
- The export's reverb tail can leave up to 20 s of near silence at the end.

- **Background exports** run one at a time and are forgotten when the MCP server closes; the one under way is cancelled. While one runs, its
  instruments are loaded twice in memory. VST3 plugins do not play.
- **Humanizing** never takes a note out of its bar: whatever would come before the bar line stays on it. So the first note of a bar cannot be
  early.

## Languages

- Some uncommon texts (error messages from external libraries or the system) may appear in Spanish with the program in
  English, or the other way round.
- The English manual screenshots were taken without example content.
- The names of the folders the program creates (*Proyectos*, *Separaciones*…) are in Spanish in both languages.

## Other

- **Several instruments at once**: recording them to an audio track in the studio records the mix of all of them. A MIDI track still has a single instrument of its own. The pedal and the pitch wheel act on all of them, and they are not split by MIDI channel.
- **Keys of an SFZ**: only SFZ files can be changed, not SoundFont or VST3. The keys that switch articulations (key switches) do not move, and the sounds of a track already open in the studio do not change until its instrument is loaded again. If you update the library and a sample moves within the file, that change is ignored.
- **SFZ**: the engine (sfizz 1.2.3) is the last published version and its repository is archived, so the fixes live in this project
  (`cmake/CorregirSfizz.cmake`): per-note controllers in flexible envelopes, `varNN`, cc136 and release samples. Other opcodes may still
  be missing.
- The **controls of an SFZ** show what you chose: if you move that controller from a MIDI keyboard or with the notes in the song, it is heard, but the control does not move on screen. They cannot be opened in Scores.
- **Your own drum machine samples** are saved by their place on the disk: when moving a beat to another computer, take the files with it. They cannot be tuned or trimmed there (do it first in the Audio editor).
- **Text at 130 %** may cut off some long texts with a small window. The VST3 plugins' own windows do not follow the text size; the interface size depends on each plugin and has not been tested.
- **Updates**: the program looks for them in this GitHub repository. If the repository is not public, it will say there
  are no new versions.
- Windows 10/11 64-bit only. The Lite version for Android is planned, not done.
- The drum machine has no "humanize" (the AI tools do).
- **Bug reports**: the program does not send them by itself. By email it needs an email program set up in Windows (if
  there is none, the report is copied so you can paste it into webmail) and the report file attached; by GitHub, an
  account. A forced close or a power cut is detected, but without crash details (no call stack). On Windows the call
  stack usually shows addresses within modules, without function names.
