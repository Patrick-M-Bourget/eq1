#pragma once

// The host parameters' ranges, in the units the host shows: the Plugin Shell's, beside the parameters (Parameters.h).
// The Engine's own settings (eq1/Settings.h) are in its units: Gain Scale 0 to 2, Output Pan -1 to 1, Output Gain's
// bottom -infinity. scripts/check.sh docs keeps the filter lab's ranges (tools/filter-lab/filterlab.py) equal to these.

#include "eq1/Settings.h"
#include "plugkit/OutputStage.h"

namespace eq1
{

// A host parameter's range, lowest to highest, in the units the host shows.
struct ParameterRange
{
    double low, high;
};

// Every range the host parameters span, as in Pro-Q 4.
namespace parameterRanges
{
inline constexpr ParameterRange frequency { 10.0, 30000.0 }; // Hz; also the Free Detection Range's limits
inline constexpr ParameterRange q { 0.025, 40.0 };
inline constexpr ParameterRange gain { -30.0, 30.0 };         // dB
inline constexpr ParameterRange slope { 0.0, 96.0 };          // dB/oct
inline constexpr ParameterRange dynamicRange { -30.0, 30.0 }; // dB
inline constexpr ParameterRange threshold { -60.0, 0.0 };     // dB
inline constexpr ParameterRange timing { 0.0, 100.0 };        // %: Attack and Release
inline constexpr ParameterRange gainScale { 0.0, 200.0 };     // %
// The Output section's are plugkit's (plugkit::outputRanges), with its parameters (plugkit/ui/OutputParameters.h).
inline constexpr ParameterRange outputGain { plugkit::outputRanges::gainLowDb, plugkit::outputRanges::gainHighDb }; // dB; the bottom is silence
inline constexpr ParameterRange outputPan { plugkit::outputRanges::panLowPercent, plugkit::outputRanges::panHighPercent }; // %
} // namespace parameterRanges

// Frequency's host range is the Engine's.
static_assert (parameterRanges::frequency.low == lowestFrequencyHz && parameterRanges::frequency.high == highestFrequencyHz);

} // namespace eq1
