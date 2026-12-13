#pragma once

#include "plugkit/ui/staple/controls/IconButton.h"
#include "plugkit/ui/staple/controls/Knob.h"
#include "plugkit/ui/staple/controls/SlideOutPanel.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>
#include <optional>

namespace eq1
{
class PluginProcessor;

// The Band panel's dynamics section, between Gain and Q (HANDOFF.md §5.3): the Threshold fader (plugkit's
// staple::ThresholdFader, its level the Metered Band's Detection Level and its automatic step Auto) at its left, and a column with the Detection Source toggle (External lit), the held Detection Audition, the
// Band/Free Detection Range switch, and the Attack and Release knobs with Auto at their centres. Each
// click or drag is one undo step. Detection Audition plays the Band's detection signal while it is held,
// by the mouse or by Space, and lets go on its release, a Band change or the editor closing.
class DynamicsSection final : public juce::Component
{
public:
    explicit DynamicsSection (PluginProcessor& processor);
    ~DynamicsSection() override;

    // The Band Slot to edit, or 0 for none.
    void show (int slot);
    void setBandColour (juce::Colour colour);
    void releaseAudition();

    // The Detection Range switch: a bell and "Band", or ↔ and "Free".
    class DetectionRangeButton;

    void paint (juce::Graphics& g) override;
    void resized() override;

private:
    void showThreshold();
    void storeThreshold();
    void showChoices();

    PluginProcessor& processor;
    int slot = 0;
    staple::ThresholdFader threshold;
    int meteredSlot = 0; // the Band the fader's level was last read from
    staple::IconButton detectionSource { "Detection Source", staple::Icon::detectionSource },
        audition { "Detection Audition", staple::Icon::headphones };
    std::unique_ptr<DetectionRangeButton> detectionRange;
    staple::Knob attack, release;
    juce::Label attackLabel, releaseLabel;
    bool thresholdDragging = false;

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    std::unique_ptr<SliderAttachment> attackAttachment, releaseAttachment;
    std::unique_ptr<juce::ParameterAttachment> thresholdAttachment, thresholdAutoAttachment, detectionSourceAttachment, detectionRangeAttachment;
};

} // namespace eq1
