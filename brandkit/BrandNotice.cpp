#include "BrandNotice.h"

#ifndef BRANDKIT_OWNER
 #define BRANDKIT_OWNER "Yeldor"
#endif

namespace brandkit
{
using namespace juce;

namespace
{
    // Raise this when the terms change in a way people should see again.
    constexpr int noticeVersion = 1;

    // Also covers a computer where the file below can't be written: ask once per DAW start, not on every window.
    std::atomic<bool> seenThisRun { false };

    const Colour paper { 0xfff6ecd0 }, ink { 0xff1a1400 }, yellow { 0xffffc933 }, faint { 0xff6d6246 };
    Font font (float h, bool bold = false) { return Font (FontOptions (h, bold ? Font::bold : Font::plain)); }

    File seenFile()
    {
        return File::getSpecialLocation (File::userApplicationDataDirectory)
                  #if JUCE_MAC
                   .getChildFile ("Application Support")       // JUCE stops at ~/Library
                  #endif
                   .getChildFile (BRANDKIT_NAME)
                   .getChildFile (BRANDKIT_REPO "-notice-" + String (noticeVersion) + ".txt");
    }

    void openPage (const String& file)
    {
        URL ("https://github.com/" BRANDKIT_OWNER "/" BRANDKIT_REPO "/blob/main/" + file).launchInDefaultBrowser();
    }
}

bool Notice::isDue() { return ! seenThisRun && ! seenFile().existsAsFile(); }

Notice::Notice (Component& parent)
{
    setTitle (BRANDKIT_PRODUCT " notice");
    addAndMakeVisible (panel);
    panel.terms.onClick   = [] { openPage ("TERMS.md"); };
    panel.privacy.onClick = [] { openPage ("PRIVACY.md"); };
    panel.ok.onClick      = [this] { close(); };

    parent.addAndMakeVisible (this);
    setAlwaysOnTop (true);
    setBounds (parent.getLocalBounds());
}

void Notice::close()
{
    seenThisRun = true;
    const auto f = seenFile();
    if (f.getParentDirectory().createDirectory().wasOk())
        f.replaceWithText ("The " BRANDKIT_PRODUCT " notice has been read. Delete this file to see it again.\n");
    setVisible (false);
    MessageManager::callAsync ([safe = SafePointer<Notice> (this)] { if (safe != nullptr && safe->onClose) safe->onClose(); });     // not from inside its own button
}

void Notice::parentSizeChanged()
{
    if (auto* p = getParentComponent()) setBounds (p->getLocalBounds());
}

void Notice::paint (Graphics& g) { g.fillAll (Colours::black.withAlpha (0.62f)); }

void Notice::resized()
{
    const float s = jmin (1.0f, (float) (getWidth() - 12) / Panel::width, (float) (getHeight() - 12) / Panel::height);
    panel.setTransform ({});
    panel.setBounds (0, 0, Panel::width, Panel::height);
    panel.setTransform (AffineTransform::scale (s).translated (((float) getWidth() - Panel::width * s) * 0.5f, ((float) getHeight() - Panel::height * s) * 0.5f));
}

//==============================================================================
Notice::Panel::Panel()
{
    setOpaque (false);
    for (auto* b : { &terms, &privacy, &ok })
    {
        addAndMakeVisible (b);
        b->setMouseCursor (MouseCursor::PointingHandCursor);
        b->setWantsKeyboardFocus (false);       // the DAW keeps its space bar
        b->setMouseClickGrabsKeyboardFocus (false);
    }
    auto row = Rectangle<int> (0, 0, width, height).reduced (22).removeFromBottom (32);
    ok.setBounds (row.removeFromRight (130));
    terms.setBounds (row.removeFromLeft (84));
    row.removeFromLeft (8);
    privacy.setBounds (row.removeFromLeft (84));
}

void Notice::Panel::paint (Graphics& g)
{
    const auto all = getLocalBounds().toFloat();
    g.setColour (ink);
    g.fillRoundedRectangle (all, 12.0f);
    g.setColour (paper);
    g.fillRoundedRectangle (all.reduced (3.0f), 9.5f);

    auto r = getLocalBounds().reduced (22, 18);
    g.setColour (ink);
    g.setFont (font (21.0f, true));
    g.drawText (BRANDKIT_PRODUCT, r.removeFromTop (26), Justification::centredLeft, true);
    r.removeFromTop (8);

    const std::pair<const char*, const char*> lines[] {
        { "No warranty.", "It's free and comes as it is. You use it at your own risk." },
        { "It can get loud.", "Start with the volume low. Loud sound can damage ears and speakers." },
        { "Your sounds, your responsibility.", "Only use recordings you have the right to use." },
        { "Nothing is collected.", "Your audio and projects stay on your computer. It contacts GitHub only when you press UPDATE." } };

    for (auto& [head, body] : lines)
    {
        auto block = r.removeFromTop (String (body).length() > 70 ? 56 : 41);
        g.setColour (yellow.darker (0.12f));
        g.fillRoundedRectangle (block.removeFromLeft (4).toFloat().withTrimmedBottom (7.0f), 2.0f);
        block.removeFromLeft (10);
        g.setColour (ink);
        g.setFont (font (14.5f, true));
        g.drawText (head, block.removeFromTop (18), Justification::centredLeft, true);
        g.setFont (font (13.5f));
        g.drawFittedText (body, block.withTrimmedBottom (6), Justification::topLeft, 2, 0.9f);
    }

    g.setColour (faint);
    g.setFont (font (11.5f));
    g.drawFittedText ("Free software under the AGPL-3.0, sections 15 to 17 included. Source: github.com/" BRANDKIT_OWNER "/" BRANDKIT_REPO "\n"
                      "VST is a registered trademark of Steinberg Media Technologies GmbH.",
                      r.withTrimmedBottom (40), Justification::bottomLeft, 3, 0.9f);
}

void Notice::Button::paintButton (Graphics& g, bool over, bool down)
{
    const auto r = getLocalBounds().toFloat().reduced (1.0f);
    if (main)
    {
        g.setColour (down ? yellow.darker (0.25f) : over ? yellow.brighter (0.5f) : yellow);
        g.fillRoundedRectangle (r, 6.0f);
    }
    g.setColour (ink.withAlpha (main || over ? 1.0f : 0.55f));
    g.drawRoundedRectangle (r, 6.0f, main ? 1.8f : 1.3f);
    g.setColour (ink);
    g.setFont (font (main ? 15.0f : 13.5f, true));
    g.drawText (getButtonText(), getLocalBounds(), Justification::centred, false);
}
}
