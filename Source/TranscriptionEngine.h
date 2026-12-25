#pragma once

#include <juce_core/juce_core.h>
#include <functional>
#include <string>
#include <vector>

/** One line of transcript with its position in the captured audio. */
struct TranscriptSegment
{
    double      t0 = 0.0;   // seconds from start of capture
    double      t1 = 0.0;
    juce::String text;
};

struct whisper_context;

/**
    Thin RAII wrapper around whisper.cpp.

    Everything here is blocking and must be called from the worker thread -
    loading a model takes seconds and transcribing takes a lot longer.
*/
class TranscriptionEngine
{
public:
    TranscriptionEngine() = default;
    ~TranscriptionEngine();

    struct Options
    {
        juce::String language     { "auto" };  // "auto", "en", "es", ...
        juce::String initialPrompt;            // vocabulary hint - artist, chorus, proper nouns
        bool   translateToEnglish = false;
        float  speechThreshold    = 0.35f;     // lower = keeps more sung/quiet material
        bool   resetContext       = false;     // true when transcribing an isolated chunk
        int    threads            = 0;         // 0 = pick automatically
    };

    /** Loads a ggml model (blocking). Returns false and fills errorOut on failure.
        Copies of the plugin take turns; shouldAbort is polled while waiting for one. */
    bool load (const juce::File& modelFile, juce::String& errorOut,
               std::function<bool()> shouldAbort = {});
    void unload();

    bool isLoaded() const noexcept        { return ctx != nullptr; }
    juce::File getModelFile() const       { return loadedModel; }

    /** What the model runs on: the graphics card's name, or "CPU". */
    juce::String getGpuName() const       { return gpuName; }

    /** Transcribes 16 kHz mono float PCM. onProgress gets 0-100, shouldAbort is
        polled by whisper and stops the run when it returns true. */
    bool run (const float* pcm16k,
              int numSamples,
              const Options& opts,
              std::function<void (int)> onProgress,
              std::function<bool()> shouldAbort,
              std::vector<TranscriptSegment>& out,
              juce::String& errorOut);

    static constexpr int sampleRate = 16000;

private:
    struct Gpu { int index = -1; juce::String name; };

    static Gpu findGpu();                                   // the fastest one, or index -1
    bool open (const juce::File& modelFile, int gpuIndex);  // -1 = processor

    whisper_context* ctx = nullptr;
    juce::File       loadedModel;
    juce::String     gpuName;
    bool             usingGpu = false;

    // whisper keeps the raw pointers, so these have to outlive the call
    std::string languageHolder, promptHolder;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TranscriptionEngine)
};
