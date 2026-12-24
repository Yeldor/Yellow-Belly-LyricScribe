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

    /** Loads a ggml model (blocking). Returns false and fills errorOut on failure. */
    bool load (const juce::File& modelFile, juce::String& errorOut);
    void unload();

    bool isLoaded() const noexcept        { return ctx != nullptr; }
    juce::File getModelFile() const       { return loadedModel; }
    juce::String getGpuName() const       { return gpuName; }

    /** Name of the GPU device ggml registered, or empty if there is none. */
    static juce::String findGpuDevice();

    /** CUDA builds import cuBLAS dynamically and delay-load it, so the plugin
        starts even when the DLL is missing. This resolves it - searching PATH,
        then CUDA_PATH, then the installed toolkits - and explains the failure
        if it cannot. Returns true (and does nothing) on CPU builds. */
    static bool ensureComputeRuntime (juce::String& errorOut);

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
    whisper_context* ctx = nullptr;
    juce::File       loadedModel;
    juce::String     gpuName;

    // whisper keeps the raw pointers, so these have to outlive the call
    std::string languageHolder, promptHolder;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TranscriptionEngine)
};
