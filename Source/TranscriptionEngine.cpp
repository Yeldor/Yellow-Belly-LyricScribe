#include "TranscriptionEngine.h"

#include <whisper.h>
#include <ggml-backend.h>

#ifndef LS_VULKAN
 #define LS_VULKAN 0
#endif

#if LS_VULKAN && JUCE_WINDOWS
 #include <windows.h>
 #include <cstdlib>
#endif

#include <algorithm>
#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>

namespace
{
    struct CallbackBridge
    {
        std::function<void (int)> onProgress;
        std::function<bool()>     shouldAbort;
    };

    // Set once a graphics card has failed: later loads go straight to the processor.
    std::atomic<bool> gpuFailed { false };

    /*  ggml hands out a graphics card as soon as it starts preparing it, without a lock.
        A song with two copies of the plugin loads both at once, so the second one could
        use a card that was only half ready, and that took the DAW down. One at a time. */
    std::timed_mutex loading;

    /*  vulkan-1.dll comes with the graphics driver, so a computer without one may not
        have it. It is delay-loaded, which lets the plugin start anyway, but a call into
        a missing DLL would take the DAW down. So check first, and tell ggml to leave
        Vulkan alone if it isn't usable. This has to happen before ggml is first asked
        for its devices, because it looks for them only once. */
    void prepareGraphics()
    {
       #if LS_VULKAN && JUCE_WINDOWS
        static std::once_flag once;

        std::call_once (once, []
        {
            const auto vulkan = ::LoadLibraryExW (L"vulkan-1.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);

            // Vulkan 1.0 drivers (before 2018) lack this function, and ggml calls it unchecked.
            if (vulkan == nullptr || ::GetProcAddress (vulkan, "vkEnumerateInstanceVersion") == nullptr)
                ::_putenv_s ("GGML_DISABLE_VULKAN", "1");
        });
       #endif
    }
}

TranscriptionEngine::~TranscriptionEngine()
{
    unload();
}

TranscriptionEngine::Gpu TranscriptionEngine::findGpu()
{
    prepareGraphics();

    Gpu best;
    bool bestIsCard = false;
    size_t bestMemory = 0;
    int index = 0;      // whisper counts the graphics devices only

    for (size_t i = 0; i < ggml_backend_dev_count(); ++i)
    {
        auto* dev = ggml_backend_dev_get (i);
        const auto type = ggml_backend_dev_type (dev);

        if (type != GGML_BACKEND_DEVICE_TYPE_GPU && type != GGML_BACKEND_DEVICE_TYPE_IGPU)
            continue;

        // A graphics card beats graphics built into the processor, then more memory wins.
        const bool isCard = type == GGML_BACKEND_DEVICE_TYPE_GPU;
        size_t unused = 0, memory = 0;
        ggml_backend_dev_memory (dev, &unused, &memory);

        if (best.index < 0 || (isCard && ! bestIsCard) || (isCard == bestIsCard && memory > bestMemory))
        {
            const auto* name = ggml_backend_dev_description (dev);
            best = { index, juce::String::fromUTF8 (name != nullptr ? name : ggml_backend_dev_name (dev)) };
            bestIsCard = isCard;
            bestMemory = memory;
        }

        ++index;
    }

    return best;
}

bool TranscriptionEngine::load (const juce::File& modelFile, juce::String& errorOut,
                                std::function<bool()> shouldAbort)
{
    unload();

    if (! modelFile.existsAsFile())
    {
        errorOut = "Model file not found: " + modelFile.getFullPathName();
        return false;
    }

   #if JUCE_INTEL
    // The Intel code is compiled for AVX2, and running it without would take the DAW down.
    if (! juce::SystemStats::hasAVX2())
    {
        errorOut = "This processor is too old: transcribing needs AVX2 (most from 2014 on).";
       #if JUCE_MAC
        errorOut << " On an Apple silicon Mac, open your DAW without Rosetta.";
       #endif
        return false;
    }
   #endif

    std::unique_lock turn (loading, std::defer_lock);

    while (! turn.try_lock_for (std::chrono::milliseconds (50)))
    {
        if (shouldAbort != nullptr && shouldAbort())
        {
            errorOut = "Cancelled.";
            return false;
        }
    }

    if (! gpuFailed.load())
    {
        try
        {
            if (const auto gpu = findGpu(); gpu.index >= 0 && open (modelFile, gpu.index))
            {
                gpuName = gpu.name;
                return true;
            }
        }
        catch (...)     // the driver gave up, or the card has too little memory
        {
            ctx = nullptr;
        }
    }

    // No usable graphics card, so use the processor. That is slower, and the status line says so.
    if (open (modelFile, -1))
    {
        gpuName = "CPU";
        return true;
    }

    errorOut = "whisper.cpp could not load " + modelFile.getFileName()
             + " - is it a ggml .bin model?";
    return false;
}

bool TranscriptionEngine::open (const juce::File& modelFile, int gpuIndex)
{
    prepareGraphics();

    auto cparams = whisper_context_default_params();
    cparams.use_gpu    = gpuIndex >= 0;
    cparams.gpu_device = juce::jmax (0, gpuIndex);

    ctx = whisper_init_from_file_with_params (modelFile.getFullPathName().toRawUTF8(), cparams);
    usingGpu = ctx != nullptr && gpuIndex >= 0;

    if (ctx != nullptr)
        loadedModel = modelFile;

    return ctx != nullptr;
}

void TranscriptionEngine::unload()
{
    if (ctx != nullptr)
    {
        whisper_free (ctx);
        ctx = nullptr;
    }

    loadedModel = juce::File();
    gpuName = {};
    usingGpu = false;
}

bool TranscriptionEngine::run (const float* pcm16k,
                               int numSamples,
                               const Options& opts,
                               std::function<void (int)> onProgress,
                               std::function<bool()> shouldAbort,
                               std::vector<TranscriptSegment>& out,
                               juce::String& errorOut)
{
    out.clear();

    if (ctx == nullptr)
    {
        errorOut = "No model loaded.";
        return false;
    }

    // whisper needs at least a second of audio to say anything useful
    if (pcm16k == nullptr || numSamples < sampleRate)
    {
        errorOut = "Not enough audio captured (need at least 1 second).";
        return false;
    }

    auto params = whisper_full_default_params (WHISPER_SAMPLING_GREEDY);

    languageHolder = opts.language.isEmpty() ? std::string ("auto")
                                             : opts.language.toStdString();
    promptHolder   = opts.initialPrompt.trim().toStdString();

    params.language        = languageHolder.c_str();
    params.detect_language = false;
    params.translate       = opts.translateToEnglish;
    params.no_context      = opts.resetContext;
    params.single_segment  = false;
    params.no_timestamps   = false;

    params.print_realtime   = false;
    params.print_progress   = false;
    params.print_timestamps = false;
    params.print_special    = false;

    // Sung vocals sit closer to the "no speech" side of the classifier than
    // spoken word does, so this threshold is exposed in the UI.
    params.no_speech_thold = juce::jlimit (0.05f, 0.95f, opts.speechThreshold);

    if (! promptHolder.empty())
        params.initial_prompt = promptHolder.c_str();

    const int hw = (int) std::thread::hardware_concurrency();
    params.n_threads = opts.threads > 0 ? opts.threads
                                        : juce::jlimit (1, 8, hw > 0 ? hw / 2 : 4);

    CallbackBridge bridge { std::move (onProgress), std::move (shouldAbort) };

    params.progress_callback_user_data = &bridge;
    params.progress_callback = [] (whisper_context*, whisper_state*, int progress, void* user)
    {
        if (auto* b = static_cast<CallbackBridge*> (user))
            if (b->onProgress)
                b->onProgress (progress);
    };

    params.abort_callback_user_data = &bridge;
    params.abort_callback = [] (void* user) -> bool
    {
        if (auto* b = static_cast<CallbackBridge*> (user))
            if (b->shouldAbort)
                return b->shouldAbort();

        return false;
    };

    bool threw = false;

    const auto transcribe = [&]
    {
        try
        {
            return whisper_full (ctx, params, pcm16k, numSamples) == 0;
        }
        catch (...)     // Vulkan reports a card that was unplugged or reset this way
        {
            threw = true;
            return false;
        }
    };

    bool ok = transcribe();

    if (! ok && usingGpu && ! (bridge.shouldAbort && bridge.shouldAbort()))
    {
        // The graphics card failed, not the user: do the job on the processor instead.
        gpuFailed.store (true);
        const auto model = loadedModel;

        if (threw)
            ctx = nullptr;      // freeing it would ask the failed driver again, and that can end the DAW
        else
            whisper_free (ctx);

        if (open (model, -1))
        {
            gpuName = "CPU";
            ok = transcribe();
        }
        else
        {
            unload();
            errorOut = "The graphics card stopped working. Load the model again to use the processor.";
            return false;
        }
    }

    if (! ok)
    {
        errorOut = "Transcription failed or was cancelled.";
        return false;
    }

    const int n = whisper_full_n_segments (ctx);

    for (int i = 0; i < n; ++i)
    {
        juce::String text = juce::String::fromUTF8 (whisper_full_get_segment_text (ctx, i)).trim();

        if (text.isEmpty())
            continue;

        // whisper reports timestamps in centiseconds
        out.push_back ({ (double) whisper_full_get_segment_t0 (ctx, i) / 100.0,
                         (double) whisper_full_get_segment_t1 (ctx, i) / 100.0,
                         text });
    }

    return true;
}
