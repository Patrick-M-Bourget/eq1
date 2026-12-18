#include "plugkit/ui/AnalyzerPopover.h"
#include "EqBands.h"
#include "EditorHarness.h"
#include "FooterBar.h"
#include "plugkit/ui/HeaderBar.h"
#include "plugkit/ui/OutputMeter.h"
#include "plugkit/ui/PresetBar.h"
#include "plugkit/ui/staple/controls/Knob.h"
#include "plugkit/ui/staple/controls/KnobTooltip.h"

#include <catch2/catch_test_macros.hpp>

#include <cstdlib>
#include <functional>
#include <optional>
#include <vector>

// Where Tooltips and Knob Readouts land in the open editor: centred below their control over its
// label, never over another control, and above only where there is no room below.

namespace
{

// The open editor, its Tooltips shown as JUCE shows them on a rest.
struct Tooltips : harness::OpenEq1Editor
{
    juce::TooltipWindow& window = *harness::findChild<juce::TooltipWindow> (*editor);

    // Shows c's Tooltip with the pointer resting at at, in c's coordinates (its centre without one), as
    // JUCE's rest does: getTipFor, then displayTip. JUCE's own timer reads the machine's real mouse, so
    // a test can't rest on c. Returns where the Tooltip shows, in the editor's coordinates.
    juce::Rectangle<int> tooltipOf (juce::Component& c, std::optional<juce::Point<int>> at = {})
    {
        window.getTipFor (c); // empty while the test isn't the foreground process; the tip itself is c's
        auto* client = dynamic_cast<juce::TooltipClient*> (&c);
        REQUIRE (client != nullptr);
        const auto tip = client->getTooltip();
        REQUIRE (tip.isNotEmpty());
        window.displayTip (c.localPointToGlobal (at.value_or (c.getLocalBounds().getCentre())), tip);
        REQUIRE (window.isVisible());
        return inEditor (window);
    }

    // Where every other showing button in parent is.
    std::vector<juce::Rectangle<int>> neighboursOf (juce::Component& c, juce::Component& parent)
    {
        std::vector<juce::Rectangle<int>> found;
        std::function<void (juce::Component&)> visit = [&] (juce::Component& p) {
            for (auto* child : p.getChildren())
            {
                if (child != &c && child->isShowing() && dynamic_cast<juce::Button*> (child) != nullptr)
                    found.push_back (inEditor (*child));
                visit (*child);
            }
        };
        visit (parent);
        return found;
    }

    // Band 1 a Dynamic Bell and Band 2 a Low Cut, with a Slope. Selects slot with its panel open, so for
    // Band 1 the dynamics icons and section show.
    void selectBand (int slot)
    {
        addBand (1, 1000.0f, 0.0f);
        addBand (2, 100.0f, 0.0f, 2.0f);
        set (1, "dynamic_range", -6.0f);
        settle();
        click (at (slot == 1 ? 1000.0 : 100.0));
        settleAnimations (300);
    }

    // The showing label reading text.
    juce::Label& label (const juce::String& text)
    {
        auto found = findAll<juce::Label> ([&text] (juce::Label& l) { return l.getText() == text && l.isShowing(); });
        INFO ("No label showing reads " << text);
        REQUIRE (found.size() == 1);
        return *found.front();
    }

    // Hovers the knob and returns where its Knob Readout shows.
    juce::Rectangle<int> readoutOf (staple::Knob& knob)
    {
        const auto centre = knob.getLocalBounds().getCentre().toFloat();
        knob.mouseEnter (harness::mouseEvent (knob, centre, {}, centre));
        REQUIRE (knob.isTooltipShown());
        return inEditor (*knob.getKnobTooltip());
    }

    juce::Rectangle<int> footer() { return inEditor (*harness::findChild<eq1::FooterBar> (*editor)); }
};

// t lies centred below c (within 1 px of its centre).
void checkCentredBelow (juce::Rectangle<int> t, juce::Rectangle<int> c)
{
    CHECK (t.getY() >= c.getBottom());
    CHECK (t.getY() <= c.getBottom() + 8);
    CHECK (std::abs (t.getCentreX() - c.getCentreX()) <= 1);
}

} // namespace

TEST_CASE ("A Band panel knob's Knob Readout covers its label from the label's top, clear of the dynamics icons and the footer")
{
    Tooltips host;
    host.selectBand (1);
    const juce::Rectangle<int> icons[] = { host.inEditor (host.showing ("Band 1 Clear Dynamics")),
                                           host.inEditor (host.showing ("Band 1 Dynamics Bypass")),
                                           host.inEditor (host.showing ("Hide Band 1 dynamics")) };
    const std::pair<const char*, const char*> knobs[] = { { "Band 1 Frequency", "FREQUENCY" }, { "Band 1 Gain", "GAIN" }, { "Band 1 Q", "Q" },
                                                          { "Band 1 Attack", "ATK" }, { "Band 1 Release", "REL" } };
    for (auto [title, labelText] : knobs)
    {
        CAPTURE (title);
        auto& knob = host.showing<staple::Knob> (title);
        const auto readout = host.readoutOf (knob);
        const auto label = host.inEditor (host.label (labelText));
        CHECK (readout.getY() == label.getY());
        CHECK (readout.getBottom() >= label.getBottom());
        CHECK (readout.getCentreX() == host.inEditor (knob).getCentreX());
        for (const auto& icon : icons)
            CHECK_FALSE (readout.intersects (icon));
        CHECK_FALSE (readout.intersects (host.footer()));
    }
}

TEST_CASE ("The Slope's Knob Readout sits below the Slope button, clear of the Shape selector, and types a value there")
{
    Tooltips host;
    host.selectBand (2);
    auto& slope = host.showing<staple::Knob> ("Band 2 Slope");
    std::function<void()> typeIn;
    const auto list = dynamic_cast<eq1::BandPanel::SlopeButton&> (slope).list();
    for (juce::PopupMenu::MenuItemIterator it (list); it.next();)
        if (it.getItem().text == juce::String::fromUTF8 ("Type a value\xe2\x80\xa6"))
            typeIn = it.getItem().action;
    REQUIRE (typeIn != nullptr);
    typeIn();
    REQUIRE (slope.isTooltipShown());
    auto& readout = *slope.getKnobTooltip();
    REQUIRE (readout.isEditing());
    const auto at = host.inEditor (readout);
    CHECK (at.getY() >= host.inEditor (slope).getBottom());
    CHECK_FALSE (at.intersects (host.inEditor (host.showing ("Band 2 Shape"))));
    CHECK_FALSE (at.intersects (host.footer()));
    CHECK (at.contains (host.inEditor (*readout.getEditor())));
}

TEST_CASE ("A header button's Tooltip sits centred below it, clear of the buttons beside it")
{
    Tooltips host;
    auto& header = *harness::findChild<plugkit::ui::HeaderBar> (*host.editor);
    auto& copy = *host.findAll<juce::Button> ([] (juce::Button& b) { return b.getName() == "Copy"; }).front();
    for (auto* button : { static_cast<juce::Component*> (&host.showing<plugkit::ui::CompareButton> ("A/B Compare")), static_cast<juce::Component*> (&copy) })
    {
        CAPTURE (button->getTitle());
        const auto tip = host.tooltipOf (*button);
        checkCentredBelow (tip, host.inEditor (*button));
        for (const auto& neighbour : host.neighboursOf (*button, header))
            CHECK_FALSE (tip.intersects (neighbour));
        host.window.hideTip();
    }
}

TEST_CASE ("The Preset name's Tooltip sits centred below the name, clear of the Preset arrows")
{
    Tooltips host;
    host.processor.loadPreset (host.processor.presetState(), "Vocal - Presence Lift");
    host.settle (300);
    auto& bar = *harness::findChild<plugkit::ui::PresetBar> (*host.editor);
    auto& name = host.showing<plugkit::ui::PresetNameButton>();
    const auto tip = host.tooltipOf (name);
    checkCentredBelow (tip, host.inEditor (name));
    for (const auto& neighbour : host.neighboursOf (name, bar))
        CHECK_FALSE (tip.intersects (neighbour));
}

TEST_CASE ("Global Bypass shows its tooltip below the header, inside the right edge")
{
    Tooltips host;
    auto& button = host.showing ("Global Bypass");
    const auto tip = host.tooltipOf (button);
    CHECK (tip.getY() >= host.inEditor (button).getBottom());
    CHECK (host.editor->getLocalBounds().contains (tip));
}

TEST_CASE ("A footer control's Tooltip sits centred above it, inside the window")
{
    Tooltips host;
    auto& footer = *harness::findChild<eq1::FooterBar> (*host.editor);
    // plugkit's controls that still have a Tooltip; eq1's own (the Analyzer button, Gain Scale) say what they do in
    // the help strip instead (HelpStripTest.cpp).
    juce::Component* controls[] = { &host.showing<plugkit::ui::OutputReadout>(),
                                    &host.showing<plugkit::ui::UiScaleMenu>() };
    for (auto* control : controls)
    {
        CAPTURE (control->getTitle());
        const auto tip = host.tooltipOf (*control);
        const auto at = host.inEditor (*control);
        CHECK (tip.getBottom() <= at.getY());
        CHECK (host.editor->getLocalBounds().contains (tip));
        if (tip.getX() > 0 && tip.getRight() < host.editor->getWidth())
            CHECK (std::abs (tip.getCentreX() - at.getCentreX()) <= 1);
        for (const auto& neighbour : host.neighboursOf (*control, footer))
            CHECK_FALSE (tip.intersects (neighbour));
        host.window.hideTip();
    }
}

TEST_CASE ("A Tooltip in the output popover sits centred below its toggle")
{
    // The Analyzer popover's toggles say what they do in the help strip instead (HelpStripTest.cpp).
    Tooltips host;
    host.showing<plugkit::ui::OutputReadout>().onClick();
    host.settleAnimations (300);
    auto& phaseInvert = host.showing ("Phase Invert");
    checkCentredBelow (host.tooltipOf (phaseInvert), host.inEditor (phaseInvert));
}

TEST_CASE ("The Output Meter's Tooltip sits left of the meter, centred on the pointer's height")
{
    Tooltips host;
    auto& meter = host.showing<plugkit::ui::OutputMeter>();
    const auto at = juce::Point<int> (meter.getWidth() / 2, meter.getHeight() / 3);
    const auto tip = host.tooltipOf (meter, at);
    const auto pointer = host.editor->getLocalPoint (&meter, at);
    CHECK (tip.getRight() <= host.inEditor (meter).getX());
    CHECK (std::abs (tip.getCentreY() - pointer.y) <= 1);
    CHECK (host.editor->getLocalBounds().contains (tip));
}

TEST_CASE ("At 150% UI Scale a header button's Tooltip still sits centred below it")
{
    Tooltips host;
    host.showing<plugkit::ui::UiScaleMenu>().pick (150);
    host.settle();
    REQUIRE (host.editor->getWidth() == 1800);
    auto& compare = host.showing<plugkit::ui::CompareButton> ("A/B Compare");
    const auto tip = host.tooltipOf (compare);
    const auto at = host.inEditor (compare);
    CHECK (tip.getY() >= at.getBottom());
    CHECK (tip.getY() <= at.getBottom() + 12);
    CHECK (std::abs (tip.getCentreX() - at.getCentreX()) <= 2);
}
