#pragma once

#include "plugkit/ui/eq/BandPanel.h"
#include "plugkit/ui/staple/controls/IconButton.h"
#include "plugkit/ui/staple/controls/SlideOutPanel.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>

namespace eq1
{
class PluginProcessor;

// The Band panel's dynamics section, between Gain and Q (HANDOFF.md §5.3): plugkit's staple::SlideOutPanel, which
// lays it out and draws it, with what eq1 wires to a Band. Its Threshold fader's level is the Metered Band's
// Detection Level and its automatic step Auto; its column holds the Detection Source toggle (External lit), the held
// Detection Audition, the Band/Free Detection Range switch, and the Attack and Release knobs with Auto at their
// centres. Each click or drag is one undo step. Detection Audition plays the Band's detection signal while it is held,
// by the mouse or by Space, and lets go on its release, a Band change or the editor closing.
class DynamicsSection final : public plugkit::ui::eq::BandDynamicsSection
{
public:
    explicit DynamicsSection (PluginProcessor& processor);
    ~DynamicsSection() override;

    // The Band Slot to edit, or 0 for none.
    void show (int slot) override;
    void setBandColour (juce::Colour colour) override;
    void releaseAudition() override;

    // The Detection Range switch: a bell and "Band", or ↔ and "Free".
    class DetectionRangeButton;

    void resized() override;

private:
    void showChoices();

    PluginProcessor& processor;
    int slot = 0;
    staple::SlideOutPanel panel;
    int meteredSlot = 0; // the Band the fader's level was last read from
    staple::IconButton detectionSource { "Detection Source", staple::Icon::detectionSource },
        audition { "Detection Audition", staple::Icon::headphones };
    std::unique_ptr<DetectionRangeButton> detectionRange;

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    std::unique_ptr<SliderAttachment> attackAttachment, releaseAttachment;
    std::unique_ptr<staple::ThresholdAttachment> thresholdAttachment;
    std::unique_ptr<juce::ParameterAttachment> detectionSourceAttachment, detectionRangeAttachment;
};

} // namespace eq1
