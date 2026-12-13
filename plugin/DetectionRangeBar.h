#pragma once

#include "plugkit/ui/EditorTick.h"
#include "plugkit/ui/staple/controls/RangeBar.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>

namespace eq1
{
using plugkit::ui::EditorTick;

class PluginProcessor;
class BandEditing;
class BandPanel;

// The Free Detection Range of the Band the Band panel shows, as plugkit's range bar on the display just above the
// panel (HANDOFF.md §5.5; staple::RangeBar draws and drags it): in the Band's colour, its handles attached to the
// Band's Detection Low and High. Shown while that Band is a Dynamic Band, not Bypassed, on a Free Detection Range.
//
// The bar's own edits keep Detection Low at most Detection High / 1.25, both within 20 Hz to 20 kHz (the range bar's
// limits). Typed values and Host Automation aren't held to that: the Engine takes the limits in any order. It follows
// the Band on the editor's tick (EditorTick), and the panel as it moves.
class DetectionRangeBar final : public staple::RangeBar, private EditorTick::Client, private juce::ComponentListener
{
public:
    DetectionRangeBar (PluginProcessor& processor, BandEditing& editing, BandPanel& panel);
    ~DetectionRangeBar() override;

    // Where the display is in the parent: the bar spans its width and sits above the panel.
    void setDisplayBounds (juce::Rectangle<int> display);

private:
    void tick (double) override { update(); }
    void componentMovedOrResized (juce::Component&, bool, bool) override;
    void componentVisibilityChanged (juce::Component&) override;
    void update();

    PluginProcessor& processor;
    BandEditing& editing;
    BandPanel& panel;
    juce::Rectangle<int> display;
    int slot = 0;
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    std::unique_ptr<SliderAttachment> lowAttachment, highAttachment;
};

} // namespace eq1
