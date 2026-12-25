/*
    Reproduces the crash when a song with two copies of the plugin is opened.

    Every copy loads the model at the same moment, as a DAW makes them do, and then
    they all transcribe at the same moment. Each one has to hear its own file.
    The graphics card is only set up once per run, so run this several times.

        TwoCopiesTest <model.bin> <alpha.wav> <bravo.wav> [copies]
*/

#include "PluginProcessor.h"

#include <cstdio>
#include <memory>
#include <vector>

namespace
{
    bool waitUntil (std::function<bool()> condition, int timeoutMs)
    {
        const auto start = juce::Time::getMillisecondCounter();

        while (juce::Time::getMillisecondCounter() - start < (juce::uint32) timeoutMs)
        {
            if (condition())
                return true;

            juce::Thread::sleep (10);
        }

        return false;
    }
}

int main (int argc, char* argv[])
{
    if (argc < 4)
    {
        std::printf ("usage: TwoCopiesTest <model.bin> <alpha.wav> <bravo.wav> [copies]\n");
        return 2;
    }

    juce::ScopedJuceInitialiser_GUI juce;
    const auto file = [&] (int i) { return juce::File::getCurrentWorkingDirectory().getChildFile (juce::String (argv[i])); };
    const int copies = argc > 4 ? juce::String (argv[4]).getIntValue() : 2;
    int failures = 0;

    std::vector<std::unique_ptr<LyricScribeAudioProcessor>> plugins;

    for (int i = 0; i < copies; ++i)
        plugins.push_back (std::make_unique<LyricScribeAudioProcessor>());

    for (auto& p : plugins) p->prepareToPlay (44100.0, 512);
    for (auto& p : plugins) p->requestModelLoad (file (1));

    for (auto& p : plugins)
        if (! waitUntil ([&] { return p->isModelLoaded(); }, 60000))
        {
            std::printf ("FAIL load: %s\n", p->getStatus().toRawUTF8());
            return 1;
        }

    std::printf ("%d copies: %s\n", copies, plugins.front()->getStatus().toRawUTF8());

    for (int round = 0; round < 3; ++round)
    {
        std::vector<int> before;

        for (auto& p : plugins) before.push_back (p->getTranscriptVersion());
        for (int i = 0; i < copies; ++i) plugins[(size_t) i]->requestAudioFileLoad (file (2 + (i + round) % 2));

        for (int i = 0; i < copies; ++i)
        {
            auto& p = *plugins[(size_t) i];
            const bool done = waitUntil ([&] { return ! p.isBusy() && p.getTranscriptVersion() != before[(size_t) i]; }, 60000);
            juce::String text;

            for (const auto& line : p.getTranscript())
                text << line.text;

            const bool wantsAlpha = (i + round) % 2 == 0;
            const bool ok = done && text.containsIgnoreCase ("alpha") == wantsAlpha && text.containsIgnoreCase ("bravo") == ! wantsAlpha;
            failures += ok ? 0 : 1;

            if (! ok)
                std::printf ("FAIL round %d copy %d: %s | %s\n", round, i, p.getStatus().toRawUTF8(), text.toRawUTF8());
        }
    }

    plugins.clear();
    std::printf (failures == 0 ? "PASS\n" : "%d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
