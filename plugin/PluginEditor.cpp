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
    : EditorShell (p, p.session(), { staple::wordmark, parameters::globalBypassId }), host (p), bands (bandParametersOf (p)),
      editing (bands, p.editHistory()), display (host, editing), panel (host, editing), detectionRange (bands, panel), footer (p),
      displayRange ([&p] { return p.displayRangeDb(); }, [&p] (int db) { p.setDisplayRangeDb (db); }), meter (p),
      monitoring (*this, *p.parameterState().getParameter (parameters::globalBypassId))
{
    panel.setDynamicsSection (dynamicsSectionFor (p, bands));
    eq::connectBandControls (display, panel, detectionRange, displayRange);
    content().addAndMakeVisible (display);
    content().addAndMakeVisible (meter);
    // Over the display, so its clicks never reach it, and over the Detection Range bar.
    content().addChildComponent (detectionRange);
    content().addChildComponent (panel);
    // The display's Gain range, saved with the plugin; the display follows it on the tick.
    content().addAndMakeVisible (displayRange);

    // The menu has set the session's UI Scale (plugkit's UiScaleMenu).
    footer.onUiScalePicked = [this] (int) { applyUiScale(); };

    // Tab's order, after the header (and the Preset browser while open): Display Range, the display and its Bands,
    // the Output Meter, the Band panel and its Detection Range bar; the footer comes last (open).
    int order = firstFocusOrder;
    for (juce::Component* child : std::initializer_list<juce::Component*> { &displayRange, &display, &meter, &panel, &detectionRange })
        child->setExplicitFocusOrder (order++);

    open (footer);
}

PluginEditor::Monitoring::Monitoring (PluginEditor& editor, juce::AudioProcessorParameter& parameter)
    : ComponentMovementWatcher (&editor.display), EditorTick::Client (static_cast<juce::Component&> (editor.display)), owner (editor), bypass (parameter)
{
    bypass.addListener (this);
}

PluginEditor::Monitoring::~Monitoring()
{
    bypass.removeListener (this);
}

void PluginEditor::Monitoring::interrupt()
{
    owner.panel.releaseMonitoring();
    owner.display.releaseSolo();
}

void PluginEditor::Monitoring::componentPeerChanged() { interrupt(); }
void PluginEditor::Monitoring::componentVisibilityChanged()
{
    if (! owner.display.isShowing()) interrupt();
}

void PluginEditor::Monitoring::parameterValueChanged (int, float value)
{
    if (value < 0.5f) return;
    // Host automation can enter and leave bypass between two editor frames.
    if (juce::MessageManager::getInstanceWithoutCreating()->isThisTheMessageThread())
        interrupt();
    else
        interrupted.store (true, std::memory_order_relaxed);
}

void PluginEditor::Monitoring::tick (double)
{
    if (interrupted.exchange (false, std::memory_order_relaxed)) interrupt();
}

void PluginEditor::mouseDown (const juce::MouseEvent& e)
{
    EditorShell::mouseDown (e);
    display.pressedInEditor (e.eventComponent);
}


void PluginEditor::layOutBody (juce::Rectangle<int> area)
{
    // The display runs flush to the window's left edge.
    area.setLeft (0);
    meter.setBounds (area.removeFromRight (layout::meterWidth));
    area.removeFromRight (layout::gap);
    display.setBounds (area);
    eq::layOutBandControls (display, panel, detectionRange, displayRange);
}

} // namespace eq1
