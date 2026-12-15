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

