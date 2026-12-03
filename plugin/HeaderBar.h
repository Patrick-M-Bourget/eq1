#pragma once

#include "plugkit/ui/ABCompare.h"
#include "plugkit/ui/EditorTick.h"
#include "plugkit/ui/PresetBar.h"
#include "plugkit/ui/staple/controls/IconButton.h"
#include "plugkit/ui/staple/controls/TextChip.h"
#include "plugkit/ui/staple/controls/Tween.h"
#include "staple/Wordmark.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace eq1
{
using plugkit::ui::CompareSide;
using plugkit::ui::EditorTick;
using plugkit::ui::PresetBar;
using plugkit::ui::PresetNameButton;

class PluginProcessor;

// The A/B Compare button (HANDOFF.md §5.6): one plain text button reading "A/B", the side you're on
// in text1 and the other in text4, the slash in text4 at 400. The letters' colours change over dur2.
// A screen reader reads the side you're on as its value.
class CompareButton final : public staple::TextChip
{
public:
    CompareButton();

    void showSide (CompareSide side);
    // A letter's colour now, part way through a change over dur2.
    juce::Colour letterInk (CompareSide letter) const;
    int getIdealWidth() const;

    void paintButton (juce::Graphics& g, bool highlighted, bool down) override;

private:
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

    CompareSide side = CompareSide::A, previousSide = CompareSide::A;
    staple::Tween change { staple::tokens::motion::dur2Ms, 1.0f }; // from previousSide to side
};

// The window's header (HANDOFF.md §4, §5.6, §9B): the wordmark on the left; ‹, the Presets button and
// › in the centre (PresetBar); Undo, Redo, A/B Compare and Copy on the right. The side groups share
// the leftover width equally, so the Preset group stays centred in the window. Copy copies the side
// you're on to the other side, its tooltip naming the direction, and reads "Copied" for 1 s. It follows
// the side and what can be undone on the editor's tick (EditorTick).
class HeaderBar final : public juce::Component, private EditorTick::Client
{
public:
    explicit HeaderBar (PluginProcessor& processor);

    void paint (juce::Graphics& g) override;
    void resized() override;

    // The Preset browser, for the editor to place over its whole content.
    juce::Component& presetBrowser() { return presetBar.browserPanel(); }
    juce::Rectangle<int> wordmarkArea() const { return wordmark; }

    void undo();
    void redo();
    // Enables Undo and Redo by what can be undone and redone.
    void showUndoState();

private:
    void tick (double seconds) override;
    // While Copy reads "Copied", so the second it reads it for is kept to the frame.
    bool isActive() const override { return copiedUntil != 0; }
    // Follows the side, which edits, undo and restoring a session change too.
    void showSide();
    void copyToOther();
    void edited();
    int rightGroupWidth() const;

    PluginProcessor& processor;
    PresetBar presetBar;
    staple::IconButton undoButton { "Undo", staple::Icon::undo }, redoButton { "Redo", staple::Icon::redo };
    CompareButton compareButton;
    staple::TextChip copyButton { "Copy", staple::TextChip::Look::plain, staple::tokens::size::fs4 };
    int copyWidth = 0;
    juce::uint32 copiedUntil = 0; // while Copy reads "Copied": when it reads "Copy" again
    juce::Rectangle<int> wordmark;
};

} // namespace eq1
