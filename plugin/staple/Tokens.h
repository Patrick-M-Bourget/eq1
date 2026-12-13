#pragma once
// eq1's own Staple tokens, beside the kit's (plugkit/ui/staple/Tokens.h, which this includes and which holds the
// suite's Band palette, the point and range handles' sizes and the range bar's): the window's size and its
// display's and Band panel's layout, and the dynamics, ghost, Hover Card and Band curve tokens. The values are in docs/staple-handoff/tokens.json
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
    constexpr int bandPanelAboveBottom = 36, bandPanelBell = 22;
    constexpr int bandPanelPaddingTop = 22, bandPanelPaddingSide = 26, bandPanelPaddingBottom = 10;
    constexpr int detectionRangeBarAbovePanel = 30;
    constexpr int edgeSelectorWidth = 104, edgeSelectorHeight = 34, slopeButtonWidth = 90;
    constexpr int iconButton = 24;
    // The dynamics: the icon row above Gain, the section between Gain and Q, and its Threshold fader.
    constexpr int dynamicsIcon = 22, dynamicsIconsAbove = 42, dynamicsIconGap = 6;
    // The section sits on the slab's bottom padding and reaches 8 px below its top: the slab grows by
    // bandPanelOpenGrowth upwards while it is open.
    constexpr int dynamicsSectionWidth = 134, dynamicsSectionHeight = 108, bandPanelOpenGrowth = 11;
    constexpr int dynamicsSectionPaddingY = 6, dynamicsSectionPaddingX = 10, dynamicsSectionGap = 10;
    constexpr int faderWidth = 26, faderTrack = 80; // the Threshold fader's box; its look is plugkit's (tokens::slideOut)
    constexpr int dynamicsColumnWidth = 78, detectionRangeButtonHeight = 24;
} // namespace layout

// The ghost Bell over empty space (HANDOFF.md §5.1).
namespace ghost
{
    constexpr double q = 1.0, minimumGainProportion = 0.12; // of the Display Range, away from 0 dB
    constexpr float peakClearance = 60.0f, span = 190.0f;   // the peak from the top and bottom; the Bell either side
    constexpr float stroke = 1.75f, strokeAlpha = 0.38f;
    constexpr float lineTopAlpha = 0.03f, lineMiddleAlpha = 0.16f, lineBottomAlpha = 0.1f;
    constexpr float glowDiameter = 90.0f, glowAlpha = 0.16f, glowMiddleAlpha = 0.05f;
    constexpr float readoutAboveBottom = 10.0f, labelClearance = 46.0f, fadedLabelAlpha = 0.12f;
    constexpr int fadeInMs = 600;
} // namespace ghost

// The Hover Card over a Band's handle (HANDOFF.md §2 "HoverCard", §5.2), in px.
namespace hoverCard
{
    constexpr int width = 172, height = 70, padding = 8;
    constexpr int gap = 18;       // between the card and its handle's centre
    constexpr int inset = 6;      // from the display's left and right
    constexpr int roomAbove = 100; // above its handle when the handle is further than this from the display's top
    constexpr float tip = 9.0f;   // the arrow tip's square, turned 45° and half showing
    constexpr int restMs = 300;   // the pointer's rest on a handle before the card shows
} // namespace hoverCard

// The Band curves on the display (HANDOFF.md §4 "Display", §5.12), beside the kit's main curve, eq1's sum:
// widths in px, alphas 0 to 1.
namespace curve
{
    constexpr float line = 1.0f, lineAlpha = 0.5f, fillAlpha = 0.1f;                  // other Bands
    constexpr float hoverLine = 1.5f, hoverLineAlpha = 0.95f, hoverFillAlpha = 0.26f; // other Bands on hover
    constexpr float selectedLine = 1.5f, selectedFillAlpha = 0.3f;
    constexpr float glow = 2.0f, glowAlpha = 0.3f; // around the selected Band's line, as stacked strokes
    constexpr float bypassedSelectedLineAlpha = 0.5f, bypassedSelectedFillAlpha = 0.14f;
    constexpr float bypassedScale = 0.6f; // other Bypassed Bands, of their usual alphas
    constexpr float washAlpha = 0.2f, bypassedWashAlpha = 0.1f; // the Dynamic Range wash, in dynRange
    constexpr float globalBypassSumAlpha = 0.3f; // the sum under Global Bypass (motion::globalBypassScale scales the rest)
} // namespace curve
} // namespace staple::tokens
