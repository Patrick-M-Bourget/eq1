#pragma once

#include "plugkit/Smoother.h"
#include "plugkit/Units.h"
#include "eq1/Settings.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace eq1
{

using plugkit::Smoother;
using plugkit::decibelsToGain;
using plugkit::glideTimeConstantSeconds;
using plugkit::isIdentity;

// The output stage after every Band: Output Gain, Output Pan in its Pan Mode and Phase Invert, folded
// into one mix of the two channels, each of whose four amounts glides, so any change is click-free.
class Output
{
public:
    void prepare (double sampleRate, int channels)
    {
        numChannels = channels;
        for (auto& amount : amounts)
            amount.configure (glideTimeConstantSeconds * sampleRate, 1.0e-6);
    }

    // With snap, the new settings take effect at once instead of gliding. extraGainDb is added to
    // Output Gain.
    void setSettings (const Settings& settings, double extraGainDb, bool snap)
    {
        const auto target = mixOf (settings, extraGainDb);
        for (size_t i = 0; i < amounts.size(); ++i)
        {
            if (snap)
                amounts[i].reset (target[i]);
            else
                amounts[i].setTarget (target[i]);
        }
    }

    void process (float* const* channels, int channelCount, int numSamples)
    {
        if (channelCount < 2 || numChannels < 2)
        {
            processMono (channels, channelCount, numSamples);
            return;
        }
        if (! moving() && isIdentity())
            return;
        float* left = channels[0];
        float* right = channels[1];
        // Each amount glides while any moves; once all have settled, next() would return each one's goal
        // exactly, so the rest is mixed with those as constants, sample for sample the same.
        int i = 0;
        for (; i < numSamples && ! settled(); ++i)
            mixSample (left, right, i, { amounts[0].next(), amounts[1].next(), amounts[2].next(), amounts[3].next() });
        const Mix settledMix { amounts[0].value(), amounts[1].value(), amounts[2].value(), amounts[3].value() };
        for (; i < numSamples; ++i)
            mixSample (left, right, i, settledMix);
    }

private:
    // left = ll * left + lr * right, right = rl * left + rr * right; on mono only ll applies.
    using Mix = std::array<double, 4>;

    Mix mixOf (const Settings& settings, double extraGainDb) const
    {
        const double gain = decibelsToGain (settings.outputGainDb + extraGainDb) * (settings.phaseInvert ? -1.0 : 1.0);
        if (numChannels < 2)
            return { gain, 0.0, 0.0, 0.0 };
        const double pan = std::clamp (settings.outputPan, -1.0, 1.0);
        const double first = gain * std::min (1.0, 1.0 - pan), second = gain * std::min (1.0, 1.0 + pan);
        if (settings.panMode == PanMode::LeftRight)
            return { first, 0.0, 0.0, second };
        // Encode Mid and Side, scale them, decode: L = M + S, R = M - S.
        const double same = 0.5 * (first + second), cross = 0.5 * (first - second);
        return { same, cross, cross, same };
    }

    // The one body of the stereo mix, for a gliding or a settled sample alike.
    static void mixSample (float* left, float* right, int i, const Mix& mix)
    {
        const double l = left[i], r = right[i];
        left[i] = static_cast<float> (mix[0] * l + mix[1] * r);
        right[i] = static_cast<float> (mix[2] * l + mix[3] * r);
    }

    // The one body of the mono gain, for a gliding or a settled sample alike.
    static void gainSample (float* const* channels, int channelCount, int i, double gain)
    {
        for (int ch = 0; ch < channelCount; ++ch)
            channels[ch][i] = static_cast<float> (gain * channels[ch][i]);
    }

    void processMono (float* const* channels, int channelCount, int numSamples)
    {
        if (! moving() && amounts[0].value() == 1.0)
            return;
        int i = 0;
        for (; i < numSamples && ! settled(); ++i)
        {
            for (size_t a = 1; a < amounts.size(); ++a)
                amounts[a].next();
            gainSample (channels, channelCount, i, amounts[0].next());
        }
        const double settledGain = amounts[0].value();
        for (; i < numSamples; ++i)
            gainSample (channels, channelCount, i, settledGain);
    }

    bool moving() const
    {
        return std::any_of (amounts.begin(), amounts.end(), [] (const Smoother& amount) { return amount.isMoving(); });
    }

    // Every amount at rest on its goal, so stepping it would change nothing.
    bool settled() const
    {
        return std::all_of (amounts.begin(), amounts.end(), [] (const Smoother& amount) { return amount.isSettled(); });
    }

    bool isIdentity() const
    {
        return amounts[0].value() == 1.0 && amounts[1].value() == 0.0 && amounts[2].value() == 0.0 && amounts[3].value() == 1.0;
    }

    int numChannels = 0;
    std::array<Smoother, 4> amounts;
};

} // namespace eq1
