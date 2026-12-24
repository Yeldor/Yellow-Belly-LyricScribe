#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_basics/juce_audio_basics.h>

#include "TranscriptionEngine.h"

#include <atomic>
#include <deque>
#include <vector>

/**
    LyricScribe - captures whatever passes through it, resamples to 16 kHz mono,
    and hands it to whisper.cpp on a worker thread. Audio is passed through
    untouched; the plugin is a listener, not a processor.
*/
class LyricScribeAudioProcessor final : public juce::AudioProcessor,
                                        private juce::Thread
{
public:
    LyricScribeAudioProcessor();
    ~LyricScribeAudioProcessor() override;

    enum class Mode { capture = 0, live = 1 };

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override                          { return true; }

    const juce::String getName() const override              { return "LyricScribe"; }
    bool acceptsMidi() const override                        { return false; }
    bool producesMidi() const override                       { return false; }
    bool isMidiEffect() const override                       { return false; }
    double getTailLengthSeconds() const override             { return 0.0; }

    int getNumPrograms() override                            { return 1; }
    int getCurrentProgram() override                         { return 0; }
    void setCurrentProgram (int) override                    {}
    const juce::String getProgramName (int) override         { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    //==============================================================================
    // --- commands from the editor (all non-blocking; the worker does the work) ---
    void requestModelLoad (const juce::File& modelFile);
    void requestAudioFileLoad (const juce::File& audioFile);

    /** Extensions accepted by the file drop target. */
    static juce::String audioWildcard()  { return "*.wav;*.aiff;*.aif;*.flac;*.mp3;*.ogg;*.wma"; }
    static bool isSupportedAudioFile (const juce::File&);
    void setArmed (bool shouldBeArmed)          { armed.store (shouldBeArmed); }
    void requestTranscribe();
    void requestClear();
    void requestCancel()                        { cancelFlag.store (true); }

    // --- settings the editor owns ---
    TranscriptionEngine::Options options;
    std::atomic<int> mode { (int) Mode::capture };

    // --- state the editor polls ---
    bool  isArmed() const                       { return armed.load(); }
    bool  isBusy() const                        { return busy.load(); }
    bool  isModelLoaded() const                 { return modelLoaded.load(); }
    int   getProgressPercent() const            { return progressPercent.load(); }
    double getCapturedSeconds() const           { return capturedSamples.load() / (double) TranscriptionEngine::sampleRate; }
    float getInputLevel() const                 { return inputLevel.load(); }
    int   getTranscriptVersion() const          { return transcriptVersion.load(); }
    juce::String getStatus() const;
    juce::File getModelFile() const;
    std::vector<TranscriptSegment> getTranscript() const;

    /** Replaces the transcript (the editor lets you fix whisper's mistakes). */
    void setTranscriptText (const juce::String& plainText);

    static constexpr double maxCaptureSeconds = 900.0;   // 15 minutes

private:
    // Commands run in the order they were REQUESTED. They used to be independent
    // flags checked in a fixed order, which meant a clear requested before a load
    // was applied after it and wiped the fresh transcript.
    enum class Command { loadModel, loadAudio, clear, transcribe };

    struct QueuedCommand
    {
        Command    type;
        juce::File file;
    };

    /** Queues a command. `supersedes` drops any pending load/transcribe work and
        aborts whatever is running - a new drop should win immediately. */
    void pushCommand (Command type, const juce::File& file = {}, bool supersedes = false);
    bool popCommand (QueuedCommand& out);

    void run() override;                                   // worker thread
    void drainFifo();
    void loadAudioFileOnWorker (const juce::File&);
    void clearCapture();
    void doTranscribe (int fromSample, int numSamples, bool isChunk);
    void setStatus (const juce::String&);

    //==============================================================================
    TranscriptionEngine engine;

    // audio thread -> worker thread
    juce::AbstractFifo      fifo { 1 };
    juce::AudioBuffer<float> fifoBuffer;
    std::atomic<double>     hostSampleRate { 44100.0 };
    std::atomic<float>      inputLevel { 0.0f };
    std::atomic<bool>       overflowed { false };

    // worker-thread-only state
    juce::LagrangeInterpolator resampler;
    std::vector<float>      captured;          // 16 kHz mono, whole capture
    std::vector<float>      pullScratch, resampleScratch;
    double                  workerRate = 0.0;
    int                     liveCursor = 0;

    // flags
    std::atomic<bool> armed { false }, busy { false }, modelLoaded { false };
    std::atomic<bool> cancelFlag { false };
    std::atomic<int>  capturedSamples { 0 }, progressPercent { 0 }, transcriptVersion { 0 };

    // guarded shared state
    mutable juce::CriticalSection stateLock;
    juce::String status { "Load a model to begin." };
    juce::File   currentModel;
    std::deque<QueuedCommand> commands;
    std::vector<TranscriptSegment> transcript;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (LyricScribeAudioProcessor)
};
