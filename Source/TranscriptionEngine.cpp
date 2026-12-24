#include "TranscriptionEngine.h"

#include <whisper.h>
#include <ggml-backend.h>

#ifndef LS_REQUIRE_CUDA
 #define LS_REQUIRE_CUDA 0
#endif

// The GPU is used by the CUDA build, and by the Mac build on Apple silicon.
#if LS_REQUIRE_CUDA || (JUCE_MAC && JUCE_ARM)
 #define LS_USE_GPU 1
#else
 #define LS_USE_GPU 0
#endif

#if LS_REQUIRE_CUDA && JUCE_WINDOWS
 #include <windows.h>
 #ifndef LS_CUBLAS_DLL
  #define LS_CUBLAS_DLL "cublas64_13.dll"
 #endif
#endif

#include <algorithm>
#include <thread>

namespace
{
    struct CallbackBridge
    {
        std::function<void (int)> onProgress;
        std::function<bool()>     shouldAbort;
    };
}

TranscriptionEngine::~TranscriptionEngine()
{
    unload();
}

bool TranscriptionEngine::ensureComputeRuntime (juce::String& errorOut)
{
#if LS_REQUIRE_CUDA && JUCE_WINDOWS
    const juce::String dllName { LS_CUBLAS_DLL };

    // Already resolved, or findable on the search path?
    if (::GetModuleHandleA (dllName.toRawUTF8()) != nullptr
        || ::LoadLibraryA (dllName.toRawUTF8()) != nullptr)
        return true;

    // Not on PATH. This is the common case when the host process was started
    // BEFORE the CUDA Toolkit was installed, so it never inherited the updated
    // PATH. Look for the toolkit directly and load by full path -
    // LOAD_WITH_ALTERED_SEARCH_PATH also lets cuBLAS find cublasLt beside it.
    juce::Array<juce::File> searchDirs;

    if (auto cudaPath = juce::SystemStats::getEnvironmentVariable ("CUDA_PATH", {});
        cudaPath.isNotEmpty())
    {
        const juce::File root (cudaPath);
        searchDirs.add (root.getChildFile ("bin").getChildFile ("x64"));   // CUDA 13+
        searchDirs.add (root.getChildFile ("bin"));                        // CUDA 12 and older
    }

    const juce::File toolkits ("C:\Program Files\NVIDIA GPU Computing Toolkit\CUDA");

    if (toolkits.isDirectory())
    {
        auto versions = toolkits.findChildFiles (juce::File::findDirectories, false, "v*");
        std::sort (versions.begin(), versions.end(),
                   [] (const juce::File& a, const juce::File& b)
                   { return a.getFileName().compareNatural (b.getFileName()) > 0; });

        for (const auto& v : versions)
        {
            searchDirs.add (v.getChildFile ("bin").getChildFile ("x64"));
            searchDirs.add (v.getChildFile ("bin"));
        }
    }

    for (const auto& dir : searchDirs)
    {
        const auto candidate = dir.getChildFile (dllName);

        if (! candidate.existsAsFile())
            continue;

        if (::LoadLibraryExW (candidate.getFullPathName().toWideCharPointer(),
                              nullptr, LOAD_WITH_ALTERED_SEARCH_PATH) != nullptr)
            return true;
    }

    errorOut = dllName + " not found - this is the GPU build and it needs the "
               "NVIDIA CUDA Toolkit. Install it, then RESTART your DAW (a host "
               "started before the install will not see it). Or use the CPU "
               "build of LyricScribe, which has no such requirement.";
    return false;
#else
    juce::ignoreUnused (errorOut);
    return true;
#endif
}

juce::String TranscriptionEngine::findGpuDevice()
{
    if (auto* dev = ggml_backend_dev_by_type (GGML_BACKEND_DEVICE_TYPE_GPU))
    {
        if (const auto* desc = ggml_backend_dev_description (dev))
            return juce::String::fromUTF8 (desc);

        if (const auto* name = ggml_backend_dev_name (dev))
            return juce::String::fromUTF8 (name);

        return "CUDA device";
    }

    return {};
}

bool TranscriptionEngine::load (const juce::File& modelFile, juce::String& errorOut)
{
    unload();

    if (! modelFile.existsAsFile())
    {
        errorOut = "Model file not found: " + modelFile.getFullPathName();
        return false;
    }

    // Resolve the compute runtime before anything touches it. On a CUDA build
    // cuBLAS is delay-loaded, so we get to report or recover instead of the
    // plugin silently failing to load at all.
    if (! ensureComputeRuntime (errorOut))
        return false;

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

   #if LS_USE_GPU
    gpuName = findGpuDevice();
   #endif

#if LS_REQUIRE_CUDA
    // GPU build: whisper would fall back to the CPU backend and run ~20x slower
    // without telling anyone, so refuse instead.
    if (gpuName.isEmpty())
    {
        errorOut = "No CUDA device found. This is the GPU build of LyricScribe - "
                   "check that an NVIDIA GPU and current drivers are present, or "
                   "use the CPU build.";
        return false;
    }
#else
    if (gpuName.isEmpty())
        gpuName = "CPU";
#endif

    auto cparams = whisper_context_default_params();
    cparams.use_gpu = (LS_USE_GPU != 0);

    ctx = whisper_init_from_file_with_params (modelFile.getFullPathName().toRawUTF8(), cparams);

    if (ctx == nullptr)
    {
        errorOut = "whisper.cpp could not load " + modelFile.getFileName()
                 + " - is it a ggml .bin model?";
        gpuName = {};
        return false;
    }

    loadedModel = modelFile;
    return true;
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

    if (whisper_full (ctx, params, pcm16k, numSamples) != 0)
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
