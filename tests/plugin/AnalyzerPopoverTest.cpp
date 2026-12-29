#include "plugkit/ui/AnalyzerPopover.h"
#include "EditorHarness.h"
#include "FooterBar.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

namespace
{

const juce::KeyPress up (juce::KeyPress::upKey), down (juce::KeyPress::downKey), escape (juce::KeyPress::escapeKey),
    space (juce::KeyPress::spaceKey), returnKey (juce::KeyPress::returnKey);

struct Analyzer : harness::OpenEq1Editor
{
    eq1::FooterBar& footer = *harness::findChild<eq1::FooterBar> (*editor);
    plugkit::ui::AnalyzerButton& button = *harness::findChild<plugkit::ui::AnalyzerButton> (*editor);
    plugkit::ui::AnalyzerPopover& popover = footer.getAnalyzerPopover();

    template <typename T>
    T& titled (const juce::String& title)
    {
        auto found = findAll<T> ([&title] (T& c) { return c.getTitle() == title; });
        if (found.empty())
            FAIL ("Nothing is titled " << title);
        return *found.front();
    }

    // A left-click in the middle of component.
    static void click (juce::Component& component)
    {
        const auto centre = component.getLocalBounds().toFloat().getCentre();
        component.mouseDown (harness::mouseEvent (component, centre, juce::ModifierKeys::leftButtonModifier));
        component.mouseUp (harness::mouseEvent (component, centre, {}));
    }

    void open()
    {
        if (! popover.isOpen())
            button.onClick();
        REQUIRE (popover.isOpen());
    }

    eq1::AnalyzerSettings settings() { return processor.analyzerSettings(); }
    int undoSteps() { return processor.editHistory().undoSteps(); }
};

} // namespace

TEST_CASE ("The Analyzer button follows restored spectrum sources")
{
    Analyzer host;
    host.settle();
    CHECK (host.button.getTitle() == "Analyzer");
    CHECK (host.button.getButtonText() == "Pre + Post");
    auto settings = host.settings();
    settings.showPreEq = false;
    host.processor.setAnalyzerSettings (settings);
    host.settle (300);
    CHECK (host.button.getButtonText() == "Post");
    CHECK (host.button.getWidth() >= 92);
    CHECK (host.button.getHeight() == 28);
}

TEST_CASE ("The Analyzer button opens its popover above it, left-aligned to it, and a second click, Escape or a click outside closes it")
{
    Analyzer host;
    CHECK_FALSE (host.popover.isOpen());
    host.open();
    host.settleAnimations(); // popped in
    CHECK (host.popover.getCardBounds().getWidth() == 260);
    const auto card = host.editor->getLocalArea (&host.popover, host.popover.getCardBounds());
    const auto anchor = host.editor->getLocalArea (&host.button, host.button.getLocalBounds());
    CHECK (card.getBottom() < anchor.getY());
    CHECK (card.getX() == anchor.getX());
    CHECK (host.button.isOpen());
    for (int x : { 2, host.button.getWidth() / 2, host.button.getWidth() - 3 })
        CHECK (host.footer.getComponentAt (host.button.getX() + x, host.button.getBounds().getCentreY()) == &host.button);

    host.editor->setSize (960, 600);
    host.settleAnimations();
    const auto resized = host.editor->getLocalArea (&host.popover, host.popover.getCardBounds());
    const auto moved = host.editor->getLocalArea (&host.button, host.button.getLocalBounds());
    CHECK (resized.getX() == moved.getX());
    CHECK (resized.getBottom() < moved.getY());

    host.button.onClick();
    CHECK_FALSE (host.button.isOpen());
    CHECK_FALSE (host.popover.isOpen());

    // Opened by a click, it leaves focus on the display, where Escape closes it.
    host.display.grabKeyboardFocus();
    host.open();
    CHECK (host.display.hasKeyboardFocus (false));
    CHECK (host.press (escape));
    CHECK_FALSE (host.popover.isOpen());
    CHECK (host.display.hasKeyboardFocus (false));

    host.open();
    host.popover.mouseDown (harness::mouseEvent (host.display, { 20.0f, 20.0f }, juce::ModifierKeys::leftButtonModifier));
    CHECK_FALSE (host.popover.isOpen());
    host.open();
}

TEST_CASE ("The Analyzer popover's card is the prototype's 260 x 227 px, within 1 px")
{
    Analyzer host;
    const auto card = host.popover.getCardBounds();
    CHECK (card.getWidth() == 260);
    CHECK (card.getHeight() >= 226);
    CHECK (card.getHeight() <= 228);
}

TEST_CASE ("Pre, Post, Sidechain and Peak Hold each toggle their setting, and the button follows the selected sources")
{
    Analyzer host;
    host.open();
    const int steps = host.undoSteps();
    const auto toggle = [&host] (const char* title) {
        auto& b = host.titled<juce::Button> (title);
        b.grabKeyboardFocus();
        REQUIRE (b.hasKeyboardFocus (false));
        CHECK (host.press (returnKey));
    };

    toggle ("Analyzer Pre-EQ");
    CHECK_FALSE (host.settings().showPreEq);
    CHECK (host.button.getButtonText() == "Post");
    toggle ("Analyzer Post-EQ");
    CHECK_FALSE (host.settings().showPostEq);
    CHECK (host.button.getButtonText() == "Off");
    toggle ("Analyzer Pre-EQ");
    CHECK (host.settings().showPreEq);
    CHECK (host.button.getButtonText() == "Pre");

    CHECK_FALSE (host.settings().showSidechain);
    toggle ("Analyzer Sidechain");
    CHECK (host.settings().showSidechain);
    CHECK (host.button.getButtonText() == "Pre + SC");
    toggle ("Analyzer Pre-EQ");
    CHECK (host.button.getButtonText() == "Sidechain");
    CHECK (host.titled<juce::Button> ("Analyzer Sidechain").getToggleState());

    CHECK (host.settings().peakHold);
    toggle ("Analyzer Peak Hold");
    CHECK_FALSE (host.settings().peakHold);
    // Space too.
    host.titled<juce::Button> ("Analyzer Peak Hold").grabKeyboardFocus();
    host.press (space);
    CHECK (host.settings().peakHold);

    CHECK (host.undoSteps() == steps);
}

TEST_CASE ("A click on Range, Resolution or Speed moves it to the next value in the code's list, wrapping; up steps to the larger value")
{
    Analyzer host;
    host.open();
    const int steps = host.undoSteps();

    auto& range = host.titled<juce::ComboBox> ("Analyzer Range");
    CHECK (range.getText() == "90 dB");
    Analyzer::click (range);
    CHECK (host.settings().rangeDb == 120);
    CHECK (range.getText() == "120 dB");
    Analyzer::click (range);
    CHECK (host.settings().rangeDb == 60);
    Analyzer::click (range);
    CHECK (host.settings().rangeDb == 90);

    auto& resolution = host.titled<juce::ComboBox> ("Analyzer Resolution");
    std::vector<juce::String> seen;
    for (int i = 0; i < 4; ++i)
    {
        Analyzer::click (resolution);
        seen.push_back (resolution.getText());
    }
    CHECK (seen == std::vector<juce::String> { "High", "Maximum", "Low", "Medium" });
    CHECK (host.settings().resolution == eq1::AnalyzerResolution::medium);

    auto& speed = host.titled<juce::ComboBox> ("Analyzer Speed");
    seen.clear();
    for (int i = 0; i < 5; ++i)
    {
        Analyzer::click (speed);
        seen.push_back (speed.getText());
    }
    CHECK (seen == std::vector<juce::String> { "Fast", "Very Fast", "Very Slow", "Slow", "Medium" });
    Analyzer::click (speed);
    CHECK (host.settings().speed == eq1::AnalyzerSpeed::fast);

    // Space and Return move it on too; the arrows step it without wrapping, up to the faster.
    speed.grabKeyboardFocus();
    REQUIRE (speed.hasKeyboardFocus (false));
    CHECK (host.press (space));
    CHECK (host.settings().speed == eq1::AnalyzerSpeed::veryFast);
    CHECK (host.press (returnKey));
    CHECK (host.settings().speed == eq1::AnalyzerSpeed::verySlow);
    CHECK (host.press (down));
    CHECK (host.settings().speed == eq1::AnalyzerSpeed::verySlow);
    CHECK (host.press (up));
    CHECK (host.settings().speed == eq1::AnalyzerSpeed::slow);

    // Up to the larger value on Range and Resolution too.
    for (const juce::String title : { "Analyzer Range", "Analyzer Resolution" })
    {
        CAPTURE (title);
        auto& row = host.titled<juce::ComboBox> (title);
        row.grabKeyboardFocus();
        REQUIRE (row.hasKeyboardFocus (false));
        for (int i = 0; i < 4; ++i)
            host.press (down);
        const juce::String lowest = title == "Analyzer Range" ? "60 dB" : "Low";
        CHECK (row.getText() == lowest);
        CHECK (host.press (up));
        CHECK (row.getText() == (title == "Analyzer Range" ? "90 dB" : "Medium"));
    }
    CHECK (host.settings().rangeDb == 90);
    CHECK (host.settings().resolution == eq1::AnalyzerResolution::medium);

    CHECK (host.undoSteps() == steps);
}

TEST_CASE ("Analyzer Tilt cycles Off, 3, 4.5 and 6 dB/oct, a value in between going to the next listed one above")
{
    CHECK (plugkit::ui::nextAnalyzerTilt (0.0) == 3.0);
    CHECK (plugkit::ui::nextAnalyzerTilt (3.0) == 4.5);
    CHECK (plugkit::ui::nextAnalyzerTilt (4.5) == 6.0);
    CHECK (plugkit::ui::nextAnalyzerTilt (6.0) == 0.0);
    CHECK (plugkit::ui::nextAnalyzerTilt (0.5) == 3.0);
    CHECK (plugkit::ui::nextAnalyzerTilt (3.5) == 4.5);
    CHECK (plugkit::ui::nextAnalyzerTilt (5.5) == 6.0);

    Analyzer host;
    host.open();
    const int steps = host.undoSteps();
    auto& tilt = host.titled<juce::ComboBox> ("Analyzer Tilt");
    CHECK (tilt.getText() == "4.5 dB/oct");
    std::vector<juce::String> seen;
    for (int i = 0; i < 4; ++i)
    {
        Analyzer::click (tilt);
        seen.push_back (tilt.getText());
    }
    CHECK (seen == std::vector<juce::String> { "6 dB/oct", "Off", "3 dB/oct", "4.5 dB/oct" });
    CHECK (host.settings().tiltDbPerOctave == 4.5);

    // The arrows step it by 0.5 dB/oct within 0 to 6, up raising it.
    tilt.grabKeyboardFocus();
    REQUIRE (tilt.hasKeyboardFocus (false));
    CHECK (host.press (up));
    CHECK (host.settings().tiltDbPerOctave == 5.0);
    CHECK (tilt.getText() == "5 dB/oct");
    CHECK (host.press (down));
    CHECK (host.press (down));
    CHECK (host.settings().tiltDbPerOctave == 4.0);
    Analyzer::click (tilt);
    CHECK (host.settings().tiltDbPerOctave == 4.5);
    for (int i = 0; i < 12; ++i)
        host.press (up);
    CHECK (host.settings().tiltDbPerOctave == 6.0);
    for (int i = 0; i < 14; ++i)
        host.press (down);
    CHECK (host.settings().tiltDbPerOctave == 0.0);
    CHECK (tilt.getText() == "Off");
    host.press (up);
    CHECK (host.settings().tiltDbPerOctave == 0.5);
    CHECK (tilt.getText() == "0.5 dB/oct");

    CHECK (host.undoSteps() == steps);
}

TEST_CASE ("The popover shows settings restored with the session, and the session keeps what it sets")
{
    Analyzer host;
    host.open();
    Analyzer::click (host.titled<juce::ComboBox> ("Analyzer Range"));
    juce::MemoryBlock state;
    host.processor.getStateInformation (state);

    {
        eq1::PluginProcessor restored;
        restored.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
        CHECK (restored.analyzerSettings().rangeDb == 120);
    }

    // As a host restores a session into an open editor.
    host.processor.setAnalyzerSettings ({ .showPreEq = false,
                                          .showPostEq = true,
                                          .showSidechain = true,
                                          .rangeDb = 60,
                                          .speed = eq1::AnalyzerSpeed::slow,
                                          .resolution = eq1::AnalyzerResolution::maximum,
                                          .tiltDbPerOctave = 3.0,
                                          .peakHold = false });
    host.button.onClick();
    CHECK_FALSE (host.popover.isOpen());
    host.open();
    CHECK (host.titled<juce::ComboBox> ("Analyzer Range").getText() == "60 dB");
    CHECK (host.titled<juce::ComboBox> ("Analyzer Speed").getText() == "Slow");
    CHECK (host.titled<juce::ComboBox> ("Analyzer Resolution").getText() == "Maximum");
    CHECK (host.titled<juce::ComboBox> ("Analyzer Tilt").getText() == "3 dB/oct");
    CHECK_FALSE (host.titled<juce::Button> ("Analyzer Pre-EQ").getToggleState());
    CHECK (host.titled<juce::Button> ("Analyzer Post-EQ").getToggleState());
    CHECK (host.titled<juce::Button> ("Analyzer Sidechain").getToggleState());
    CHECK_FALSE (host.titled<juce::Button> ("Analyzer Peak Hold").getToggleState());
    host.settle (300);
    CHECK (host.button.getButtonText() == "Post + SC");
}

TEST_CASE ("Analyzer restores all settings")
{
    const bool post = GENERATE (false, true);
    CAPTURE (post);

    juce::MemoryBlock state;
    {
        Analyzer sender;
        sender.processor.setAnalyzerSettings ({ .showPreEq = false,
                                                .showPostEq = post,
                                                .showSidechain = true,
                                                .rangeDb = 60,
                                                .speed = eq1::AnalyzerSpeed::slow,
                                                .resolution = eq1::AnalyzerResolution::maximum,
                                                .tiltDbPerOctave = 3.0,
                                                .peakHold = false });
        sender.processor.getStateInformation (state);
    } // the sender is destroyed after saving

    Analyzer restored;
    restored.processor.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    restored.settle();
    restored.open();

    const auto restoredSettings = restored.settings();
    CHECK_FALSE (restoredSettings.showPreEq);
    CHECK (restoredSettings.showPostEq == post);
    CHECK (restoredSettings.showSidechain);
    CHECK (restoredSettings.rangeDb == 60);
    CHECK (restoredSettings.speed == eq1::AnalyzerSpeed::slow);
    CHECK (restoredSettings.resolution == eq1::AnalyzerResolution::maximum);
    CHECK (restoredSettings.tiltDbPerOctave == 3.0);
    CHECK_FALSE (restoredSettings.peakHold);

    CHECK_FALSE (restored.titled<juce::Button> ("Analyzer Pre-EQ").getToggleState());
    CHECK (restored.titled<juce::Button> ("Analyzer Post-EQ").getToggleState() == post);
    CHECK (restored.titled<juce::Button> ("Analyzer Sidechain").getToggleState());
    CHECK_FALSE (restored.titled<juce::Button> ("Analyzer Peak Hold").getToggleState());
    CHECK (restored.titled<juce::ComboBox> ("Analyzer Range").getText() == "60 dB");
    CHECK (restored.titled<juce::ComboBox> ("Analyzer Speed").getText() == "Slow");
    CHECK (restored.titled<juce::ComboBox> ("Analyzer Resolution").getText() == "Maximum");
    CHECK (restored.titled<juce::ComboBox> ("Analyzer Tilt").getText() == "3 dB/oct");
    restored.settle (300);
    CHECK (restored.button.getButtonText() == (post ? "Post + SC" : "Sidechain"));
}

// Renders the Analyzer popover for checking by hand against the prototype (harness::writeSnapshot):
// analyzer, the window's bottom left at 2x with the popover open.
TEST_CASE ("Analyzer popover snapshot", "[.screens]")
{
    Analyzer host;
    host.settle (300);
    host.open();
    host.settleAnimations (300);
    const auto area = host.editor->getLocalBounds().removeFromBottom (340).removeFromLeft (520);
    harness::writeSnapshot (*host.editor, "analyzer", area);
}
