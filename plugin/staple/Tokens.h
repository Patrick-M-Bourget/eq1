#pragma once
// eq1's own Staple tokens, beside the kit's (plugkit/ui/staple/Tokens.h, which this includes): the Band palette,
// the window's size and its display's, Band panel's and Detection Range bar's layout, and the dynamics, handle,
// Dynamic Range Handle, ghost, Hover Card and Band curve tokens. The values are in docs/staple-handoff/tokens.json
// and HANDOFF.md's visual spec, kept by hand. The only place in plugin/ a colour is written as a number
// (scripts/check.sh docs).
#include "plugkit/ui/staple/Tokens.h"

#include <juce_graphics/juce_graphics.h>

namespace staple::tokens
{
// 24 band colours (slot 1-24) and their desaturated bypassed variants
inline const juce::Colour band[24] = {
    juce::Colour (0xFF58C0F8), juce::Colour (0xFFF19E63), juce::Colour (0xFF7FC982), juce::Colour (0xFFDC98E0), juce::Colour (0xFF28CBDA), juce::Colour (0xFFFA938C), juce::Colour (0xFFBAA4FB), juce::Colour (0xFFD9AD4C), juce::Colour (0xFF8DB2FF), juce::Colour (0xFFB2BE5A), juce::Colour (0xFFF291B8), juce::Colour (0xFF46CEB0),
    juce::Colour (0xFF9BD0FF), juce::Colour (0xFFF3C085), juce::Colour (0xFF92DEB5), juce::Colour (0xFFF5B3DE), juce::Colour (0xFF7FD9F5), juce::Colour (0xFFFFB69C), juce::Colour (0xFFDEBAF9), juce::Colour (0xFFD9CC83), juce::Colour (0xFFBEC4FF), juce::Colour (0xFFB6D795), juce::Colour (0xFFFFB1BC), juce::Colour (0xFF7ADFD8)
};
inline const juce::Colour bandBypassed[24] = {
    juce::Colour (0xFF8AAABD), juce::Colour (0xFFBC9E8A), juce::Colour (0xFF94AD94), juce::Colour (0xFFB49BB4), juce::Colour (0xFF84ADB2), juce::Colour (0xFFBF9A96), juce::Colour (0xFFA6A0BE), juce::Colour (0xFFB2A385), juce::Colour (0xFF97A5C2), juce::Colour (0xFFA3A888), juce::Colour (0xFFBD99A6), juce::Colour (0xFF88AEA3),
    juce::Colour (0xFF90A7C0), juce::Colour (0xFFB7A087), juce::Colour (0xFF8DAE9B), juce::Colour (0xFFB99AAE), juce::Colour (0xFF86ACB8), juce::Colour (0xFFBE9C90), juce::Colour (0xFFAD9DBA), juce::Colour (0xFFABA686), juce::Colour (0xFF9EA2C1), juce::Colour (0xFF9BAB8D), juce::Colour (0xFFBF999E), juce::Colour (0xFF85AEAB)
};

// eq1's window and its areas at 100 % UI scale (HANDOFF.md §2, §4, §9), beside the kit's padding, gap, header,
// footer, meter rail and menus.
namespace layout
{
    constexpr int displayWidth = 1134, displayWidthWithoutMeter = 1186, displayHeight = 612;
    // A new editor's window; it resizes between the minimum, below which the Band panel would collide
    // with the Frequency labels, and the maximum.
    constexpr int windowWidth = 1200, windowHeight = 760;
    constexpr int minimumWidth = 960, minimumHeight = 600, maximumWidth = 2560, maximumHeight = 1600;
    // The display's edges dissolve over these distances (grid, Analyzer and curve fills only).
    constexpr float fadeTop = 18.0f, fadeBottom = 84.0f, fadeLeft = 36.0f, fadeRight = 56.0f;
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
    constexpr int faderWidth = 26, faderTrack = 80, faderTrackWidth = 7, faderThumbHeight = 16;
    constexpr int dynamicsColumnWidth = 78, detectionRangeButtonHeight = 24;
    // The Detection Range bar: its pill handles, the segment's hit height, the labels above and the column.
    constexpr int pillWidth = 12, pillHeight = 20, segmentHitHeight = 12, segmentHeight = 3;
    constexpr int detectionLabelAbove = 26, detectionColumnHeight = 190;
} // namespace layout

// The dynamics section and the Detection Range bar: the meter gradient behind the Threshold fader's
// track (its stops at 55 % and 78 % up), and the column of the Band's colour over the bar.
namespace dynamics
{
    constexpr float meterBehindAlpha = 0.16f, meterStop2 = 0.55f, meterStop3 = 0.78f;
    constexpr float columnAlpha = 0.16f;
} // namespace dynamics

// Band handles on the display (HANDOFF.md §4 "Band handles"): sizes in px, alphas 0 to 1.
namespace handle
{
    constexpr float diameter = 16.0f, hoverScale = 1.15f, selectedDiameter = 22.0f;
    constexpr float selectedRing = 2.0f, glow = 10.0f, glowAlpha = 0.4f, sheenAlpha = 0.16f;
    constexpr float sheenReach = 0.7f;                            // of the radius, where the sheen reaches 0
    constexpr float ring = 1.0f;                                  // handleRing, around an unselected handle
    constexpr float bypassedAlpha = 0.85f, bypassedRingAlpha = 0.6f; // a Bypassed handle, and its selected ring
    constexpr float hitRadius = 9.0f;                             // at least, from the centre
    constexpr float soloRing = 2.0f, soloRingOffset = 5.0f;       // the Solo cue's ring, outside the handle
} // namespace handle

// The Dynamic Range Handle on the display: two triangles in the Band's colour, in a hit area.
namespace dynamicRangeHandle
{
    constexpr float triangleWidth = 10.0f, triangleHeight = 7.0f, gap = 3.0f;
    constexpr float width = 18.0f, height = 26.0f;
    constexpr float belowHandle = 26.0f, edgeInset = 14.0f; // with no Dynamic Range; kept inside the top and bottom
    constexpr float restingAlpha = 0.55f;                   // other Dynamic Bands' handles, until hovered
} // namespace dynamicRangeHandle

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
