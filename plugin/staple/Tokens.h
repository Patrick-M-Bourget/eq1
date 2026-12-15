#pragma once
// eq1's own Staple tokens, beside the kit's (plugkit/ui/staple/Tokens.h, which this includes and which holds the
// suite's Band palette, the point and range handles' sizes, the range bar's, and the EQ display's: bandCurve,
// ghostBell, bandHoverCard and bandPanel): the window's size and its display's layout. The values are in docs/staple-handoff/tokens.json
// and HANDOFF.md's visual spec, kept by hand. The only place in plugin/ a colour is written as a number
// (scripts/check.sh docs).
#include "plugkit/ui/staple/Tokens.h"

#include <juce_graphics/juce_graphics.h>

namespace staple::tokens
{
// eq1's window and its areas at 100 % UI scale (HANDOFF.md §2, §4, §9), beside the kit's padding, gap, header,
// footer, meter rail and menus.
namespace layout
{
    constexpr int displayWidth = 1134, displayWidthWithoutMeter = 1186, displayHeight = 612;
    // A new editor's window; it resizes between the minimum, below which the Band panel would collide
    // with the Frequency labels, and the maximum.
    constexpr int windowWidth = 1200, windowHeight = 760;
    constexpr int minimumWidth = 960, minimumHeight = 600, maximumWidth = 2560, maximumHeight = 1600;
    // Below this display width the grid drops its minor Frequency lines and every other Frequency label.
    constexpr int narrowDisplayWidth = 800;
    // The Band panel's bottom above the display's; its look is the kit's (tokens::bandPanel).
    constexpr int bandPanelAboveBottom = 36;
    constexpr int detectionRangeBarAbovePanel = 30;
} // namespace layout

} // namespace staple::tokens
