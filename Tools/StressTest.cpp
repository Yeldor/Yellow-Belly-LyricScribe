/*
    Reproduces the "drop a second file and it spazzes out" report.

    Drives the real LyricScribeAudioProcessor while a fake audio thread calls
    processBlock at roughly realtime, then drops file A followed by file B at a
    range of delays - including mid-decode and mid-transcription. After each
    trial the transcript must describe B and only B.

        StressTest <model.bin> <alpha.wav> <bravo.wav>
*/

#include "PluginProcessor.h"

#include <atomic>
#include <cstdio>
#include <thread>

namespace
{
    bool waitUntil (std::function<bool()> condition, int timeoutMs)
    {
        const auto deadline = juce::Time::getMillisecondCounter() + (juce::uint32) timeoutMs;

        while (juce::Time::getMillisecondCounter() < deadline)
        {
            if (condition())
                return true;

            juce::Thread::sleep (25);
        }

        return false;
    }

    juce::String transcriptText (const LyricScribeAudioProcessor& p)
    {
        juce::StringArray lines;

        for (const auto& s : p.getTranscript())
            lines.add (s.text);

        return lines.joinIntoString (" ").toLowerCase();
    }
}

int main (int argc, char* argv[])
{
    if (argc < 4)
    {
        std::printf ("usage: StressTest <model.bin> <alpha.wav> <bravo.wav>\n");
        return 1;
    }

    const juce::ScopedJuceInitialiser_GUI juceInit;

    const juce::File modelFile { juce::String (argv[1]) };
    const juce::File fileA     { juce::String (argv[2]) };
    const juce::File fileB     { juce::String (argv[3]) };

    LyricScribeAudioProcessor processor;
    processor.prepareToPlay (44100.0, 512);
    processor.requestModelLoad (modelFile);

    if (! waitUntil ([&] { return processor.isModelLoaded(); }, 120000))
    {
        std::printf ("ERROR: %s\n", processor.getStatus().toRawUTF8());
        return 1;
    }

    // Fake audio thread: keeps processBlock running so the FIFO is live while
    // the worker clears and resets it underneath.
    std::atomic<bool> audioRunning { true };
    std::atomic<int>  blocksProcessed { 0 };
    juce::uint32 noise = 22222;

    std::thread audioThread ([&]
    {
        juce::AudioBuffer<float> buffer (2, 512);
        juce::MidiBuffer midi;

        while (audioRunning.load())
        {
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < 512; ++i)
                {
                    noise = noise * 1664525u + 1013904223u;
                    buffer.setSample (ch, i, ((float) (noise >> 16 & 0xffff) / 32768.0f - 1.0f) * 0.05f);
                }

            processor.processBlock (buffer, midi);
            blocksProcessed.fetch_add (1);
            juce::Thread::sleep (11);   // ~512 frames at 44.1 kHz
        }
    });

    const int delays[] = { 0, 40, 150, 400, 900, 1800 };
    int failures = 0, trial = 0;

    for (const int delayMs : delays)
    {
        for (int armed = 0; armed < 2; ++armed)
        {
            ++trial;

            // Wait for the clear to actually be applied, not merely queued.
            const int versionBeforeClear = processor.getTranscriptVersion();
            processor.requestClear();
            waitUntil ([&]
            {
                return ! processor.isBusy()
                    && processor.getTranscriptVersion() != versionBeforeClear;
            }, 30000);

            // armed==1 exercises the audio thread writing into the FIFO while
            // the worker resets it during a file load.
            processor.setArmed (armed == 1);

            processor.requestAudioFileLoad (fileA);
            juce::Thread::sleep (delayMs);

            // Snapshot the transcript version BEFORE asking for B. Waiting on
            // "not busy and status says Done" is not enough - that can already be
            // true from A, and the test would read A's result as if it were B's.
            const int versionBeforeB = processor.getTranscriptVersion();

            processor.requestAudioFileLoad (fileB);

            const bool settled = waitUntil ([&]
            {
                return ! processor.isBusy()
                    && processor.getTranscriptVersion() != versionBeforeB
                    && processor.getStatus().contains ("Done");
            }, 90000);

            juce::Thread::sleep (400);   // catch any late second pass

            const auto text = transcriptText (processor);
            const bool hasB = text.contains ("bravo");
            const bool hasA = text.contains ("alpha");
            const bool ok   = settled && hasB && ! hasA;

            if (! ok)
                ++failures;

            std::printf ("trial %2d  delay %4d ms  armed=%d  %s  (alpha=%d bravo=%d settled=%d)\n",
                         trial, delayMs, armed, ok ? "ok  " : "FAIL",
                         (int) hasA, (int) hasB, (int) settled);

            if (! ok)
                std::printf ("            status : %s\n            text   : %s\n",
                             processor.getStatus().toRawUTF8(),
                             text.substring (0, 160).toRawUTF8());
        }
    }

    audioRunning.store (false);
    audioThread.join();

    std::printf ("\n%d/%d trials failed  (%d audio blocks processed)\n",
                 failures, trial, blocksProcessed.load());

    return failures == 0 ? 0 : 1;
}
