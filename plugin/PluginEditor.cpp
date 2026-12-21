#include "PluginEditor.h"

#include "plugkit/ui/eq/DynamicsSection.h"
#include "PluginProcessor.h"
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
    eq::connectBandControls (display, panel, detectionRange, displayRange);
    content().addAndMakeVisible (display);
    content().addChildComponent (meter);
    // Over the display, so its clicks never reach it, and over the Detection Range bar.
    content().addChildComponent (detectionRange);
    content().addChildComponent (panel);
    // The display's Gain range, saved with the plugin; the display follows it on the tick.
    content().addAndMakeVisible (displayRange);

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
    eq::layOutBandControls (display, panel, detectionRange, displayRange);
}

} // namespace eq1
