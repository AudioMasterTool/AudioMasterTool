# Preparation
## How to use this manual
This manual is for people who record, mix or master with AudioMasterTool and want to know what happens to the signal at every point. It covers every feature of the program. The operating instructions are the same as in the program's help; on top of them come the exact processing order, the fixed values you do not see on screen, the limits and the working procedures.

- **Technical note** boxes give the internal behaviour: pick-off points, time constants, delays and measurement standards. They come from the code of the version on the cover.
- **Caution** boxes point out what can spoil a session or give a different result from the one you expect.
- The pedal tables (names, ranges and initial values) are written by the program itself.
- Inside the program, **Alt** + mouse explains any control and **F1** keeps the explanation on.

!! Some parts have not been tested with real equipment yet: ASIO interfaces, MIDI controllers, third-party VST3 plugins and the automatic latency measurement. Run a full test with your own gear before a session with musicians. The complete list is in *Known limits*.

### Specification summary
| Item | Value |
|---|---|
| System | 64-bit Windows 10 or 11 |
| Audio drivers | ASIO, Windows Audio (WASAPI), DirectSound |
| Selectable channels | Up to 16 inputs and 8 outputs |
| Working rate | That of the audio device |
| Internal format | 32-bit floating point |
| Takes | 32-bit floating point WAV (default) or 24-bit |
| Tracks per project | 256, buses included |
| Sends per track | 8, before or after the volume |
| Built-in pedals | 32, plus VST3 effect plugins |
| Maximum take length | 2 hours |
| Tempo | 30 to 300 BPM; up to 200 changes per song |
| Undo in the studio | 100 steps |
| Export | 16, 24 or 32-bit WAV, FLAC and 320 kbps MP3; 44.1, 48 or 96 kHz or the project's rate |
| Loudness measurement | ITU-R BS.1770-4 and EBU R128 |

## Startup
### The first time
@ayuda Getting started > The first time
@captura tec-programa | Initial setup: shortcuts and panel positions, like the program you choose
### The start screen
@ayuda Getting started > The start screen
@captura tec-arranque | Start screen: templates, recent songs and the last song
### Choosing which tools are shown
@ayuda Getting started > Choosing which tools are shown
!> **"Band with several inputs" template.** Kick on input 1, snare on 2, overheads on 3-4 (stereo), bass on 5, guitars on 6 and 7 and vocals on 8. The drums go out through their bus, and monitoring through the program is off on every track.

## Audio settings and devices
@ayuda Settings
!> **Channels.** The page lets you enable up to 16 inputs and 8 outputs, in pairs. The studio mix always goes to outputs 1-2; the metronome can go to 3-4, 5-6 or 7-8, and the DJ decks' headphones to 3-4.
!> **Sample rate.** The project works at the device's rate. If you change it, the takes are loaded again converted (Kaiser-windowed sinc, about 100 dB of rejection). Decide it before recording.
### Delay added by the buffer
Length of one buffer, in milliseconds. When you listen to the input through the program, count at least two (input and output), plus the interface's converters and any pedals with delay.

| Buffer (samples) | 44.1 kHz | 48 kHz | 96 kHz |
|---|---|---|---|
| 64 | 1.45 | 1.33 | 0.67 |
| 128 | 2.90 | 2.67 | 1.33 |
| 256 | 5.80 | 5.33 | 2.67 |
| 512 | 11.61 | 10.67 | 5.33 |
| 1024 | 23.22 | 21.33 | 10.67 |

### Devices
@ayuda Devices

## Signal flow
Knowing this order avoids most surprises when mixing. It is the same when playing, freezing and exporting.
@diagrama flujo
### Exact order on each track
1. **Takes** (with their volume, fades and crossfades) or the MIDI track's instrument. If the track is armed and its headphones button is on, the live input is added.
2. **Recording**: taken from the input, before any pedal. It is always dry.
3. **Pedalboard**, from left to right.
4. **Sidechain pick-off**: the signal other tracks follow comes from here, after the pedals and before the volume and the mute.
5. **PRE sends**: before the volume and the pan, but after the mute.
6. **Volume and pan**, with the project's pan law.
7. **Normal sends** (after the volume and the pan).
8. **Output** to the master or to a bus.

### Exact order on the master
1. Sum of the tracks and buses that go to the master.
2. Master pedalboard.
3. **MASTER** volume.
4. Peak and loudness meters.
5. **Correlation**, **MONO** and **DIM**: only what you hear.
6. **Metronome**: added to the output after everything else. It never enters takes, meters or exports.
7. Output protection: nothing goes above 0 dBFS towards the speakers, and an invalid value is replaced by silence. The status bar warns of clipping or audio dropouts.

!> **Pedals before the volume.** A compressor or a saturation on the track does not change its behaviour when you move the track volume. Those on the bus and the master do, because they receive more or less signal.
!! The **MASTER** volume comes after the master limiter. If you raise it above 0 dB, the mix can exceed the ceiling you set in the limiter. Leave it at 0 dB and adjust the gain inside the limiter.

### Where each meter measures
| Meter | Measuring point |
|---|---|
| Armed track (input) | What will be recorded, before pedals and volume. The red mark appears from 0.995 of full scale and stays for 3 seconds |
| Track (playback) | After pedals, volume, pan and mute |
| Transport peak and LUFS | After the master pedalboard and the master volume |
| Sidechain reduction | Inside the pedal, in dB |
| Transport correlation | Master output, averaged over about 300 ms |
| Channel utility correlation | Output of that pedal, averaged over about 300 ms |

### Gain staging
- The volume of a new track starts at **-1.9 dB** and goes up to **+3.5 dB**. The master volume starts at 0 dB.
- Inside the program the signal is floating point: a bus above 0 dBFS does not clip by itself. What does clip is the interface's converter, pedals with a ceiling, and 16 and 24-bit files.
- Record with peaks between -18 and -10 dBFS. With 32-bit takes the file does not clip, but the input converter does: set the level on the preamp.
- The **Compressor** is inserted with +6 dB of output gain. If you only want to control peaks, lower it before comparing.
- To feed a chain at a good level, put **Channel utility** first and use its **Gain**.

### Pan law
| Law | Centre | Hard to one side | When |
|---|---|---|---|
| Constant power, 0 dB at the centre | 0 dB | +3 dB on that side | New projects |
| Constant power, -3 dB at the centre | -3 dB | 0 dB on that side | To match mixes made with that law |
| Balance | 0 dB | 0 dB on that side, the other fades out | Projects older than 0.28 |

!! With the 0 dB centre law, a track panned hard to one side rises 3 dB in that channel. Bear it in mind if its peak was already close to the limit. Changing the law on a finished mix alters the balance of every panned track.

### Delay compensation
- The delay each pedal or plugin reports is compensated when playing and exporting: the track is read that much earlier.
- With buses, each shorter path waits for the longest one, so the direct track and its send arrive together. Up to 65,536 samples.
- A pedal that is switched off keeps its delay, so nothing moves when you compare.
- **The live input cannot be compensated**: with pedals that delay the sound, you hear it late.

| Pedal | Delay | At 48 kHz |
|---|---|---|
| Limiter | 1.5 ms | 72 samples |
| Clipper | 64 samples | 1.3 ms |
| Saturation | 48 samples | 1.0 ms |
| Overdrive, Distortion, Fuzz and Amplifier | 15 samples | 0.3 ms |
| Auto-tune and Harmonizer, low voice | 50 ms | 2,416 samples |
| Auto-tune and Harmonizer, medium voice | 38 ms | 1,816 samples |
| Auto-tune and Harmonizer, high voice | 25 ms | 1,216 samples |
| VST3 plugins | Whatever the plugin reports | |
| All others | Report no delay | |

Since v0.42 the ×2 oversampling of Overdrive, Distortion, Fuzz and Amplifier is compensated too, so the same clean and distorted signal can be mixed in parallel with them without comb filtering from delay. Their tone filters do shift phase, like those of a real pedal; if that gets in the way, use **Saturation**, which has its own mix control.

# Recording
## The Studio window
@ayuda Studio > How it is laid out
### Browser
@ayuda Studio > Browser: drag into the song
### Tools
@ayuda Studio > Tools
### Mixer
@ayuda Studio > Mixer
## Projects and files
@ayuda Studio > Projects
### What is inside a project folder
| File or folder | Contents |
|---|---|
| project.xml | The session: tracks, takes, mix, pedals, automation and tempo |
| project.autosave.xml | Autosave of the unsaved changes. Deleted when you save |
| Copias de seguridad | The last 10 saved versions of project.xml (backups) |
| Audio | WAV takes, MIDI takes, frozen audio and derived takes (tuned, reversed or stretched) |
| .amttoma next to a WAV | Record of a take that is not in the saved project yet. Used to recover it |
| .amtpitch next to a WAV | Notes and changes from **Manual tuning**, to edit them again |

### Sharing a song
@ayuda Studio > Sharing a song
### Taking a song to another program, or bringing one in
@ayuda Studio > Taking a song to another program, or bringing one in
### How an instrument's location is stored
| In project.xml | Where it is looked for when opening |
|---|---|
| library:pack/file.sfz | In *Documents\AudioMasterTool\Biblioteca* and in the folders added in **Instruments** |
| project:folder/file.sfz | Inside the project folder |
| home:folder/file.sfz | In the personal folder of whoever opens it |
| Full path | Only in that place (another drive, outside the library) |

- VST3 plugins are not inside: they must be installed on the other computer. They are recognized even if they are in another folder.
- A project with buses, sends, automation, frozen tracks or tempo changes does not open in versions before 0.30.0. With library instruments, it needs 0.36.0.
### What the zip for sharing contains
| Included | Not included |
|---|---|
| project.xml as last saved | Backups and autosave |
| Only the audio and MIDI the song uses | Takes already deleted |
| Your SFZ and SoundFont instruments, if you tick it | Catalog instruments (offered on opening) and VST3 plugins |

### Templates and track presets
@ayuda Studio > Templates and track presets
!> **Memory.** Takes longer than 30 seconds are read from disk about 4 seconds ahead: about 4 MB per stereo track that is playing, however long it is. Short ones are loaded whole (about 23 MB per stereo minute at 48 kHz). With *Read long takes from disk* turned off (**Transport → Latency...**), all of them are loaded whole.

!> **Copies for reading.** A compressed file, or one at a different sample rate from the sound card, is converted to a separate WAV in *%LOCALAPPDATA%\AudioMasterTool\cache\tomas*, along with the waveform drawings. It is audio from your songs outside their folder: it is deleted by itself after 30 days without use, and you can delete that folder whenever you want with the program closed.

## Tracks
@ayuda Studio > Tracks
### Track menu (gear)
- **Import audio** or, on a MIDI track, **Import MIDI**.
- **Sound**, **Open the plugin window**, **Play on channel 10** and **New empty MIDI take** (MIDI tracks only).
- **MIDI input**, **MIDI output** and **Instrument outputs** (MIDI tracks only).
- **Freeze** and **Unfreeze**, **Output and sends**, **Automation**.
- **Track preset**: save this track as a preset, or put one on it.
- **Move up**, **Move down**, **Colour** and **Delete track**.
!> **Solo.** It is solo in place: it keeps the pan and the part of the buses that belongs to the track. On a bus, it lets through what reaches it. It does not affect the export of separate tracks.

## Recording latency
@ayuda Studio > Latency
### Measuring procedure
1. In **Settings**, choose the driver, the sample rate and the buffer you are going to record with.
2. Connect a line output to a line input with a cable. Turn the speakers down.
3. Open **Latency → Measure the latency automatically**. Three bursts of noise play and the program looks for their return by correlation on the active inputs, waiting up to half a second.
4. Accept the proposed adjustment and check it: record the metronome through that same cable and see whether the hits fall on the grid.
5. Measure again if you change the driver, the sample rate or the buffer.
!> The manual adjustment goes from -30 to +30 ms in fixed steps, plus the measured value. It affects audio input tracks. On instrument and MIDI tracks only the output delay is subtracted, because the player reacts to what they hear.
!! Measuring with a microphone in front of the speaker adds the time the sound takes in the air: about 3 ms per metre. With a cable you measure the equipment.

## Recording
@ayuda Studio > Recording
### Recording the audio of a video or the browser
@ayuda Studio > Recording the audio of a video or the browser
### Recording a range or loop takes
@ayuda Studio > Recording a range or loop takes
### What the musicians hear
- The mix goes to outputs 1-2. **There are no separate headphone mixes** per musician: if you need them, make them in the audio interface's mixer.
- To let the drummer hear the metronome without it coming out in the room, use **Transport → Latency... → Metronome outputs**.
- To listen without delay, switch off the track's headphones button and use the interface's direct monitoring.
- With auto-tune on the track, remove it during the take: it delays the sound by 25 to 50 ms.
!> **Take safety.** Each take has a 20-second margin if the disk stalls. If something is still lost, that stretch is silent and the rest stays in place. The file is brought up to date every second. If the interface is disconnected, the recording closes itself and keeps what was recorded.
### Checklist before recording
1. Project created with the final tempo and time signature: if you change them later the audio stretches, and the less it has to, the better it sounds.
2. ASIO driver, sample rate and buffer chosen; latency measured.
3. Each track with its input, armed and named.
4. Level set on the preamp with the loudest passage; no red mark.
5. Metronome in headphones only and a count-in of 1 or 2 bars.
6. Disk space: about 11.5 MB per minute and channel at 48 kHz and 32 bits.
7. A 10-second test: record, stop, listen and check the timing.

## Virtual instruments
@ayuda Instruments
!> **Formats.** SFZ (sfizz engine), SoundFont 2 (TinySoundFont) and VST3. CLAP and VST2 plugins are not loaded. A **virtual instrument** track records the sum of all the layers as audio; a **MIDI** track has a single instrument of its own.
### Downloadable library
@ayuda Downloadable library

## MIDI tracks and piano roll
@ayuda Studio > MIDI tracks and piano roll
### Several keyboards, external gear and separate outputs
@ayuda Studio > Several keyboards, external gear and separate outputs
!> Each MIDI message keeps the time it arrived and falls on its own sample, one audio block later. Recorded takes subtract that delay. Notes for external gear and the MIDI clock (24 per quarter note, with start, stop, continue and song position) go out when the song is heard, with an error of about one millisecond. The extra outputs leave the plugin before the track's pedals and volume, and wait for whatever those pedals delay.
### Playing together with other programs (Ableton Link)
@ayuda Studio > Playing together with other programs (Ableton Link)
!> While playing, the song goes at the sound card's pace and audio is never stretched: it is the session that is corrected, by less than 0.02 %.
### Arpeggiator, chords and scale
@captura tec-arpegio | A track's MIDI effects: chords from the scale and a sixteenth-note arpeggio
@ayuda Studio > Arpeggiator, chords and scale
!> The order is scale, chords and arpeggiator. The "Random" pattern depends on the position in the song: the export sounds the same as what you heard.
### Synthesizer with controls
@captura tec-sinte | The synthesizer controls, with the "Reese bass" sound
@ayuda Studio > Synthesizer with controls
!> Alias-free oscillators (PolyBLEP) and a 12 or 24 dB per octave state variable filter. Up to 16 voices of 7 unison oscillators. Every note starts at the same phase: the low end hits the same on every note.
### The piano roll
@captura tec-piano | Piano roll: keyboard, notes with their pitch bend and, below, the modulation curve
@ayuda Studio > The piano roll
!> A MIDI take stores notes: pitch, velocity, start and length. The sustain pedal becomes note length. The pitch wheel is stored as the pitch bend of each note, and modulation, expression and the other controllers as curves: they are shown and edited in the lane below (*Below*).
!> Files are exported in format 0, at 960 ticks per quarter note, with the project's tempo and time signature changes.

## Drum machine
@ayuda Drum machine
!> The internal kit is synthesised, with no samples. Other kits receive General MIDI notes on channel 10 (36 kick, 38 snare, 42 closed hi-hat); the note is changed in each lane's menu. A drum machine track is recorded aligned with the transport, with no latency. As the whole kit comes out of one stereo pair, to process each piece separately export the beat to MIDI and use one track per piece.

# Editing
## Takes
@ayuda Studio > Takes
### Trimming, splitting and fades
@ayuda Studio > Editing takes
!> **Non-destructive editing.** Trims, fades and volume do not touch the file. The take volume accepts -24 to +12 dB (the menu offers +6 to -12, and **Normalize** can use the full range). Fades are constant power. **Reverse** and **Manual tuning** create a new WAV and leave the original in place.
### Elastic audio
@captura tec-elastico | Elastic audio: the hits found, and each stretch coloured by how much it is stretched or squeezed
@ayuda Studio > Elastic audio: quantizing what was played
!> Hits are found by the rise in energy in four bands and refined to the point where the wave starts to grow. Between two markers the audio is stretched four times at most. With **Keep the attacks**, the first 45 ms of each hit and the 40 ms before it are the original ones.
### Choosing the best take
@ayuda Studio > Choosing the best take (comping)
### Take lanes
@ayuda Studio > Take lanes
### Several takes at once
@ayuda Studio > Several takes at once
### Ripple
@ayuda Studio > Ripple: closing and opening gaps
### Take pedals
@ayuda Studio > Take pedals
!> Signal order on an audio track: take (volume and fades) → take pedals → track pedals → volume and pan → output. The delay of the take pedals is compensated by reading the take ahead of time.
### Copy, cut and paste
@ayuda Studio > Copy, cut and paste
| Automatic fade | Length |
|---|---|
| One take covers another (recording over) | 10 ms, crossfaded |
| Comping cuts | 5 ms |
| Edges of a copied or cut range | 2 ms |
| Start, stop, jump and loop turn | 5 ms |

### Undo
@ayuda Studio > Undo

## Navigation, markers and tempo
### Loop
@ayuda Studio > Loop
### Markers
@ayuda Studio > Markers
### Tempo and time signature changes
@ayuda Studio > Tempo and time signature changes
!> Tempo from 30 to 300 BPM and bars of 2 to 12 beats. The beat is always the quarter note. Up to 500 markers per project. Tempo changes travel in exported MIDI, but not in WAV files: when you deliver separate tracks, give the tempo in writing.

## Manual tuning
@ayuda Vocals: tuning and effects > Manual tuning
!> The analysis detects the pitch every 5 ms and separates a note when the change exceeds 0.75 semitones for 30 ms. The pitch is changed by periods of the waveform itself (PSOLA), so formants and length are kept. Stretches without changes are copied as they are.

## Audio editor
@ayuda Audio editor
!> **Noise removal** is spectral subtraction with Wiener gain (2048-sample window, 75 % overlap). It needs a constant noise profile.
!> **Spectrum** works with windows of 512, 2048 or 8192 samples and 75 % overlap. Only the difference is added to the audio: what is outside the selection is identical, sample by sample.
!> **Remove the reverb** combines a linear prediction per frequency (WPE) with a subtraction of the tail according to how long the room takes to fade out.
!> **Removing DC offset** subtracts the average and applies a 5 Hz high-pass in both directions, with no phase shift. **Normalizing to loudness** only applies gain and the true peak limiter.
!! The editor works with files of up to 20 minutes. Saving over an MP3 compresses it again: work in WAV and convert at the end.

@captura editor-espectro | Spectrum view: two rectangles over a beep and its harmonic, ready to be healed

# Mixing
## Listening and checking
@ayuda Studio > Listening in mono, dimming and checking phase
### Reading the correlation
| Reading | Meaning | What to do |
|---|---|---|
| Close to +1 | Almost mono | Nothing, unless you want more width |
| Between 0 and +0.7 | Normal stereo | Check with MONO |
| Close to 0 | Very wide, little in common | Listen in mono to what is lost |
| Below 0 | Cancellation when summed | Check the phase of the microphones, the Doubler and the width |

### Master meters
| Meter | How it measures |
|---|---|
| Spectrum | 8192-sample FFT with a Hann window. It shows the average energy of both channels, a single one, the mid or the sides. The slope (0, 3 or 4.5 dB per octave) tilts the curve around 1 kHz |
| Vectorscope | Both channels rotated 45°: up and down, what they share; to the sides, what differs |
| Loudness | ITU-R BS.1770: momentary, short-term, integrated and true peak |

## Buses and sends
@ayuda Studio > Buses and sends: groups and one reverb for all
!> A new send starts at -6 dB and goes up to +3.5 dB. The normal send carries the track's volume and pan; the PRE send, neither. Muting the track silences both kinds. The program does not let you close a circle between buses or between sidechains.
!! **Direct signal in the reverbs and the Delay.** On a send bus, turn on **Effect only** in the pedal: without it the direct signal also comes out of the bus, adds to the track's and makes it louder. With the **Mix** at 100 %, the **Reverb** still lets the direct signal through at -6 dB, and the **Delay**, at 0 dB.
### Parallel compression
1. Create a bus and give it a **Compressor** with a high ratio (8:1 or more), a short attack and a low threshold.
2. Feed it the drums with a send. Use **PRE** if you do not want the compression to change when you move the volumes.
3. Raise the bus volume until it adds body. The delays are already matched.

@captura tec-ruta | A track's BUS button: where it goes, its sends, PRE and the send's automation

## Folders, groups and VCAs
@ayuda Studio > Folders, groups and VCAs
!> A track's volume is multiplied by that of the folders that contain it, the VCA it follows and the ones that control those. If the same control reaches it by two paths, it counts only once. PRE sends do not change with a folder or a VCA, except when they are muted. The volume of a folder and of a VCA can be automated.

## Automation
@ayuda Studio > Automation: controls that move by themselves
!> The curve is applied every 256 samples (5.3 ms at 48 kHz) and the volume is interpolated within each chunk. Controls in Hz and ms are drawn on a logarithmic scale: a filter sweep sounds even. Switches and lists jump. With a curve on and **Write** off, the curve rules.
!! No automation is written while takes are being recorded.

## Freezing
@ayuda Studio > Freezing a track
## Mastering the mix or a track
@ayuda Studio > Mastering from the Studio
!> Freezing saves processor, not memory. Buses cannot be frozen.

## Pedalboard
@ayuda Pedalboard and effects > How to use it
!> When you switch a pedal on or off while the song plays, the change has a 10 ms fade. If a VST3 plugin is not found, its place stays as "Not available", lets the sound through and keeps its settings. If a plugin returns invalid values, that chunk is replaced by silence.
### Recommended order
1. **Channel utility**: gain, phase and alignment.
2. **Noise gate**, if needed.
3. **Parametric EQ** to clean up.
4. **Compressor**.
5. **Saturation** and tone **EQ**.
6. **Clipper** on percussion.
7. Modulation, **Delay** and **Reverb** (or on a bus).
8. **Sidechain**, always last: pedals with delay placed after it make it late.

## Sidechain
@ayuda Pedalboard and effects > Sidechain: making one track leave room for another
@pedal sidechain
!> Peak detector with a 10 ms decay, 6 dB soft knee and 12 dB per octave key filters. The key is taken after the pedals and before the volume and mute of the trigger track. VST3 plugins with a sidechain input receive the same key, through their first auxiliary input.
### Starting points
| Use | Ratio | Attack | Hold | Release | Max. reduction |
|---|---|---|---|---|---|
| Bass making room for the kick | 4:1 | 1-3 ms | 20 ms | 80-120 ms | 6 dB |
| Electronic music pumping | 10:1 | 1 ms | 20 ms | Until the next kick | 18-24 dB |
| Music under the voice | 3:1 | 20 ms | 200 ms | 400-600 ms | 8-10 dB |

At 120 BPM there are 500 ms between quarter-note kicks. Subtract the attack and the hold from that time to know how much release fits.

# Effects reference
@cubre Pedalboard and effects > The built-in effects
## Dynamics
@pedal compressor
!> Stereo-linked peak detector (the louder side rules), knee from 0 to 24 dB (0, hard), no look-ahead. **Listen from** is a high-pass in the detector only. It adds no delay.
- **Vocals**: 3:1, attack 5-10 ms, release 100-150 ms, 3 to 6 dB of reduction.
- **Bass**: 4:1, attack 15-30 ms to keep the pluck, release 150 ms.
- **Mix bus**: 2:1, attack 30 ms, release 150-300 ms, 1 to 2 dB of reduction.
@pedal multiband
!> Phase-matched 4th-order Linkwitz-Riley crossovers: with no compression the three bands sum flat. Stereo-linked peak detector per band and a 6 dB knee. It adds no delay.
@pedal limiter
!> Stereo-linked sample peak limiter with 1.5 ms of look-ahead. No sample exceeds the ceiling, but it **does not measure the true peak** between samples. For a delivery with a dBTP limit use **Mastering** or the export matched to LUFS, which do check it.
@pedal clipper
!> Clipping with ×4 oversampling. What stays below the knee comes out exact, and no sample goes over the ceiling. Delay of 64 samples.
@pedal gate
!> Fixed 1 ms opening. It closes completely: there is no partial attenuation, hold or hysteresis. If it chatters on the tails, lengthen the **Close** time or lower the **Threshold**.
@pedal deesser
@ayuda Vocals: tuning and effects > De-esser
!> It splits the signal at the chosen frequency and lowers only the upper part. The detector uses a 4th-order high-pass, a 4:1 ratio, 0.8 ms attack and 60 ms release. When it is not acting, it rebuilds the exact signal.
## Equalization and filters
@pedal peq
!> Minimum phase and no delay. The response follows the analogue one even near half the sample rate. The cuts are Butterworth, 12, 24 or 48 dB per octave. Controls are smoothed over about 20 ms, and changing the slope has a 10 ms fade. The **Curve** window shows the spectrum of what leaves the pedal.
@captura tec-eq | The parametric EQ's "Curve" window with its eight bands. During playback the output spectrum is shown behind it
@pedal eq
!> Low shelf at 110 Hz, mid bell with a Q of 0.9 and high shelf at 7 kHz.
@pedal dyneq
!> Two minimum-phase bells. Each one listens only to its own zone (band-pass at its frequency) and reaches its full change 12 dB above the threshold. Coefficients are computed every 16 samples. It adds no delay.
@pedal mseq
!> Mid = (L + R) / 2; sides = (L − R) / 2. **Sides: from** is a 24 dB per octave high-pass. Minimum phase and no delay; on a mono track there are no sides and their controls do nothing.
@pedal treble
!> Cut of order 1 to 8 (6 to 48 dB per octave) with an optional peak and a brightness shelf. **Hear removed** plays the exact difference between input and output.
@pedal wah
!> Sweep from 350 Hz to 2.4 kHz. In automatic mode it follows the input level, with a 4 ms attack and a 120 ms decay.
## Saturation
@pedal saturation
!> ×4 oversampling only of what the curve adds. With **Amount** at 0 the output is exactly the input, and what lies below **Keep below** is not saturated. Tape and Transistor give odd harmonics; Tube gives even ones too.
@pedal overdrive
!> 400 Hz high-pass before saturating and soft asymmetric clipping. **Tone** is a low-pass from 700 Hz to 8.4 kHz.
@pedal distortion
!> 200 Hz high-pass and harder symmetric clipping. Same tone control as the Overdrive.
@pedal fuzz
!> Between 20 and 60 dB of gain, 90 Hz high-pass and almost square asymmetric clipping.
@pedal amp
!> Two preamp stages, tone control (±12 dB at 120 Hz, 650 Hz and 3.2 kHz) and power stage. **Cabinet** is a filter: 90 Hz high-pass, +4 dB at 1.8 kHz and roll-off above about 5 kHz. To use an impulse response (IR), switch it off and put the **Cabinet (IR)** pedal after it.
@pedal cabinet
!> Convolution with no added delay, so it can be blended in parallel with the direct signal. The five included cabinets are computed, not recorded from real speakers. The chosen cabinet cannot be automated; the other controls can.
## Modulation
@pedal chorus
!> 12 to 18 ms delay with the two sides a quarter of a cycle apart.
@pedal flanger
!> 0.5 to 7 ms delay. Negative feedback changes the colour of the sweep.
@pedal phaser
!> Six all-pass stages between 200 Hz and 1.6 kHz.
@pedal tremolo
!> **Shape** goes from sine to almost square. It moves both sides together.
## Time and space
@pedal delay
!> The time is set in milliseconds or, with **Tempo sync**, as a note value that follows the song's tempo changes. **Tone** is a 1 to 12 kHz low-pass inside the feedback: each repeat is darker. In ping-pong the input is summed to mono. The direct signal comes out at 0 dB, except with **Effect only**.
### Delay times by tempo
Milliseconds = 60,000 / BPM for the quarter note.

| BPM | Quarter | Dotted eighth | Eighth | Sixteenth |
|---|---|---|---|---|
| 70 | 857 | 643 | 429 | 214 |
| 80 | 750 | 563 | 375 | 188 |
| 90 | 667 | 500 | 333 | 167 |
| 100 | 600 | 450 | 300 | 150 |
| 110 | 545 | 409 | 273 | 136 |
| 120 | 500 | 375 | 250 | 125 |
| 128 | 469 | 352 | 234 | 117 |
| 140 | 429 | 321 | 214 | 107 |

@pedal reverb
!> Schroeder-Moorer algorithmic reverb: 8 comb filters and 4 all-passes per channel. **Pre-delay** from 0 to 250 ms. With **Decay time** other than 0, the tail takes that many seconds to drop 60 dB and **Room** no longer decides it. The direct signal goes from 0 dB to -6 dB as **Mix** goes from 0 to 100 %.
@pedal convolution
!> It does not delay the sound: the first 128 samples are computed one by one and the rest in blocks, with the work spread out. The included spaces are computed, not measured in real rooms. It accepts your own responses of up to 12 seconds; when exporting, the program waits until the response is ready.
## Channel and image
@pedal utility
!> The **Delay** belongs to the sound and is not compensated, so that it can be used to align. **Mono below** removes lows only from the side signal. With everything at its initial value it does not touch the signal.
### Aligning two microphones
1. Keep the **farther** microphone as the reference. The closer one arrives first and is the one to delay.
2. Measure the difference in distance: 1 ms is about 34 cm. You can also measure it on the waveform, zooming in on a hit.
3. Put **Channel utility** first on the closer microphone's track and type the **Delay** with the right button.
4. Press **MONO** and invert the phase of that track. Keep the position that has more low end.

| Difference in distance | Delay |
|---|---|
| 10 cm | 0.29 ms |
| 25 cm | 0.73 ms |
| 50 cm | 1.46 ms |
| 1 m | 2.92 ms |
| 2 m | 5.83 ms |

## Vocals
@pedal autotune
@ayuda Vocals: tuning and effects > Auto-tune (advanced mode)
!> It detects the pitch with the YIN algorithm and changes it period by period (PSOLA).
!! **Auto-tune** and **Harmonizer** sum the input to mono. Do not put them on a stereo track whose image you want to keep.
@pedal harmonizer
@ayuda Vocals: tuning and effects > Harmonizer
@pedal doubler
@ayuda Vocals: tuning and effects > Doubler
!> Two delayed copies (the second, 1.37 times more than the first) spread to the sides. When summed to mono, the difference between the copies cancels: check with **MONO**.
### The "Easy voice" assistant
@ayuda Vocals: tuning and effects > Easy mode: the "Easy voice" assistant
### Singing with lyrics
@ayuda Vocals: tuning and effects > Sing with lyrics: an AI voice
### AI music
@ayuda Vocals: tuning and effects > AI music: from scratch, from your tracks or from a file
!> The audio of the tracks is computed without the master and handed to the audio.cpp engine, a separate program. Each take is compared with the original by its onsets: if it is between 5 and 250 ms late or early, it is corrected.
### Chain order and tips
@ayuda Vocals: tuning and effects > Tips
## Special effects
@pedal ringmod
!> **Movement** moves the frequency up and down by up to an octave, with a cycle of about 3 seconds.
@pedal lofi
!> It reduces the sample rate with no filter before it: the aliasing is part of the sound.
## Factory presets
@presets

# Mastering and delivery
## Measuring loudness
| Measurement | What it is | Where you see it |
|---|---|---|
| Short-term LUFS | Average of the last 3 seconds | Studio transport |
| Integrated LUFS | Average of everything, with -70 LUFS and -10 LU gates | Studio, Analyze, Mastering |
| LRA | Range between quiet and loud parts (EBU Tech 3342) | Analyze, Mastering |
| True peak (dBTP) | Peak between samples | Analyze, Mastering, export message |
| PLR | True peak minus integrated loudness | Mastering |

!> The true peak is measured with ×8 oversampling and a 128-coefficient filter, finer than the ×4 that BS.1770-4 asks for. The studio's integrated value starts from zero each time you press play: for a valid measurement, play the whole song.

## Studio master and export
@ayuda Studio > Master and final volume
### Export
@ayuda Studio > Export
!> The export starts at the project's 0, aligned to the sample, and goes on until the mix stays below -90 dBFS for half a second, with a maximum tail of 20 seconds. The 16-bit dither is triangular (TPDF). When matching to LUFS, the program measures, applies the gain and limits with true peak at -1 dBTP.
### What to deliver
| Destination | Format | File volume |
|---|---|---|
| Mastering studio | 32 or 24-bit WAV, at the project's rate, no limiter on the master | As is |
| Another mixing engineer | Separate tracks, without the master, with the tempo in writing | |
| Music platforms | 24-bit WAV | -14 LUFS |
| Podcast | 320 kbps MP3 or WAV | -16 LUFS |
| European TV and radio | 24-bit WAV at 48 kHz | -23 LUFS |
| CD | 16-bit WAV at 44.1 kHz, dithered | That of the master |

!! Always check the specifications of whoever receives the file: they take precedence over this table.
### Checking a set of separate tracks
1. Export them **without the master** and place them in a new project, all at 0 and with their volume at 0 dB.
2. Export the original mix with no pedals on the master and the master volume at 0 dB.
3. Import that mix on another track and invert both its sides with **Channel utility**.
4. Playing everything together must give silence or a very low residue. If you hear something, a track is missing or a volume is different.

## Mastering
@ayuda Mastering
@captura tec-master-avanzado | Advanced mode: every stage with its values
@captura mastering | Mastering: settings, before and after measurements and A/B comparison
### Styles and their starting point
| Style | Final volume | High-pass | Mono bass | Width |
|---|---|---|---|---|
| Transparent | -14 LUFS | 25 Hz | No | 100 % |
| Pop / rock | -11 LUFS | 30 Hz | 120 Hz | 110 % |
| Electronic / club | -9 LUFS | 28 Hz | 150 Hz | 115 % |
| Hip hop | -10 LUFS | 28 Hz | 140 Hz | 105 % |
| Acoustic / jazz | -14 LUFS | 25 Hz | No | 105 % |
| Classical / orchestra | -18 LUFS | 20 Hz | No | 100 % |
| Voice / podcast | -16 LUFS | 80 Hz | No | 100 % |

They all start from a ceiling of -1 dBTP.
!> **Chain.** Butterworth high-pass; third-octave matching to the reference with a 4097-coefficient linear-phase filter; equalization; multiband with 4th-order Linkwitz-Riley crossovers (150 Hz and 3 kHz in simple mode); bus compressor; saturation with ×4 oversampling; mid/side; optional **Clipping** with ×4 oversampling; and true peak limiter with 1.5 ms of look-ahead. The gain is adjusted in several passes until the requested loudness is reached.
!> **Automatic thresholds.** The multiband's comes from the 95th percentile of each band's level, and the bus compressor's from the 90th percentile. That is why the same style adapts to each song.
### Ranges in advanced mode
| Block | Controls |
|---|---|
| High-pass | 0 to 300 Hz; 12 or 24 dB per octave |
| Equalizer (4 bands) | 20 Hz to 20 kHz; ±12 dB; Q from 0.1 to 10 |
| Crossovers | Low from 40 to 1000 Hz; high from 500 Hz to 16 kHz |
| Compressors | Threshold -60 to 0 dB or automatic; ratio 1 to 20; attack 0.1 to 300 ms; release 5 to 3000 ms; knee 0 to 24 dB; gain ±12 dB |
| Width per band | 0 to 200 % |
| Bus detection filter | 0 to 500 Hz |
| Saturation | Drive 0 to 18 dB; mix 0 to 100 % |
| Mono bass | 0 to 300 Hz |
| Limiter | Look-ahead 0.5 to 10 ms; release 0 (automatic) to 2000 ms; -30 to -5 LUFS; ceiling from -6 to 0 dBTP |

### Signs that you have gone too far
- The limiter works more than 3 or 4 dB on average: lower the final volume.
- The PLR falls below about 8 dB: the hits have lost their punch.
- With **Match volume when comparing** on, you prefer the original.

## Converter and tags
@ayuda Converter
### Tags
@ayuda Tags

# Analysis and preparation
## Analyze
@ayuda Analyze
!> Accuracy has been measured with synthetic audio, not with real recordings. Use the result as a starting point and check it by ear. Only 4/4 and 3/4 bars are told apart.
## Stem separator
@ayuda Stem separator
!> The model works at 44.1 kHz in stereo, in chunks with a quarter overlap. A separation leaves traces of the other instruments: it works better for lowering or raising an element in the mix than for using it alone.
### Lowering an element of a finished mix
1. Separate the song and send the stems to the studio: you get one track per element.
2. Move the volumes by a few dB. Changes of up to 3 or 4 dB usually hide the traces.
3. Check in mono and export at the original rate.
## Downloads
@ayuda Downloads
## Practice
@ayuda Practice
## Tuner
@ayuda Tuner
## Metronome
@ayuda Metronome

# Composition and scores
## Compose
@ayuda Compose
## Scores and transcription
@ayuda Scores

# Live: DJ decks
## DJ decks
@captura dj | DJ decks: parallel waveforms, decks, mixer and library
@captura dj4 | Four decks, with the effects and the sampler in view
@ayuda DJ decks
### Technical data of the decks
!> **Path per channel**: gain → equalizer → colour → meter → CUE → fader and crossfader → pad effect → effects units. Then the sampler, the master, the booth output, the microphone and the limiter at -0.3 dB.
!> **SYNC**: the master's tempo, also at double or half. It corrects the phase if it drifts more than 6 ms, with up to ±3 % speed, and stops within 1.5 ms.
!> **Grid**: a straight line through most of the detected beats, with the phase on the lows. Tempo between 70 and 190 BPM.
!> **Equalizer**: three-band isolator with 4th-order Linkwitz-Riley crossovers at 250 Hz and 2.5 kHz. With the controls centred it is flat (±0.05 dB measured). Fully to the left it cuts completely.
!> **Filter** (colour knob): low-pass down to 60 Hz towards the left, high-pass up to 10 kHz towards the right, 4th order.
!> **Recording**: 24-bit WAV of the master, after the limiter. If the program closes in the middle of a session, the file is repaired when you open the decks again.
### Check before a session
1. Enable outputs 3-4 (and 5-6 if you use a booth) in **Settings** and check the CUE in the headphones.
2. Press **Analyze all** well in advance, check the grid of the songs you are going to mix with **SYNC** and split the stems of those that need them.
3. Test the whole controller: each brand sends messages its own way.
4. Record two minutes and listen to the file.

# Working with an AI
## MCP server and command line
@ayuda Using it with an AI
!> When humanizing, no note leaves its bar. Background exports run one at a time, and VST3 plugins do not sound in them.

# Procedures
## Multi-microphone drums
1. Create one track per microphone (kick, snare, stereo overheads, room) and a **Drums** bus. In **BUS → Goes to**, send them all to the bus.
2. Record and, before mixing, align the close microphones with the overheads using **Channel utility**.
3. On the overheads, **Parametric EQ** with the high-pass between 80 and 150 Hz if the kick has its own microphone.
4. On kick and snare, a gentle **Noise gate** and a **Compressor** with an attack of 10 to 20 ms.
5. On the bus, the **Punchy drums** preset (EQ, saturation and clipper). Keep the clipper below 3 dB.
6. Check with **MONO** and look at the correlation.
## Lead vocal
1. Record dry. Do several passes in **loop takes** mode and pick the best of each one.
2. Correct only the notes that need it with **Manual tuning**.
3. Chain: gate, EQ with the high-pass at 80-100 Hz, de-esser, compressor.
4. Reverb and delay on buses, with sends. Automate the delay send so it is only heard at the ends of phrases.
5. Automate the vocal volume phrase by phrase instead of compressing more.
## Bass and kick
1. On the bass, the **Full-bodied bass** preset: it saturates above the low end and leaves it intact.
2. Add **Sidechain** at the end of the chain, following the kick.
3. Decide which one rules below 60 Hz and cut the other with the **Parametric EQ** high-pass.
4. Mono lows with **Mono below** between 100 and 150 Hz.
## Podcast or voice-over
1. One track per microphone. The **Voice-over / podcast** preset on each one.
2. Music on another track, with the **Music under the voice** preset. If there are several voices, send them to a bus and follow the bus.
3. Remove constant background noise first, in the **Audio editor**.
4. Master with the **Podcast master** preset and export at -16 LUFS.
## Preparing a mix for mastering
1. Remove the limiter from the master. Leave bus compression only if it is part of the sound.
2. Check that the peaks stay below 0 dBFS; -3 to -6 dB is plenty.
3. Export a 24 or 32-bit WAV, **As is**, at the project's rate.
4. Open it in **Mastering**, choose a style and a volume, and always compare with the volume matched.

# Reference
## Keyboard shortcuts
@ayuda Keyboard shortcuts
@cubre Studio > Keys
## Troubleshooting
@ayuda Troubleshooting
### Mixing problems
| Symptom | Likely cause | Solution |
|---|---|---|
| The track gets louder when a reverb or delay send is added | The pedal's direct signal is added | Turn on **Effect only** in the pedal on the bus |
| A pedal sounds louder just by adding it | Initial gain (Compressor, +6 dB) | Match the volume before judging |
| A control cannot be moved | A curve is moving it | Switch the curve off or turn on **Write** |
| The mix goes over the ceiling | Master volume above 0 dB | Leave it at 0 dB |
| A stereo track turns mono | It has Auto-tune or Harmonizer | Remove them or use them on a mono copy |
| The sidechain is late | There are pedals with delay after it | Put it last |
| The voice is heard late while recording | Auto-tune on the track | Remove it during the take |
| Takes are shifted | Latency not measured | Measure the latency with a cable |

## Known limits
@limites
## Where everything is saved
@ayuda Where everything is saved
## Updates
@ayuda Updates
!! Do not update the program in the middle of a project with a deadline. Untick automatic installation in **About** and do it between jobs.
## Course and help
@ayuda Learn
### Help with Alt and F1
@ayuda Help with Alt and F1
## Licenses
@ayuda Licenses
## Glossary
| Term | Meaning |
|---|---|
| Aliasing | False tones that appear when generating or converting frequencies above half the sample rate |
| Comping | Building one take from the best parts of several |
| dBFS | Decibels relative to digital full scale |
| dBTP | True peak: the maximum of the waveform between samples |
| Dither (TPDF) | Triangular dither: very low noise that avoids distortion when reducing bits |
| Key | The signal a sidechain listens to in order to decide how much to lower |
| LU | Loudness unit; 1 LU equals 1 dB of gain |
| LUFS | Loudness relative to digital full scale |
| PDC | Automatic compensation of the pedals' delay |
| PLR | Difference between the true peak and the integrated loudness |
| Punch | Recording only inside a marked range |
| Stem | Track or group exported separately |
| Stereo link | Both sides are lowered equally so the image does not move |
