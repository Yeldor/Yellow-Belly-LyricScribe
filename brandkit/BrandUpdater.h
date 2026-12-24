// One-click updates for the whole plugin family, straight from GitHub Releases.
// Shared by every plugin: edit it in PluginCommon and run sync.py.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace brandkit
{
/** Checks github.com/Yeldor/<repo> for a newer release, downloads it, checks its
    SHA-256 and swaps the installed plugin for it. The DAW keeps running the old
    version until it is restarted.

    Nothing happens, and nothing is contacted, until update() is called. */
class Updater : private juce::Thread,
                public juce::ChangeBroadcaster
{
public:
    enum class State { idle, checking, downloading, installing, upToDate, needsRestart, failed };

    Updater();
    ~Updater() override;

    /** The instance shared by every open window of the plugin; gone when the last
        one closes. Message thread only. */
    static std::shared_ptr<Updater> shared();

    /** The button's one action. ownerWindow is the native window that a Windows
        permission prompt should appear on top of. */
    void update (void* ownerWindow);

    State getState() const;
    juce::String getMessage() const;      // short text for the bar
    bool isBusy() const;

    static bool isNewer (const juce::String& candidate, const juce::String& current);
    static juce::URL releasesPage();

private:
    void run() override;
    void set (State, const juce::String&);

    mutable juce::CriticalSection lock;
    State state = State::idle;
    juce::String message;
    std::atomic<void*> owner { nullptr };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Updater)
};

/** Replaces the plugin binary `installed` (which may be loaded and running) with
    the matching file from the unpacked bundle. Exposed for the tests. */
juce::Result swapPlugin (const juce::File& newBundle, const juce::File& installed,
                         const juce::String& oldVersion, void* ownerWindow, bool forceShellCopy = false);
}
