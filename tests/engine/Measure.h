#pragma once

// The Engine tests' shared helpers, and the CPU budget's: what the Engine is driven with (every
// Shape and Stereo Placement, the sample rates checked, a 24-Band scene, seeded noise) and how what
// comes out of its public interface is measured. A helper a second test needs lives here
// (CODING_STANDARDS.md, "Shared behaviour lives once").

#include "eq1/Engine.h"
#include "plugkit/test/Measure.h"
#include "plugkit/test/Signals.h"

#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <vector>

namespace eq1::test
{

// Every Shape and every Stereo Placement, in their enums' order.
inline constexpr std::array allShapes = { Shape::Bell,  Shape::LowShelf, Shape::LowCut,    Shape::HighShelf, Shape::HighCut,
                                          Shape::Notch, Shape::BandPass, Shape::TiltShelf, Shape::FlatTilt,  Shape::AllPass };
inline constexpr std::array allPlacements = { StereoPlacement::Stereo, StereoPlacement::Left, StereoPlacement::Right,
                                              StereoPlacement::Mid, StereoPlacement::Side };

// The sample rates eq1 is checked at, one Catch2 section each.
inline double anySampleRate() { return GENERATE (44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0); }

// plugkit's shared measurements (plugkit/test/Measure.h), the code eq1 and comp1 lifted there: an impulse
// response's magnitude and phase, and the frequencies they are checked at.
using plugkit::test::frequenciesUpToNyquist;
using plugkit::test::magnitudeDb;
using plugkit::test::phase;

// White noise between -1 and 1: the same sequence for the same seed, so a test repeats exactly. plugkit's Noise,
// playing the sequence eq1 always has (std::uniform_real_distribution<float> over std::mt19937): the null check's
// scenes (render/RenderScenes.h) play it, and a new sequence would fail the check against every earlier build.
class Noise : public plugkit::test::Noise
{
public:
    explicit Noise (std::uint32_t seed) : plugkit::test::Noise (seed, plugkit::test::NoiseSequence::standardLibrary) {}
};

// A scene of all 24 Band slots in use, spread geometrically across the spectrum: slot n at
// lowest x ratio^n Hz, 30 Hz to about 21 kHz by default. band (slot) gives each one everything else:
// Shape, Gain, Q, Slope, Stereo Placement and dynamics.
inline Settings spreadBands (const std::function<BandSettings (size_t slot)>& band, double lowest = 30.0, double ratio = 1.33)
{
    Settings settings;
    for (size_t slot = 0; slot < settings.bands.size(); ++slot)
    {
        settings.bands[slot] = band (slot);
        settings.bands[slot].inUse = true;
        settings.bands[slot].frequency = lowest * std::pow (ratio, static_cast<double> (slot));
    }
    return settings;
}

// 24 static Bells across the spectrum.
inline Settings bells()
{
    return spreadBands ([] (size_t) { return BandSettings { .shape = Shape::Bell, .gain = 3.0, .q = 1.0 }; });
}

// 24 Dynamic Bells across the spectrum, the CPU budget's scene: every Detection Range and Threshold
// kind, so every Band's filter is redesigned as its Live Gain moves.
inline Settings dynamicBells()
{
    return spreadBands ([] (size_t slot) {
        return BandSettings { .shape = Shape::Bell,
                              .gain = 3.0,
                              .q = 1.0,
                              .detectionRange = slot % 2 == 0 ? DetectionRange::Band : DetectionRange::Free,
                              .detectionLow = 100.0,
                              .detectionHigh = 5000.0,
                              .dynamicRange = slot % 2 == 0 ? -12.0 : 6.0,
                              .threshold = -30.0,
                              .thresholdAuto = slot % 3 == 0 };
    });
}

// 24 Brickwall Cuts across the spectrum: Low Cuts in the even slots, High Cuts in the odd ones.
inline Settings brickwallCuts()
{
    return spreadBands ([] (size_t slot) {
        return BandSettings { .shape = slot % 2 == 0 ? Shape::LowCut : Shape::HighCut, .brickwall = true };
    });
}

inline BandSettings bellBand (double frequency, double gain, double q)
{
    return { .inUse = true, .shape = Shape::Bell, .frequency = frequency, .gain = gain, .q = q };
}

// Settings with one Bell in the first Band slot.
inline Settings bell (double frequency, double gain, double q)
{
    Settings settings;
    settings.bands[0] = bellBand (frequency, gain, q);
    return settings;
}

// Processes a unit impulse through a mono Engine until the response has decayed (plugkit::test::impulseResponse).
inline std::vector<float> impulseResponse (Engine& engine)
{
    return plugkit::test::impulseResponse ([&engine] (float* samples, int numSamples) {
        float* channels[] = { samples };
        engine.process ({ channels, 1, numSamples });
    });
}

// How much sharper the sharpest corner of a sine of toneFrequency is, from sample `from` on, than a
// pure sine of the same peak level would allow (plugkit::test::discontinuity, on one channel). Clicks
// show up far above 1.
inline double discontinuity (const std::vector<float>& output, double sampleRate, double toneFrequency, size_t from)
{
    return plugkit::test::discontinuity ({ output }, toneFrequency, sampleRate, from);
}

} // namespace eq1::test
