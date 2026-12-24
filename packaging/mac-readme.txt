

LYRICSCRIBE NEEDS A MODEL
It isn't included, because the good ones are over a gigabyte. Press "Get models" in the plugin, or go to
    https://huggingface.co/ggerganov/whisper.cpp/tree/main
Start with ggml-small.en.bin (about 500 MB). For the best quality, or a language other than English, use
ggml-large-v3-turbo.bin (about 1.6 GB). Put the .bin file in
    ~/Library/Application Support/LyricScribe/models
(in Finder: Go > Go to Folder). If it is the only one there, the plugin loads it by itself.

IT ALSO NEEDS AN ISOLATED VOCAL
Whisper is a speech model. A dry vocal works well; a full mix gives nonsense, so split the vocal out first.

SPEED
Apple silicon Macs transcribe on the GPU, far faster than realtime. Intel Macs use the processor, need one with
AVX2 (most from 2014 on), and are much slower. On Apple silicon, don't run the DAW under Rosetta.

Needs macOS 13.3 or newer. Speech recognition by whisper.cpp and ggml (MIT). Whisper models by OpenAI (MIT).
