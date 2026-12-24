// The strip along the bottom of every plugin in the family: the farmer, the name and
// version, and the UPDATE button.
#pragma once

#include "BrandUpdater.h"

namespace brandkit
{
class BrandBar : public juce::Component,
                 public juce::SettableTooltipClient,
                 private juce::ChangeListener
{
public:
    static constexpr int height = 34;

    BrandBar();
    ~BrandBar() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    void setHot (bool);

    const std::shared_ptr<Updater> updater = Updater::shared();
    juce::Image farmer;
    juce::Rectangle<int> button;
    bool hot = false, down = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BrandBar)
};
}
