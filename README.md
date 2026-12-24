<p align="center"><img src="brandkit/farmer.png" alt="Yellow Belly: a farmer asleep on a couch with his belly out" width="420"></p>

# Yellow Belly LyricScribe

A plugin that listens to whatever passes through it and turns it into plain text, using
[whisper.cpp](https://github.com/ggml-org/whisper.cpp) running entirely offline. Audio passes through untouched — it is a listener,
not a processor, so you can leave it on a vocal channel permanently.

Exports plain text, `.srt` subtitles, or `.lrc` timed lyrics.

**[Download the latest version](https://github.com/Yeldor/Yellow-Belly-LyricScribe/releases/latest)** (Windows 64-bit: VST®3. macOS 13.3 or newer, Apple silicon and Intel: VST3 and Audio Unit). There are three:

<img src="docs/vst-compatible.png" alt="VST Compatible" width="110">

| Download | Speed | Needs |
|---|---|---|
| `Yellow-Belly-lyricscribe-cpu` (Windows) | about 2x realtime | nothing: get this one if you're unsure |
| `Yellow-Belly-lyricscribe-cuda` (Windows) | about 50x realtime | a GTX 16 / RTX 20 or newer NVIDIA card **and** the CUDA Toolkit installed |
| `Yellow-Belly-lyricscribe` (Mac) | about 30x realtime on an M1 Ultra's GPU; Intel Macs use the processor and are much slower | nothing |

![Screenshot](docs/screenshot.png)

## Install

### Windows

1. Close your DAW.
2. Copy the `Yellow Belly LyricScribe.vst3` folder from the zip into `C:\Program Files\Common Files\VST3`.
3. Get a whisper model (see below).
4. Open your DAW and rescan plugins. In FL Studio: *Options > Manage plugins > Find more plugins*.

### Mac

1. Close your DAW and unzip the `-mac` download.
2. Open Terminal, type `bash` and a space, drag `install.sh` from the unzipped folder onto the window, and press Return.
3. Get a whisper model (see below).
4. Open your DAW and rescan plugins.

It installs the VST3 and the Audio Unit into `~/Library/Audio/Plug-Ins`. The Terminal step is needed because Apple charges developers a
yearly fee to vouch for their downloads. This free plugin isn't registered, so macOS blocks it until its "downloaded from the
internet" mark is removed, which [`install.sh`](brandkit/mac-install.sh) does. The zip's read-me explains how to do it by hand.

Every plugin in the family starts with **Yellow Belly**, so searching for that finds them all.

## Update

Press the yellow **UPDATE** button at the bottom of the plugin, then restart your DAW. The button fetches the newest
release from this page (the same kind, CPU or CUDA, that you have), checks its SHA-256 and swaps the plugin file. It contacts
GitHub only when you press it. On a Mac it updates the VST3 and the Audio Unit together.

## The honest caveat

Whisper was trained on **speech**, not singing. Expect:

- **Dry, isolated vocal stem** → genuinely good. This is the intended use.
- **Vocal + light reverb/delay** → usable, with mistakes.
- **Full mix** → mush. Don't bother.

If you only have a full mix, run it through a stem separator first (Demucs,
RipX, FL's own stem splitter) and put LyricScribe on the resulting vocal.

Two settings matter a lot for singing:

- **Sensitivity** — raises how much sung/quiet material survives whisper's
  "is this even speech?" filter. Sung vocals score lower than spoken word, so
  push this higher than you would for a podcast.
- **Hint words** — seeds whisper's context with vocabulary. Put the artist name,
  song title, ad-libs, and any proper nouns in here. This fixes proper-noun
  mangling better than anything else.

## Getting a model

The plugin needs a whisper ggml model. Grab one from
[huggingface.co/ggerganov/whisper.cpp](https://huggingface.co/ggerganov/whisper.cpp/tree/main)
(the **Get models** button opens this) and drop the `.bin` into:

```
Windows:  %APPDATA%\LyricScribe\models
Mac:      ~/Library/Application Support/LyricScribe/models
```

If exactly one model is in that folder, the plugin loads it automatically.

| Model | Size | Notes |
|---|---|---|
| `ggml-base.en.bin` | ~150 MB | fast, rough on singing |
| `ggml-small.en.bin` | ~500 MB | good balance — start here |
| `ggml-medium.en.bin` | ~1.5 GB | noticeably better on sung vocals |
| `ggml-large-v3-turbo.bin` | ~1.6 GB | best quality, multilingual |

Drop the `.en` suffix for non-English models.

## Using it

**Fastest route — drop a file in.** Drag a `.wav/.aiff/.flac/.mp3/.ogg/.wma`
onto the plugin window (or hit **Load file...**). It decodes, resamples, and
transcribes immediately — no need to play anything in realtime. This replaces
whatever was captured.

**Or capture from the channel**, when the audio only exists inside the project:

1. Put LyricScribe on the vocal channel (post-fader, before heavy effects).
2. Hit **Listen**, play the section through, hit **Stop**.
3. Hit **Transcribe**.

Either way, fix whisper's mistakes directly in the text box, then **Copy** or
**Export**. Hand-corrected lines keep their original timings.

**Capture, then transcribe** is the default and gives the best results — whisper
sees the whole passage and can use context. **Live (rolling chunks)** transcribes
in ~10 s slices as you go; it is worse, because each chunk is judged in isolation,
but it is useful for long takes where you want to watch text appear.

The transcript is saved inside your project file, so it survives reopening.

## Building

There are two backends, chosen with `-DLS_BACKEND`:

| | `cpu` | `cuda` (default) |
|---|---|---|
| Speed | ~2.3x realtime | ~49x realtime |
| Download | 3 MB | 108 MB |
| Needs | nothing | NVIDIA GPU + CUDA Toolkit on the *user's* machine |

```bash
cmake -B build-cpu -G "Visual Studio 17 2022" -A x64 -DLS_BACKEND=cpu
cmake --build build-cpu --config Release

cmake -B build -G "Visual Studio 17 2022" -A x64 -DLS_BACKEND=cuda
cmake --build build --config Release
```

Needs Visual Studio 2022 with the "Desktop development with C++" workload and
Git; the CUDA backend additionally needs the NVIDIA CUDA Toolkit
(`winget install --id Nvidia.CUDA --exact`) and takes considerably longer to
build, because it compiles kernels once per GPU architecture.

`package.ps1` builds both and writes zips to `dist\`. `build-windows.bat` builds just the CUDA one and installs it
locally.

JUCE is resolved in this order: a local `JUCE/` folder, then `../MathParameter/JUCE`,
then a fetch of JUCE 8.0.14.

macOS: install the Xcode command line tools, CMake and Ninja, then run `bash brandkit/mac-build.sh`. It builds the VST3 and Audio
Unit for Apple silicon and Intel and puts the zip in `dist/mac`. The downloads are built by
[GitHub's own Macs](.github/workflows/mac.yml), which also install them and run `auval` and `pluginval` on Apple silicon and Intel.
The Mac backend is `metal`: the GPU on Apple silicon, the CPU (AVX2) on Intel. Each processor has to be configured on its own.

### Offline harness

`Tools/TranscribeFile.cpp` runs a WAV through the exact chunked downmix and
`LagrangeInterpolator` resample that `PluginProcessor::drainFifo` uses, then
transcribes it — so you can check the audio path and whisper settings without
loading a DAW.

```bash
cmake -B build -G "Visual Studio 17 2022" -A x64 -DLS_BUILD_TOOLS=ON
cmake --build build --config Release --target TranscribeFile
build/TranscribeFile_artefacts/Release/TranscribeFile.exe <model.bin> <audio.wav> [lang]
```

It prints the resample drift, which should stay at ±0.0 ms — if it doesn't, the
FIFO carry logic in `drainFifo` has regressed and `.lrc`/`.srt` timings will slide.

`Tools/LoadFileTest.cpp` goes further and drives the **real**
`LyricScribeAudioProcessor` through the drop-a-file path — model load, worker
decode, resample, auto-transcribe — so it tests the production state machine
rather than a reimplementation of it. Same `-DLS_BUILD_TOOLS=ON` switch:

```bash
cmake --build build --config Release --target LoadFileTest
build/LoadFileTest_artefacts/Release/LoadFileTest.exe <model.bin> <audio file>
```

It exits non-zero if no segments come back, so it works as a smoke test.

`Tools/StressTest.cpp` is the concurrency regression test. It runs a fake audio
thread calling `processBlock` at roughly realtime while dropping file A then file
B at delays from 0 to 1800 ms — before, during, and after decode and
transcription — and asserts the final transcript describes B and only B. It also
runs each delay with `armed` both off and on, so the audio thread is writing into
the FIFO while the worker resets it.

```bash
cmake --build build --config Release --target StressTest
build/StressTest_artefacts/Release/StressTest.exe <model.bin> <alpha.wav> <bravo.wav>
```

Test fixtures live in `Tools/testdata/` (`alpha.wav`, `bravo.wav`) - keep them in
the repo. They were originally generated into a temp folder, which got cleaned up
between sessions; the suite then reported 12/12 failures that looked exactly like
a concurrency bug but were just missing input files. If they ever go missing,
regenerate with `Tools/make-testdata.ps1`. Expect `0/12 trials failed`. whisper prints *"failed to encode/decode"* on stderr for
each superseded run — that is the cancellation path working, not an error.

**Run this after touching anything in the worker loop.** It caught a real bug:
commands used to be independent atomic flags checked in a fixed order, so a clear
requested *before* a load was applied *after* it and wiped the fresh transcript.
Commands now go through an ordered queue.

### Why two backends

Measured on a Ryzen 9 7940HS + RTX 4050 Laptop, `large-v3-turbo`, 68.5 s of speech:

| Backend | Time | Speed |
|---|---|---|
| CPU (8 threads, AVX2) | 29.4 s | 2.3x realtime |
| CUDA (sm_89) | 1.4 s | **49.2x realtime** |

Identical output - 24 segments either way. The 21x gap is worth having, but the
CUDA build cannot be handed to a stranger: it needs an NVIDIA card AND a 3 GB
toolkit install. So the CPU build is the public download and CUDA is opt-in.

The CUDA build refuses to run without a GPU rather than quietly falling back:

- **Configure time** - CMake globs the installed CUDA toolkits for `nvcc` and
  hard-errors with install instructions if there is none. This works even before
  `CUDA_PATH` reaches your shell. MSBuild's own CUDA targets still need that
  variable though - if configure fails complaining the CUDA Toolkit directory is
  empty, you are in a shell that predates the install. Open a new one.
- **Run time** - `TranscriptionEngine::load()` asks ggml for a
  `GGML_BACKEND_DEVICE_TYPE_GPU` device before touching the model, and refuses with
  *"No CUDA device found"* if there isn't one. Once loaded, the status line names the
  GPU it is actually running on, so a silent fallback can't hide.

`LS_CUDA_ARCH` defaults to `75-real;80-real;86-real;89-real;120` - Turing through
Blackwell, i.e. every card current CUDA still supports. Narrowing it to one
architecture makes the plugin silently refuse to load on every other card.

`LS_PORTABLE_BUILD` (default ON) caps ggml at an AVX2 baseline. It applies to
BOTH backends: ggml otherwise compiles for the highest instruction set the
compiler accepts, which on a Zen 4 machine is AVX-512, and the CUDA build still
contains and uses a ggml CPU backend. Turn it off only for a private build.

### The cuBLAS dependency — read this before wondering why the plugin vanished

The build links `cudart` statically but **`cublas64_13.dll` dynamically**, and
CUDA 13 puts its redistributables in `bin\x64\`, not `bin\`. If the host process
cannot find that DLL, the plugin does not load — and it fails *silently*: no error
dialog from the host, the plugin simply never appears in the scan. The standalone
shows the same symptom, sitting at ~5 MB with no window instead of ~400 MB with one.

The CUDA installer adds `...\CUDA\v13.3\bin\x64` to the machine `PATH`, so this
resolves itself — but only for processes started *after* the install. **If FL Studio
was already open when CUDA went in, fully quit and reopen it before rescanning.**

The `.vst3` is therefore **not portable**. Anyone without the CUDA Toolkit gets a
plugin that silently fails to load, and bundling the DLLs is not a real fix —
`cublasLt64_13.dll` alone is 442 MB, and Windows does not search a plugin DLL's own
directory for its dependencies by default. This is the accepted cost of the 21x.

## Prior art

[ReaSpeech Lite](https://github.com/TeamAudio/reaspeech-lite) by Team Audio does
the same thing as a VST3/ARA plugin, but it depends on REAPER's ARA host and API,
so it only runs inside REAPER. LyricScribe is a plain VST3 that works anywhere,
at the cost of having to capture audio through playback rather than reading the
timeline directly.

## Notes for future edits

Bump `VERSION` in `CMakeLists.txt` on every rebuild — it is displayed in the
plugin title bar via `LS_VERSION_STRING`, so it is how you tell which build the
DAW actually loaded.

## Licence, terms and privacy

- **Licence:** [AGPL-3.0](LICENSE), because it is built with the open-source edition of [JUCE](https://juce.com).
- **Terms:** it is free and provided as is, without warranty. You use it at your own risk. [Read the terms](TERMS.md).
- **Privacy:** it collects nothing. [Read the privacy policy](PRIVACY.md).
- **Credits:** [licences of the code by other people](THIRD-PARTY-NOTICES.txt) that is built in.

Speech recognition is by [whisper.cpp and ggml](https://github.com/ggml-org/whisper.cpp) (MIT), and the Whisper models are by OpenAI (MIT).
The Windows GPU download also contains NVIDIA's CUDA runtime, which is not open source and has [its own terms](https://docs.nvidia.com/cuda/eula).

VST is a registered trademark of Steinberg Media Technologies GmbH.
