#pragma once

#include "plugkit/ui/AnalyzerPopover.h"
#include "plugkit/ui/OutputPopover.h"
#include "Parameters.h"
#include "plugkit/ui/EditorTick.h"
#include "plugkit/ui/PluginFooter.h"
#include "plugkit/ui/FooterReadout.h"
#include "plugkit/ui/OutputReadout.h"
#include "plugkit/ui/UiScaleMenu.h"
#include "plugkit/ui/staple/controls/TextChip.h"

#include "eq1/Settings.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>
#include <optional>

namespace eq1
{
using plugkit::ui::AnalyzerButton;
using plugkit::ui::AnalyzerPopover;
using plugkit::ui::EditorTick;

using plugkit::ui::KeyboardSlider;
using plugkit::ui::OutputPopover;
using plugkit::ui::OutputReadout;
using plugkit::ui::UiScaleMenu;

class PluginProcessor;

// What the Output readout shows: a level in dB to one decimal, signed, or "-inf dB" at Output Gain's
// silent bottom (plugkit's outputReadoutText).
inline juce::String outputReadoutText (double db) { return plugkit::ui::outputReadoutText (db, parameters::outputGainSilentDb); }

using plugkit::ui::GainScaleReadout;

// The window's footer (HANDOFF.md §4, §5.7, §5.12): from the left, the Analyzer button; at the right, the Gain Scale and Output readouts and the
// UI Scale menu. Under Global Bypass the readouts are drawn in text4, not applied. Output opens the
// output popover; the Analyzer button, which reads the sources the Analyzer shows, opens the Analyzer
// popover. It follows Global Bypass, the Output readout's level and the Analyzer's sources on the
// editor's tick (EditorTick).
class FooterBar final : public plugkit::ui::PluginFooter
{
public:
    explicit FooterBar (PluginProcessor& processor);
    ~FooterBar() override;

    // After a UI Scale is picked, with its percent.
    std::function<void (int)> onUiScalePicked;
    // After the Output Meter's toggle shows or hides it.
    std::function<void()> onMeterToggled;


    OutputPopover& getOutputPopover() { return outputPopover(); }
    AnalyzerPopover& getAnalyzerPopover() { return analyzerPopover; }

private:
    bool tickItems (const Reading& reading) override;
    void showAnalyzerSources();

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;

    PluginProcessor& processor;
    juce::Label analyzerLabel;
    AnalyzerButton analyzer;
    GainScaleReadout gainScale;
    std::unique_ptr<SliderAttachment> gainScaleAttachment;
    AnalyzerPopover analyzerPopover;
};

} // namespace eq1
