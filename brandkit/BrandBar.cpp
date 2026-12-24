#include "BrandBar.h"
#include "BrandkitArt.h"

namespace brandkit
{
using namespace juce;

namespace
{
    const Colour strip { 0xff17150f }, yellow { 0xffffc933 }, ink { 0xff1a1400 }, cream { 0xfff6ecd0 }, dim { 0xffa2977a }, red { 0xffff8a70 };
    Font bold (float h)  { return Font (FontOptions (h, Font::bold)); }
    Font plain (float h) { return Font (FontOptions (h)); }
}

BrandBar::BrandBar()
{
    farmer = ImageCache::getFromMemory (BrandkitArt::farmerbar_png, BrandkitArt::farmerbar_pngSize);
    setOpaque (true);
    setBufferedToImage (true);      // hosts repaint plugin windows constantly; keep that cheap
    updater->addChangeListener (this);
}

BrandBar::~BrandBar() { updater->removeChangeListener (this); }

void BrandBar::changeListenerCallback (ChangeBroadcaster*) { resized(); repaint(); }

void BrandBar::resized()
{
    const auto s = updater->getState();
    const int w = s == Updater::State::needsRestart ? 0 : 84;       // nothing left to click until the restart
    button = getLocalBounds().reduced (8, 6).withTrimmedRight (12).removeFromRight (w);   // clear of the window's resize corner
    name = getLocalBounds().withWidth (jmin (190, button.isEmpty() ? getWidth() : button.getX() - 8));
}

void BrandBar::parentHierarchyChanged()
{
   #if BRANDKIT_NOTICE
    // Once per window, and only after the editor has finished building itself.
    if (noticeChecked || getParentComponent() == nullptr) return;
    noticeChecked = true;
    if (Notice::isDue())
        MessageManager::callAsync ([safe = SafePointer<BrandBar> (this)]
        {
            if (safe != nullptr) safe->openNotice();
        });
   #endif
}

void BrandBar::openNotice()
{
    if (notice != nullptr || getParentComponent() == nullptr) return;
    notice = std::make_unique<Notice> (*getParentComponent());
    notice->onClose = [this] { notice.reset(); };
}

BrandBar::Spot BrandBar::spotAt (Point<int> p) const
{
    if (button.contains (p)) return updater->isBusy() ? Spot::none : Spot::button;
    return name.contains (p) ? Spot::name : Spot::none;
}

String BrandBar::getTooltip()
{
    switch (spotAt (getMouseXYRelative()))
    {
        case Spot::button: return "Update " BRANDKIT_PRODUCT " from GitHub";
        case Spot::name:   return "Terms, privacy and licence";
        case Spot::none:   break;
    }
    return {};
}

void BrandBar::setHot (Spot s)
{
    if (s == hot) return;
    hot = s;
    setMouseCursor (s != Spot::none ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor);
    repaint();
}

void BrandBar::mouseMove (const MouseEvent& e) { setHot (spotAt (e.getPosition())); }
void BrandBar::mouseExit (const MouseEvent&)   { setHot (Spot::none); }
void BrandBar::mouseDown (const MouseEvent& e) { down = spotAt (e.getPosition()); repaint(); }

void BrandBar::mouseUp (const MouseEvent& e)
{
    const auto clicked = down == spotAt (e.getPosition()) ? down : Spot::none;
    down = Spot::none;
    repaint();
    if (clicked == Spot::name) openNotice();
    if (clicked != Spot::button) return;

    void* window = nullptr;
   #if JUCE_WINDOWS
    if (auto* top = getTopLevelComponent()) window = top->getWindowHandle();
   #endif
    updater->update (window);
}

void BrandBar::paint (Graphics& g)
{
    g.fillAll (strip);
    g.setColour (yellow);
    g.fillRect (0, 0, getWidth(), 2);

    auto r = getLocalBounds().withTrimmedTop (2).reduced (8, 0);

    if (farmer.isValid())
    {
        const auto art = r.removeFromLeft (roundToInt ((float) (r.getHeight() - 2) * (float) farmer.getWidth() / (float) farmer.getHeight()));
        g.setImageResamplingQuality (Graphics::highResamplingQuality);
        g.drawImage (farmer, art.toFloat().reduced (0.0f, 1.0f), RectanglePlacement::centred);
        r.removeFromLeft (8);
    }

    const auto state = updater->getState();
    if (! button.isEmpty())
    {
        r.setRight (button.getX() - 8);
        const bool busy = updater->isBusy();
        g.setColour (busy ? yellow.withAlpha (0.25f) : down == Spot::button ? yellow.darker (0.25f) : hot == Spot::button ? yellow.brighter (0.5f) : yellow);
        g.fillRoundedRectangle (button.toFloat(), 5.0f);
        g.setColour (busy ? cream : ink);
        g.setFont (bold (13.0f));
        g.drawText (busy ? "..." : state == Updater::State::failed ? "RETRY" : "UPDATE", button, Justification::centred, false);
    }

    // YELLOW BELLY over "RoboPitch  v1.2.0". Gives way to the status message when space is tight.
    const auto message = updater->getMessage();
    const auto messageFont = plain (13.0f), nameFont = bold (14.0f), productFont = plain (12.0f);
    auto widthOf = [] (const Font& f, const String& t) { return GlyphArrangement::getStringWidthInt (f, t) + 2; };
    const int messageWidth = message.isEmpty() ? 0 : widthOf (messageFont, message) + 8;
    const auto brand = String (BRANDKIT_NAME).toUpperCase(), version = String ("v" BRANDKIT_VERSION);
    const auto product = String (BRANDKIT_PRODUCT).fromFirstOccurrenceOf (BRANDKIT_NAME " ", false, true);
    const int productWidth = widthOf (productFont, product) + 5;
    const int wordsWidth = jmax (widthOf (nameFont, brand), productWidth + widthOf (productFont, version)) + 10;
    const bool showWords = message.isEmpty() || wordsWidth + messageWidth <= r.getWidth();

    if (showWords)
    {
        auto words = r.removeFromLeft (jmin (wordsWidth, r.getWidth())).reduced (0, 2);
        g.setColour (hot == Spot::name ? yellow.brighter (0.5f) : yellow);
        g.setFont (nameFont);
        g.drawText (brand, words.removeFromTop (words.getHeight() / 2), Justification::centredLeft, false);
        g.setColour (cream);
        g.setFont (productFont);
        g.drawText (product, words.removeFromLeft (jmin (productWidth, words.getWidth())), Justification::centredLeft, true);
        g.setColour (dim);
        g.drawText (version, words, Justification::centredLeft, false);
    }

    if (message.isNotEmpty())
    {
        g.setColour (state == Updater::State::failed ? red : cream);
        g.setFont (messageFont);
        g.drawFittedText (message, r, showWords ? Justification::centredRight : Justification::centredLeft, 2, 0.8f);
    }
}
}
