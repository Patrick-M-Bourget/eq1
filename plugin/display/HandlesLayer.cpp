#include "HandlesLayer.h"

#include "../staple/Tokens.h"
#include "plugkit/ui/ValueText.h"
#include "plugkit/ui/staple/Fonts.h"
#include "plugkit/ui/staple/Painting.h"

namespace eq1
{
namespace valueText = plugkit::ui::valueText;
} // namespace eq1

namespace eq1::display
{

namespace
{
namespace tokens = staple::tokens;
namespace colour = staple::tokens::colour;
namespace size = staple::tokens::size;

// How far up and right of its handle the readout's card sits.
constexpr float readoutOffset = 12.0f;
} // namespace

HandleStyle handleStyle (const HandleState& state)
{
    const auto index = static_cast<size_t> (state.slot - 1);
    return staple::handles::pointStyle ({ .selected = state.selected,
                                          .bypassed = state.bypassed,
                                          .hover = state.hover,
                                          .dragged = state.dragged,
                                          .globalBypass = state.globalBypass },
                                        tokens::band[index], tokens::bandBypassed[index]);
}

std::vector<DynamicRangeHandle> dynamicRangeHandles (const DisplayGeometry& geometry, const DisplayFrame& frame)
{
    namespace token = staple::tokens::dynamicRangeHandle;
    std::vector<DynamicRangeHandle> handles;
    for (int slot = 1; slot <= numBandSlots; ++slot)
    {
        const auto& band = frame.bands.bands[static_cast<size_t> (slot - 1)];
        if (! band.inUse)
            continue;
        const bool alone = frame.selected.size() == 1 && frame.selected.contains (slot);
        const bool shown = alone ? hasGain (band.shape) && ! band.bypass : isDynamic (band) && ! band.dynamicsBypass;
        if (! shown)
            continue;
        const auto centre = handleOf (geometry, band);
        const float y = band.dynamicRange != 0.0 ? geometry.yOf (band.gain + band.dynamicRange) : centre.y + token::belowHandle;
        const float hover = frame.hover[static_cast<size_t> (slot - 1)];
        handles.push_back ({ slot,
                           { centre.x, juce::jlimit (token::edgeInset, static_cast<float> (geometry.height) - token::edgeInset, y) },
                           alone ? 1.0f : juce::jmap (hover, token::restingAlpha, 1.0f) });
    }
    return handles;
}

juce::Rectangle<float> dynamicRangeHandleArea (juce::Point<float> centre)
{
    return staple::handles::rangeHandleArea (centre);
}

Readout dragReadout (int slot, const BandSettings& band)
{
    juce::String value = valueText::frequency (band.frequency);
    if (hasGain (band.shape))
        value << "  " << valueText::signedDb (band.gain);
    value << "  Q " << valueText::q (band.q);
    return { "Band " + juce::String (slot), value };
}

namespace
{
void paintReadout (juce::Graphics& g, const DisplayGeometry& geometry, juce::Point<float> handleCentre, const Readout& readout)
{
    constexpr auto height = static_cast<float> (staple::readoutCard::height);
    const auto box = juce::Rectangle<float> (staple::readoutCardWidth (readout.title, readout.value), height)
                         .withPosition (handleCentre.x + readoutOffset, handleCentre.y - readoutOffset - height)
                         .constrainedWithin (geometry.bounds());
    staple::drawReadoutCard (g, box, readout.title, readout.value);
}

// A Band over the Band Cap: a small "Pro" pill above its handle (eq1#58).
void paintOverCapBadge (juce::Graphics& g, juce::Point<float> centre, float diameter)
{
    const auto font = staple::font (size::fs1, staple::Weight::semiBold);
    const juce::String text ("Pro");
    const auto box = juce::Rectangle<float> (static_cast<float> (staple::textWidth (font, text)) + 8.0f, 13.0f)
                         .withCentre ({ centre.x, centre.y - diameter / 2.0f - 10.0f });
    g.setColour (colour::menu);
    g.fillRoundedRectangle (box, box.getHeight() / 2.0f);
    g.setColour (colour::curveMain.withAlpha (0.7f));
    g.drawRoundedRectangle (box.reduced (0.5f), box.getHeight() / 2.0f, 1.0f);
    g.setColour (colour::curveMain);
    g.setFont (font);
    g.drawText (text, box, juce::Justification::centred, false);
}

} // namespace

void paintHandles (juce::Graphics& g, const DisplayGeometry& geometry, const DisplayFrame& frame, staple::SoftShadowCache& shadows, juce::Point<float> origin)
{
    for (const auto& dynamicRangeHandle : dynamicRangeHandles (geometry, frame))
        staple::handles::paintRangeHandle (g, dynamicRangeHandle.centre, bandColour (dynamicRangeHandle.slot), dynamicRangeHandle.alpha);

    // The selected handles go on top.
    const auto draw = [&] (int slot) {
        const auto& band = frame.bands.bands[static_cast<size_t> (slot - 1)];
        const bool selected = frame.selected.contains (slot);
        const auto style = handleStyle ({ .slot = slot,
                                          .selected = selected || slot == frame.soloedSlot,
                                          .bypassed = band.bypass || (frame.mono && band.placement == StereoPlacement::Side),
                                          .hover = frame.hover[static_cast<size_t> (slot - 1)],
                                          .dragged = frame.dragging && selected,
                                          .globalBypass = frame.globalBypass });
        const auto centre = handleOf (geometry, band);
        staple::handles::paintPoint (g, centre, style, bandColour (slot), shadows, origin);
        if (frame.overCap[static_cast<size_t> (slot - 1)])
            paintOverCapBadge (g, centre, style.diameter);
        if (slot == frame.soloedSlot)
            staple::handles::paintSoloCue (g, centre, style.diameter);
    };
    for (int pass = 0; pass < 2; ++pass)
        for (int slot = 1; slot <= numBandSlots; ++slot)
            if (frame.bands.bands[static_cast<size_t> (slot - 1)].inUse && frame.selected.contains (slot) == (pass == 1))
                draw (slot);

    if (frame.dragging)
        for (int slot : frame.selected)
        {
            const auto& band = frame.bands.bands[static_cast<size_t> (slot - 1)];
            paintReadout (g, geometry, handleOf (geometry, band), dragReadout (slot, band));
        }

    if (frame.marquee)
    {
        g.setColour (colour::fill1);
        g.fillRect (*frame.marquee);
        g.setColour (colour::line3);
        g.drawRect (*frame.marquee, 1.0f);
    }

    if (frame.allInUseMessage)
    {
        const auto font = staple::font (size::fs3);
        const juce::String text ("All 24 Bands are in use");
        const auto box = juce::Rectangle<float> (static_cast<float> (staple::textWidth (font, text)) + 28.0f, 30.0f)
                             .withCentre ({ geometry.bounds().getCentreX(), 12.0f + 15.0f });
        staple::drawSoftShadow (g, box, size::r3, tokens::shadow::shadow1);
        g.setColour (colour::menu);
        g.fillRoundedRectangle (box, size::r3);
        g.setColour (colour::text1);
        g.setFont (font);
        g.drawText (text, box, juce::Justification::centred, false);
    }
}

} // namespace eq1::display
