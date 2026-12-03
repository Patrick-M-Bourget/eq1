#pragma once

#include "AnalyzerPopover.h"
#include "OutputPopover.h"
#include "Parameters.h"
#include "plugkit/ui/EditorTick.h"
#include "plugkit/ui/KeyboardSlider.h"
#include "plugkit/ui/staple/controls/IconButton.h"
#include "plugkit/ui/staple/controls/TextChip.h"
#include "plugkit/ui/staple/controls/Tween.h"

#include "eq1/Settings.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>
#include <optional>

namespace eq1
{
using plugkit::ui::EditorTick;

using plugkit::ui::KeyboardSlider;

class PluginProcessor;

// What the Output readout shows: a level in dB to one decimal, signed, or "-inf dB" at Output Gain's
// silent bottom.
juce::String outputReadoutText (double db);

// The footer's Gain Scale readout (HANDOFF.md §5.7): its value as text ("100%"). A vertical drag moves
// it 1% per pixel (0.25% with Shift) in whole percent, as one gesture; the up and down keys step it by
// 5% (1% with Shift); a double-click sets 100%, as one gesture.
class GainScaleReadout final : public KeyboardSlider
{
public:
    GainScaleReadout();

    // Drawn in text4 while Global Bypass leaves it unapplied.
    void setNotApplied (bool notApplied);
    bool isNotApplied() const { return notApplied; }
    // What it shows: "100%".
    juce::String text() const;

    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;
    void mouseDoubleClick (const juce::MouseEvent&) override {}

private:
    double valueDraggedBy (double from, float pixels, bool fine) override;
    bool notApplied = false;
};

// The footer's Output readout: Output Gain plus Auto Gain's estimate while Auto Gain is on. A vertical
// drag moves Output Gain as the output popover's knob does (the whole range over 200 px, 800 px with
// Shift), as one gesture; the up and down keys step it as that knob's do; a double-click sets 0 dB,
// as one gesture, and leaves open the popover its first click opened. A click without a drag, or
// Return, opens and closes the output popover; fill2 behind it while that is open. The value moves
// through outputGain(), which the footer attaches to Output Gain: a KeyboardSlider that is never shown,
// whose drags and keys the chip passes on.
class OutputReadout final : public staple::TextChip
{
public:
    OutputReadout();

    void setNotApplied (bool notApplied);
    bool isNotApplied() const { return notApplied; }
    void setOpen (bool open);
    KeyboardSlider& outputGain() { return gain; }

    void paintButton (juce::Graphics& g, bool highlighted, bool down) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;
    bool keyPressed (const juce::KeyPress& key) override;
    bool keyStateChanged (bool isKeyDown) override;
    void focusLost (FocusChangeType cause) override;

private:
    class Gain final : public KeyboardSlider
    {
    public:
        Gain();
        using KeyboardSlider::continueMouseDrag;
        using KeyboardSlider::endMouseDrag;
        using KeyboardSlider::isMouseDragging;
        using KeyboardSlider::startMouseDrag;

    private:
        double valueDraggedBy (double from, float pixels, bool fine) override;
    };
    Gain gain;
    bool notApplied = false, open = false;
};

// The footer's UI Scale menu: an icon that opens a menu titled "UI Scale" of the five UI Scales, the
// current one ticked.
class UiScaleMenu final : public staple::IconButton
{
public:
    UiScaleMenu();

    juce::PopupMenu menu() const;
    // As a pick in the menu: shows it and reports it.
    void pick (int percent);
    void show (int percent) { shown = percent; }
    int shownPercent() const { return shown; }

    std::function<void (int)> onPicked;

private:
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;
    int shown = 100;
};

// The window's footer (HANDOFF.md §4, §5.7, §5.12): from the left, Global Bypass (with "Bypassed"
// beside it while on) and the Analyzer button; at the right, the Gain Scale and Output readouts and the
// UI Scale menu. Under Global Bypass the readouts are drawn in text4, not applied. Output opens the
// output popover; the Analyzer button, which reads the sources the Analyzer shows, opens the Analyzer
// popover. It follows Global Bypass, the Output readout's level and the Analyzer's sources on the
// editor's tick (EditorTick).
class FooterBar final : public juce::Component, private EditorTick::Client
{
public:
    explicit FooterBar (PluginProcessor& processor);
    ~FooterBar() override;

    void paint (juce::Graphics& g) override;
    void resized() override;

    // After a UI Scale is picked, with its percent.
    std::function<void (int)> onUiScalePicked;
    // After the Output Meter's toggle shows or hides it.
    std::function<void()> onMeterToggled;
    // The UI Scale as the processor holds it.
    void showUiScale (int percent);

    // Toggles Global Bypass as a click on its button does (Cmd/Ctrl+B).
    void toggleGlobalBypass();
    bool isBypassedLabelShown() const { return bypassedShown; }

    OutputPopover& getOutputPopover() { return outputPopover; }
    AnalyzerPopover& getAnalyzerPopover() { return analyzerPopover; }

private:
    void tick (double seconds) override;
    void showAnalyzerSources();
    void showBypass();
    void showOutputLevel();

    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;

    PluginProcessor& processor;
    staple::IconButton globalBypass { "Global Bypass", staple::Icon::power };
    juce::Label analyzerLabel;
    AnalyzerButton analyzer;
    GainScaleReadout gainScale;
    OutputReadout output;
    UiScaleMenu uiScale;
    std::unique_ptr<SliderAttachment> gainScaleAttachment, outputGainAttachment;
    std::unique_ptr<ButtonAttachment> globalBypassAttachment;
    bool bypassedShown = false;
    staple::Tween bypassedFade { staple::tokens::motion::dur2Ms, 0.0f }; // "Bypassed" fading in
    // Auto Gain's estimate, and the inputs it was worked out for (autoGainInputs).
    Settings estimatedFor;
    double estimateDb = 0.0;
    bool estimated = false;

    // Hidden children of the footer while closed.
    AnalyzerPopover analyzerPopover;
    OutputPopover outputPopover;
};

} // namespace eq1
