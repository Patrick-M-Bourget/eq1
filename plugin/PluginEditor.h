#pragma once

#include "plugkit/ui/eq/DetectionRangeBar.h"
#include "DisplayRangeChip.h"
#include "EqBands.h"
#include "FooterBar.h"
#include "plugkit/ui/EditorShell.h"
#include "plugkit/ui/OutputMeter.h"
#include "plugkit/ui/eq/BandEditing.h"
#include "plugkit/ui/eq/BandPanel.h"
#include "plugkit/ui/eq/EqDisplay.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace eq1
{
using plugkit::ui::EditorTick;
using plugkit::ui::OutputMeter;

class PluginProcessor;

// The native editor (ADR 0002), on plugkit's editor shell (EditorShell), which gives it its header, keys, UI Scale,
// window and background (HANDOFF.md §4, §9B). eq1's body is the EQ display with the Output Meter's rail at its right;
// its footer is FooterBar. The selected Band's panel floats over the bottom of the display and Display Range sits at
// its top right. The rail keeps its width; the display takes the rest, flush to the window's left edge.
class PluginEditor final : public plugkit::ui::EditorShell
{
public:
    explicit PluginEditor (PluginProcessor& processor);

    // Any click in the editor hides the focus ring until a key brings it back (EditorShell), and the Hover Card
    // unless it is on the card.
    void mouseDown (const juce::MouseEvent& e) override;

private:
    void layOutBody (juce::Rectangle<int> area) override;

    PluginProcessor& eqProcessor;
    EqHostOf host;
    eq::BandParameters bands;
    eq::BandEditing editing;
    eq::EqDisplay display;
    eq::BandPanel panel;
    eq::DetectionRangeBar detectionRange; // over the display, under the panel
    FooterBar footer;
    DisplayRangeChip displayRange;
    OutputMeter meter;
    // Follows whether the Output Meter is shown, restored with the plugin's state.
    struct MeterFollower final : EditorTick::Client
    {
        explicit MeterFollower (PluginEditor& e) : Client (static_cast<juce::Component&> (e.meter)), editor (e) {}
        void tick (double) override;
        PluginEditor& editor;
    } meterFollower { *this };
};

} // namespace eq1
