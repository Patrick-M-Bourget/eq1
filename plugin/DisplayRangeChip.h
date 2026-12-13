#pragma once

#include "plugkit/ui/staple/controls/DisplayRangeChip.h"

namespace eq1
{
class PluginProcessor;

// The Display Range chip at the EQ display's top right (HANDOFF.md §4): plugkit's chip (staple::DisplayRangeChip) on
// the processor's Display Range.
class DisplayRangeChip final : public staple::DisplayRangeChip
{
public:
    explicit DisplayRangeChip (PluginProcessor& processor);
};

} // namespace eq1
