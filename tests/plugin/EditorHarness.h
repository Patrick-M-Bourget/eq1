#pragma once

// eq1's editor harness: plugkit's (plugkit/test/EditorHarness.h) over eq1's processor, with the EQ display's helpers.

#include "EqDisplay.h"
#include "PluginProcessor.h"
#include "display/DisplayGeometry.h"
#include "plugkit/test/EditorHarness.h"
#include "plugkit/ui/EditorTick.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <functional>

namespace eq1
{
using plugkit::ui::EditorTick;
} // namespace eq1

namespace harness
{

// eq1's editor in a window of its own (OpenEditor); the mouse goes straight to the EQ display.
struct OpenEq1Editor : OpenEditor<eq1::PluginProcessor>
{
    eq1::EqDisplay& display = *findChild<eq1::EqDisplay> (*editor);

    // The value the processor reads: the parameter's own, not one through its 0 to 1 range.
    float value (const juce::String& id) { return processor.parameterState().getRawParameterValue (id)->load(); }
    float value (int slot, const char* control) { return value ("band" + juce::String (slot) + "_" + control); }

    using OpenEditor::set;
    void set (int slot, const char* control, float plain) { set ("band" + juce::String (slot) + "_" + control, plain); }

    void addBand (int slot, float frequency, float gain, float shape = 0.0f)
    {
        set (slot, "shape", shape);
        set (slot, "frequency", frequency);
        set (slot, "gain", gain);
        set (slot, "in_use", 1.0f);
    }

    // Where the display draws a Band at frequency with Gain 0: on a log scale from 10 Hz to 30 kHz,
    // halfway down.
    juce::Point<float> at (double frequency) const
    {
        return { static_cast<float> (std::log (frequency / 10.0) / std::log (3000.0) * display.getWidth()),
                 static_cast<float> (display.getHeight()) * 0.5f };
    }

    // Where the display draws a Band at frequency with Heard Gain db, under the Display Range.
    juce::Point<float> at (double frequency, double db) const
    {
        const eq1::display::DisplayGeometry geometry { .width = display.getWidth(), .height = display.getHeight(), .rangeDb = processor.displayRangeDb() };
        return { geometry.xOf (frequency), geometry.yOf (db) };
    }

    // A mouse event on the display (harness::mouseEvent).
    juce::MouseEvent mouseEvent (juce::Point<float> position, juce::ModifierKeys mods, juce::Point<float> downAt)
    {
        return harness::mouseEvent (display, position, mods, downAt);
    }

    // Rests the pointer at position on the display until done() is true, giving up after 3 s: what waits
    // on a rest (the Hover Card's 300 ms) goes through this. JUCE's Desktop timer can send the machine's
    // real mouse to the display meanwhile, which ends the rest, so the pointer is sent again every
    // 100 ms; resting at the same place doesn't restart a rest. Returns done().
    bool restUntil (juce::Point<float> position, const std::function<bool()>& done)
    {
        for (int tries = 0; tries < 30 && ! done(); ++tries)
        {
            display.mouseMove (mouseEvent (position, {}, position));
            settle (100);
        }
        return done();
    }

    // A press at from, a drag to to and a release.
    void drag (juce::Point<float> from, juce::Point<float> to, juce::ModifierKeys mods)
    {
        display.mouseDown (mouseEvent (from, mods, from));
        display.mouseDrag (mouseEvent (to, mods, from));
        display.mouseUp (mouseEvent (to, mods.withoutMouseButtons(), from));
    }

    // A left-click on the display, as on a Band's handle to select it.
    void click (juce::Point<float> position)
    {
        const juce::ModifierKeys left (juce::ModifierKeys::leftButtonModifier);
        display.mouseDown (mouseEvent (position, left, position));
        display.mouseUp (mouseEvent (position, {}, position));
    }
};

} // namespace harness
