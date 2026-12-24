/*
    Offline harness for the transcription path.

    Reads a WAV, pushes it through the *same* chunked downmix + LagrangeInterpolator
    resample that PluginProcessor::drainFifo uses, then runs TranscriptionEngine.
    This exercises the ratio maths and the whisper parameters without needing a DAW.

        TranscribeFile <model.bin> <audio.wav> [language]
*/

#include <juce_audio_formats/juce_audio_formats.h>

#include "TranscriptionEngine.h"

#include <cmath>
#include <cstdio>
#include <vector>

namespace
{
    // Mirrors the audio-thread + worker split: small blocks in, 16 kHz mono out.
    std::vector<float> resampleLikeThePlugin (const juce::AudioBuffer<float>& source,
                                              double sourceRate,
                                              int blockSize)
    {
        juce::LagrangeInterpolator resampler;
        resampler.reset();

        const double ratio = sourceRate / (double) TranscriptionEngine::sampleRate;
        const int numChannels = source.getNumChannels();

        std::vector<float> out, mono, scratch;
        int position = 0;
        int carried = 0;

        while (position < source.getNumSamples())
        {
            const int thisBlock = juce::jmin (blockSize, source.getNumSamples() - position);

            // downmix, exactly as processBlock does
            mono.resize ((size_t) (carried + thisBlock));

            for (int i = 0; i < thisBlock; ++i)
            {
                float sum = 0.0f;

                for (int ch = 0; ch < numChannels; ++ch)
                    sum += source.getSample (ch, position + i);

                mono[(size_t) (carried + i)] = sum / (float) numChannels;
            }

            const int available = carried + thisBlock;
            const int numOut = (int) std::floor ((double) available / ratio);

            if (numOut > 0)
            {
                scratch.resize ((size_t) numOut);
                const int used = juce::jlimit (0, available,
                                               resampler.process (ratio, mono.data(), scratch.data(), numOut));

                out.insert (out.end(), scratch.begin(), scratch.end());

                // keep the unconsumed tail, like leaving it in the FIFO
                carried = available - used;
                std::copy (mono.begin() + used, mono.begin() + available, mono.begin());
            }
            else
            {
                carried = available;
            }

            position += thisBlock;
        }

        return out;
    }
}

int main (int argc, char* argv[])
{
    if (argc < 3)
    {
        std::printf ("usage: TranscribeFile <model.bin> <audio.wav> [language]\n");
        return 1;
    }

    const juce::File modelFile { juce::String (argv[1]) };
    const juce::File audioFile { juce::String (argv[2]) };

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();

    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (audioFile));

    if (reader == nullptr)
    {
        std::printf ("ERROR: could not read %s\n", audioFile.getFullPathName().toRawUTF8());
        return 1;
    }

    juce::AudioBuffer<float> buffer ((int) reader->numChannels, (int) reader->lengthInSamples);
    reader->read (&buffer, 0, (int) reader->lengthInSamples, 0, true, true);

    const double sourceRate = reader->sampleRate;
    const double sourceSecs = reader->lengthInSamples / sourceRate;

    std::printf ("source : %s\n", audioFile.getFileName().toRawUTF8());
    std::printf ("format : %.0f Hz, %d ch, %.2f s\n", sourceRate, (int) reader->numChannels, sourceSecs);

    const auto pcm = resampleLikeThePlugin (buffer, sourceRate, 512);
    const double resampledSecs = pcm.size() / (double) TranscriptionEngine::sampleRate;

    std::printf ("resamp : %d samples @ 16000 Hz = %.3f s (drift %+.1f ms)\n",
                 (int) pcm.size(), resampledSecs, (resampledSecs - sourceSecs) * 1000.0);

    TranscriptionEngine engine;
    juce::String error;

    if (! engine.load (modelFile, error))
    {
        std::printf ("ERROR: %s\n", error.toRawUTF8());
        return 1;
    }

    std::printf ("model  : loaded %s\n\n", modelFile.getFileName().toRawUTF8());

    TranscriptionEngine::Options opts;
    opts.language = argc > 3 ? juce::String (argv[3]) : juce::String ("en");
    opts.speechThreshold = 0.35f;

    std::vector<TranscriptSegment> segments;
    const auto start = juce::Time::getMillisecondCounterHiRes();

    if (! engine.run (pcm.data(), (int) pcm.size(), opts, nullptr, nullptr, segments, error))
    {
        std::printf ("ERROR: %s\n", error.toRawUTF8());
        return 1;
    }

    const auto elapsed = (juce::Time::getMillisecondCounterHiRes() - start) / 1000.0;

    for (const auto& s : segments)
        std::printf ("[%6.2f - %6.2f]  %s\n", s.t0, s.t1, s.text.toRawUTF8());

    std::printf ("\n%d segments in %.2f s (%.1fx realtime)\n",
                 (int) segments.size(), elapsed, sourceSecs / juce::jmax (0.001, elapsed));

    return 0;
}
