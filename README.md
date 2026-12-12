<p align="center"><img src="docs/logo.png" alt="Tonetrace" width="600"></p>

<p align="center"><a href="https://taiigris.github.io/tonetrace/"><b>Website</b></a> · <a href="https://github.com/taiigris/tonetrace/releases/latest"><b>Download</b></a></p>

**Tonetrace** is a VST3 effect for macOS and Windows that turns a whole song into MIDI: drop an audio file on it (or record the track), and the MuScriptor model transcribes every instrument - drums included - while you can already play the song and watch the notes appear. Drag the result into your DAW as one MIDI track per instrument. Choose the model size (small, medium, large) and exactly which of its 35 instruments you want. The layout follows NeuralNote.

Tonetrace 5.2 for macOS and Windows: drag a song into the window or record it, every instrument is detected and separated, the notes appear step by step in the piano roll, playback starts right away, and the MIDI export has one track per instrument with the instruments preserved. You choose the model size (Small, Medium, Large) and the instruments (35, individually selectable) yourself.

![Tonetrace](docs/screenshot.png)

## Features

- **A whole song instead of a recording**: drag an audio file (wav, aiff, mp3, m4a, flac, and on macOS also caf; up to 10 min) into the window or use **Open song…** – or, as before, press **●** and play the track in the host (up to 2 min).
- **One recognizer**: MuScriptor (a transformer by Kyutai/Mirelo, running locally on the GPU via muscriptor.cpp: Metal on the Mac, Vulkan on Windows) transcribes the whole mix with all instruments **including drums** (GM drum notes). The Classic and Neural engines, the spectrogram and note drawing have been removed.
- **Step by step**: the model works in 5-second sections; each finished section adds its notes to the piano roll immediately. The part not yet analyzed is darkened ("Transcribing…"), the waveform shows it dimmed, and the status line shows the progress.
- **Playback during analysis**: Play is active as soon as the file is decoded (a few seconds). Both the original and the notes are played (built-in synth, drums as a small GM kit); balance them with **ORIG – MIDI**, set the level with **VOL**; **MUTE** silences the track's own signal.
- **Instruments at a glance**: on the left, one strip per detected instrument (color chip, name, note count and pitch range or "hits · kit map"), **M**/**S**, a fader with dB value and a level meter. Each instrument family has its own color in the piano roll; muted instruments are dimmed. Hovering over a note shows its pitch and instrument.
- **Waveform on top, piano roll below** (like NeuralNote): click or drag to set the playhead, Cmd+wheel or pinch to zoom, wheel to scroll, Option+wheel to change the row height, **[|]** follows the playhead; the zoom slider at the bottom right shows the whole song when moved all the way to the left.
- **Choosing instruments**: clicking **ALL ▾** next to "INSTRUMENTS" opens the selection with all 35 instruments of the model, grouped by family (Keys, Mallets & Perc., Organ, Guitars, Bass, Strings, Voice, Brass, Reeds, Winds, Synths, Drums; clicking a family toggles all of it). Two modes:
  - **Keep only these** (default): the model listens to everything; only the selected instruments are shown, played and exported. Exact assignment; the change takes effect immediately without a new analysis; "All" brings everything back.
  - **Model listens only for these**: the model is restricted to the selected instruments (MuScriptor conditioning) and analyzes again. This brings out quiet parts better, but may attribute notes of other instruments to the selected ones (in testing: bass + drums only → the guitar riff ends up in the bass).
  ![Instrument selection](docs/screenshot-instruments.png)
- **Choosing the model**: click **MODEL: MEDIUM ▾** in the header: **Small** (209 MB, fastest, coarser), **Medium** (618 MB, recommended) or **Large** (2.7 GB, most accurate, slowest). A loaded song is re-analyzed with the new model right away while playback continues. The choice applies to all instances on this computer and is remembered (`~/Library/Tonetrace/model-size`, Windows: `%LOCALAPPDATA%\Tonetrace\model-size`).
- **MIDI export**: **Drag MIDI out** (drag into the arrangement view) or **Export MIDI out** (save a file): SMF type 1, one track per audible instrument, drums on channel 10, starting at the beginning of the song, tempo from **EXPORT TEMPO** (default: host tempo). Mute/Solo decide what gets exported.
- **Instruments are preserved on export**: every track carries the GM bank (Bank Select 0/0), a Program Change and the GM sound name (Instrument Name event, e.g. "Electric Bass (finger)", "Standard Kit"); the file starts with GM System On. A GM-capable sound source in the DAW (e.g. Logic/GarageBand, a GM plug-in or an external GM synth) therefore picks the right instrument on its own after import; in hosts that ignore Program Changes (Ableton Live), the track and instrument names show which instrument belongs where.
- **Model download**: each size is downloaded once from Hugging Face on first use into `~/Library/Tonetrace/models/` (Windows: `%LOCALAPPDATA%\Tonetrace\models`) (SHA256-verified); the song can already be played in the meantime, and transcription starts on its own as soon as the model is available. The model menu shows which sizes are already on the computer. **The model weights are CC BY-NC 4.0 – non-commercial use only.**
- **Project state**: all detected notes with their instruments, the instrument selection, mixer, export tempo and song path are saved; when the project is opened, the song is read from its file again (the notes are not recomputed). A recording is saved together with its audio (mono, 22 kHz).
- No JUCE; the only third-party code is the VST3 SDK (wrapper) and muscriptor.cpp + ggml (MIT; fetched at build time, pinned commit).

## System requirements

**macOS**

- macOS 12 or later; transcription requires **Apple Silicon** (on Intel the plug-in runs but reports "needs an Apple Silicon Mac")
- A VST3-capable host: Ableton Live 12, FL Studio (macOS) and other VST3 hosts
- A one-time internet connection for the model (Small 209 MB, Medium 618 MB, Large 2.7 GB) and enough storage (the model plus about 200 MB for a 10-minute song; Large needs about 3 GB of RAM)

**Windows**

- Windows 10 or 11, 64-bit, a VST3-capable host (Ableton Live, FL Studio, Reaper, Cubase, Bitwig, Studio One …)
- For fast transcription, a graphics card with a Vulkan driver (NVIDIA, AMD, Intel; every current driver includes Vulkan). Without one, the CPU does the work, which takes several times the song length (choose the Small model in that case)
- Model download and storage as on macOS; mp3/m4a/flac need Media Foundation (on "N" editions the Media Feature Pack), wav and aiff always work

## Installation

### Windows

Extract `Tonetrace-5.2.0-Windows.zip` completely and double-click **`Install.cmd`** (asks for administrator rights). `Tonetrace.vst3` goes to `C:\Program Files\Common Files\VST3`, the standard VST3 folder. Then rescan in the DAW. Remove it with **`Uninstall.cmd`**; models (`%LOCALAPPDATA%\Tonetrace\models`) and MIDI files (`Music\Tonetrace`) are kept.

### macOS

From the ZIP `Tonetrace-5.2.0-macOS.zip` (when building it yourself, `./build.sh --release-zip` puts it in `dist/`):

```bash
unzip Tonetrace-5.2.0-macOS.zip && cd Tonetrace-5.2.0
./install.sh
```

`install.sh` copies `Tonetrace.vst3` to `~/Library/Audio/Plug-Ins/VST3`, signs it ad hoc and removes the quarantine attribute.

**Gatekeeper:** the bundle is only signed ad hoc and not notarized. If needed:

```bash
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/Tonetrace.vst3
```

**Uninstalling:** `./uninstall.sh` (also removes an old Live bridge from Tonetrace 4; with `--logs` it removes the log folder as well). The models in `~/Library/Tonetrace/models/`, the model choice in `~/Library/Tonetrace/model-size` and exported MIDI files in `~/Music/Tonetrace` are kept (to remove them, delete the `~/Library/Tonetrace` folder).

## Host setup

**Ableton Live:** Settings > Plug-Ins > turn on "Use VST3 Plug-In System Folders", rescan. Put Tonetrace on any track (for a recording, on the track with the audio). Without a loaded song, the audio passes through unchanged.

**FL Studio (macOS):** Options > Manage plugins > Find plugins, load Tonetrace into a mixer slot.

## Quick start

1. Put Tonetrace on a track and open its window.
2. Drag a song into the window (or use **Open song…**). The waveform appears after a few seconds.
3. **▶** (or Space) – the song plays while the notes appear section by section. The instruments show up on the left.
4. Listen with **M**/**S** and the faders, crossfade between the original and the notes with **ORIG – MIDI**. Want only certain instruments? Click **ALL ▾** next to "INSTRUMENTS" and select them. A different model? Click **MODEL ▾** at the top.
5. Set **EXPORT TEMPO** to the song's tempo and drag **Drag MIDI out** into the arrangement view: one MIDI track per instrument.

### Keys

| Key | Action |
|---|---|
| Space | Play / Pause |
| Return | Go to start |
| Cmd+O (Windows: Ctrl+O) | Open song |
| Cmd+E (Windows: Ctrl+E) | Export MIDI (save) |
| Cmd+wheel / pinch (Windows: Ctrl+wheel) | Time zoom |
| Wheel, Shift+wheel | Scroll rows / time |
| Option+wheel (Windows: Alt+wheel) | Row height |

## Diagnostics and troubleshooting

- **Log:** `~/Library/Logs/Tonetrace/Tonetrace.log`, Windows: `%LOCALAPPDATA%\Tonetrace\Logs\Tonetrace.log` (1 MB x 3 files, never written from the audio thread). On Windows, it records when the model loads whether the GPU (`loaded on NVIDIA …`) or the CPU is doing the work.
- **Diagnostics panel:** button at the top right or "Diagnostics" in the About overlay: version/build, host, sample rate, DSP load, overruns, model status ("Transcription model"), frame rate, last error, **Copy report**, **Save report…**, **Open log folder**.
- **"Transcription unavailable"** in the status line gives the reason (download failed, Intel Mac, damaged file). The song stays playable.
- **Plug-in does not appear:** rescan, remove the quarantine attribute (see Installation).
- **Crash reports** are in `~/Library/Logs/DiagnosticReports`; `build.sh` aborts if a run produces new `tonetrace_*` reports.

## Building from source

Requirements: Xcode (clang, codesign, iconutil) and CMake 3.20+. The VST3 SDK (MIT, not in the repository) is cloned once:

```bash
mkdir -p external && git clone --depth 1 --branch v3.8.1_build_84 https://github.com/steinbergmedia/vst3sdk.git external/vst3sdk
cd external/vst3sdk
git submodule update --init --depth 1 base pluginterfaces public.sdk cmake
cd ../..
./build.sh
```

| Command | Effect |
|---|---|
| `./build.sh` | Build, unit tests, transcription test (real model, if present), UI test, benchmark, installation, signing, validator, host test, screenshots, crash report check |
| `./build.sh --no-install` | Build, unit tests, transcription test and UI test |
| `./build.sh --release-zip` | Like `./build.sh`, then `dist/Tonetrace-5.2.0-macOS.zip` |

### Windows (cross-build from WSL)

Built under WSL (or Linux) with [llvm-mingw](https://github.com/mstorsjo/llvm-mingw) (UCRT, extracted to `~/opt`), CMake 3.25+ and Ninja; for the GPU additionally the [Vulkan SDK](https://vulkan.lunarg.com) (`glslc`, headers) and [SPIRV-Headers](https://github.com/KhronosGroup/SPIRV-Headers) (installed into the SDK). VST3 SDK as above.

```bash
./build-windows.sh                 # build, unit tests, transcription test (GPU), UI test, validator, host test, screenshots
./build-windows.sh --release-zip   # then dist/Tonetrace-5.2.0-Windows.zip
```

Under WSL the tests run directly as `.exe` files on Windows; on plain Linux it only builds. Without the Vulkan SDK, a CPU-only version is built. The plug-in needs no DLLs other than those shipped with Windows: the C++ runtime is linked in, and Media Foundation and `vulkan-1.dll` are loaded only when needed.

muscriptor.cpp + ggml are fetched as an arm64 sub-build (pinned commit) and combined with an x86_64 stub via `lipo`. The version lives only in `VERSION`.

## Project structure

```
src/vst3/         VST3: processor, controller (parameters, state), entry/factory, editor (NSView / HWND)
src/core/         Core: document (song, notes, transcription progress), jobs (loading, transcription), audio thread (recording,
                  playback of original + notes), state, mixer, instruments, song import, diagnostics, log
src/analysis/ml/  MuScriptor: registry and note conversion (MuScriptorEngine), download and loading (MuScriptorTranscriber.mm),
                  C++23 bridge (muscriptor/, arm64; stub for x86_64), audio files via Core Audio (AudioFileDecoder.mm), resampler
src/preview/      Note synth (tones + GM drum kit, level per instrument), lock-free note table for the audio thread
src/midi/         MIDI writer (SMF type 1) and export planner (one track per instrument)
src/state/        State codec v6, editor settings
src/ui/           Cocoa UI: main view, instrument strips, waveform, piano roll, controls, About, diagnostics
src/ui/win/       Windows UI: the same view on Direct2D/DirectWrite (own small view tree)
cmake/            Mac.cmake, Windows.cmake, MuScriptor sub-build, llvm-mingw toolchain
tests/            Unit tests (fake decoder and fake model with sections), demo song for the tools
tools/            mstest (real model), UI test, screenshots, benchmark, host test, logo/icon, release files
```

## Performance

Measured with `tonetrace_bench` (release, native), details in `docs/PERFORMANCE.md`:

- Audio thread (48 kHz, 64 frames): idle 0.01 %, recording 0.01 %, song + notes of all instruments 0.3 % on average, peak below 2 % (target: average < 5 %, peak < 25 %). No allocations, no locks.
- Memory: empty instance about 6 MB, with a 10-minute song about 195 MB (plus the model).
- Transcription (Medium): on Windows with an RTX 3080 (Vulkan), the 15-second test excerpt in 6.4 s including model loading; on the CPU (Ryzen 7 5800X) about 2.5 times the song length. On the Mac about a third of the song length on Apple Silicon (a 5-minute song in about 112 s including model loading); notes arrive every 5 s of audio. 15-second test excerpt including loading: Small 2.4 s, Medium 5.7 s, Large 19 s.
- Editor: one full frame (1280 × 800, 5 instruments, playback) about 4 ms.

## Known limitations

- Ableton Live and FL Studio were not launched during development: the host test, UI test, validator and transcription test were checked.
- The song tempo is not detected: set **EXPORT TEMPO** to the song's tempo before exporting (the default is the host tempo).
- The instruments are the model's 35 groups (e.g. "Distorted Guitar", "Synth Pad"); two identical instruments end up in one track. With "Model listens only for these", the model may attribute notes of unselected instruments to the selected ones; "Keep only these" never does. The model does not predict velocity (all notes have velocity 100).
- The model is unreliable on purely synthetic sounds (bare sawtooth, sine); on real tracks it also returns pad chords, which you may want to mute.
- Note playback is a simple synth for monitoring, not an instrument sound.
- If the song file is gone when the project is opened, the notes remain and the original is silent (notice in the banner).
- Note editing (drawing, moving, undo) no longer exists; projects from Tonetrace 4 are not loaded (notice "saved by Tonetrace 4").
- The editor only works if the processor and controller run in the same process (all common Mac hosts).

## Changelog

### 5.2.0 for Windows – Tonetrace runs on Windows

- **Windows version:** VST3 for Windows 10/11 (64-bit) with the same features as 5.2.0 on the Mac. The UI is a 1:1 rebuild on Direct2D/DirectWrite (song via drag & drop, Drag MIDI out, file dialogs, tooltips, high DPI).
- **GPU via Vulkan:** transcription runs on the graphics card (RTX 3080: 15 s of audio in 6.4 s). Without a Vulkan driver the plug-in still loads and computes on the CPU (the SSE4.2, AVX or AVX2 variant is chosen at runtime, threads limited).
- **Song import:** custom readers for wav and aiff, mp3/m4a/flac via Media Foundation; model download via WinHTTP with SHA256 verification into `%LOCALAPPDATA%\Tonetrace`.
- **Installation:** ZIP with `Install.cmd` / `Uninstall.cmd` (VST3 system folder).
- **Build and tests:** `build-windows.sh` (cross-build from WSL with llvm-mingw) builds and tests on Windows: 39 unit tests, transcription test with the real model, UI test, Steinberg validator (47 tests), host test (including 200 editor cycles and 8 parallel instances). The shared core is the same for both systems.

### 5.2.0 – Instruments preserved in the MIDI export

- **Instruments in the export:** every instrument track starts with the GM sound name (Instrument Name event, e.g. "Electric Bass (finger)", "Standard Kit"), Bank Select 0/0 and a Program Change; the tempo track carries GM System On. A GM-capable sound source picks the instrument on its own after import, without manual reassignment. Hosts that ignore Program Changes (Ableton Live) show through the track and instrument names which sound belongs where.
- **Monitoring fixed:** Tonetrace now reports an infinite tail to the host (VST3 tail). Previously hosts were allowed to put the plug-in to sleep on an empty or silent track, and playback of the song and notes stayed silent. If a host provides no input, processing still happens (silence plus playback).
- **Tests:** 2 new host checks (tail, processing without an input bus), 3 new unit tests (instruments in the export including a round trip through the parser, all 128 GM names, a track without an instrument).

### 5.1.0 – Model and instrument selection

- **Selectable model size:** menu on the model display at the top: Small (209 MB), Medium (618 MB, default) or Large (2.7 GB), each with its own download (SHA256-verified) and an indication of whether that size is already on the Mac. The choice is global and remembered; a loaded song is re-analyzed immediately while it keeps playing. In narrow windows the display gets shorter ("MEDIUM ▾") instead of disappearing.
- **Individually selectable instruments:** a selection with all 35 instruments of the model grouped by family (a family can be toggled as a whole, All/None, Escape/Return). "Keep only these" filters the full analysis immediately; "Model listens only for these" restricts the model itself (MuScriptor conditioning) and analyzes again. Strips, piano roll, playback and export show only the selected instruments.
- **Re-analysis:** a new analysis of the same song without reloading it; updates from a superseded analysis are discarded.
- **State v7:** instrument selection, mode and all detected notes (the selection can be changed after opening a project); v6 projects (5.0) still load.
- **Tests:** 9 new unit tests (selection, model sizes, filtering without re-analysis, focus with re-analysis, discarded late updates, state v7/v6), 13 new UI checks; mstest checks bass + drums with the real model and optionally loads further sizes (Small and Large on the 15-second test excerpt: 451 and 466 notes respectively, guitar, bass, drums).

### 5.0.0 – Redesign after NeuralNote

- **Only the recognizer that works:** MuScriptor is the only note recognizer. The Classic and Neural engines (spectrogram analysis, pitch lines, Basic Pitch/CoreML), note editing with undo, Snap/Magnet/Tuning, Quick Grab, the Live bridge and the sampler track have been removed.
- **UI like NeuralNote:** transport bar (back, play/pause, follow, record, time, model status, ORIG–MIDI, volume, mute), instrument strips with chip, note count, pitch range, M/S, fader and meter, master meter, song header with export tempo, Export and Drag MIDI out, waveform with time ruler, piano roll with instrument colors, status line with progress and zoom. The spectrogram in the middle is gone.
- **Streaming:** each 5-second section from the model lands in the document immediately; the song is playable as soon as it is decoded; the model is loaded on demand and transcription starts on its own after the download.
- **Playback:** original (stereo) and note synth with GM drum kit, mute/solo/fader per instrument, sample-accurate note starts, level per instrument; no allocations on the audio thread (tested with an allocation counter, also while notes keep arriving).
- **State v6:** parameters (Record, Mix, Volume, Mute input, Bypass), mixer, export tempo, document; the song is re-read from its file, recordings keep their audio.
- **Memory:** decoding directly to 16 bit; the model receives a mono 16 kHz signal without a float copy of the whole song (10-minute song 195 instead of 411 MB).
- **Tests:** new unit tests (streaming with a staggered fake model, playback during analysis, mixer, recording, cancellation, waiting for the model download, state v6, real-time safety), a new UI test (47 checks); mstest loads the test excerpt as a song via Core Audio and checks streaming, playback and multi-track MIDI with the real model.

### 4.7.0 – Whole song, one MIDI track per instrument

- **Song import:** **Load Song…** and drag & drop of an audio file (Core Audio: wav, aiff, mp3, m4a, flac, caf; up to 10 min) replace the recording. The song is analyzed like a recording (spectrum, lines, key) and then fully transcribed by MuScriptor; progress and Cancel via the Grab button, Undo restores the previous document.
- **Instruments:** each note carries its instrument (GM program or drums). One color per instrument family in the map, instrument name in the hover label, right-click → **Select instrument**. Identical pitches from two instruments are no longer merged.
- **MIDI:** as soon as notes carry an instrument, the export writes one track per instrument (name, Program Change, drums on channel 10, up to 15 melodic channels, shared beyond that), for songs starting at the beginning of the song and named "<Song> Tonetrace <BPM>bpm.mid". Recordings without instruments still export a single track as before. New: a note-off never lies after the next note-on of the same key (previously, rounding could lose notes that directly followed one another).
- **State v5:** instrument per note and song name; v4/v3 still load. Waveform and audio are omitted if they are too large for the state (instead of making loading fail).
- **Tests:** 13 new unit tests (instruments, multi-track MIDI, channel allocation, state v5, import with fake decoder and fake model, fallback, cancellation); `tonetrace_mstest` now additionally loads the test excerpt as a song via Core Audio and the real model (Distorted Guitar, Bass, Drums; one track per instrument).

### 4.6.0 – MuScriptor engine (optional)

- **Recognition:** a third Quick Grab engine, **MuScriptor** (muscriptor.cpp, model `medium`): all instruments of a mix including drums, drum hits as 1/16 notes (never overlapping the next hit of the same drum). The Quick Grab slider has no effect with MuScriptor (the model has no threshold). On the 156.83 s reference window: 4 of 8 rows, F2 99 % (Classic 2/8, Neural 3/8); measurement in `docs/RESULT-4.5-erkennung.md`.
- **Model:** download (620 MB) in the background the first time the engine is selected, SHA256-verified, into `~/Library/Tonetrace/models/`; progress in the notice banner and in the diagnostics panel ("MuScriptor engine"). Weights CC BY-NC 4.0 (non-commercial only), not included in the plug-in.
- **Build:** muscriptor.cpp + ggml as an arm64 sub-build (pinned commit), combined with an x86_64 stub via `lipo`; on Intel Macs the engine reports "needs Apple Silicon" and Classic runs. New test `tonetrace_mstest` (real model on the muscriptor.cpp test excerpt: plug-in path = direct call, faster than real time, silence), skipped while the model is missing.
- **Robustness:** the model weights are released before ggml tears down the Metal devices (otherwise a crash when the host quits). Editor state stays v5; the engine byte now takes 0/1/2.


### 4.5.0 – Neural engine (optional)

- **Recognition:** a second Quick Grab engine, **Neural**, using the Basic Pitch model (Spotify, Apache-2.0) via CoreML, switchable in the options popover (**Engine: Classic / Neural**, editor state v5, older states load with Classic). Custom decoder (hysteresis, onset peaks, bridging gaps up to 1/8 note), followed by the Tonetrace rules: minimum length 1/16 at host BPM, no short low notes on the kick, the Quick Grab slider sets the activation threshold (0 % = 0.6, 100 % = 0.35).
- **Measurement:** reference track F2 72 % instead of 24 %, F1 in one piece, false positives 5 instead of 11; techno mixes note F1 0.61 to 0.75 instead of 0.44 to 0.60 and fragmentation at most 1.04; fewer notes on white noise. The acceptance criteria for making it the default (6 of 8 rows, duration F1 >= 0.85 in all techno mixes, old mixes >= 4.4.1) were not met, so **Classic remains the default**. Details in `docs/ACCURACY.md`.
- **Robustness:** without the model, on CoreML errors or without stored audio, Classic runs, with a notice banner and a log entry; the diagnostics panel shows the engine status. The model loads only on the first Neural grab, on a background thread; the audio thread is unchanged.
- **Tests:** 126 unit tests (new: resampler, decoder, windowing, tempo and kick rules, fallback to Classic, editor state v5) and a model test with the real model (`tonetrace_mltest`: F1 sustained plus F2 with its own attacks, silence, real-time factor 0.015).

### 4.4.1 – Octave notes with their own attacks

- **Recognition:** a candidate at a harmonic interval (octave, fifth above, etc.) from a stronger lower tone is no longer automatically discarded as an overtone: if it does not start and end together with that tone (onset and end both within 60 ms), it stays a note of its own (Quick Grab, second pass with exact overtone subtraction). On the reference track, F2 coverage rises from about 24 to 36 %; the 70 % target is still missed. Gates, noise and old mixes unchanged (F1 still >= 4.3 in all rows). Details in `docs/ACCURACY.md`.
- **Tests:** 115 unit tests (new: octave note with its own attacks next to a sustained bass).

### 4.4.0 – Sustain detection, widescreen UI

- **Recognition (Quick Grab):** new sustain detection (`src/analysis/SustainGrab.cpp`).
  - *Hysteresis* (off at T_on − 7.5 dB instead of a single threshold) and a *116 ms median*: tones no longer flicker around the threshold.
  - *Pump compensation*: dips of up to 20 dB do not end a tone, and from 6 dB only with a new attack; gaps up to 1/8 note at host BPM are bridged (sidechain dips of 6 to 12 dB).
  - *Drum frames treated as unknown*: the transient gate and the HPSS mask no longer cut sustained tones off at every hit; the kick (beat grid, pulse check) is detected and not turned into a note.
  - *Bass fundamental* from long windows (0.74 s for C1 to B1, 0.37 s for C2 to B2) and overtone cancellation with tolerance.
  - *Ghost note and noise filters*: weak fragments next to much stronger notes (leakage, subharmonics) and fragments without a spectral peak (noise, hi-hat residue) are discarded.
  - *Threshold relative to the octave band* (globally bounded), *minimum length* 1/16 note at host BPM (fallback 120 ms).
  - Why: 4.3 lost sustained bass notes and chopped up pads in techno; numbers (fragmentation, duration F1, old mixes, reference track) in `docs/ACCURACY.md`.
- **UI:** widescreen 1280 × 720 (minimum 1024 × 600), header (logo, status Key · BPM · Tuning · note count, Help, Snap, View, Options, Info), keyboard and large map on the left at full height, a 200 px panel on the right (Gain, Range, Speed, Quick Grab, Record, Reset, Preview, Drag MIDI highlighted, Save .mid, New Sampler Track, Undo/Redo). Secondary switches in the options popover. Default zoom **Fit** (the whole recording fills the width), no status bar. Calm look: gray palette and one accent color (turquoise), flat buttons, 8 px grid.
- **State:** unchanged (format and parameter IDs stable, projects from 4.2 and 4.3 load); older window sizes below the new minimum are raised.
- **Tests:** 114 unit tests (new: techno mixes, fragmentation, bass resolution, hysteresis, kick pulse, minimum length, stable parameter IDs), 12 Python tests, UI test with layout checks at 1280 × 720 and 1024 × 600 (no overlap, nothing out of bounds) and popover.
- **Tools:** `tools/accuracy.sh` and `tools/accuracy.cpp` (mixes, window scan and reference comparison).

### 4.3.0 – Full spectrogram, free notes, sampler track in Live

- **Spectrum view (default) / Lines:** full, finely resolved spectrogram (8 bins per semitone, multi-resolution, interpolation, heat scale up to white), tiled and cached; Lines is the view from 4.2. Hide drums and Fundamentals are off by default in the Spectrum view and only darken (about 30 %).
- **Free notes:** default snap 1/16 (Onset remains an option), Magnet off by default and only active when drawing new notes, `Alt` inverts Snap and Magnet. Moving and resizing are never tied to lines or onsets. Click and drag always draws a note; click-to-grab only with the new switch **Grab on click** (off by default). Note bars are thin (5 to 6 px) and turquoise-green.
- **Recognition like v3:** Quick Grab uses the v3 analysis (salience and segmentation on the harmonic component), segments from 120 ms; the fine pitch is used only to determine cents. Measurable comparison with v3 in `docs/ACCURACY.md` (F1 at least as good in every mix), tool `tools/compare_v3.sh`.
- **Live bridge:** new folder `live-bridge/TonetraceBridge` (MIDI Remote Script), button **New Sampler Track**, switch **Sampler track on Drag**, status display **Live bridge**, file-based protocol in `~/Library/Application Support/Tonetrace/bridge`. `build.sh` and `install.sh` install the bridge, `uninstall.sh` removes it.
- **State:** editor state v4 (reads v1 to v3), projects from 4.2 load unchanged (Spectrum view, Onset and Magnet stay as saved).
- **Tests:** 106 unit tests (new: default values, free drawing and moving into rows without energy, 4.2 state, fine spectrum, 120 ms filter, bridge client), 12 Python tests for the Remote Script, UI test with free drawing and moving into rows without energy.

### 4.2.0 – Glowing note map

- Tones are glowing heat stripes: a core of about 2 px (white-yellow), a Gaussian glow up to about 8 px and a dark red/violet haze around strong lines, blended additively. Color scale black, dark violet, magenta, red, orange, yellow, white. Brightness follows the level of each frame (with slight texture). Weak partials and overtones (with *Fundamentals*) are faint, thin violet-blue lines. Gain and Range control brightness and contrast.
- Glow rendering runs in the cached tile bitmaps (precomputed Gaussian profiles, colormap LUT, 4 subpixel phases); the audio thread is unchanged.
- Row grid almost black: no stripes for black keys, only a subtle line at C and a very faint one between E and F. Row hover remains, more subtle.
- Narrow keyboard (14 px key strip, C labels to its left); the active key lights up turquoise. The map is 16 px wider.
- Notes are flat green bars (#2FBF5B, 5 to 7 px, no border), selected ones orange (#FF9F43), the ghost note a semi-transparent bar. The name appears next to the bar only on hover or selection. Hover label and segment outline with a thin light line.
- Compact waveform lane (44 px) in muted turquoise; new **Wave** toggle in the options popover (on by default, editor state v3, reads v1 and v2).
- Tests: 90 unit tests (new: colormap LUT, glow profile, wave toggle state); the tools' version checks follow the VERSION file.

### 4.1.0 – Precise note map

- The map shows thin, sharp peak lines at the exact pitch instead of whole semitone bars (peak map, multi-resolution, parabolic interpolation, peak tracking with ±40 ct and gaps up to 2 frames). The old heatmap remains as a fallback for recordings without lines.
- New: click-to-grab, ghost note, hover label with cent deviation, row highlighting and key glow, segment outline, a brief flash of the line after a note is created.
- New: **Fundamentals** (darken overtones), **tuning detection** with **Align** and manual trim (±50 ct), snap mode **Onset** (default) with its own onset detection (spectral flux, 6 ms grid).
- Magnet and Quick Grab use the lines instead of the row energy. Drawn notes are narrower and centered in the row.
- Piano roll grid, new controls (Fundamentals, Align, Tuning) with tooltips and status line; the snap list gains *Onset*.
- State: format unchanged (v4), editor state v2 (reads v1), projects from 4.0 still load.
- Tests: 84 unit tests (new: tuning ±3 ct, peak accuracy ≤ 5 ct, semitone separation E2/F2 and C5/C#5, overtones ≤ 25 %, vibrato, click-to-grab ±30 ms, onset snap ±15 ms, migration), UI test with hover label, ghost and click-to-grab.

### 4.0.0

Map & Draw: live spectrogram, note drawing, MIDI export, preview, diagnostics (see above).

## License notes

The Tonetrace source code is licensed under the **MIT License** (see `LICENSE`): free to use, modify and redistribute, including commercially. This does not apply to the MuScriptor model weights that the plug-in downloads at runtime (CC BY-NC 4.0, see below).

Steinberg's VST3 SDK is licensed under the MIT License and is included from `external/vst3sdk` at build time.
Note recognition links muscriptor.cpp and ggml (MIT) as well as pffft (FFTPACK license); the model weights (Kyutai/Mirelo) are licensed under CC BY-NC 4.0, are not bundled but downloaded on first use, and may only be used non-commercially. Details in `THIRD_PARTY_LICENSES.md`.
The layout and behavior of the UI follow NeuralNote (Damien Ronssin, Apache-2.0); no code or assets were taken from NeuralNote, Tonetrace implements everything itself.
VST is a registered trademark of Steinberg Media Technologies GmbH.
