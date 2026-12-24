#include "YellumBar.h"
#include "YellumArt.h"

namespace yellum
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
    farmer = ImageCache::getFromMemory (YellumArt::farmerbar_png, YellumArt::farmerbar_pngSize);
    setOpaque (true);
    setBufferedToImage (true);      // hosts repaint plugin windows constantly; keep that cheap
    setTooltip ("Update " YELLUM_PRODUCT " from GitHub");
    updater->addChangeListener (this);
}

BrandBar::~BrandBar() { updater->removeChangeListener (this); }

void BrandBar::changeListenerCallback (ChangeBroadcaster*) { resized(); repaint(); }

void BrandBar::resized()
{
    const auto s = updater->getState();
    const int w = s == Updater::State::needsRestart ? 0 : 84;       // nothing left to click until the restart
    button = getLocalBounds().reduced (8, 6).withTrimmedRight (12).removeFromRight (w);   // clear of the window's resize corner
}

void BrandBar::setHot (bool h)
{
    if (h == hot) return;
    hot = h;
    setMouseCursor (h ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor);
    repaint();
}

void BrandBar::mouseMove (const MouseEvent& e) { setHot (button.contains (e.getPosition()) && ! updater->isBusy()); }
void BrandBar::mouseExit (const MouseEvent&)   { setHot (false); }
void BrandBar::mouseDown (const MouseEvent& e) { down = button.contains (e.getPosition()); repaint(); }

void BrandBar::mouseUp (const MouseEvent& e)
{
    const bool clicked = down && button.contains (e.getPosition());
    down = false;
    repaint();
    if (! clicked) return;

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
        g.setColour (busy ? yellow.withAlpha (0.25f) : down ? yellow.darker (0.25f) : hot ? yellow.brighter (0.5f) : yellow);
        g.fillRoundedRectangle (button.toFloat(), 5.0f);
        g.setColour (busy ? cream : ink);
        g.setFont (bold (13.0f));
        g.drawText (busy ? "..." : state == Updater::State::failed ? "RETRY" : "UPDATE", button, Justification::centred, false);
    }

    // YELLUM  RoboPitch  v1.2.0  - gives way to the status message when space is tight
    auto word = [&] (const String& t, const Font& f, Colour c, int gap)
    {
        const int w = GlyphArrangement::getStringWidthInt (f, t) + 2;
        if (w > r.getWidth()) return false;
        g.setFont (f);
        g.setColour (c);
        g.drawText (t, r.removeFromLeft (w), Justification::centredLeft, false);
        r.removeFromLeft (gap);
        return true;
    };

    const auto message = updater->getMessage();
    const auto messageFont = plain (13.0f);
    const int messageWidth = message.isEmpty() ? 0 : GlyphArrangement::getStringWidthInt (messageFont, message) + 10;
    const auto product = String (YELLUM_PRODUCT).fromFirstOccurrenceOf ("Yellum ", false, true);
    const int fullWidth = GlyphArrangement::getStringWidthInt (bold (15.0f), "YELLUM") + GlyphArrangement::getStringWidthInt (plain (13.0f), product)
                        + GlyphArrangement::getStringWidthInt (plain (12.0f), "v" YELLUM_VERSION) + 24;

    if (message.isEmpty() || fullWidth + messageWidth <= r.getWidth())
        if (word ("YELLUM", bold (15.0f), yellow, 8) && word (product, plain (13.0f), cream, 8))
            word ("v" YELLUM_VERSION, plain (12.0f), dim, 0);

    if (message.isNotEmpty())
    {
        g.setColour (state == Updater::State::failed ? red : cream);
        g.setFont (messageFont);
        g.drawFittedText (message, r, messageWidth <= r.getWidth() && fullWidth + messageWidth <= getWidth() ? Justification::centredRight : Justification::centredLeft, 2, 0.8f);
    }
}
}
