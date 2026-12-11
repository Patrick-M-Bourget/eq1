#pragma once

#include "plugkit/ui/FooterPopoverFrame.h"
#include "plugkit/ui/PopoverSlider.h"
#include "plugkit/ui/staple/Icons.h"
#include "plugkit/ui/staple/controls/Knob.h"
#include "plugkit/ui/staple/controls/Popover.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <optional>

namespace eq1
{
using plugkit::ui::OutputToggle;
using plugkit::ui::PopoverSlider;

class PluginProcessor;

// What the Output Pan slider reads beneath it: "Centre", else how far towards which side of its Pan
// Mode, in whole percent ("40 L", "20 S").
juce::String outputPanText (double pan, bool midSide);

// The output popover the footer's Output readout opens (HANDOFF.md §5.7): the Output Gain knob with the
// Pan Mode chip at its bottom right, the Output Pan slider with its readout, then Phase Invert, Auto Gain
// and the Output Meter's toggle. Every control but the Output Meter's is attached to its host
// parameter; Pan Mode and Output Pan are dimmed and disabled on mono tracks, where they have no effect.
// While open it follows the processor on the editor's tick; it shows the processor's state again as it
// opens (plugkit's FooterPopoverFrame).
class OutputPopover final : public plugkit::ui::FooterPopoverFrame
{
public:
    explicit OutputPopover (PluginProcessor& processor);
    ~OutputPopover() override;

    // After the Output Meter's toggle shows or hides it.
    std::function<void()> onMeterToggled;

    // What the Output Pan slider reads now.
    juce::String panReadout() const;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    // Follows the processor: the track between mono and stereo, and whether the Output Meter is
    // shown, which a restored session changes too.
    void followProcessor() override;

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;

    class PanModeChip;

    PluginProcessor& processor;
    staple::Knob outputGain;
    std::unique_ptr<PanModeChip> panMode;
    PopoverSlider outputPan { PopoverSlider::Fill::fromCentre, "Output Pan" };
    OutputToggle phaseInvert, autoGain, showMeter;

    std::unique_ptr<SliderAttachment> outputGainAttachment, outputPanAttachment;
    std::unique_ptr<ButtonAttachment> panModeAttachment, phaseInvertAttachment, autoGainAttachment;
};

} // namespace eq1
