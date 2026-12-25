#include "PluginProcessor.h"
#include "PluginEditor.h"

#include <juce_audio_formats/juce_audio_formats.h>

#include <algorithm>
#include <cmath>

namespace
{
    constexpr int fifoSeconds      = 30;    // headroom if the worker stalls
    constexpr int liveChunkSamples = 10 * TranscriptionEngine::sampleRate;
    constexpr int liveMaxSamples   = 30 * TranscriptionEngine::sampleRate;
}

//==============================================================================
LyricScribeAudioProcessor::LyricScribeAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      Thread ("LyricScribe Worker")
{
    captured.reserve ((size_t) (60.0 * TranscriptionEngine::sampleRate));
    startThread (Thread::Priority::low);
}

LyricScribeAudioProcessor::~LyricScribeAudioProcessor()
{
    cancelFlag.store (true);
    signalThreadShouldExit();
    notify();

    // A model that is still loading can't be interrupted, and from a slow disk it takes a while.
    // Killing the thread at that point would leave the graphics card locked for every other copy.
    stopThread (60000);
}

//==============================================================================
void LyricScribeAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    hostSampleRate.store (sampleRate);

    const int capacity = juce::jmax ((int) (sampleRate * fifoSeconds), samplesPerBlock * 8);
    fifoBuffer.setSize (1, capacity, false, true, true);
    fifo.setTotalSize (capacity);
    fifo.reset();
}

void LyricScribeAudioProcessor::releaseResources() {}

bool LyricScribeAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto& out = layouts.getMainOutputChannelSet();
    const auto& in  = layouts.getMainInputChannelSet();

    if (out != juce::AudioChannelSet::mono() && out != juce::AudioChannelSet::stereo())
        return false;

    return in == out;
}

void LyricScribeAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    const int numInputs  = getTotalNumInputChannels();

    for (int ch = numInputs; ch < getTotalNumOutputChannels(); ++ch)
        buffer.clear (ch, 0, numSamples);

    // metering, for the level bar in the UI
    float peak = 0.0f;

    for (int ch = 0; ch < numInputs; ++ch)
        peak = juce::jmax (peak, buffer.getMagnitude (ch, 0, numSamples));

    inputLevel.store (juce::jmax (peak, inputLevel.load() * 0.75f));

    // Audio passes through untouched either way - this plugin only listens.
    if (! armed.load() || numInputs <= 0 || fifoBuffer.getNumSamples() == 0)
        return;

    int start1, size1, start2, size2;
    fifo.prepareToWrite (numSamples, start1, size1, start2, size2);

    if (size1 + size2 < numSamples)
        overflowed.store (true);

    auto* dest = fifoBuffer.getWritePointer (0);

    auto writeMono = [&] (int destStart, int count, int srcOffset)
    {
        for (int i = 0; i < count; ++i)
        {
            float sum = 0.0f;

            for (int ch = 0; ch < numInputs; ++ch)
                sum += buffer.getSample (ch, srcOffset + i);

            dest[destStart + i] = sum / (float) numInputs;
        }
    };

    writeMono (start1, size1, 0);
    writeMono (start2, size2, size1);

    fifo.finishedWrite (size1 + size2);
}

//==============================================================================
void LyricScribeAudioProcessor::pushCommand (Command type, const juce::File& file, bool supersedes)
{
    {
        const juce::ScopedLock sl (stateLock);

        if (supersedes)
        {
            // A newer drop replaces any load/transcribe still waiting - queuing
            // them all would make the UI walk through stale results first.
            for (auto it = commands.begin(); it != commands.end();)
                it = (it->type == Command::loadAudio || it->type == Command::transcribe)
                         ? commands.erase (it) : it + 1;
        }

        commands.push_back ({ type, file });
    }

    if (supersedes)
        cancelFlag.store (true);   // abort whatever is running right now

    notify();
}

bool LyricScribeAudioProcessor::popCommand (QueuedCommand& out)
{
    const juce::ScopedLock sl (stateLock);

    if (commands.empty())
        return false;

    out = commands.front();
    commands.pop_front();
    return true;
}

void LyricScribeAudioProcessor::clearCapture()
{
    // Stop the audio thread writing before touching the FIFO: AbstractFifo is
    // single-producer/single-consumer and reset() is not safe against a
    // concurrent write.
    const bool wasArmed = armed.exchange (false);

    if (wasArmed)
        juce::Thread::sleep (20);   // let any in-flight processBlock finish

    captured.clear();
    capturedSamples.store (0);
    liveCursor = 0;
    resampler.reset();
    workerRate = 0.0;
    fifo.reset();
    overflowed.store (false);

    armed.store (wasArmed);
}

void LyricScribeAudioProcessor::run()
{
    while (! threadShouldExit())
    {
        QueuedCommand cmd;

        while (popCommand (cmd) && ! threadShouldExit())
        {
            switch (cmd.type)
            {
                case Command::loadModel:
                {
                    setStatus ("Loading " + cmd.file.getFileName() + "...");
                    modelLoaded.store (false);
                    busy.store (true);

                    juce::String error;

                    if (engine.load (cmd.file, error, [this] { return threadShouldExit(); }))
                    {
                        modelLoaded.store (true);
                        { const juce::ScopedLock sl (stateLock); currentModel = cmd.file; }
                        setStatus (cmd.file.getFileName() + " ready on " + engine.getGpuName());
                    }
                    else
                    {
                        setStatus (error);
                    }

                    busy.store (false);
                    break;
                }

                case Command::loadAudio:
                    loadAudioFileOnWorker (cmd.file);
                    break;

                case Command::clear:
                    clearCapture();
                    { const juce::ScopedLock sl (stateLock); transcript.clear(); }
                    transcriptVersion.fetch_add (1);
                    setStatus ("Cleared.");
                    break;

                case Command::transcribe:
                    doTranscribe (0, (int) captured.size(), false);
                    break;
            }
        }

        drainFifo();

        // ---- live mode: roll through the capture in chunks --------------------
        if (mode.load() == (int) Mode::live && modelLoaded.load() && ! busy.load())
        {
            const int available = (int) captured.size() - liveCursor;

            if (available >= liveChunkSamples)
                doTranscribe (liveCursor, juce::jmin (available, liveMaxSamples), true);
        }

        wait (60);
    }
}

void LyricScribeAudioProcessor::drainFifo()
{
    const int ready = fifo.getNumReady();

    if (ready <= 0)
        return;

    const double rate = hostSampleRate.load();

    if (rate <= 0.0)
        return;

    if (! juce::approximatelyEqual (rate, workerRate))
    {
        workerRate = rate;
        resampler.reset();
    }

    if (captured.size() >= (size_t) (maxCaptureSeconds * TranscriptionEngine::sampleRate))
    {
        fifo.finishedRead (ready);
        armed.store (false);
        setStatus ("Capture limit reached ("
                   + juce::String ((int) (maxCaptureSeconds / 60.0))
                   + " min). Transcribe or clear.");
        return;
    }

    pullScratch.resize ((size_t) ready);

    int start1, size1, start2, size2;
    fifo.prepareToRead (ready, start1, size1, start2, size2);

    const auto* src = fifoBuffer.getReadPointer (0);
    std::copy (src + start1, src + start1 + size1, pullScratch.begin());
    std::copy (src + start2, src + start2 + size2, pullScratch.begin() + size1);

    const double ratio  = workerRate / (double) TranscriptionEngine::sampleRate;
    const int    numOut = (int) std::floor ((double) ready / ratio);

    if (numOut <= 0)
        return;   // leave the samples queued until there are enough of them

    resampleScratch.resize ((size_t) numOut);

    const int used = resampler.process (ratio, pullScratch.data(), resampleScratch.data(), numOut);

    captured.insert (captured.end(), resampleScratch.begin(), resampleScratch.end());
    capturedSamples.store ((int) captured.size());

    // Only retire what the interpolator actually consumed - the remainder stays
    // queued, which keeps the timeline drift-free over long captures.
    fifo.finishedRead (juce::jlimit (0, ready, used));
}

void LyricScribeAudioProcessor::loadAudioFileOnWorker (const juce::File& file)
{
    busy.store (true);
    setStatus ("Reading " + file.getFileName() + "...");

    juce::AudioFormatManager formats;
    formats.registerBasicFormats();

    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));

    if (reader == nullptr)
    {
        setStatus ("Could not read " + file.getFileName() + " - unsupported format?");
        busy.store (false);
        return;
    }

    const double fileRate = reader->sampleRate;
    const auto   totalIn  = (juce::int64) reader->lengthInSamples;

    if (fileRate <= 0.0 || totalIn <= 0)
    {
        setStatus ("Empty or unreadable audio in " + file.getFileName());
        busy.store (false);
        return;
    }

    // Loading a file replaces whatever was captured, so stop listening first.
    clearCapture();
    armed.store (false);

    const double ratio = fileRate / (double) TranscriptionEngine::sampleRate;
    const auto maxIn = (juce::int64) (maxCaptureSeconds * fileRate);
    const auto toRead = juce::jmin (totalIn, maxIn);

    captured.reserve ((size_t) (toRead / ratio) + 64);

    juce::LagrangeInterpolator fileResampler;
    fileResampler.reset();

    constexpr int blockSize = 8192;
    juce::AudioBuffer<float> block ((int) reader->numChannels, blockSize);
    std::vector<float> mono, resampled;
    int carried = 0;

    for (juce::int64 pos = 0; pos < toRead;)
    {
        const int thisBlock = (int) juce::jmin ((juce::int64) blockSize, toRead - pos);

        reader->read (&block, 0, thisBlock, pos, true, true);

        mono.resize ((size_t) (carried + thisBlock));

        for (int i = 0; i < thisBlock; ++i)
        {
            float sum = 0.0f;

            for (int ch = 0; ch < (int) reader->numChannels; ++ch)
                sum += block.getSample (ch, i);

            mono[(size_t) (carried + i)] = sum / (float) reader->numChannels;
        }

        const int available = carried + thisBlock;
        const int numOut    = (int) std::floor ((double) available / ratio);

        if (numOut > 0)
        {
            resampled.resize ((size_t) numOut);

            const int used = juce::jlimit (0, available,
                                           fileResampler.process (ratio, mono.data(),
                                                                  resampled.data(), numOut));

            captured.insert (captured.end(), resampled.begin(), resampled.end());
            carried = available - used;
            std::copy (mono.begin() + used, mono.begin() + available, mono.begin());
        }
        else
        {
            carried = available;
        }

        pos += thisBlock;
        capturedSamples.store ((int) captured.size());
    }

    capturedSamples.store ((int) captured.size());
    busy.store (false);

    const bool truncated = toRead < totalIn;
    setStatus ("Loaded " + file.getFileName() + " ("
               + juce::String (getCapturedSeconds(), 1) + "s"
               + (truncated ? ", truncated" : "") + ") - transcribing...");

    // Park the live cursor at the end: the file is transcribed in one pass below,
    // and live mode must not then re-chunk the same audio on top of it.
    liveCursor = (int) captured.size();

    // The whole point of dropping a file in is to skip the realtime pass.
    doTranscribe (0, (int) captured.size(), false);
}

void LyricScribeAudioProcessor::doTranscribe (int fromSample, int numSamples, bool isChunk)
{
    if (! modelLoaded.load())
    {
        setStatus ("Load a whisper model first.");
        return;
    }

    if (numSamples < TranscriptionEngine::sampleRate)
    {
        if (! isChunk)
            setStatus ("Not enough audio - arm the plugin and play the vocal through it.");

        return;
    }

    busy.store (true);
    progressPercent.store (0);
    cancelFlag.store (false);   // this is new work; any earlier cancel is spent
    setStatus (isChunk ? "Transcribing (live)..." : "Transcribing...");

    auto opts = options;
    opts.resetContext = isChunk;

    std::vector<TranscriptSegment> result;
    juce::String error;

    const bool ok = engine.run (captured.data() + fromSample,
                                numSamples,
                                opts,
                                [this] (int p) { progressPercent.store (p); },
                                [this] { return cancelFlag.load() || threadShouldExit(); },
                                result,
                                error);

    if (ok)
    {
        const double offset = (double) fromSample / TranscriptionEngine::sampleRate;

        for (auto& seg : result)
        {
            seg.t0 += offset;
            seg.t1 += offset;
        }

        {
            const juce::ScopedLock sl (stateLock);

            if (isChunk)
                transcript.insert (transcript.end(), result.begin(), result.end());
            else
                transcript = result;
        }

        transcriptVersion.fetch_add (1);

        if (isChunk)
        {
            // Advance to the end of the last thing we actually heard, so a word
            // never gets sliced in half at a chunk boundary.
            const int consumed = result.empty()
                ? numSamples
                : juce::jlimit (TranscriptionEngine::sampleRate, numSamples,
                                (int) ((result.back().t1 - offset) * TranscriptionEngine::sampleRate));

            liveCursor = fromSample + consumed;
            setStatus ("Listening...");
        }
        else
        {
            setStatus (result.empty()
                           ? "No speech detected - try raising Sensitivity."
                           : "Done - " + juce::String ((int) result.size()) + " lines, on " + engine.getGpuName() + ".");
        }
    }
    else if (! cancelFlag.load())
    {
        setStatus (error);
    }
    // A cancelled run is normal - a newer drop superseded it, and that command
    // sets its own status next. Reporting it as a failure would just be noise.

    progressPercent.store (0);
    busy.store (false);
}

//==============================================================================
void LyricScribeAudioProcessor::requestModelLoad (const juce::File& modelFile)
{
    pushCommand (Command::loadModel, modelFile);
}

void LyricScribeAudioProcessor::requestTranscribe()
{
    pushCommand (Command::transcribe);
}

void LyricScribeAudioProcessor::requestClear()
{
    pushCommand (Command::clear, {}, true);
}

void LyricScribeAudioProcessor::requestAudioFileLoad (const juce::File& audioFile)
{
    // A second drop wins: cancel the running transcription and discard any
    // load still queued, so stale results never reach the screen.
    pushCommand (Command::loadAudio, audioFile, true);
}

bool LyricScribeAudioProcessor::isSupportedAudioFile (const juce::File& f)
{
    return f.existsAsFile()
        && f.hasFileExtension ("wav;aiff;aif;flac;mp3;ogg;wma");
}

void LyricScribeAudioProcessor::setStatus (const juce::String& s)
{
    const juce::ScopedLock sl (stateLock);
    status = s;
}

juce::String LyricScribeAudioProcessor::getStatus() const
{
    const juce::ScopedLock sl (stateLock);
    return status;
}

juce::File LyricScribeAudioProcessor::getModelFile() const
{
    const juce::ScopedLock sl (stateLock);
    return currentModel;
}

std::vector<TranscriptSegment> LyricScribeAudioProcessor::getTranscript() const
{
    const juce::ScopedLock sl (stateLock);
    return transcript;
}

void LyricScribeAudioProcessor::setTranscriptText (const juce::String& plainText)
{
    auto lines = juce::StringArray::fromLines (plainText);
    std::vector<TranscriptSegment> edited;

    {
        const juce::ScopedLock sl (stateLock);

        // Keep the original timings where the line count still lines up, so
        // hand-corrected text can still be exported as .lrc or .srt.
        for (int i = 0; i < lines.size(); ++i)
        {
            auto text = lines[i].trim();

            if (text.isEmpty())
                continue;

            TranscriptSegment seg;

            if (edited.size() < transcript.size())
            {
                seg.t0 = transcript[edited.size()].t0;
                seg.t1 = transcript[edited.size()].t1;
            }

            seg.text = text;
            edited.push_back (seg);
        }

        transcript = std::move (edited);
    }

    transcriptVersion.fetch_add (1);
}

//==============================================================================
void LyricScribeAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::ValueTree state ("LyricScribe");

    state.setProperty ("modelPath", getModelFile().getFullPathName(), nullptr);
    state.setProperty ("mode",      mode.load(), nullptr);
    state.setProperty ("language",  options.language, nullptr);
    state.setProperty ("prompt",    options.initialPrompt, nullptr);
    state.setProperty ("threshold", options.speechThreshold, nullptr);
    state.setProperty ("translate", options.translateToEnglish, nullptr);

    juce::ValueTree lines ("transcript");

    for (const auto& s : getTranscript())
    {
        juce::ValueTree line ("line");
        line.setProperty ("t0",   s.t0,   nullptr);
        line.setProperty ("t1",   s.t1,   nullptr);
        line.setProperty ("text", s.text, nullptr);
        lines.appendChild (line, nullptr);
    }

    state.appendChild (lines, nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void LyricScribeAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);

    if (xml == nullptr)
        return;

    auto state = juce::ValueTree::fromXml (*xml);

    if (! state.hasType ("LyricScribe"))
        return;

    mode.store ((int) state.getProperty ("mode", 0));
    options.language           = state.getProperty ("language", "auto").toString();
    options.initialPrompt      = state.getProperty ("prompt", "").toString();
    options.speechThreshold    = (float) state.getProperty ("threshold", 0.35);
    options.translateToEnglish = (bool)  state.getProperty ("translate", false);

    std::vector<TranscriptSegment> restored;

    if (auto lines = state.getChildWithName ("transcript"); lines.isValid())
    {
        for (int i = 0; i < lines.getNumChildren(); ++i)
        {
            auto line = lines.getChild (i);
            restored.push_back ({ (double) line.getProperty ("t0", 0.0),
                                  (double) line.getProperty ("t1", 0.0),
                                  line.getProperty ("text", "").toString() });
        }
    }

    {
        const juce::ScopedLock sl (stateLock);
        transcript = std::move (restored);
    }

    transcriptVersion.fetch_add (1);

    const juce::File model (state.getProperty ("modelPath", "").toString());

    if (model.existsAsFile())
        requestModelLoad (model);
}

//==============================================================================
juce::AudioProcessorEditor* LyricScribeAudioProcessor::createEditor()
{
    return new LyricScribeAudioProcessorEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new LyricScribeAudioProcessor();
}
