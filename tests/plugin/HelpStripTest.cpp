// The help strip under the footer (plugkit's HelpStrip): what each of eq1's controls does, one control from each area.

#include "plugkit/ui/AnalyzerPopover.h"
#include "EditorHarness.h"
#include "FooterBar.h"
#include "plugkit/ui/HelpStrip.h"
#include "plugkit/ui/OutputMeter.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/controls/IconButton.h"
#include "plugkit/ui/staple/controls/SlideOutPanel.h"

#include <catch2/catch_test_macros.hpp>

namespace
{

struct HelpEditor : harness::OpenEq1Editor
{
    plugkit::ui::HelpStrip& strip = *harness::findChild<plugkit::ui::HelpStrip> (*editor);

    HelpEditor()
    {
        addBand (1, 1000.0f, 4.0f);
        set (1, "dynamic_range", -6.0f);
        display.selectBand (1);
        settle (50);
    }

    staple::Help pointAtOutputMeter()
    {
        harness::useLayout (processor, juce::AudioChannelSet::stereo());
        auto& meter = showing<plugkit::ui::OutputMeter>();
        REQUIRE (settleUntil ([&] { return meter.peakReadout().contains ("R "); }));
        return pointAt (meter);
    }

    // What the strip shows with the pointer on c.
    staple::Help pointAt (juce::Component& c)
    {
        strip.showHelpOf (&c);
        return strip.shown();
    }

    // What the strip shows with the pointer at position on the display.
    staple::Help pointAtDisplay (juce::Point<float> position)
    {
        display.mouseMove (mouseEvent (position, {}, position));
        return pointAt (display);
    }
};

} // namespace

TEST_CASE ("The help strip names the control under the pointer and says what it does, in each of the editor's areas")
{
    HelpEditor host;
    REQUIRE (host.strip.isOpen());

    // The Band panel, named as on screen rather than by its accessible title.
    CHECK (host.pointAt (host.showing ("Band 1 Gain")) == staple::Help { "Gain", "How much the Band boosts or cuts" });
    CHECK (host.pointAt (host.showing ("Band 1 Shape")).title == "Shape");
    CHECK (host.pointAt (host.showing ("Band 1 Bypass")).title == "Bypass");
    // The dynamics section.
    auto& threshold = *host.findAll<staple::ThresholdFader>().front();
    CHECK (host.pointAt (threshold).title == "Threshold");
    CHECK (host.pointAt (threshold).text.contains ("Gain"));
    const auto peak = host.pointAtOutputMeter();
    CHECK (peak.title == "Output Meter");
    CHECK (peak.text.endsWith ("dBFS"));
    // The footer.
    CHECK (host.pointAt (host.showing<eq1::GainScaleReadout>()).title == "Gain Scale");
    CHECK (host.pointAt (host.showing<plugkit::ui::AnalyzerButton>()).title == "Analyzer");
    CHECK (host.pointAt (host.showing ("Global Bypass")).title == "Global Bypass");
    // The Analyzer popover.
    host.showing<plugkit::ui::AnalyzerButton>().onClick();
    host.settleAnimations (300);
    CHECK (host.pointAt (host.showing ("Analyzer Pre-EQ")) == staple::Help { "Pre", "Shows the spectrum before the EQ" });
    CHECK (host.pointAt (host.showing ("Analyzer Peak Hold")).title == "Peak Hold");
}

TEST_CASE ("Band listening help follows a Space hold and Escape without moving the pointer")
{
    HelpEditor host;
    host.prepareStationaryHover();
    for (const auto* name : { "Band 1 Solo", "Band 1 Detection Audition" })
    {
        auto& button = host.showing<staple::IconButton> (name);
        const auto idle = host.pointAt (button);
        REQUIRE (idle.text.contains ("Space"));
        REQUIRE (button.keyPressed (juce::KeyPress (juce::KeyPress::spaceKey)));
        REQUIRE (host.settleUntil ([&] { return host.strip.shown().text.contains ("Esc"); }));
        CHECK (button.getDescription() == host.strip.shown().text);
        CHECK (button.getToggleState());
        REQUIRE (button.keyPressed (juce::KeyPress (juce::KeyPress::escapeKey)));
        CHECK_FALSE (button.getToggleState());
        CHECK (host.processor.soloSlot() == 0);
        CHECK (host.processor.detectionAuditionSlot() == 0);
        REQUIRE (host.settleUntil ([&] { return host.strip.shown() == idle; }));
        button.keyStateChanged (false);
    }
}

TEST_CASE ("On the display the help strip names a Band's handle and its Dynamic Range Handle, and explains the display elsewhere")
{
    HelpEditor host;
    const auto help = host.pointAtDisplay (host.at (1000.0, 4.0));
    CHECK (help.title == "Band 1");
    CHECK (help.text.contains ("Frequency"));
    // Gain + Dynamic Range: the ▲▼ handle.
    CHECK (host.pointAtDisplay (host.at (1000.0, -2.0)).title == "Dynamic Range");
    // Empty space, far from the Band: the display's own line.
    const auto empty = host.pointAtDisplay (host.at (30.0, 9.0));
    CHECK (empty.title == "EQ Display");
    CHECK (empty.text.contains ("Double-click to add a Band"));
    // Leaving the display takes the handle's help away.
    host.pointAtDisplay (host.at (1000.0, 4.0));
    host.display.mouseExit (host.mouseEvent (host.at (30.0, 9.0), {}, host.at (30.0, 9.0)));
    CHECK (host.pointAt (host.display).title == "EQ Display");
}

TEST_CASE ("eq1's own controls say what they do in the help strip, not in a Tooltip")
{
    HelpEditor host;
    host.showing<plugkit::ui::AnalyzerButton>().onClick();
    host.settleAnimations (300);
    juce::Component* controls[] = { &host.showing<plugkit::ui::AnalyzerButton>(), &host.showing<eq1::GainScaleReadout>(),
                                    &host.showing ("Analyzer Pre-EQ"), &host.showing ("Analyzer Peak Hold") };
    for (auto* control : controls)
    {
        CAPTURE (control->getTitle());
        auto* client = dynamic_cast<juce::SettableTooltipClient*> (control);
        REQUIRE (client != nullptr);
        CHECK (client->getTooltip().isEmpty());
        CHECK_FALSE (staple::helpAt (control).isEmpty());
    }
}

TEST_CASE ("Help strip screenshots", "[.screens]")
{
    HelpEditor host;
    host.editor->setSize (1200, 760);
    host.settleAnimations (300);
    host.pointAt (host.showing ("Band 1 Gain"));
    host.settle (50);
    harness::writeSnapshot (*host.editor, "help-strip-gain");
    host.pointAt (*host.findAll<staple::ThresholdFader>().front());
    host.settle (50);
    harness::writeSnapshot (*host.editor, "help-strip-threshold");
    // As a click on its chevron closes it.
    host.strip.setOpen (false);
    host.strip.onToggle (false);
    host.settleAnimations (300);
    REQUIRE_FALSE (host.strip.isOpen());
    harness::writeSnapshot (*host.editor, "help-strip-closed");
}

TEST_CASE ("Every control says what it does in the help strip, hidden panels' too")
{
    HelpEditor host;
    INFO (staple::describeControlsWithoutHelp (*host.editor, true));
    CHECK (staple::controlsWithoutHelp (*host.editor, true).empty());
}

TEST_CASE ("Snapshots: the help strip on the Output Meter", "[.screens]")
{
    HelpEditor host;
    host.pointAtOutputMeter();
    host.settleAnimations (300);
    harness::writeSnapshot (*host.editor, "help-output-meter", {}, 2.0f);
}
