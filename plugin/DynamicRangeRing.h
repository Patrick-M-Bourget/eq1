#pragma once

#include "Parameters.h"
#include "plugkit/ui/staple/controls/RangeRing.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <memory>

namespace eq1
{
class PluginProcessor;

// Dynamic Range as plugkit's range ring around the Gain knob (HANDOFF.md §4 "Dynamic Range ring"; staple::RangeRing
// draws it and takes its drags and keys): the range from Gain to Gain + Dynamic Range, faint under Dynamics Bypass, and
// the Live Gain's movement over it. A slider titled "Band <n> Dynamic Range" for the keyboard and screen readers,
// attached to the shown Band's Dynamic Range, whose parameters it resolves once when the Band is shown.
class DynamicRangeRing final : public staple::RangeRing
{
public:
    DynamicRangeRing (PluginProcessor& processor, staple::Knob& gain);

    // The Band Slot whose Dynamic Range it sets, or 0 for none.
    void show (int slot);

private:
    // The Live Gain as the ring draws it: its movement from the heard Gain, unscaled by Gain Scale, from the stored
    // Gain; none under Dynamics Bypass, Bypass or Global Bypass, before any audio, or while it barely moves.
    std::optional<double> liveGain() const;

    PluginProcessor& processor;
    int slot = 0;
    const parameters::SlotValues* band = nullptr; // the Band's parameters, while a Band is shown
    const parameters::OutputValues& output;       // Gain Scale and Global Bypass
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

} // namespace eq1
