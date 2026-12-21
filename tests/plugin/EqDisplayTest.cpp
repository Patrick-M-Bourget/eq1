#include "EditorHarness.h"
#include "ClipboardBands.h"
#include "EqBands.h"
#include "DisplayRangeChip.h"
#include "Parameters.h"
#include "plugkit/ui/display/DisplayFades.h"
#include "staple/Tokens.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

using Catch::Matchers::WithinAbs;
using Catch::Matchers::WithinRel;
using harness::OpenEq1Editor;

TEST_CASE ("A right-click on the display never Solos, drags or starts a marquee", "[clipboard]")
{
    OpenEq1Editor host;
    host.addBand (1, 100.0f, 0.0f);
    host.addBand (2, 1000.0f, 0.0f);
    host.settle();
    // A right-click, or on macOS a Ctrl-click.
    const auto mods = GENERATE (juce::ModifierKeys (juce::ModifierKeys::rightButtonModifier),
                                juce::ModifierKeys (juce::ModifierKeys::ctrlModifier | juce::ModifierKeys::leftButtonModifier));
    if (! mods.isPopupMenu())
        SKIP ("Ctrl-click is a right-click on macOS only");

    // Held on Band 2's handle past the time a held handle Solos, then dragged.
    const auto handle = host.at (1000.0);
    host.display.mouseDown (host.mouseEvent (handle, mods, handle));
    host.settle (500);
    CHECK (host.processor.soloSlot() == 0);
    host.display.mouseDrag (host.mouseEvent (host.at (4000.0), mods, handle));
    CHECK_THAT (host.value (2, "frequency"), WithinRel (1000.0f, 1.0e-4f));
    host.display.mouseUp (host.mouseEvent (host.at (4000.0), mods.withoutMouseButtons(), handle));
    juce::PopupMenu::dismissAllActiveMenus();

    // Dragged from empty space across Band 1's handle: no marquee selects it, so Band 2, which the
    // right-click selected, is still the selection.
    host.drag (host.at (30.0).translated (0.0f, -40.0f), host.at (300.0).translated (0.0f, 40.0f), mods);
    juce::PopupMenu::dismissAllActiveMenus();
    host.display.grabKeyboardFocus();
    host.press (juce::KeyPress (juce::KeyPress::deleteKey));
    CHECK (host.value (1, "in_use") == 1.0f);
    CHECK (host.value (2, "in_use") == 0.0f);
}

TEST_CASE ("Cmd/Ctrl+A on the display selects every Band in use")
{
    OpenEq1Editor host;
    for (int slot : { 2, 5, 9 })
        host.addBand (slot, 100.0f * static_cast<float> (slot), 0.0f);
    host.settle();
    host.display.grabKeyboardFocus();

    CHECK (host.press (juce::KeyPress ('a', juce::ModifierKeys::commandModifier, 0)));
    host.press (juce::KeyPress (juce::KeyPress::deleteKey));
    for (int slot : { 2, 5, 9 })
        CHECK (host.value (slot, "in_use") == 0.0f);
}

namespace
{
// The display's tap for an eq1 Analysis Tap.
eq1::eq::Tap tapOf (eq1::AnalysisTap tap)
{
    return tap == eq1::AnalysisTap::PreEq ? eq1::eq::Tap::preEq : tap == eq1::AnalysisTap::PostEq ? eq1::eq::Tap::postEq : eq1::eq::Tap::sidechain;
}
} // namespace

namespace
{
// The system clipboard holding text for a test's length, and what it held before afterwards.
struct ClipboardHolding
{
    juce::String before = juce::SystemClipboard::getTextFromClipboard();
    explicit ClipboardHolding (const juce::String& text) { juce::SystemClipboard::copyTextToClipboard (text); }
    ~ClipboardHolding() { juce::SystemClipboard::copyTextToClipboard (before); }
};
} // namespace

TEST_CASE ("Cmd/Ctrl+V on the display keeps the key from the host with eq1's Bands on the clipboard, even with no free Band Slot", "[clipboard]")
{
    OpenEq1Editor host;
    // Every Band Slot in use, a third of an octave apart from 25 Hz.
    for (int slot = 1; slot <= eq1::numBandSlots; ++slot)
        host.addBand (slot, 25.0f * std::pow (2.0f, static_cast<float> (slot - 1) / 3.0f), 0.0f);
    host.settle();
    host.click (host.at (host.value (5, "frequency")));
    const auto steps = host.processor.editHistory().undoSteps();
    const auto paste = juce::KeyPress ('v', juce::ModifierKeys::commandModifier, 0);
    const auto parameterValues = [&host] {
        std::vector<float> values;
        for (const auto* parameter : host.processor.getParameters())
            values.push_back (parameter->getValue());
        return values;
    };
    const auto before = parameterValues();

    SECTION ("eq1's Bands: used, and nothing changes")
    {
        const auto bands = eq1::captureBands ({ eq1::BandSettings {} }).toXmlString();
        REQUIRE (eq1::clipboardBands (bands).size() == 1);
        const ClipboardHolding clipboard (bands);
        host.display.grabKeyboardFocus();
        CHECK (host.press (paste));
        CHECK (host.processor.editHistory().undoSteps() == steps);
        CHECK (parameterValues() == before);
    }
    SECTION ("Other text: passed on")
    {
        const ClipboardHolding clipboard ("some text");
        host.display.grabKeyboardFocus();
        CHECK_FALSE (host.press (paste));
    }

    // Band 5 is still the selection, alone.
    host.press (juce::KeyPress (juce::KeyPress::deleteKey));
    for (int slot = 1; slot <= eq1::numBandSlots; ++slot)
        CHECK (host.value (slot, "in_use") == (slot == 5 ? 0.0f : 1.0f));
}

namespace
{
// The display as the window shows it, over the window's background, drawn at 2x as on a Retina screen.
juce::Image snapshot (OpenEq1Editor& host)
{
    return host.editor->createComponentSnapshot (host.editor->getLocalArea (&host.display, host.display.getLocalBounds()), true, 2.0f);
}

// The brightest pixel in area (in the display's own pixels) of an image drawn at 2x.
float brightest (const juce::Image& image, juce::Rectangle<float> area)
{
    float most = 0.0f;
    const auto pixels = (area * 2.0f).getSmallestIntegerContainer().getIntersection (image.getBounds());
    for (int y = pixels.getY(); y < pixels.getBottom(); ++y)
        for (int x = pixels.getX(); x < pixels.getRight(); ++x)
            most = std::max (most, image.getPixelAt (x, y).getBrightness());
    return most;
}
} // namespace

TEST_CASE ("The display's edges fade, but not a handle or a label there")
{
    OpenEq1Editor host;
    host.processor.setAnalyzerSettings ({ .showPreEq = false, .showPostEq = false });
    // Its handle inside the left edge's fade.
    host.addBand (1, 12.0f, 0.0f);
    host.settle();
    const auto image = snapshot (host);
    const auto handle = host.at (12.0);
    REQUIRE (handle.x < plugkit::ui::display::DisplayFades::designFades.left);
    CHECK (brightest (image, juce::Rectangle<float> (4.0f, 4.0f).withCentre (handle.translated (0.0f, -6.0f))) > 0.8f);
    // "20k" inside the bottom's fade, at the bottom right.
    const auto width = static_cast<float> (host.display.getWidth()), height = static_cast<float> (host.display.getHeight());
    const auto x20k = host.at (20000.0).x;
    CHECK (brightest (image, { x20k - 40.0f, height - 24.0f, 30.0f, 14.0f }) > 0.5f);
    // The 0 dB line is faded at the very right edge, but not inside it.
    CHECK (brightest (image, { width - 2.0f, height / 2.0f - 1.0f, 2.0f, 2.0f }) < brightest (image, { width / 2.0f + 3.0f, height / 2.0f - 1.0f, 2.0f, 2.0f }));
}

TEST_CASE ("The display paints no background: the window shows through it, with no edge at its top or right")
{
    OpenEq1Editor host;
    host.processor.setAnalyzerSettings ({ .showPreEq = false, .showPostEq = false });
    host.processor.setOutputMeterShown (true);
    // However long the editor has run first: the resting ghost Bell fades in meanwhile, by as far as
    // the editor's ticks went (up to 0.25 s a tick under load).
    const auto settled = GENERATE (as<std::string> {}, "settle", "settle (1000)", "settleAnimations");
    CAPTURE (settled);
    if (settled == "settle")
        host.settle();
    else if (settled == "settle (1000)")
        host.settle (1000);
    else
        host.settleAnimations();

    // On its own, with no Band in use, most of the display is left clear.
    const auto alone = host.display.createComponentSnapshot (host.display.getLocalBounds(), true, 2.0f);
    int clear = 0;
    for (int y = 0; y < alone.getHeight(); y += 3)
        for (int x = 0; x < alone.getWidth(); x += 3)
            clear += alone.getPixelAt (x, y).getAlpha() == 0 ? 1 : 0;
    CHECK (clear > (alone.getWidth() / 3) * (alone.getHeight() / 3) / 2);

    // In the window, the display's first row and column match the window just outside them: above its
    // top, and in the gap before the Output Meter's rail on its right. The top is compared beside the
    // resting ghost Bell's line, which reaches the top row however far it has faded in (its curve and
    // glow stay at least peakClearance below it).
    constexpr float scale = 2.0f;
    REQUIRE (host.display.ghost().has_value());
    const auto ghostX = host.display.ghost()->x;
    const auto onTheGhostLine = [ghostX, scale] (int xInDisplay) { return std::abs (static_cast<float> (xInDisplay) / scale - ghostX) <= 2.0f; };
    const auto window = host.editor->createComponentSnapshot (host.editor->getLocalBounds(), true, scale);
    const auto display = (host.editor->getLocalArea (host.display.getParentComponent(), host.display.getBounds()).toFloat() * scale).toNearestInt();
    const auto difference = [&window] (juce::Point<int> a, juce::Point<int> b) {
        const auto ca = window.getPixelAt (a.x, a.y), cb = window.getPixelAt (b.x, b.y);
        return std::max ({ std::abs (ca.getRed() - cb.getRed()), std::abs (ca.getGreen() - cb.getGreen()), std::abs (ca.getBlue() - cb.getBlue()) });
    };
    int top = 0, right = 0;
    for (int x = display.getX() + 80; x < display.getRight() - 120; x += 5)
        if (! onTheGhostLine (x - display.getX()))
            top = std::max (top, difference ({ x, display.getY() }, { x, display.getY() - 1 }));
    for (int y = display.getY() + 40; y < display.getBottom() - 170; y += 5)
        right = std::max (right, difference ({ display.getRight() - 1, y }, { display.getRight(), y }));
    CHECK (top <= 2);
    CHECK (right <= 2);
}

namespace
{
// Where the display draws db at frequency, at a Display Range of +/-12 dB.
juce::Point<float> atDb (OpenEq1Editor& host, double frequency, double db)
{
    const auto half = static_cast<float> (host.display.getHeight()) * 0.5f;
    return { host.at (frequency).x, half - static_cast<float> (db) / 12.0f * (half - 9.0f) };
}

// The display's colour at a point, averaged over a 2 x 2 px square at 2x.
juce::Colour colourAt (const juce::Image& image, juce::Point<float> point)
{
    const auto p = (point * 2.0f).toInt();
    float r = 0, g = 0, b = 0;
    for (int dy = 0; dy < 2; ++dy)
        for (int dx = 0; dx < 2; ++dx)
        {
            const auto c = image.getPixelAt (p.x + dx, p.y + dy);
            r += c.getFloatRed();
            g += c.getFloatGreen();
            b += c.getFloatBlue();
        }
    return juce::Colour::fromFloatRGBA (r / 4, g / 4, b / 4, 1.0f);
}

void analyzerOff (OpenEq1Editor& host)
{
    host.processor.setAnalyzerSettings ({ .showPreEq = false, .showPostEq = false });
}
} // namespace

TEST_CASE ("A selected Dynamic Band shows a red wash between its curves at Gain and Gain + Dynamic Range, none under Dynamics Bypass")
{
    OpenEq1Editor host;
    analyzerOff (host);
    // Band 1 is blue; its curve at Gain is flat, at Gain + Dynamic Range a +12 dB bell.
    host.addBand (1, 1000.0f, 0.0f);
    host.set (1, "dynamic_range", 12.0f);
    host.settle();
    const auto inside = atDb (host, 1000.0, 6.0);
    // No red over the window's neutral background, whose blue is never below its red.
    const auto noWash = [] (juce::Colour c) { return c.getFloatRed() <= c.getFloatBlue(); };
    const auto unselected = colourAt (snapshot (host), inside);
    CHECK (noWash (unselected));

    host.click (host.at (1000.0));
    host.settle();
    const auto washed = colourAt (snapshot (host), inside);
    CHECK (washed.getFloatRed() > washed.getFloatBlue() + 0.05f);
    CHECK (washed.getFloatRed() > unselected.getFloatRed() + 0.1f);

    host.set (1, "dynamics_bypass", 1.0f);
    host.settle();
    CHECK (noWash (colourAt (snapshot (host), inside)));
}

TEST_CASE ("Global Bypass fades the curves to their bypassed style and the sum to 30 %, and back when it is turned off")
{
    OpenEq1Editor host;
    analyzerOff (host);
    host.addBand (1, 1000.0f, 6.0f);
    host.settle();
    // The sum curve on the Bell's skirt, an octave above it, away from the handle; the Band's fill under
    // the peak.
    const auto skirt = atDb (host, 2000.0, 5.5);
    const auto peak = juce::Rectangle<float> (skirt, atDb (host, 2000.0, 0.5)).expanded (1.0f, 0.0f);
    const auto fill = atDb (host, 1000.0, 3.0);
    const auto before = snapshot (host);
    const float sum = brightest (before, peak);
    const auto blueness = [] (juce::Colour c) { return c.getFloatBlue() - c.getFloatRed(); };
    const float fillBlue = blueness (colourAt (before, fill));
    REQUIRE (fillBlue > 0.03f);

    host.set (eq1::parameters::globalBypassId, 1.0f);
    host.settle (400);
    const auto bypassed = snapshot (host);
    CHECK (brightest (bypassed, peak) < sum * 0.5f);
    CHECK (blueness (colourAt (bypassed, fill)) < fillBlue * 0.5f);

    host.set (eq1::parameters::globalBypassId, 0.0f);
    host.settle (400);
    const auto back = snapshot (host);
    CHECK (brightest (back, peak) > sum * 0.95f);
    CHECK (blueness (colourAt (back, fill)) > fillBlue * 0.95f);
}

TEST_CASE ("Hovering a Band's handle lights its curve and fill, and they fade back when the mouse leaves")
{
    OpenEq1Editor host;
    analyzerOff (host);
    host.addBand (1, 1000.0f, 6.0f);
    host.settle();
    const auto fill = atDb (host, 1000.0, 3.0);
    const auto blue = [&] { return colourAt (snapshot (host), fill).getFloatBlue(); };
    const float resting = blue();

    const auto handle = atDb (host, 1000.0, 6.0);
    host.display.mouseMove (host.mouseEvent (handle, {}, handle));
    host.settle (400);
    const float lit = blue();
    CHECK (lit > resting + 0.04f);

    host.display.mouseExit (host.mouseEvent ({ 1.0f, 1.0f }, {}, { 1.0f, 1.0f }));
    host.settle (400);
    CHECK_THAT (blue(), Catch::Matchers::WithinAbs (resting, 0.01));
}

TEST_CASE ("A click on the Display Range chip with its menu open closes the menu, and picks nothing")
{
    OpenEq1Editor host;
    auto* chip = harness::findChild<eq1::DisplayRangeChip> (*host.editor);
    REQUIRE (chip != nullptr);
    juce::PopupMenu::dismissAllActiveMenus();
    chip->onClick();
    harness::clickOpenerOfOpenMenu (*chip);
    CHECK (harness::openMenu() == nullptr);
    CHECK (host.processor.displayRangeDb() == 12);
}

TEST_CASE ("The Display Range chip reads the range, sets it from its menu, follows auto-zoom, and is named Display Range")
{
    OpenEq1Editor host;
    const juce::String pm = juce::String::charToString (0x00B1);
    auto* chip = harness::findChild<eq1::DisplayRangeChip> (*host.editor);
    REQUIRE (chip != nullptr);
    CHECK (chip->getButtonText() == pm + "12 dB");
    auto* handler = chip->getAccessibilityHandler();
    REQUIRE (handler != nullptr);
    CHECK (handler->getTitle() == "Display Range");
    CHECK (handler->getValueInterface()->getCurrentValueAsString() == pm + "12 dB");
    // Top right of the display, 6 px in and 8 px down, 24 px tall.
    const auto display = host.display.getBoundsInParent();
    CHECK (chip->getRight() == display.getRight() - 6);
    CHECK (chip->getY() == display.getY() + 8);
    CHECK (chip->getHeight() == 24);

    // Its menu: the three ranges, the current one ticked; picking one sets it.
    const auto menu = chip->menu();
    std::vector<juce::String> items;
    for (juce::PopupMenu::MenuItemIterator it (menu); it.next();)
    {
        auto& item = it.getItem();
        items.push_back (item.text);
        CHECK (item.isTicked == (item.text == pm + "12 dB"));
        if (item.text == pm + "30 dB")
            item.action();
    }
    CHECK (items == std::vector<juce::String> { pm + "6 dB", pm + "12 dB", pm + "30 dB" });
    CHECK (host.processor.displayRangeDb() == 30);
    host.settle (300);
    CHECK (chip->getButtonText() == pm + "30 dB");

    // Auto-zoom shows on it too.
    host.processor.setDisplayRangeDb (6);
    host.settle (300);
    CHECK (chip->getButtonText() == pm + "6 dB");
    host.addBand (1, 1000.0f, 10.0f);
    host.settle (300);
    CHECK (chip->getButtonText() == pm + "12 dB");
}

TEST_CASE ("A click inside a Band's filled curve selects it, the smallest curve there winning, Bypassed Bands included; a click on empty space clears the selection")
{
    OpenEq1Editor host;
    analyzerOff (host);
    host.addBand (1, 1000.0f, 9.0f);
    host.addBand (2, 1000.0f, 3.0f);
    host.set (2, "bypass", 1.0f);
    host.addBand (3, 100.0f, -6.0f);
    host.settle();
    const auto& selected = host.display.selection();

    // Inside both Bells: Band 2's, the smaller there, wins although it is Bypassed.
    host.click (atDb (host, 1000.0, 1.5));
    CHECK (selected == std::set<int> { 2 });
    // Inside Band 1's alone, above Band 2's peak.
    host.click (atDb (host, 1000.0, 6.0));
    CHECK (selected == std::set<int> { 1 });
    // Inside the cut, below 0 dB.
    host.click (atDb (host, 100.0, -3.0));
    CHECK (selected == std::set<int> { 3 });
    // Above Band 1's peak, and below 0 dB under the Bells: empty space.
    host.click (atDb (host, 1000.0, 11.0));
    CHECK (selected.empty());
    host.click (atDb (host, 100.0, -3.0));
    host.click (atDb (host, 1000.0, -4.0));
    CHECK (selected.empty());
    // Where every curve is under 0.4 dB, none counts, even within 0.3 dB of 0 dB.
    host.click (atDb (host, 15000.0, 0.1));
    CHECK (selected.empty());
}

TEST_CASE ("Bypassed handles remain selectable but resist drags and nudges")
{
    OpenEq1Editor host;
    host.addBand (1, 1000.0f, 0.0f);
    host.set (1, "bypass", 1.0f);
    host.settle();
    host.drag (host.at (1000.0), host.at (2000.0), juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier));
    CHECK (host.display.selection() == std::set<int> { 1 });
    host.display.grabKeyboardFocus();
    host.press (juce::KeyPress (juce::KeyPress::upKey));
    CHECK_THAT (host.value (1, "frequency"), WithinRel (1000.0f, 1.0e-4f));
    CHECK_THAT (host.value (1, "gain"), WithinAbs (0.0f, 1.0e-4f));
}

TEST_CASE ("A drag from empty space draws a marquee that selects the Bands inside it")
{
    OpenEq1Editor host;
    analyzerOff (host);
    host.addBand (1, 100.0f, 0.0f);
    host.addBand (2, 1000.0f, 0.0f);
    host.addBand (3, 10000.0f, 0.0f);
    host.settle();
    host.drag (atDb (host, 50.0, 6.0), atDb (host, 2000.0, -6.0), juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier));
    CHECK (host.display.selection() == std::set<int> { 1, 2 });
}

TEST_CASE ("Right after Split, a drag from the split Band's handle moves one half away and leaves the other")
{
    OpenEq1Editor host;
    analyzerOff (host);
    host.addBand (1, 1000.0f, 3.0f);
    host.settle();
    REQUIRE (host.processor.isStereoPlacementAvailable());
    // Both halves' handles sit where the Stereo Band's did; the drag takes whichever the display picks.
    const auto handle = host.at (1000.0, 3.0);
    const auto split = harness::actionOf (host.display.rightClickAt (handle), "Split");
    REQUIRE (split != nullptr);
    split();
    REQUIRE (host.value (2, "in_use") == 1.0f);
    host.settle();

    host.drag (handle, host.at (4000.0, 9.0), juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier));
    const auto moved = [&host] (int slot) { return std::abs (host.value (slot, "frequency") - 1000.0f) > 1.0f; };
    CHECK (moved (1) != moved (2));
    const int movedHalf = moved (1) ? 1 : 2, stayedHalf = moved (1) ? 2 : 1;
    CHECK_THAT (host.value (stayedHalf, "frequency"), WithinRel (1000.0f, 1.0e-4f));
    CHECK_THAT (host.value (stayedHalf, "gain"), WithinAbs (3.0f, 1.0e-4f));
    CHECK (host.value (movedHalf, "gain") > 6.0f);
}

TEST_CASE ("A marquee drag tells the Band panel about the selection only when the Band it shows changes")
{
    OpenEq1Editor host;
    analyzerOff (host);
    host.addBand (1, 100.0f, 0.0f);
    host.addBand (2, 1000.0f, 0.0f);
    host.addBand (3, 10000.0f, 0.0f);
    host.settle();
    std::vector<int> shown;
    host.display.onSelectionChanged = [&shown, panel = host.display.onSelectionChanged] (int slot) {
        shown.push_back (slot);
        panel (slot);
    };
    const juce::ModifierKeys left (juce::ModifierKeys::leftButtonModifier);
    const auto from = atDb (host, 50.0, 6.0);
    host.display.mouseDown (host.mouseEvent (from, left, from));
    // Across the three Bands, a mouse move at a time, and back over the last one.
    for (const double frequency : { 60.0, 150.0, 200.0, 500.0, 1500.0, 3000.0, 15000.0, 18000.0, 12000.0 })
        host.display.mouseDrag (host.mouseEvent (atDb (host, frequency, -6.0), left, from));
    host.display.mouseUp (host.mouseEvent (atDb (host, 12000.0, -6.0), {}, from));
    CHECK (host.display.selection() == std::set<int> { 1, 2, 3 });
    CHECK (shown == std::vector<int> { 1, 2, 3 });
}

namespace
{
// Plays a sine of amplitude at frequency into every input, the Sidechain's included, for about
// milliseconds, letting the editor tick as it plays.
void playTone (OpenEq1Editor& host, double frequency, double amplitude, int milliseconds)
{
    double phase = 0.0;
    auto& processor = host.processor;
    juce::AudioBuffer<float> buffer (processor.getTotalNumInputChannels(), 512);
    juce::MidiBuffer midi;
    for (int elapsed = 0; elapsed < milliseconds; elapsed += 20)
    {
        for (int block = 0; block < 2; ++block)
        {
            for (int n = 0; n < 512; ++n, phase += 2.0 * juce::MathConstants<double>::pi * frequency / 48000.0)
                for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
                    buffer.setSample (ch, n, static_cast<float> (amplitude * std::sin (phase)));
            processor.processBlock (buffer, midi);
        }
        host.settle (20);
    }
}
} // namespace

TEST_CASE ("Spectrum Grab: a drag from the spectrum's line adds a Band at its peak")
{
    OpenEq1Editor host;
    auto& processor = host.processor;
    processor.setAnalyzerSettings ({ .showPreEq = false, .showPostEq = true });
    processor.prepareToPlay (48000.0, 512);
    // A loud 1 kHz sine, so the spectrum's line peaks there.
    playTone (host, 1000.0, 0.5, 600);
    // Down the display at 1 kHz until a press there grabs: only the spectrum's line does.
    const auto x = host.at (1000.0).x;
    const juce::ModifierKeys left (juce::ModifierKeys::leftButtonModifier);
    for (float y = 20.0f; y < static_cast<float> (host.display.getHeight()) && host.value (1, "in_use") == 0.0f; y += 6.0f)
        host.drag ({ x, y }, { x, y + 20.0f }, left);
    REQUIRE (host.value (1, "in_use") == 1.0f);
    CHECK_THAT (host.value (1, "frequency"), WithinRel (1000.0f, 0.1f));
    CHECK (host.display.selection() == std::set<int> { 1 });
}

TEST_CASE ("A spectrum turned back on starts afresh from silence, showing none of what played before it was turned off")
{
    OpenEq1Editor host;
    harness::useLayout (host.processor, juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo());
    const auto tap = GENERATE (eq1::AnalysisTap::PreEq, eq1::AnalysisTap::PostEq, eq1::AnalysisTap::Sidechain);
    CAPTURE (static_cast<int> (tap));
    const eq1::AnalyzerSettings shown { .showPreEq = tap == eq1::AnalysisTap::PreEq,
                                        .showPostEq = tap == eq1::AnalysisTap::PostEq,
                                        .showSidechain = tap == eq1::AnalysisTap::Sidechain,
                                        .tiltDbPerOctave = 0.0,
                                        .peakHold = false };
    const auto& spectrum = host.display.spectrum (tapOf (tap));
    // A 1 kHz tone at -6 dB, shown.
    host.processor.setAnalyzerSettings (shown);
    playTone (host, 1000.0, 0.5, 1000);
    REQUIRE (spectrum.levelDb (1000.0, 0.0) > -10.0);

    // Turned off while a 5 kHz tone plays for longer than Medium's 300 ms, then on again.
    host.processor.setAnalyzerSettings ({ .showPreEq = false, .showPostEq = false });
    playTone (host, 5000.0, 0.5, 1000);
    host.processor.setAnalyzerSettings (shown);
    const int ticked = host.editorTick().count();
    REQUIRE (host.settleUntil ([&] { return host.editorTick().count() > ticked; }));
    // The first frame shows none of the 1 kHz tone, only the 5 kHz one rising from silence.
    CHECK (spectrum.levelDb (1000.0, 0.0) < -60.0);
    CHECK (spectrum.levelDb (5000.0, 0.0) < -6.0);

    // It then reaches the 5 kHz tone's level.
    playTone (host, 5000.0, 0.5, 1500);
    CHECK (spectrum.levelDb (spectrum.peakNear (5000.0), 0.0) > -10.0);
    CHECK (spectrum.levelDb (1000.0, 0.0) < -60.0);
}

TEST_CASE ("Hovering inside a Band's filled curve lights it, as hovering its handle does")
{
    OpenEq1Editor host;
    analyzerOff (host);
    host.addBand (1, 1000.0f, 6.0f);
    host.settle();
    const auto fill = atDb (host, 1000.0, 3.0);
    const auto blue = [&] { return colourAt (snapshot (host), fill).getFloatBlue(); };
    const float resting = blue();
    const auto inside = atDb (host, 1200.0, 2.0);
    host.display.mouseMove (host.mouseEvent (inside, {}, inside));
    host.settle (400);
    CHECK (blue() > resting + 0.04f);
}

namespace
{
// The focusable element for Band slot's Dynamic Range Handle, if shown.
juce::Component* dynamicRangeHandleElement (OpenEq1Editor& host, int slot)
{
    const auto name = "Band " + juce::String (slot) + " Dynamic Range Handle";
    return harness::findChild<juce::Component> (host.display, [&] (juce::Component& c) { return c.getName() == name && c.isVisible(); });
}
} // namespace

TEST_CASE ("Dragging a Dynamic Range Handle sets the stored Dynamic Range so its heard end follows the mouse, as one undo step, and never Solos or selects")
{
    OpenEq1Editor host;
    analyzerOff (host);
    host.addBand (1, 1000.0f, 3.0f);
    host.set (1, "dynamic_range", 6.0f);
    host.addBand (2, 1000.0f, 0.0f, 1.0f); // a Low Shelf, never Dynamic, sharing the Frequency
    host.settle();
    const juce::ModifierKeys left (juce::ModifierKeys::leftButtonModifier);
    auto& history = host.processor.editHistory();

    SECTION ("at Gain Scale 100 %")
    {
        const auto dynamicRangeHandle = atDb (host, 1000.0, 9.0);
        host.display.mouseDown (host.mouseEvent (dynamicRangeHandle, left, dynamicRangeHandle));
        host.settle (500);
        CHECK (host.processor.soloSlot() == 0);
        host.display.mouseDrag (host.mouseEvent (atDb (host, 1000.0, 7.0), left, dynamicRangeHandle));
        host.display.mouseDrag (host.mouseEvent (atDb (host, 1000.0, 11.0), left, dynamicRangeHandle));
        host.display.mouseUp (host.mouseEvent (atDb (host, 1000.0, 11.0), {}, dynamicRangeHandle));
        CHECK_THAT (host.value (1, "dynamic_range"), WithinAbs (8.0, 1.0e-4));
        CHECK_THAT (host.value (1, "gain"), WithinAbs (3.0, 1.0e-4));
        CHECK_THAT (host.value (1, "frequency"), WithinRel (1000.0f, 1.0e-4f));
    }
    SECTION ("at Gain Scale 50 %: heard at +1.5 dB with +3 dB of range, dragged to -2 dB heard")
    {
        host.set (eq1::parameters::gainScaleId, 50.0f);
        host.settle();
        host.drag (atDb (host, 1000.0, 4.5), atDb (host, 1000.0, -2.0), left);
        CHECK_THAT (host.value (1, "dynamic_range"), WithinAbs (-7.0, 1.0e-4));
    }
    CHECK (history.undoSteps() == 1);
    // Pressing the Dynamic Range Handle selected its Band, and nothing else: no marquee, no Band moved.
    CHECK (host.display.selection() == std::set<int> { 1 });
    history.undo();
    CHECK_THAT (host.value (1, "dynamic_range"), WithinAbs (6.0, 1.0e-4));
}

TEST_CASE ("A selected Band with Gain and no Dynamic Range has a Dynamic Range Handle 26 px below its handle, which drags a range out")
{
    OpenEq1Editor host;
    analyzerOff (host);
    host.addBand (1, 1000.0f, 0.0f);
    host.settle();
    CHECK (dynamicRangeHandleElement (host, 1) == nullptr);
    host.click (atDb (host, 1000.0, 0.0));
    host.settle();
    REQUIRE (dynamicRangeHandleElement (host, 1) != nullptr);
    const auto dynamicRangeHandle = atDb (host, 1000.0, 0.0).translated (0.0f, 26.0f);
    // Dragged 3 dB down from where it sits.
    host.drag (dynamicRangeHandle, dynamicRangeHandle.translated (0.0f, atDb (host, 1000.0, -3.0).y - atDb (host, 1000.0, 0.0).y), juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier));
    CHECK_THAT (host.value (1, "dynamic_range"), WithinAbs (-3.0, 1.0e-4));
}

TEST_CASE ("A double-click on a Dynamic Range Handle sets the Dynamic Range to 0, as one undo step")
{
    OpenEq1Editor host;
    analyzerOff (host);
    host.addBand (1, 1000.0f, 3.0f);
    host.set (1, "dynamic_range", 6.0f);
    host.settle();
    const auto dynamicRangeHandle = atDb (host, 1000.0, 9.0);
    host.click (dynamicRangeHandle);
    host.click (dynamicRangeHandle);
    host.display.mouseDoubleClick (host.mouseEvent (dynamicRangeHandle, {}, dynamicRangeHandle));
    CHECK_THAT (host.value (1, "dynamic_range"), WithinAbs (0.0, 1.0e-4));
    CHECK (host.value (2, "in_use") == 0.0f);
    CHECK (host.processor.editHistory().undoSteps() == 1);
}

TEST_CASE ("A focused Dynamic Range Handle steps the range 1 dB per arrow, 0.5 dB with Shift, a press or a held key being one undo step")
{
    OpenEq1Editor host;
    host.addBand (1, 1000.0f, 3.0f);
    host.set (1, "dynamic_range", 6.0f);
    host.settle();
    auto* dynamicRangeHandle = dynamicRangeHandleElement (host, 1);
    REQUIRE (dynamicRangeHandle != nullptr);
    dynamicRangeHandle->grabKeyboardFocus();
    auto& history = host.processor.editHistory();

    host.press (juce::KeyPress (juce::KeyPress::upKey));
    CHECK_THAT (host.value (1, "dynamic_range"), WithinAbs (7.0, 1.0e-4));
    host.press (harness::withShift (juce::KeyPress (juce::KeyPress::downKey)));
    CHECK_THAT (host.value (1, "dynamic_range"), WithinAbs (6.5, 1.0e-4));
    CHECK (history.undoSteps() == 2);
    host.hold (juce::KeyPress (juce::KeyPress::downKey));
    host.hold (juce::KeyPress (juce::KeyPress::downKey));
    host.hold (juce::KeyPress (juce::KeyPress::downKey));
    host.release();
    CHECK_THAT (host.value (1, "dynamic_range"), WithinAbs (3.5, 1.0e-4));
    CHECK (history.undoSteps() == 3);
    // The Band itself didn't move.
    CHECK_THAT (host.value (1, "gain"), WithinAbs (3.0, 1.0e-4));
    // A screen reader reads it as the Band's Dynamic Range Handle.
    auto* handler = dynamicRangeHandle->getAccessibilityHandler();
    REQUIRE (handler != nullptr);
    CHECK (handler->getTitle() == "Band 1 Dynamic Range Handle");
    CHECK (handler->getValueInterface()->getCurrentValueAsString() == "+3.50 dB");
}

TEST_CASE ("A handle takes a press within 9 px of its centre, and a Dynamic Band's handle has no Dynamic Range ring around it")
{
    OpenEq1Editor host;
    analyzerOff (host);
    host.addBand (1, 1000.0f, 0.0f);
    host.set (1, "dynamic_range", 24.0f);
    host.settle();
    const auto centre = atDb (host, 1000.0, 0.0);
    // Where the ring went: 14 px up and to the right of the handle, which the ring reached at +24 dB,
    // clear of the sum curve along 0 dB.
    const auto ring = colourAt (snapshot (host), centre.translated (10.0f, -10.0f));
    CHECK (ring.getFloatRed() < 0.2f);

    // 8.5 px off to the left: a press on the handle, which selects it and drags it.
    host.drag (centre.translated (-8.5f, 0.0f), host.at (2000.0).translated (-8.5f, 0.0f), juce::ModifierKeys (juce::ModifierKeys::leftButtonModifier));
    CHECK_THAT (host.value (1, "frequency"), WithinRel (2000.0f, 0.01f));
}

TEST_CASE ("The ghost Bell follows the mouse over empty space, rests at 1 kHz with no Bands, and hides over a handle, a Dynamic Range Handle or a curve, under a menu and with every Band Slot in use")
{
    OpenEq1Editor host;
    analyzerOff (host);
    host.settle();
    const auto move = [&] (juce::Point<float> to) { host.display.mouseMove (host.mouseEvent (to, {}, to)); };

    // No Bands, and the mouse elsewhere: resting at 1 kHz, half the range up.
    REQUIRE (host.display.ghost().has_value());
    CHECK_THAT (host.display.ghost()->frequency, WithinRel (1000.0, 1.0e-3));
    CHECK_THAT (host.display.ghost()->gain, WithinAbs (6.0, 1.0e-3));

    host.addBand (1, 1000.0f, 6.0f);
    host.settle();
    host.display.mouseExit (host.mouseEvent ({ 1.0f, 1.0f }, {}, { 1.0f, 1.0f }));
    CHECK_FALSE (host.display.ghost().has_value());
    // Over empty space it follows the mouse.
    move (atDb (host, 100.0, -5.0));
    REQUIRE (host.display.ghost().has_value());
    CHECK_THAT (host.display.ghost()->frequency, WithinRel (100.0, 1.0e-3));
    CHECK_THAT (host.display.ghost()->gain, WithinAbs (-5.0, 1.0e-3));
    // Over the handle, the curve and the selected Band's Dynamic Range Handle, none.
    move (atDb (host, 1000.0, 6.0));
    CHECK_FALSE (host.display.ghost().has_value());
    move (atDb (host, 1000.0, 3.0));
    CHECK_FALSE (host.display.ghost().has_value());
    host.click (atDb (host, 1000.0, 6.0));
    move (atDb (host, 1000.0, 6.0).translated (0.0f, 26.0f));
    CHECK_FALSE (host.display.ghost().has_value());

    // Under a menu, none.
    move (atDb (host, 100.0, -5.0));
    juce::PopupMenu menu;
    menu.addItem (1, "Item");
    menu.showMenuAsync ({});
    CHECK_FALSE (host.display.ghost().has_value());
    juce::PopupMenu::dismissAllActiveMenus();
    host.settle();
    // Desktop's timer may have moved the pointer to the machine's real mouse meanwhile: back to empty space.
    move (atDb (host, 100.0, -5.0));
    CHECK (host.display.ghost().has_value());

    // With all 24 Band Slots in use, none.
    for (int slot = 2; slot <= 24; ++slot)
        host.addBand (slot, 20.0f, 0.0f, 1.0f);
    host.settle();
    move (atDb (host, 100.0, -5.0));
    CHECK_FALSE (host.display.ghost().has_value());
}

namespace
{
// The mouse moving over the display at to for 800 ms, so the ghost Bell there has faded fully in.
void hoverUntilGhostShown (OpenEq1Editor& host, juce::Point<float> to)
{
    for (int step = 0; step < 8; ++step)
    {
        host.display.mouseMove (host.mouseEvent (to, {}, to));
        host.settle (100);
    }
    host.display.mouseMove (host.mouseEvent (to, {}, to));
}
} // namespace

TEST_CASE ("The ghost Bell's curve fades into the display's left edge, but its line does not")
{
    OpenEq1Editor host;
    analyzerOff (host);
    host.settle();
    const auto height = static_cast<float> (host.display.getHeight());
    // The ghost with its peak near the top, at x, faded fully in.
    const auto ghostAt = [&] (float x) {
        hoverUntilGhostShown (host, { x, 1.0f });
        REQUIRE (host.display.ghost().has_value());
        REQUIRE (host.display.ghost()->x == x);
        return snapshot (host);
    };
    // Its line inside the left edge's fade; and away from it, clear of x = 0 to 220.
    const float nearEdge = 30.0f, away = 420.0f;
    REQUIRE (nearEdge < plugkit::ui::display::DisplayFades::designFades.left);
    const auto withGhost = ghostAt (nearEdge), without = ghostAt (away);

    // How much the ghost near the edge adds to a column of the display, at its strongest between the
    // top and bottom fades.
    const auto added = [&] (const juce::Image& image, const juce::Image& under, float x, float fromY, float toY) {
        float most = 0.0f;
        for (float y = fromY; y < toY; y += 0.5f)
            most = std::max (most, std::abs (colourAt (image, { x, y }).getBrightness() - colourAt (under, { x, y }).getBrightness()));
        return most;
    };
    const float top = plugkit::ui::display::DisplayFades::designFades.top, bottom = height - plugkit::ui::display::DisplayFades::designFades.bottom;
    // The curve, around its peak 60 px from the top: nearly gone 2 px from the left edge, plain 60 px in.
    const auto inFade = added (withGhost, without, 2.0f, top, height / 2.0f);
    const auto clear = added (withGhost, without, nearEdge + 60.0f, top, height / 2.0f);
    CHECK (clear > 0.1f);
    CHECK (inFade < 0.35f * clear);
    // Its line, half-way down inside the fade, as strong as the other ghost's away from the edge.
    const auto lineInFade = added (withGhost, without, nearEdge, height / 2.0f, bottom);
    const auto lineAway = added (without, withGhost, away, height / 2.0f, bottom);
    CHECK (lineAway > 0.05f);
    CHECK (lineInFade > 0.8f * lineAway);
}

TEST_CASE ("Ghost Bell screenshot: the empty display with the ghost near its left edge", "[.screens]")
{
    OpenEq1Editor host;
    host.editor->setSize (1200, 760);
    analyzerOff (host);
    hoverUntilGhostShown (host, { 30.0f, 120.0f });
    harness::writeSnapshot (*host.editor, "ghost-near-left-edge");
}
