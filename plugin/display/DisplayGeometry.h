#pragma once

#include "../staple/Tokens.h"
#include "../ParameterRanges.h"
#include "eq1/Settings.h"
#include "plugkit/ui/display/DisplayGeometry.h"

#include <juce_graphics/juce_graphics.h>

namespace eq1::display
{
// Where the EQ display draws things (plugkit's DisplayGeometry): Frequency over its parameter's range, and the grid
// narrow below layout::narrowDisplayWidth, which plugkit's defaults are.
using plugkit::ui::display::DisplayGeometry;

JUCE_BEGIN_IGNORE_WARNINGS_GCC_LIKE ("-Wfloat-equal")
static_assert (DisplayGeometry {}.lowestFrequency == parameterRanges::frequency.low
               && DisplayGeometry {}.highestFrequency == parameterRanges::frequency.high
               && DisplayGeometry {}.narrowWidth == staple::tokens::layout::narrowDisplayWidth);
JUCE_END_IGNORE_WARNINGS_GCC_LIKE

// Where band's handle sits: a Shape without Gain on the 0 dB line, one beyond the Display Range at its edge.
juce::Point<float> handleOf (const DisplayGeometry& geometry, const BandSettings& band);

} // namespace eq1::display
