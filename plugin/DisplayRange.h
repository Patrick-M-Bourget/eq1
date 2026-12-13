#pragma once

#include "eq1/Settings.h"

#include <array>
#include <optional>

namespace eq1
{

// The Heard Gain (its Gain under Gain Scale) of each Band Slot the Display Range has to fit: one in
// use whose Shape has Gain, Bypassed or not. Nothing for the others.
using HeardGains = std::array<std::optional<double>, numBandSlots>;
HeardGains heardGains (const Settings& settings);

// The Display Range once the Heard Gains have gone from seen to now: plugkit's fit (plugkit::ui::display::
// fittedDisplayRangeDb), zooming out only when a Band's Heard Gain changes beyond it.
int fittedDisplayRangeDb (int rangeDb, const HeardGains& seen, const HeardGains& now);

} // namespace eq1
