#include "Measure.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
#include <numbers>
#include <vector>

using namespace eq1;

namespace
{

// 24 Bands of every Shape and Stereo Placement, with Auto Gain and Output Pan; every third one a
// Dynamic Band when dynamic: under Auto and set Threshold, one External and one with a Free Detection
// Range. Slot meteredSlot is metered: 22 is a Dynamic Band when dynamic, 21 a Bell that never is.
Settings scene (bool dynamic, int meteredSlot)
{
    auto settings = test::spreadBands ([dynamic] (size_t slot) {
        return BandSettings { .shape = test::allShapes[slot % test::allShapes.size()],
                              .gain = slot % 2 == 0 ? -6.0 : 6.0,
                              .q = 1.5,
                              .slope = 24.0,
                              .placement = test::allPlacements[slot % test::allPlacements.size()],
                              .dynamicRange = dynamic && slot % 3 == 0 ? -9.0 : 0.0,
                              .threshold = -30.0,
                              .thresholdAuto = slot % 2 == 0 };
    }, 30.0, 1.3);
    settings.bands[3].detectionSource = DetectionSource::External;
    settings.bands[18].detectionRange = DetectionRange::Free;
    settings.bands[18].detectionLow = 200.0;
    settings.bands[18].detectionHigh = 2000.0;
    settings.meteredSlot = meteredSlot;
    settings.autoGain = true;
    settings.outputPan = 0.3;
    return settings;
}

// Plays half a second of stereo noise, loud and quiet in turn every 100 ms, through the scene, in
// the blocks blockAt(n) gives for the nth block, and returns the left output then the right. The
// Sidechain plays noise too, loud and quiet every 70 ms, and the Detection Level is read after every block.
// With insertZeroLength, a zero-length block is also processed before every block, as a host that
// sends one would.
std::vector<float> play (double sampleRate, bool dynamic, const std::function<int (int)>& blockAt, int meteredSlot = 22, bool insertZeroLength = false)
{
    const auto length = static_cast<size_t> (0.5 * sampleRate);
    const auto burst = static_cast<size_t> (0.1 * sampleRate);
    const auto sidechainBurst = static_cast<size_t> (0.07 * sampleRate);
    std::vector<float> left (length), right (length), sidechainLeft (length), sidechainRight (length);
    test::Noise noise (3);
    for (size_t i = 0; i < length; ++i)
    {
        const float level = i / burst % 2 == 0 ? 0.05f : 0.5f;
        left[i] = level * noise();
        right[i] = level * noise();
        const float sidechainLevel = i / sidechainBurst % 2 == 0 ? 0.5f : 0.02f;
        sidechainLeft[i] = sidechainLevel * noise();
        sidechainRight[i] = sidechainLevel * noise();
    }

    Engine engine;
    engine.prepare (sampleRate, 4096, 2);
    engine.setSettings (scene (dynamic, meteredSlot));
    for (size_t start = 0, n = 0; start < length; ++n)
    {
        if (insertZeroLength)
        {
            float* empty[] = { left.data(), right.data() };
            engine.process ({ empty, 2, 0 });
        }
        const auto count = std::min (static_cast<size_t> (blockAt (static_cast<int> (n))), length - start);
        float* main[] = { left.data() + start, right.data() + start };
        const float* sidechain[] = { sidechainLeft.data() + start, sidechainRight.data() + start };
        const ConstAudioBlock sidechainBlock { sidechain, 2, static_cast<int> (count) };
        engine.process ({ main, 2, static_cast<int> (count) }, &sidechainBlock);
        engine.readDetectionLevel();
        start += count;
    }
    left.insert (left.end(), right.begin(), right.end());
    return left;
}

struct Blocks
{
    const char* name;
    std::function<int (int)> at;
};

// From a sample at a time to more than the Engine was prepared for, and sizes changing every block.
Blocks anyBlocks()
{
    return GENERATE (Blocks { "1", [] (int) { return 1; } }, Blocks { "7", [] (int) { return 7; } },
                     Blocks { "100", [] (int) { return 100; } }, Blocks { "8192", [] (int) { return 8192; } },
                     Blocks { "1 to 1000, changing", [] (int n) { return 1 + n * 7919 % 1000; } });
}

// A Dynamic Bell's Live Gain every 10 ms for two seconds, on a tone at its Frequency that is loud
// for 200 ms of every 500.
std::vector<double> liveGainCourse (double sampleRate, const BandSettings& band)
{
    Settings settings;
    settings.bands[0] = band;
    const auto blockSize = static_cast<int> (std::lround (0.01 * sampleRate)); // whole at every sample rate checked
    Engine engine;
    engine.prepare (sampleRate, blockSize, 1);
    engine.setSettings (settings);

    std::vector<float> block (static_cast<size_t> (blockSize));
    float* main[] = { block.data() };
    std::vector<double> course;
    long n = 0;
    for (int b = 0; b < 200; ++b)
    {
        for (auto& sample : block)
        {
            const double seconds = static_cast<double> (n) / sampleRate;
            const double level = std::fmod (seconds, 0.5) < 0.2 ? 0.5 : 0.01;
            sample = static_cast<float> (level * std::sin (2.0 * std::numbers::pi * band.frequency * seconds));
            ++n;
        }
        engine.process ({ main, 1, blockSize });
        course.push_back (engine.liveGainDb (1));
    }
    return course;
}

} // namespace

TEST_CASE ("Without Dynamic Bands, the output is the same sample for sample however the host cuts it into blocks", "[sweep]")
{
    const double sampleRate = test::anySampleRate();
    const auto blocks = anyBlocks();
    const auto reference = play (sampleRate, false, [] (int) { return 512; });

    CAPTURE (sampleRate, blocks.name);
    REQUIRE (play (sampleRate, false, blocks.at) == reference);
}

TEST_CASE ("With Dynamic Bands, the output is the same sample for sample however the host cuts it into blocks", "[sweep]")
{
    const double sampleRate = test::anySampleRate();
    const auto blocks = anyBlocks();
    const int meteredSlot = GENERATE (22, 21); // a Dynamic Band, or a Band metered only
    const auto reference = play (sampleRate, true, [] (int) { return 512; }, meteredSlot);

    CAPTURE (sampleRate, blocks.name, meteredSlot);
    REQUIRE (play (sampleRate, true, blocks.at, meteredSlot) == reference);
}

TEST_CASE ("A zero-length block leaves the output the same sample for sample as no zero-length block", "[sweep]")
{
    const double sampleRate = test::anySampleRate();
    const bool dynamic = GENERATE (false, true);
    const int meteredSlot = GENERATE (21, 22); // a Dynamic Band, or a Band metered only
    const auto reference = play (sampleRate, dynamic, [] (int) { return 512; }, meteredSlot);
    const auto withZeroLength = play (sampleRate, dynamic, [] (int) { return 512; }, meteredSlot, true);

    CAPTURE (sampleRate, dynamic, meteredSlot);
    REQUIRE (withZeroLength == reference);
}

TEST_CASE ("A Dynamic Band's Live Gain follows the same course in time at every sample rate", "[sweep]")
{
    const double sampleRate = test::anySampleRate();
    const auto timing = GENERATE (0.0, 50.0, 100.0); // fastest, Auto and slowest Attack and Release
    const bool thresholdAuto = GENERATE (false, true);
    const BandSettings band { .inUse = true, .shape = Shape::Bell, .frequency = 1000.0, .q = 1.0, .dynamicRange = -12.0,
                              .threshold = -30.0, .thresholdAuto = thresholdAuto, .attack = timing, .release = timing };

    const auto reference = liveGainCourse (48000.0, band);
    const auto course = liveGainCourse (sampleRate, band);
    double difference = 0.0;
    for (size_t i = 0; i < course.size(); ++i)
        difference = std::max (difference, std::abs (course[i] - reference[i]));

    CAPTURE (sampleRate, timing, thresholdAuto);
    REQUIRE (difference < 0.5);
}
