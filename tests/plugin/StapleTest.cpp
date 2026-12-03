#include "EditorHarness.h"
#include "PluginProcessor.h"
#include "plugkit/ui/staple/CachedLayer.h"
#include "plugkit/ui/staple/Fonts.h"
#include "plugkit/ui/staple/Icons.h"
#include "plugkit/ui/staple/LookAndFeel.h"
#include "plugkit/ui/staple/Painting.h"
#include "plugkit/ui/staple/TipWatchdog.h"
#include "staple/Tokens.h"
#include "plugkit/ui/staple/controls/Tween.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <functional>
#include <memory>
#include <vector>

using Catch::Matchers::WithinAbs;

TEST_CASE ("Staple's font is Manrope, with digits of equal width so numbers don't jitter")
{
    juce::ScopedJuceInitialiser_GUI juce;
    const auto size = GENERATE (staple::tokens::size::fs2, staple::tokens::size::fs5);
    const auto weight = GENERATE (staple::Weight::regular, staple::Weight::semiBold);
    const auto font = staple::font (size, weight);
    CHECK (font.getTypefacePtr()->getName() == "Manrope");

    const float zero = juce::GlyphArrangement::getStringWidth (font, "0");
    CHECK (zero > 0.0f);
    for (const char* digit : { "1", "2", "3", "4", "5", "6", "7", "8", "9" })
    {
        CAPTURE (size, digit);
        CHECK_THAT (juce::GlyphArrangement::getStringWidth (font, digit), WithinAbs (zero, 1.0e-3));
    }
}

TEST_CASE ("Every icon the prototype uses parses to a path inside its grid")
{
    for (int i = 0; i < staple::numIcons; ++i)
    {
        const auto icon = static_cast<staple::Icon> (i);
        CAPTURE (i);
        const auto grid = staple::gridOf (icon);
        REQUIRE (! grid.isEmpty());
        CAPTURE (staple::nameOf (icon));
        const auto& path = staple::pathOf (icon);
        CHECK (! path.isEmpty());
        CHECK (! path.getBounds().isEmpty());
        CHECK (grid.contains (path.getBounds()));
    }
}

TEST_CASE ("The editor draws every stock widget with Staple's LookAndFeel, token colours and Manrope")
{
    juce::ScopedJuceInitialiser_GUI juce;
    eq1::PluginProcessor processor;
    std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());
    auto* staple = dynamic_cast<staple::LookAndFeel*> (&editor->getLookAndFeel());
    REQUIRE (staple != nullptr);
    CHECK (staple->getTypefaceForFont (juce::FontOptions {})->getName() == "Manrope");
    CHECK (staple->getPopupMenuFont().getTypefacePtr()->getName() == "Manrope");
    CHECK (staple->findColour (juce::PopupMenu::backgroundColourId).withAlpha (1.0f) == staple::tokens::colour::menu);

    namespace colour = staple::tokens::colour;
    int sliders = 0, combos = 0, labels = 0;
    const auto isManrope = [] (const juce::Font& font) { return font.getTypefacePtr()->getName() == "Manrope"; };
    std::function<void (juce::Component&)> visit = [&] (juce::Component& component) {
        for (auto* child : component.getChildren())
        {
            CHECK (&child->getLookAndFeel() == staple);
            if (auto* slider = dynamic_cast<juce::Slider*> (child))
            {
                ++sliders;
                CHECK (slider->findColour (juce::Slider::textBoxTextColourId) == colour::text2);
            }
            else if (auto* combo = dynamic_cast<juce::ComboBox*> (child))
            {
                ++combos;
                CHECK (combo->findColour (juce::ComboBox::backgroundColourId) == colour::fill1);
                CHECK (isManrope (staple->getComboBoxFont (*combo)));
            }
            else if (auto* toggle = dynamic_cast<juce::ToggleButton*> (child))
            {
                CHECK (toggle->findColour (juce::ToggleButton::textColourId) == colour::text2);
            }
            else if (auto* button = dynamic_cast<juce::TextButton*> (child))
            {
                CHECK (button->findColour (juce::TextButton::textColourOffId) == colour::text2);
                CHECK (isManrope (staple->getTextButtonFont (*button, button->getHeight())));
            }
            else if (auto* label = dynamic_cast<juce::Label*> (child))
            {
                ++labels;
                CHECK (isManrope (staple->getLabelFont (*label)));
            }
            visit (*child);
        }
    };
    visit (*editor);
    // The editor has each kind of stock widget, but ToggleButtons and TextButtons: its toggles and
    // buttons are all Staple's own (IconButtons, Edge selectors, the Preset browser's text actions),
    // and any stock one that comes back is checked above.
    CHECK (sliders > 0);
    CHECK (combos > 0);
    CHECK (labels > 0);
}

namespace
{
// The largest difference in alpha between two images, over the pixels a predicate keeps.
int largestAlphaDifference (const juce::Image& a, const juce::Image& b, const std::function<bool (juce::Point<float>)>& compared)
{
    int largest = 0;
    for (int y = 0; y < a.getHeight(); ++y)
        for (int x = 0; x < a.getWidth(); ++x)
            if (compared ({ x + 0.5f, y + 0.5f }))
                largest = std::max (largest, std::abs (a.getPixelAt (x, y).getAlpha() - b.getPixelAt (x, y).getAlpha()));
    return largest;
}
} // namespace

// A shadow that blurs renders an image on every paint; the kit's controls repaint at frame rate, so
// their shadows are drawSoftShadow's stacked shapes instead (HANDOFF.md §4). Outside the control, what
// the LookAndFeel draws is that shadow and nothing else.
TEST_CASE ("Staple's LookAndFeel draws a stock knob's and slider thumb's shadows without blur")
{
    juce::ScopedJuceInitialiser_GUI juce;
    staple::LookAndFeel lookAndFeel;
    juce::Slider slider;
    slider.setLookAndFeel (&lookAndFeel);
    slider.setRange (0.0, 1.0);

    SECTION ("A rotary slider's knob")
    {
        slider.setSliderStyle (juce::Slider::RotaryVerticalDrag);
        const auto drawn = harness::paintImage (100, 100, [&] (juce::Graphics& g) {
            lookAndFeel.drawRotarySlider (g, 0, 0, 100, 100, 0.0f, -2.5f, 2.5f, slider);
        });
        // drawRotarySlider insets the knob's face 10 px.
        const auto face = juce::Rectangle<float> (10.0f, 10.0f, 80.0f, 80.0f);
        const auto shadow = harness::paintImage (100, 100, [&] (juce::Graphics& g) {
            staple::drawSoftShadow (g, face, face.getWidth() / 2.0f, staple::tokens::shadow::knob);
        });
        CHECK (largestAlphaDifference (drawn, shadow, [&] (juce::Point<float> p) {
                   return p.getDistanceFrom (face.getCentre()) > face.getWidth() / 2.0f + 1.5f;
               }) <= 1);
    }

    SECTION ("A linear slider's thumb")
    {
        slider.setSliderStyle (juce::Slider::LinearHorizontal);
        const auto drawn = harness::paintImage (100, 100, [&] (juce::Graphics& g) {
            lookAndFeel.drawLinearSlider (g, 0, 0, 100, 100, 50.0f, 0.0f, 100.0f, juce::Slider::LinearHorizontal, slider);
        });
        const float thumbSize = 2.0f * static_cast<float> (lookAndFeel.getSliderThumbRadius (slider));
        const auto thumb = juce::Rectangle<float> (thumbSize, thumbSize).withCentre ({ 50.0f, 50.0f });
        const auto shadow = harness::paintImage (100, 100, [&] (juce::Graphics& g) {
            staple::drawSoftShadow (g, thumb, thumbSize / 2.0f, staple::tokens::shadow::handle);
        });
        // Away from the thumb and from the 2 px track through its centre.
        CHECK (largestAlphaDifference (drawn, shadow, [&] (juce::Point<float> p) {
                   return p.getDistanceFrom (thumb.getCentre()) > thumbSize / 2.0f + 1.5f && std::abs (p.y - 50.0f) > 2.5f;
               }) <= 1);
    }
}

namespace
{
// The largest difference of any colour channel between two images of the same size.
int largestColourDifference (const juce::Image& a, const juce::Image& b)
{
    int largest = 0;
    for (int y = 0; y < a.getHeight(); ++y)
        for (int x = 0; x < a.getWidth(); ++x)
        {
            const auto ca = a.getPixelAt (x, y), cb = b.getPixelAt (x, y);
            largest = std::max ({ largest, std::abs (ca.getRed() - cb.getRed()), std::abs (ca.getGreen() - cb.getGreen()), std::abs (ca.getBlue() - cb.getBlue()) });
        }
    return largest;
}
} // namespace

// What doesn't change between frames is drawn once into an image and from it after (staple::CachedLayer,
// staple::SoftShadowCache): it looks as drawn directly, at 1x and 2x, anywhere within a pixel, and
// whatever colour the last drawing left the Graphics with. Onto the platform's own images, which a
// window draws with and the layers draw into.
TEST_CASE ("A cached layer and a cached soft shadow draw as their drawing does, at 1x and 2x and anywhere within a pixel")
{
    juce::ScopedJuceInitialiser_GUI juce;
    const float scale = GENERATE (1.0f, 2.0f);
    const float offset = GENERATE (0.0f, 0.3f, 0.5f, 0.77f);
    INFO ("scale " << scale << ", offset " << offset);
    const auto text = [&] (juce::Graphics& g) {
        g.setFont (staple::font (staple::tokens::size::fs2));
        g.setColour (staple::tokens::colour::text2);
        g.drawText ("20k", juce::Rectangle<float> (20.0f + offset, 30.0f + offset, 48.0f, 14.0f), juce::Justification::centred, false);
    };
    const auto handle = juce::Rectangle<float> (22.0f, 22.0f).withCentre ({ 50.0f + offset, 20.0f + offset });
    const auto glow = juce::DropShadow { juce::Colour (0xff4ab8f0).withAlpha (0.4f), 6, {} };
    const auto frame = [&] (auto&& draw) {
        return harness::paintImage (juce::roundToInt (100 * scale), juce::roundToInt (60 * scale), [&] (juce::Graphics& g) {
            g.fillAll (juce::Colour (0xffc08020));
            g.addTransform (juce::AffineTransform::scale (scale));
            // Left translucent by the drawing before, as a faded curve leaves it.
            g.setColour (juce::Colours::white.withAlpha (0.2f));
            draw (g);
        }, juce::NativeImageType()); // as a window and the layers' own images are
    };

    const auto direct = frame ([&] (juce::Graphics& g) {
        text (g);
        staple::drawSoftShadow (g, handle, 11.0f, staple::tokens::shadow::selectedHandle);
        staple::drawSoftShadow (g, handle.expanded (1.0f), 12.0f, glow);
    });
    staple::CachedLayer<int> layer;
    staple::SoftShadowCache shadows;
    const auto cached = [&] (juce::Graphics& g) {
        layer.draw (g, {}, { 10.0f, 25.0f, 70.0f, 25.0f }, 0, juce::Image::ARGB, text);
        shadows.draw (g, {}, handle, 11.0f, staple::tokens::shadow::selectedHandle);
        // The selected handle's glow is drawn directly, as the display draws it: from an image as well,
        // its rounding would add to the shadow's beneath it.
        staple::drawSoftShadow (g, handle.expanded (1.0f), 12.0f, glow);
    };
    CHECK (largestColourDifference (direct, frame (cached)) <= 2);
    // Drawn again, from the images.
    CHECK (largestColourDifference (direct, frame (cached)) <= 2);
}

// An image is drawn back pixel for pixel only where its drawing starts on a whole device pixel. The EQ
// display starts 78 px down the window: at 75% or 125% on a 1x screen that is half a device pixel, where
// an image would be drawn back resampled, softer. There the layers draw directly, as sharp as ever.
TEST_CASE ("Starting half a device pixel in, at 75% and 125% on a 1x screen, a cached layer and a cached soft shadow draw directly")
{
    juce::ScopedJuceInitialiser_GUI juce;
    const float scale = GENERATE (0.75f, 1.25f);
    INFO ("scale " << scale);
    const juce::Point<float> origin { 0.0f, 78.0f }; // where the drawing starts in the window
    const auto text = [&] (juce::Graphics& g) {
        g.setFont (staple::font (staple::tokens::size::fs2));
        g.setColour (staple::tokens::colour::text2);
        g.drawText ("20k", juce::Rectangle<float> (20.0f, 30.0f, 48.0f, 14.0f), juce::Justification::centred, false);
    };
    const auto handle = juce::Rectangle<float> (16.0f, 16.0f).withCentre ({ 50.0f, 20.0f });
    const auto frame = [&] (auto&& draw) {
        return harness::paintImage (juce::roundToInt (100 * scale), juce::roundToInt (160 * scale), [&] (juce::Graphics& g) {
            g.fillAll (juce::Colour (0xffc08020));
            g.addTransform (juce::AffineTransform::translation (origin).scaled (scale));
            draw (g);
        }, juce::NativeImageType());
    };

    const auto direct = frame ([&] (juce::Graphics& g) {
        text (g);
        staple::drawSoftShadow (g, handle, 8.0f, staple::tokens::shadow::handle);
    });
    staple::CachedLayer<int> layer;
    staple::SoftShadowCache shadows;
    const auto cached = [&] (juce::Graphics& g) {
        layer.draw (g, origin, { 10.0f, 25.0f, 70.0f, 25.0f }, 0, juce::Image::ARGB, text);
        shadows.draw (g, origin, handle, 8.0f, staple::tokens::shadow::handle);
    };
    CHECK (largestColourDifference (direct, frame (cached)) <= 2);
    CHECK (largestColourDifference (direct, frame (cached)) <= 2);
}

TEST_CASE ("A Tween counts as easing from towards() until it lands, and not after a jump or once it is gone")
{
    juce::ScopedJuceInitialiser_GUI juce;
    CHECK (staple::Tween::numberEasing() == 0);
    {
        staple::Tween a (100, 0.0f), b (100, 0.0f);
        a.towards (1.0f);
        b.towards (1.0f);
        CHECK (staple::Tween::numberEasing() == 2);
        a.jump (1.0f);
        CHECK (staple::Tween::numberEasing() == 1);
        CHECK (harness::settleUntil ([&b] { return b.value() == 1.0f; }));
        CHECK (staple::Tween::numberEasing() == 0);
        b.towards (0.0f);
        b.towards (0.0f); // already heading there
        CHECK (staple::Tween::numberEasing() == 1);
    }
    CHECK (staple::Tween::numberEasing() == 0);
}

TEST_CASE ("Stand-ins for the OS's pointer nest: the innermost answers, and each going hands back to the one outside it")
{
    juce::ScopedJuceInitialiser_GUI juce;
    using Source = staple::TipWatchdog::ScopedPointerSource;
    const juce::Point<float> outerAt { -1000.0f, -1000.0f }, innerAt { -2000.0f, -2000.0f };
    {
        const Source outer ([outerAt] { return outerAt; });
        CHECK (staple::TipWatchdog::pointer() == outerAt);
        {
            const Source inner ([innerAt] { return innerAt; });
            CHECK (staple::TipWatchdog::pointer() == innerAt);
        }
        CHECK (staple::TipWatchdog::pointer() == outerAt);
    }
    // The OS's pointer again, which is on a screen.
    CHECK (staple::TipWatchdog::pointer() != outerAt);
}

// A Tween's frames run on a repeating timer, which a loaded machine's stalled timer thread fires once for all the frames
// it missed: the bound is in frames, not wall time. (The Tooltip's fade, over TooltipWindow::fadeOutMs, is one.)
TEST_CASE ("A Tween lands on its target on its first frame after its duration, however late that frame runs")
{
    juce::ScopedJuceInitialiser_GUI juce;
    const bool stalled = GENERATE (false, true);
    INFO ((stalled ? "its frames held up past its duration" : "its frames on time"));
    constexpr int durationMs = 100;
    staple::Tween tween (durationMs, 0.0f);
    struct Frame
    {
        double at;
        float value;
        bool easing;
    };
    std::vector<Frame> frames;
    tween.apply = [&frames] (float value) {
        frames.push_back ({ juce::Time::getMillisecondCounterHiRes(), value, staple::Tween::numberEasing() > 0 });
    };
    const auto began = juce::Time::getMillisecondCounterHiRes();
    tween.towards (1.0f);
    if (stalled)
        juce::Thread::sleep (2 * durationMs); // the message thread busy: no frame runs meanwhile

    REQUIRE (harness::settleUntil ([] { return staple::Tween::numberEasing() == 0; }));
    REQUIRE_FALSE (frames.empty());
    CHECK (juce::exactlyEqual (frames.back().value, 1.0f));
    CHECK_FALSE (frames.back().easing);
    CHECK (frames.back().at - began >= durationMs);
    for (size_t i = 0; i + 1 < frames.size(); ++i)
        CHECK (frames[i].easing);
    if (stalled)
        CHECK (frames.size() == 1);
}
