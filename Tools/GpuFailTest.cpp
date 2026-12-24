/*
    Makes the graphics card fail on purpose and checks that LyricScribe finishes the job
    on the processor, as it must when a card is unplugged or its driver restarts.

        GpuFailTest <model.bin> <audio file> <expected word> <load|small|submit|fence|none> [MB]

      load    the card has no memory left for the model
      small   the model fits, but not the working memory it needs (MB sets how much is left over)
      submit  the card disappears when it is given work
      fence   the card disappears while it is working
      none    nothing fails (to check the test itself)

    ggml calls Vulkan through a table of function pointers, so swapping a few of them is
    the same to it as a real failure. Vulkan backend only.
*/

#include "PluginProcessor.h"
#include <ggml-backend.h>

#define VULKAN_HPP_DISPATCH_LOADER_DYNAMIC 1
#include <vulkan/vulkan_core.h>
#if VK_HEADER_VERSION >= 301
namespace vk::detail { class DispatchLoaderDynamic; }
using vk::detail::DispatchLoaderDynamic;
#else
namespace vk { class DispatchLoaderDynamic; }
using vk::DispatchLoaderDynamic;
#endif
DispatchLoaderDynamic& ggml_vk_default_dispatcher();
#define VULKAN_HPP_DEFAULT_DISPATCHER ggml_vk_default_dispatcher()
#include <vulkan/vulkan.hpp>

#include <atomic>
#include <cstdio>
#include <limits>

namespace
{
    std::atomic<bool> gone { false };
    std::atomic<juce::int64> memoryLeft { std::numeric_limits<juce::int64>::max() };
    std::atomic<int>  callsLeft { -1 };         // counts down to the failure; -1 = never
    std::atomic<bool> countSubmits { false };

    PFN_vkAllocateMemory realAllocate;
    PFN_vkQueueSubmit    realSubmit;
    PFN_vkGetFenceStatus realStatus;
    PFN_vkWaitForFences  realWait;

    bool lost (bool counts)
    {
        if (counts && callsLeft.load() >= 0 && callsLeft.fetch_sub (1) == 0)
            gone = true;

        return gone.load();
    }

    VKAPI_ATTR VkResult VKAPI_CALL allocate (VkDevice d, const VkMemoryAllocateInfo* i, const VkAllocationCallbacks* a, VkDeviceMemory* m)
    {
        if (gone)
            return VK_ERROR_DEVICE_LOST;

        return memoryLeft.fetch_sub ((juce::int64) i->allocationSize) < (juce::int64) i->allocationSize
                   ? VK_ERROR_OUT_OF_DEVICE_MEMORY : realAllocate (d, i, a, m);
    }
    VKAPI_ATTR VkResult VKAPI_CALL submit (VkQueue q, uint32_t n, const VkSubmitInfo* s, VkFence f)
    {
        return lost (countSubmits) ? VK_ERROR_DEVICE_LOST : realSubmit (q, n, s, f);
    }
    VKAPI_ATTR VkResult VKAPI_CALL status (VkDevice d, VkFence f)
    {
        return lost (! countSubmits) ? VK_ERROR_DEVICE_LOST : realStatus (d, f);
    }
    VKAPI_ATTR VkResult VKAPI_CALL wait (VkDevice d, uint32_t n, const VkFence* f, VkBool32 all, uint64_t t)
    {
        return lost (! countSubmits) ? VK_ERROR_DEVICE_LOST : realWait (d, n, f, all, t);
    }

    void swap()
    {
        auto& table = ggml_vk_default_dispatcher();
        realAllocate = std::exchange (table.vkAllocateMemory, allocate);
        realSubmit   = std::exchange (table.vkQueueSubmit, submit);
        realStatus   = std::exchange (table.vkGetFenceStatus, status);
        realWait     = std::exchange (table.vkWaitForFences, wait);
    }

    bool waitUntil (std::function<bool()> done, int ms)
    {
        for (const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) ms; juce::Time::getMillisecondCounter() < end; juce::Thread::sleep (50))
            if (done())
                return true;

        return false;
    }

    /** Loads the model and transcribes the file. Returns the status line, or an empty one if the text is wrong. */
    juce::String transcribe (LyricScribeAudioProcessor& p, const juce::File& model, const juce::File& audio, const juce::String& word,
                             std::function<void()> afterLoading = {})
    {
        p.requestModelLoad (model);
        waitUntil ([&] { return p.isBusy(); }, 2000);

        if (! waitUntil ([&] { return p.isModelLoaded() && ! p.isBusy(); }, 60000))
            return {};

        std::printf ("  %s\n", p.getStatus().toRawUTF8());

        if (afterLoading)
            afterLoading();

        const int before = p.getTranscriptVersion();
        p.requestAudioFileLoad (audio);

        if (! waitUntil ([&] { return p.getTranscriptVersion() != before && ! p.isBusy(); }, 90000))
        {
            std::printf ("  no transcript: %s\n", p.getStatus().toRawUTF8());
            return {};
        }

        juce::String text;
        for (const auto& s : p.getTranscript())
            text << s.text << ' ';

        std::printf ("  %s\n  %s\n", p.getStatus().toRawUTF8(), text.toRawUTF8());
        return text.containsIgnoreCase (word) ? p.getStatus() : juce::String();
    }
}

int main (int argc, char* argv[])
{
    if (argc < 5)
    {
        std::printf ("usage: GpuFailTest <model.bin> <audio file> <expected word> <load|small|submit|fence|none> [MB]\n");
        return 1;
    }

    const juce::ScopedJuceInitialiser_GUI juceInit;
    const juce::File model { juce::String (argv[1]) }, audio { juce::String (argv[2]) };
    const juce::String word { argv[3] }, mode { argv[4] };

    LyricScribeAudioProcessor p;

    if (mode == "load" || mode == "small")
    {
        ggml_backend_dev_count();       // fills ggml's function table
        swap();
        memoryLeft = mode == "load" ? 0 : model.getSize() + (argc > 5 ? juce::String (argv[5]).getLargeIntValue() : 60) * 1024 * 1024;
    }

    const auto first = transcribe (p, model, audio, word, [&]
    {
        if (mode == "submit" || mode == "fence")
        {
            swap();
            countSubmits = mode == "submit";
            callsLeft = 20;             // well into the first pass
        }
    });

    // The card stays off the list until the DAW restarts.
    const auto second = transcribe (p, model, audio, word);

    const bool wantsCpu = mode != "none";
    const bool ok = first.isNotEmpty() && second.isNotEmpty()
                 && first.contains (" CPU") == wantsCpu && second.contains (" CPU") == wantsCpu;

    std::printf ("%s: %s\n", mode.toRawUTF8(), ok ? "PASS" : "FAIL");
    std::fflush (stdout);
    return ok ? 0 : 1;
}
