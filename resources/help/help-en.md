# Getting started
AudioMasterTool brings together in one program the tools to play, practise, record and write music. Each tool has its own page: open it from **Home** (one card per tool) or from the **sidebar** on the left. The button at the bottom of the sidebar collapses it to show only the icons.
## The first time
The program asks four questions. You can skip them and come back whenever you like from **Settings → Initial setup**.
- **Language**: Spanish or English.
- **What you'll do**: record, compose, DJ, practise or edit audio. Only the tools needed for that are shown.
- **Which program you know**: Studio One, Cubase, Pro Tools, Ableton Live, Logic Pro, FL Studio or REAPER; and for the DJ decks, rekordbox or Serato DJ. You get its keyboard shortcuts, and its panels in the same place.
- **Sound**: your sound card or audio interface.
## The start screen
It is the first thing you see when the program opens.
- **New song**: choose a template, set the name, tempo and time signature, and click **Create song**. Six are included (guitar, vocals and keyboard; empty; production with instruments; band with several inputs; play along to a song; voice or podcast) and, after them, your own.
- **Recent songs**: double-click to open one. Right-click to show its folder or remove it from the list, without deleting it. **Open another** opens a *project.xml* or the *.zip* someone sent you.
- **Continue...** opens the last song. **Enter without opening a song** goes straight to the program.
- **Tools**: go straight into one.
- To come back to it with the program open: **Home → Songs and templates** or **Ctrl+Alt+H**. To stop it showing at startup, untick the box at the bottom or the one in **Settings**.
## Choosing which tools are shown
- In **Home → Choose tools** (also in Settings), tick the ones you want. The others disappear from the sidebar and Home, and the program opens sooner.
- Nothing is deleted: when you tick them again they are as you left them. If a tool needs another one that is hidden (for example, **Practice** from Downloads), it opens it anyway.
## First: choose the sound device
- Go to **Settings** and choose your sound card or audio interface. If it has an **ASIO** driver, choose it: it has the lowest delay when playing and recording.
- If you hear nothing, check the output on that page and the Windows volume.
## Second: connect your instruments
- **MIDI keyboards**: plug them in over USB and they work straight away. Over Bluetooth, pair the keyboard first in the Windows Bluetooth settings.
- **Guitars, basses and microphones**: connect them to the audio interface. In **Devices**, the input whose meter moves when you play is your instrument's.
## Learning to use it
- Hold down the **Alt** key and move the mouse over any button, knob or area: a box appears explaining what it does. With **F1** the box stays on without holding Alt (press F1 again to turn it off).
- This **Help** page has one topic per tool and a search box at the top.
- Many controls also show a short tip if you rest the mouse over them.
- To learn to **produce** (record, mix, master and release your songs), open **Learn**: a course in lessons with practice tasks in each tool.
## If something keeps playing when you change page
Whatever is playing in one tool (practice, editor, studio, DJ decks...) keeps playing when you go to another. A **mini player** then appears in the status bar at the bottom, saying where the sound comes from, with **pause / resume**, **stop** and **Go**, which takes you back to that tool. If something is recording, it says so too.

# Learn
A course to produce your songs at home, from the idea to releasing them: sound basics, your studio, writing and arranging, recording, editing, mixing, mastering and releasing.
- On the left, the **blocks** and their **lessons**. Go through them in order the first time; then come back to the one you need. The search box finds the lessons that talk about something (for example "compressor" or "LUFS").
- Each lesson ends with a **practice task**: its button opens the tool where you do it, or the help topic that explains it.
- **Mark as learned** saves your progress (at the top you can see how many you have done). **Previous** and **Next** move between lessons.
- The course explains the craft; this help explains the buttons. They complement each other.

# Help with Alt and F1
On any page you can ask what something does without leaving it.
- Hold down **Alt** and move the mouse: the help box follows the mouse and explains what is underneath (a button, a knob, a pedal, an area of the page).
- Let go of Alt and the box disappears.
- **F1** turns on sticky help: the box appears without holding Alt. Press F1 again to turn it off.
- If a control has no explanation of its own, the box explains the area or page it is in.

# Settings
This is where you choose the program language and where the sound comes in and goes out. Settings are saved automatically and restored when you open the program.
## Language
- The program is in **Spanish** and **English** (menus, help and course). The first time it opens in the Windows language (Spanish if Windows is in Spanish, English otherwise).
- When you change it, **Restart now** appears: it closes the program (warning you if there are unsaved changes) and opens it again in the new language. If you prefer, close it yourself and it will be applied next time.
- Your projects, scores and settings do not change: only the interface language changes. Names you have already given (tracks, parts, folders) stay as they were.
## Interface and text size
- **Interface** enlarges everything at once: text, buttons and waveforms. It is the best choice if things look small on a large or ultrawide screen. It goes from 80 to 250 %, as far as the window fits on your screen, and adds to the Windows scale.
- **Text** enlarges only the text, from 90 to 130 %. Panels stay the same, so with very large text some long texts are cut off. You can combine both.
- It is applied right away. With the keyboard too: **Ctrl+Alt+Page Up** and **Ctrl+Alt+Page Down** change the interface; adding **Shift**, the text; and **Ctrl+Alt+Home** puts both back as they were at first.
- Scores and their PDFs do not change text size.
## Startup and shortcuts
- **Start screen**: ticked, the program asks what to open. Unticked, it opens the last song on the page where you left off.
- **Keyboard shortcuts**, **Choose tools** and **Initial setup** open those windows.
## VST3 plugins
- **In a separate process**: each plugin runs outside the program. If one fails or hangs, the program goes on: the sound passes without it, you are told, and it is reopened with its last settings. If it fails twice within a minute, it stays off until you open the song again.
- The plugin's window is its own: if it ends up behind, press **Show the plugin's window**.
- Each plugin uses a little more memory this way. Turn it off only if one gives you trouble; it applies to the ones you open afterwards.
- When **scanning**, a plugin that fails is set aside and the search goes on.
## Data folder
Where the instruments and plugins you download, your songs, exports, AI models and voices are saved. By default, in *Documents*.
- **Change** chooses another one, for example on a drive with more room. It is also in **Library → Change folder**. If the one you point at has other things in it, an *AudioMasterTool* folder is created inside.
- It applies to what is new. **What you already have is not moved**: it stays where it is and keeps working. Presets, templates, beats and shortcuts are copied to the new one.
- To take an instrument to the new folder, uninstall it in *Library* and download it again.
- **Default** goes back to *Documents*.
- You can also choose it when you install the program for the first time.
## Device type
- **ASIO**: the lowest latency (delay). Audio interfaces for musicians include it; if your card does not have it, there are generic drivers such as ASIO4ALL or FlexASIO.
- **Windows Audio (WASAPI)** and **DirectSound**: they work with any card, but with somewhat more delay.
## Buffer size
- Smaller = less delay when playing with effects or recording, but more work for the computer. If you hear clicks or dropouts, increase it.
- To play guitar through effects live, try to stay below about 10 ms of latency.
## If you disconnect the interface
The program carries on with the Windows sound card and, when you connect it again, picks it up by itself.

# Devices
Shows everything you have connected.
- **MIDI keyboards and controllers**: they are detected when you plug them in (USB or Bluetooth) and turned on automatically; you can turn off the ones you do not want to use. What you play sounds on the instrument chosen in **Instruments**, whatever page you are on.
- **MIDI outputs**: check **MIDI clock** on the ones that go to a drum machine or a sequencer, and they will follow the Studio's tempo and start and stop with it. On the gear, choose external clock. If it sounds late, move it with **Send it earlier or later**.
- **Audio inputs**: each active input has its meter. Play or sing and see which one moves: that is your instrument's or microphone's.
- A notice appears when you connect or disconnect something.

# Instruments
The virtual instrument that sounds when you play a MIDI keyboard, the on-screen keyboard or the computer keyboard.
- **Library**: the list of available instruments: the built-in electric piano, SFZ libraries, SoundFonts (.sf2) and VST3 plugins. You can search it and mark favourites (star).
- **Folders…**: tell it where you keep your SFZ or SoundFont libraries and press **Scan**. VST3 plugins in the usual Windows folders are found with *Scan → samples and plugins*.
- If a plugin crashes while being scanned, it is skipped next time; you can try it again from *Folders…*.
- **Programs**: SoundFonts and some plugins come with several sounds; choose the one you want.
- **Several instruments at once**: press **Add** and choose whether it goes *to its left*, *to its right* or *on the same keys*. Choose one by clicking it in the row at the top, and whatever you load from the library goes to it. Each one has its own *Keyboard* range, *Octave* and *Volume*, and can be muted or removed. The colours above the keys show where each one plays. Up to 8 fit, and they are remembered when you close.
- **Keys** (SFZ only): change which keys play each sound. Choose the sound in the list and move it with *−Oct, −1, +1, +Oct*, choose *From* and *To*, or press **Put on one key** and play the one you want. Moving it keeps its pitch; *Original note* tunes it. The SFZ file is not modified: the changes are saved next to it and *Restore* removes them.
- Many SFZ libraries come with files that are only **parts** of others and do not sound on their own. Scanning does not list them, but do not delete them from the disk: the instrument that uses them would stop working.
- **Controls** (SFZ only): the ones the instrument itself comes with, such as the volume of each microphone, the room or the vibrato. If an instrument is silent, look here: one of them may be at zero. Double-clicking a control puts it back as it came, and **Reset**, all of them. They are remembered when you close. In the Studio they are in the track menu (*Instrument controls*), can be undone and can be automated.
- **Plugin window**: opens the VST3 plugin's own interface to adjust it.
- **Mute**: stops every note and releases the sustain pedal, VST3 plugins included. Use it if a note keeps sounding.
- CLAP plugins cannot be loaded yet.

# Downloadable library
Free instruments and plugins ready to download: pianos, guitars, basses, drums, strings, winds, an orchestra, Latin percussion, club, afro and flamenco sounds, a complete General MIDI SoundFont (GeneralUser GS) and the Dexed, Dragonfly Reverb and Surge XT plugins.
- When installing, the program checks that the file is exactly the expected one; if it does not match, nothing is installed.
- Each item comes with its license. Labels: **Free use** (you can release and sell what you make), **Free with credit** (credit the author; *Attribution* button), **With conditions** (read its conditions) and **Unknown license** (use it only privately until you check it).
- **Search the Internet** searches GitHub for more SFZ and SoundFont libraries (for example *piano*, *guitar*, *drums*). Their license is whatever the repository declares and nobody has reviewed it: check it on its page.
- What you install appears automatically in **Instruments**, on the Studio's MIDI tracks and in its pedalboard.
- **Change folder** chooses where your downloads are saved (see *Settings: Data folder*).
- Some libraries carry our own **adjustments** (a corrected or added SFZ). The original is kept next to it, with the *.original* extension.
- The **MC** packs are AudioMasterTool's own: inside, *LICENCIAS.txt* says where each sound comes from.
- When you open someone else's song, the Studio offers to download from here whatever is missing.

# Tuner
A chromatic tuner for any instrument.
- Choose the **input** your instrument is on (the one that moves in *Devices*).
- **Tunings**: chromatic (any note) or one of the presets: standard guitar and others, 4- and 5-string bass, ukulele, violin, viola, cello…
- **Reference A4**: normally 440 Hz; it can be set from 415 to 466 Hz to play along with recordings or instruments tuned differently.
- **Notation**: C D E… or Do Re Mi…
- The needle shows how many cents (hundredths of a semitone) you are out of tune: in the centre, in tune.

# Metronome
Keeps the beat so you can practise in time.
- Tempo from **20 to 300 BPM**, **1 to 16 beats** per bar and the note value that gets the beat.
- **Subdivisions**: eighth notes (2), triplets (3) or sixteenth notes (4).
- Each beat can be **accent**, **normal** or **silent**: click it to change it.
- Three click sounds and volume.
- **Tap tempo**: press the button (or the T key) in time with the music and the metronome takes that tempo.
## Keys
- **Space**: start or stop.
- **↑ / ↓**: one BPM more or less. **Page Up / Page Down**: five BPM.
- **T**: tap tempo.

# Studio
Multitrack recording: record layer by layer (vocals, guitar, keyboard, drum machine…) and mix.
## How it is laid out
- **At the top**, the menus (*File, Edit, Track, Transport, View*), the tools and the grid. **In the centre**, the tracks. **On the right**, the browser. **Below**, the mixer, the pedalboard or the notes. **At the bottom**, the transport: play, record, tempo, time signature and master volume.
- With the Ableton Live, Logic Pro or FL Studio shortcuts, the browser goes on the left and the transport at the top; with Pro Tools', only the transport goes to the top. Change it in **View → Layout**.
- **Mixer** (**F3**), **Pedalboard** (**F11**) and **Notes** (**F2**) share the space below. Drag the edge to give it more room, or close it with the **✕**. **F5** hides the browser.
- The studio is on its own: its **Play** only plays the song. The drum machine, practice and the DJ decks each have theirs.
## Browser: drag into the song
- **Instruments** (**F6**): each one is marked **AUDIO** (real ones: microphone, guitar, line) or **MIDI** (the ones the program plays from notes). Drag one to an empty area and its track is created; onto a MIDI track or an empty one, that track plays with it. Double-click: new track, unless you are choosing a track's instrument: then it goes on that one.
- **Effects** (**F7**): drag them onto a track, a mixer channel (including the master) or the place you want on the pedalboard. With **Alt**, only onto the take underneath.
- **Beats** (**F8**): they go in as MIDI notes, at the song's tempo.
- **Files** (**F9**): audio and MIDI on your computer. When you select one you can **listen to it** first with the play button.
- **Bus**, **Folder**, **VCA** and **track presets** (in Instruments): onto a track, they are applied to it; in an empty area, they are created separately.
- While you drag, a label says **what will happen** when you drop. **Ctrl+Z** undoes everything, including a change of instrument.
- Several files from Windows at once: each one goes to a new track.
- Type in **Search** to find things by name.
## Tools
- **Arrow** (**1**): move, trim, stretch and select. **Range** (**2**): select a section. **Split** (**3**): cut where you click. **Eraser** (**4**): delete the take you click. **Pencil** (**5**): draw an empty take on a MIDI track.
- The **magnet** (**N**) snaps what you drag to the grid. **Shift** does the opposite while you hold it.
- The button next to the magnet is **ripple** (see *Ripple: closing and opening gaps*).
- **Ctrl+wheel** zooms in and out where the mouse is; over the bar ruler, the **wheel** alone is enough. **Alt+Z** shows the whole song.
## Mixer
- One channel per track plus the master: effects, sends, output, pan, **M**, **S**, arm, volume and meter. Double-click the volume: initial value.
- The light on each effect turns it off and on; its name opens the pedalboard. **Drag an effect** within its channel to change the order, or to another channel to copy it with its settings.
- Drag the **name** of a channel to move the track.
- The meter button on each channel **masters that track**, and **Mastering**, on the master, the whole mix.
## Projects
- **New** creates a folder in *Documents\AudioMasterTool\Proyectos* with the name you give it, and lets you choose what to start with: one of the included **templates** or one of yours. **Open** opens an existing one, or the **.zip** of a song someone gave you.
- Takes are saved automatically when you finish recording. Other changes are saved with **Save** (and also when you change project or close the program).
- If a **plugin** or an **audio file** is missing when you open a project, you are told but nothing is lost: the plugin stays in its place as “Not available” with its settings, and the take comes back when the file is in the *Audio* folder again.
- **Autosave**: every 2 minutes, if there are unsaved changes, they are copied aside (without touching what is saved). If the program closes without saving, when you open the project it asks whether you want to recover them.
- **Backups**: every time you save, the previous version stays in the project's *Copias de seguridad* folder (the last 10). If the project file gets damaged, the most recent backup opens by itself.
- **Save as** (**File** menu, or **Ctrl+Shift+S**) copies the project with its audio and carries on in the copy. The previous one stays as you last saved it.
## Templates and track presets
- **Template**: **File → Save as template** menu. It saves the tracks with their input, instrument, pedals, volume, buses and sends, the master, the tempo and the time signature. It does not save takes, markers, automation or tempo changes. You choose it when creating a **New** project.
- **Track preset**: track gear → **Track preset → Save this track as a preset**. Then, **Track → From a preset** creates an identical one, and **Put on this track** changes the sound of one you already have without touching its takes or its name.
- If the song has a bus with the same name, the new track connects to it by itself.
- They are in *Documents\AudioMasterTool*, in *Plantillas* and *Presets de pista*. They are deleted from the same menus.
## Sharing a song
- **File → Prepare for sharing**: makes a **.zip** with what you last saved and only what the song uses. Whoever gets it opens it with **Open**, without unpacking it.
- Instruments that can be **downloaded from the program** are not included: they will be offered when it is opened. Yours (SFZ and SoundFont) can go in if their license lets you share them. **VST3** plugins cannot be included: when it finishes, it says which ones are needed.
- The zip cannot be larger than 4 GB. Copying the **whole folder** of the project to *Documents\AudioMasterTool\Proyectos* also works.
- If instruments are missing, the Studio says which ones and offers to **download them** (with their size and license). Each track switches to its instrument as soon as its download finishes; until then it plays with the built-in sound, and saving loses nothing.
- The project stores each instrument by its place **inside the library**, not by the path on your computer: it does not carry your user name, and it works even if the library is in another folder.
- A project from an earlier version is fixed by **saving it** once. For many at a time: `AudioMasterToolCLI make-portable "C:\folder"` shows what would change, and with `--write` it changes it, backups included.
- Whoever opens it needs **v0.36.0** or later. To open the .zip directly, **v0.37.0**.
## Taking a song to another program, or bringing one in
- **File → Export to another program → DAWproject**: for Bitwig, Studio One, Cubase and others that open it. It carries tracks, folders, buses and sends, takes with their fades, notes, volume, pan, automation, tempo and markers. **VST3** plugins go with their settings. The parametric EQ, the compressor, the gate and the limiter become the other program's equivalent.
- **Export to another program → AAF**: for Pro Tools, Premiere, DaVinci Resolve, Media Composer or Logic. It only carries the **audio**: takes, fades, gain, volume and pan. A stereo track comes out as two, left and right.
- What only exists here (the other pedals, the synthesizer, SFZ and SoundFonts) cannot go. To make it sound the same, **freeze** those tracks before exporting: the finished audio is included. For AAF, freeze the MIDI tracks too.
- **File → Import from another program**, or **Open** with a **.dawproject** or an **.aaf**: it creates a new project and does not touch the file. The VST3 plugins you have installed are loaded with their settings.
- When it finishes it says what could not be carried over. Read it: no format carries everything.
- If an AAF is missing audio, its takes stay in place. Copy the files into the project's **Audio** folder and open it again. MXF audio cannot be read.
## Tracks
- A song can have up to **256 tracks**, buses included.
- Each track records an **audio input** (microphone, guitar…; mono or a stereo pair), the **virtual instrument** (as audio), the **drum machine**, the **computer audio** (a video, the browser…) or **MIDI** (notes you edit in the piano roll).
- Buttons on each track: **red dot** = arm for recording; **headphones** = monitor what comes in (with the effects); **M** = mute; **S** = solo; **FX** = open its pedalboard; **A** = show its automation; **BUS** = where it goes and what it sends to the buses.
- **Height**: drag the bottom edge of the header (with **Alt**, all of them at once) or use **Ctrl+↓** and **Ctrl+↑**. The shortest one only keeps the name, record, **M** and **S**. Double-click the edge: the normal one.
- **Order**: drag the header up or down. With several selected, they all move. Dropped in the middle of a folder or a bus, the track goes inside; in the middle of a VCA, it follows it.
- Volume and pan with their knobs. The **pan law** is chosen in **Transport → Latency...**: *constant power with 0 dB at the centre* (used by new projects: a mono source sounds equally loud in any position), *constant power with -3 dB at the centre* or *balance* (used by projects from earlier versions, which keep sounding the same).
## Recording
- Arm the tracks you want to record and press the round button (or **Ctrl+Space**). If none is armed, the selected one is armed for you. It records over what is already there: the new take covers the previous one only where you recorded.
- **Only your sound**: with a microphone, the other tracks leak into the take if they play through the speakers. Record with **headphones**.
- **Count-in**: when recording, 1 or 2 bars of metronome before it starts (even if the metronome is off). There is no count-in when playing.
- The **metronome** is heard when playing and recording, but it never goes into the takes or the export. Use headphones so it does not leak into the microphone. In **Transport → Latency... → Metronome outputs** you can send it only to outputs 3-4 (or 5-6, 7-8) of the interface, for example to the drummer's headphones, without it coming out of the speakers.
- **It always records dry** (without effects): you can change the effects afterwards as many times as you like.
- When you **record over** a take, the new one comes in and out with a short crossfade (10 ms), without clicks. Starting, stopping, jumping to another point and the loop going round also get a very short fade.
- If the disk cannot keep up, the lost piece is left silent but the take does not slip out of place.
- While you record, each take's file is brought up to date every second. If the program closes suddenly (a power cut, a crash), when you open the project again the takes are **recovered** by themselves on their track and in place, with everything recorded up to a second before.
- If the audio interface is unplugged or you change its settings while recording, recording stops by itself and what was recorded up to then is saved.
## Recording the audio of a video or the browser
- **Track → Track that records the computer's audio** (or *Computer audio* as a track's input or in the browser). Press record, start the video and stop when you like.
- It picks up what plays in other programs and **nothing of what plays in this one**: neither the other tracks nor the metronome. No cable or *Stereo Mix* needed.
- Windows alerts and anything else playing on the computer get in too: close or mute them first.
- It needs **Windows 10 version 2004** or later. Copy-protected videos may record as silence.
- If the input chosen in *Settings* is **Stereo Mix** (or similar), it records **everything** that plays, the other tracks included. When you record, the program offers to change it to *Computer audio*.
## Latency
- The sound card's delay is compensated automatically. If a take ends up early or late against the rest, adjust it in **Transport → Latency...**
- Right there, **Measure the latency automatically** works it out for you: connect an output to an input with a cable (or put the microphone in front of the speaker) and three short bursts play; the studio measures how long they take to come back and suggests the adjustment.
- In the same menu you choose the format of new takes: **WAV 32-bit float** (used by new projects: it never clips in the file even if the signal goes over 0 dB) or **WAV 24-bit** (a quarter smaller).
- Some effects need a little time to work (auto-tune, the harmonizer and some plugins). When playing back what you recorded, the studio compensates by itself and everything sounds in place. When monitoring live while recording you notice that small delay (about 30-40 ms with auto-tune); if it bothers you, remove the pedal while recording and put it back afterwards.
## Takes
- Drag them to move them (they snap to the beat; with **Shift** they move freely). With **Ctrl** you drag a copy. **Delete** removes the selected one.
- Drag an audio file onto a track to import it.
- Each take can last up to **2 hours**. Takes longer than 30 seconds are not loaded whole: they are **read from disk** as they play, so a long song uses little memory. Keep the project on a fast disk (SSD); if it cannot keep up, a piece is missing when listening and you are told, but the export comes out complete. It can be turned off in **Transport → Latency...**
## Editing takes
- **Trim**: drag the left or right edge of a take. What you trim is not deleted: drag the edge again to get it back. A MIDI take can be made as long as you like.
- **Split**: the **split tool**, **Alt+X** (splits the selected take at the cursor) or right-click → *Split here*.
- **Fades**: select the take and drag the small amber squares in its top corners. Right-click → *Fades* has ready-made fades, including very short ones to remove clicks at cuts.
- **Take volume**: right-click → *Take volume* (from +6 to -12 dB).
- **Stretch**: hold **Ctrl** and drag the right edge. The take gets longer or shorter without changing pitch.
- **Stretch or transpose**: right-click the take. The length is set as a percentage, in bars or by saying what tempo it was recorded at (to bring it to the song's), and the pitch in semitones and cents. Up to 10 % or 2-3 semitones is barely noticeable.
- **Strip silence**: right-click the take. It cuts it up and leaves only what sounds, each piece in its place. Move the level until the pieces you want are amber on the waveform; the margins keep the start and the tail of each sound. If there were other takes underneath, they do not play in the gaps either.
- The original is not touched: **Undo** brings it back. Stretching again starts from what is already stretched, so it is better to undo and do it in one go.
## Elastic audio: quantizing what was played
Right-click an audio take → **Elastic audio and quantize...**. It finds the hits (drums, a rhythm guitar, the syllables of a voice) and moves them in time without changing the pitch.
- **Quantize**: in **Grid**, choose the fastest note that is played and press **Quantize**. With **Strength** at 50-80 % it is corrected without sounding like a machine, and **Swing** delays the even eighth or sixteenth notes.
- **By hand**: drag one of the lines at the bottom (a hit) or the triangle of a marker. What is on both sides stretches in green or shrinks in orange. **Double-click** adds or removes a marker; **Shift** moves it without the grid.
- If it marks hits that are not there, lower the **Sensitivity**; if it misses any, raise it.
- **Keep the attacks** preserves the punch of the hits. Turn it off with long, tied sounds.
- **Split at the hits** cuts the take into parts without stretching anything.
- **Drums with several microphones**: group the takes first (**Ctrl+G**). Those that start and end together move in the same way and stay in phase.
- **Apply** saves a new take and can be undone. When you open the window again it starts from what was recorded, not from what was already stretched.
## Choosing the best take (comping)
Record the same phrase several times on top: the last one is what you hear, but the earlier ones are kept underneath. Where there are several, "N takes" appears.
- Right-click on the section → *Choose the take for this section* → choose the pass that went best: *Play in this section*, *Play across the whole loop* or *Play it whole*.
- This way you can keep the beginning of one pass and the end of another. The cuts have a very short fade so they cannot be heard.
- With many passes it is easier to see them separately: see *Take lanes*.
## Several takes at once
- **Ctrl+click** adds a take to the selection or removes it, on other tracks too. **Shift+click** selects every take from the last one to that one. **Esc** clears the selection.
- Drag one and they all move, keeping the distance between them; to other tracks too, if they all fit. Copy, cut, duplicate, delete and split act on all of them, and the right-click menu changes the volume of all of them.
- **Group** (**Ctrl+G**): from then on, selecting one selects the others. **Ctrl+Shift+G** releases them. Grouped takes show a chain link at the bottom left.
- Trimming, stretching and fades only change the take you click.
## Ripple: closing and opening gaps
With ripple on, what comes after moves closer or away by itself when you delete, move, trim, paste or duplicate. Choose it with the button next to the magnet or in **Edit**; **Ctrl+Alt+R** turns it on and off.
- **On the track**: what comes after moves on the tracks you touch, with their automation and their lanes.
- **On all tracks**: the other tracks, the markers and the master's automation move too, so nothing slips out of place.
- Tempo changes do not move, except when you delete a selected range with *On all tracks*, which removes that time from the song.
- The button stays lit while it is on: look at it before moving anything in a finished song.
## Take lanes
Each pass on its own row under the track. In the menu of the track or of a take: *Take lanes → Spread the takes into lanes*. What you hear does not change when you do it.
- **Choosing**: drag over a lane and that part starts to play. A click swaps the whole section under the mouse, between the cuts you already have. What is chosen is shown in colour; what does not play, in grey. Changes from one pass to another have a 10 ms crossfade.
- **Headphones**: hear that whole pass without touching what you chose. Press it again to hear what you chose.
- The lane's gear uses it whole, in the loop or in the selected range, renames it or removes it.
- **Keep what plays now as another lane** saves a version so you can try another and come back.
- Once the lanes are there, every pass you record adds its own.
- On the tracks of a group with linked editing (drums with several microphones), choosing on one chooses the same on all of them.
## Take pedals
To put effects on one piece without touching the rest of the track: right-click an audio take → *Take pedals...*. They come before the track's, and the take is marked **FX**.
- The tail of a reverb or an echo keeps playing when the take ends, for up to 20 seconds.
- If you split the take, the pieces share the pedals: changing one changes them all. *Give this piece its own pedals* separates it. When you copy it or move it to another track, it gets its own.
- MIDI takes do not have their own pedals, and these pedals' knobs cannot be automated.
## Loop
- Drag over the bar ruler (above the tracks) to mark the section that repeats. Drag the ends of the amber bar to adjust it. **L** or the **Loop** button turns it on and off; if no section is marked, it uses what you have selected or four bars from the cursor. Right-click the ruler to remove it or set the loop to the selected take.
- The same range is used to record only inside it or in loop takes (see *Recording a range or loop takes*). In the normal recording mode, recording runs straight through.
## Recording a range or loop takes
On the right of the bottom bar you choose what the record button does (also in **Transport → How to record**). Both modes use the range marked on the ruler.
- **Range only** (punch in/out): to fix a phrase. Mark the range, put the cursor a little before it and record: before and after it you hear what you already had, and only the range is replaced. If the cursor is past it, playback starts one bar before.
- **Loop takes**: the range repeats and every pass is kept as a take. When you stop, the last complete pass plays; the others are underneath and you choose them as in *Choosing the best take*.
- What is recorded beyond the edges is not lost: drag the edge of the take to bring it back.
## Markers
- **Insert** (or **Y**) adds a marker at the cursor, also while playing or recording. Right-click the ruler to add one where you click and name it.
- Clicking the flag moves the cursor exactly to it; double-click renames it. **Alt+←** and **Alt+→** jump from one to another. With the right button you can loop up to the next one.
## Listening in mono, dimming and checking phase
- **MONO** sums both sides on the speakers and **DIM** lowers them by 20 dB. They only change what you hear: not the mix, the meters or the export.
- The dot on the transport display is the **correlation**: on the right, all is well; towards the centre, very wide; on the left (red), some parts cancel out when heard in mono. Try inverting or aligning the track with **Channel utility**.
- The button with the wave and magnifying glass, next to **MONO**, opens the **master meters**. They measure what comes out after the master pedals and the main volume.
- **Spectrum**: in amber, what is playing now; in green, the average; in grey, the peaks. With the mouse over it you see the frequency, the note and the level. With the 4.5 dB per octave *slope*, a balanced mix looks almost flat.
- **Vectorscope**: a vertical line is mono; a wide cloud, stereo. If it leans flat towards the sides, there is phase cancellation. Below are the phase, the balance between both sides and the loudness.
## Buses and sends: groups and one reverb for all
A **bus** is a track without takes: it sums what other tracks send to it and applies its pedalboard, volume and pan. **Track → Bus** creates one.
- **A shared reverb**: create a bus, put a **Reverb** on it with *Mix* at 100 % and, on each track, press **BUS → Add send** and set how much it sends. They all sound in the same room and you use a single reverb.
- **A group**: in **BUS → Goes to** choose the bus on the drum tracks (or the vocals). The bus volume moves them all at once, and a compressor on it glues them.
- **PRE**: the send leaves before the track's volume. If you turn the track down, what it sends does not change.
- **Solo** on a bus lets you hear what reaches it; on a track, the track with its share of the reverb. Muting a track also silences its sends.
- A bus can go to another bus, but not in a circle. If a pedal delays the sound, the other paths wait the same amount and everything arrives together.
## Folders, groups and VCAs
Three ways to handle several tracks together. Select them first: **Ctrl+click** on their names, or **Shift+click** to select from one to another.
- **Folder**: tidies the tracks, and opens and closes with its triangle. Its volume, mute and solo control everything inside. In *Track → Folder*, or in a track's menu → *Folder*. To put tracks in or take them out, drag them.
- A folder does not sum the sound, so it has no pedals. To treat several tracks with the same effect, put them **inside a bus**: they will go out through it, and it folds too.
- **VCA**: a volume that controls tracks that can be anywhere, without changing their knobs or where they go. A track can be in a folder and also follow a VCA.
- **Group** (**Ctrl+G** with several tracks selected): moving the volume of one moves the others, keeping the difference, and mute and solo too. With linked editing, selecting a take selects the ones that go with it on the other tracks.
- In the track's menu → *Group* you choose what is linked, and **Groups on** turns them all off for a moment to move a single track. Tracks of the same group have a stripe of the same colour.
## Automation: controls that move by themselves
Use it to raise the vocal in the chorus, close a filter little by little or finish with a fade-out. You can automate volume, pan, mute, sends, pedal controls (also those of a VST3 plugin) and, on the master, the master volume and its pedals.
- **Write it by moving the controls**: turn on **Write** (**K** key), play and move the control. Whatever you do is recorded. While stopped, each move places a point at the cursor. Turn **Write** off when you finish.
- **Draw it**: the track's **A** button (or right-click the control) and choose the curve. It opens in its own lane below the track, and you can see several at once. Click: new point; drag: move it (with **Shift**, no grid); double-click: remove it; right-click: type its value, turn the curve off or delete it.
- **Curves and steps**: the line between two points is straight. Hold **Alt** and drag up or down between them to bend it. With the right button you choose **Straight**, **Curve** or **Step** (it holds its value and jumps on reaching the next point).
- **Final fade-out**: **Edit → Master automation** menu. Put a point where it starts to go down and another at the very bottom where it ends.
- With a curve on and **Write** off, the control follows it and cannot be moved by hand. To move it, turn the curve off.
- Points stay in their bar if you change the tempo, and they move with the song when you remove or insert time.
## Freezing a track
If the processor cannot keep up, track gear → **Freeze**: it renders how the track sounds with its instrument and pedals, and from then on plays that audio.
- Volume, pan, mute, solo and sends keep working. Takes and pedals cannot be changed until you **Unfreeze**, which brings everything back as it was.
- The frozen audio is saved in the project's *Audio* folder. If it is missing when you open the project, the track opens unfrozen.
## Mastering from the Studio
It opens the same **Mastering** panel in a window, without exporting first or touching what you have on that page.
- **The whole mix**: **Mastering** on the mixer's master channel, or **File → Master the mix**. It renders the song as when exporting. When you like it, save it with that window's export button.
- **One track**: the meter button on its channel, the track gear or **Track → Master the track**. **Put on the track** makes the result play. With *Keep its loudness*, it stays just as loud in the mix.
- A mastered track works like a frozen one: volume, pan and sends stay live, and **Unfreeze** takes it back to its takes and pedals. You can also undo it.
- The window works with what was there when you opened it. If you change the song afterwards, open it again.
- If the master pedalboard already has a limiter, remove it before mastering the mix: two in a row squash the sound.
## Tempo and time signature changes
- **Tap tempo**: press **Tap** (or **Shift+T**) along with the song, four times or more. It is set when you stop tapping.
- Right-click the ruler → **Change the tempo or time signature from bar N**. The change applies until the next one, and it is shown in amber on the ruler. The tempo in the bottom bar is the initial one: click to type it, or drag it up or down.
- The metronome, the grid and the piano roll follow the changes; the drum machine, only while you record it onto a track. There are no tempo ramps: it jumps at the start of the bar.
- **Tracks follow the tempo**: MIDI notes, markers, the loop and curves stay in their bar, and audio stretches or shrinks **without changing pitch**. The first time there is audio, the program asks you; you can change it in **Transport → When the tempo changes**.
- *Leave them* only moves the grid. Use it to find the tempo of a recording.
- Stretching always starts from the original take: changing the tempo many times does not damage it, and going back leaves it untouched. Far from the original tempo (more than about 20 %) you can hear it, mostly on drums and vocals.
- To leave a track out (ambience, an effect): gear → **This track's audio stretches with the tempo**.
- A frozen or mastered track goes back to its takes to follow the tempo; the program warns you first.
## Copy, cut and paste
- **Select a range**: drag over an empty area of a track (or with **Alt** over a take). Dragging up or down takes several tracks at once. **Ctrl+A** selects everything; **Ctrl+Shift+A**, the whole track; **Esc** clears the selection.
- **Copy** (Ctrl+C), **Cut** (Ctrl+X), **Paste** (Ctrl+V), **Duplicate** (Ctrl+D) and **Delete** (Del) are in the **Edit** menu, on the right-click menu and on the keyboard. With no range selected, they act on the selected take.
- **Paste** puts what you copied at the cursor (the white line), on the selected track, replacing whatever was there. The cursor then jumps to the end of what you pasted: press Ctrl+V again to repeat it after (a beat, a chorus…).
- In the same menu: remove the selected time on all tracks (closing the gap), insert silence (the size of the selection or one bar), set the loop to the selection, select the loop.
- Cuts have a 2 ms fade so they do not click.
- **Grid**: what the cursor snaps to when you click, and takes and ranges when dragging (bar, beat, half or quarter beat, or free). With **Shift** they move freely.
- Drag a take to **another track** to move it there. Its menu (right-click) also has: move to a track, **normalize** (peak to −1 dB) and **reverse** (backwards, for effects).

## MIDI tracks and piano roll
A **MIDI** track records the **notes** you play on the MIDI keyboard, not the sound: you can then correct them one by one and change instrument without playing again.
- **Track → MIDI track**, or choose *MIDI (notes)* as the input of an empty track. Each MIDI track has **its own sound**: its name is on the **piano button** in the header. Click it and choose the built-in synth, the built-in drums or any SFZ, SoundFont or plugin from the library (and its program or preset). *Open the plugin window* shows its controls.
- **Giving it a downloaded instrument**: what you install in *Library* shows up in that button, under *SFZ*, *SoundFont* or *VST3 plugins*. If you have many, use **Search by name in the browser**: type part of the name and double-click; you can try several in a row. You can also drag it from the browser (**F6**) onto the track.
- A *Virtual instrument* track is something else: it records what plays on the *Instruments* page **as audio**. If it is empty, its piano button turns it into MIDI so you can give it an instrument of its own.
- **Recording**: arm the track and record as usual. When you stop, what you played becomes notes (the sustain pedal lengthens the ones you release while it is down; the pitch wheel and modulation are stored too). The output delay is subtracted, because you react to what you hear.
- **Capture what was played** (keyboard button, on the bottom bar, or **Shift+R**): if you were playing without recording, the last thing you played becomes a take. With the song playing it lands in its place, and if you were repeating a loop there is one take per pass. With the song stopped it goes to the cursor, from the last pause longer than 8 seconds. It goes to the selected MIDI track or to a new one.
- **Writing without a keyboard**: double-click an empty area of the MIDI track to create an empty 4-bar take and open the **piano roll**. Also in the gear → *New empty MIDI take*.
- **Importing a .mid**: drag it onto the track or gear → *Import MIDI*. If it is drums (channel 10) and the track is empty, it switches to the built-in drums by itself.
- MIDI takes are moved, trimmed, split, copied and pasted like audio ones (only between MIDI tracks). *Note velocity* raises or lowers the velocity of the whole take. *Export to MIDI* saves it as a .mid for other programs.
- **Play on channel 10**: for General MIDI drums (a SoundFont with a drum kit).
- **SoundFont drum kit**: on a channel 10 track, the *Sound* menu lets you choose the kit (TR-808, for example), if the SoundFont has several.
- SFZ and SoundFont instruments chosen from *Sound* are level-matched automatically, so none gets buried.
## Several keyboards, external gear and separate outputs
Everything is in the MIDI track's gear menu.
- **MIDI input**: which keyboard plays on that track and on which channel. That way two people can record at once, each on their own. The on-screen keyboard always plays.
- **MIDI output**: the track plays a real synthesizer or drum machine, on the channel you choose. Its instrument goes silent, unless you check *Play its instrument too*.
- To hear that gear, connect it to an input of your interface. **Record it on an audio track before exporting**: otherwise it won't be in the file.
- **Instrument outputs**: shown for plugins that have several, such as drums. Send the kick, the snare or any sound to its own bus, with its pedals and its volume. In the plugin, assign each sound to its output.
- Whatever isn't connected is kept in the song and comes back by itself when you plug it in.
## Playing together with other programs (Ableton Link)
**LINK** button on the transport bar, or **Transport → Play with other programs**. It joins programs and devices on the same local network that have Link: same tempo and same bar.
- Turn it on in all of them. The number on the button tells how many others there are.
- When you press play, the song **waits for the start of the others' bar**. Meanwhile the play button blinks.
- If someone changes the tempo, the song follows by itself when it is stopped and has no audio or tempo changes. Otherwise the button turns red and you choose in its menu who sets the tempo.
- **Start and stop with the others**: it plays and stops when anyone does. It has to be on in the other program too.
- If they don't see each other, check that they are on the same network and that the Windows firewall lets AudioMasterTool through.
## Arpeggiator, chords and scale
MIDI track gear → **Arpeggiator, chords and scale** (also in its *Sound* menu). They work between the notes and the instrument, on what is recorded and on what you play. The notes in the takes don't change.
- **Scale**: moves each note to the nearest one in the scale, so there are no wrong notes.
- **Chords**: each key plays a chord. Those *from the scale* come out major, minor or diminished depending on the key. They can be inverted, strummed and given a bass note an octave below.
- **Arpeggiator**: plays the held notes one by one, in time with the song (or from the first key, if it is stopped). With **Hold on release** it goes on by itself until the next key or until you stop. The sustain pedal holds it too.
- Recording keeps what you play, not the arpeggio: you can change it afterwards. **Write into the notes** leaves what you hear in the takes, to edit it in the piano roll.
## Synthesizer with controls
MIDI track gear → *Sound* → **Synthesizer with controls**. It is for basses, 808s, leads, pads and risers, and it opens with its controls in view (also from the gear → *Synthesizer controls*).
- Start from a **sound** in the list and change it: three oscillators, sub and noise, unison, filter with its own envelope, an LFO that can follow the tempo, and glide.
- Every control can be **automated** and undone like those of the pedals.
- *Single note, legato* with some **Glide** slides from one note to the next when they overlap.
## The piano roll
Double-click a MIDI take (or **F2** with it selected). It opens below the tracks; the window button takes it out. On the left, the keyboard (click to hear the note) or, for drums, the name of each sound. The note you point at, add or move is marked there with its name; with the pencil and when dragging, next to the pointer too.
- **Add**: double-click an empty spot, or turn on the **Pencil** (**P** key) and click; dragging lengthens it.
- **Delete**: double-click the note, or **Del** with notes selected.
- **Move**: drag the note (up and down changes the pitch); with **Ctrl**, it is copied. **Lengthen**: drag its right edge. With **Shift**, without the grid. At the edge, the view scrolls by itself.
- **Copies**: changing the notes of a take does not change those of its copies. With the editor open, clicking another MIDI take shows its notes.
- **Select**: click; **Shift+click** to add; drag over an empty spot to select with a box; **Ctrl+A** everything.
- **Velocity**: in the strip at the bottom, drag each note's stick (if it is selected, all the selected ones change). The *Velocity* slider at the top does it too.
- **Below**: swaps the strip at the bottom for the **pitch bend** or a **controller** (modulation, expression, pedal…). Click adds a point, dragging moves it and double-click removes it. With the **Pencil** you draw freehand. Drag its top edge to give it more room.
- **Pitch bend**: it belongs to each note, and it is shown as a line over it. Right-click the selected notes: slide in from below or above, fall at the end or vibrato. In the lane, values go in half semitones; with **Alt**, freely.
- **Quantize** (**Q** key): moves the notes to the **Grid** (1/4, 1/8, 1/16, triplets…). At 50 % it moves them halfway, so it does not sound robotic.
- **Transpose**: **↑ / ↓** one semitone, with **Shift** one octave. **← / →** move one grid step.
- **Ctrl+C / Ctrl+V / Ctrl+D**: copy, paste at the cursor and duplicate after. **Ctrl+Z / Ctrl+Y** undo in the studio. **Space**: listen from the start of the take.
- **Ctrl+wheel** zooms in and out (over the bar ruler, the **wheel** alone); **Alt+wheel** changes the row height; **0** shows the whole take. The bars at the bottom and on the right scroll the view too. The shaded part is outside the section that plays; if you put a note there, the take gets longer in whole bars so that it is heard.
- Each change is saved into the take when you release the mouse; the .mid file is written when you save the project.

## Undo
- **Ctrl+Z** undoes and **Ctrl+Y** (or Ctrl+Shift+Z) redoes, also with the arrow buttons. Hover over them to see what will be undone.
- You can undo what changes tracks and takes: recording, importing, moving, deleting, splitting, trimming, fades, take volume, choosing a take, adding, removing or moving tracks. Also the controls: volume, pan, mute, solo, sends, pedals (adding, removing, moving, switching and their settings), automation and tempo. What you touch in a VST3 plugin's own window is not undone.
- Up to 100 steps; when you close or open another project the history starts again.
## Master and final volume
- In the mixer, click the **Master** effects to open the pedalboard for the whole mix. Choose a *Master* preset (gentle, punchy, podcast or limiter only): they all end with a **limiter**, which raises the volume without going over -1 dB.
- While playing, the display shows the **loudness** in LUFS (over the last 3 seconds and the average since you pressed play) and the peak. Music platforms turn down songs louder than about -14 LUFS.
## Export
- Mixes everything down to 24-bit **WAV**, **FLAC** or 320 kbps **MP3** in *Documents\AudioMasterTool\Exportaciones*.
- **Bit depth and sample rate**: the WAV can be **16-bit** (CD; with dither, so rounding does not dirty the sound), **24-bit** or **32-bit float** (to keep working in another program without losing anything). The **sample rate** can be the project's or 44.1, 48 or 96 kHz (converted with a studio-quality filter, without aliasing).
- **Separate tracks (stems)**: every track that plays (not muted ones) to its own 32-bit WAV, in a new folder in *Exportaciones*. They all start at 0 and have the same length, so they line up in any other program. *Without the master* they keep their pedals, volume and pan; *with the master*, they also go through the master pedalboard and volume. Whatever goes out through a bus is in the bus file, together with the rest of the group: that way the files add up to the mix. Solos are ignored.
- In the export menu, **File volume**: *As it is*, or adjusted to **-14 LUFS** (Spotify, YouTube), **-16 LUFS** (Apple Music, podcasts) or **-23 LUFS** (TV and radio). The program measures the mix, adjusts the volume and limits the peaks to -1 dB; when it finishes it tells you the loudness it reached.
## Keys
These are **Studio One**'s. You can use another program's or change them one by one in **View → Keyboard shortcuts** (see the *Keyboard shortcuts* topic).
- **Space**: play or stop. **Ctrl+Space** (or the asterisk on the numeric keypad): record or stop. **,** or **Home**: go to the start. **Num /** or **L**: loop. **Shift+P**: loop the selection. **C**: metronome. **Shift+T**: tap tempo. **Shift+R**: capture what was played. **Insert**: marker. **Alt+← / Alt+→**: previous and next marker. **← / →**: the cursor, one grid step at a time.
- **1** to **5**: tools. **N**: magnet. **D** or **Ctrl+D**: duplicate. **Alt+X**: split. **Del**: delete. **Ctrl+C / X / V**: copy, cut and paste. **Ctrl+G / Ctrl+Shift+G**: group and ungroup. **Ctrl+Alt+R**: ripple. **Ctrl+Z / Ctrl+Y**: undo and redo.
- **T**: add a track. **M**, **S**, **R**, **U**: mute, solo, arm and monitor the selected track. **A**: its automation. **K**: write automation. **↑ / ↓**: track above or below. **Ctrl+↓ / Ctrl+↑**: taller or shorter track.
- **F2**: notes. **F3**: mixer. **F11**: pedalboard. **F5**: browser. **F6** to **F9**: its four parts. **E / W**: zoom in and out. **Alt+Z**: the whole song. **Shift+S**: zoom to the selection.
- **Ctrl+S**: save. **Ctrl+Shift+S**: save as. **Ctrl+N / Ctrl+O**: new project or open. **Ctrl+Shift+O**: import. **Ctrl+E**: export.

# Pedalboard and effects
Each studio track has its pedalboard: a row of pedals the sound goes through, from left to right.
## How to use it
- **Pedal**: adds an effect at the end. **Presets**: loads a complete pedalboard (guitar, bass, vocals, keyboards) or saves yours in *My presets*. **Easy voice**: the vocal assistant (see the topic *Vocals: tuning and effects*).
- The **footswitch** at the bottom of each pedal turns it on or off (the red light shows it is on). You can do it while the song plays: it switches with a short fade and, if the pedal delays the sound (limiter, auto-tune, some plugins), when off it keeps the same delay so nothing slips out of place.
- The arrows move the pedal left or right; the X removes it.
- **Double-click** a knob to return it to its initial value. Drag while holding **Ctrl** to move it very slowly. Drop-down lists (key, scale…) are chosen from the list. **Right-click**: type the exact value (for example “-3.5” or “2.5k”). It can also show the control's automation. A control whose name is in amber is being moved by a curve.
- You can also add VST3 effect plugins from the library; **Interface** opens their window. If the plugin has a sidechain input, its pedal shows **Trigger track**.
## The built-in effects
- **Noise gate**: silences what is below the threshold (background noise between phrases).
- **Compressor**: evens out the volume by lowering the peaks. Threshold (where it starts acting), ratio (how much it lowers), attack, release and make-up gain. **Knee** brings it in gradually, **Listen from** keeps the kick from ruling and **Mix** adds the uncompressed sound (parallel compression).
- **Multiband compressor**: splits the sound into lows, mids and highs and compresses each zone on its own.
- **Limiter**: lets nothing through above the ceiling (for example -1 dB). It goes at the end of the master.
- **Sidechain**: turns this track down when another one plays (see below).
- **Channel utility**: gain, phase inversion for each side, side swap, stereo width, mono lows and a delay of up to 100 ms to align microphones. The **correlation** meter goes from -1 to +1: below 0, part of the sound is lost in mono.
- **Saturation**: warmth and body without losing lows or highs, for drums, bass, vocals or the mix. Three characters (tape, tube and transistor), **Keep below** so the low end stays clean and **Match volume** to compare fairly.
- **Clipper**: cuts the peaks that go over the ceiling, and no sample comes out above it. It gains volume without the pumping of a limiter. The meter says how many dB it is taking off.
- **Overdrive, Distortion and Fuzz**: guitar pedals, from less to more saturation. Drive or gain, tone and level.
- **Amplifier**: simulates a guitar amp with its cabinet (bass, mids, treble and master).
- **Equalizer**: bass, mids (with their frequency), treble and output.
- **Parametric EQ**: the studio equalizer. High-pass and low-pass (12, 24 or 48 dB/oct), low and high shelves and four bells with frequency, gain and Q. Its response is that of an analog equalizer in the highs too. **Curve** opens a window with the curve over the spectrum of what is playing: drag the points, the wheel changes the Q and double-click sets the band back to zero.
- **Treble filter**: fine control of the top end. **Cut** from 6 to 48 dB/oct at the frequency you choose, with an optional **Peak** just before it, and **Brightness** from -12 to +12 dB in tenths. **Hear removed** plays only what the filter takes away: if you hear music instead of hiss, you are removing too much.
- **Dynamic EQ**: two bands that only act when their zone is loud. Removes a resonance or harshness that comes and goes, without dulling the rest.
- **Mid/side EQ**: equalizes the centre (vocal, bass, kick) and the sides (backing vocals, wide guitars, reverb) separately.
- **Wah**: automatic (it follows how hard you play) or manual (pedal position).
- **Chorus, Flanger and Phaser**: modulation effects that add width and movement.
- **Tremolo**: raises and lowers the volume rhythmically.
- **Delay**: repeats (time, amount, tone, mix and ping-pong between speakers).
- **Reverb**: room ambience (size, brightness, width and mix).
- **Tempo sync**: the delay, tremolo, chorus, flanger and phaser can follow the song. Choose a note value (1/8, dotted 1/8, 1/4...) and they follow tempo changes.
- The reverb has **Pre-delay**, **Decay time** in seconds and **Low cut**. **Effect only** (also in the delay) is for placing it on a bus and sending several tracks to it.
- **Convolution reverb**: sounds like a particular place from its **impulse response** (IR). It includes six computed spaces (from a room to a cathedral, a plate and a spring) and **Open...** loads your own in WAV, AIFF, FLAC or Ogg, up to 12 seconds long. **Size** stretches it and **Decay time** shortens it. It does not delay the sound.
- **Cabinet (IR)**: the speaker and microphone of a guitar or a bass. It includes five computed ones and **Open...** loads any cabinet IR in WAV. Place it after the **Amplifier** and turn off that pedal's *Cabinet*.
- A response's file is not copied into the project: if you move it, the pedal warns you and the sound goes through without it. *Share* does put it in the zip.
- **Auto-tune**, **Harmonizer**, **De-esser** and **Doubler**: for vocals, explained in the next topic.
- **Ring modulator**: multiplies the sound by a tone; with low frequencies it gives the robot voice, and with high ones metallic or otherworldly sounds. **Movement** makes the frequency rise and fall slowly.
- **Lo-fi**: lowers the quality on purpose (**Bits** and **Sample rate**): telephone, walkie-talkie or old video game.
## Sidechain: making one track leave room for another
1. On the track that has to go down (the bass, the pad, the music), add **Sidechain** at the end of its pedalboard, or load a *Sidechain* preset.
2. In **Trigger track** choose who it follows: the kick, the drums or the vocals.
3. Play and lower the **Threshold** until the **Reduction** meter moves with every hit. **Ratio** and **Max. reduction** decide how far it goes down; **Release**, how long it takes to come back.
- If the kick is on the same track as the rest of the drums, set **Key: up to** to about 150 Hz: the pedal will only react to the kick. **Hear key** lets you listen to what it listens to.
- The trigger track is taken after its pedals and before its volume: if you mute it, it still triggers. That way you can use a kick nobody hears just to drive the pumping.
- **In a VST3 plugin** (a compressor, a gate, a vocoder): choose the track in its pedal's **Trigger track**. In the plugin's window, turn on its external sidechain if it has that option.
- Two tracks cannot trigger each other. On the master and in the audio editor the pedal follows its own signal.

# Vocals: tuning and effects
After recording the vocals you can tune them, give them a robotic effect, add backing vocals or get them ready for a podcast. Since recording is dry, everything can be changed afterwards without singing again.
## Easy mode: the "Easy voice" assistant
Select the vocal track and press **Easy voice** on its pedalboard:
- **1. Style**: more than 30, in sections. **Tuning** (from natural to the Cher and trap effect), **Harmonies** (backing vocals in thirds or fifths, low octave, heavenly choir, double-tracked voice), **Ambience** (room, ballad, echo, slapback, canyon echo, stadium, cathedral), **Character** (old radio, telephone, megaphone, walkie-talkie, raspy voice, podcast, announcer, whisper) and **Specials** (chipmunk, child, giant, monster, robot, alien, ghost, underwater, 8-bit). Hold Alt over a card to read what it does.
- **2. Key**: if you know the song's key, choose it; if not, press **Detect it in my take** (it listens to what you recorded and suggests the most likely one) or leave **I don't know**, which corrects to the nearest note regardless of the scale.
- **3. How noticeable**: each style has its starting point; if you move the slider towards *Soft* the voice is corrected slowly and not completely (it sounds natural), and towards *Robotic* it jumps from note to note (the Cher effect). Also choose whether your voice is low, medium or high: with a very low voice choose *Low* or the correction will fail on some notes.
- **To make the Cher effect more obvious**, give the key (or detect it): with *I don't know* the voice jumps between semitones; with the song's scale the jumps are bigger and more marked.
- Changes are heard right away: press play. **Go back to how it was** undoes. Afterwards you can fine-tune each pedal on the pedalboard.
## Auto-tune (advanced mode)
- **Key** and **Scale**: the notes the voice is pulled to. With *Chromatic* any note goes (useful if you do not know the key). With the right scale the voice never lands on a note that does not fit.
- **Speed**: how long it takes to pull the voice to the note. **0 ms** = instant jump (Cher / robot effect). 10-30 ms = obvious pop tuning. 50-150 ms = natural: lets vibrato and ornaments through.
- **Strength**: how much correction is applied (100 % = all of it).
- **Transpose**: raises or lowers the voice in semitones (12 = one octave).
- **Formant**: changes the timbre without changing the note: up sounds more childlike, down deeper and darker.
- **Voice type**: low, medium or high. It helps detect the note correctly and reduces the delay with high voices.
- It works with a single voice (or an instrument playing one note at a time). With chords or several voices at once it cannot know which note to correct.
## Manual tuning
To correct only what you want, note by note: right-click the take → **Manual tuning...**
- Each sung note appears as a bar over the semitones (on the left, the name of each note). **Green**: in tune; **amber**: slightly off; **orange**: out of tune. The white line is the pitch as it was sung (with the changes).
- **Drag** a note up or down: it lands on an exact semitone (with **Shift**, free). **Double-click**: to the nearest semitone. **Ctrl+click**: pick several; **Ctrl+A**: all. **Arrows**: one semitone (with Shift, 10 cents).
- **Tune all** takes each note (or the chosen ones) to its semitone. **Flatten vibrato** removes the vibrato and drift (0 % as sung, 100 % straight). **As sung** removes the changes. **Ctrl+Z** undoes the last change in the editor.
- **Apply** creates a new tuned take and puts it on the track; the original audio is not touched and it can be undone in the studio. **Apply and listen** also plays it. If you open the tuned take again, the notes appear with the changes you made.
- It keeps the timbre and the length. Like auto-tune, it works with a single voice or an instrument playing one note at a time.
## Harmonizer
Adds a second voice that sings along with you at an interval within the scale (for example a third above).
- **Key** and **Scale**: so the second voice follows the song's notes.
- **Interval**: 3rd, 4th, 5th, 6th or octave, up or down.
- **Harmony**: volume of the second voice. **Original voice**: volume of yours. **Width**: moves the harmony slightly to one side.
## De-esser
Softens the "s" and "sh" sounds that are too loud, without touching the rest of the voice.
- **Frequency**: where it starts acting (5-8 kHz usually works). **Threshold**: from what level it acts. **Reduction**: the most it can bring them down.
- **Listen to s's**: lets you hear only what is being reduced, to adjust it; turn it off when you finish.
## Doubler
Simulates the same phrase recorded twice, one on each side: a wider, thicker voice.
- **Spread**: the small delay between the copies. **Variation**: how much they vary in pitch and timing. **Mix** and **Width**.
## Sing with lyrics: an AI voice
Write a melody on a MIDI track, add the lyrics and the **CHiAKi** voice sings it on your computer. The result is a normal audio take, ready to mix.
- **The first time**: right-click a MIDI take → **Sing with lyrics...** → **Download the voice**. It is about 450 MB, it comes from its official page, and you are asked to accept its terms first. If you already have the *Chiaki.zip* file of the same version, use **Install from a zip...**.
- **The lyrics**: each syllable goes on one note, in order. As you type, the right side shows what is sung on each note and, below, whether there are too many or too few syllables.
- **"_"** holds the syllable over the next note (*moon_*). **"~"** joins two words on one note (*the~end*). In Spanish, **"-"** forces a split (*su-a-ve*, three notes).
- **Language**: Spanish from Spain, Latin American Spanish or English. To fix a pronunciation, write the word as it sounds or the syllable with its phonemes in square brackets: *[en/l en/ah en/v]*.
- **Pitch**: moves it up or down by whole octaves. Its comfortable range is C3 to G5.
- **Expression** is the vibrato and the slides; **Air** makes it more whispered; **Power**, softer or with more drive; **Character**, more childlike or deeper. **Draft** sings faster and worse, for trying things out.
- **Changing it**: right-click the sung take → **Change the lyrics and sing again...**. It brings back the lyrics and the settings, and the new take replaces the old one (you can undo it).
- If the song starts singing at the very first instant, the consonants before the first note don't fit: leave an empty bar in front.
- It sings better in English than in Spanish: its author warns that Spanish may have some inaccurate pronunciation.
- **When you publish** a song with it, also if you sell it, give the credit: *Vocal: CHiAKi (DiffSinger)*. The full terms are under the **Terms of use** button.
## AI music: from scratch, from your tracks or from a file
An AI model (**ACE-Step 1.5**) makes new music from a description, or plays your tracks or an audio file again with another sound. It runs on your graphics card: nothing is sent to the Internet. It is in the **Studio**, menu **Track** → **AI music...**.
- **The first time** the model has to be downloaded: 6.2 GB for the normal one and 10.7 GB for the big one (**XL**), plus 59 MB for the engine. If it is interrupted or you cancel, next time it continues where it left off.
- **What you need**: Windows and a graphics card with Vulkan (AMD, NVIDIA or Intel). With 8 GB of memory, the normal model; the big one asks for 16 GB and is a tight fit.
- **How it should sound**: describe it in English and in detail: genre, instruments, room and character (*electro swing with a live brass section, upright piano, small club room*). There is no need to give the tempo: the program already does.
- **Based on → From scratch**: only the description counts. You choose the length, the key and where it goes. **At the song's tempo** asks for your tempo and lasts whole bars. It works with an empty song.
- **Based on → An audio file**: choose one with **Browse...** or drop it on the window; the list shows the others in that folder. **From** and **Length** set which part is used. The file is not changed. **Fit to the song's tempo** finds its beats and moves them to yours; without it, the take keeps the file's tempo.
- **Based on → The tracks**: the whole song or the loop passage, from 10 seconds to 10 minutes. Start with 30 or 60 seconds: it takes less time and you soon see whether it works.
- **Based on → Redo a part of the take**: it appears if an audio take is selected (or right-click it → **Redo a part with AI...**). The model redoes only that part and respects what surrounds it. The new takes go on top, on the same track: to hear another, right-click → *Choose the take for this section*. The take has to last 10 seconds or more.
- **Lyrics**: type them and choose their language, and the model sings them. Parts are marked with *[verse]*, *[chorus]* or *[bridge]* on their own line. Say in the description which voice you want (*warm female vocal*). Empty, the music is instrumental.
- **Takes**: each one comes out different, because the model starts from chance. Make several and keep the best.
- **Likeness**: higher, it follows the original more closely; lower, it takes more liberties. **Melody**: how much of the original sound remains; raise it a little if the melody gets lost.
- **When it finishes**, each take is on a new track (*IA*, *IA (take 2)*...), in its place, and the first one sounds. If it came from your tracks, it is at their same volume and they are muted, with nothing else changed. To hear another take, unmute it and mute the first one.
- If it says that **it does not fit in the memory** of the card, choose a shorter passage or the normal model, and close games and other programs that use it.
- **When you publish**: you can use and sell the result. YouTube asks you to state that the video contains AI-made audio.
## Tips
- Recommended order: gate → auto-tune → equalizer → de-esser → compressor → doubler or harmonizer → delay → reverb.
- If the voice sounds metallic with auto-tune, raise the speed (more natural), lower the strength or check the key.
- Record with headphones and without room reverb: the correction works better with a clean voice.

# Drum machine
Program drum beats and use them to practise or in the studio.
## Grid
- Click a step = normal hit; more clicks = accent, soft, nothing. Right-click (or Ctrl) clears it. Dragging paints or clears several.
- On each lane: ▶ plays it, **M** mutes it, **S** solos it, the bar sets its volume. Click the name to change the sound, the MIDI note, the pan or the name.
## Patterns and beats
- 16 patterns (A–P), each with its own time signature (for example 7/8 or 5/4), steps per beat, number of bars and **swing** (50 % straight, 66 % is the shuffle).
- **Beats** loads one of the 42 factory beats with its tempo: rock, pop, funk, blues, swing, hip hop, trap, reggaeton, house, bossa nova, cumbia, flamenco rumba, waltz and many more.
- If you change pattern while it is playing, the change happens when the current pattern ends.
## Song
In **Song** mode a sequence of blocks plays (pattern × repeats). Click a block to change it.
## Sound
The built-in synthesized kit (acoustic, 808 or 909) or any instrument from the library (SFZ, SoundFont or VST3). If a kit uses other notes, change them in each lane's menu. If it is an SFZ with controls (microphones, room...), the **Controls** button opens them.
## Your own samples
- Drag an audio file onto a lane, or click its name → *Load your own sample*. WAV, AIFF, FLAC, Ogg and MP3 work, up to 30 seconds long. Below the last lane a new one is created, and with several files at once each goes to its own lane.
- A lane with a sample shows a small waveform next to its name and plays it even if an instrument is chosen. *Remove the sample*, or choosing a sound from the kit, removes it.
- The beat remembers where the file is, not a copy. If you move or delete it, the small waveform turns red and the kit plays.
## With the studio
- Each has its own player and tempo: the studio's **Play** does not start the drum machine, or the other way round.
- To record it, create a *Drum machine* track in the studio, arm it and record: only then does it play along, at the studio's tempo. Or use **To the studio**, which adds the beat as a new track.
## Files
**File** saves and opens beats. **Export** produces WAV or MIDI. **Space** plays or stops.

# Scores
Write, listen to and print scores with staff, tablature, drums and chord symbols.
## Parts
Each part has its notation (staff, tablature or percussion), clef, tuning, transposition and instrument (the built-in sound or any from the library). Volume, **M** (mute) and **S** (solo).
## Writing
- **Write** button (or **N** key) and click on the staff to place the note with the chosen note value.
- Keyboard: **A–G** notes (Shift+letter adds it to the chord), **1–7** note values (5 = quarter note, 7 = whole note), **.** dot, **Ctrl+3** triplet, **0** rest, **↑↓** semitone, **Ctrl+↑↓** octave, **J** enharmonic, **+** tie, **V** changes voice, **Del** deletes, **←→** move, **Ctrl+Z / Ctrl+Y** undo and redo, **Space** play.
- **Tablature**: the digits are frets (1 and 2 in a row = fret 12), **Shift+↑↓** chooses the string, **Alt+↑↓** moves the note to another string.
- **Drums**: B bass drum, S snare, H hi-hat, O open hi-hat, C crash, R ride, T/M/L toms, F floor tom (Shift = at the same time).
## With a MIDI keyboard
**MIDI step entry** writes each note or chord you play. **Record** records what you play into the part at the cursor with a one-bar count-in and snaps it to the grid.
## Files
Saves as MusicXML (MuseScore opens it); opens MusicXML, .mxl and MIDI. **Export** to PDF, MusicXML, MIDI, WAV or **To the studio**.
## Transcribing a recording with AI
- *Import → Transcribe a recording with AI*: choose an audio or video file.
- It detects the **tempo**, the **beats per bar**, where the **first beat** of the first bar falls and the likely **key**; the panel says whether the time signature is reliable or worth checking. If the bar lines are not where they should be, move **First beat** (it reaches a whole bar). In the panel you choose the instrument (two-handed piano, guitar, bass, voice or melody), the sensitivity, the tempo (with /2 and x2 if it comes out double or half), the time signature and the key signature. With the detected tempo (or its double or half), the notes follow the real beats of the recording: even if it speeds up or slows down (a live take without a click), each note lands in its bar. 6/8, 9/8 and 12/8 are chosen by hand: the tempo switches to quarter notes by itself.
- What sounds at once is written in **two voices** per staff (a melody over a held chord, for example), and the piano is divided between the hands by what each one can reach. With more than two lines at once, the longest notes are shortened.
- Then: **new score**, **add the parts to the current one** or **save an unquantized MIDI** for another program.
- It works best with a single instrument: if the song has several, separate it first in **Stem separator**. Quieter ghost notes an octave (or an octave and a fifth) above another and notes cut into pieces are fixed automatically with **Remove ghost harmonics and join split notes** (on). If extra notes still appear, lower the sensitivity.
## Transcribing the separated stems
- In **Stem separator**, check the stems you want and press **Checked ones to score**. A panel opens with one row per stem: whether it goes in, its instrument and its sensitivity. The tempo, first beat, time signature and key signature are shared by all of them, so the parts line up bar by bar.
- Each stem becomes a part of the same score (up to 16). *To score...* on a single stem transcribes only that one, with the usual panel (for drums, with the stems panel). **Save unquantized MIDI** saves a .mid with one track per stem.
- **Drums** come out on a percussion staff with bass drum, snare, closed and open hi-hat and cymbals (crash). Toms and ride are not recognised yet. When the snare and hi-hat sound together, a hi-hat that was not there is sometimes written: check it by ear. If hits are missing, raise the sensitivity; if there are too many, lower it.

# Practice
To play along with a song: slower, in another key or repeating a section.
- Open a song with the button or by dragging it onto the page (WAV, MP3, FLAC, OGG, M4A and the audio of videos). Up to 20 minutes.
- **Tempo** from 25 to 200 % without changing the pitch. **Pitch** from −12 to +12 semitones (and ±50 cents to tune to an out-of-tune recording) without changing the tempo.
- **A-B loop**: drag over the waveform, or press **[** and **]** while it plays. **Raise the tempo on each pass** starts slow and speeds up by itself up to 100 %.
- Click the waveform to go to that point.
- **Save**: WAV with the chosen tempo and pitch (the whole song or just the A-B section) or as a new studio track.
## Keys
**Space** play, **←→** 5 seconds, **↑↓** tempo ±5 %, **+ / -** semitone, **L** loop, **Home** to the start (or to A).

# Analyze
Gets the **tempo**, **time signature**, **key**, **tuning**, **chords** and **loudness** of a song, and plays it with the chords on screen so you can play along.
- Open a song with the button or by dragging it onto the page (WAV, MP3, FLAC, OGG, M4A and the audio of videos). The analysis takes a few seconds and runs on your computer.
- **Timeline**: numbered bars, the chords and the waveform. Click to go to that point; **Ctrl + wheel** or the **− +** buttons zoom in and out.
- **Playing now**: the chord at this moment, the next one (and how long until it comes) and which bar and beat you are on.
- **Chord sheet**: the chords by bar, as text you can select and copy. The dot (**.**) means the same chord continues.
## Tempo and time signature
- If the analysis counts twice as many beats as you feel, press **×½**; if it counts half, **×2**. The chords are rearranged.
- The time signature (4/4 or 3/4) is worked out from where the chords change and where the strong beats fall. If the "1" is shifted, move it with **◀ ▶**; the **3/4 / 4/4** button changes the time signature.
## Chords
- **Basic**: major and minor only; the most reliable. **With sevenths**: also 7, maj7, m7, sus4, diminished and inversions (C/E: C with E in the bass).
- **Notation**: C D E or Do Re Mi. Flats or sharps follow the key (in F major you get Bb, not A#).
- The chords are worked out by listening to the notes sounding on each beat; with heavy distortion, very loud vocals or unusual harmonies it can get them wrong. Use them as a starting point and check by ear.
## Transpose, speed and tuning
- **Transpose − +** moves the chords up or down one semitone at a time. With **The audio too** checked, the song changes key at the same time (to sing it in another key).
- **Speed**: slower without changing the pitch, to work out the changes.
- **Tuning**: how many hertz the recording's A is at. If it is not 440, tune your instrument to that value in the **Tuner** or check **Tune to A 440** to correct the recording.
- **Capo**: if the chords are awkward on guitar, it suggests the capo position (up to fret 5) that gives the most easy shapes, and how they are played with it.
## Loudness
- **LUFS**: integrated loudness, the measure used by Spotify or YouTube (platforms usually normalize to about −14 LUFS). **True peak** (dBTP): the peak between samples; above −1 it may distort when converted to MP3 or AAC. **LRA**: how much it varies between the quiet and loud parts.
## Export
- **Chord sheet (.txt)** with the key, tempo, time signature and capo, **chords with times (.lab)** for other programs, or **copy** the sheet.
- **Take the chords to Scores**: creates a score with the chord symbols and the chords played by a piano and a bass, to hear it, print it or keep writing on it.
- **Open the song in Practice** to loop a section.
## Keys
**Space** play, **←→** 5 seconds, **+ / −** transpose, **T** chord sheet / timeline, **Home** to the start, **Ctrl+O** open.

# Mastering
Gets a mix ready to release: final loudness, tone, dynamics and stereo image, always comparing with the original.
- Open the mix (WAV, FLAC, MP3, M4A…) with the button or by dragging it. From the **Studio** it opens for the song or for one track (see *Studio → Mastering from the Studio*). Best is a mix without a limiter on the bus and with peaks below 0 dB.
- **Style**: starting settings (Transparent, Pop / rock, Electronic, Hip hop, Acoustic, Classical, Voice / podcast). Afterwards you can move any knob; changes are applied by themselves in a few seconds.
- **Final loudness**: the integrated loudness it will reach (LUFS). Streaming platforms usually turn down anything above about −14 LUFS, so going higher does not make it louder there, only more squashed.
- **Ceiling**: the maximum true peak, measured between samples as in BS.1770. −1 dBTP is recommended so it does not distort when converted to MP3 or AAC.
## The chain, in order
- **High-pass**: removes sub-bass you cannot hear but that uses up volume.
- **Low, Mud, Presence and Air**: gentle equalization (±6 dB) at 90 Hz, 300 Hz, 3 kHz and 12 kHz.
- **Match a reference**: choose a song that sounds the way you want; the average spectrum of both is compared and the tone of yours is corrected (up to ±6 dB, without changing the volume). **Match** says how much.
- **Multiband**: one compressor for the lows, another for the mids and another for the highs. They only act on what sticks out in each range.
- **Glue**: slow compressor on the whole mix; it binds it together and gives it punch.
- **Warmth**: soft tape-style saturation.
- **Clipping**: trims the tip of the hits before the limiter. For a loud master, 3 to 6 dB of clipping keep the limiter from squashing the whole mix.
- **Width** and **Mono bass**: stereo image, and lows to the centre below the chosen frequency.
- **Limiter** (always last): raises the volume to the requested loudness without going over the ceiling, also watching the peaks between samples.
## Advanced mode
For those who know about mastering. The **Advanced** button replaces the simple knobs with the full panel:
- **High-pass** with a 12 or 24 dB/oct slope and a 4-band **parametric equalizer** (bell or shelves; frequency, gain and Q).
- **Multiband**: the two crossovers (4th-order Linkwitz-Riley) and, per band, threshold (fixed or automatic), ratio, attack, release, knee, gain and **stereo width**.
- **Bus compressor**: the same parameters plus a **sidechain filter** so the kick drum does not make it pump.
- **Saturation** (drive and mix), **width** and **mono bass**.
- **Limiter**: clipping before it, lookahead, release (0 = automatic), exact loudness and ceiling.
- **Start from simple mode** copies what simple mode does, with the thresholds it worked out for this song. Below each compressor you can see how much it has reduced and the automatic threshold.
- **Save / Load preset**: your settings in *.amtmaster* files (in *Documents\AudioMasterTool\Presets de máster*), also for batches.

## Comparing
- **Original / Mastered** (or the **A** key) switches instantly without losing your place.
- With **Match volume when comparing**, both play equally loud: that way you compare the sound and not the volume (louder always seems better).
- **Before and after**: loudness, true peak, loudness range (LRA) and PLR (peak minus loudness: how much room is left for the hits). Below, how hard the limiter is working. If it works a lot, a warning appears: lower the final loudness.
## Export and batches
- **Export**: 24-bit WAV, 16-bit WAV with dither (for CD), 24-bit FLAC or 320 kbps MP3 (with FFmpeg). It is saved in *Documents\AudioMasterTool\Masterizados*.
- **Batch...**: choose several songs and they are all mastered with the same settings, each to the same loudness (and, if there is a reference, each matched to it). They go into a new folder inside *Masterizados*; when it finishes you see the loudness and peak of each one.
## Keys
**Space** play, **A** original / mastered, **←→** 5 seconds, **Home** to the start, **Ctrl+O** open.

# Audio editor
To edit a single file (a take, a podcast, a phone recording…) without opening the studio: cut and paste, volume, tempo, pitch, speed and effects.
- Open it with the button or by dragging it (WAV, FLAC, MP3, M4A, videos…). If it is not WAV, FLAC or MP3, save it with **Save as...**.
- **Select**: drag over the waveform. **Shift+click** extends the selection, **double-click** selects everything and a single click just moves the **cursor** (where playback starts and where pasting goes).
- **Zooming in**: **Ctrl+wheel** (or **+ / -**) zooms in and out around the mouse, the wheel alone scrolls, **All** shows the whole file and **Sel.** fits the view to the selection. Very close up you can see the samples one by one.
## Editing
- **Cut, Copy and Paste**: what you paste replaces the selection or goes in at the cursor, and stays selected. You can paste between different files (if the sample rate does not match, it is converted).
- **Delete** removes the selection and joins what is on either side. **Trim** keeps only the selection. **Silence** silences it without changing the length.
- **Fade in / out**: across the selection. In **More... → Fade curve** you choose linear, equal power (the most natural) or logarithmic.
- **Normalize...**: **peak** (the highest point reaches the value, for example −1 dBFS) or **loudness** (what you hear reaches the requested LUFS, with a true-peak limiter at −1 dBTP). With no selection, it applies to everything.
- **More...**: volume in dB, reverse, invert polarity, remove DC offset, convert to mono or stereo and insert silence at the cursor.
- **Undo and redo** (Ctrl+Z / Ctrl+Y) all the steps that fit in memory (about 1.5 GB of audio; with normal songs, hundreds of steps).
## Process: volume, tempo, pitch and effects
The panel at the bottom changes the sound without touching the file until you press **Apply**.
- **Volume** (dB), **Pan** (stereo only), **Tempo** (faster or slower without changing the pitch), **Pitch** (semitones) and **Fine tune** (cents), without changing the tempo, and **Speed** (like a tape: tempo and pitch change together). Double-click a knob to return it to its neutral value.
- **Effects pedalboard...** opens a window with the same pedals and presets as the studio (reverb, echo, compressor, equalizer, vocal tuning, limiter...) and the VST3 effect plugins. The panel shows which effects are active.
- With **Listen with the changes** checked, playback lets you hear the file with the knobs and effects. Uncheck it to compare with the original.
- **Apply to the selection** (or **to everything** if there is no selection) writes the changes into the file. It is undone with Ctrl+Z. Afterwards the preview is turned off so you do not hear the changes twice; the knobs and pedals stay as they were in case you want to apply them to another section.
- If you change the tempo or speed of a section, its length changes and the rest shifts. Tempo and pitch need a selection of at least 50 ms.
- If you apply effects up to the end of the file, their tail is added (the reverb or echo dies away instead of being cut off). In a section in the middle, the tail is cut where the selection ends.
- In a mono file, stereo effects (chorus, ping-pong echo...) are mixed back to mono. Convert the file to stereo with **More...** first if you want to keep them.
- **Reset** returns the knobs to their neutral value and removes the pedals.
- **Monitor**, at the top, only changes how loud playback is; the file does not change.
## Noise removal
1. Select a section where **only** the noise can be heard (hum, air conditioning, fan): half a second or more.
2. **Remove noise... → Learn the noise from the selection**.
3. Select what you want to clean (or nothing, for everything) and **Remove noise...**. **Reduction** is the most the noise is brought down; **Sensitivity**, how much it trusts the profile.
Better too little than too much: if you overdo it, the voice sounds "watery". It works well with constant noise; with changing noise (traffic, people talking) it does little.
## Repair: clicks, dropouts, hum and reverb
The **Repair...** button works on the selection or, if there is none, on the whole file.
- **Remove clicks and crackle**: pops from a record, a cable or a digital dropout. It only changes the broken samples; the rest stays identical. Start with sensitivity 5: higher removes fine crackle, but it may touch some attacks.
- **Rebuild the selection**: zoom in, select a dropout of up to 20 ms and it is reconstructed from what plays on both sides.
- **Remove mains hum**: finds the 50 or 60 Hz and their harmonics and shows what it found before removing them. It needs at least two seconds.
- **Remove the reverb**: measures how long the room takes to fade out and lowers its tail without touching the direct sound. It works better on a single voice or instrument. Start at 70 %: higher may leave the voice a little dry or metallic.
## Spectrum: changing only some frequencies
The **Spectrum** button shows the sound by frequency: across, time; from bottom to top, from low to high; brighter is louder. Use it to remove something that plays at the same time as the music: a cough, a chair, a whistle, a bump on the microphone.
- **Select**: with **Rectangle**, **Lasso** or **Brush**. With **Shift** it is added to what was already selected.
- **Heal** leaves it like what plays just before and after: it is the first thing to try with a bump or a cough. **Delete** (or **Del**) removes it completely, and **Change volume** raises or lowers it.
- **And its harmonics** does the same at two, three... times the selected frequencies: for a whistle, select only its bottom line.
- **Keep only this** removes the rest so you can hear what you selected. Then, **Undo**.
- **Detail**: *hits* is sharper in time and *notes* in frequency. Always select as tightly as you can: what is outside stays identical.
## Saving and batches
- **Save** (Ctrl+S) overwrites the open file, in its format. It is first written to a temporary file and replaced at the end, so if something fails the original is not damaged. Note: saving over an MP3 compresses it again and loses some quality each time.
- **Save as...**: 24-bit WAV, 16-bit WAV with dither, 24-bit FLAC or 320 kbps MP3 (with FFmpeg).
- **Batch...**: to many files at once: channels, remove DC offset, remove silence at the start and end, normalize (peak or loudness) and fades. The originals are not touched: the results go to *Documents\AudioMasterTool\Editados*.
- If you close the program with unsaved changes, it asks you.
## Keys
**Space** play from the cursor, **Shift+Space** only the selection, **Ctrl+X/C/V** cut, copy and paste, **Del** delete, **Ctrl+T** trim, **Ctrl+L** silence, **Ctrl+A** all, **Esc** clear the selection, **Ctrl+Z / Ctrl+Y** undo and redo, **←→** one second (with **Shift**, one pixel), **Home / End**, **+ / - / 0** zoom, **Ctrl+S** save, **Ctrl+Shift+S** save as, **Ctrl+O** open.

# Compose
Ideas for writing songs: chord progressions that work, the circle of fifths and a dictionary of chords and scales for guitar and piano. At the top right you choose whether notes are written **C D E** or **Do Re Mi**.
## Progressions
- Choose the **key** (note and major or minor), the **style** and how many **chords**. **New (harmony rules)** invents a different one each time with the classical rules: it starts on the chord of rest and ends on one that wants to go back to it. The **styles** are well-known progressions (pop, fifties, Andalusian cadence, 12-bar blues, jazz ii–V–I…).
- **Another** gives a new one (or the next one in the style). **With sevenths** adds the seventh to each chord.
- Each card shows the chord, its **degree** (I, IV, V…) and the easiest shape on guitar. The colour says what it does: **green** tonic (rest), **amber** subdominant (moves away), **red** dominant (wants to resolve).
- **Click** a card: it plays; with the progression running, it jumps to that chord. **Drag it** to move it. **The three dots** (or right-click): change it for another one in the key (also with a seventh, suspended or borrowed from the opposite mode), one bar more or less, duplicate it or remove it. The **+** card adds another at the end.
- If you change the key after editing a progression, the whole thing is **transposed**.
- **Undo** and **Redo** (**Ctrl+Z**, **Ctrl+Y**) bring back what you had: also if you change the style or press *Another* by mistake.
- **Listen** plays it in a loop with the chosen **feel** (whole chords, a pulse on every beat or arpeggio), with or without bass, at the **tempo** you set.
- **To the studio**: creates a MIDI track with the progression at the song tempo, starting at the bar where the cursor is. If no song is open, it creates one; if it is still empty, it gets the tempo of the progression. There you can change its instrument or edit it in the piano roll.
- **To score**: opens a score with piano, bass and the chord symbols above. **Export MIDI...**: saves it as a .mid file.
## Circle of fifths
- On the outside are the major keys and on the inside their **relative minors** (the same notes). Each step clockwise adds a sharp; anticlockwise, a flat. Neighbours share almost all their notes, which is why moving from one to another sounds natural.
- **Click** a key: you see its key signature, its scale and its seven chords (with and without the seventh). Click a chord to hear it.
- **Use in progressions** takes the key to the progressions tab; **See its scale**, to the scales tab. **Add to the progression** puts the last chord you heard at the end of the progression; it is also in *Chords* and *Scales*.
## Chords
- Choose the **note**, the **type** (major, minor, sevenths, sus, sixths, ninths, diminished…) and the **bass** (for chords like C/E). You see its notes and intervals on the piano and up to 8 shapes on the neck, from easiest to hardest. **Click** a shape to hear it strummed.
- **Tuning**: standard guitar, Drop D, Open G, DADGAD, bass, ukulele… The shapes are worked out for that tuning.
- In the diagrams, **O** is an open string, **X** a string that is not played and the numbers are the fingers (1 index … 4 little finger). "Barre 3" is a barre at fret 3; "no 5th" means that shape has no fifth (that is normal and sounds fine).
- **What chord is it?**: mark notes on the piano and it tells you which chord they make (the lowest counts as the bass).
## Scales
- Choose the **note** and the **scale** (major, natural, harmonic and melodic minor, modes, pentatonics, blues, chromatic…). You see its correctly spelled notes, the **degrees**, the piano and the whole neck up to fret 15. The **tonic** is in a stronger colour.
- **Click** a key or a dot on the neck to hear that note (hold the button and slide to play several), and the chords of the scale to hear them.
## Keys
**Space** listen or stop. In the progressions: **← →** choose a chord, **Shift+← →** move it, **+ / -** bars, **Ctrl+D** duplicate it, **Del** remove it, **Ctrl+Z / Ctrl+Y** undo and redo.

# Stem separator
Splits a song into **drums**, **bass**, **others** (guitars, keyboards…) and **vocals** with artificial intelligence, on your own computer.
- **Model**: choose which one to separate with. Each one is downloaded once with **Download model** (it is checked to be the right one) and you can keep several:
  - *HT-Demucs (4 stems)*: the fastest.
  - *Fine-tuned HT-Demucs*: four specialists, one per stem. Its authors say it takes about four times longer and may separate a bit better.
  - *6-stem HT-Demucs*: also separates **guitar** and **piano**. Its authors warn that guitar comes out acceptable, but piano does not work well yet.
- Open a song or a video (or drag it) and press **Separate**. The stems are saved automatically in *Documents\AudioMasterTool\Separaciones*.
- Check the stems you want to hear or choose a mix: **No vocals (karaoke)**, **Vocals only**, **No drums** (to play them yourself)…
- Take them to **Practice**, to the **studio** (one track for each) or to a WAV.
- **Checked ones to score** transcribes all the checked stems at once, each into its own part (drums too); *To score...* on a stem transcribes only that one. The *Scores* topic explains it.
- **Quality**: *Normal* or *High quality*, which separates the song three times (each time slightly shifted) and averages the results; it takes about three times longer. It is the "shift trick" proposed by the authors of Demucs, which in their paper improved separation somewhat. Best with the graphics card.
- **Use the graphics card** is much faster. If the card cannot do it (for example, for lack of memory), the program carries on with the processor alone from where it was and tells you; the result is just as good, only slower.
- Respect the copyright of what you separate.

# Downloads
## From a web page
- Paste the page's address and choose **MP3 audio**, **WAV audio** or **MP4 video**.
- The first time you have to install **yt-dlp** with its button (it is downloaded from its official page and checked). If a site stops working, press **Update yt-dlp**: sites change often.
- What you download goes to *Documents\AudioMasterTool\Descargas* and appears in the list, from where it opens in **Practice** or **Stem separator**.
## From a video on your computer
Choose or drag a video and its audio is extracted to MP3 or WAV without touching the original.
## Legal notice
Only download your own content, content with a free license or with its author's permission. The terms of many sites forbid downloading without an authorised download button; how you use it is your responsibility.

# Converter
Converts many audio or video files at once.
- Drag files or folders onto the list (or use *Add files…* / *Add folder…*).
- Choose the format (WAV, AIFF, FLAC, ALAC, MP3, AAC, Ogg Vorbis, Opus or RAW), quality, sample rate and channels, and press **Convert**.
- The original is never overwritten, and a cancelled conversion leaves no half-written files.
- Double-click a finished file to show it in its folder.
- **.raw / .pcm** files do not state their format: set it in *RAW input*.
- **Tags and cover art**: the title, artist, album, track number and cover art of the original are copied to the converted file. You can also give all the files in the batch another image or remove the cover art. RAW has no tags.

# DJ decks
Two or four decks and a mixer to play songs back to back without gaps, laid out like the industry's programs: waveforms at the top, decks on either side of the mixer and the library at the bottom.
## What is shown
- **2 DECKS / 4 DECKS** (top left) changes the number of decks: A and C on the left, B and D on the right.
- **EFFECTS**, **SAMPLER** and **MIC** show or hide their panels. If they don't all fit, the page tells you: enlarge the window or hide one.
- **LIBRARY** enlarges it to look for songs: the mixer and the decks are hidden and the waveforms stay in view.
- **Q** (quantize): on, hot cues, loops and jumps land on the beat. Off, they land exactly where you press.
- **?** opens this help. **Alt** over any control says what it does.
## The library
- **+ Folder** adds a folder with your music (with its subfolders); you can add several. You can also drag a folder in from Windows.
- **Sources** (on the left): the whole collection, **Prepare** (what you are going to play next), the folders, your **playlists**, **smart playlists** (they fill themselves with whatever meets the conditions: tempo, genre, key, rating, recently added or never played) and the **history** of each session. Right-click one to rename it, export it as M3U8 or delete it.
- **+ Playlist** creates a playlist or a smart playlist. Drag songs onto a playlist to add them; inside a playlist, drag them to change their order. **Del** removes them from the playlist (the file is not deleted).
- **Import...** brings in your **rekordbox** collection (in rekordbox: *File > Export Collection in xml format*), with its data, grids, hot cues, loops and playlists, or **M3U** playlists.
- Click a column to sort by it. Right-click the header to choose which columns are shown. **Search** looks at the title, artist, album, genre, comment and file name.
- In **green**, the tempo and key that match the master deck: tempo within 6 % (also at double or half) and a compatible key on the **Camelot wheel** (same number, one up or down with the same letter, or the relative). **Compatible** leaves only those that meet both.
- **Preview**: click a song's small waveform to play it from that point, **in the headphones only**. Click the headphone icon on its row to stop.
- **Stars**: click to rate. Right-click a song to load it on a deck, add it to a playlist, give it a colour, analyze it or open its folder.
- **Analyze all** works out the tempo, key and loudness of the list in the background. It is saved: next time it loads instantly, with its CUE, hot cues and loops.
## Loading songs
- **Double-click** loads the song on a deck that isn't playing. You can also drag it to the deck you want, or load it with each deck's **≡** button. You can't load onto a deck that is playing.
- If it hadn't been analyzed, that is done when loading. Meanwhile you can already listen to it.
## The waveforms
- At the top, the **zoomed** waveforms of every deck, one above the other and with the same playhead (the red line). The scale follows the tempo: if the beat lines match, the songs are in time.
- **Lows in blue, mids in orange and highs in white.** In **Options** you can switch to a single colour by dominant band.
- Mouse wheel or **+ / -**: zoom in and out. **Drag** a waveform to move it by hand, like the record.
- On each deck, the **whole** song: click to go to that point. The CUE, hot cues and saved loops are shown.
- **Right-click** a waveform, or use the deck's **≡** button, if the analysis got it wrong: **Beat 1 here**, move the grid 5 ms, double, half, ×3/2 or ×2/3 tempo, and analyze again.
## The decks
- **CUE** as on club players: stopped, it sets that point; stopped **on** the CUE point, it plays while you hold it and returns on release (if you press play meanwhile, it keeps playing); playing, it goes back to the point and stops.
- **SYNC** locks the deck to the **master**: it matches the tempo, puts it on the same beat and **keeps it there** even if you change the master's tempo, until you turn it off. Also when one song runs at double or half the other's tempo. If you move the tempo fader of a locked deck, it is released.
- **MASTER** chooses which deck sets the tempo. If you don't choose one, the loudest deck sets it.
- **Tempo fader**: up is slower, down is faster. The **±8** button changes the range (±8, ±16 or ±50 %). Double-click: original tempo.
- **-** and **+**: held, they slow down or push a little to line up the beats by ear.
- **KEY** (key lock): on, changing the tempo doesn't change the pitch; off, it sounds like vinyl.
- **SLIP**: the song carries on underneath while you loop, scratch, reverse or jump to a hot cue; on release, it returns to where it would have been.
- **REV**: reverse. With **Shift** or a right-click it is **censor**: it plays backwards while pressed and then carries on where it would have been.
- **Turntable**: drag the record in a circle to **scratch** (stopped, it is for searching); turn the **edge** to speed up or slow down a little. The ring shows how much has played and flashes red in the last 30 seconds. If the deck is narrow, it is hidden.
- Below the title, a dot tells you whether you are ahead of or behind the other deck: in the centre and green, you are in time.
## Loops and jumps
- **IN** and **OUT** set the start and end of a loop by hand. The arrows button leaves the loop or goes back to the last one.
- The number (**4**) makes a loop of that many beats from the current beat. **½** and **×2** change the size, from 1/16 to 64 beats, also with the loop running.
- **◀** and **▶** jump by that same number of beats without losing the bar. With a loop running, they move the loop.
## The pads
Each deck has 8 pads. The tabs above say what they do; those that don't fit are in **...**.
- **HOT CUE**: empty, it stores the point; set, it jumps to it. Stopped, it plays while held. Right-click: name, colour or delete.
- **LOOPS**: loops from 1/4 to 32 beats. **SAVED**: with a loop running, an empty pad saves it; a full one goes back to it.
- **ROLL**: repeats a slice while held and then the song carries on where it would have been. **SLICER**: each pad repeats one of the 8 beats the song is going through.
- **JUMP**: 1, 4, 8 or 16 beats back (top) or forward (bottom).
- **SAMPLER**: triggers those in the sampler panel. **EFFECTS**: an effect while held. **KEY**: from -3 to +3 semitones without changing the tempo; **Match** finds the smallest change that fits the other deck.
- **STEMS**: mutes or solos the vocals, drums, bass or the rest **while it plays**. The first time, the song has to be split (**Separate**): it uses the AI model from *Separate stems*, which is downloaded once. Without a graphics card it takes several minutes, so do it before the session. The result is kept (up to 4 GB; the oldest is deleted).
- **TRICKS**: those in the next section, plus reverse and censor.
## Tricks
Ready-made effects that sound good without having to move five knobs at once. They are done with the deck playing, follow the song's tempo and land on the bar. **Pressing it again cancels it** and everything goes back to how it was.
- **Brake**: the record stops like a turntable whose power has been cut (in 2 beats) and the deck is left paused.
- **Rewind**: the record spins fast backwards and stops: the classic *rewind* before dropping the next song.
- **Echo out**: cuts the deck on the next beat and lets the echo die away by itself. The deck is left paused.
- **Roll**: repeats ever shorter slices for one bar (two beats at 1/2, one at 1/4 and one at 1/8) and the song carries on **where it would have been**.
- **Sweep**: gradually opens the filter (removing lows) until the end of the bar and snaps back on beat 1.
- **Build-up**: over 3 or 4 bars the filter opens, the echo grows and at the end there is a roll; on the downbeat everything goes back to normal.
## Effects
- Two units, **FX 1** and **FX 2**. In each: turn it on, choose the effect, its length in beats (**◀ ▶**), the amount and what it applies to (**A**, **B**, **C**, **D** or **MAST.**, the whole mix). In the mixer, each channel's **FX1** and **FX2** buttons do the same.
- **Echo**, **Low-cut echo**, **Ping-pong echo**, **Delay**, **Spiral** and **Reverb** keep ringing when you turn them off or close the channel: that is how you leave a track "on an echo".
- **Trans (gate)**, **Roll**, **Filter**, **Flanger**, **Phaser**, **Lo-fi** and **Noise** transform what is playing.
- **COLOUR**, on each channel: in the centre it does nothing; to the sides, the effect chosen with the button at the bottom right of the mixer: **Filter**, **Dub echo**, **Space**, **Lo-fi** or **Noise**.
## Sampler
- 16 slots in two banks. Click an empty one to choose a file, or drag one onto it (up to 2 minutes).
- Each slot's **≡** button: plays once, loops or plays while held; volume; and **Follow the master deck's tempo**, which changes its speed (and with it the pitch, like vinyl). The sample's tempo is worked out from its length: it works for beats cut to whole bars.
## Microphone
- Choose the input (it has to be active in **Settings**) and turn it on. **TALKOVER** dips the music while you talk; **DUCK** says by how much.
- It goes to the master and is recorded with the session, but not to the booth, so it doesn't feed back.
## Automatic mixing and Auto DJ
- **MIX** (or the **T** key) goes from the deck that is playing to another: it matches the tempo, starts it **in phase and on the next bar** (at its CUE point or, if it has none, at its first beat of a bar with sound) and does the transition. The button shows the direction (**A → B**) and, while mixing, the percentage. Pressing it during the mix **finishes it straight away**.
- **Styles** (the number is beats): **Bass swap (16)**, **Long (32)** and **Short (8)**: the other comes in without lows, halfway the lows switch from one song to the other and the outgoing one fades down. **Filter (16)**: the incoming one opens up from closed and the outgoing one loses its lows. **Echo out**: on the bar the other comes in at once and the outgoing one leaves with an echo. **Hard cut**: an instant switch on the bar.
- If the tempos are more than 12 % apart (also counting double or half), matching them would sound forced: then it does a **crossfade** of up to 8 seconds without touching the tempo.
- **Auto DJ**: mixes the songs in the list by itself, **in the order you see them**, with the chosen style. Whatever is in **Prepare** goes first. After each mix it gradually brings the tempo back to the original. It does not repeat songs and stops at the end of the list.
- You can keep playing meanwhile. If you stop the playing deck by hand, the Auto DJ waits.
## The mixer
- Per channel: **Gain**, **High / Mid / Low** (fully left removes them completely), **COLOUR**, the **fader** and its meter.
- **A · B**, below each channel, says which side of the **crossfader** it is on. The middle dot sends it straight through: the crossfader doesn't affect it.
- In the centre: **master**, headphones, and the level of the **sampler** and the **booth**.
- **Options** keeps what you set once: fast-cut crossfader (for scratching), **limiter** (the master never goes over -0.3 dB), **auto gain** (every song at -14 LUFS when loaded), outputs and waveform style.
## Headphones and booth
- **CUE** on a channel sends it to the headphones. **CUE / MASTER** mixes the cue with what the room hears.
- With a **4-output** interface, the headphones go on outputs 3-4: enable them in **Settings** (if they are not, the page warns you).
- With a single stereo output, choose **Split** in **Options**: the room comes out in mono on the left and the headphones on the right; you need a splitter cable (one stereo jack to two mono).
- **Booth**: with 6 outputs, 5-6 carry the mix with its own level and without the microphone. Turn it on in **Options**.
## Recording the session
- **● RECORD** saves what comes out of the master as a 24-bit WAV in *Documents\AudioMasterTool\Sesiones DJ*. Press again to close it.
- Next to the recording the **track list** is saved with the time each song came in: a *.txt* to read or paste into your mix's description and a *.cue* (players and editors use it to jump from track to track).
- **Recordings** opens the folder or **polishes** the last recording (or the one you choose) for release: **-14 LUFS** (what platforms ask for) or **-9 LUFS** (louder, club style), with the true peak below -1 dB. It is saved separately; the original recording is not touched.
- To convert it to MP3, use the **Converter**.
## Keys
**Z** play A · **X** CUE of A · **M** play B · **N** CUE of B · **T** automatic mix. In **Settings > Keyboard shortcuts** you can give keys to everything else: pads, manual loops, slip, stems, effects, microphone and decks C and D.
## MIDI controllers
DJ controllers and any MIDI keyboard or surface with buttons, knobs and faders can be used.
- Connect it and enable it in **Devices** (like a MIDI keyboard). Then, in the DJ decks, press **MIDI...**.
- Check **It's a DJ controller** so its buttons do not play notes on the instrument or in the studio.
- **Learn**: choose a control from the list (for example *Channel fader · A*), press **Learn** (or double-click) and move or press it on the controller. The first movement only assigns; from the second on, it controls it.
- Everything can be assigned: the four decks, the 8 **pads** (they do whatever the chosen mode says), loops, jumps, SLIP, censor, stems, effects units, sampler, microphone, tricks and the **platter (jog)**: *turn* (endless encoder) and *touch the record* (the touch sensor). With the record touched, turning scratches; without touching it, it speeds up or slows down a little.
- **Light up its buttons**: lights play, CUE, SYNC, pads, loops and so on, on controllers that use the same note for the light as for the button. If yours behaves oddly, turn it off.
- **Import from Mixxx...**: Mixxx (a free DJ program) has mappings for hundreds of controllers (*.midi.xml* files in its *controllers* folder). Direct assignments are imported. What Mixxx does through scripts (jog wheels, SHIFT functions) is not imported; assign it with **Learn**.
- If a fader or knob works backwards, choose it in the list and press **Invert**.
- Each controller brand sends a different number of steps per jog turn; 256 are assumed, so with a very high-resolution jog the scratch goes slower than your hand.

# Tags
To set or correct the title, artist, album, year, track number, genre, lyrics and cover art of your songs (MP3, FLAC, Ogg, Opus, M4A, WAV, AIFF, WMA...). It is what your phone, car player or Windows Explorer shows.
- Add **Files** or a whole **Folder** (with its subfolders), or drag them onto the list. Those from a folder come in name order.
- Choose one or several (Ctrl+click, Shift+click, Ctrl+A). What you type on the right is applied to **all the selected ones**; if they have different values you will see *(multiple values)*, and they do not change until you type something.
- To set several artists or genres, separate them with a semicolon: *Rock; Pop*.
- **Change cover art...**: a JPEG or PNG image for all the selected ones (ideally square and about 500-1000 pixels). **Remove cover art** and **Save image...** to export it to a file.
- The amber dot marks the files with changes. Nothing is written until you press **Save** (Ctrl+S). **Undo changes** goes back to what is saved.
## Tools
- **Number tracks**: 1, 2, 3... in list order, and the total.
- **Fill in from the file name**: if your files are called, for example, *03 - My song*, the pattern *{track} - {title}* fills in the track and title.
- **Rename files from the tags**: the pattern *{track} - {artist} - {title}* gives *03 - Artist - My song.mp3*. This does change the name on disk immediately.
- Pattern keys: {title} {artist} {album} {albumartist} {year} {track} {disc} {genre} {composer}. The Spanish keys ({titulo}, {artista}...) also work.
## Safety
- Each file is first saved to a copy, checked by reading it back and only then replaces the original: if something fails (disk full, file open in another program), the original stays as it was.
- Only the fields you change are touched: the rest of the tags (MusicBrainz, ReplayGain...) are kept.
- MP3s are saved with ID3v2.3, which Windows Explorer, cars and older phones read.

# Using it with an AI
Next to the program there is **AudioMasterToolCLI.exe**: windowless tools so an AI assistant (or a script) can analyse, measure, master, convert and tag your files, and **compose a whole song** in a Studio project. It answers in JSON.
## Composing a song with an AI
Connect the server to your assistant (below) and ask it for whatever you want, for example: *"Make me a pop ballad in C major at 92 BPM with piano, bass, strings and drums, with an intro, verse and chorus, and export the mastered mix"*. The AI works as you would in the Studio:
- **It creates the project** with its tempo and time signature, and **adds tracks** (MIDI, drums or audio) with their instrument.
- **It writes the parts**: chords in eight styles (block, pad, eighth notes, offbeat, arpeggios, guitar strum, ballad piano) with voice leading, bass in seven styles (sustained, quarter notes, eighth notes, root and fifth, octaves, walking, syncopated), drums with the drum machine's 42 beats or a pattern of its own, with fills and cymbals, and melodies note by note.
- **It builds the structure** by copying bars (the verse twice, the chorus at the end) and clearing what is not needed.
- **It mixes**: volume, pan, pedals and presets for each track and for the master.
- **It exports and checks**: it listens to the mix with **Analyze** (tempo, key and chords of what actually sounds) and masters it.
If you have the project open in the **Studio** while the AI works, you will see each change appear: the Studio reloads it by itself. If you have unsaved changes, it asks before loading the AI's. When it finishes, the project is yours: listen to it, change notes in the piano roll, change instruments or record your voice on top.
To make it sound like real instruments, download **GeneralUser GS** in **Library** (piano, bass, strings, winds, guitars, drums...). Without it, the AI only has the built-in synth and drums. The AI cannot load VST3 plugins: change them yourself afterwards in the Studio.
It can also **sing**: if you have installed the CHiAKi voice (topic *Vocals: tuning and effects*, section *Sing with lyrics*), the AI writes the melody and the lyrics, and the vocals land on their own track. Installing it is up to you, because its terms must be accepted. Without it, the AI leaves the melody as a guide for you to record.
## Tools
- **Audio**: **audio_info** · **analyze_audio** (tempo, time signature, key, tuning, chords and loudness) · **measure_loudness** (LUFS, LRA and true peak) · **list_mastering_presets** · **master_audio** · **convert_audio** (WAV, FLAC or MP3) · **read_tags** · **write_tags**.
- **Compose**: **list_instruments** · **list_effects** · **list_styles** · **create_project** · **get_project** · **set_project** (tempo, time signature, title, key, notes and lyrics) · **add_track** · **set_track** · **remove_track** · **write_chords** · **write_bass** · **write_drums** · **write_notes** · **read_notes** · **copy_bars** · **clear_bars** · **set_master** · **import_audio** · **write_automation** · **read_automation** · **clear_automation** · **humanize_notes** · **list_voices** · **sing_lyrics** · **list_music_models** · **generate_music** · **edit_notes** (delete, move, transpose or change velocity by filter) · **write_controls** (expression, modulation, pedal) · **edit_clip** (trim, fade, stretch, transpose, reverse or split audio) · **set_sections** · **batch** · **undo** · **duplicate_project** · **scan_library** · **measure_mix** · **compare_audio** · **check_song** · **render_mix** · **render_stems** · **render_status** · **render_cancel**.
- **render_mix** (the mix) and **render_stems** (separate tracks or groups, all starting at second 0) work in the background: they answer with an identifier, **render_status** says how it is going and **render_cancel** stops it. Meanwhile you can go on composing.
- **sing_lyrics** also works in the background. With *preview: true* it doesn't sing: it shows which syllable goes on each note. While vocals are being sung, that project can't be exported.
- **generate_music** also works in the background: an AI model plays some tracks again (*mode: cover*) makes new music (*mode: create*) or redoes some bars (*mode: redo*). With *lyrics*, it sings. It needs the model installed (topic *Vocals: tuning and effects*, section *AI music*).
- **copy_bars** and **clear_bars** leave the automation alone unless asked (*automation: true*).
- **set_sections** names the parts of the song. After that "Chorus 2" works wherever bars are asked for, also to export just that part (**from_bar**), which sounds the same as in the whole song.
- **Before deleting**: with *simulate: true* a command says what would happen without changing anything; **undo** reverts what was done in the session; **duplicate_project** makes a copy to experiment; **batch** runs several commands, all or none.
- **Expression**: notes accept *bend* (sliding the pitch, like an 808), *vibrato* and *articulation* (in SFZ that have several).
- **Listening with numbers**: **measure_mix** tells how far below the vocal each track sits and what covers it; **compare_audio** compares with a reference song at the same loudness; **check_song** points out clashes, gaps and parts repeated unchanged.
- When changing the tempo with audio in the project, the AI chooses whether it is **stretched** or **stays** where it is.
- The tool names, their arguments and the names of instruments, styles and presets are the same in both languages. Tool messages follow the program language (or **--lang**).
## Connecting it to an assistant (MCP)
If you installed the program with **AudioMasterTool-Setup.exe**, just tick the *Connect with Claude Desktop* box when installing (you can repeat it by installing again). Otherwise, on Windows the easiest way: close Claude and run **conectar-con-claude.ps1** (it is next to the program) with `powershell -ExecutionPolicy Bypass -File conectar-con-claude.ps1`. It adds AudioMasterTool to the Claude Desktop configuration without touching anything else, with the **Music\IA** folder as the only allowed folder. If you prefer to do it by hand:
The program speaks the **MCP** protocol (Model Context Protocol) over standard input and output, in its older versions (with the *initialize* handshake) and in the 2026-07-28 version. In your assistant's MCP server configuration (in Claude Desktop: *Settings → Developer → Edit config*, the *claude_desktop_config.json* file) add something like this, with your paths, and restart the assistant:
```
{ "mcpServers": { "audiomastertool": {
    "command": "C:\\Program Files\\AudioMasterTool\\AudioMasterToolCLI.exe",
    "args": ["--mcp", "--allow", "C:\\Users\\Your name\\Music\\IA"] } } }
```
## Safety
- With **--allow** (it can be repeated) the assistant only reads and writes inside those folders. **Without --allow** it can read anywhere, but it writes nothing: mastering, converting, changing tags and composing are disabled.
- A file is never overwritten and the original is never touched: if the destination exists, it is saved with another name (*song (2).wav*) and the answer says which. The only tool that changes an audio file is **write_tags** (only its tags, and on a copy that is checked before replacing the original). New projects are only created in folders that do not exist.
- It only uses the SoundFont and SFZ instruments you have in the program's **Library** or in the allowed folders.
- It does not connect to the Internet. Between requests it only remembers the project it is composing (and reads it again if it changes on disk).
## From the command line
- `AudioMasterToolCLI analyze "C:\Music\song.mp3"` (also **info**, **loudness**, **tags** and **presets**).
- `AudioMasterToolCLI --allow "C:\Music" call master_audio "{\"input\": \"...\", \"output\": \"...\", \"preset\": \"pop-rock\"}"`
- `--list-tools` shows all the tools with their arguments; `--help`, the help; `--lang en` or `--lang es`, the language of the messages. FFmpeg is found as in the **Converter** (or with **--ffmpeg** *folder*), and the instrument library is the program's (or **--library** *file*).

# Updates
In **About** you can check whether there is a new version (and, if you leave it checked, once a day when the program opens).
- With **Download new versions and install them automatically** (checked by default), when the daily check finds a new version it downloads it in the background, checks its SHA-256 fingerprint and installs it **when you close the program**. The next time you open it, it will be up to date.
- **Download and install** (or **Install now**, if it is already downloaded) installs it straight away: the program closes, updates and opens again.
- If something fails during installation, the previous files are restored and everything is left as it was (the log is in *%APPDATA%\AudioMasterTool\Actualizaciones\actualizacion.log*).
- Your projects, settings, beats, presets and libraries are not touched.
- If the program is in a protected folder (for example *Program Files*), it cannot update itself: put it in a folder of your own.

# Keyboard shortcuts
Each tool's keys work when its page is open and you are not typing in a text box.
## Changing them
Open the shortcuts window with **Ctrl+Alt+K**, from **Settings** or from **View → Keyboard shortcuts** in the Studio.
- **Like another program**: at the top, choose whose keys the Studio uses (Studio One, Cubase, Pro Tools, Ableton Live, Logic Pro, FL Studio, REAPER or AudioMasterTool's own) and the DJ decks (rekordbox, Serato DJ or AudioMasterTool's own). Logic Pro's are the Mac ones with **Ctrl** instead of Command and **Alt** instead of Option.
- **One by one**: click the key and then press the new one. **+** adds another besides the one it has, **Remove** leaves it without a key and **Default** brings it back. If another command in the same tool was using it, it loses it and you are told.
- **Search by key**: press one and see what it does in each tool.
- **Save or open**: save your shortcuts to a file to take them to another computer or give them to someone.
- **Esc**, **F1** and **Tab** cannot be changed. In Scores, neither can the note letters or the duration numbers.
What follows are the default keys.
## Throughout the program
- **Alt** (hold) + mouse: help for what is underneath. **F1**: sticky help.
- **Ctrl+Alt+H** start screen · **Ctrl+Page Up / Page Down** previous and next tool · **Ctrl+,** settings · **Ctrl+Alt+K** shortcuts.
## Studio
- **Space** play or stop · **Ctrl+Space** record · **Home** to the start · **←→** cursor · **↑↓** track · **L** loop · **C** metronome · **1**–**5** tools · **N** magnet · **T** new track · **M / S / R / U** mute, solo, arm, monitor · **A** automation · **K** write it · **D** duplicate · **Alt+X** split · **Del** delete · **Insert** marker · **Shift+T** tap tempo · **Shift+R** capture what was played · **F2** notes · **F3** mixer · **F5** browser · **F11** pedalboard · **E / W** zoom in, out · **Ctrl+E** export · **Ctrl+S** save. They are Studio One's.
## Metronome
- **Space** start or stop · **↑↓** ±1 BPM · **Page Up / Page Down** ±5 BPM · **T** tap tempo.
## Practice
- **Space** play · **←→** 5 s · **↑↓** tempo · **+ / -** semitone · **[ ]** A and B points · **L** loop · **Home** to the start.
## Piano roll
- Double-click: add or delete a note · **P** pencil · **Del** delete · **Q** quantize · **↑↓** semitone (**Shift**: octave) · **←→** one step · **Ctrl+C/V/D** copy, paste, duplicate · **Ctrl+A** all · **Space** listen · **0** the whole take.
## Audio editor
- **Space** play · **Shift+Space** the selection · **Ctrl+X/C/V** cut, copy, paste · **Del** delete · **Ctrl+T** trim · **Ctrl+Z / Ctrl+Y** undo and redo · **Ctrl+S** save.
## Compose
- **Space** listen or stop.
## DJ decks
- **Z** / **M** play A / B · **X** / **N** CUE of A / B (it plays while you hold it) · **S** / **K** SYNC · **1–4** / **7–0** hot cues · **Q** / **P** 4-beat loop · **Shift+← / →** load the selected song · **T** automatic mix · **Ctrl+F** search.
## Tags
- **Ctrl+S** save · **Ctrl+A** select all · **Del** remove from the list.
## Drum machine
- **Space** play or stop.
## Scores
- **N** write · **A–G** notes · **1–7** note values · **.** dot · **0** rest · **↑↓** semitone · **Ctrl+Z / Ctrl+Y** undo and redo · **Space** play.

# Troubleshooting
Solutions to what most often goes wrong. If it is not fixed, also look at the topic of the tool that fails.
## Nothing can be heard
- Check in **Settings** that the output is the right one and that the Windows volume is not at zero.
- In the studio, check that the track is not muted (**M**) and that no other track is soloed (**S**).
## There is a delay when playing
- Choose **ASIO** in *Settings* and lower the buffer size.
- Auto-tune and the harmonizer add about 30-40 ms live. When playing back what you recorded, it is compensated automatically.
## Clicks or dropouts
- Raise the buffer size in *Settings*. Close other programs that use audio.
## The tuned voice sounds strange
- Check the key (or use *I don't know*), raise the auto-tune speed and choose the right voice type. With several voices at once it cannot work well.
## The separator is very slow or warns about the graphics card
- Without a compatible graphics card it separates with the processor: it takes several minutes per song, but the result is the same.
## A download from a website fails
- Press **Update yt-dlp** and try again. Check that the address is complete and starts with https://.
## The converter or practice cannot open a file
- Some formats (M4A, videos…) need FFmpeg, which comes with the program in the *ffmpeg* folder. If it is missing, the converter lets you say where it is.
## Reporting a bug
- In **About → Report a bug** you describe what happened and send the report by **email** (your email program opens and the full report is left in *Documents\AudioMasterTool\Informes* to attach) or as a **GitHub issue** (public, needs an account).
- If the program closes unexpectedly, when you open it again it offers to send the report of that session. With **Not now** you can send it later from *About*; with **Don't send** it is discarded.
- Before sending you see exactly what goes: version, system, language, your description and the program's log (pages opened, audio device, error messages). The paths of your personal folder, your user name and the computer's name are removed.
- The computer details (processor, cores, memory, screen and sound card) are only included if you tick **Include the computer details**. Nothing is sent unless you send it yourself.
- The logs are in *%APPDATA%\AudioMasterTool\Registros* (the last five unexpected closes and the last two sessions).

# Where everything is saved
Your files and the program's go into two different folders, so updating or reinstalling does not delete your work.
- **Documents\AudioMasterTool**, or the **data folder** you chose in *Settings*: studio projects, templates, scores, beats, pedalboard and track presets, exports, separations, downloads, library and downloaded plugins. The folder names inside it (*Proyectos*, *Separaciones*, *Exportaciones*...) are the same in both languages.
- **%APPDATA%\AudioMasterTool**: the program settings, the separator model, yt-dlp, downloaded updates and the logs for bug reports (*Registros*).
- With your own data folder, the models, voices, yt-dlp and copies for reading also go in it, under *Programa*. Only the settings, logs and updates stay in *%APPDATA%*.
- To go back to the initial configuration, just delete the settings file *AudioMasterTool.settings* from that folder.

# Licenses
AudioMasterTool is free software under the **GNU AGPL v3** license (*LICENSE* file): you can use, study, modify and share it, and whoever receives it is entitled to its source code. The music you make with it is yours: the license covers the program, not your recordings.
- The authors of everything it uses (libraries, AI models, fonts and instruments) are listed in *CREDITS.md*, next to the program.
- Next to the program are the license texts of everything it includes: *LICENCIAS-TERCEROS.txt*, *ONNXRUNTIME-TERCEROS.txt* and *DIRECTML-LICENCIA.txt*.
- The transcription models Basic Pitch (Spotify, Apache-2.0) and Beat This (JKU Linz, MIT; beats and bars) are included. The separator model (HT-Demucs, MIT) and yt-dlp are downloaded separately from within the program.
- FFmpeg is included as a separate program under LGPLv3.
