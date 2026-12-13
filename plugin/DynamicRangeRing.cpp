#include "DynamicRangeRing.h"

#include "PluginProcessor.h"
#include "staple/Tokens.h"

#include <cmath>

namespace eq1
{

namespace
{
namespace tokens = staple::tokens;
} // namespace

DynamicRangeRing::DynamicRangeRing (PluginProcessor& p, staple::Knob& gain)
    : RangeRing (gain, "Dynamic Range"), processor (p), output (p.hostSettings().outputValues())
{
    liveValue = [this] { return liveGain(); };
    bypassed = [this] { return band != nullptr && parameters::isOn (band->dynamicsBypass); };
}

void DynamicRangeRing::show (int newSlot)
{
    restart();
    slot = newSlot;
    attachment.reset();
    if (slot == 0)
    {
        setActive (false);
        return;
    }
    auto& state = processor.parameterState();
    band = &processor.hostSettings().slotValues (slot);
    attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, parameters::dynamicRangeId (slot), *this);
    describe (parameters::lookUp (state, parameters::dynamicRangeId (slot)));
    setActive (true);
}

std::optional<double> DynamicRangeRing::liveGain() const
{
    if (parameters::isOn (band->dynamicsBypass) || parameters::isOn (band->bypass) || parameters::isOn (output.globalBypass))
        return std::nullopt;
    // Live Gain is heard under Gain Scale, the ring shows stored dB: its movement from the heard Gain, unscaled, is
    // drawn from the stored Gain.
    const double scale = output.gainScale->load() / 100.0;
    const double movement = processor.liveGainDb (slot) - knob.getValue() * scale;
    if (processor.hasProcessedAudio() && scale > 0.0 && std::abs (movement) >= tokens::knob::liveGainMinimum)
        return knob.getValue() + movement / scale;
    return std::nullopt;
}

} // namespace eq1
