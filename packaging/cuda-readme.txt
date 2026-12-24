Yellow Belly LyricScribe @VERSION@  (Windows VST3 - CUDA GPU build)
======================================================

Transcribes sung or spoken vocals to plain text, entirely offline. Nothing is
uploaded anywhere. Exports .txt, .srt subtitles, or .lrc timed lyrics.


INSTALL
-------
1. Copy the "Yellow Belly LyricScribe.vst3" folder (the whole folder, not just the file
   inside it) into:

       C:\Program Files\Common Files\VST3\

2. Download a Whisper model - the plugin needs one and it is not included,
   because the good ones are over a gigabyte:

       https://huggingface.co/ggerganov/whisper.cpp/tree/main

   Start with  ggml-small.en.bin  (~500 MB). If your machine is quick, or you
   need a language other than English, use  ggml-large-v3-turbo.bin (~1.6 GB).

3. Put the .bin file in:

       %APPDATA%\LyricScribe\models

   If that is the only .bin in the folder, the plugin loads it automatically.
   Otherwise click "Model..." in the plugin and pick it.

4. Rescan plugins in your DAW.


USING IT
--------
Easiest: drag an audio file (.wav .mp3 .flac .aiff .ogg .wma) onto the plugin
window. It transcribes immediately - no need to play anything.

Or put it on a vocal channel, press Listen, play the part, press Stop, then
press Transcribe.

Edit any mistakes directly in the text box, then Copy or Export.


IMPORTANT - IT NEEDS AN ISOLATED VOCAL
--------------------------------------
Whisper is a SPEECH model. On a dry vocal stem it is good. On a full mix with
drums and instruments it produces nonsense. If you only have a full mix, split
the vocal out first with a stem separator.

Two settings matter for singing:
  Sensitivity  - push it higher than you would for speech. Sung vocals score
                 lower on the "is this speech?" test and get dropped otherwise.
  Hint words   - type the song title, artist, and any names or unusual words.
                 This fixes mangled proper nouns better than anything else.


SPEED
-----
This GPU build runs at roughly 50x realtime - a 3 minute vocal takes about
4 seconds.


REQUIREMENTS - READ THIS ONE
----------------------------
64-bit Windows, a CPU with AVX2, and a VST3 host, PLUS:

  * An NVIDIA graphics card, GTX 16 / RTX 20 series or newer.
    (Turing, Ampere, Ada or Blackwell. Older cards are not supported by
    current CUDA and will not work.)

  * The NVIDIA CUDA Toolkit installed:
        winget install --id Nvidia.CUDA --exact
    or  https://developer.nvidia.com/cuda-downloads

    This is a large install (~3 GB). The plugin uses NVIDIA's cuBLAS library
    from it and cannot run without it.

AFTER INSTALLING CUDA, FULLY CLOSE AND REOPEN YOUR DAW. A program that was
already running does not pick up the new system settings, and the plugin will
report that it cannot find CUDA until you restart it.

If any of this does not apply to you, download the CPU build instead. It works
everywhere with no extra installs, just slower.

The plugin tells you plainly if something is missing - look at the status line
along the bottom of its window.


LICENCES
--------
Speech recognition by whisper.cpp and ggml (MIT). Whisper models by OpenAI
(MIT). Built with JUCE.

This download also contains NVIDIA's CUDA runtime. It is not open source and
comes under NVIDIA's own terms:  https://docs.nvidia.com/cuda/eula
