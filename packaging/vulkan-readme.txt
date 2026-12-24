Yellow Belly LyricScribe @VERSION@  (Windows VST3)
=====================================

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
It uses your graphics card by itself: NVIDIA, AMD or Intel, with nothing extra to
install. The line at the bottom of the plugin names what it is running on.
The very first run takes about 10 seconds longer while the driver prepares the card.

Without a usable graphics card it says "CPU" there and uses the processor. That
gives the same text at 2-3x realtime: a 3 minute vocal takes 60 to 90 seconds.


REQUIREMENTS
------------
64-bit Windows, a CPU with AVX2 (anything from about 2014 onward), and a VST3
host. For the graphics card, a driver from about 2020 or newer (Vulkan 1.2).


LICENCES
--------
Speech recognition by whisper.cpp and ggml (MIT). Whisper models by OpenAI
(MIT). Built with JUCE.
