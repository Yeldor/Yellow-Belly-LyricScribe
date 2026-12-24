// The strip along the bottom of every plugin in the family: the farmer, the name and
// version, and the UPDATE button. Clicking the farmer or the name opens the legal notice.
#pragma once

#include "BrandNotice.h"
#include "BrandUpdater.h"

namespace brandkit
{
class BrandBar : public juce::Component,
                 public juce::TooltipClient,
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
    void parentHierarchyChanged() override;
    juce::String getTooltip() override;

private:
    void changeListenerCallback (juce::ChangeBroadcaster*) override;
    enum class Spot { none, button, name };
    Spot spotAt (juce::Point<int>) const;
    void setHot (Spot);
    void openNotice();

    const std::shared_ptr<Updater> updater = Updater::shared();
    juce::Image farmer;
    juce::Rectangle<int> button, name;
    Spot hot = Spot::none, down = Spot::none;
    bool noticeChecked = false;
    std::unique_ptr<Notice> notice;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BrandBar)
};
}
