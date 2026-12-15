#pragma once

// eq1's Bands on the clipboard, as eq1's tests read and write them: plugkit's clipboard (plugkit/ui/eq/BandClipboard.h)
// in eq1's format (clipboardFormat()), each Band as eq1's BandSettings rather than its fields by name.

#include "EqBands.h"
#include "Parameters.h"

#include <array>
#include <vector>

namespace eq1
{
namespace clipboardTest
{
    // A stored setting of a Band: its field name, and its plain value in BandSettings.
    struct Setting
    {
        juce::String (*idOf) (int slot);
        double (*get) (const BandSettings&);
        void (*set) (BandSettings&, double);
    };

    template <typename Choice>
    Choice choiceOf (double value, const juce::StringArray& names)
    {
        return static_cast<Choice> (juce::jlimit (0, names.size() - 1, juce::roundToInt (value)));
    }

    inline const std::array<Setting, 18>& settings()
    {
        static const std::array<Setting, 18> all { {
            { parameters::bypassId, [] (const BandSettings& b) { return b.bypass ? 1.0 : 0.0; }, [] (BandSettings& b, double v) { b.bypass = v >= 0.5; } },
            { parameters::shapeId, [] (const BandSettings& b) { return static_cast<double> (b.shape); },
              [] (BandSettings& b, double v) { b.shape = choiceOf<Shape> (v, parameters::shapeNames()); } },
            { parameters::frequencyId, [] (const BandSettings& b) { return b.frequency; }, [] (BandSettings& b, double v) { b.frequency = v; } },
            { parameters::gainId, [] (const BandSettings& b) { return b.gain; }, [] (BandSettings& b, double v) { b.gain = v; } },
            { parameters::qId, [] (const BandSettings& b) { return b.q; }, [] (BandSettings& b, double v) { b.q = v; } },
            { parameters::slopeId, [] (const BandSettings& b) { return b.slope; }, [] (BandSettings& b, double v) { b.slope = v; } },
            { parameters::brickwallId, [] (const BandSettings& b) { return b.brickwall ? 1.0 : 0.0; }, [] (BandSettings& b, double v) { b.brickwall = v >= 0.5; } },
            { parameters::placementId, [] (const BandSettings& b) { return static_cast<double> (b.placement); },
              [] (BandSettings& b, double v) { b.placement = choiceOf<StereoPlacement> (v, parameters::placementNames()); } },
            { parameters::dynamicRangeId, [] (const BandSettings& b) { return b.dynamicRange; }, [] (BandSettings& b, double v) { b.dynamicRange = v; } },
            { parameters::thresholdId, [] (const BandSettings& b) { return b.threshold; }, [] (BandSettings& b, double v) { b.threshold = v; } },
            { parameters::thresholdAutoId, [] (const BandSettings& b) { return b.thresholdAuto ? 1.0 : 0.0; },
              [] (BandSettings& b, double v) { b.thresholdAuto = v >= 0.5; } },
            { parameters::attackId, [] (const BandSettings& b) { return b.attack; }, [] (BandSettings& b, double v) { b.attack = v; } },
            { parameters::releaseId, [] (const BandSettings& b) { return b.release; }, [] (BandSettings& b, double v) { b.release = v; } },
            { parameters::dynamicsBypassId, [] (const BandSettings& b) { return b.dynamicsBypass ? 1.0 : 0.0; },
              [] (BandSettings& b, double v) { b.dynamicsBypass = v >= 0.5; } },
            { parameters::detectionSourceId, [] (const BandSettings& b) { return static_cast<double> (b.detectionSource); },
              [] (BandSettings& b, double v) { b.detectionSource = choiceOf<DetectionSource> (v, parameters::detectionSourceNames()); } },
            { parameters::detectionRangeId, [] (const BandSettings& b) { return static_cast<double> (b.detectionRange); },
              [] (BandSettings& b, double v) { b.detectionRange = choiceOf<DetectionRange> (v, parameters::detectionRangeNames()); } },
            { parameters::detectionLowId, [] (const BandSettings& b) { return b.detectionLow; }, [] (BandSettings& b, double v) { b.detectionLow = v; } },
            { parameters::detectionHighId, [] (const BandSettings& b) { return b.detectionHigh; }, [] (BandSettings& b, double v) { b.detectionHigh = v; } },
        } };
        return all;
    }

    inline juce::String fieldOf (const Setting& setting) { return setting.idOf (1).fromFirstOccurrenceOf ("_", false, false); }

    inline eq::CopiedBand copiedOf (const BandSettings& band)
    {
        eq::CopiedBand copied;
        for (const auto& setting : settings())
            copied[fieldOf (setting)] = setting.get (band);
        return copied;
    }

    inline BandSettings bandOf (const eq::CopiedBand& copied)
    {
        BandSettings band;
        band.inUse = true;
        for (const auto& setting : settings())
            if (const auto found = copied.find (fieldOf (setting)); found != copied.end())
                setting.set (band, found->second);
        return band;
    }

    inline std::vector<BandSettings> bandsOf (const std::vector<eq::CopiedBand>& copied)
    {
        std::vector<BandSettings> bands;
        for (const auto& band : copied)
            bands.push_back (bandOf (band));
        return bands;
    }
} // namespace clipboardTest

inline juce::ValueTree captureBands (const std::vector<BandSettings>& bands)
{
    std::vector<eq::CopiedBand> copied;
    for (const auto& band : bands)
        copied.push_back (clipboardTest::copiedOf (band));
    return eq::captureBands (clipboardFormat(), copied);
}

inline juce::String copiedText (const BandEditing& editing, const std::vector<int>& slots)
{
    return eq::copiedText (clipboardFormat(), editing, slots);
}

inline std::vector<BandSettings> readBands (const juce::ValueTree& tree)
{
    return clipboardTest::bandsOf (eq::readBands (clipboardFormat(), tree));
}

inline std::vector<BandSettings> clipboardBands (const juce::String& text)
{
    return clipboardTest::bandsOf (eq::clipboardBands (clipboardFormat(), text));
}

} // namespace eq1

namespace eq1
{
// Paste of eq1's Bands, as the display pastes the clipboard's.
inline std::vector<int> paste (BandEditing& editing, const std::vector<BandSettings>& bands)
{
    std::vector<eq::CopiedBand> copied;
    for (const auto& band : bands)
        copied.push_back (clipboardTest::copiedOf (band));
    return editing.paste (copied);
}
} // namespace eq1
