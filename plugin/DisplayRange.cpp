#include "DisplayRange.h"

#include "plugkit/ui/display/DisplayRange.h"

namespace eq1
{

HeardGains heardGains (const Settings& settings)
{
    HeardGains gains;
    for (size_t i = 0; i < gains.size(); ++i)
        if (const auto& band = settings.bands[i]; band.inUse && hasGain (band.shape))
            gains[i] = scaledByGainScale (band, settings.gainScale).gain;
    return gains;
}

int fittedDisplayRangeDb (int rangeDb, const HeardGains& seen, const HeardGains& now)
{
    return plugkit::ui::display::fittedDisplayRangeDb (rangeDb, seen, now);
}

} // namespace eq1
