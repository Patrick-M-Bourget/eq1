#include "plugkit/ui/AnalyzerPopover.h"
#include "EditorHarness.h"
#include "FooterBar.h"
#include "plugkit/ui/HeaderBar.h"
#include "plugkit/ui/OutputPopover.h"
#include "plugkit/ui/OutputMeter.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/controls/ParameterRing.h"

#include "eq1/Response.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

using Catch::Matchers::WithinAbs;

namespace
{

const juce::KeyPress up (juce::KeyPress::upKey), down (juce::KeyPress::downKey), left (juce::KeyPress::leftKey),
    right (juce::KeyPress::rightKey), escape (juce::KeyPress::escapeKey);

struct Footer : harness::OpenEq1Editor
{
    eq1::FooterBar& footer = *harness::findChild<eq1::FooterBar> (*editor);
    eq1::GainScaleReadout& gainScale = *harness::findChild<eq1::GainScaleReadout> (*editor);
    plugkit::ui::OutputReadout& output = *harness::findChild<plugkit::ui::OutputReadout> (*editor);
    plugkit::ui::OutputPopover& popover = footer.getOutputPopover();

    template <typename T>
    T& titled (const juce::String& title)
    {
        auto found = findAll<T> ([&title] (T& c) { return c.getTitle() == title; });
        if (found.empty())
            FAIL ("Nothing is titled " << title);
        return *found.front();
    }

    // A press on component, a drag up by pixels and a release, with Shift held or not.
    void dragUp (juce::Component& component, float pixels, bool shift)
    {
        const juce::Point<float> from { 10.0f, 10.0f }, to { 10.0f, 10.0f - pixels };
        const auto mods = juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier | (shift ? juce::ModifierKeys::shiftModifier : 0));
        component.mouseDown (harness::mouseEvent (component, from, mods, from));
        component.mouseDrag (harness::mouseEvent (component, to, mods, from));
        component.mouseUp (harness::mouseEvent (component, to, mods.withoutMouseButtons(), from));
    }

    void doubleClick (juce::Component& component, juce::Point<float> at = { 10.0f, 10.0f })
    {
        const juce::ModifierKeys leftButton (juce::ModifierKeys::leftButtonModifier);
        component.mouseDown (harness::mouseEvent (component, at, leftButton, at, 2));
        component.mouseUp (harness::mouseEvent (component, at, {}, at, 2));
        component.mouseDoubleClick (harness::mouseEvent (component, at, {}, at, 2));
    }

    void openPopover()
    {
        output.onClick();
        REQUIRE (popover.isOpen());
    }

    int undoSteps() { return processor.editHistory().undoSteps(); }
};

} // namespace

TEST_CASE ("Cmd/Ctrl+B toggles Global Bypass as a click does, leaving every Band's Bypass and Dynamics Bypass alone")
{
    Footer host;
    host.addBand (1, 1000.0f, 3.0f);
    host.addBand (2, 200.0f, -3.0f);
    host.set (2, "bypass", 1.0f);
    host.set (1, "dynamics_bypass", 1.0f);
    host.settle();
    host.display.grabKeyboardFocus();
    const int steps = host.undoSteps();
    CHECK_FALSE (harness::findChild<plugkit::ui::HeaderBar> (*host.editor)->globalBypass().isBypassed());
    CHECK_FALSE (host.gainScale.isNotApplied());
    CHECK_FALSE (host.output.isNotApplied());

    CHECK (host.press (juce::KeyPress ('b', juce::ModifierKeys::commandModifier, 0)));
    CHECK (host.value ("global_bypass") == 1.0f);
    CHECK (host.undoSteps() == steps + 1);
    CHECK (host.titled<staple::IconButton> ("Global Bypass").getToggleState());
    CHECK (host.value (1, "bypass") == 0.0f);
    CHECK (host.value (2, "bypass") == 1.0f);
    CHECK (host.value (1, "dynamics_bypass") == 1.0f);
    host.settle();
    CHECK (harness::findChild<plugkit::ui::HeaderBar> (*host.editor)->globalBypass().isBypassed());
    CHECK (host.gainScale.isNotApplied());
    CHECK (host.output.isNotApplied());

    CHECK (host.press (juce::KeyPress ('b', juce::ModifierKeys::commandModifier, 0)));
    CHECK (host.value ("global_bypass") == 0.0f);
    CHECK (host.undoSteps() == steps + 2);
    host.settle();
    CHECK_FALSE (harness::findChild<plugkit::ui::HeaderBar> (*host.editor)->globalBypass().isBypassed());
    CHECK_FALSE (host.output.isNotApplied());

    // And a click does the same.
    host.titled<staple::IconButton> ("Global Bypass").setToggleState (true, juce::sendNotificationSync);
    CHECK (host.value ("global_bypass") == 1.0f);
    CHECK (host.undoSteps() == steps + 3);
}

TEST_CASE ("The Gain Scale readout steps 5% on up and down, 1% with Shift, each press or held key one undo step")
{
    Footer host;
    CHECK (host.gainScale.getTitle() == "Gain Scale");
    // What it does is in the help strip, not a Tooltip.
    CHECK (host.gainScale.getTooltip().isEmpty());
    CHECK (staple::helpAt (&host.gainScale).text.contains ("Gain"));
    host.gainScale.grabKeyboardFocus();
    REQUIRE (host.gainScale.hasKeyboardFocus (false));
    const int steps = host.undoSteps();
    CHECK (host.press (up));
    CHECK_THAT (host.value ("gain_scale"), WithinAbs (105.0, 1.0e-3));
    CHECK (host.press (harness::withShift (down)));
    CHECK_THAT (host.value ("gain_scale"), WithinAbs (104.0, 1.0e-3));
    CHECK (host.undoSteps() == steps + 2);
    host.hold (down);
    host.hold (down);
    host.hold (down);
    host.release();
    CHECK_THAT (host.value ("gain_scale"), WithinAbs (89.0, 1.0e-3));
    CHECK (host.undoSteps() == steps + 3);
}

TEST_CASE ("The Gain Scale readout drags 1% per pixel, 0.25% with Shift, and a double-click sets 100%, each one undo step")
{
    Footer host;
    const int steps = host.undoSteps();
    host.dragUp (host.gainScale, 30.0f, false);
    CHECK_THAT (host.value ("gain_scale"), WithinAbs (130.0, 1.0e-3));
    CHECK (host.undoSteps() == steps + 1);
    host.dragUp (host.gainScale, -40.0f, true);
    CHECK_THAT (host.value ("gain_scale"), WithinAbs (120.0, 1.0e-3));
    CHECK (host.undoSteps() == steps + 2);
    host.settle();
    CHECK (host.gainScale.text() == "120%");

    host.doubleClick (host.gainScale);
    CHECK_THAT (host.value ("gain_scale"), WithinAbs (100.0, 1.0e-3));
    CHECK (host.undoSteps() == steps + 3);
}

TEST_CASE ("A double-click's second press resets the Gain Scale readout and drags on from there, one undo step")
{
    Footer host;
    host.set ("gain_scale", 50.0f);
    // On the readout, a vertical drag is 1% per pixel.
    const juce::Point<float> at { 10.0f, 7.0f };
    const auto to = at.translated (0.0f, -10.0f);
    const juce::ModifierKeys leftButton (juce::ModifierKeys::leftButtonModifier);
    juce::Component& target = host.gainScale;

    target.mouseDown (harness::mouseEvent (target, at, leftButton, at));
    target.mouseUp (harness::mouseEvent (target, at, {}, at));
    const int steps = host.undoSteps();
    // As JUCE sends them: the double-click comes after the second release.
    target.mouseDown (harness::mouseEvent (target, at, leftButton, at, 2));
    target.mouseDrag (harness::mouseEvent (target, to, leftButton, at, 2));
    target.mouseUp (harness::mouseEvent (target, to, {}, at, 2));
    target.mouseDoubleClick (harness::mouseEvent (target, to, {}, at, 2));
    CHECK_THAT (host.value ("gain_scale"), WithinAbs (110.0, 1.0e-3));
    CHECK (host.undoSteps() == steps + 1);
}

TEST_CASE ("Output Pan is the ring on the Output Gain knob: dragging its lane pans, a double-click there centres it, each one undo step")
{
    Footer host;
    harness::useLayout (host.processor, juce::AudioChannelSet::stereo());
    host.openPopover();
    host.settle();
    auto* ring = host.popover.outputPanRing();
    REQUIRE (ring != nullptr);
    CHECK (ring->getTitle() == "Output Pan");
    CHECK (ring->getFill() == staple::ParameterRing::Fill::fromCentre);
    auto& gain = host.titled<staple::Knob> ("Output Gain");
    // The lane at 12 o'clock, in the knob's coordinates.
    const auto centre = gain.getFaceCentre();
    const juce::Point<float> lane { centre.x, centre.y - gain.getFaceRadius() - staple::ParameterRing::offset };
    REQUIRE (gain.isOnRing (lane));
    const juce::ModifierKeys leftButton (juce::ModifierKeys::leftButtonModifier);
    const int steps = host.undoSteps();

    // A quarter of dragPixels up: a quarter of Output Pan's range, -100 to +100, towards R.
    const auto to = lane.translated (0.0f, -staple::tokens::knob::dragPixels / 4.0f);
    gain.mouseDown (harness::mouseEvent (gain, lane, leftButton, lane));
    gain.mouseDrag (harness::mouseEvent (gain, to, leftButton, lane));
    gain.mouseUp (harness::mouseEvent (gain, to, {}, lane));
    CHECK_THAT (host.value ("output_pan"), WithinAbs (50.0, 0.5));
    CHECK_THAT (host.value ("output_gain"), WithinAbs (0.0, 1.0e-3));
    CHECK (host.undoSteps() == steps + 1);
    CHECK (host.popover.panReadout() == "50 R");
    CHECK (ring->ringValue() == "50 R");

    host.doubleClick (gain, lane);
    CHECK_THAT (host.value ("output_pan"), WithinAbs (0.0, 1.0e-3));
    CHECK (host.undoSteps() == steps + 2);
}

TEST_CASE ("Global Bypass in the header and UI Scale in the footer draw 14 px icons")
{
    Footer host;
    for (const juce::String title : { "Global Bypass", "UI Scale" })
    {
        CAPTURE (title);
        CHECK (host.titled<staple::IconButton> (title).getIconSide() == 14.0f);
    }
}

TEST_CASE ("The Output readout shows Output Gain, plus Auto Gain's estimate while Auto Gain is on")
{
    Footer host;
    host.settle();
    CHECK (host.output.getButtonText() == "+0.0 dB");
    CHECK (host.output.getTitle() == "Output");
    host.set ("output_gain", -6.0f);
    host.settle();
    CHECK (host.output.getButtonText() == juce::String::charToString (0x2212) + "6.0 dB");
    host.set ("output_gain", eq1::parameters::outputGainSilentDb);
    host.settle();
    CHECK (host.output.getButtonText() == juce::String::charToString (0x2212) + "inf dB");

    // A Bell at 1 kHz, +12 dB: Auto Gain turns it down.
    host.set ("output_gain", 3.0f);
    host.addBand (1, 1000.0f, 12.0f);
    host.settle();
    CHECK (host.output.getButtonText() == "+3.0 dB");
    host.set ("auto_gain", 1.0f);
    host.settle();
    eq1::Settings settings;
    settings.bands[0] = { .inUse = true, .frequency = 1000.0, .gain = 12.0 };
    const double estimate = eq1::autoGainDb (settings, 48000.0);
    REQUIRE (estimate < -1.0);
    CHECK (host.output.getButtonText() == eq1::outputReadoutText (3.0 + estimate));
    CHECK (eq1::outputReadoutText (-1.84) == juce::String::charToString (0x2212) + "1.8 dB");
    CHECK (eq1::outputReadoutText (0.0) == "+0.0 dB");
    CHECK (eq1::outputReadoutText (2.25) == "+2.3 dB");
}

TEST_CASE ("A vertical drag on the Output readout moves Output Gain as the popover's knob does, one undo step, without opening the popover")
{
    Footer host;
    const int steps = host.undoSteps();
    // The whole range over 200 px, so 20 px up from the centre's 0 dB is 60% of it: +8.2 dB on the skewed range.
    host.dragUp (host.output, 20.0f, false);
    CHECK_THAT (host.value ("output_gain"), WithinAbs (8.2136, 1.0e-3));
    CHECK (host.undoSteps() == steps + 1);
    CHECK_FALSE (host.popover.isOpen());
    // The readout follows at once, not at the next tick.
    CHECK (host.output.getButtonText() == "+8.2 dB");

    // With Shift, the whole range over 800 px: 20 px down from 0 dB is 47.5% of it, -2.2 dB.
    host.set ("output_gain", 0.0f);
    host.dragUp (host.output, -20.0f, true);
    CHECK_THAT (host.value ("output_gain"), WithinAbs (-2.1697, 1.0e-3));
    CHECK (host.undoSteps() == steps + 2);
    CHECK_FALSE (host.popover.isOpen());
}

TEST_CASE ("A click on the Output readout without a drag opens and closes the output popover")
{
    Footer host;
    const juce::Point<float> at { 10.0f, 10.0f };
    juce::Component& output = host.output;
    const auto click = [&] {
        output.mouseDown (harness::mouseEvent (output, at, juce::ModifierKeys::leftButtonModifier, at));
        output.mouseUp (harness::mouseEvent (output, at, {}, at));
    };
    const int steps = host.undoSteps();
    click();
    CHECK (host.popover.isOpen());
    click();
    CHECK_FALSE (host.popover.isOpen());
    CHECK (host.value ("output_gain") == 0.0f);
    CHECK (host.undoSteps() == steps);
}

TEST_CASE ("A double-click on the Output readout sets Output Gain to 0 dB, one undo step, and returns to the closed footer")
{
    Footer host;
    host.set ("output_gain", -6.0f);
    const int steps = host.undoSteps();
    // The first click opens immediately. The reset restores the original panel state.
    juce::Component& output = host.output;
    const juce::Point<float> at { 10.0f, 10.0f };
    output.mouseDown (harness::mouseEvent (output, at, juce::ModifierKeys::leftButtonModifier, at));
    output.mouseUp (harness::mouseEvent (output, at, {}, at));
    CHECK (host.popover.isOpen());
    host.doubleClick (host.output);
    CHECK (host.value ("output_gain") == 0.0f);
    CHECK (host.undoSteps() == steps + 1);
    CHECK_FALSE (host.popover.isOpen());
    CHECK_FALSE (host.output.isOpen());
}

TEST_CASE ("The Output readout steps Output Gain on up and down as the popover's knob does, each press one undo step, and opens the popover on Return")
{
    Footer host;
    CHECK (host.output.getTooltip().contains ("Drag"));
    host.output.grabKeyboardFocus();
    REQUIRE (host.output.hasKeyboardFocus (false));
    const int steps = host.undoSteps();
    // Steps are in dB, independent of the attached range.
    CHECK (host.press (up));
    CHECK_THAT (host.value ("output_gain"), WithinAbs (1.0f, 1.0e-3));
    CHECK (host.press (down));
    CHECK (host.value ("output_gain") == 0.0f);
    CHECK (host.undoSteps() == steps + 2);
    CHECK (host.press (juce::KeyPress (juce::KeyPress::downKey, juce::ModifierKeys::shiftModifier, 0)));
    CHECK (std::abs (host.value ("output_gain") + 0.1f) < 1.0e-4f);
    CHECK (host.undoSteps() == steps + 3);
    CHECK_FALSE (host.popover.isOpen());
    CHECK (host.press (juce::KeyPress (juce::KeyPress::returnKey)));
    CHECK (host.settleUntil ([&] { return host.popover.isOpen(); }));
}

TEST_CASE ("The output popover opens above the Output readout, right-aligned to it, and closes on a second click, Escape or a click outside")
{
    Footer host;
    CHECK_FALSE (host.popover.isOpen());
    host.openPopover();
    // Popping in about where it ends up, from the first frame.
    harness::checkPopInStart (host.popover, host.popover.getCardBounds().toFloat() + host.popover.getPosition().toFloat());
    REQUIRE (host.settleUntil ([&] { return ! host.popover.isTransformed(); })); // popped in
    CHECK (host.popover.isVisible());
    CHECK (host.popover.getCardBounds().getWidth() == 176);
    const auto card = host.editor->getLocalArea (&host.popover, host.popover.getCardBounds());
    const auto readout = host.editor->getLocalArea (&host.output, host.output.getLocalBounds());
    CHECK (card.getBottom() < readout.getY());
    CHECK (card.getRight() == readout.getRight());

    host.output.onClick();
    CHECK_FALSE (host.popover.isOpen());

    host.openPopover();
    host.titled<juce::Slider> ("Output Gain").grabKeyboardFocus();
    CHECK (host.press (escape));
    CHECK_FALSE (host.popover.isOpen());

    host.openPopover();
    host.popover.mouseDown (harness::mouseEvent (host.display, { 20.0f, 20.0f }, juce::ModifierKeys::leftButtonModifier));
    CHECK_FALSE (host.popover.isOpen());
    // And it opens again.
    host.openPopover();
}

TEST_CASE ("The output popover follows the processor only while it is open, and shows the processor's state as it opens")
{
    Footer host;
    host.openPopover();
    auto& toggle = host.titled<juce::Button> ("Output Meter");
    REQUIRE (toggle.getToggleState());
    host.output.onClick();
    REQUIRE_FALSE (host.popover.isOpen());
    // A restored session hides the Output Meter while the popover is closed: nothing follows it until
    // the popover opens.
    host.processor.setOutputMeterShown (false);
    host.settle (300);
    CHECK (toggle.getToggleState());
    host.openPopover();
    CHECK_FALSE (toggle.getToggleState());
}

TEST_CASE ("The output popover's card is the prototype's 176 px wide, and 168.5 px tall (within 1 px) with Output Pan's ring in place of its slider")
{
    Footer host;
    const auto card = host.popover.getCardBounds();
    CHECK (card.getWidth() == 176);
    // The prototype's 188.5 px, less the Pan slider's row and its gap (44 px), plus the ring's reach above and below the
    // knob (12 px each).
    CHECK (card.getHeight() >= 168);
    CHECK (card.getHeight() <= 169);
}

TEST_CASE ("The output popover's controls set their parameters")
{
    Footer host;
    harness::useLayout (host.processor, juce::AudioChannelSet::stereo());
    host.openPopover();
    host.settle();

    auto& gain = host.titled<staple::Knob> ("Output Gain");
    CHECK (gain.getDiameter() == 64.0f);
    gain.setValue (-4.5, juce::sendNotificationSync);
    CHECK_THAT (host.value ("output_gain"), WithinAbs (-4.5, 1.0e-3));
    host.doubleClick (gain, gain.getFaceCentre());
    CHECK_THAT (host.value ("output_gain"), WithinAbs (0.0, 1.0e-3));

    auto& panMode = host.titled<juce::Button> ("Pan Mode");
    CHECK (panMode.getButtonText() == "L/R");
    const int steps = host.undoSteps();
    panMode.setToggleState (true, juce::sendNotificationSync);
    CHECK (host.value ("pan_mode") == 1.0f);
    CHECK (host.undoSteps() == steps + 1);
    host.settle();
    CHECK (panMode.getButtonText() == "M/S");
    CHECK (panMode.getTooltip().contains ("Pan Mode"));

    auto& pan = *host.popover.outputPanRing();
    CHECK (host.popover.panReadout() == "Centre");
    // Typed in on the knob's Readout: 40 towards Side, read with Pan Mode's sides.
    REQUIRE (pan.ringAcceptsTypedText());
    pan.ringCommitTypedText ("40");
    CHECK_THAT (host.value ("output_pan"), WithinAbs (40.0, 1.0e-3));
    CHECK (host.popover.panReadout() == "40 S");
    CHECK (pan.ringValue() == "40 S");
    pan.grabKeyboardFocus();
    CHECK (host.press (left));
    CHECK_THAT (host.value ("output_pan"), WithinAbs (35.0, 1.0e-3));
    host.set ("output_pan", -40.0f);
    host.set ("pan_mode", 0.0f);
    CHECK (host.popover.panReadout() == "40 L");
    CHECK (plugkit::ui::outputPanText (20.0, true) == "20 S");
    CHECK (plugkit::ui::outputPanText (-20.0, true) == "20 M");
    CHECK (plugkit::ui::outputPanText (0.0, false) == "Centre");

    for (const auto& [title, id] : { std::pair { "Phase Invert", "phase_invert" }, std::pair { "Auto Gain", "auto_gain" } })
    {
        CAPTURE (title);
        auto& toggle = host.titled<juce::Button> (title);
        toggle.setToggleState (true, juce::sendNotificationSync);
        CHECK (host.value (id) == 1.0f);
        toggle.setToggleState (false, juce::sendNotificationSync);
        CHECK (host.value (id) == 0.0f);
    }
}

TEST_CASE ("On mono, Pan Mode and Output Pan are disabled")
{
    Footer host;
    const bool mono = GENERATE (true, false);
    harness::useLayout (host.processor, mono ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo());
    host.openPopover();
    host.settle (300);
    CHECK (host.titled<juce::Button> ("Pan Mode").isEnabled() != mono);
    CHECK (host.popover.outputPanRing()->isEnabled() != mono);
    CHECK (host.titled<juce::Slider> ("Output Gain").isEnabled());
}

TEST_CASE ("The popover's Output Meter toggle hides and shows the Output Meter, isn't undoable, and the session keeps it")
{
    Footer host;
    host.openPopover();
    auto& toggle = host.titled<juce::Button> ("Output Meter");
    auto* meter = harness::findChild<plugkit::ui::OutputMeter> (*host.editor);
    REQUIRE (meter != nullptr);
    CHECK (toggle.getToggleState());
    CHECK (meter->isVisible());
    const int steps = host.undoSteps();
    toggle.setToggleState (false, juce::sendNotificationSync);
    CHECK_FALSE (host.processor.isOutputMeterShown());
    CHECK_FALSE (meter->isVisible());
    CHECK (host.undoSteps() == steps);

    juce::MemoryBlock state;
    host.processor.getStateInformation (state);
    eq1::PluginProcessor restored;
    restored.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    CHECK_FALSE (restored.isOutputMeterShown());

    toggle.setToggleState (true, juce::sendNotificationSync);
    CHECK (meter->isVisible());
}

TEST_CASE ("The UI Scale menu, titled UI Scale, offers the five UI Scales, the current one ticked, and sets the one picked")
{
    Footer host;
    auto& button = host.titled<plugkit::ui::UiScaleMenu> ("UI Scale");
    CHECK (button.getIcon() == staple::Icon::uiScale);
    const auto items = [&button] {
        std::vector<std::pair<juce::String, bool>> found;
        const auto menu = button.menu();
        for (juce::PopupMenu::MenuItemIterator it (menu); it.next();)
            found.emplace_back (it.getItem().text, it.getItem().isTicked);
        return found;
    };
    const auto items100 = items();
    REQUIRE (items100.size() == 6);
    CHECK (items100[0].first == "UI Scale");
    CHECK (items100[1] == std::pair<juce::String, bool> { "75%", false });
    CHECK (items100[2] == std::pair<juce::String, bool> { "100%", true });
    CHECK (items100[5] == std::pair<juce::String, bool> { "200%", false });

    button.pick (150);
    CHECK (host.processor.uiScalePercent() == 150);
    CHECK (host.editor->getWidth() == 1800);
    CHECK (items()[4] == std::pair<juce::String, bool> { "150%", true });
}

TEST_CASE ("A click on the UI Scale button with its menu open closes the menu, and picks nothing")
{
    Footer host;
    juce::PopupMenu::dismissAllActiveMenus();
    auto& button = host.titled<plugkit::ui::UiScaleMenu> ("UI Scale");
    const int before = host.processor.uiScalePercent();
    button.onClick();
    harness::clickOpenerOfOpenMenu (button);
    CHECK (harness::openMenu() == nullptr);
    CHECK (host.processor.uiScalePercent() == before);
}

TEST_CASE ("A click on the Output readout or the Analyzer button with its popover open closes the popover")
{
    Footer host;
    auto& analyzer = *harness::findChild<plugkit::ui::AnalyzerButton> (*host.editor);
    auto& analyzerPopover = host.footer.getAnalyzerPopover();
    const auto pressOn = [] (juce::Component& c) { return harness::mouseEvent (c, c.getLocalBounds().getCentre().toFloat(), juce::ModifierKeys::leftButtonModifier); };
    for (auto [opener, popover] : { std::pair<juce::Button*, staple::Popover*> { &host.output, &host.popover }, { &analyzer, &analyzerPopover } })
    {
        CAPTURE (opener->getTitle());
        opener->onClick();
        REQUIRE (popover->isOpen());
        // The press reaches the open popover (it listens to every click) before the opener: it leaves the
        // opener to close it, so the click doesn't close it and open it again.
        popover->mouseDown (pressOn (*opener));
        CHECK (popover->isOpen());
        opener->onClick();
        CHECK_FALSE (popover->isOpen());
    }
}

TEST_CASE ("The UI Scale menu is drawn with the editor's look")
{
    Footer host;
    juce::PopupMenu::dismissAllActiveMenus();
    host.titled<plugkit::ui::UiScaleMenu> ("UI Scale").onClick();
    auto* menu = harness::openMenu();
    REQUIRE (menu != nullptr);
    CHECK (&menu->getLookAndFeel() == &host.editor->getLookAndFeel());
    juce::PopupMenu::dismissAllActiveMenus();
}

// Renders the open UI Scale menu for checking by hand against the prototype (harness::writeSnapshot):
// menu-ui-scale, at 2x.
TEST_CASE ("UI Scale menu snapshot", "[.screens]")
{
    Footer host;
    juce::PopupMenu::dismissAllActiveMenus();
    host.titled<plugkit::ui::UiScaleMenu> ("UI Scale").onClick();
    auto* menu = harness::openMenu();
    REQUIRE (menu != nullptr);
    harness::writeSnapshot (*menu, "menu-ui-scale");
    juce::PopupMenu::dismissAllActiveMenus();
}

// Renders the footer for checking by hand against the prototype (harness::writeSnapshot):
// footer-normal, footer-bypassed and footer-popover, each the window's bottom at 2x.
TEST_CASE ("Footer snapshots: normal, under Global Bypass and with the output popover open", "[.screens]")
{
    Footer host;
    harness::useLayout (host.processor, juce::AudioChannelSet::stereo());
    host.addBand (1, 1000.0f, 6.0f);
    host.set ("auto_gain", 1.0f);
    host.set ("output_pan", 40.0f);
    host.settle (300);
    const auto write = [&] (const char* name) {
        harness::writeSnapshot (*host.editor, juce::String ("footer-") + name, host.editor->getLocalBounds().removeFromBottom (300));
    };
    write ("normal");
    host.set ("global_bypass", 1.0f);
    host.settleAnimations (300);
    write ("bypassed");
    host.set ("global_bypass", 0.0f);
    host.openPopover();
    host.settleAnimations (300);
    write ("popover");
}
