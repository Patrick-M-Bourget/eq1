#pragma once

#include "DisplayGeometry.h"
#include "plugkit/ui/AnalyzerSettings.h"
#include "plugkit/ui/staple/CachedLayer.h"

#include <vector>

namespace eq1
{
using plugkit::ui::AnalyzerSettings;
} // namespace eq1

namespace eq1::display
{

// The grid, behind the Analyzer, from 20 Hz to 20 kHz: major Frequency lines at 20, 50, 100 ... 20k,
// minor ones between them (none below layout::narrowDisplayWidth), Gain lines a third of the Display
// Range apart, plus minor Gain lines halfway between them at ±6 dB, and the 0 dB line.
struct GridLines
{
    std::vector<float> majorX, minorX;
    std::vector<float> gainY;      // from the bottom up, 0 dB left out
    std::vector<float> minorGainY; // at ±6 dB only: halfway between gainY's, at the odd dB, from the bottom up
    float zeroY = 0.0f;
};
GridLines gridLines (const DisplayGeometry& geometry);

// A piece of text on the display, over the edge fades.
struct Label
{
    juce::String text;
    juce::Rectangle<float> area;
    juce::Justification justification = juce::Justification::centred;
    juce::Colour colour;
    float fontSize = 0.0f;

    bool operator== (const Label&) const = default;
};

// The Frequency labels along the bottom, then the Gain labels at the right, from the top down, signed,
// without +/- the Display Range itself.
std::vector<Label> gridLabels (const DisplayGeometry& geometry);

// The Analyzer's own dB scale at the outer right, on its scale (the top of the display is 0 dB): 10 dB
// steps, 20 dB above a 90 dB range, kept clear of the top and bottom; none when the Analyzer shows
// nothing.
std::vector<Label> analyzerScaleLabels (const DisplayGeometry& geometry, const AnalyzerSettings& settings);

void paintGrid (juce::Graphics& g, const DisplayGeometry& geometry);
void paintLabels (juce::Graphics& g, const std::vector<Label>& labels);

// paintLabels with each label drawn once into an image of its own (staple::CachedLayer), and drawn from
// it on every frame until the label, or the scale it is drawn at, changes.
class CachedLabels
{
public:
    void paint (juce::Graphics& g, juce::Point<float> origin, const std::vector<Label>& labels);

private:
    std::vector<staple::CachedLayer<Label>> layers; // by the label's place in the list
};

} // namespace eq1::display
