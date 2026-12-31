# Credits and acknowledgements

**English** · [Español](CREDITOS.md)

AudioMasterTool exists thanks to many people who have published their work so that others can use it. This page acknowledges all of them: who made each part, where it comes from and under which license it is used. The full license texts come with the program in `LICENCIAS-TERCEROS.txt` (generated when building).

## The project

- **Carlos** ([@ccorderodev](https://github.com/ccorderodev)): idea, project direction, design of what each tool should do, testing on Windows and product decisions.
- **Claude** (Anthropic's AI assistant): programming, documentation, manuals, translation and automated tests, following Carlos's directions.
- Program license: **GNU Affero General Public License v3** ([`LICENSE`](LICENSE) file). Copyright © 2026 Carlos (ccorderodev).

## Libraries included in the program

| Component | What it is used for | Authors | License |
|---|---|---|---|
| [JUCE](https://juce.com) 8.0.15 | Foundation of the program: audio, MIDI, interface, files, plugins | Raw Material Software Ltd. and contributors | AGPLv3 (JUCE's free license option) |
| VST3 SDK (included in JUCE) | Loading VST3 plugins | Steinberg Media Technologies GmbH | MIT |
| ASIO SDK (included in JUCE) | Low-latency ASIO devices on Windows | Steinberg Media Technologies GmbH | GPLv3 (compatible with the AGPLv3) |
| [sfizz](https://sfz.tools/sfizz) 1.2.3 | SFZ instruments | Paul Ferrand, Andrea Zanellato, Jean-Pierre Cimalando and the rest of the sfizz contributors (see their AUTHORS.md) | BSD-2-Clause |
| ↳ Abseil, ghc::filesystem, SIMDe, atomic_queue, cephes, jsl, st_audiofile, dr_libs, stb_vorbis, WavPack, libaiff | Internal dependencies of sfizz | Their respective authors (full copyright notices in `LICENCIAS-TERCEROS.txt`) | Apache-2.0, MIT, BSD, public domain and others (see `LICENCIAS-TERCEROS.txt`) |
| [Ableton Link](https://github.com/Ableton/link) 4.1.1 | Playing together with other programs and devices on the network | Ableton AG | GPLv2 or later (compatible with the AGPLv3) |
| ↳ [Asio](https://think-async.com/Asio) (the network library, not the ASIO drivers) | Ableton Link dependency | Christopher M. Kohlhoff | Boost Software License 1.0 |
| [TinySoundFont](https://github.com/schellingb/TinySoundFont) | SoundFont (SF2) instruments | Bernhard Schelling (based on Steve Folta's SFZero) | MIT |
| [Signalsmith Stretch](https://github.com/Signalsmith-Audio/signalsmith-stretch) 1.4.0 and [Linear](https://github.com/Signalsmith-Audio/linear) 0.6.6 | Changing tempo and pitch without losing quality (Practice, Analyze, Editor, DJ decks) | Geraint Luff / Signalsmith Audio Ltd. | MIT |
| [ONNX Runtime](https://onnxruntime.ai) 1.22.0 | Running the AI models on your computer | Microsoft Corporation and contributors | MIT |
| [DirectML](https://github.com/microsoft/DirectML) 1.15.4 | Using the graphics card for AI on Windows | Microsoft Corporation | Microsoft license (comes with the program) |
| [TagLib](https://taglib.org) 2.3.2 | Reading and writing tags and cover art | Scott Wheeler, Lukas Lalinsky, Tsuda Kageyu, Stephen F. Booth, Urs Fleisch and contributors | LGPL-2.1 |
| [pyaaf2](https://github.com/markreidvfx/pyaaf2) | The common definitions of AAF files (`resources/exchange/aaf-plantilla.bin.gz`) are generated with it | Mark Reid | MIT |
| [utfcpp](https://github.com/nemtrif/utfcpp) 4.2.0 | Unicode text (part of TagLib) | Nemanja Trifunovic | BSL-1.0 |
| [Monocypher](https://monocypher.org) 4.0.2 | Checking the signature (Ed25519) of updates | Loup Vaillant, Michael Savage, Fabio Scotoni | BSD-2-Clause or CC0 (used under BSD-2-Clause) |

## Programs and models used separately

| Component | What it is used for | Authors | License |
|---|---|---|---|
| [FFmpeg](https://ffmpeg.org) (LGPL build from [FFmpeg-Builds](https://github.com/FFmpeg-Builds/FFmpeg-Builds)) | Converter, MP3/AAC/Opus, reading videos | The FFmpeg developers | LGPLv3 (separate program, not linked) |
| [yt-dlp](https://github.com/yt-dlp/yt-dlp) | Downloads (downloaded from within the program) | The yt-dlp developers | Unlicense |
| [Demucs / HT-Demucs](https://github.com/facebookresearch/demucs) | Stem separation | Simon Rouard, Francisco Massa and Alexandre Défossez (Meta AI Research) | MIT |
| [htdemucs-onnx](https://huggingface.co/StemSplitio/htdemucs-onnx), [htdemucs-ft-onnx](https://huggingface.co/StemSplitio/htdemucs-ft-onnx) and [htdemucs-6s-onnx](https://huggingface.co/StemSplitio/htdemucs-6s-onnx) | ONNX versions of the model above, its fine-tuned version and its 6-stem version (downloaded from within the program) | StemSplitio (Hugging Face) | MIT |
| [Basic Pitch](https://github.com/spotify/basic-pitch) | Transcribing audio to notes (included) | Spotify AB (Rachel Bittner, Juan José Bosch, David Rubinstein, Gabriel Meseguer-Brocal and Sebastian Ewert) | Apache-2.0 |
| [Beat This](https://github.com/CPJKU/beat_this) | Finding the beats and bars when transcribing (included, reduced to 8 bits) | Francesco Foscarin, Jan Schlüter and Gerhard Widmer (Institute of Computational Perception, JKU Linz); ONNX export by [shiwano](https://github.com/shiwano/beat-this-onnx) | MIT |
| [CHiAKi](https://chiaki.ch/en/character/chiaki) 1.8.2 | Singing voice (downloaded from the program) | Voice: Suzukaze Chiaki. Vocoder: Chiaki.C, trained on VocalSet (CC BY 4.0) and NIT SONG070 F001 (CC BY 3.0). Engine: Team OpenVPI | [Its own terms](https://chiaki.ch/en/character/chiaki#chiaki-terms); vocoder, Apache-2.0. Credit when publishing: *Vocal: CHiAKi (DiffSinger)* |
| [ACE-Step 1.5](https://github.com/ace-step/ACE-Step-1.5) (Turbo and XL Turbo) | AI music (downloaded from the program) | ACE Studio and StepFun. GGUF conversion: the audio.cpp project and CaptainArni | MIT |
| [audio.cpp](https://github.com/0xShug0/audio.cpp) 0.9.9 | Engine for AI music (downloaded from the program) | ShugoAI LLC and contributors | Apache-2.0 (separate program, not linked) |
| [CMUdict](https://github.com/cmusphinx/cmudict) | English pronunciation for the singing voice (included) | Carnegie Mellon University | 2-clause BSD |

## Fonts

| Font | Authors | License |
|---|---|---|
| Chakra Petch | Cadson Demak | SIL Open Font License 1.1 |
| Cinzel Decorative | Natanael Gama | SIL Open Font License 1.1 |
| Share Tech Mono | Carrois Apostrophe | SIL Open Font License 1.1 |
| [Bravura](https://github.com/steinbergmedia/bravura) (SMuFL music symbols) | Daniel Spreadbury / Steinberg Media Technologies GmbH | SIL Open Font License 1.1 |

## Downloadable library

The program does not include these instruments: it downloads them when the user asks, from their authors' repositories, and leaves their license next to each one. Special thanks to [sfzinstruments](https://github.com/sfzinstruments) for gathering and maintaining so many free SFZ instruments, and to [Karoryfer Samples](https://www.karoryfer.com) for releasing theirs into the public domain.

| Instrument | Type | Authors | License |
|---|---|---|---|
| Splendid Grand Piano | Pianos | AKAI (samples), sfzinstruments (SFZ) | Public domain |
| Salamander Grand Piano | Pianos | Alexander Holm | CC BY 3.0 |
| Headroom Piano | Pianos | Bengt Nilsson | CC BY 4.0 |
| Osiris Piano | Pianos | sfzinstruments | CC0 1.0 (public domain) |
| Scary Piano | Pianos | Karoryfer Samples | CC0 1.0 (public domain) |
| jRhodes3c | Keyboards | Jeff Learman | Free for music; samples CC BY |
| E-Pianos | Keyboards | Greg Sullivan | CC BY 3.0 |
| Black and Green Guitars | Guitars | Karoryfer Samples | CC0 1.0 (public domain) |
| Shiny Guitar | Guitars | Karoryfer Samples | CC0 1.0 (public domain) |
| Emily Guitar | Guitars | Karoryfer Samples | CC0 1.0 (public domain) |
| Black and Blue Basses | Basses | Karoryfer Samples | CC0 1.0 (public domain) |
| Meatbass | Basses | Karoryfer Samples | CC0 1.0 (public domain) |
| Growlybass | Basses | Karoryfer Samples | CC0 1.0 (public domain) |
| Swagbass | Basses | Karoryfer Samples | CC0 1.0 (public domain) |
| Sneakybass | Basses | Karoryfer Samples | CC0 1.0 (public domain) |
| Double Bass | Basses | D. Smolken | CC0 1.0 (public domain) |
| Rickenbacker 4001 | Basses | Project16 | Modified CC BY-NC-SA 3.0 |
| Virtuosity Drums | Drums and percussion | sfzinstruments | CC0 1.0 (public domain) |
| Big Rusty Drums | Drums and percussion | Karoryfer Samples | CC0 1.0 (public domain) |
| Swirly Drums | Drums and percussion | Karoryfer Samples | CC0 1.0 (public domain) |
| Unruly Drums | Drums and percussion | Karoryfer Samples | CC0 1.0 (public domain) |
| Muldjord Kit | Drums and percussion | Lars Muldjord / DrumGizmo | CC BY 4.0 |
| Sam's Sonor | Drums and percussion | sfzinstruments | CC BY-SA 4.0 |
| Frankensnare | Drums and percussion | Karoryfer Samples | CC0 1.0 (public domain) |
| Steel Drum | Drums and percussion | Jeff Learman | Unlicense |
| Body Percussion | Drums and percussion | sfzinstruments | CC0 1.0 (public domain) |
| Cello | Strings | Karoryfer Samples / Big Cat | CC0 1.0 (public domain) |
| String Cyborgs | Strings | Karoryfer Samples | CC0 1.0 (public domain) |
| Hungarian Zither | Strings | sfzinstruments | CC0 1.0 (public domain) |
| Cithara Barbarica | Strings | sfzinstruments | CC0 1.0 (public domain) |
| Erhu | Strings | sfzinstruments | CC0 1.0 (public domain) |
| Solo Sax | Winds | Music Technology Group (UPF) | CC BY 4.0 |
| Weresax | Winds | Karoryfer Samples | CC0 1.0 (public domain) |
| Bear Sax | Winds | Karoryfer Samples | CC0 1.0 (public domain) |
| War Tuba | Winds | Karoryfer Samples | CC0 1.0 (public domain) |
| Flute | Winds | Ixox | CC BY 4.0 |
| Squidpipes | Winds | Karoryfer Samples | CC0 1.0 (public domain) |
| Cowsynth | Other | Karoryfer Samples | CC0 1.0 (public domain) |
| Caveman Cosmonaut | Other | Karoryfer Samples | CC0 1.0 (public domain) |
| Virtual Playing Orchestra 3 | Orchestra | Paul Battersby (Sonatina Symphonic Orchestra, Mattias Westlund, No Budget Orchestra, VSCO 2 CE, University of Iowa, stamperadam, Philharmonia Orchestra) | CC BY-SA 3.0 and 4.0, CC Sampling Plus 1.0 and CC0 |
| Naked Drums | Drums and percussion | Wilkinson Audio | CC BY 4.0 |
| MC Brass, flute and double bass | Orchestra | Versilian Studios (VSCO 2 Community Edition) | CC0 1.0 (public domain) |
| MC Latin percussion | Drums and percussion | Versilian Studios (VCSL) | CC0 1.0 (public domain) |
| MC Afro | AudioMasterTool packs | Versilian Studios (VCSL), Karoryfer Samples (Gogodze Phu, Shinyguitar), Infinita08 | CC0 1.0 and our own synthesis |
| MC Club | AudioMasterTool packs | Stargate Sample Pack (Fugue State Audio, microlag, Freesound CC0), Oormi Creations (Naad) | CC0 1.0, MIT and our own synthesis |
| MC House | AudioMasterTool packs | AudioMasterTool | Our own synthesis, free to use |
| MC Flamenco | AudioMasterTool packs | FreePats (Spanish Classical Guitar), Karoryfer Samples, Versilian Studios | CC0 1.0 (public domain) |
| GeneralUser GS 2.0.3 | General instrument | S. Christian Collins | GeneralUser GS license |
| Dexed 1.1.1 | Plugins | Pascal Gauthier and contributors | GPL 3.0 |
| Dragonfly Reverb 3.2.10 | Plugins | Michael Willis and Rob van den Berg | GPL 3.0 |
| Surge XT 1.3.4 | Plugins | Surge Synth Team | GPL 3.0 |

The **MC** packs are prepared and published by this project from those samples; each one carries `LICENCIAS.txt` with the origin of every sound. Salamander Grand Piano, Solo Sax, Double Bass, Virtual Playing Orchestra 3, Shiny Guitar and Black and Blue Basses get corrected or new SFZ files, under the same license as each library.

## Ideas, algorithms and standards

AudioMasterTool's code is its own, but it builds on work published by others:

- **Loudness**: ITU-R BS.1770-4 recommendation and EBU R 128 / Tech 3341 (integrated and short-term loudness, loudness range and true peak).
- **Pitch detection**: the YIN algorithm by Alain de Cheveigné and Hideki Kawahara.
- **Vocal pitch shifting**: PSOLA (pitch-synchronous overlap-add).
- **Tempo and beats**: dynamic-programming beat tracking by Daniel P. W. Ellis, as implemented by librosa.
- **Key**: profiles by Carol L. Krumhansl and Edward J. Kessler.
- **Transcription**: note decoding ported from the Basic Pitch reference implementation (Spotify); spectrogram and beat picking ported from the Beat This one (JKU Linz).
- **Singing voice**: preparing the data for the models follows the code of [OpenUtau](https://github.com/openutau/OpenUtau) and OpenUtau-Chiaki (MIT); the models are [DiffSinger](https://github.com/openvpi/DiffSinger), by Jinglin Liu and others, in Team OpenVPI's version.
- **Drum transcription**: semi-adaptive non-negative matrix factorization (NMF) by Christian Dittmar and Daniel Gärtner (2014).
- **Reverb**: the structure of Freeverb by Jezar at Dreampoint (public domain).
- **Crossover filters**: Linkwitz-Riley (Siegfried Linkwitz and Russ Riley).
- **Parametric EQ**: matched second-order filters ("Matched Second Order Digital Filters", Martin Vicanek, 2016) and cascaded Butterworth sections for the high- and low-pass filters.
- **Sample-rate conversion**: Kaiser-windowed sinc (James F. Kaiser).
- **Noise reduction**: Wiener filtering with a noise profile.
- **DJ keys**: Camelot wheel notation, popularised by Mark Davis and Mixed In Key.
- **MIDI controllers**: the importer reads the [Mixxx](https://mixxx.org) mapping format (the mappings belong to their authors and the Mixxx community).
- **Use with AI**: [Model Context Protocol](https://modelcontextprotocol.io), an open specification.
- **Scores**: [MusicXML](https://www.w3.org/2021/06/musicxml40/) (W3C Music Notation Community Group) and [SMuFL](https://www.smufl.org).

## Development tools

CMake, Ninja, Visual Studio / MSVC, GCC and Clang, GitHub and GitHub Actions, Python (to generate the manuals), Google Chrome or Microsoft Edge (to print the brochure) and Playwright (to test the manual).

## Trademarks

Studio One, Cubase, Pro Tools, Ableton Live, Logic Pro, FL Studio, REAPER, rekordbox and Serato DJ are trademarks of their owners. AudioMasterTool is not related to them: they are named to say which program the keyboard shortcuts come from. From rekordbox (a trademark of AlphaTheta), the XML it exports itself is also read. Mixxx is free software: its controller mappings are read, and nothing of its own is included.

---

Is someone missing or is something wrong? Open an issue in the repository and it will be fixed.
