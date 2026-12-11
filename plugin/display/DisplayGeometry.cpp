#include "DisplayGeometry.h"

namespace eq1::display
{

juce::Point<float> handleOf (const DisplayGeometry& geometry, const BandSettings& band)
{
    const auto range = static_cast<double> (geometry.rangeDb);
    const double gain = hasGain (band.shape) ? juce::jlimit (-range, range, band.gain) : 0.0;
    return { geometry.xOf (band.frequency), geometry.yOf (gain) };
}

} // namespace eq1::display
