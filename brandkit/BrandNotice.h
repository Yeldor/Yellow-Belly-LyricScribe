// The legal notice: no warranty, loud sound, your samples, your privacy, in a few plain lines,
// with links to the full TERMS and PRIVACY pages.
//
// Clicking the farmer or the name on the brand bar opens it in every plugin. In a plugin added
// with brandkit_add(... NOTICE) it also opens by itself the first time.
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace brandkit
{
class Notice : public juce::Component
{
public:
    /** Covers `parent` until it is dismissed. The brand bar owns it. */
    explicit Notice (juce::Component& parent);
    std::function<void()> onClose;      // may delete the notice

    /** True until someone on this computer has closed this plugin's notice. */
    static bool isDue();

    void paint (juce::Graphics&) override;
    void resized() override;
    void parentSizeChanged() override;
    void mouseDown (const juce::MouseEvent&) override {}       // nothing reaches the plugin underneath

private:
    struct Button : juce::Button
    {
        Button (const juce::String& text, bool isMain) : juce::Button (text), main (isMain) {}
        void paintButton (juce::Graphics&, bool, bool) override;
        const bool main;
    };

    /** The panel, laid out at one fixed size and scaled down when the plugin is smaller. */
    struct Panel : juce::Component
    {
        static constexpr int width = 440, height = 356;
        Panel();
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override {}
        Button terms { "Terms", false }, privacy { "Privacy", false }, ok { "GOT IT", true };
    };

    void close();

    Panel panel;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Notice)
};
}
