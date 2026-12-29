#include "EqBands.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/eq/DetectionRangeBar.h"
#include "plugkit/ui/eq/DynamicsSection.h"
#include "EditorHarness.h"
#include "PluginProcessor.h"
#include "plugkit/ui/LevelBallistics.h"
#include "plugkit/ui/staple/controls/EdgeSelector.h"
#include "plugkit/ui/staple/controls/IconButton.h"
#include "plugkit/ui/staple/controls/KnobTooltip.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <functional>
#include <memory>
#include <thread>

namespace eq1
{
using plugkit::ui::LevelBallistics;
} // namespace eq1

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;

namespace
{

// A plugin with the Band panel the editor shows, and Bands 3 and 4 Bells, 5 a Low Cut.
struct Host
{
    juce::ScopedJuceInitialiser_GUI juce;
    eq1::PluginProcessor processor;
    eq1::EqHostOf eqHost { processor };
    eq1::eq::BandParameters bands = eq1::bandParametersOf (processor);
    eq1::BandEditing editing { bands, processor.editHistory() };
    std::unique_ptr<eq1::BandPanel> panel = makePanel();

    // The panel as eq1's editor makes it, with eq1's dynamics section.
    std::unique_ptr<eq1::BandPanel> makePanel()
    {
        auto made = std::make_unique<eq1::BandPanel> (eqHost, editing);
        made->setDynamicsSection (eq1::dynamicsSectionFor (processor, bands));
        return made;
    }

    Host()
    {
        for (int slot : { 3, 4, 5 })
            set (slot, "in_use", 1.0f);
        set (5, "shape", 2.0f);
    }

    void set (int slot, const char* control, float plain)
    {
        auto* parameter = processor.parameterState().getParameter ("band" + juce::String (slot) + "_" + control);
        parameter->setValueNotifyingHost (parameter->convertTo0to1 (plain));
    }
};

} // namespace

TEST_CASE ("The Band panel meters the Band it shows, when its Shape has dynamics")
{
    Host host;
    CHECK (host.processor.meteredSlot() == 0);

    host.panel->show (3);
    CHECK (host.processor.meteredSlot() == 3);

    // Selecting another Band moves the metering to it.
    host.panel->show (4);
    CHECK (host.processor.meteredSlot() == 4);

    SECTION ("showing no Band lets go of it")
    {
        host.panel->show (0);
        CHECK (host.processor.meteredSlot() == 0);
    }
    SECTION ("a Shape without dynamics isn't metered")
    {
        host.panel->show (5);
        CHECK (host.processor.meteredSlot() == 0);
    }
    SECTION ("closing the editor lets go of it")
    {
        host.panel.reset();
        CHECK (host.processor.meteredSlot() == 0);
    }
}

TEST_CASE ("A level meter rises at once to a louder level and falls at 20 dB/s")
{
    eq1::LevelBallistics meter;
    CHECK_THAT (meter.update (-10.0, 0.0), WithinAbs (-10.0, 1.0e-9));
    CHECK_THAT (meter.update (-100.0, 0.25), WithinAbs (-15.0, 1.0e-9));
    CHECK_THAT (meter.update (-100.0, 0.25), WithinAbs (-20.0, 1.0e-9));
    CHECK_THAT (meter.update (-6.0, 0.25), WithinAbs (-6.0, 1.0e-9));
    // It falls no lower than the level read.
    CHECK_THAT (meter.update (-8.0, 1.0), WithinAbs (-8.0, 1.0e-9));
    meter.reset();
    CHECK_THAT (meter.update (eq1::levelFloorDb, 0.0), WithinAbs (eq1::levelFloorDb, 1.0e-9));
}

namespace
{

// The editor with Bands 1 (Bell, 1 kHz), 2 (Low Cut, 100 Hz) and 3 (High Shelf, 5 kHz), and Band 1
// selected, on stereo unless told otherwise.
struct PanelEditor : harness::OpenEq1Editor
{
    explicit PanelEditor (bool mono = false)
    {
        harness::useLayout (processor, mono ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo());
        addBand (1, 1000.0f, 0.0f);
        addBand (2, 100.0f, 0.0f, 2.0f);
        addBand (3, 5000.0f, 0.0f, 3.0f);
        settle();
        click (at (1000.0));
        settle();
    }

    eq1::BandPanel& panel() { return *harness::findChild<eq1::BandPanel> (*editor); }

    // A panel press can already be soloing the same slot. Wait for the
    // display to take ownership on a timer tick before testing release.
    void waitForDisplaySolo()
    {
        REQUIRE (settleUntil ([this] { return processor.holdsSolo (eq1::PluginProcessor::SoloHolder::display); }));
    }

    // The panel's control with this accessible title.
    template <typename T = juce::Component>
    T& control (const juce::String& title)
    {
        auto found = findAll<T> ([&title] (T& c) { return c.getTitle() == title; });
        INFO ("No control is titled " << title);
        REQUIRE (found.size() == 1);
        return *found.front();
    }

    bool tabReaches (juce::Component& c)
    {
        const auto order = juce::KeyboardFocusTraverser().getAllComponents (editor.get());
        return std::find (order.begin(), order.end(), &c) != order.end();
    }
};

} // namespace

TEST_CASE ("The Band panel keeps one width for every Shape, Band and Bypass state, on stereo and mono")
{
    const bool mono = GENERATE (false, true);
    PanelEditor host (mono);
    auto& panel = host.panel();
    REQUIRE (panel.isVisible());
    const auto bounds = panel.getBounds();
    CHECK (bounds.getWidth() == eq1::BandPanel::width);
    for (int shape = 0; shape < 10; ++shape)
        for (float bypass : { 0.0f, 1.0f })
        {
            CAPTURE (shape, bypass);
            host.set (1, "shape", static_cast<float> (shape));
            host.set (1, "bypass", bypass);
            host.settle (120);
            CHECK (panel.getBounds() == bounds);
        }
    host.click (host.at (100.0));
    host.settle();
    CHECK (panel.getBounds() == bounds);
}

TEST_CASE ("The Band panel is hidden while no Band is selected")
{
    PanelEditor host;
    CHECK (host.panel().isVisible());
    host.click (host.at (20000.0).translated (0.0f, 100.0f));
    host.settle();
    CHECK_FALSE (host.panel().isVisible());
}

TEST_CASE ("Controls a Band's Shape or the track doesn't offer are shown dimmed, disabled, skipped by Tab and still named")
{
    const auto check = [] (PanelEditor& host, const juce::String& title, bool available) {
        CAPTURE (title);
        auto& c = host.control (title);
        CHECK (c.isShowing());
        CHECK (c.isEnabled() == available);
        CHECK (host.tabReaches (c) == available);
    };
    SECTION ("Gain on a Cut, Notch, Band Pass and All Pass")
    {
        PanelEditor host;
        for (float shape : { 2.0f, 4.0f, 5.0f, 6.0f, 9.0f })
        {
            host.set (1, "shape", shape);
            host.settle (120);
            check (host, "Band 1 Gain", false);
        }
        host.set (1, "shape", 1.0f);
        host.settle (120);
        check (host, "Band 1 Gain", true);
    }
    SECTION ("Slope on a Bell and Flat Tilt, Q on Flat Tilt")
    {
        PanelEditor host;
        check (host, "Band 1 Slope", false);
        check (host, "Band 1 Q", true);
        host.set (1, "shape", 8.0f);
        host.settle (120);
        check (host, "Band 1 Slope", false);
        check (host, "Band 1 Q", false);
        host.set (1, "shape", 2.0f);
        host.settle (120);
        check (host, "Band 1 Slope", true);
        check (host, "Band 1 Q", true);
    }
    SECTION ("Stereo Placement on mono")
    {
        PanelEditor mono (true);
        check (mono, "Band 1 Stereo Placement", false);
        auto& placement = mono.control<juce::ComboBox> ("Band 1 Stereo Placement");
        mono.set (1, "placement", 4.0f);
        REQUIRE (mono.settleUntil ([&] { return staple::helpTextOf (placement).contains ("Side has no effect"); }));
        CHECK (placement.getText() == "Side");
        mono.set (1, "placement", 3.0f);
        REQUIRE (mono.settleUntil ([&] { return staple::helpTextOf (placement).contains ("processes the mono signal"); }));
        harness::useLayout (mono.processor, juce::AudioChannelSet::stereo());
        REQUIRE (mono.settleUntil ([&] { return placement.isEnabled(); }));
        CHECK (placement.getText() == "Mid");
        CHECK_FALSE (staple::helpTextOf (placement).contains ("mono"));
        PanelEditor stereo;
        check (stereo, "Band 1 Stereo Placement", true);
    }
}

TEST_CASE ("A Bypassed Band locks editing without fading disabled controls twice")
{
    PanelEditor host;
    host.set (1, "dynamic_range", -6.0f);
    host.set (1, "bypass", 1.0f);
    host.settleAnimations (300);
    for (const juce::String title : { "Band 1 Solo", "Band 1 Shape", "Band 1 Slope", "Band 1 Frequency", "Band 1 Gain", "Band 1 Q",
                                      "Band 1 Stereo Placement", "Previous Band", "Next Band",
                                      "Band 1 Dynamics Bypass" })
    {
        CAPTURE (title);
        CHECK (host.control (title).getAlpha() == 1.0f);
    }
    for (const juce::String title : { "Band 1 Bypass", "Band 1 Delete" })
        CHECK (host.control (title).getAlpha() == 1.0f);
    auto& gain = host.control<juce::Slider> ("Band 1 Gain");
    CHECK_FALSE (gain.isEnabled());
    CHECK_FALSE (host.control ("Band 1 Frequency").isEnabled());
    CHECK_FALSE (host.control ("Band 1 Q").isEnabled());
    CHECK (host.control ("Band 1 Bypass").isEnabled());
    CHECK (host.control ("Next Band").isEnabled());

    CHECK (! host.control<staple::ThresholdFader> ("Band 1 Threshold").isEnabled());
    CHECK (host.control<juce::Button> ("Band 1 Detection Range").getAlpha() < 1.0f);
    host.set (1, "bypass", 0.0f);
    host.settleAnimations (300);
    CHECK (host.control ("Band 1 Gain").getAlpha() == 1.0f);
    CHECK (host.control<staple::ThresholdFader> ("Band 1 Threshold").isEnabled());
    CHECK (host.control<juce::Button> ("Band 1 Detection Range").getAlpha() == 1.0f);
    CHECK (gain.isEnabled());
    host.set (1, "dynamics_bypass", 1.0f);
    host.settle();
    CHECK (gain.isEnabled());
    CHECK_FALSE (host.control ("Band 1 Dynamic Range").isEnabled());
    CHECK (host.control ("Band 1 Dynamics Bypass").isEnabled());
}

TEST_CASE ("Holding the Band panel's Solo button Solos its Band until it is let go, the Band changes or is deleted")
{
    PanelEditor host;
    auto& solo = host.control<staple::IconButton> ("Band 1 Solo");
    const auto hold = [&solo] { solo.setState (juce::Button::buttonDown); };
    const auto letGo = [&solo] { solo.setState (juce::Button::buttonNormal); };

    hold();
    CHECK (host.processor.soloSlot() == 1);
    CHECK (solo.isLit());
    letGo();
    CHECK (host.processor.soloSlot() == 0);
    CHECK_FALSE (solo.isLit());

    SECTION ("changing Band lets go")
    {
        hold();
        host.click (host.at (100.0));
        host.settle();
        CHECK (host.processor.soloSlot() == 0);
    }
    SECTION ("deleting the Band lets go")
    {
        hold();
        host.control<juce::Button> ("Band 1 Delete").onClick();
        host.settle();
        CHECK (host.processor.soloSlot() == 0);
    }
    SECTION ("a held handle on the display still Solos")
    {
        CHECK (staple::helpTextOf (solo).contains ("hold a node"));
        const juce::ModifierKeys left (juce::ModifierKeys::leftButtonModifier);
        host.display.mouseDown (host.mouseEvent (host.at (1000.0), left, host.at (1000.0)));
        host.waitForDisplaySolo();
        CHECK (host.processor.soloSlot() == 1);
        host.display.mouseDrag (host.mouseEvent (host.at (2000.0), left, host.at (1000.0)));
        CHECK (host.processor.soloSlot() == 1);
        host.display.mouseUp (host.mouseEvent (host.at (2000.0), {}, host.at (1000.0)));
        CHECK (host.value (1, "frequency") > 1900.0f);
        CHECK (host.processor.soloSlot() == 0);
    }
}

TEST_CASE ("The Band panel's Solo and the display's held handle share one Solo: neither lets go of the other's, and both draw the cue")
{
    PanelEditor host;
    auto& solo = host.control<staple::IconButton> ("Band 1 Solo");
    const juce::ModifierKeys left (juce::ModifierKeys::leftButtonModifier);
    const auto handle = host.at (1000.0);
    const auto holdHandle = [&] {
        host.display.mouseDown (host.mouseEvent (handle, left, handle));
        host.waitForDisplaySolo();
    };
    const auto letGoOfHandle = [&] { host.display.mouseUp (host.mouseEvent (handle, {}, handle)); };

    solo.setState (juce::Button::buttonDown);
    host.settle (60);
    CHECK (host.display.soloCueSlot() == 1);

    SECTION ("the display takes over: letting go of the button leaves the display's Solo")
    {
        holdHandle();
        solo.setState (juce::Button::buttonNormal);
        CHECK (host.processor.soloSlot() == 1);
        letGoOfHandle();
        CHECK (host.processor.soloSlot() == 0);
    }
    SECTION ("the button takes over: letting go of the handle leaves the button's Solo")
    {
        solo.setState (juce::Button::buttonNormal);
        holdHandle();
        solo.setState (juce::Button::buttonDown);
        letGoOfHandle();
        CHECK (host.processor.soloSlot() == 1);
        solo.setState (juce::Button::buttonNormal);
        CHECK (host.processor.soloSlot() == 0);
    }
    host.settle (60);
    CHECK (host.display.soloCueSlot() == 0);
}

TEST_CASE ("The Band panel's Solo button lights while its Band is Soloed by a held handle, and goes dark when it is let go")
{
    PanelEditor host; // Band 2 at 100 Hz, 1 at 1 kHz, 3 at 5 kHz
    auto& solo = host.control<staple::IconButton> ("Band 1 Solo");
    const juce::ModifierKeys left (juce::ModifierKeys::leftButtonModifier);
    const auto handle = host.at (1000.0);

    host.display.mouseDown (host.mouseEvent (handle, left, handle));
    host.waitForDisplaySolo();
    REQUIRE (host.processor.soloSlot() == 1);
    REQUIRE (host.panel().shownSlot() == 1);
    CHECK (host.settleUntil ([&] { return solo.isLit(); }));

    host.display.mouseUp (host.mouseEvent (handle, {}, handle));
    host.settle (200);
    REQUIRE (host.processor.soloSlot() == 0);
    CHECK_FALSE (solo.isLit());
}

TEST_CASE ("EQ Solo releases on interruption even if normal operation resumes before the next frame", "[eq-monitor]")
{
    PanelEditor host;
    auto& solo = host.control<staple::IconButton> ("Band 1 Solo");
    const auto point = host.at (1000.0);
    const auto holdNode = [&] { host.display.mouseDown (host.mouseEvent (point, juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier), point)); };
    const auto releaseNode = [&] { host.display.mouseUp (host.mouseEvent (point, {}, point)); };
    const auto bypass = [&] {
        host.set ("global_bypass", 1.0f);
        host.set ("global_bypass", 0.0f);
    };
    SECTION ("a panel press interrupted by bypass")
    {
        REQUIRE (solo.keyPressed (juce::KeyPress (juce::KeyPress::spaceKey)));
        REQUIRE (host.processor.soloSlot() == 1);
        bypass();
        host.settle();
        CHECK (host.processor.soloSlot() == 0);
        CHECK_FALSE (solo.isLit());
        solo.keyStateChanged (false);
        REQUIRE (solo.keyPressed (juce::KeyPress (juce::KeyPress::spaceKey)));
        CHECK (host.processor.soloSlot() == 1);
        solo.keyStateChanged (false);
    }
    SECTION ("a pending or active node hold")
    {
        const bool pending = GENERATE (true, false);
        holdNode();
        if (! pending)
        {
            host.waitForDisplaySolo();
            REQUIRE (host.processor.soloSlot() == 1);
        }
        SECTION ("bypass") { bypass(); }
        SECTION ("hiding the editor")
        {
            host.editor->setVisible (false);
            host.editor->setVisible (true);
        }
        SECTION ("hiding the display")
        {
            host.display.setVisible (false);
            host.display.setVisible (true);
        }
        host.settle (450);
        CHECK (host.processor.soloSlot() == 0);
        CHECK (host.display.soloCueSlot() == 0);
        CHECK_FALSE (solo.isLit());
        releaseNode();
    }
}

TEST_CASE ("The Band panel's Solo button stays dark while another Band is Soloed")
{
    PanelEditor host; // Band 2 at 100 Hz, 1 at 1 kHz, 3 at 5 kHz
    auto& solo = host.control<staple::IconButton> ("Band 1 Solo");
    REQUIRE (host.panel().shownSlot() == 1);

    host.processor.holdSolo (2, eq1::PluginProcessor::SoloHolder::display);
    host.settle (200);
    CHECK_FALSE (solo.isLit());

    SECTION ("and lights once its own Band is")
    {
        host.processor.holdSolo (1, eq1::PluginProcessor::SoloHolder::display);
        host.settle (200);
        CHECK (solo.isLit());
    }
}

TEST_CASE ("A selection update that keeps the Band panel's Band keeps the panel's Solo")
{
    PanelEditor host; // Band 2 at 100 Hz, 1 at 1 kHz, 3 at 5 kHz
    host.control<juce::Button> ("Next Band").onClick();
    REQUIRE (host.panel().shownSlot() == 3);
    host.control<staple::IconButton> ("Band 3 Solo").setState (juce::Button::buttonDown);
    REQUIRE (host.processor.soloSlot() == 3);

    // Shift adds a marquee around Band 2 to the selection; Band 3 is still the highest selected.
    const juce::ModifierKeys shiftLeft (juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::shiftModifier);
    const auto band2 = host.at (100.0);
    host.drag (band2.translated (-30.0f, -30.0f), band2.translated (30.0f, 30.0f), shiftLeft);
    REQUIRE (host.display.selection() == std::set<int> { 2, 3 });
    CHECK (host.panel().shownSlot() == 3);
    CHECK (host.processor.soloSlot() == 3);
    CHECK (host.processor.holdsSolo (eq1::PluginProcessor::SoloHolder::panel));
}

TEST_CASE ("The Band selector steps through the Bands in Frequency order, wrapping, and the display's selection follows")
{
    PanelEditor host; // Band 2 at 100 Hz, 1 at 1 kHz, 3 at 5 kHz
    auto& next = host.control<juce::Button> ("Next Band");
    auto& previous = host.control<juce::Button> ("Previous Band");
    const auto shown = [&host] { return host.panel().shownSlot(); };
    REQUIRE (shown() == 1);
    next.onClick();
    CHECK (shown() == 3);
    CHECK (host.display.selection() == std::set<int> { 3 });
    next.onClick();
    CHECK (shown() == 2);
    previous.onClick();
    CHECK (shown() == 3);
    previous.onClick();
    CHECK (shown() == 1);
    CHECK (host.display.selection() == std::set<int> { 1 });
    CHECK (host.control ("Band 1 Gain").isShowing());
}

TEST_CASE ("The Slope button reads the Slope or Brickwall, and opens the Slope list at once on a click, Space or Return")
{
    PanelEditor host;
    host.click (host.at (100.0)); // the Low Cut
    host.settle();
    host.set (2, "slope", 24.0f);
    host.settle (120);
    auto& slope = host.control<eq1::BandPanel::SlopeButton> ("Band 2 Slope");
    CHECK (slope.text() == "24 dB/oct");
    host.set (2, "slope", 37.5f);
    host.settle (120);
    CHECK (slope.text() == "37.5 dB/oct");
    host.set (2, "brickwall", 1.0f);
    host.settle (120);
    CHECK (slope.text() == "Brickwall");

    juce::PopupMenu::dismissAllActiveMenus();
    const auto centre = slope.getLocalBounds().getCentre().toFloat();
    const juce::ModifierKeys left (juce::ModifierKeys::leftButtonModifier);
    slope.mouseDown (harness::mouseEvent (slope, centre, left));
    slope.mouseUp (harness::mouseEvent (slope, centre));
    // At once, without waiting for a double-click.
    CHECK (juce::PopupMenu::dismissAllActiveMenus());

    SECTION ("Space") { CHECK (slope.keyPressed (juce::KeyPress (juce::KeyPress::spaceKey))); }
    SECTION ("Return") { CHECK (slope.keyPressed (juce::KeyPress (juce::KeyPress::returnKey))); }
    CHECK (juce::PopupMenu::dismissAllActiveMenus());
}

TEST_CASE ("A click on the Slope button with its list open closes the list unchosen, and it stays closed")
{
    PanelEditor host;
    host.click (host.at (100.0)); // the Low Cut
    host.settle();
    host.set (2, "brickwall", 1.0f);
    host.settle (120);
    auto& slope = host.control<eq1::BandPanel::SlopeButton> ("Band 2 Slope");
    const auto slopeBefore = host.value (2, "slope");
    juce::PopupMenu::dismissAllActiveMenus();
    const auto centre = slope.getLocalBounds().getCentre().toFloat();
    const juce::ModifierKeys left (juce::ModifierKeys::leftButtonModifier);
    const auto click = [&] {
        slope.mouseDown (harness::mouseEvent (slope, centre, left));
        slope.mouseUp (harness::mouseEvent (slope, centre));
    };
    click();
    REQUIRE (harness::openMenu() != nullptr);

    // At once, with no timer run: JUCE's own menu timer closes any menu in a test process.
    harness::clickOpenerOfOpenMenu (slope);
    CHECK (harness::openMenu() == nullptr);
    CHECK (host.value (2, "slope") == slopeBefore);
    CHECK (host.value (2, "brickwall") == 1.0f);

    // The next click opens it again.
    click();
    CHECK (harness::openMenu() != nullptr);
    juce::PopupMenu::dismissAllActiveMenus();
}

TEST_CASE ("A click on the Shape or Stereo Placement selector with its list open closes the list")
{
    PanelEditor host;
    host.click (host.at (100.0)); // the Low Cut
    host.settle();
    juce::PopupMenu::dismissAllActiveMenus();
    for (const juce::String title : { "Band 2 Shape", "Band 2 Stereo Placement" })
    {
        CAPTURE (title);
        auto& selector = host.control<juce::ComboBox> (title);
        selector.showPopup();
        harness::clickOpenerOfOpenMenu (selector);
        CHECK (harness::openMenu() == nullptr);
    }
}

TEST_CASE ("The Slope list's last item opens the type-in, and a typed Slope is one undo step")
{
    PanelEditor host;
    const auto typeAValue = juce::String::fromUTF8 ("Type a value\xe2\x80\xa6");
    auto& history = host.processor.editHistory();
    // On every Band's list, a Bell's (no Slope) too.
    for (const int slot : { 1, 2 })
    {
        host.panel().show (slot);
        auto& slope = host.control<eq1::BandPanel::SlopeButton> ("Band " + juce::String (slot) + " Slope");
        const auto list = slope.list();
        juce::String last;
        for (juce::PopupMenu::MenuItemIterator it (list); it.next();)
            last = it.getItem().text;
        CHECK (last == typeAValue);
    }

    auto& slope = host.control<eq1::BandPanel::SlopeButton> ("Band 2 Slope");
    const int steps = history.undoSteps();
    const auto list = slope.list();
    std::function<void()> typeIn;
    for (juce::PopupMenu::MenuItemIterator it (list); it.next();)
        if (it.getItem().text == typeAValue)
            typeIn = it.getItem().action;
    REQUIRE (typeIn != nullptr);
    typeIn();
    auto* tooltip = slope.getKnobTooltip();
    REQUIRE (tooltip != nullptr);
    REQUIRE (tooltip->isEditing());
    tooltip->getEditor()->setText ("30");
    tooltip->getEditor()->keyPressed (juce::KeyPress (juce::KeyPress::returnKey));
    CHECK_THAT (host.value (2, "slope"), WithinAbs (30.0, 1.0e-4));
    CHECK (history.undoSteps() == steps + 1);
}

TEST_CASE ("Dragging or typing a Slope is one undo step, and on a Brickwall Cut clears Brickwall in it")
{
    PanelEditor host;
    host.click (host.at (100.0));
    host.settle();
    host.set (2, "brickwall", 1.0f);
    host.settle (120);
    auto& history = host.processor.editHistory();
    auto& slope = host.control<eq1::BandPanel::SlopeButton> ("Band 2 Slope");
    const int steps = history.undoSteps();

    SECTION ("a drag")
    {
        const auto at = [&slope] (float dy) { return slope.getLocalBounds().getCentre().toFloat().translated (0.0f, dy); };
        const juce::ModifierKeys left (juce::ModifierKeys::leftButtonModifier);
        const auto event = [&] (juce::Point<float> p, juce::ModifierKeys mods) { return harness::mouseEvent (slope, p, mods, at (0.0f)); };
        slope.mouseDown (event (at (0.0f), left));
        slope.mouseDrag (event (at (-10.0f), left));
        slope.mouseDrag (event (at (-25.0f), left));
        slope.mouseUp (event (at (-25.0f), {}));
        // 25 px of 200 for the whole range, from 12.
        constexpr auto range = eq1::parameterRanges::slope;
        CHECK_THAT (host.value (2, "slope"), WithinAbs (12.0 + (range.high - range.low) * 25.0 / 200.0, 0.01));
        CHECK_FALSE (juce::PopupMenu::dismissAllActiveMenus()); // a drag isn't a click
    }
    SECTION ("a typed value")
    {
        CHECK (slope.commitTypedText ("30"));
        CHECK_THAT (host.value (2, "slope"), WithinAbs (30.0, 1.0e-4));
    }
    CHECK (host.value (2, "brickwall") == 0.0f);
    CHECK (history.undoSteps() == steps + 1);
    history.undo();
    CHECK (host.value (2, "brickwall") == 1.0f);
    CHECK_THAT (host.value (2, "slope"), WithinAbs (12.0, 1.0e-4));
}

TEST_CASE ("The Slope list is drawn with the editor's look")
{
    PanelEditor host;
    host.click (host.at (100.0)); // the Low Cut
    host.settle();
    juce::PopupMenu::dismissAllActiveMenus();
    host.control<eq1::BandPanel::SlopeButton> ("Band 2 Slope").openList();
    auto* menu = harness::openMenu();
    REQUIRE (menu != nullptr);
    CHECK (&menu->getLookAndFeel() == &host.editor->getLookAndFeel());
    juce::PopupMenu::dismissAllActiveMenus();
}

// Renders the open Slope list for checking by hand against the prototype (harness::writeSnapshot):
// menu-slope-list, at 2x.
TEST_CASE ("Slope list snapshot", "[.screens]")
{
    PanelEditor host;
    host.click (host.at (100.0)); // the Low Cut
    host.settle();
    juce::PopupMenu::dismissAllActiveMenus();
    host.control<eq1::BandPanel::SlopeButton> ("Band 2 Slope").openList();
    auto* menu = harness::openMenu();
    REQUIRE (menu != nullptr);
    harness::writeSnapshot (*menu, "menu-slope-list");
    juce::PopupMenu::dismissAllActiveMenus();
}

TEST_CASE ("The open Slope list closes as the Band Panel moves to another Band")
{
    PanelEditor host;
    host.click (host.at (100.0)); // the Low Cut
    host.settle();
    juce::PopupMenu::dismissAllActiveMenus();
    host.control<eq1::BandPanel::SlopeButton> ("Band 2 Slope").openList();
    REQUIRE (harness::openMenu() != nullptr);
    // At once, with no timer run: JUCE's own menu timer closes any menu in a test process (not in the
    // foreground), so a check after settle would pass whatever the panel did.
    host.click (host.at (5000.0));
    REQUIRE (host.panel().shownSlot() == 3);
    CHECK (harness::openMenu() == nullptr);
    juce::PopupMenu::dismissAllActiveMenus();
}

TEST_CASE ("The Slope list writes nothing once its Band Panel stops showing the Band it was listed for")
{
    PanelEditor host;
    host.click (host.at (100.0)); // the Low Cut
    host.settle();
    host.set (2, "brickwall", 1.0f);
    host.settle (120);
    auto& history = host.processor.editHistory();
    // A pick, as the open list makes it.
    const auto pick = harness::actionOf (host.control<eq1::BandPanel::SlopeButton> ("Band 2 Slope").list(), "6 dB/oct");
    REQUIRE (pick != nullptr);

    SECTION ("still shown: the pick sets the Slope, as one undo step")
    {
        const int steps = history.undoSteps();
        pick();
        CHECK_THAT (host.value (2, "slope"), WithinAbs (6.0, 1.0e-4));
        CHECK (host.value (2, "brickwall") == 0.0f);
        CHECK (history.undoSteps() == steps + 1);
    }
    const auto picksNothing = [&] {
        host.settle (120);
        const float slope = host.value (2, "slope"), brickwall = host.value (2, "brickwall");
        const int steps = history.undoSteps();
        pick();
        CHECK (host.value (2, "slope") == slope);
        CHECK (host.value (2, "brickwall") == brickwall);
        CHECK (history.undoSteps() == steps);
    };
    SECTION ("the Band deleted from the panel")
    {
        host.control<staple::IconButton> ("Band 2 Delete").onClick();
        picksNothing();
    }
    SECTION ("the Band taken out of use by automation")
    {
        host.set (2, "in_use", 0.0f);
        picksNothing();
    }
    SECTION ("another Band selected")
    {
        host.click (host.at (5000.0));
        picksNothing();
    }
}

TEST_CASE ("The Edge selectors set Shape and Stereo Placement through their parameters")
{
    PanelEditor host;
    auto& shape = host.control<staple::EdgeSelector> ("Band 1 Shape");
    auto& placement = host.control<staple::EdgeSelector> ("Band 1 Stereo Placement");
    CHECK (shape.getText() == "Bell");
    CHECK (placement.getText() == "Stereo");
    shape.setSelectedId (5, juce::sendNotificationSync); // High Cut
    placement.setSelectedId (4, juce::sendNotificationSync); // Mid
    CHECK (host.value (1, "shape") == 4.0f);
    CHECK (host.value (1, "placement") == 3.0f);
    host.set (1, "placement", 2.0f);
    host.settle (120);
    CHECK (placement.getText() == "Right");
}

namespace
{

const juce::ModifierKeys leftButton (juce::ModifierKeys::leftButtonModifier);

// A press at from on c, a drag by (dx, dy), halfway first unless c moves as it is dragged, and a release.
void dragOn (juce::Component& c, juce::Point<float> from, juce::Point<float> by, juce::ModifierKeys mods = {}, bool moves = false)
{
    const auto down = mods.withFlags (juce::ModifierKeys::leftButtonModifier);
    c.mouseDown (harness::mouseEvent (c, from, down, from));
    if (! moves)
        c.mouseDrag (harness::mouseEvent (c, from + by * 0.5f, down, from));
    c.mouseDrag (harness::mouseEvent (c, from + by, down, from));
    c.mouseUp (harness::mouseEvent (c, from + by, mods, from));
}

// A double-click at position on c: two presses, the second one's double-click, and its release.
void doubleClickOn (juce::Component& c, juce::Point<float> position)
{
    c.mouseDown (harness::mouseEvent (c, position, leftButton, position));
    c.mouseUp (harness::mouseEvent (c, position, {}, position));
    c.mouseDown (harness::mouseEvent (c, position, leftButton, position, 2));
    c.mouseDoubleClick (harness::mouseEvent (c, position, leftButton, position, 2));
    c.mouseUp (harness::mouseEvent (c, position, {}, position, 2));
}

juce::KeyPress withMods (int key, int mods) { return { key, juce::ModifierKeys (mods), 0 }; }

// The panel editor with Band 1 a Dynamic Bell (Dynamic Range -6 dB).
struct DynamicEditor : PanelEditor
{
    DynamicEditor()
    {
        set (1, "dynamic_range", -6.0f);
        settleAnimations (300);
    }

    staple::Knob& gain() { return control<staple::Knob> ("Band 1 Gain"); }
    eq1::DynamicRangeRing& ring() { return control<eq1::DynamicRangeRing> ("Band 1 Dynamic Range"); }
    // A point on the Gain knob's ring, at 12 o'clock.
    juce::Point<float> onRing()
    {
        auto& knob = gain();
        return knob.getFaceCentre().translated (0.0f, -(knob.getFaceRadius() + staple::tokens::knob::ringOffset));
    }
    bool shows (const juce::String& title)
    {
        auto found = findAll<juce::Component> ([&title] (juce::Component& c) { return c.getTitle() == title && c.isShowing(); });
        return ! found.empty();
    }
};

} // namespace

TEST_CASE ("Cycling coincident bands at either edge keeps the panel, dynamic controls and node card on the selected band")
{
    DynamicEditor host;
    const auto hz = GENERATE (12.0f, 19000.0f);
    CAPTURE (hz);
    // Stack a dynamic Bell and a Low Cut. The cut retains its stored range but cannot use it.
    host.set (1, "frequency", hz);
    host.set (2, "frequency", hz);
    host.set (2, "dynamic_range", -9);
    host.set ("gain_scale", 0);
    host.settleAnimations (300);
    const int before = host.processor.editHistory().undoSteps();
    auto checkSelection = [&] (int slot) {
        CAPTURE (slot);
        host.settleAnimations (300);
        REQUIRE (host.display.selection() == std::set<int> { slot });
        REQUIRE (host.panel().shownSlot() == slot);
        const bool dynamic = slot == 1;
        const auto band = "Band " + juce::String (slot);
        CHECK (host.shows (band + " Bypass"));
        CHECK (host.shows (band + " Solo"));
        CHECK (host.control<staple::Knob> (band + " Gain").isEnabled() == dynamic);
        CHECK (host.panel().isDynamicsOpen() == dynamic);
        CHECK (host.shows ("Band 1 Dynamics Bypass") == dynamic);
        CHECK (host.shows ("Band 1 Detection Source") == dynamic);
        CHECK (host.processor.meteredSlot() == (dynamic ? 1 : 0));
        auto* card = harness::findChild<eq1::HoverCard> (*host.editor);
        REQUIRE (card);
        REQUIRE (host.restUntil (host.at (hz), [&] { return card->shownSlot() == slot; }));
        CHECK (host.display.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)));
    };
    checkSelection (1);
    host.control<juce::Button> ("Next Band").onClick();
    checkSelection (2);
    host.control<juce::Button> ("Previous Band").onClick();
    checkSelection (1);
    CHECK (host.processor.editHistory().undoSteps() == before);
    CHECK_THAT (host.value (1, "dynamic_range"), WithinAbs (-6.0, 0.01));
    CHECK_THAT (host.value (2, "dynamic_range"), WithinAbs (-9.0, 0.01));
}

TEST_CASE ("Dynamics Bypass locks the range without redirecting its gestures to static Gain")
{
    DynamicEditor host;
    auto& gain = host.gain();
    const auto lane = host.onRing();
    const auto after = lane.translated (0.0f, -50.0f);
    host.set (1, "gain", 2.0f);
    host.set (1, "dynamic_range", -5.0f);
    host.settle (120);
    gain.mouseDown (harness::mouseEvent (gain, lane, leftButton, lane));
    host.set (1, "dynamics_bypass", 1.0f);
    host.settle (120);
    REQUIRE_FALSE (host.ring().isEnabled());
    CHECK_FALSE (gain.ringHighlighted());
    REQUIRE (gain.isEnabled());
    gain.mouseDrag (harness::mouseEvent (gain, after, leftButton, lane));
    gain.mouseUp (harness::mouseEvent (gain, after, {}, lane));
    const auto steps = host.processor.editHistory().undoSteps();
    CHECK_FALSE (gain.isOnRing (lane));
    dragOn (gain, lane, { 0.0f, -30.0f });
    dragOn (gain, gain.getFaceCentre(), { 0.0f, -30.0f }, juce::ModifierKeys::altModifier);
    doubleClickOn (gain, lane);
    CHECK_FALSE (gain.editFromKeyboard (true));
    CHECK_THAT (host.value (1, "dynamic_range"), WithinAbs (-5.0, 1.0e-4));
    CHECK_THAT (host.value (1, "gain"), WithinAbs (2.0, 1.0e-4));
    CHECK (host.processor.editHistory().undoSteps() == steps);

    host.set (1, "dynamics_bypass", 0.0f);
    host.settle (120);
    REQUIRE (gain.isOnRing (lane));
    dragOn (gain, lane, { 0.0f, -10.0f });
    CHECK_THAT (host.value (1, "dynamic_range"), WithinAbs (-2.0, 1.0e-4));
}

TEST_CASE ("Dragging the Gain knob's ring sets Dynamic Range, 60 dB per 200 px, as one undo step; a double-click on it sets 0")
{
    DynamicEditor host;
    auto& history = host.processor.editHistory();
    auto& gain = host.gain();
    const int steps = history.undoSteps();

    dragOn (gain, host.onRing(), { 0.0f, -50.0f }); // up 50 px: +15 dB
    CHECK_THAT (host.value (1, "dynamic_range"), WithinAbs (9.0, 1.0e-4));
    CHECK_THAT (host.value (1, "gain"), WithinAbs (0.0, 1.0e-4)); // the face's Gain is untouched
    CHECK (history.undoSteps() == steps + 1);

    SECTION ("with Shift, 60 dB per 800 px, rounded to 0.5 dB")
    {
        dragOn (gain, host.onRing(), { 0.0f, 31.0f }, juce::ModifierKeys::shiftModifier); // down 31 px: -2.325 dB
        CHECK_THAT (host.value (1, "dynamic_range"), WithinAbs (6.5, 1.0e-4));
    }
    SECTION ("a double-click sets 0, as one undo step")
    {
        doubleClickOn (gain, host.onRing());
        CHECK_THAT (host.value (1, "dynamic_range"), WithinAbs (0.0, 1.0e-4));
        CHECK (history.undoSteps() == steps + 2);
        history.undo();
        CHECK_THAT (host.value (1, "dynamic_range"), WithinAbs (9.0, 1.0e-4));
    }
    SECTION ("hovering the ring shows Dynamic Range in the Gain knob's tooltip")
    {
        gain.mouseEnter (harness::mouseEvent (gain, host.onRing(), {}, host.onRing()));
        CHECK (gain.tooltipTitle() == "Dynamic Range");
        CHECK (host.ring().getTitle() == "Band 1 Dynamic Range");
        CHECK (gain.tooltipValue() == "+9.00 dB");
        const auto face = gain.getFaceCentre();
        gain.mouseMove (harness::mouseEvent (gain, face, {}, face));
        CHECK (gain.tooltipTitle() == "Band 1 Gain");
    }
}

TEST_CASE ("Alt with the arrows on the Gain knob, and the arrows on the ring, step Dynamic Range 1 dB, 0.5 dB with Shift, one undo step a press")
{
    DynamicEditor host;
    auto& history = host.processor.editHistory();
    const int alt = juce::ModifierKeys::altModifier, shift = juce::ModifierKeys::shiftModifier;
    auto& target = GENERATE (true, false) ? static_cast<juce::Component&> (host.gain()) : static_cast<juce::Component&> (host.ring());
    const int mods = &target == &host.gain() ? alt : 0;
    CAPTURE (target.getTitle());
    target.grabKeyboardFocus();
    REQUIRE (target.hasKeyboardFocus (false));
    const int steps = history.undoSteps();

    CHECK (host.press (withMods (juce::KeyPress::upKey, mods)));
    CHECK_THAT (host.value (1, "dynamic_range"), WithinAbs (-5.0, 1.0e-4));
    CHECK (host.press (withMods (juce::KeyPress::leftKey, mods | shift)));
    CHECK_THAT (host.value (1, "dynamic_range"), WithinAbs (-5.5, 1.0e-4));
    CHECK (history.undoSteps() == steps + 2);
    for (int repeat = 0; repeat < 4; ++repeat)
        host.hold (withMods (juce::KeyPress::downKey, mods));
    host.release();
    CHECK_THAT (host.value (1, "dynamic_range"), WithinAbs (-9.5, 1.0e-4));
    CHECK (history.undoSteps() == steps + 3);
    CHECK_THAT (host.value (1, "gain"), WithinAbs (0.0, 1.0e-4));
}

TEST_CASE ("The ring follows Gain in Tab's order, and is absent while Gain is unavailable")
{
    DynamicEditor host;
    const auto order = juce::KeyboardFocusTraverser().getAllComponents (host.editor.get());
    const auto gain = std::find (order.begin(), order.end(), &host.gain());
    REQUIRE (gain != order.end());
    REQUIRE (gain + 1 != order.end());
    CHECK (*(gain + 1) == &host.ring());
    CHECK (host.ring().getAccessibilityHandler()->getRole() == juce::AccessibilityRole::slider);

    host.set (1, "shape", 2.0f); // Low Cut
    host.settle (120);
    CHECK_FALSE (host.shows ("Band 1 Dynamic Range"));
    CHECK_FALSE (host.gain().isOnRing (host.onRing()));
}

TEST_CASE ("The ring's range is faint under Dynamics Bypass, and its Live Gain arc follows Live Gain but not under Dynamics Bypass, Bypass or Global Bypass")
{
    DynamicEditor host;
    auto& ring = host.ring();
    CHECK_THAT (ring.rangeAlpha(), WithinAbs (0.85, 1.0e-6));
    // Full-scale noise far above a -60 dB Threshold: Live Gain moves the whole range down.
    host.set (1, "threshold_auto", 0.0f);
    host.set (1, "threshold", static_cast<float> (eq1::parameterRanges::threshold.low));
    juce::Random random (1);
    const auto play = [&] {
        juce::AudioBuffer<float> buffer (2, 512);
        juce::MidiBuffer midi;
        for (int block = 0; block < 40; ++block)
        {
            for (int ch = 0; ch < 2; ++ch)
                for (int n = 0; n < 512; ++n)
                    buffer.setSample (ch, n, random.nextFloat() - 0.5f);
            host.processor.processBlock (buffer, midi);
        }
        host.settle (60);
    };
    play();
    REQUIRE (host.processor.liveGainDb (1) < -1.0);
    REQUIRE (ring.liveGainShown().has_value());
    CHECK_THAT (*ring.liveGainShown(), WithinAbs (host.processor.liveGainDb (1), 0.05));

    const juce::String hides = GENERATE ("band1_dynamics_bypass", "band1_bypass", "global_bypass");
    CAPTURE (hides);
    host.set (hides, 1.0f);
    play();
    CHECK_FALSE (ring.liveGainShown().has_value());
    if (hides == "band1_dynamics_bypass")
        CHECK_THAT (ring.rangeAlpha(), WithinAbs (0.3, 1.0e-6));
}

TEST_CASE ("The ring's Live Gain arc measures Live Gain's movement as Gain Scale plays it, and is absent before any audio is processed")
{
    DynamicEditor host;
    auto& ring = host.ring();
    host.set (1, "gain", 10.0f);
    host.settle (120);
    // Nothing processed yet: no movement to show.
    CHECK_FALSE (ring.liveGainShown().has_value());

    host.set ("gain_scale", 50.0f);
    host.set (1, "threshold_auto", 0.0f);
    const auto play = [&] (float level) {
        juce::Random random (1);
        juce::AudioBuffer<float> buffer (2, 512);
        juce::MidiBuffer midi;
        for (int block = 0; block < 40; ++block)
        {
            for (int ch = 0; ch < 2; ++ch)
                for (int n = 0; n < 512; ++n)
                    buffer.setSample (ch, n, level * (random.nextFloat() - 0.5f));
            host.processor.processBlock (buffer, midi);
        }
        host.settle (60);
    };

    SECTION ("dynamics idle: Live Gain is the scaled Gain, so no arc")
    {
        host.set (1, "threshold", 0.0f);
        play (0.0f);
        REQUIRE_THAT (host.processor.liveGainDb (1), WithinAbs (5.0, 0.01));
        CHECK_FALSE (ring.liveGainShown().has_value());
    }
    SECTION ("dynamics moving: the arc ends where the movement, unscaled, takes Gain")
    {
        host.set (1, "threshold", static_cast<float> (eq1::parameterRanges::threshold.low));
        play (1.0f);
        const double movement = host.processor.liveGainDb (1) - 5.0;
        REQUIRE (movement < -1.0);
        REQUIRE (ring.liveGainShown().has_value());
        CHECK_THAT (*ring.liveGainShown(), WithinAbs (10.0 + movement / 0.5, 0.1));
    }
}

TEST_CASE ("Dynamics Bypass keeps settings and the Band menu clears dynamics in one undo step")
{
    PanelEditor host;
    for (const juce::String title : { "Band 1 Clear Dynamics", "Band 1 Dynamics Bypass", "Hide Band 1 dynamics" })
        CHECK (host.findAll<juce::Component> ([&title] (juce::Component& c) { return c.getTitle() == title && c.isShowing(); }).empty());

    host.set (1, "dynamic_range", -6.0f);
    host.set (1, "threshold_auto", 0.0f);
    host.settle (300);
    auto& history = host.processor.editHistory();
    auto& bypass = host.control<staple::IconButton> ("Band 1 Dynamics Bypass");
    CHECK (bypass.isShowing());
    bypass.setToggleState (true, juce::sendNotificationSync); // as a click does
    host.settle (120);
    CHECK (host.value (1, "dynamics_bypass") == 1.0f);
    CHECK (bypass.isOff());

    CHECK_THAT (host.value (1, "dynamic_range"), WithinAbs (-6.0, 1.0e-4));
    bypass.setToggleState (false, juce::sendNotificationSync);
    host.settle (120);
    CHECK (host.findAll<juce::Button> ([] (juce::Button& b) { return b.getTitle() == "Band 1 Clear Dynamics"; }).empty());
    auto& node = host.control ("Band 1");
    node.grabKeyboardFocus();
    REQUIRE (node.hasKeyboardFocus (false));
    REQUIRE (host.press (withMods (juce::KeyPress::F10Key, juce::ModifierKeys::shiftModifier)));
    host.settle();
    CHECK (juce::PopupMenu::dismissAllActiveMenus());
    host.settle();
    const int steps = history.undoSteps();
    const auto clear = harness::actionOf (host.display.rightClickAt (host.at (1000.0)), "Clear Dynamics");
    REQUIRE (clear != nullptr);
    clear();
    CHECK (host.value (1, "dynamic_range") == 0.0f);
    CHECK (host.value (1, "dynamics_bypass") == 0.0f);
    CHECK (host.value (1, "threshold_auto") == 1.0f);
    CHECK (history.undoSteps() == steps + 1);
    host.settle (120);
    CHECK_FALSE (bypass.isShowing());
    history.undo();
    host.settle (120);
    CHECK_THAT (host.value (1, "dynamic_range"), WithinAbs (-6.0, 1.0e-4));
    CHECK (host.value (1, "threshold_auto") == 0.0f);
    CHECK (bypass.isShowing());
}

TEST_CASE ("The Band panel's Slope and Dynamics buttons are not repainted while the Band stays as it is, and are when its Shape changes")
{
    PanelEditor host;
    host.set (1, "dynamic_range", -6.0f);
    host.settleAnimations (300);
    auto& slope = harness::countRepaintsOf (host.control ("Band 1 Slope"));
    auto& dynamics = harness::countRepaintsOf (host.control ("Hide Band 1 dynamics"));
    host.settle (300);
    CHECK (slope.count == 0);
    CHECK (dynamics.count == 0);

    // A Low Cut offers its Slope, so the button is drawn enabled.
    host.set (1, "shape", 2.0f);
    host.settle (120);
    CHECK (slope.count > 0);
}

TEST_CASE ("The dynamics section opens and closes, widening the panel alone; it is absent on a Band that isn't dynamic")
{
    PanelEditor host;
    auto& panel = host.panel();
    const auto closed = panel.getBounds();
    const auto displayBounds = host.display.getBounds();
    CHECK_FALSE (host.findAll<plugkit::ui::eq::DynamicsSection> ().front()->isShowing());

    host.set (1, "dynamic_range", -6.0f);
    host.settleAnimations (400);
    auto& section = *host.findAll<plugkit::ui::eq::DynamicsSection>().front();
    // Open by default: wider by the section, about the same centre.
    CHECK (section.isShowing());
    CHECK (panel.isDynamicsOpen());
    CHECK (panel.getWidth() == eq1::BandPanel::openWidth);
    CHECK (std::abs (panel.getBounds().getCentreX() - closed.getCentreX()) <= 1);
    CHECK (panel.getBottom() == closed.getBottom());
    CHECK (host.display.getBounds() == displayBounds);
    // Between Gain and Q.
    const auto inPanel = [&panel] (juce::Component& c) { return panel.getLocalArea (c.getParentComponent(), c.getBounds()); };
    CHECK (section.getX() > host.control ("Band 1 Gain").getX());
    auto& q = host.control<staple::Knob> ("Band 1 Q");
    CHECK (section.getRight() < inPanel (q).getCentreX() - q.getFaceRadius());

    auto& chevron = host.control<juce::Button> ("Hide Band 1 dynamics");
    chevron.onClick();
    host.settleAnimations (400);
    CHECK_FALSE (section.isShowing());
    CHECK (panel.getBounds() == closed);
    CHECK (chevron.getTitle() == "Show Band 1 dynamics");
    // Remembered from Band to Band, and opened again.
    host.click (host.at (100.0));
    host.settle();
    host.click (host.at (1000.0));
    host.settleAnimations (300);
    CHECK_FALSE (section.isShowing());
    chevron.onClick();
    host.settleAnimations (400);
    CHECK (section.isShowing());

    // Absent once the Band isn't dynamic.
    host.set (1, "dynamic_range", 0.0f);
    host.settleAnimations (400);
    CHECK_FALSE (section.isShowing());
    CHECK (panel.getBounds() == closed);
}

TEST_CASE ("With the dynamics section open the slab grows 11 px up, its bottom where it was, and the top row and columns follow")
{
    PanelEditor host;
    host.editor->setSize (1200, 760);
    host.settle();
    auto& panel = host.panel();
    // Where a control is in the editor.
    const auto at = [&host] (juce::Component& c) { return host.editor->getLocalArea (&c, c.getLocalBounds()); };
    const auto near = [] (int actual, int expected) { return std::abs (actual - expected) <= 1; };
    // The slab (bell excluded), the top row, the Edge selectors and Slope, from the prototype (Main.dc.html).
    const auto check = [&] (int slabWidth, int slabHeight, int slabTop, int rowTop, int edgeTop, int slopeTop) {
        const auto slab = host.editor->getLocalArea (panel.getParentComponent(), panel.slabBounds());
        INFO ("slab " << slab.toString());
        CHECK (slab.getWidth() == slabWidth);
        CHECK (slab.getHeight() == slabHeight);
        CHECK (near (slab.getY(), slabTop));
        CHECK (slab.getBottom() == 628);
        for (auto* title : { "Band 1 Bypass", "Band 1 Solo", "Previous Band", "Next Band", "Band 1 Delete" })
        {
            INFO (title);
            CHECK (near (at (host.control (title)).getCentreY(), rowTop + 12));
        }
        for (auto* title : { "Band 1 Shape", "Band 1 Stereo Placement" })
        {
            INFO (title);
            CHECK (near (at (host.control (title)).getY(), edgeTop));
        }
        CHECK (near (at (host.control ("Band 1 Slope")).getY(), slopeTop));
    };
    check (492, 115, 513, 519, 544, 586);

    host.set (1, "dynamic_range", -6.0f);
    host.settleAnimations (400);
    REQUIRE (panel.isDynamicsOpen());
    check (634, 126, 502, 508, 539, 581);
    // The dynamics section inside the slab.
    auto& section = *host.findAll<plugkit::ui::eq::DynamicsSection>().front();
    CHECK (panel.slabBounds().contains (panel.getParentComponent()->getLocalArea (&section, section.getLocalBounds())));

    host.control<juce::Button> ("Hide Band 1 dynamics").onClick();
    host.settleAnimations (400);
    check (492, 115, 513, 519, 544, 586);
}

TEST_CASE ("The Threshold fader's top step is Auto: a double-click sets Auto, and a drag is one undo step across Threshold and Auto")
{
    DynamicEditor host;
    auto& history = host.processor.editHistory();
    auto& fader = host.control<staple::ThresholdFader> ("Band 1 Threshold");
    REQUIRE (host.value (1, "threshold_auto") == 1.0f);
    const float thumbAuto = fader.thumbCentreY (fader.autoPosition());
    CHECK_THAT (thumbAuto, WithinAbs (8.0, 1.0e-4)); // the top of the travel

    // A click doesn't move it.
    const juce::Point<float> middle { 13.0f, 40.0f };
    fader.mouseDown (harness::mouseEvent (fader, middle, leftButton, middle));
    fader.mouseUp (harness::mouseEvent (fader, middle, {}, middle));
    CHECK (host.value (1, "threshold_auto") == 1.0f);

    // Dragged down from Auto by half the travel: out of Auto, in one undo step.
    const int steps = history.undoSteps();
    dragOn (fader, { 13.0f, thumbAuto }, { 0.0f, 32.0f });
    CHECK (host.value (1, "threshold_auto") == 0.0f);
    CHECK_THAT (host.value (1, "threshold"), WithinAbs (3.0 - 63.0 / 2.0, 0.1));
    CHECK (history.undoSteps() == steps + 1);
    history.undo();
    CHECK (host.value (1, "threshold_auto") == 1.0f);
    history.redo();

    doubleClickOn (fader, middle);
    CHECK (host.value (1, "threshold_auto") == 1.0f);
    CHECK (history.undoSteps() == steps + 2);
}

TEST_CASE ("The Detection Level reaches the Threshold fader's thumb for the Threshold it equals, and never Auto")
{
    DynamicEditor host;
    auto& fader = host.control<staple::ThresholdFader> ("Band 1 Threshold");
    for (double level : { -60.0, -42.5, -12.0, 0.0 })
    {
        CAPTURE (level);
        CHECK_THAT (fader.levelTopY (level), WithinAbs (fader.thumbCentreY (level), 1.0e-4));
    }
    // Above 0 dB it stops at 0 dB, short of Auto; below the fader's bottom the track is empty.
    CHECK (fader.thumbCentreY (0.0) > fader.thumbCentreY (fader.autoPosition()));
    CHECK_THAT (fader.levelTopY (6.0), WithinAbs (fader.thumbCentreY (0.0), 1.0e-4));
    CHECK_THAT (fader.levelTopY (-70.0), WithinAbs (fader.getHeight(), 1.0e-4));
    CHECK_THAT (fader.levelTopY (eq1::levelFloorDb), WithinAbs (fader.getHeight(), 1.0e-4));
}

TEST_CASE ("Focused EQ auditions end on Space release or a focus change without a second click")
{
    DynamicEditor host;
    auto& solo = host.control<staple::IconButton> ("Band 1 Solo");
    auto& audition = host.control<staple::IconButton> ("Band 1 Detection Audition");
    const juce::KeyPress space (juce::KeyPress::spaceKey);
    solo.grabKeyboardFocus();
    REQUIRE (solo.hasKeyboardFocus (false));
    REQUIRE (host.hold (space));
    REQUIRE (host.hold (space));
    CHECK (host.processor.soloSlot() == 1);
    audition.grabKeyboardFocus();
    REQUIRE (audition.hasKeyboardFocus (false));
    CHECK (host.processor.soloSlot() == 0);
    host.release();
    REQUIRE (host.hold (space));
    CHECK (host.processor.detectionAuditionSlot() == 1);
    host.release();
    host.settle();
    CHECK (host.processor.detectionAuditionSlot() == 0);
    CHECK_FALSE (audition.isLit());
}

TEST_CASE ("A brief automated Global Bypass ends Detection Audition between editor frames", "[eq-monitor]")
{
    DynamicEditor host;
    auto& audition = host.control<staple::IconButton> ("Band 1 Detection Audition");
    REQUIRE (audition.keyPressed (juce::KeyPress (juce::KeyPress::spaceKey)));
    REQUIRE (host.processor.detectionAuditionSlot() == 1);
    std::thread automation ([&] {
        host.set ("global_bypass", 1.0f);
        host.set ("global_bypass", 0.0f);
    });
    automation.join();
    REQUIRE (host.settleUntil ([&] { return host.processor.detectionAuditionSlot() == 0; }));
    CHECK (audition.isEnabled());
    CHECK_FALSE (audition.isLit());
    audition.keyStateChanged (false);
    REQUIRE (audition.keyPressed (juce::KeyPress (juce::KeyPress::spaceKey)));
    CHECK (host.processor.detectionAuditionSlot() == 1);
    audition.keyStateChanged (false);
}

TEST_CASE ("Holding Detection Audition plays the detection signal and lights it; its release, a Band change and closing the editor let go")
{
    auto host = std::make_unique<DynamicEditor>();
    auto* audition = &host->control<staple::IconButton> ("Band 1 Detection Audition");
    const auto hold = [&] { audition->setState (juce::Button::buttonDown); };
    hold();
    CHECK (host->processor.detectionAuditionSlot() == 1);
    CHECK (audition->isLit());
    audition->setState (juce::Button::buttonNormal);
    CHECK (host->processor.detectionAuditionSlot() == 0);
    CHECK_FALSE (audition->isLit());

    SECTION ("a Band change")
    {
        hold();
        host->click (host->at (100.0));
        host->settle();
        CHECK (host->processor.detectionAuditionSlot() == 0);
    }
    SECTION ("closing the editor")
    {
        hold();
        auto& processor = host->processor;
        host->editor.reset();
        CHECK (processor.detectionAuditionSlot() == 0);
    }
}

TEST_CASE ("External detection reports an unavailable bus without treating silence as a disconnection")
{
    DynamicEditor host;
    auto& source = host.control<staple::IconButton> ("Band 1 Detection Source");
    auto& audition = host.control<staple::IconButton> ("Band 1 Detection Audition");
    const juce::KeyPress space (juce::KeyPress::spaceKey);
    auto* bus = host.processor.getBus (true, 1);
    REQUIRE (bus != nullptr);
    REQUIRE (bus->enable (false));
    source.onClick();
    host.settle();
    CHECK (staple::helpTextOf (source).contains ("no sidechain bus"));
    CHECK (source.isEnabled());
    CHECK (source.isLit());
    CHECK_FALSE (audition.isEnabled());
    CHECK_FALSE (audition.keyPressed (space));
    CHECK (host.processor.detectionAuditionSlot() == 0);
    CHECK (staple::helpTextOf (audition).contains ("Internal"));
    CHECK (audition.getDescription().contains ("sidechain bus"));

    SECTION ("switching back to Internal restores listening immediately")
    {
        source.onClick();
        CHECK_FALSE (source.isLit());
        CHECK (audition.isEnabled());
        REQUIRE (audition.keyPressed (space));
        CHECK (host.processor.detectionAuditionSlot() == 1);
        host.set (1, "detection_source", 1.0f);
        CHECK_FALSE (audition.isEnabled());
        CHECK (host.processor.detectionAuditionSlot() == 0);
    }
    SECTION ("a connected silent bus is available and losing it ends a held audition")
    {
        REQUIRE (bus->enable (true));
        REQUIRE (host.settleUntil ([&] { return audition.isEnabled(); }));
        CHECK (staple::helpTextOf (source).contains ("External uses"));
        CHECK (source.isLit());
        REQUIRE (audition.keyPressed (space));
        CHECK (host.processor.detectionAuditionSlot() == 1);
        REQUIRE (bus->enable (false));
        REQUIRE (host.settleUntil ([&] { return ! audition.isEnabled(); }));
        CHECK_FALSE (audition.isLit());
        CHECK (host.processor.detectionAuditionSlot() == 0);
        REQUIRE (bus->enable (true));
        REQUIRE (host.settleUntil ([&] { return audition.isEnabled(); }));
        CHECK_FALSE (audition.isLit());
        CHECK (host.processor.detectionAuditionSlot() == 0);
        REQUIRE (audition.keyPressed (space));
        CHECK (host.processor.detectionAuditionSlot() == 1);
        audition.keyStateChanged (false);
        CHECK (host.processor.detectionAuditionSlot() == 0);
    }
    SECTION ("reconnecting the send cannot override global bypass")
    {
        host.set ("global_bypass", 1.0f);
        REQUIRE (bus->enable (true));
        REQUIRE (host.settleUntil ([&] { return staple::helpTextOf (source).contains ("External uses"); }));
        CHECK_FALSE (audition.isEnabled());
        host.set ("global_bypass", 0.0f);
        CHECK (audition.isEnabled());
    }
}

TEST_CASE ("Detection Source and Detection Range switch with a click, each one undo step")
{
    DynamicEditor host;
    auto& history = host.processor.editHistory();
    const int steps = history.undoSteps();
    auto& source = host.control<staple::IconButton> ("Band 1 Detection Source");
    CHECK_FALSE (source.isLit());
    source.onClick();
    host.settle();
    CHECK (host.value (1, "detection_source") == 1.0f);
    CHECK (source.isLit());
    auto& range = host.control<juce::Button> ("Band 1 Detection Range");
    CHECK (range.getAccessibilityHandler()->getValueInterface()->getCurrentValueAsString() == "Band");
    range.onClick();
    host.settle();
    CHECK (host.value (1, "detection_range") == 1.0f);
    CHECK (range.getAccessibilityHandler()->getValueInterface()->getCurrentValueAsString() == "Free");
    CHECK (history.undoSteps() == steps + 2);
    // Attack and Release read Auto at their centres.
    CHECK (host.control<staple::Knob> ("Band 1 Attack").tooltipValue() == "Auto");
    CHECK (host.control<staple::Knob> ("Band 1 Release").tooltipValue() == "Auto");
}

TEST_CASE ("Hovering and pressing the Detection Range button light its translucent fill more opaque")
{
    DynamicEditor host;
    auto& range = host.control<juce::Button> ("Band 1 Detection Range");
    // The fill's alpha at the button's left edge, clear of its icon and text.
    const auto fillAlpha = [&range] (juce::Button::ButtonState state) {
        range.setState (state);
        const auto image = range.createComponentSnapshot (range.getLocalBounds(), true, 1.0f);
        return image.getPixelAt (3, image.getHeight() / 2).getAlpha();
    };
    const auto normal = fillAlpha (juce::Button::buttonNormal);
    const auto over = fillAlpha (juce::Button::buttonOver);
    const auto down = fillAlpha (juce::Button::buttonDown);
    CHECK (normal > 0);
    CHECK (over > normal);
    CHECK (down > over);
}

namespace
{
// A Dynamic Bell on a Free Detection Range from 120 Hz to 4.5 kHz.
struct FreeEditor : DynamicEditor
{
    FreeEditor()
    {
        set (1, "detection_range", 1.0f);
        set (1, "detection_low", 120.0f);
        set (1, "detection_high", 4500.0f);
        settle (120);
    }
    plugkit::ui::eq::DetectionRangeBar& bar() { return *findAll<plugkit::ui::eq::DetectionRangeBar>().front(); }
    juce::Slider& handle (const char* which) { return control<juce::Slider> (juce::String ("Band 1 Detection ") + which); }
};
} // namespace

TEST_CASE ("Hiding the dynamics panel while a Detection Audition is held releases it without changing settings")
{
    FreeEditor host;
    host.settleAnimations (400);
    const auto before = host.processor.hostSettings().read();
    CHECK (before.bands[0].detectionRange == eq1::DetectionRange::Free);
    CHECK_THAT (before.bands[0].detectionLow, WithinRel (120.0, 0.001));
    CHECK_THAT (before.bands[0].detectionHigh, WithinRel (4500.0, 0.001));
    const int undoSteps = host.processor.editHistory().undoSteps();
    auto& panel = host.panel();
    REQUIRE (panel.isDynamicsOpen());

    auto& audition = host.control<staple::IconButton> ("Band 1 Detection Audition");
    audition.grabKeyboardFocus();
    REQUIRE (audition.hasKeyboardFocus (false));
    audition.setState (juce::Button::buttonDown);
    REQUIRE (host.processor.detectionAuditionSlot() == 1);
    REQUIRE (audition.isLit());

    auto& hide = host.control<juce::Button> ("Hide Band 1 dynamics");
    hide.onClick();
    CHECK (host.processor.detectionAuditionSlot() == 0);
    CHECK_FALSE (audition.isLit());
    host.settleAnimations (400);
    CHECK_FALSE (panel.isDynamicsOpen());
    CHECK_FALSE (audition.hasKeyboardFocus (false));
    CHECK (host.processor.hostSettings().read() == before);
    CHECK (host.processor.editHistory().undoSteps() == undoSteps);

    host.control<juce::Button> ("Show Band 1 dynamics").onClick();
    host.settleAnimations (400);
    CHECK (panel.isDynamicsOpen());
    CHECK (host.processor.detectionAuditionSlot() == 0);
    CHECK_FALSE (audition.isLit());
    CHECK (host.processor.hostSettings().read() == before);
    CHECK (host.processor.editHistory().undoSteps() == undoSteps);
}

TEST_CASE ("The Detection Range bar shows on a Free Dynamic Band that isn't Bypassed, above the Band panel")
{
    PanelEditor host;
    auto& bar = *host.findAll<plugkit::ui::eq::DetectionRangeBar>().front();
    CHECK_FALSE (bar.isVisible());
    host.set (1, "detection_range", 1.0f);
    host.settle (120);
    CHECK_FALSE (bar.isVisible()); // not dynamic
    host.set (1, "dynamic_range", -6.0f);
    host.settle (120);
    CHECK (bar.isVisible());
    const auto& panel = host.panel();
    // 30 px above the slab's top, the bell excluded, with the dynamics section open and closed.
    const auto line = [&] { return juce::roundToInt (bar.getY() + bar.lineY()); };
    host.settleAnimations (400);
    REQUIRE (panel.isDynamicsOpen());
    CHECK (line() == panel.slabBounds().getY() - 30);
    CHECK (line() == host.display.getBottom() - 36 - 126 - 30);
    host.control<juce::Button> ("Hide Band 1 dynamics").onClick();
    host.settleAnimations (400);
    CHECK (line() == host.display.getBottom() - 36 - 115 - 30);
    host.control<juce::Button> ("Show Band 1 dynamics").onClick();
    host.settleAnimations (400);
    CHECK (bar.getX() == host.display.getX());
    CHECK (bar.getWidth() == host.display.getWidth());
    host.set (1, "bypass", 1.0f);
    host.settle (120);
    CHECK_FALSE (bar.isVisible());
    host.set (1, "bypass", 0.0f);
    host.settle (120);
    CHECK (bar.isVisible());
    host.click (host.at (100.0)); // a Low Cut
    host.settle (120);
    CHECK_FALSE (bar.isVisible());
}

TEST_CASE ("Dragging a Detection Range handle or the segment is one undo step, keeping low at most high / 1.25 within 20 Hz to 20 kHz")
{
    FreeEditor host;
    auto& bar = host.bar();
    auto& history = host.processor.editHistory();
    const int steps = history.undoSteps();
    auto& low = host.handle ("Low");
    auto& high = host.handle ("High");
    const auto centreOf = [] (juce::Component& c) { return c.getLocalBounds().getCentre().toFloat(); };
    const auto to = [&] (juce::Component& c, double frequency) { return juce::Point<float> (bar.xOf (frequency) - static_cast<float> (c.getX()), centreOf (c).y) - centreOf (c); };

    SECTION ("the low handle, stopped at high / 1.25")
    {
        dragOn (low, centreOf (low), to (low, 10000.0), {}, true);
        CHECK_THAT (host.value (1, "detection_low"), WithinAbs (4500.0 / 1.25, 1.0));
        CHECK (history.undoSteps() == steps + 1);
    }
    SECTION ("the high handle, stopped at 20 kHz")
    {
        dragOn (high, centreOf (high), to (high, 28000.0), {}, true);
        CHECK_THAT (host.value (1, "detection_high"), WithinAbs (20000.0, 1.0));
        CHECK (history.undoSteps() == steps + 1);
    }
    SECTION ("the segment moves both by one ratio, stopping at 20 Hz")
    {
        auto& segment = *host.findAll<plugkit::ui::eq::DetectionRangeBar::Segment>().front();
        CHECK (segment.getTitle() == "Band 1 Detection Range");
        CHECK (segment.valueText() == juce::String::fromUTF8 ("120 Hz \xe2\x80\x93 4.50 kHz"));
        const auto from = centreOf (segment);
        const double startFrequency = bar.frequencyAt (static_cast<float> (segment.getX()) + from.x);
        dragOn (segment, from, { bar.xOf (startFrequency * 2.0) - bar.xOf (startFrequency), 0.0f }, {}, true);
        CHECK_THAT (host.value (1, "detection_low"), WithinRel (240.0, 0.01));
        CHECK_THAT (host.value (1, "detection_high"), WithinRel (9000.0, 0.01));
        CHECK (history.undoSteps() == steps + 1);
        history.undo();
        CHECK_THAT (host.value (1, "detection_low"), WithinRel (120.0, 0.001));
        CHECK_THAT (host.value (1, "detection_high"), WithinRel (4500.0, 0.001));
        dragOn (segment, centreOf (segment), { -400.0f, 0.0f }, {}, true);
        CHECK_THAT (host.value (1, "detection_low"), WithinRel (20.0, 0.001));
        CHECK_THAT (host.value (1, "detection_high"), WithinRel (4500.0 * 20.0 / 120.0, 0.01));
    }
}

TEST_CASE ("Left and right on a Detection Range handle nudge it 1/6 octave, one undo step a press, within the bar's limits")
{
    FreeEditor host;
    auto& history = host.processor.editHistory();
    auto& high = host.handle ("High");
    high.grabKeyboardFocus();
    REQUIRE (high.hasKeyboardFocus (false));
    const int steps = history.undoSteps();
    CHECK (host.press (juce::KeyPress (juce::KeyPress::rightKey)));
    CHECK_THAT (host.value (1, "detection_high"), WithinRel (4500.0 * std::pow (2.0, 1.0 / 6.0), 0.001));
    CHECK (host.press (juce::KeyPress (juce::KeyPress::leftKey)));
    CHECK_THAT (host.value (1, "detection_high"), WithinRel (4500.0, 0.001));
    CHECK (history.undoSteps() == steps + 2);
    for (int repeat = 0; repeat < 30; ++repeat)
        host.hold (juce::KeyPress (juce::KeyPress::leftKey));
    host.release();
    CHECK (history.undoSteps() == steps + 3);
    CHECK_THAT (host.value (1, "detection_high"), WithinRel (120.0 * 1.25, 0.001));
    CHECK_FALSE (host.press (juce::KeyPress (juce::KeyPress::upKey)));
}

// Renders the editor at 1200 x 760 and 2x with the Band panel on a Bell, a Low Cut with Brickwall, a
// Bypassed Band, on mono, and on a Dynamic Bell with its dynamics section open, its Free Detection Range
// bar, and under Dynamics Bypass, for checking by hand against the prototype (harness::writeSnapshot).
TEST_CASE ("Band panel screenshots", "[.screens]")
{
    const auto save = [] (PanelEditor& host, const juce::String& name) {
        host.editor->setSize (1200, 760);
        host.settleAnimations (300);
        harness::writeSnapshot (*host.editor, "panel-" + name);
    };
    {
        PanelEditor host;
        host.set (1, "gain", 4.0f);
        save (host, "bell");
        host.click (host.at (100.0));
        host.set (2, "brickwall", 1.0f);
        save (host, "low-cut-brickwall");
        host.set (2, "bypass", 1.0f);
        save (host, "bypassed");
    }
    PanelEditor mono (true);
    mono.set (1, "shape", 8.0f); // Flat Tilt: no Slope, no Q
    save (mono, "mono-flat-tilt");
    FreeEditor dynamic;
    dynamic.set (1, "gain", 4.0f);
    dynamic.set (1, "dynamic_range", -9.0f);
    dynamic.set (1, "threshold_auto", 0.0f);
    dynamic.set (1, "threshold", -24.0f);
    // Noise through the plugin, so the Live Gain arc and the Detection Level show.
    juce::Random random (1);
    juce::AudioBuffer<float> buffer (2, 512);
    juce::MidiBuffer midi;
    for (int block = 0; block < 40; ++block)
    {
        for (int ch = 0; ch < 2; ++ch)
            for (int n = 0; n < 512; ++n)
                buffer.setSample (ch, n, 0.2f * (random.nextFloat() - 0.5f));
        dynamic.processor.processBlock (buffer, midi);
    }
    save (dynamic, "dynamic-free");
    dynamic.set (1, "dynamics_bypass", 1.0f);
    save (dynamic, "dynamics-bypass");
}
