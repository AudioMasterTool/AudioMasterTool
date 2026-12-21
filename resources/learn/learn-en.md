# Block 0 · Start here
This course takes you from an idea to a released song, made by you at home. Each lesson explains one thing, tells you how to do it with AudioMasterTool and ends with a practice task.
## How to use the course
- Go in order the first time: each block builds on the previous one. Afterwards, come back to the lesson you need.
- Each lesson has three parts: the essentials, worth reading in full; a folded **Going deeper** section, with the reasons behind things, concrete values and advanced techniques; and the **practice**.
- The **Practice** boxes have a button that opens the tool. Do the practice: you learn by producing, not by reading.
- When you understand a lesson, press **Mark as learned**. At the top left you can see how far you have got.
- If you are looking for something specific (for example "compressor" or "LUFS"), type it in the search box: it also finds what is inside the folded sections and unfolds them.
- The **Help** explains every button in the program; this course explains the craft. They complement each other.
## An honest warning
- Producing well takes time. Your first mixes will sound worse than your favourite songs, and that is normal: professionals have years of experience and treated rooms.
- The most useful rule in the whole course: **finish songs**. Ten finished songs teach you more than one polished for a year.
- The values you will see (decibels, milliseconds, frequencies) are starting points, not recipes. What decides is always what you hear.

# 0.1 · What self-producing means
Self-producing means doing yourself all the jobs that different people do on a classic record: songwriter, arranger, musician, recording engineer, editor, mixing engineer, mastering engineer and label.
## The path of a song
- **Idea and writing**: lyrics, melody, chords. Tools: Compose, Scores.
- **Arrangement**: which instruments play, when and how. Tools: Drum machine, Instruments, Studio.
- **Recording**: capturing each part with the best possible quality. Tool: Studio.
- **Editing**: choosing the best takes, cleaning up, fixing timing and tuning. Tools: Studio, Audio editor.
- **Mixing**: balancing everything so it can be understood and moves people. Tool: Studio (pedalboard and master).
- **Mastering**: the final touch of volume and tone for release. Tool: Mastering.
- **Release**: files, tags, cover art and platforms. Tools: Converter, Tags.
## The key idea
- Each step depends on the previous one. A bad recording cannot be fixed in the mix, and a bad mix cannot be fixed in the master. That is why it is worth doing each step well **at its own time**.
- When you do everything yourself, the biggest risk is never leaving a step: tweaking the mix forever or recording the vocal a hundred times. Set yourself deadlines.
## Changing hats
- When you write, do not think about the mix. When you mix, do not rewrite the song. Keeping the roles in separate sessions stops you going round in circles.
- A practical trick: devote each work session to a single role and write it down when you start ("today I only record vocals").
## Going deeper
- On a professional record the **producer** is the one who makes the overall artistic decisions: which song goes in, which arrangement, which take stays. When you self-produce, that role is yours too, and it is the most important one: decide with the song in mind, not the technique.
- The final quality depends much more on the song, the performance and the arrangement than on the gear. A good microphone improves a good performance; it does not save a bad one.
- Listen critically to the music you like, asking yourself what decision each person along the path made. It is the fastest way to learn (you will see it in lesson 3.5).
- A realistic time reference for a first complete song: several writing sessions, one or two recording sessions per instrument, and the mix spread over different days to rest your ears.
## Practice
> home | Look at the Home screen: each card is a tool. Find the ones for each step of the path.

# Block 1 · Sound basics
Before touching knobs it helps to understand three things: how much something sounds (level), in which range it sounds (frequency) and how we perceive it (loudness). With that, the rest of the course makes sense.

# 1.1 · Volume: decibels, peaks and clipping
On the computer, level is measured in **dBFS** (decibels relative to the digital maximum). **0 dBFS is the ceiling**: nothing louder can be represented. Anything that tries to go past it is clipped and sounds like ugly distortion.
## What you need to know
- The values are negative: -6 dBFS is quieter than -3 dBFS. Every 6 dB, the amplitude of the wave is roughly halved (or doubled).
- The **peak** is the highest point of the wave. It is what the meters watch when recording.
- **Headroom** is what is left between your peaks and 0 dBFS. When recording and mixing it is best to leave headroom: you gain nothing by recording "to the limit".
- **Clipping** in digital (going over 0 dBFS) is not like overdriving an amplifier: it does not sound warm, it sounds broken. If a take clips, record it again.
## How to read a meter
- The bar rises with the level at each moment; the mark that stays at the top for a while is the recent **peak**.
- A sound can have high peaks and sound quiet (a drumstick hit) or moderate peaks and sound loud (a distorted guitar chord). That is why the peak is not enough to know how loud something is heard: that is measured by loudness (lesson 1.3).
## In AudioMasterTool
- The status bar warns with **CLIPPING!** if the output goes over 0 dB.
- In the Studio, an armed track shows what is coming in and leaves a **red mark** for a few seconds if the input reaches the maximum.
- The program protects the output: nothing over 0 dB reaches your speakers, but that does not fix a take that was recorded clipped.
## Typical mistakes
- Turning everything up until the meter "reaches the top", thinking it sounds better. All you achieve is losing headroom.
- Confusing your speaker volume with the digital level: the knob on your headphones does not change what is recorded or exported.
## Going deeper
- The decibel is a logarithmic scale: it compares two levels. +6 dB doubles the amplitude; +10 dB is perceived, roughly, as "twice as loud"; 1 dB is more or less the smallest change that is comfortably noticeable in music.
- When you add two identical signals in phase, the peak rises 6 dB. When you add two unrelated signals (two different guitars), the average level rises about 3 dB. That is why, as you add tracks to a mix, the master goes up even if you do not touch any fader.
- Between one sample and the next, the real wave can pass above the sample values: that is the **true peak**. A file with sample peaks at -0.1 dBFS can go over 0 dB when converted to MP3. That is why delivery targets talk about **dBTP** and ask you to keep it below -1.
- A **peak** meter responds instantly; an **RMS** or loudness meter averages over a time window and is closer to what you perceive. You need both: the peak one so you do not clip, the loudness one to compare.
## Practice
> metronome | Start the metronome and turn your computer's overall volume up and down: notice that the digital level does not change, only what you hear.
> ayuda:Studio | Read in the Help how to arm a track and where its meter is.

# 1.2 · Frequencies: lows, mids and highs
The human ear hears, roughly, from **20 Hz** (very low) to **20,000 Hz** (very high), and with age the highs are lost. Each instrument takes up certain ranges; mixing is, to a large extent, sharing them out.
## The map
- **Sub-bass (20-60 Hz)**: felt more than heard. Electronic kick drums, synth basses. On small speakers they do not exist.
- **Bass (60-250 Hz)**: the body of the kick drum and the bass, the foundation of guitar and piano.
- **Low mids (250-500 Hz)**: the "mud". If there is too much, everything sounds cluttered.
- **Mids (500 Hz-2 kHz)**: where almost everything lives: vocals, guitars, keyboards. If it is missing, it sounds hollow.
- **High mids (2-5 kHz)**: presence and intelligibility. The ear is very sensitive here: a little too much is tiring.
- **Highs (5-20 kHz)**: brightness, cymbals, the "s" sounds of the voice, and above 10 kHz the "air".
## Fundamental and harmonics
- A note has a **fundamental** frequency (A4 is 440 Hz) and **harmonics** at 2, 3, 4... times that frequency. The harmonics decide the timbre: an A on a piano and an A on a guitar have the same fundamental and sound different because of their harmonics.
- That is why a bass with a 41 Hz fundamental (low E) can still be heard on a phone: what you hear are its harmonics at 82, 123, 164 Hz...
## Why it matters
- Two instruments in the same range mask each other. If the bass and the kick drum fight, or the guitar covers the vocals, the solution is usually in the equalization or the arrangement, not in turning things up.
## Words you will hear
- **Muddy**: too many low mids. **Nasal** or "boxy": too much around 800 Hz-1.5 kHz. **Harsh**: too much at 2-5 kHz. **Dull**: missing highs. **Air**: what is above 10 kHz.
## Going deeper
- Each time a frequency doubles you go up one **octave**. From low to high, the ear hears about 10 octaves; that is why equalizers use logarithmic scales: 100 → 200 Hz is as big a "step" as 5 → 10 kHz.
- The ear does not hear all frequencies equally: at low volume it loses sensitivity in the lows and the highs (equal-loudness contours, the ISO 226 standard). If you mix very quietly you will tend to add too much bass; if you mix very loudly, too little.
- **Masking**: a loud sound covers quieter ones at nearby frequencies, especially above it. That is why taking a little out of one track in a range sometimes makes another appear without touching it.
- The range references for each instrument are a guide: a kick drum can have its click at 2-4 kHz and its body at 50-80 Hz; a male voice has its fundamental around 100-200 Hz but its intelligibility at 2-4 kHz.
## Practice
> analysis | Open a song you like in Analyze and listen to it, noticing who takes the lows, who the mids and who the highs.
> editor | Open a song in the Audio editor, put an Equalizer on the pedalboard in the Process panel and listen to what happens when you remove the lows or the highs completely.

# 1.3 · Loudness: why volume is deceptive
Two songs with the same peak can sound at very different volumes. **Loudness** measures how loud something is perceived, and it is expressed in **LUFS** (loudness units relative to digital full scale).
## What you need to know
- **Louder always seems better**: it is a trick of the ear. That is why, to compare two versions, you have to match their loudness.
- Music platforms **normalize**: they turn down songs louder than their target. Spotify and YouTube work at around **-14 LUFS**; Apple Music, at around **-16 LUFS**. Pushing your song louder does not make it sound louder there: it only squashes it.
- **Integrated loudness** is the average over the whole song; **short-term** loudness, over the last 3 seconds.
- **True peak** (dBTP) also measures the peaks between samples, which appear when converting to MP3 or AAC. It is recommended to keep it below **-1 dBTP**.
## The measurements you will see
- **Integrated LUFS**: the figure the platforms compare.
- **LRA** (loudness range): how much the loudness changes between the soft and the loud parts. A very dynamic ballad can exceed 10 LU; a heavily compressed electronic track can stay at 3-5.
- **PLR** (peak to loudness ratio): how much room is left for the hits. The lower it is, the more squashed the song.
## In AudioMasterTool
- The Studio master shows the loudness while playing. Mastering has **Match volume when comparing** so you do not fall into the trap.
- Analyze measures the integrated loudness, the true peak and the LRA of any song: use it with your references.
## Going deeper
- LUFS follow the ITU-R BS.1770 standard: they apply a filter (K-weighting) that imitates the ear's sensitivity, with a little more weight on the highs and less on the deep lows, and average the energy. Integrated loudness also ignores silences and parts much quieter than the average (gates at -70 LUFS and -10 LU relative).
- An LU is a difference in loudness; 1 LU equals 1 dB. If your song measures -10 LUFS and the platform normalizes to -14, it will turn it down by 4 dB.
- Normalization is not the same everywhere and is not always on: some services only turn up quiet songs if there is peak headroom, and others let the listener turn it off. That is why chasing an exact number makes no sense: not overdoing it does.
- To compare your own mixes with references fairly, match their integrated loudness (or that of equivalent parts, for example both choruses) before judging.
## Practice
> mastering | Open a song in Mastering, raise the final loudness and compare with "Match volume when comparing" on and off. Notice how your opinion changes.
> analysis | Analyze two songs in very different styles (for example an acoustic ballad and an electronic track) and compare their LUFS, true peak and LRA.

# 1.4 · Formats and quality
A digital audio file stores the wave as a list of numbers. Two figures define its quality: how many numbers per second (**sample rate**) and how precisely (**bits**).
## What you need to know
- **44.1 kHz** is the rate of CDs and music; **48 kHz**, that of video. Either is more than enough for the human ear. Choose one when you start the project and do not change it.
- **24 bits** for recording and mixing: they give a huge amount of headroom and the quantization noise stays far below what is audible. **16 bits** is the final CD format.
- **WAV, AIFF and FLAC** do not lose quality (FLAC compresses losslessly). **MP3, AAC and Ogg** discard information to take up less space: fine for sharing, not for working.
- Converting an MP3 to WAV does not get back what was lost.
## Which format to use when
- **Recording and editing**: 24-bit WAV.
- **Keeping your master**: 24-bit WAV (and a FLAC copy if you want to save space).
- **CD**: 16-bit, 44.1 kHz WAV with dither.
- **Sharing**: 320 kbps MP3 or AAC. For video, whatever the platform asks for (usually AAC at 48 kHz).
## In AudioMasterTool
- The Studio records 32-bit floating-point WAV (or 24-bit, if you choose it in *Latency*). The Converter converts between formats in batches and keeps the tags.
- Mastering and the Editor export to 24- or 16-bit WAV (with dither), FLAC or 320 kbps MP3.
## Going deeper
- The sample rate sets the highest frequency that can be stored: half of it (the Nyquist theorem). At 44.1 kHz everything up to 22,050 Hz fits, above what almost anyone hears.
- Each bit adds about 6 dB of dynamic range: 16 bits give about 96 dB and 24 bits about 144 dB, more than any microphone or preamp allows. That is why at 24 bits you can record with peaks at -12 dBFS without worrying about noise.
- **Dither**: when going from 24 to 16 bits, a very low noise is added that stops the rounding from causing distortion in soft tails (reverb endings, fades). It is applied only once, in the last step.
- Working at 88.2 or 96 kHz can help some processes that generate harmonics (saturation) at the cost of more disk space and processing; most modern effects already oversample internally. To start, 44.1 or 48 kHz is the sensible choice.
- A 128 kbps MP3 usually gives itself away in the cymbals (they sound "watery" or metallic) and in reverb tails. At 320 kbps, in normal listening, it is very hard to tell from the original.
## Practice
> audio | Check in Settings what sample rate your sound card works at.
> converter | Convert a song to 128 kbps MP3 and compare it with the original on good headphones: listen to the cymbals and the reverb.

# 1.5 · Phase, polarity and stereo
Two copies of the same sound can add up or cancel out depending on how they are aligned in time. Understanding phase avoids "hollow" sounds that no equalizer can fix.
## What you need to know
- **Polarity**: flipping the wave upside down. If you add a sound to a copy of itself with inverted polarity, it cancels out completely.
- **Phase**: the time offset between two similar signals. If two microphones pick up the same guitar at different distances, the sound reaches each one at a different moment and, when you add them, some frequencies are reinforced and others cancel: it sounds hollow, as if through a tube ("comb filter" effect).
- **Stereo**: two channels, left and right. What sounds the same in both seems to be in the centre; what sounds louder in one moves to that side.
- **Mono**: many places play in mono (phone speakers, bars, some smart speakers). Your mix has to keep working when the two channels are added together.
## In AudioMasterTool
- The Audio editor lets you **invert the polarity** and **convert to mono or stereo** (in **More...**). Use it to check how your mix sounds in mono.
- In Mastering, **Mono bass** moves to the centre everything below the chosen frequency, and **Width** opens or narrows the stereo image.
- The **Doubler** and **Chorus** effects widen with small delays: if you overdo them, they can sound hollow in mono.
## Going deeper
- Cancellation depends on frequency: a 1 ms delay completely cancels 500 Hz (half a wave) and reinforces 1,000 Hz. With microphones, a distance difference of about 34 cm equals 1 ms of delay.
- The 3-to-1 rule when recording with two microphones: the second mic should be at least three times further from the first source than the first mic is, so that what it picks up from it arrives much quieter and the comb filter is barely noticeable.
- When you record a bass through a DI box and with a microphone on the amp at the same time, the two signals arrive a few milliseconds apart: if they sound thin together, try inverting the polarity of one or moving one of the takes by a few tenths of a millisecond.
- An aggressive stereo widener creates a lot of information in the **sides** (the difference between channels), which disappears when summed to mono. Always check in mono after widening.
## Practice
> editor | Open your latest mix in the Audio editor, convert it to mono with More... and compare it with the original. Undo afterwards with Ctrl+Z.

# Block 2 · Your home studio
You do not need much money, but you do need to know where to spend it and how to make the most of the room you have.

# 2.1 · The minimum to get started
With a computer, an **audio interface**, a pair of **closed-back headphones** and a **microphone** you can record a whole song.
## What you need and what for
- **Audio interface**: turns the microphone or guitar into a digital signal and back, with much less delay than the computer's sound card. Two inputs are more than enough to start.
- **Closed-back headphones**: for recording, because they do not let the sound of what you are listening to leak into the microphone.
- **Microphone**: a large-diaphragm condenser is versatile for vocals and acoustic instruments; a dynamic one copes better with a noisy room or a loud amplifier.
- **MIDI keyboard** (optional): to play virtual instruments and write parts.
- **Cables and stand**: a good mic stand and decent cables avoid noise and bumps. A pop filter for vocals.
## What to look at when choosing an interface
- **Inputs**: how many things you will record at once. For one person on their own, two inputs (a mic input with **48 V phantom power** for condensers and a **Hi-Z** instrument input) cover almost everything.
- **ASIO driver** on Windows: essential for playing with little delay.
- **Outputs**: two for the monitors; four if you want to DJ with separate headphones on the DJ decks.
## Latency
- **Latency** is the delay between playing and hearing it. It depends on the **buffer size**: smaller means less delay but more work for the computer.
- For recording, use a small buffer (128 or 256 samples). For mixing, a larger one. If you hear dropouts or clicks, increase it.
- On Windows, your interface's **ASIO** device type gives the least delay.
## In AudioMasterTool
- **Settings** shows the device type, the sound card, the active inputs and outputs and the buffer size. The status bar at the bottom shows the latency in milliseconds.
- **Devices** lets you check that each input receives signal: play and watch which meter moves.
## Going deeper
- Working out a buffer's latency: samples ÷ sample rate. 256 samples at 48 kHz are 5.3 ms; 128 are 2.7 ms. The total round-trip latency adds input, output and whatever the driver adds, so it is usually a little more than double.
- With less than about 10 ms round trip almost nobody notices the delay when playing; above 20 ms, playing with live effects becomes uncomfortable.
- The **direct monitoring** of many interfaces (a knob that mixes the input with what comes out of the computer) gives zero latency, but without the program's effects. It is the best option for recording vocals if the computer cannot cope with small buffers.
- What improves a home recording most, in order: the performance, the room, the microphone placement, the microphone and, last of all, the interface.
## Practice
> audio | Choose your interface in Settings and try several buffer sizes.
> devices | Connect your keyboard or interface and check that they appear in Devices.

# 2.2 · The room
The room is as much a part of the sound as your gear. In an empty room with flat walls the sound bounces around and that bounce gets recorded, and it cannot be removed later.
## For recording
- The "deader" the area around the microphone sounds, the better: rugs, thick curtains, a sofa, bookshelves with books arranged unevenly.
- A trick that works: record the vocal in front of an open wardrobe full of clothes, or with thick blankets hanging behind and to the sides.
- Avoid the exact centre of the room and the corners, and switch off anything noisy (fan, a nearby fridge, the computer if you can move it away).
## For listening
- The first reflections off the side walls and the ceiling, between you and the speakers, are the most misleading. An absorbing panel or a bookshelf at those points helps a lot.
- Corners build up bass: if your speakers are right against one, you will hear more bass than there is (and mix with too little).
- Place the desk symmetrically between the side walls: if one speaker is next to a wall and the other is in the open, the stereo image gets skewed.
## How to check it with your ears
- Clap loudly where you are going to record. If you hear a metallic "ring" or an echo that takes a while to die away, that area needs absorption.
- Speak a hand's width from the microphone and record a few seconds; listen on headphones. If it sounds "like a bathroom", hang blankets or move.
## Going deeper
- Soft, thin materials (curtains, blankets) mainly absorb mids and highs; the lows need thick materials (panels of 10 cm or more, bass traps in the corners). That is why a room full of thin foam sounds "dead" but still booms in the lows.
- Absorbing is not the same as isolating: panels improve how the room sounds, but they do not stop street noise coming in or yours getting out. Isolation requires mass and airtight walls.
- **Standing waves** (room modes) make some low notes sound much louder at certain points in the room and others almost disappear. Moving half a metre can change the bass you hear; look for the listening position where the bass sounds most even.
- For mixing, good open-back headphones in a bad room often give better results than speakers in that same room; ideally, combine both (lesson 2.3).
## Practice
> studio | Record a few seconds of speech in two different places at home (an empty room and next to a wardrobe full of clothes) and compare them on headphones.

# 2.3 · Listening well
You mix what you hear. If what you hear is distorted, your mix will come out distorted the other way.
## Speakers and headphones
- **Studio monitors** aim to sound flat. Place them forming an equilateral triangle with your head, with the tweeters at ear height.
- **Headphones** show details that slip past on speakers, but they exaggerate stereo separation and are misleading in the lows. If you mix on headphones, check on speakers.
- Listen at a moderate volume, roughly that of a conversation. Very loud is tiring, misleading and damages your hearing.
## References
- Keep two or three songs in your style at hand that sound the way you want yours to sound. Listen to them often during the mix, at the same loudness.
- Check your mix in several places: headphones, phone speaker, car. If it sounds good on all of them, it is good.
## Take breaks
- The ear gets used to things within a few minutes. Take a break every hour and make the important decisions with fresh ears, ideally the next day.
## In AudioMasterTool
- Open your references in **Practice** or **Analyze** while you mix, and compare them with your export at the same loudness (Mastering has **Match a reference** and comparison at equal volume).
## Going deeper
- A typical listening level for mixing is around 75-85 dB SPL at the listening position; working many hours above 85 dB damages your hearing and also changes your perception of lows and highs (lesson 1.2).
- Closed-back headphones usually have more bass and a narrower image; open-back ones are more natural but can be heard outside, so they are no good for recording with a microphone.
- A good habit: choose a reference volume, mark it on your interface's knob and always go back to it. That way your balance decisions are comparable from one day to the next.
- Listen to your mix from the doorway or from another room: what "sticks out" from a distance (a very loud vocal, harsh cymbals) is usually what really sticks out.
## Practice
> practice | Load your reference song in Practice and listen to it in three different places. Note what changes in each one.

# 2.4 · Tuning and keeping time
Two habits that save hours of editing: tune before every take and always record with a metronome.
## Tuning
- Strings go out of tune with heat and use. Tune before every take, not only at the start of the session.
- Play all instruments to the same reference (A at 440 Hz, unless the song calls for another).
- On guitar, tune up to the note (if you overshoot, go a little lower and come back up): the string stays more stable.
## Tempo
- Decide the tempo before recording. If you do not know it, play the song and use the metronome's **tap tempo**.
- Recording with a metronome lets you cut, copy and paste bars, use the drum machine and line up takes. Without it, all of that gets much harder.
- A metronome with subdivisions (eighth or sixteenth notes) helps at slow tempos, where it is easy to rush between clicks.
## In AudioMasterTool
- The **Tuner** has ready-made tunings and an A4 adjustable from 415 to 466 Hz. If you are going to play over a recording that is not at 440, **Analyze** tells you what it is at.
- The **Metronome** has accents per beat, subdivisions and tap tempo; the Studio's sounds while recording and never ends up in the take.
## Going deeper
- Each cent is a hundredth of a semitone. Differences of 5-10 cents between instruments are already noticeable as a "dirty" sound in chords, especially with distortion.
- Guitar tuning also shifts as you play: if you press the frets hard or use new strings, chords go slightly sharp. Tune in the position you are going to play in.
- If a song goes "by feel" and the click bothers you, record a free guide track, measure its tempo and then record the rest against the metronome; or simply record everything without a click and give up editing by bars. Both options are valid, but decide beforehand.
- Typical tempos as a guide: ballad 60-80 BPM, mid-tempo pop 90-120, rock 110-140, house 120-128, drum and bass 170-175. They are references, not rules.
## Practice
> tuner | Tune your instrument with the tuner.
> metronome | Find the tempo of one of your songs with tap tempo and play it with the metronome.

# 2.5 · Staying organized and losing nothing
Losing a good take because a drive fails or because you cannot find a file is one of the worst experiences for a home musician. A little order prevents it.
## What you need to know
- One folder per song, with a clear name and a date if needed. Inside, the project and nothing else mixed in.
- Name tracks and exports so that they make sense in a year's time: "Song - mix 3 - louder vocal.wav" says much more than "final_final2.wav".
- **Backups**: the 3-2-1 rule is a good guide: three copies, on two different media, one of them away from home (in the cloud or at someone else's place).
- Save the important versions of the mix instead of overwriting: if tomorrow yesterday's sounds better, you will want to have it.
## In AudioMasterTool
- All your work goes into **Documents\AudioMasterTool**: projects, scores, beats, exports, separations. Copying that folder is making the backup.
- Each Studio project is a folder with its **project.xml** and the **Audio** subfolder with the takes. To take a project to another computer, copy the whole folder.
- Takes are saved automatically when you finish recording; the rest of the changes, with **Save**.
## Going deeper
- The program settings are kept separately, in %APPDATA%\AudioMasterTool; you do not need to copy them so as not to lose work, but you do if you want to keep your preferences.
- The instruments from the downloadable library can be downloaded again; your recordings cannot. In your backups, prioritize what cannot be repeated.
- Before a long editing session, duplicate the project folder: if something goes wrong (for example you delete a take and save), you will have the previous state.
## Practice
> studio | Create a project with a clear name, record a few seconds and find the project folder and its takes in Documents\AudioMasterTool\Proyectos.
> ayuda:Where everything is saved | Read in the Help where the program saves each thing.

# Block 3 · Writing and arranging
Good production does not save a weak song, but a well-arranged song almost produces itself.

# 3.1 · Key and chords
The **key** is the set of notes a song moves within. In a major key there are seven "home" chords that sound good together.
## What you need to know
- In C major, the home chords are C, Dm, Em, F, G, Am and B diminished. They are numbered with Roman numerals: **I, ii, iii, IV, V, vi, vii°**.
- The **I** is home (rest), the **V** asks to go back home (tension) and the **IV** is an intermediate step. Thousands of songs have been made with I, IV, V and vi.
- Each major key has a **relative minor** with the same notes (C major and A minor): it lets you change the colour without leaving home.
- The **circle of fifths** orders the keys: neighbouring keys share almost all their notes, which is why modulating to a neighbour sounds natural.
## How a chord is built
- A basic chord (triad) stacks notes skipping one each time: in C major, C-E-G. If the distance from the first to the second is 4 semitones, the chord is **major**; if it is 3, **minor**.
- The **seventh** adds another note on top (C-E-G-B = Cmaj7; G-B-D-F = G7). It gives a jazzy colour or more tension.
- A chord with another note in the bass is written with a slash: **C/E** is C with E in the bass (an inversion).
## Progressions that work
- **I - V - vi - IV** (C - G - Am - F): the basis of a huge amount of pop.
- **vi - IV - I - V** (Am - F - C - G): the same one from another starting point, more melancholy.
- **I - IV - V - I**: classic rock, folk and country.
- **ii - V - I** (Dm7 - G7 - Cmaj7): the engine of jazz.
## In AudioMasterTool
- **Compose** generates progressions by style or with harmony rules, shows you the degrees and the colour of each chord (green at rest, amber moving away, red asking to return) and how it is played on guitar and piano. The **circle of fifths** shows the key signature, the scale and the seven chords of each key.
## Going deeper
- In minor, the home chords (natural A minor) are Am, B°, C, Dm, Em, F and G. It is common to change Em for **E major** (from harmonic minor): with it, the V once again asks strongly to resolve to the tonic.
- Tonal function: chords are grouped by what they do. Tonic (I, vi, iii), subdominant (IV, ii) and dominant (V, vii°). Replacing a chord with another of the same function changes the colour without breaking the path of the progression.
- Inversions smooth out the bass movement: C - G/B - Am makes the bass step down (C, B, A) instead of jumping.
- The **harmonic rhythm** (how often the chord changes) matters as much as the chords: the same I-V-vi-IV changing every bar or every two beats gives songs with very different energy.
## Practice
> compose | In Compose, generate a progression in a style you like, listen to it and try changing one chord for another home chord.

# 3.2 · The structure of a song
Structure organizes the energy: build up, release, rest and come back stronger.
## The typical parts
- **Intro**: sets the mood. Keep it short: the listener decides in seconds whether to keep listening.
- **Verse**: tells the story. Contained energy.
- **Pre-chorus** (optional): raises the tension towards the chorus.
- **Chorus**: the main idea, what people remember. More energy, more instruments, the vocal higher.
- **Bridge**: something new (different chords, rhythm or melody) so that the last chorus surprises again.
- **Ending**: a clear close or a fade.
## Common structures
- **Pop**: intro - verse - chorus - verse - chorus - bridge - chorus - ending.
- **Song with pre-chorus**: verse - pre - chorus, twice, and a bridge.
- **Dance music**: intro - build - drop - breakdown - build - drop - ending, in blocks of 8 or 16 bars.
## Contrast
- Make each part distinct: take instruments out of the verses so the chorus grows. Silence is part of the arrangement too.
- The second verse usually has a little more than the first (a new instrument, a fuller rhythm) so that the song moves forward.
## In AudioMasterTool
- In the **Studio**, mark each part with the loop to rehearse it; with **Copy** and **Paste** by sections you can repeat a whole chorus on all tracks at once.
- In the **Drum machine**, one pattern per section and song mode to chain them.
## Going deeper
- Parts usually last 4, 8 or 16 bars because the ear groups in powers of two. Breaking that on purpose (a 6-bar verse, a single bar of 2/4 before the chorus) surprises, but use it with intention.
- The "hook" should appear early: in today's pop the chorus often arrives before the first minute.
- A useful way to plan the energy: score each section from 1 to 10 and draw the curve. If it is flat, there is not enough contrast; if the peak comes at the start, the song deflates.
- Transitions (a drum fill, a reversed cymbal, one beat of silence) tell the listener that something is changing. A clear transition makes the chorus "land" even if it does not change that much.
## Practice
> studio | Create a project and mark each part of your song with the loop to rehearse them separately.
> score | Write the lyrics and chords of your song as a score with chord symbols.

# 3.3 · Rhythm
The rhythm section holds everything up. A simple, steady rhythm works better than a complicated, unstable one.
## What you need to know
- In 4/4, the **kick drum** usually marks the strong beats (1 and 3, or all four in dance music) and the **snare** the weak ones (2 and 4).
- The **hi-hat** or cymbals mark the subdivision (eighth or sixteenth notes) and give the character.
- **Swing** delays the even notes of each beat: it goes from straight (50 %) to very bouncy (75 %). A little swing lets a programmed rhythm breathe.
- Vary the **velocity** of the hits: a rhythm with all hits equal sounds like a machine.
- Change the pattern in each part (simpler in verses, fuller in choruses) and use fills to announce the changes.
## Starting patterns
- **Rock/pop**: kick on 1 and 3, snare on 2 and 4, hi-hat in eighth notes.
- **Four on the floor** (house, disco): kick on all four beats, open hi-hat on the offbeats.
- **Half time** (ballad, trap): the snare only on 3; the tempo "feels" halved.
- **Shuffle / blues**: triplet subdivision, with the middle note silent.
## In AudioMasterTool
- The **Drum machine** has 42 factory rhythms with their tempo, normal, accented and soft hits, swing from 50 to 75 % and any time signature. With **Follow the studio** it plays in sync with the project.
## Going deeper
- A human **groove** is not just swing: the kick is usually dead on, the snare a hair behind ("laid back") and the hi-hat with velocities that rise and fall. Imitate that with the velocities: hi-hat alternating accented and soft, snare always strong.
- **Ghost notes**: very soft snare hits between the strong ones. They are the difference between a funk rhythm and a flat one.
- **Syncopation** (hits on the offbeat) creates drive: a kick on the "and" of 2 before the snare pushes the bar forward.
- In odd time signatures (7/8, 5/4), group the beats in blocks of 2 and 3 (7/8 = 2+2+3) and put the kick at the start of each group: that way they make sense.
- The drum rhythm and the bass rhythm must fit together: the bass usually reinforces the kicks (lesson 3.4).
## Practice
> drums | Program a verse pattern and a chorus pattern in the Drum machine, try different swing amounts and build the song with song mode.

# 3.4 · Arranging: everything in its place
Arranging is deciding what plays at each moment. A good arrangement leaves room for the vocal and stops the instruments treading on each other.
## Three ways to leave room
- **Register**: if the guitar strums in the same range the voice sings in, it covers it; move it up an octave, use barre chords higher up or simplify.
- **Time**: when the voice sings, the rest accompanies; in the gaps in the vocal, an instrument can answer.
- **Density**: not everything at once. A few well-chosen parts sound bigger than many.
## Layers
- A typical song has: rhythm section (drums and bass), harmony (guitars, keyboards), melody (vocal) and ornaments (backing vocals, effects, countermelodies). Check that each layer has a role.
## The bass
- The bass joins rhythm and harmony: it usually plays the root of each chord and follows the kick drum hits.
- In the verses it can stick to long notes; in the chorus, eighth notes or a busier pattern. A step through the neighbouring note just before the chord change gives movement without getting in the way.
## In AudioMasterTool
- Write parts on **MIDI tracks** with the piano roll: it is easy to try moving a part up an octave or removing notes.
- **Instruments** and the **Library** give you free pianos, strings, winds and basses to try out sounds.
## Going deeper
- **Voicings**: the same harmony with the notes spread out differently changes the space a lot. A piano with chords in the middle of the keyboard clashes with the vocal; with the left hand only in low octaves and the right above the vocal, it leaves room.
- **Countermelodies** work best when they move opposite to the vocal: if the vocal goes up, the countermelody goes down; if the vocal holds long notes, the other one moves.
- Doubling a line in octaves (guitar and piano playing the same thing an octave apart) makes it bigger without muddying it; doubling it in unison with very different sounds can sound out of tune.
- You can arrange by "subtracting": record or write more than you need and remove things until what remains is essential.
## Practice
> instruments | With a virtual instrument, play an accompaniment part that leaves the gaps in the melody.
> studio | On a MIDI track, write a bass line in the piano roll that follows the kick drum.

# 3.5 · Learning from the songs you like
Producers learn by copying: analysing how the songs they admire are made.
## How to listen to a song as a producer
- What tempo and key is it in? What chords does it use?
- How many parts does it have and how long does each last? What comes in and what goes out in each part?
- Where is each instrument from left to right? What is up front and what is in the background?
- How does the vocal sound: dry or with reverb, doubled, with backing vocals?
## Tools to study it
- **Analyze** extracts tempo, key and chords, and takes them to a score.
- The **Stem separator** isolates vocals, drums, bass and the rest so you can listen to them separately, and **Checked ones to score** transcribes them all at once.
- **Practice** slows down a passage without changing the pitch.
## A method
- Make a map of the song with the seconds of each part. Underneath, one row per instrument marking where it plays. You will see the arrangement at a glance.
- Copy the structure and the density for your next song, not the melody: learning from others is legitimate; copying their work is not.
## Going deeper
- Automatic analyses are sometimes wrong: the tempo can come out double or half, and chords with a lot of distortion or very loud vocals fail. Always check with your ear and with the instrument in your hands.
- Listen in mono and at a very low volume: what remains is the essence of the mix (usually vocal, kick, snare and bass).
- Separating the tracks lets you study details that only engineers used to hear: how much reverb the vocal has, what the bass does under the chorus, where the backing vocals are. Use the karaoke to sing or play along and compare your take.
## Practice
> analysis | Analyze a song you like and write down its tempo, key and progression.
> separator | Separate its tracks and listen to just the drums and the bass: that is how you see how they fit together.

# 3.6 · Melody and lyrics
The melody is what people hum. A good melody over a simple progression is worth more than a brilliant progression without a melody.
## What you need to know
- **Chord notes** on the strong beats and passing notes in between: that way the melody sounds "inside" the harmony.
- **Repetition with variation**: repeat a short phrase (a motif) and change the ending the second time. That is what makes a melody memorable.
- **Register**: the chorus usually sits higher than the verse; that alone gives energy.
- **Rhythm of the melody**: phrases that start on the offbeat or after a rest sound more natural than ones that always start on beat 1.
- **Breaths**: leave gaps to breathe and for the instruments to answer.
## The lyrics
- They should be understood when sung: the stressed syllables of the words should fall on the strong beats of the music.
- Open vowels (a, o) are easier to sing on long, high notes than closed ones (i, u).
- The chorus sums up the idea; the verses tell the details.
## In AudioMasterTool
- Write the melody in **Scores** or on a MIDI track in the **Studio** and listen to it over the progression.
- Use the **Metronome** or a loop of the progression and sing over it, recording ideas: most good melodies come from improvising.
## Going deeper
- **Contour**: draw the melody as a line. Those with a clear high point (the highest note) near the end of the phrase usually work.
- **Tension and resolution**: a note outside the chord on a strong beat (an appoggiatura) that resolves to a chord note adds emotion; it is a device used a lot in ballads.
- **Comfortable range**: check the singer's range before fixing the key. Changing the key by one or two semitones can turn a strained chorus into one that sounds easy.
- **Prosody**: if the lyrics talk about something rising ("fly", "shout"), let the melody rise there. It seems naive, but the listener notices.
## Practice
> compose | Loop a progression in Compose and sing three different melodies over it; keep the one you remember the next day.
> score | Write the chosen melody in Scores and listen to it with the piano.

# 3.7 · Harmony beyond the basics
You can write almost anything with the home chords, but a few more devices add colour and surprise.
## Devices that work
- **Borrowed chords**: taking a chord from the parallel minor key while in major. In C major, **F minor** (iv) or **B flat** (bVII) give a nostalgic or epic colour.
- **Secondary dominants**: the V of another chord. In C major, **A7** leads strongly to Dm (it is the V of ii); **E7** leads to Am.
- **Suspensions**: replacing the third with the fourth (sus4) or the second (sus2) leaves the chord "in the air"; resolving to the third afterwards gives movement.
- **Pedal**: holding a low note while the chords change above it builds tension.
## Changing key
- **Modulating to a neighbour** on the circle of fifths sounds natural.
- **Raising the last chorus by a semitone or a tone** is a pop classic for a final push. Prepare it with the V of the new key.
## In AudioMasterTool
- In **Compose**, right-clicking a chord offers to replace it with another chord in the key, with a seventh, suspended, or from **Borrowed and secondary dominants**. The **circle of fifths** shows you the neighbouring keys.
## Going deeper
- **Modes**: the major scale starting on another degree. Dorian (from ii) is a minor with a major sixth, widely used in funk and rock; Mixolydian (from V) is a major with a minor seventh, very much a rock and blues sound. Compose has all these scales.
- **Tritone substitution** (jazz): replacing a V7 with the seventh chord a tritone away (G7 with Db7) gives a chromatic bass line to the tonic.
- **Andalusian cadence**: Am - G - F - E, with the final E major. It is the heart of a lot of Spanish music and of flamenco.
- Not every device works in every style: a secondary dominant in a trap track can sound out of place. Listen to how songs in your style are harmonized.
## Practice
> compose | In a Compose progression, replace a chord with one borrowed from the minor mode and compare the two versions.

# 3.8 · Producing for the style
Each style has conventions of tempo, instruments, sound and structure. Knowing them helps you follow them or break them on purpose.
## Some conventions
- **Pop**: clear structure, early chorus, vocal very upfront and clean, punchy drums, usually 90-120 BPM.
- **Rock**: guitars doubled left and right, drums with room sound, overdriven bass that blends with the guitars.
- **Urban / trap**: half time (snare on 3), hi-hat in sixteenth notes and fast triplets, a long 808 bass acting as both kick and bass, vocal with noticeable tuning.
- **Dance music**: kick on quarter notes, a bass that leaves room for the kick, a structure of builds and drops, everything designed to sound on a big system.
- **Acoustic / singer-songwriter**: few tracks, performance and natural room; gentle compression so as not to lose the dynamics.
## In AudioMasterTool
- The **Drum machine** has factory rhythms by style; **Easy voice** has styles such as "Modern pop", "Trap / urban" or "Ballad"; **Mastering** has starting styles by genre.
## Going deeper
- The 808 bass is an almost sine wave tuned to the note: it has to be **in tune with the key** of the song. If the kick and the 808 play at the same time, one of them must give way (take lows out of one or make them hit on the same note).
- In rock, doubling the rhythm guitar (recording two different takes and panning them left and right) sounds much wider than copying the same take to both sides, which sounds mono.
- In electronic music, energy is managed by taking elements out and putting them back, not by turning up: a drop hits because the kick and the lows were removed before it.
- Choose two or three reference songs in the style and analyse them (lesson 3.5) before starting: tempo, key, instruments, structure and final loudness.
## Practice
> drums | Load two factory rhythms of different styles in the Drum machine at the same tempo and listen to how the feel changes.
> analysis | Analyze a reference song in your style and write down its tempo, key and loudness.

# Block 4 · Recording
Recording sets the quality ceiling of your song. What is recorded well hardly needs fixing afterwards.

# 4.1 · Preparing the session
Ten minutes of preparation save an afternoon of problems.
## Before recording
- Create the project with a clear name and decide the **tempo** and **time signature**.
- Record a **guide track** first: the whole song, simple (vocal and guitar or piano), with a metronome. Everything else is recorded over it, and it is then deleted or replaced.
- Order the tracks and name them. In a month you will not remember what "Track 7" was.
- Turn on the **count-in** to have a bar or two before you come in.
## During the session
- Listen on headphones so that the metronome and the mix do not get into the microphone.
- Record **dry**: the Studio always does. Effects are added afterwards and can be changed whenever you want.
- Note which take went well while you record: later you will not have to listen to all of them.
## Usual order
- Guide → drums (or drum machine) → bass → guitars and keyboards → lead vocal → backing vocals and ornaments. The rhythm section first, because everything else rests on it.
## In AudioMasterTool
- In the **Studio**: **New**, set tempo and time signature, add one track for each thing you record, arm it and record with **R**. **Latency** is compensated automatically.
## Going deeper
- If you are going to use the Drum machine, program the drums before recording the rest, even if only provisionally: playing over drums gives a better groove than playing over a click.
- Record the guide with the final structure. Changing the structure later means moving every track (it can be done with **Remove time** and **Insert silence**, but it is better avoided).
- Set up the musician's monitoring (even if it is you): metronome at a volume you can hear without it being annoying, the vocal a little above, and no distracting effects.
## Practice
> studio | Create a project, set the tempo and record a guide track of your song with a count-in.

# 4.2 · The right input level
The recording level is set with the interface's **gain**, not with the track fader.
## The rule
- Set the gain so that, in the loudest parts, the peaks land roughly between **-12 and -6 dBFS**. With 24 bits there is plenty of headroom and the noise stays far away.
- If the red mark lights up, lower the gain and try again: digital clipping cannot be fixed.
- Set it with the real performance: people sing and play louder in the good take than in the test.
## Typical mistakes
- Recording very quietly "just in case": it is not serious with 24 bits, but there is no need to exaggerate either.
- Raising the track fader to "record louder": the fader only changes what you hear, not what is recorded.
- Leaving the interface's pad or internal limiter on without knowing it: they can leave the signal weak or squashed.
## In AudioMasterTool
- The armed track shows the input level and leaves a **red mark** for a few seconds if it reaches the maximum.
## Going deeper
- The noise floor of a good interface is below -100 dBFS; with peaks at -12 dBFS you have about 90 dB of distance, far more than the difference between the softest and loudest part of any song.
- Instruments with very fast transients (snare, percussion, strummed acoustic guitar) have much higher peaks than they seem to: leave more headroom with them (peaks around -10/-12) than with a synth or a distorted guitar (which is already compressed).
- If you sing with big changes in intensity (whispers and shouts), set the level for the shouts and accept that the whispers will be quiet: they will be brought up in the mix.
## Practice
> studio | Arm a track, sing or play the loudest part of your song and adjust the interface gain until the peaks sit in that range without the red mark.

# 4.3 · Recording vocals
The vocal is what people listen to most. It deserves the best possible take.
## Placement
- A hand's width (15-20 cm) between the mouth and the microphone is a good starting point. Closer gives more bass and intimacy; further away, more room.
- Use a **pop filter** (or a stocking over a hoop) to stop the "p" and "b" sounds.
- Always keep the same distance during the take.
- On very loud notes, the singer can lean back a little: it compensates for the excess level naturally.
## The performance
- Warm up your voice and drink water. Sing standing up if you can.
- The singer should hear well in the headphones: a comfortable mix, with a little reverb only in the monitoring, improves the performance.
- Record several complete takes and then choose the best of each (lesson 4.6). But not endless ones: the emotion is gone by take twenty.
## In AudioMasterTool
- The vocal is recorded dry; the pedalboard's **Easy voice** then applies tuning, ambience and character styles, and everything can be changed without singing again.
## Going deeper
- **Proximity effect**: directional microphones boost the lows the closer the source is. Useful for thin voices; with deep voices, move back or take lows out afterwards.
- Point the microphone at the mouth but slightly off-axis (a few degrees towards the nose or chin) to reduce the bursts of air without losing clarity.
- A condenser microphone picks up a lot of room; in an untreated room, a dynamic one at close range can sound more professional.
- **Doubles and backing vocals**: if you want to double the vocal, record a real second take singing exactly the same; the Doubler simulates it, but the real take sounds more natural. For backing vocals, change the distance or the microphone slightly so they do not sound identical to the lead.
- Record the verses first, while the voice is fresh for the intimate parts, and the loud choruses at the end of the session, or the other way round if the singer needs to warm up; what matters is not wearing out the voice before the key part.
## Practice
> studio | Record three takes of a verse vocal at the same distance and another one closer. Compare how the sound changes.
> ayuda:Vocals: tuning and effects | Read what you can do with the vocal after recording it.

# 4.4 · Recording guitar and bass
You can record with a microphone in front of the amplifier or by plugging the instrument directly into the interface.
## Direct to the interface
- Plug the guitar or bass into the instrument input (high impedance, "Hi-Z" or "Inst") of your interface.
- It is recorded clean, and on the pedalboard you add the **Amplifier** (with its cabinet on) and whatever pedals you want. Since it is recorded dry, you can change the sound afterwards.
- For bass, a gentle **Compressor** evens out the notes and an **Equalizer** tidies up the lows.
## With a microphone
- A dynamic microphone right against the speaker grille, pointing near the centre of the cone, gives a bright sound; towards the edge, a darker one. Try a few centimetres either way.
- Acoustic guitar: the microphone at about 20-30 cm, pointing at where the neck meets the body, not at the sound hole (which booms).
## Always
- Strings in good condition and tuning before every take.
- Play with the same intensity in all the takes you are going to combine.
## In AudioMasterTool
- The pedalboard's **Guitar** and **Bass** presets are good starting points. Listen to the input with the effects using the track's headphones button; remember that it is recorded dry.
## Going deeper
- Recording direct to the interface and "re-amping" afterwards with effects is the most flexible way: you can change amplifier when the mix is well along and you know what it needs.
- A distorted guitar sounds bigger with less gain than you think: too much saturation compresses and takes away definition. Try lowering the gain and doubling the take (lesson 3.8).
- For bass, playing with fingers or a pick changes the attack a lot. A pick is heard better in dense rock mixes; fingers give a rounder sound for pop and soul.
- Cable noise and hum: move the guitar away from the monitor and the computer, and turn your body; single-coil pickups pick up more mains hum than double ones (humbuckers).
## Practice
> studio | Record the guitar direct, put your favourite guitar preset on it in the pedalboard and then try other presets on the same take.

# 4.5 · Keyboards and virtual instruments
A MIDI track does not record sound: it records which notes you played, when and how hard. That lets you correct them and change instrument without playing again.
## What you need to know
- Record the part on a MIDI track and choose its sound afterwards: the built-in synth, the drum kit, an SFZ, a SoundFont or a VST3 plugin.
- **Quantize** moves the notes onto the grid. At 100 % everything is exact and can sound robotic; at 50 % it is half corrected and keeps the human touch.
- Check the **velocity** of the notes in the piano roll: variations in velocity are the expression.
- If you do not play keyboards, you can write the notes with the piano roll's pencil.
## In AudioMasterTool
- **Track → MIDI track**, choose the sound with the gear icon, arm and record. Double-clicking the take opens the **piano roll**: **Q** quantizes, the arrows transpose and the strip at the bottom changes the velocity.
- The sustain pedal is turned into longer notes when recording.
## Going deeper
- Quantize to the smallest note value you played: if you quantize a part with eighth notes to quarter notes, the notes pile up in the wrong place.
- Many pieces sound better without quantizing the left hand (or the bass) and quantizing only what sounds out of place.
- Virtual strings and winds sound more real if you write as a musician would play: notes with beginnings and endings that overlap a little (legato), breaths in the winds and changes of velocity along the phrase.
- For hand-written drums, vary the velocities (lesson 3.3) and do not put hits at exactly the same position that a drummer could not play at once (three cymbals and two toms with two hands).
## Practice
> studio | Record a piano part on a MIDI track, quantize it at 50 % and try two different sounds.
> content | Download a free piano or drum kit from the Library for your MIDI tracks.

# 4.6 · Multiple takes and choosing the best
Almost no perfect take comes out in one go. You record several and build the good one from pieces of each: that is **comping**.
## How to do it
- Record the same part several times in a row on the same track, with the loop set if you like.
- Listen to each take phrase by phrase and note which is best in each section.
- Build the final take by choosing the pass for each piece. The cuts get a very short fade so they cannot be heard.
## Criteria
- Choose first by **emotion and performance**, then by tuning and timing. A small tuning problem can be corrected; a take without intention cannot.
## In AudioMasterTool
- Right-click the section → **Choose the take for this section**: the chosen pass plays in that section, in the whole loop or all the way through.
## Going deeper
- Cut at breaths or just before a hard consonant (a "t", a "p"): the joins are not noticeable there.
- Be careful mixing takes with different intensity or distance from the microphone: even if each phrase is good, the whole sounds "patched together".
- Three or four complete takes are usually enough. If it is not there after six, the problem is usually the preparation (the part is not rehearsed or the key does not suit the singer), not the take.
## Practice
> studio | Record three passes of a verse and build the best one by choosing the take for each section.
> ayuda:Studio | Review the "Choosing the best take (comping)" section in the Help.

# 4.7 · Drums: program them or record them
The drums define the sound and the energy of almost any modern song. At home the most practical thing is to program them; recording them well needs a room and lots of microphones.
## Programming them so they sound human
- Start from a simple factory pattern and modify it: it is quicker than starting from scratch.
- **Velocities**: hi-hat alternating strong and soft, snare always strong, soft ghost notes.
- **Variations**: a different pattern every 4 or 8 bars, fills before each section, a crash on the first beat of the chorus.
- **Swing**: 52-58 % is enough to remove stiffness in many styles.
## If you record them
- With few microphones: one on the kick, one on the snare and a pair above (overheads) give believable drums. The overheads are the basis; the rest reinforce.
- Tune the heads first; no equalizer fixes an out-of-tune snare.
## In AudioMasterTool
- The **Drum machine** has 16 patterns per song, song mode, swing and kits (synthesized or from the library). With a **Drum machine** track in the Studio it records aligned, or with **To the studio** it is added as a track.
- On a MIDI track with the built-in drum kit (or one from the library) you can write the drums note by note in the piano roll, with the name of each piece.
## Going deeper
- The library kits (Big Rusty Drums, Muldjord Kit and others) are loaded as the instrument of the Drum machine or of a MIDI track; they use the General MIDI notes (36 kick, 38 snare, 42 hi-hat...).
- In recorded drums, phase between microphones matters: if the kick loses body when you bring up the overheads, try inverting the polarity of one microphone (lesson 1.5).
- For rock mixes, a lot of the "size" of the drums comes from the room. With programmed drums, a short Reverb on the snare helps create that feeling.
## Practice
> drums | Load a factory rhythm, change the hi-hat velocities so it alternates strong and soft, and add a fill in the last bar.
> studio | Take the drums to the Studio with To the studio and record a bass over them.

# Block 5 · Editing
Editing gets the tracks ready for the mix: clean, in place and in tune. Done well, it goes unnoticed.

# 5.1 · Cleaning up the tracks
Noises, loud breaths, clicks at the cuts and silences with hum add up and muddy the mix.
## What is done
- Trim the start and end of each take and delete the stretches where the instrument does not play.
- Add short **fades** at the edges of each piece to avoid clicks.
- Vocal breaths: do not remove them all (it sounds artificial); lower the ones that bother you with the take volume.
- For a constant noise (hum, fan), the **Audio editor** has **Remove noise**: it learns the noise from a stretch where there is only noise and subtracts it from the rest.
- The pedalboard's **Noise gate** silences whatever falls below a threshold between phrases.
## In AudioMasterTool
- In the **Studio**: drag the edges of the take to trim, **S** to split, the amber handles at the top for fades and right-click → **Take volume** to lower a piece (for example a breath you have split off).
- In the **Audio editor**: select the noise, **Remove noise... → Learn the noise from the selection**, and apply it to the rest.
## Going deeper
- A click at a cut appears when the wave jumps suddenly from one value to another. A fade of a few milliseconds (2-10 ms) removes it without the fade being noticeable.
- Noise reduction is a compromise: the more reduction, the more it shows in the sound ("watery", metallic). Better to remove 6-10 dB of noise unnoticeably than 20 dB and ruin the vocal.
- A noise gate with the threshold too high eats the ends of notes and soft beginnings. Set the threshold by listening to the tails, and use enough release (100-200 ms on vocals) so it does not cut off abruptly.
- Cleaning silences by hand (split and delete) is slower than a gate, but it never gets it wrong: on lead vocals it is usually worth it.
## Practice
> editor | Open a take with background noise in the Audio editor, learn the noise from a silence and remove it. Compare before and after.

# 5.2 · Fixing the timing
A take slightly ahead of or behind the rest takes the punch out of the song.
## What is done
- Move the takes with the **grid** on so they fit the bar. With Shift they move freely for fine adjustments.
- Split a take where a phrase comes in late and move just that phrase.
- On MIDI tracks, **quantize** (lesson 4.5).
- Do not make everything perfectly square: the small human looseness is part of the style. Fix what is noticeable.
## How to tell what is off
- Listen to the track on its own with the metronome: hits that do not line up are heard as a "flam" (two hits almost together).
- Zoom in on the waveform: the attacks (the start of each note) should fall on the grid lines or very close.
## In AudioMasterTool
- In the **Studio**, choose in **Grid** whether takes snap to the bar, the beat or half or quarter beats; **Shift** moves without the grid.
## Going deeper
- Offsets of less than 10 ms are rarely noticed as "out of time"; between 10 and 30 ms they start to feel as if the part is "ahead" or "behind"; more than 30 ms usually sounds like a mistake.
- When you move a piece of a take, leave a short fade at both cuts and check that there is no audible gap or overlap.
- Parts that sit consistently "behind" the beat (very common in soul or hip hop bass and vocals) are style, not error. Only fix the hits that break that character.
## Practice
> studio | Split a take at the point where it rushes and snap that piece to the grid.

# 5.3 · Tuning the vocal
Pitch correction is normal in almost all the music you listen to. The question is whether you want it to be noticed or not.
## Two approaches
- **Natural**: slow, gentle correction that lets the vibrato through. With the automatic tuner, a high speed value (50-150 ms); or note by note with **Manual tuning**.
- **Effect**: instant correction (speed 0 ms), the robotic sound of pop and trap.
## What you need to know
- Set the **key**: that way the vocal never goes to a note that does not fit. If you do not know it, detect it from your take or use the chromatic scale.
- The tuner works with a single voice or an instrument playing one note at a time, not with chords.
- Tuning does not fix a take without intention: first choose the best performance.
## In AudioMasterTool
- **Easy voice** on the pedalboard: style, key (or detect it from the take) and how noticeable it is.
- **Manual tuning** (right-click the take): the sung notes on a semitone grid, coloured according to how in tune they are. You drag them, snap them to the nearest semitone or flatten the vibrato, and a new take is created without touching the original.
## Going deeper
- **Speed** of the automatic tuner: the time it takes to bring the vocal to the note. With 20-40 ms the correction is noticeable on long notes but respects ornaments; with more than 100 ms it only corrects sustained notes that are consistently out of tune.
- Natural vibrato swings about ±20-50 cents 5 to 7 times a second; a fast tuner "flattens" it. If you want to tune without losing the vibrato, use Manual tuning and do not apply the flattening.
- **Slides**: when starting a note, many singers "come in" from below. That gesture is expressive; if the correction removes it, the vocal sounds artificial. By hand you can correct just the centre of the note.
- **Formant**: changing the pitch without correcting the formant makes the voice sound like a chipmunk (upwards) or a monster (downwards). The tuner keeps the timbre when correcting; the Formant knob is for changing it on purpose.
- Detecting the key from the take works better with long phrases. If the song changes key, set it by hand for each section or use the chromatic scale.
## Practice
> studio | Open "Easy voice" on your vocal's pedalboard and try a natural style and an effect style.
> ayuda:Vocals: tuning and effects | Read how to use "Manual tuning" to correct only the notes that are off.

# 5.4 · Locking in the rhythm section
Drums and bass that lock together are the basis of a punchy mix. If they do not play together, no compressor will fix it.
## What you need to know
- The bass should attack almost at the same time as the kick when they play together. A few milliseconds of difference already "soften" the hit.
- If the bass is consistently a little behind, it may be style; if it is sometimes ahead and sometimes behind, it is a problem.
- Long bass notes that overlap the next note muddy the lows: cut them a little before the next hit.
## How it is done
- Split the bass take at the notes that drift and snap them to the grid, or move them by hand watching the kick's attack.
- If the bass is MIDI, quantize it and adjust the note lengths in the piano roll so they do not overlap.
- Check the ends of phrases: bass and drums should stop together.
## In AudioMasterTool
- In the **Studio**, the **Grid** and **S** to split; in the piano roll, quantize with **Q** and lengthen or shorten notes by dragging their edge.
## Going deeper
- A simple test: listen to just the kick and the bass at low volume. If they sound like a single instrument, they are locked in.
- In 808-based styles, the bass and the kick can be the same note: many productions tune the kick to the tonic so they do not clash.
- Be careful quantizing the bass at 100 % if the drums are a real take: it will end up "straighter" than the drums and it will show. Lock the bass to the drums, not to the grid.
## Practice
> studio | Record or write a bass over the drums, listen to just the two of them and adjust the notes that do not line up with the kick.

# Block 6 · Mixing
Mixing is balancing everything so that it can be understood, has power and conveys what the song wants to say. There are no fixed recipes, but there is an order and some principles.

# 6.1 · The working order
Without an order, you spend hours moving knobs in circles.
## An order that works
- **Prepare**: name and order the tracks, remove what does not play, check that nothing clips.
- **Levels and panning** with all effects off. If the mix works with just volume and position, the rest is improvement.
- **Equalization**: first remove what is too much, then boost what is missing.
- **Compression**: where you need to control or add character.
- **Space**: reverb and delay.
- **Check** against references, on several systems and with fresh ears.
## A limitation of the program
- The Studio does not yet have automation (knobs moving on their own over the song) or sends to an effects bus. To change the volume of a section, **split the take** and use **Take volume**; for reverb, put it on each track's pedalboard with the same settings. Lesson 6.9 explains more techniques.
## Work in sections
- Start with the densest section (usually the last chorus): if everything fits there, the rest will be easy.
- Listen to tracks on their own only as much as needed: decisions are made with the whole mix playing.
## Going deeper
- Set a time limit for each phase (for example 30 minutes for levels). Most of the important changes are decided early; the rest is fine-tuning.
- Save an exported version at the end of each session with a name that describes it. Comparing today's version with yesterday's tomorrow is the best way to know whether you have improved.
- If a mix "won't come together", it is almost always an arrangement problem (too many things in the same range) or a recording problem. Go back a step before adding more effects.
## Practice
> studio | Make a first mix of your song with just volume and panning, without any pedals.

# 6.2 · Levels and panning
80 % of a good mix is in the levels and the position of each thing.
## Levels
- Start with the most important thing (usually the vocal, or the kick and snare in dance music) and build around it.
- Turn down rather than up: if something cannot be heard, try lowering what covers it.
- Leave headroom on the master: the mix peaks should sit well below 0 dB before mastering.
## Panning
- In the **centre**: the most important and the low things (lead vocal, kick, snare, bass).
- To the **sides**: guitars, keyboards, backing vocals, percussion. Two guitars playing the same thing, one on each side, open the mix up a lot.
- Balance: if you load one side, compensate with something on the other.
## In AudioMasterTool
- Each Studio track has volume and pan; **M** and **S** to mute or solo. The master meter shows the loudness while playing.
## Going deeper
- One way to start: all faders down, bring up the vocal to a comfortable level, then the drums and bass around it, and then the rest "until it can just be heard".
- Check the balance at a very low volume: what disappears is too low; what can still be heard above the vocal, too loud.
- Master peaks before mastering are usually left between -6 and -3 dBFS. More precision is not needed: what matters is that they do not clip and that there is no limiter on the master.
- Hard panning (all the way left or right) sounds very open on headphones but on speakers the instrument can seem to "come loose". Try intermediate positions.
## Practice
> studio | Pan the tracks following these rules and compare with everything in the centre.

# 6.3 · Equalizing: cut before you boost
The equalizer raises or lowers frequency ranges. It is used so that each instrument takes its place and to correct what sounds bad.
## Principles
- **Cut first**: lowering what is too much sounds more natural than raising what is missing.
- **Take the lows out of what does not need them**: vocals, guitars and keyboards build up useless lows that muddy things. Lower them with the equalizer's **Low** knob.
- If it sounds cluttered, check the **low mids** (250-500 Hz). If it sounds harsh, the **high mids** (2-5 kHz).
- To find an annoying range: boost the mids a lot, sweep the **frequency** until the annoying part stands out and then cut it.
- Equalize listening **with the whole mix**, not the track on its own: what matters is how it fits.
## The pedalboard equalizer
- Three bands: **Low** (shelf at 110 Hz), **Mid** (bell with its frequency from 200 Hz to 5 kHz) and **High** (shelf at 7 kHz), each from -15 to +15 dB, plus **Output**.
- For more precise tasks, the **Equalizer** in **Mastering**'s advanced mode has 4 parametric bands with frequency, gain and Q.
## Starting points as a guide
- **Vocal**: take out some lows; if it sounds nasal, cut a little around 800 Hz-1 kHz; presence carefully at 2-4 kHz.
- **Acoustic guitar**: take out lows to leave room for the bass; if it "booms", cut at 200-300 Hz.
- **Kick**: the body at 50-100 Hz and the click at 2-4 kHz; cut a little at 300-500 Hz if it sounds "cardboardy".
## Going deeper
- An equalizer also changes the phase near the frequencies it touches. It does not usually matter on individual tracks, but it is one more reason not to stack lots of big corrections.
- A big, narrow cut to remove a specific problem (a hum, a resonance); a gentle, wide boost to add character. Narrow boosts sound artificial.
- If you boost a band, the overall volume goes up and the track seems "better" just because of that: compensate with the Output to compare at the same level.
- More than 6 dB of correction on a track usually points to a recording or arrangement problem. Ask yourself whether the sound is right before forcing it.
## Practice
> studio | Put an Equalizer on the guitar, lower its lows until the bass is heard more clearly and compare with the pedal off.

# 6.4 · Compressing without squashing
The compressor lowers the volume of whatever goes above a threshold. It evens out differences in volume and, depending on how it is set, adds punch or smoothness.
## The controls
- **Threshold**: where it starts to act. **Ratio**: how much it lowers what goes over (2-4:1 gentle, 8:1 or more very strong).
- **Attack**: how long it takes to act. Short controls the hits; long lets the attack through and adds punch.
- **Release**: how long it takes to stop acting. **Gain**: makes up for what it has lowered.
## A starting point for vocals
- Ratio 3-4:1, medium attack, medium release, and the threshold lowered until it reduces a few decibels in the loud parts.
## Other starting points
- **Bass**: ratio 4:1, attack 10-30 ms, release 100-200 ms; evens out the notes without taking away their punch.
- **Programmed drums or snare**: long attack (20-30 ms) to let the hit through and add punch.
- **Acoustic guitar**: ratio 2-3:1, light reduction; keeps the strumming even.
## Typical mistakes
- Compressing out of habit. If a track is already even, it does not need it.
- Comparing without matching volume: the compressor with gain seems "better" just because it sounds louder.
## Going deeper
- The ratio says how much goes in for each decibel that comes out above the threshold: at 4:1, if the signal goes 8 dB over the threshold, only 2 dB come out over it (6 dB of reduction).
- Very short attacks (less than 1-2 ms) clip the start of each note and can sound flat or distorted in the lows; a very short release makes the volume "pump".
- Two gentle compressors in a row (each reducing 2-3 dB) sound more natural than a single one reducing 6 dB.
- **Parallel compression** (mixing the uncompressed signal with a heavily compressed one) adds body without losing the hits. The Studio does not have sends yet, but you can do it by duplicating the take on another track, compressing the copy heavily and mixing it in below the original.
- The limiter is a very fast compressor with infinite ratio: it lets nothing through above the ceiling. It is used at the end of the master chain, not to add character.
## Practice
> studio | Put a Compressor on the vocal and adjust it so that the loud and soft phrases are more even without losing life.

# 6.5 · Space: reverb and delay
Reverb and delay place sounds in a space: in front or at the back, in a small room or in a cathedral.
## Reverb
- More reverb sounds further away. What you want in front (lead vocal) gets less or a short room; what is in the background, more.
- Use similar spaces throughout the song so it seems to have been played in the same place.
- Too much reverb blurs things; if you feel there is too much, lower its mix until you can barely hear it and leave it there.
## Delay
- Repeats the sound. Synced to the tempo, it gives depth without blurring: a quarter note is **60,000 ÷ BPM** milliseconds (at 120 BPM, 500 ms; an eighth note, half that).
- A short, single delay (slapback) fattens classic rock vocals and guitars.
## In AudioMasterTool
- **Reverb** with Room, Brightness, Width and Mix; **Delay** with Time (20 to 2000 ms), Repeats, Tone, Mix and Ping-pong. The **Ambience** vocal presets (room, ballad, echo, slapback, stadium...) are good starting points.
## Going deeper
- A reverb with little **brightness** sounds further away than a bright one: highs are lost with distance in a real room.
- On vocals, a reverb that starts a little after the voice (pre-delay) keeps it in front. Without a pre-delay control, a trick is to combine a short delay (20-40 ms) with a little reverb.
- To stop the delay blurring the vocal, lower its Tone (darker) and lower the Mix: it is felt more than heard.
- Since there are no sends, put the same reverb (same preset) on the tracks you want to place in the same space and vary only the Mix: that way it sounds coherent.
- Long reverbs on low sounds muddy things: put the reverb on tracks without lows or take the lows out of the track first.
## Practice
> studio | Put a Reverb on the vocal and on the guitar with the same room size and different mix, so that the vocal stays in front.

# 6.6 · Vocals that can be understood
The lyrics have to be understood effortlessly. It is the number one goal of the mix of almost any song with vocals.
## A typical chain
- Noise gate (if needed) → tuning → equalizer (fewer lows, maybe some presence) → **de-esser** → compressor → doubler or harmonies → delay → reverb.
- The **de-esser** lowers the "s" sounds that the compressor and the brightness have brought out.
- If the vocal cannot be heard, before turning it up look at what is covering it in its own frequencies (guitars, keyboards) and lower or equalize that.
## Backing vocals and doubles
- Backing vocals lower than the lead vocal and spread to the sides. The **Doubler** simulates a second take; a real second take sounds even better.
## Going deeper
- Intelligibility lives mainly in the consonants (2-5 kHz). A vocal with lots of lows and little presence sounds "big" but cannot be understood.
- If the vocal goes up and down in volume within a phrase, the compressor alone is not enough: split the take and adjust the **Take volume** on the words that get lost. That is what engineers do with automation.
- The **De-esser** is set with **Listen to s's** on: hear what it is removing and lower it until the s's stop bothering you without sounding lispy.
- Backing vocals: if they are on the same note as the lead, lower them more and take out lows so they do not compete; if they are harmonies, they can be a bit louder.
## Practice
> studio | Apply the typical chain to your vocal with the pedalboard's pedals and listen to the lyrics with the mix at a low volume: they should be understandable.

# 6.7 · Listening with perspective
After hours of mixing, the ear adapts and no longer judges well.
## Habits
- Compare every so often with your references, at the same loudness.
- Listen at a low volume: if everything can be understood at a low volume, it is balanced.
- Export and listen on your phone, in the car and on other headphones. Note what does not work and come back.
- Rest: what seemed perfect at two in the morning is not in the morning.
## Going deeper
- Make a final checklist: can the lyrics be understood?, can the kick and bass be heard on a phone?, does anything shriek at high volume?, does it sound good in mono?, is there clipping or noise at the cuts?
- Ask someone to listen without telling them what you have changed: the first thing they comment on is usually the most obvious.
- Listening to the mix once from start to finish without stopping (like a listener) reveals structure and energy problems that you do not notice working section by section.
## Practice
> studio | Export your mix to MP3 and listen to it in three different places. Make a list of three things to change.

# 6.8 · The low end: kick and bass
The low end is the hardest thing to mix at home: rooms are misleading and small speakers do not reproduce it. It is also what gives the song weight.
## What you need to know
- Decide who rules the sub-bass: the kick or the bass. If both fill the same range at the same time, the result is a blurry low end.
- The usual approach: the kick with its lowest point below (50-70 Hz) and the bass a little above (80-120 Hz), or the other way round depending on the style. Take a little out of each where the other rules.
- The low end always in the **centre**.
- Check the low end on headphones and on a small speaker: on the small one its harmonics should be heard (the bass should still be heard as notes).
## In AudioMasterTool
- **Equalizer** on the bass and on the kick to share out the range; **Compressor** on the bass to even out the notes.
- In **Mastering**, **Mono bass** makes sure that everything below the chosen frequency goes to the centre.
- **Analyzing** a reference in your style and listening to it on the same headphones gives you an idea of how much low end "fits".
## Going deeper
- If the bass gets lost on small speakers, do not boost the lows: bring out its harmonics a little (around 700 Hz-1.5 kHz) or add some saturation (Overdrive with little drive) to generate them.
- The low notes of a bass do not all sound equally loud in a room (lesson 2.2). Before compressing heavily, check on headphones whether the note that "jumps out" really does.
- In mixes with 808, the "punch" comes from the start of the 808 or a short kick on top; the body, from the long note. Cut the 808 before the next note so the lows do not pile up.
- Removing useless sub-bass (below 30-40 Hz) on tracks that do not need it frees up headroom on the master and leaves the kick cleaner.
## Practice
> studio | Listen to just the kick and the bass, decide who rules the sub-bass and take a little of that range out of the other with an Equalizer.

# 6.9 · Movement in the mix
A static mix sounds flat. Big programs use automation; in AudioMasterTool you get it with other tools.
## Techniques
- **Volume by sections**: split the take at the point where you want it to go up or down and change the **Take volume** of that piece (from +6 to -12 dB). With short **fades** at the cuts the transition is not noticeable.
- **Long fades**: a fade-in of several bars makes an instrument "appear" gradually; a fade-out at the end of a section takes it away.
- **Changing pedalboard by section**: duplicate the track, put a different pedalboard on the copy (more reverb, more distortion) and share out the pieces: the verses on one track and the choruses on the other.
- **Arrangement**: adding or removing instruments is the clearest way to move the energy (lesson 3.2).
## In AudioMasterTool
- In the **Studio**: **S** to split, right-click → **Take volume** and **Fades**, and the amber handles to adjust the fades by hand.
## Going deeper
- Engineers "ride" the vocal: they raise or lower individual words by a few dB so that they can all be understood. Splitting the take at the words that get lost and raising them 1-3 dB has the same effect.
- Raising the last chorus a couple of decibels (or adding an instrument to it) gives a sense of ending without touching the master.
- For an effect on a single section (for example more echo on the last word of a phrase), export the track soloed, open it in the Audio editor, apply the effect only to that selection and import it back from the start of the song, in place of the original.
## Practice
> studio | Split the vocal in the chorus and raise it 2 dB only there, with short fades at the cuts. Compare with the unchanged version.

# 6.10 · Groups and combined tracks (stems)
Processing several tracks together (all the vocals, the whole drum kit) gives cohesion. The Studio does not have buses yet, but you can get there with partial exports.
## What you need to know
- A **stem** is the sum of a group of tracks in a single file: drums, vocals, instruments...
- Processing a group with a gentle compressor "glues" it; giving it a shared reverb places it in the same space.
- Stems are also used to hand your song to someone else (for mixing, mastering or a remix) or to play live with backing tracks.
## How to do it in AudioMasterTool
- **Solo** (S) the tracks in the group and **export**: the file contains only what is playing. Repeat with each group.
- To get **each track in its own file** in one go: *Export → Separate tracks*. They all start at 0 and have the same length.
- In a new project (or in the same one, muting the originals), **import** each stem onto a track by dragging the file and put the group's pedalboard on it.
## Going deeper
- Export the stems without normalizing and with no limiter on the master, all from the start of the song: that way, when you import them, they line up.
- If you add up all the stems, you should get the complete mix. If it sounds different, some master effect or some track was left out.
- Compressing the drum group with a slow attack and little reduction (2-3 dB) is one of the most widely used techniques for adding punch without losing naturalness.
## Practice
> studio | Export your drums as a stem (solo on their tracks), import it onto a new track and put a gentle compressor on it. Compare with the individual tracks.

# Block 7 · Mastering
Mastering is the last technical step: adjusting the volume, tone and dynamics of the finished mix so that it sounds good anywhere and at the right level for its destination.

# 7.1 · What mastering does (and does not do)
A good master polishes; it does not fix.
## What it does
- Sets the final **loudness** for the destination (streaming, CD, radio) without going over the peak limit.
- Corrects the overall **tone** with gentle equalization (a few decibels at most).
- **Glues** the mix together with gentle compression and controls the peaks with the limiter.
- Makes the songs on a record sound consistent with each other.
## What it does not do
- It does not fix a buried vocal, a booming bass or an unbalanced mix. If you need big changes when mastering, go back to the mix.
## Before mastering
- Export the mix as 24-bit WAV, with no limiter on the Studio master and with the peaks below 0 dB.
- Leave a few seconds of silence at the start and the end, and make sure the reverb tail at the end is not cut off.
## Going deeper
- Mastering your own mix has a risk: you hear the same thing you heard when mixing. Let at least a day go by and listen on other systems before starting.
- If in Mastering you find yourself boosting a band a lot (for example the lows by 4 dB), it is a sign that the mix needs that change at the source, on a specific track.
- Mastering is not "turning it up": the limiter raises the loudness at the expense of the peaks. Past a certain point, the song loses punch even though it sounds louder.
## Practice
> studio | Export your mix as WAV "As it is" to master it.

# 7.2 · Mastering in AudioMasterTool
Mastering comes with starting styles and lets you adjust each step, always comparing with the original.
## Step by step
- Open the mix and choose the **style** closest to your music.
- Set the **final loudness** and the **ceiling** (lesson 7.3).
- If you have a reference song, use **Match a reference** to bring the overall tone closer.
- Compare **Original / Mastered** with **Match volume when comparing** on: that way you judge the sound, not the volume.
- Watch the limiter warning: if it is working hard, lower the final loudness.
## The chain, in order
- **High-pass** (removes useless sub-bass) → **Low, Mud, Presence and Air** (gentle equalization) → **match to reference** → **multiband** → **glue** (whole-mix compressor) → **warmth** (saturation) → **width and mono bass** → **limiter**.
## Going deeper
- **Advanced mode** gives access to every parameter: 4-band parametric equalizer, multiband crossovers and thresholds, bus compressor attack and release, limiter lookahead. **Start from simple mode** copies what simple mode did for this song: a good starting point for fine-tuning.
- The **multiband** acts only on what sticks out in each range: useful to control a bass that jumps on some notes or cymbals that bother you in the chorus, without touching the rest.
- The report's **PLR** (peak minus loudness) tells you how much room is left for the hits: below 8 dB the mix starts to sound squashed in most acoustic styles; very loud electronic music can sit lower on purpose.
- Matching a reference corrects the average tone (like an automatic equalizer), not the loudness or the dynamics. Choose a reference with a similar arrangement: matching a piano ballad to a rock track ruins it.
## Practice
> mastering | Master your mix with two different styles and keep the one that sounds best at equal volume.
> ayuda:Mastering | Read what each step of the mastering chain does.

# 7.3 · Loudness for each destination
Each destination has its reference volume. Going over does not make you sound louder: you get turned down and lose punch.
## Common targets
- **Streaming (Spotify, YouTube)**: around **-14 LUFS** integrated.
- **Apple Music and podcasts**: around **-16 LUFS**.
- **TV and radio in Europe (EBU R128)**: **-23 LUFS**.
- **True peak**: below **-1 dBTP** so that it does not distort when converted to MP3 or AAC.
- For CD, the final file goes to **16 bits with dither**: Mastering does this when exporting to 16-bit WAV.
## A professional opinion
- A lot of current music is mastered louder than -14 LUFS for aesthetic reasons. It is a valid decision, but make it by comparing at equal loudness: often the less squashed version sounds better on the platforms.
## Going deeper
- Platform targets change over time and are not always published in detail; treat them as approximate references and check each one's current information if you need precision.
- For podcasts, besides -16 LUFS, think about the voice: the difference between the softest and the loudest part should not be huge (compress the voice beforehand) so that it can be understood in the car or with background noise.
- If you are going to publish on video, the final loudness may be changed by the video platform; export your audio master with the streaming target and let the video use it as it is.
- -1 dBTP is the usual value; for very loud songs (above -10 LUFS) some engineers leave -1.5 or -2 dBTP, because codecs generate more peaks the denser the signal is.
## Practice
> mastering | Export your song at -14 LUFS and at -9 LUFS and compare them with "Match volume when comparing". Which one has more punch?

# 7.4 · Mastering an album or an EP
When you release several songs together, as well as each one sounding good, they have to sound like a whole.
## What you need to know
- The loudness does not have to be identical for all of them: a ballad can sit 1-2 LU below a fast track and sound natural in the order of the record.
- The overall tone must be consistent: if one song sounds much brighter than the others, it will show when going from one to the next.
- The order of the songs matters: think about the energy of the whole, as in the structure of a song.
## In AudioMasterTool
- **Batch...** in Mastering applies the same settings to several songs, each one to the loudness you ask for; with a reference, each one is matched to it. When it finishes you see the loudness and peak of each one.
- Then listen to the endings and beginnings in sequence (the last half minute of one and the first of the next) to check that they fit.
## Going deeper
- A batch is a starting point: if one song stands out from the rest, master it on its own with its own settings and compare it with the others at equal volume.
- Save your settings with **Save preset** to use them in the batch and in future songs of the same project (they go into *Documents\AudioMasterTool\Presets de máster*).
- Tag all the files of the record the same way (album, artist, year, track number and total) before distributing them (lesson 8.2).
## Practice
> mastering | Master three of your songs with Batch... and listen to them in sequence: note which one stands out in tone or volume.

# Block 8 · Releasing
Your song is finished. What remains is getting it to people with the best quality and without legal problems.

# 8.1 · Exporting the final files
Always keep a highest-quality version and make the others from it.
## What you should have
- **24-bit WAV master**: the good file, the one uploaded to the distributors that accept it.
- **16-bit WAV with dither**: for CD and for the distributors that ask for it.
- **320 kbps MP3**: for sharing and listening anywhere.
- Also keep the Studio project and the tracks: you may want to remix or make an instrumental version.
## Useful versions
- **Instrumental** and **a cappella**: useful for videos, live shows, remixes or licensing. You get them by muting the vocal, or by soloing only the vocal, and exporting.
- **Short version** (radio edit): if the song is long, a 3-3.5 minute version with a trimmed intro.
## Going deeper
- Check the final file from start to finish before sending it: a click at a cut, a cut-off ending or several seconds of silence at the start are common mistakes.
- Name the files with artist, title and version ("Artist - Song (instrumental).wav"): it avoids confusion when sending them.
- Keep a note next to the master with the loudness, the true peak, the tempo and the key: you will be asked for them more than once.
## Practice
> converter | Make a 320 kbps MP3 of your master with the Converter.

# 8.2 · Tags and cover art
Tags (metadata) say what the file is: title, artist, album, year, track number, genre and cover art.
## What you need to know
- When you upload to a distributor, the data is entered in its form; tags are for the files you share directly (MP3, FLAC).
- The cover art: square and large. Distributors usually ask for minimum dimensions (often 3000 × 3000 pixels); check your distributor's requirements.
- Always write names the same way (capitals, accents, "feat."): that way your songs appear together.
## In AudioMasterTool
- **Tags** edits several files at once, numbers tracks, fills in data from the file name and renames files from the tags. The Converter keeps the tags when changing format.
## Going deeper
- Distributors usually reject cover art with platform logos, web addresses, blurry text or images that are not yours. Read their rules before designing it.
- The **composer** field and the lyrics can be stored in the file; some platforms and players show them.
- For MP3, the program saves ID3v2.3, which Windows Explorer, cars and older phones can read.
## Practice
> tags | Give your MP3 a title, artist, album, year, track number and cover art with Tags.

# 8.3 · Rights and licences
What you create is yours, but what you use from others has its own rules.
## What you need to know
- Your song (lyrics and music) is yours from the moment you create it. In many countries you can register it with a collecting society for authors (in Spain, for example, SGAE) to get paid when it is played on radio, TV or at concerts.
- **Samples and loops**: use only those licensed for release. A piece of someone else's song without permission can get yours taken down.
- **Covers**: the recording is yours, but the song is not; releasing it requires a licence (many distributors handle it).
- **Instruments and plugins**: the Library shows the licence of each one. A plugin's GPL covers its code, not the music you make with it.
- Tracks taken from other people's songs with the **Stem separator** or from **Downloads** are for study; releasing them requires permission from their authors.
## Going deeper
- There are two different rights in a recorded song: that of the **work** (lyrics and music, belonging to the authors) and that of the **recording** (belonging to whoever produced and paid for it, the "master"). When you self-produce you usually hold both.
- If you collaborate with other people, put in writing before releasing what share belongs to each of you. It avoids problems when the song starts to earn money.
- Creative Commons licences have variants: BY (credit the author), SA (share alike), NC (non-commercial), ND (no derivatives). An NC sample cannot be used in music you sell.
- This is general guidance, not legal advice: for specific questions, ask your collecting society or a professional.
## Practice
> content | Check in the Library the licence of the instruments you have used.

# 8.4 · Uploading your music
To be on Spotify, Apple Music, Amazon and the rest you go through a digital **distributor** (for example DistroKid, CD Baby or TuneCore; there are many, with different prices and terms).
## What you need to know
- The distributor asks you for the file, the cover art and the data, and sends it to the platforms. It usually assigns the **ISRC**, the code that identifies each recording.
- Upload in good time: several weeks before the release date gives you room to prepare the promotion and, on some platforms, to pitch the song for playlists.
- You can also publish directly on platforms such as Bandcamp, SoundCloud or YouTube.
- Promote with short clips on social media and a simple video: that is how people find the song.
## Going deeper
- Compare the distributors' terms before choosing: annual or per-release fee, the percentage they keep, what happens to your songs if you stop paying and which services they include.
- Check the data before sending: a mistake in the artist name or the title is slow to correct once released.
- Earnings per stream are small for each play. For most independent musicians, recorded music is also a way to reach gigs, commissions or followers.
## Practice
> tags | Prepare the data for your release (title, artist, year, cover art) and choose a release date several weeks ahead.

# 8.5 · Release plan
Releasing without a plan lets a good song go unnoticed. A simple plan multiplies the plays in the first week.
## A rough timeline
- **4-6 weeks before**: master finished, cover art, data and upload to the distributor.
- **2-4 weeks before**: short content ready (chorus clips, how the song was made, a simple video), and if your distributor allows it, pitching to editorial playlists.
- **Release week**: publish the content and tell your people directly (personal messages work better than a general post).
- **Afterwards**: keep posting content about the song for a few weeks; an acoustic or live version keeps it alive.
## In AudioMasterTool
- The **Stem separator** and the **Audio editor** help prepare clips (vocal only, instrumental) for social media; **Downloads** extracts the audio from a video on your computer, and the **Converter** turns your files into the format each network asks for.
## Going deeper
- Releasing single songs regularly (for example every 6-8 weeks) usually works better for an artist starting out than a whole album at once.
- Measure what worked: the artist dashboards of the platforms show where the plays come from. Repeat what worked in the next release.
- Use only tracks and clips from your own song on social media: other people's material can get your posts blocked.
## Practice
> separator | Separate your own song and prepare a 15-second clip with just the chorus vocal to share.

# Block 9 · Beyond
With what you have learned you can produce your songs from start to finish. These lessons open other doors.

# 9.1 · DJing and playing live
Mixing songs live teaches a lot about energy, structure and loudness.
## What you need to know
- A DJ orders songs to steer the energy of a room: compatible tempos and keys, entries on the bar, clean transitions.
- The **DJ decks** analyze tempo and key, mark in green what fits (Camelot wheel) and can mix on their own so you can see how it is done.
- Recording your sets and listening to them afterwards is the best way to improve.
## Mixing by hand
- Prepare the entry: find the first beat of a bar with sound in the next song and set the **CUE** there.
- Match the tempo (with **SYNC** or by hand with the tempo fader) and start the song on the first beat of a bar of the one that is playing.
- Swap the lows: cut the lows of the incoming song and, at a phrase change, swap them with those of the outgoing one. Two kicks with lows at once sound bad.
## Going deeper
- Dance songs are organized in phrases of 8, 16 or 32 bars. Mixing so that the phrase changes coincide makes the transition sound "on purpose".
- On the **Camelot wheel**, these fit: the same number, one up or down with the same letter, and the relative (same number, other letter). Jumping two numbers usually clashes.
- Changing the tempo by more than 6-8 % is noticeable in vocals and instruments even with key lock (**KEY**) on; choose songs with close tempos or use the echo or cut transitions.
## Practice
> dj | Load two compatible songs, press MIX and watch what it does with the lows and the crossfader. Then do it yourself by hand.

# 9.2 · Writing songs with an AI
An AI assistant can make a whole song with AudioMasterTool: you provide the idea and the judgment, and the AI writes the parts into a Studio project that is then yours.
## What you need to know
- Alongside the program comes **AudioMasterToolCLI**, an **MCP** server that connects to assistants such as Claude. With it, the AI creates the project, chooses instruments, writes chords, bass, drums and melody, builds the structure, mixes, exports and checks the result with the analysis.
- The more specific you are, the better: style, tempo, key, instruments, structure (intro, verse, chorus, bridge) and how you want it to end. For example: *"pop ballad in C major at 92 BPM, with piano and strings, 4-bar intro, verse, chorus and ending"*.
- Open the project in the **Studio** while it works: you will see each change appear. Then listen to it critically (lesson 3.5) and ask for specific changes: *"bass in eighth notes in the chorus"*, *"the melody a third higher"*.
- The AI is a tool, not a replacement for your taste: use it to try ideas quickly and keep what moves you. You record the vocals yourself (lesson 4.3) over the guide it leaves.
- For realistic sounds, download **GeneralUser GS** from the **Library** before you start.
## Going deeper
- Ask in stages: first the progression and the structure, then the drums and bass, then the melody. Reviewing step by step gives better results than asking for everything at once.
- Use specific musical vocabulary (degrees, accompaniment styles, number of bars): the AI works with those terms.
- Check what it delivers with your ears and with Analyze: the AI can also get the key or the number of bars wrong.
- The AI can only read and write in the folders you allow when you connect it, and it never overwrites files. Even so, work on copies if you give it access to a folder with important material.
## Practice
> ayuda:Using it with an AI | Read how to connect the server to your assistant and ask it for a short song with the structure you want.
> studio | Open in the Studio the project the AI makes, change a part by hand in the piano roll and export your version.

# 9.3 · Keep learning
Production is learned by producing. Some habits that speed up the journey:
## Habits
- **Finish** every song, even if you are not convinced by it. Release or share it, learn and start the next one.
- **Listen actively**: every week analyze a song you like (lesson 3.5).
- **Copy to learn**: remake a well-known song trying to make it sound the same. You will discover many decisions that are not heard at first.
- **Ask for feedback** from people who listen to your style, and listen without defending yourself.
- Repeat the practice tasks of this course with each song: they will come out better every time.
## Going deeper
- Train your ear with short, frequent exercises: with the pedalboard Equalizer, boost 6 dB at a random frequency and try to guess which one it is; over time you will recognize the ranges straight away.
- Keep a production notebook: which settings worked on each song, what problems you had and how you solved them. It speeds up the next ones a lot.
- Collaborate: mixing other people's songs (or having others mix yours) teaches more than always working with your own material.
## Practice
> help | Explore the Help: each tool has more possibilities than you can see at first glance.

# 9.4 · Playing live with backing tracks
Many artists who produce at home play live with recorded backing tracks: the drums, backing vocals or synths play from a computer and they play or sing over them.
## What you need to know
- Prepare **stems** of each song (lesson 6.10): what you are not going to play live, in groups, without what you play yourself.
- Keep the loudness of the tracks somewhat below the song's master: live you need headroom and the sound engineer will thank you.
- If you play with a metronome in your headphones (**click**), all the musicians stay in time with the tracks.
- Rehearse with the same system you are going to use: the same computer, the same interface and the same cables.
## In AudioMasterTool
- The **Studio** plays the stems of each song in a project, with its metronome if you turn it on.
- The **DJ decks** can be used to launch complete tracks between songs or for a set with transitions.
## Going deeper
- The Studio metronome comes out of the same outputs as the mix, so the audience would hear it too. If you need a click only in your headphones, make a click track with the Drum machine (for example a cowbell or a hi-hat on quarter notes at the song's tempo), export it to WAV and play it from another device that goes only to your headphones, starting at the same time as the tracks.
- Have a plan B: a copy of the stems on a phone or a simple player in case the computer fails.
- Use a large buffer for playing back live (you are not recording): less risk of dropouts.
## Practice
> studio | Prepare the stems of one of your songs without the vocal, open them in a new project and sing over them as if it were a concert.

