/*
    Drives the real LyricScribeAudioProcessor through the drop-a-file path:
    load model -> requestAudioFileLoad -> worker decodes, resamples, auto-transcribes.

    This exercises the production worker state machine, not a reimplementation of it.

        LoadFileTest <model.bin> <audio file>
*/

#include "PluginProcessor.h"

#include <cstdio>

namespace
{
    bool waitUntil (std::function<bool()> condition, int timeoutMs, const char* what)
    {
        const auto deadline = juce::Time::getMillisecondCounter() + (juce::uint32) timeoutMs;

        while (juce::Time::getMillisecondCounter() < deadline)
        {
            if (condition())
                return true;

            juce::Thread::sleep (100);
        }

        std::printf ("TIMEOUT waiting for %s\n", what);
        return false;
    }
}

int main (int argc, char* argv[])
{
    if (argc < 3)
    {
        std::printf ("usage: LoadFileTest <model.bin> <audio file>\n");
        return 1;
    }

    const juce::ScopedJuceInitialiser_GUI juceInit;

    const juce::File modelFile { juce::String (argv[1]) };
    const juce::File audioFile { juce::String (argv[2]) };

    if (! LyricScribeAudioProcessor::isSupportedAudioFile (audioFile))
    {
        std::printf ("ERROR: %s is not an accepted audio file\n",
                     audioFile.getFullPathName().toRawUTF8());
        return 1;
    }

    LyricScribeAudioProcessor processor;

    processor.requestModelLoad (modelFile);

    if (! waitUntil ([&] { return processor.isModelLoaded(); }, 120000, "model load"))
    {
        // The processor reports *why* it refused - a missing CUDA device, a bad
        // model file - so print that rather than a bare timeout.
        std::printf ("status : %s\n", processor.getStatus().toRawUTF8());
        return 1;
    }

    std::printf ("model  : %s\n", processor.getModelFile().getFileName().toRawUTF8());

    const int versionBefore = processor.getTranscriptVersion();

    processor.requestAudioFileLoad (audioFile);

    // the worker sets busy while decoding, then again while transcribing
    if (! waitUntil ([&] { return processor.getTranscriptVersion() != versionBefore; },
                     600000, "transcript"))
    {
        std::printf ("status : %s\n", processor.getStatus().toRawUTF8());
        return 1;
    }

    waitUntil ([&] { return ! processor.isBusy(); }, 60000, "worker idle");

    std::printf ("file   : %s\n", audioFile.getFileName().toRawUTF8());
    std::printf ("decoded: %.3f s at 16 kHz\n", processor.getCapturedSeconds());
    std::printf ("status : %s\n\n", processor.getStatus().toRawUTF8());

    const auto segments = processor.getTranscript();

    for (const auto& s : segments)
        std::printf ("[%6.2f - %6.2f]  %s\n", s.t0, s.t1, s.text.toRawUTF8());

    std::printf ("\n%d segments\n", (int) segments.size());

    return segments.empty() ? 1 : 0;
}
