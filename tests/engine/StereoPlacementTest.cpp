// What each Stereo Placement does to a Band is plugkit's to test (its tests/StereoPlacementTest.cpp, on plugkit's
// Band). This keeps what only eq1's Engine does: it remembers a Band's Placement across a change of channel count.

#include "Measure.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <random>
#include <vector>

using namespace eq1;

namespace
{
constexpr double sampleRate = 48000.0;
constexpr int length = 8192;

std::vector<float> noise (unsigned seed)
{
    std::mt19937 random (seed);
    std::uniform_real_distribution<float> unit (-0.5f, 0.5f);
    std::vector<float> samples (length);
    for (auto& s : samples)
        s = unit (random);
    return samples;
}

Settings bandWith (StereoPlacement placement)
{
    Settings settings;
    settings.bands[0] = test::bellBand (1000.0, 12.0, 1.0);
    settings.bands[0].placement = placement;
    return settings;
}

// Processes signal in place through an Engine with as many channels as signal has.
void process (const Settings& settings, std::vector<std::vector<float>>& signal)
{
    Engine engine;
    engine.prepare (sampleRate, length, static_cast<int> (signal.size()));
    engine.setSettings (settings);
    std::vector<float*> channels;
    for (auto& channel : signal)
        channels.push_back (channel.data());
    engine.process ({ channels.data(), static_cast<int> (channels.size()), length });
}

void checkClose (const std::vector<float>& actual, const std::vector<float>& expected, float tolerance)
{
    REQUIRE (actual.size() == expected.size());
    for (size_t i = 0; i < actual.size(); ++i)
    {
        CAPTURE (i);
        REQUIRE (std::abs (actual[i] - expected[i]) <= tolerance);
    }
}
} // namespace

TEST_CASE ("A stored Stereo Placement comes back when the Engine goes from stereo to mono and back")
{
    const auto left = noise (1), right = noise (2);
    std::vector<std::vector<float>> before { left, right };
    process (bandWith (StereoPlacement::Side), before);

    Engine engine;
    engine.setSettings (bandWith (StereoPlacement::Side));
    std::vector<float> mono = noise (3);
    float* monoChannels[] = { mono.data() };
    engine.prepare (sampleRate, length, 1);
    engine.process ({ monoChannels, 1, length });
    REQUIRE (mono == noise (3)); // the Side Band has nothing to process on mono

    std::vector<std::vector<float>> after { left, right };
    float* stereoChannels[] = { after[0].data(), after[1].data() };
    engine.prepare (sampleRate, length, 2);
    engine.process ({ stereoChannels, 2, length });

    checkClose (after[0], before[0], 1.0e-6f);
    checkClose (after[1], before[1], 1.0e-6f);
}
