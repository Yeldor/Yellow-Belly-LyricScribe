<p align="center"><img src="brandkit/farmer.png" alt="Yellow Belly: a farmer asleep on a couch with his belly out" width="420"></p>

# Yellow Belly LyricScribe

A plugin that listens to whatever passes through it and turns it into plain text, using
[whisper.cpp](https://github.com/ggml-org/whisper.cpp) running entirely offline. Audio passes through untouched — it is a listener,
not a processor, so you can leave it on a vocal channel permanently.

Exports plain text, `.srt` subtitles, or `.lrc` timed lyrics.

**[Download the latest version](https://github.com/Yeldor/Yellow-Belly-LyricScribe/releases/latest)** (Windows 64-bit: VST®3. macOS 13.3 or newer, Apple silicon and Intel: VST3 and Audio Unit). There is one for each system:

<img src="docs/vst-compatible.png" alt="VST Compatible" width="110">

| Download | Speed | Needs |
|---|---|---|
| `Yellow-Belly-lyricscribe` for Windows (`-win64`) | about 110x realtime on an RTX 5070 Ti, 60x on a laptop RTX 4050, 10x on AMD graphics built into the processor, 2-3x on the processor alone. The first run on a graphics card takes about 10 seconds longer | nothing: it uses your NVIDIA, AMD or Intel graphics card if there is one |
| `Yellow-Belly-lyricscribe` for Mac (`-mac`) | about 30x realtime on an M1 Ultra's GPU; Intel Macs use the processor and are much slower | nothing |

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
release from this page, checks its SHA-256 and swaps the plugin file. It contacts GitHub only when you press it. On a Mac it updates the VST3 and the Audio Unit together.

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

There are two Windows backends, chosen with `-DLS_BACKEND`:

| | `vulkan` (default, the download) | `cpu` |
|---|---|---|
| Runs on | any graphics card with Vulkan 1.2, otherwise the processor | the processor |
| Needs to build | the [Vulkan SDK](https://vulkan.lunarg.com/) (`winget install --id KhronosGroup.VulkanSDK --exact`) | nothing extra |

```bash
cmake -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

Needs Visual Studio 2022 with the "Desktop development with C++" workload and Git.

`package.ps1` builds the download and zips it into `dist\`. `build-windows.bat` builds it and installs it locally.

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

`Tools/GpuFailTest.cpp` (Vulkan backend only) makes the graphics card fail on purpose: too little memory, or a card that disappears
before or during the work. It checks that the processor finishes the job with the right words and that the program survives.

```bash
cmake --build build --config Release --target GpuFailTest
build/GpuFailTest_artefacts/Release/GpuFailTest.exe <model.bin> Tools/testdata/alpha.wav alpha <load|small|submit|fence>
```

### How it chooses what to run on

`TranscriptionEngine::load()` lists the graphics devices ggml found and takes a graphics card over graphics built into the
processor, then the one with the most memory. The status line names the device, so running on the slower processor can't hide.

The plugin has to work on computers where Vulkan doesn't:

- **No graphics driver.** `vulkan-1.dll` is delay-loaded, so the plugin starts without it. `prepareGraphics()` checks for it before
  ggml looks for devices, because a call into a missing DLL would take the DAW down.
- **The card can't hold the model, or fails while loading.** The model is loaded on the processor instead. whisper.cpp itself ends the
  program in this case, so [`cmake/patch-whisper.cmake`](cmake/patch-whisper.cmake) fixes the two places when it is downloaded.
- **The card fails during a transcription** (unplugged, driver reset). The same audio is transcribed again on the processor, and the
  card is left alone until the DAW restarts.

`LS_PORTABLE_BUILD` (default ON) caps ggml at an AVX2 baseline, for every backend. ggml otherwise compiles for the highest
instruction set the compiler accepts, which on a Zen 4 machine is AVX-512, and that crashes on most Intel consumer chips. Turn it
off only for a private build.

Up to version 0.8 there was a separate CUDA download. It needed a 3 GB toolkit on the user's computer and worked on NVIDIA cards only.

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
The graphics card code uses the [Vulkan](https://www.vulkan.org) headers by the Khronos Group (Apache 2.0 and MIT).

VST is a registered trademark of Steinberg Media Technologies GmbH.
