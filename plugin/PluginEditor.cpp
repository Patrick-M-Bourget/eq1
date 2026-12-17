#include "PluginEditor.h"

#include "plugkit/ui/eq/DynamicsSection.h"
#include "PluginProcessor.h"
#include "plugkit/ui/staple/Help.h"
#include "staple/Tokens.h"
#include "staple/Wordmark.h"

#include "eq1/Engine.h"

namespace eq1
{

namespace layout = staple::tokens::layout;

PluginEditor::PluginEditor (PluginProcessor& p)
    : EditorShell (p, p.session(), { staple::wordmark, parameters::globalBypassId }), eqProcessor (p), host (p), bands (bandParametersOf (p)),
      editing (bands, p.editHistory()), display (host, editing), panel (host, editing), detectionRange (bands, panel), footer (p), displayRange (p), meter (p)
{
    panel.setDynamicsSection (dynamicsSectionFor (p, bands));
    display.onSelectionChanged = [this] (int slot) { panel.show (slot); };
    panel.onSelectBand = [this] (int slot) { display.selectBand (slot); };
    content().addAndMakeVisible (display);
    content().addChildComponent (meter);
    // Over the display, so its clicks never reach it, and over the Detection Range bar.
    content().addChildComponent (detectionRange);
    content().addChildComponent (panel);
    // The display's Gain range, saved with the plugin; the display follows it on the tick.
    content().addAndMakeVisible (displayRange);

    // What they do, for the help strip under the footer; the display gives its handles' as the pointer moves.
    display.setDisplayHelp ("Double-click to add a Band, drag across Bands to pick several, right-click for more", "EQ Display");
    staple::setHelp (displayRange, "How many dB above and below 0 the display shows; the sound doesn't change", "Display Range");
    staple::setHelp (meter, "What eq1 sends on, per channel; click a Clip Light to put it out", "Output Meter");
    staple::setHelp (detectionRange, "The part of the spectrum the Band's detector listens to; drag its ends", "Detection Range");

    // The menu has set the session's UI Scale (plugkit's UiScaleMenu).
    footer.onUiScalePicked = [this] (int) { applyUiScale(); };
    footer.onMeterToggled = [this] { resized(); };

    // Tab's order, after the header (and the Preset browser while open): Display Range, the display and its Bands,
    // the Output Meter, the Band panel and its Detection Range bar; the footer comes last (open).
    int order = firstFocusOrder;
    for (juce::Component* child : std::initializer_list<juce::Component*> { &displayRange, &display, &meter, &panel, &detectionRange })
        child->setExplicitFocusOrder (order++);

    open (footer);
}

void PluginEditor::mouseDown (const juce::MouseEvent& e)
{
    EditorShell::mouseDown (e);
    display.pressedInEditor (e.eventComponent);
}

void PluginEditor::MeterFollower::tick (double)
{
    if (editor.meter.isVisible() != editor.eqProcessor.isOutputMeterShown())
        editor.resized();
}

void PluginEditor::layOutBody (juce::Rectangle<int> area)
{
    // The display runs flush to the window's left edge.
    area.setLeft (0);
    meter.setVisible (eqProcessor.isOutputMeterShown());
    if (meter.isVisible())
    {
        meter.setBounds (area.removeFromRight (layout::meterWidth));
        area.removeFromRight (layout::gap);
    }
    display.setBounds (area);

    // Over the display: Display Range at its top right and the Band panel centred along its bottom.
    constexpr int displayRangeRight = 6, displayRangeTop = 8, displayRangeHeight = 24;
    const int displayRangeWidth = displayRange.getIdealWidth();
    displayRange.setBounds (area.getRight() - displayRangeRight - displayRangeWidth, area.getY() + displayRangeTop, displayRangeWidth, displayRangeHeight);
    panel.setAnchor ({ area.getCentreX(), area.getBottom() - layout::bandPanelAboveBottom });
    detectionRange.setDisplayBounds (area);
}

} // namespace eq1
