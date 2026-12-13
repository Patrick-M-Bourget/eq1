#include "DetectionRangeBar.h"

#include "BandEditing.h"
#include "BandPanel.h"
#include "Parameters.h"
#include "PluginProcessor.h"
#include "staple/Tokens.h"

namespace eq1
{

namespace
{
namespace tokens = staple::tokens;
} // namespace

DetectionRangeBar::DetectionRangeBar (PluginProcessor& p, BandEditing& e, BandPanel& b)
    : RangeBar ("Detection Low", "Detection High", "Detection Range"), EditorTick::Client (static_cast<juce::Component&> (*this)),
      processor (p), editing (e), panel (b)
{
    setVisible (false);
    panel.addComponentListener (this);
}

DetectionRangeBar::~DetectionRangeBar()
{
    panel.removeComponentListener (this);
}

void DetectionRangeBar::setDisplayBounds (juce::Rectangle<int> d)
{
    display = d;
    update();
}

void DetectionRangeBar::componentMovedOrResized (juce::Component&, bool, bool) { update(); }

void DetectionRangeBar::componentVisibilityChanged (juce::Component&) { update(); }

void DetectionRangeBar::update()
{
    const int shown = panel.isVisible() ? panel.shownSlot() : 0;
    if (shown != slot)
    {
        slot = shown;
        lowAttachment.reset();
        highAttachment.reset();
        if (slot != 0)
        {
            auto& state = processor.parameterState();
            lowAttachment = std::make_unique<SliderAttachment> (state, parameters::detectionLowId (slot), lowHandle());
            highAttachment = std::make_unique<SliderAttachment> (state, parameters::detectionHighId (slot), highHandle());
            lowHandle().describe (parameters::lookUp (state, parameters::detectionLowId (slot)));
            highHandle().describe (parameters::lookUp (state, parameters::detectionHighId (slot)));
            setRangeTitle ("Band " + juce::String (slot) + " Detection Range");
            setRangeColour (tokens::band[static_cast<size_t> (slot - 1)]);
        }
    }
    bool free = false;
    if (slot != 0)
    {
        const auto band = editing.band (slot);
        free = isDynamic (band) && ! band.bypass && band.detectionRange == DetectionRange::Free;
    }
    // Over the display, its line detectionRangeBarAbovePanel above the slab's top (the bell excluded).
    const auto bounds = boundsAbove (display, panel.slabBounds().getY() - tokens::layout::detectionRangeBarAbovePanel);
    if (bounds != getBounds())
        setBounds (bounds);
    if (free != isVisible())
        setVisible (free);
}

} // namespace eq1
