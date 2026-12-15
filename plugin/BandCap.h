#pragma once

#include "eq1/Settings.h"

#include <array>

namespace eq1
{

// The Band Cap (GLOSSARY.md, "Licensing"; ADR 0004): under the Free Tier only the first bandCap Bands in use, in Band
// Slot order, process. The rest keep their settings and Host Automation; the Plugin Shell bypasses them in what it
// hands the Engine and draws them greyed with a badge.
inline constexpr int bandCap = 6;

// Which Band Slots are over a limit of Bands in use: the In Use Bands after the first limit, in Band Slot order.
inline std::array<bool, numBandSlots> bandsOverCap (const Settings& settings, int limit)
{
    std::array<bool, numBandSlots> over {};
    int inUse = 0;
    for (size_t i = 0; i < settings.bands.size(); ++i)
        if (settings.bands[i].inUse && ++inUse > limit)
            over[i] = true;
    return over;
}

inline int countOverCap (const Settings& settings, int limit)
{
    int count = 0;
    for (bool over : bandsOverCap (settings, limit))
        count += over ? 1 : 0;
    return count;
}

// settings with the Bands over limit bypassed: what the Engine plays and the display draws.
inline Settings withBandCap (Settings settings, int limit)
{
    const auto over = bandsOverCap (settings, limit);
    for (size_t i = 0; i < settings.bands.size(); ++i)
        if (over[i])
            settings.bands[i].bypass = true;
    return settings;
}

} // namespace eq1
