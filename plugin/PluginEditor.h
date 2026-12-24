#pragma once

#include "plugkit/ui/eq/DetectionRangeBar.h"
#include "plugkit/ui/staple/controls/DisplayRangeChip.h"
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

    EqHostOf host;
    eq::BandParameters bands;
    eq::BandEditing editing;
    eq::EqDisplay display;
    eq::BandPanel panel;
    eq::DetectionRangeBar detectionRange; // over the display, under the panel
    FooterBar footer;
    staple::DisplayRangeChip displayRange;
    OutputMeter meter;

    // A mouse-up is not guaranteed when the peer or an ancestor disappears.
    struct Monitoring final : juce::ComponentMovementWatcher, juce::AudioProcessorParameter::Listener, EditorTick::Client
    {
        Monitoring (PluginEditor&, juce::AudioProcessorParameter&);
        ~Monitoring() override;
        void componentMovedOrResized (bool, bool) override {}
        void componentPeerChanged() override;
        void componentVisibilityChanged() override;
        void parameterValueChanged (int, float) override;
        void parameterGestureChanged (int, bool) override {}
        void tick (double) override;
        void interrupt();

        PluginEditor& owner;
        juce::AudioProcessorParameter& bypass;
        std::atomic<bool> interrupted { false };
    } monitoring;
};

} // namespace eq1
