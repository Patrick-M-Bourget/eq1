#include "BandEditing.h"

#include "Parameters.h"
#include "PluginProcessor.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>
#include <utility>

namespace eq1
{

BandEditing::BandEditing (PluginProcessor& processor, EditHistory& editHistory)
    : parameters (processor.parameterState()), history (editHistory), bandLimit ([&processor] { return processor.bandLimit(); }),
      reader (processor.hostSettings())
{
}

BandEditing::~BandEditing()
{
    endDrag();
    endDynamicRangeDrag();
}

juce::RangedAudioParameter& BandEditing::parameter (const juce::String& id) const
{
    return parameters::lookUp (parameters, id);
}

void BandEditing::setWithinGesture (const juce::String& id, double value)
{
    auto& p = parameter (id);
    p.setValueNotifyingHost (p.convertTo0to1 (p.getNormalisableRange().snapToLegalValue (static_cast<float> (value))));
}

void BandEditing::set (const juce::String& id, double value)
{
    auto& p = parameter (id);
    p.beginChangeGesture();
    setWithinGesture (id, value);
    p.endChangeGesture();
}

BandSettings BandEditing::band (int slot) const
{
    return reader.band (slot);
}

Settings BandEditing::settings() const
{
    return reader.read();
}

double BandEditing::storedGain (double heard) const
{
    Settings whole;
    reader.outputValues().readInto (whole);
    const double gainScale = whole.gainScale;
    return gainScale > 0.0 ? heard / gainScale : 0.0;
}

bool BandEditing::isFull() const
{
    return freeSlots() == 0;
}

int BandEditing::freeSlots() const
{
    return static_cast<int> (lowestFreeSlots().size());
}

std::vector<int> BandEditing::unusedSlots() const
{
    std::vector<int> free;
    for (int slot = 1; slot <= numBandSlots; ++slot)
        if (! band (slot).inUse)
            free.push_back (slot);
    return free;
}

std::vector<int> BandEditing::lowestFreeSlots() const
{
    auto free = unusedSlots();
    const int inUse = numBandSlots - static_cast<int> (free.size());
    const int allowed = std::max (0, bandLimit() - inUse);
    free.resize (std::min (free.size(), static_cast<size_t> (allowed)));
    return free;
}

bool BandEditing::isAtBandCap() const
{
    return lowestFreeSlots().empty() && ! unusedSlots().empty();
}

void BandEditing::noteBlocked (size_t wanted, size_t got)
{
    // The cap, not a lack of Band Slots, when a slot is still unused.
    if (got < wanted && ! unusedSlots().empty() && onBandCapReached)
        onBandCapReached();
}

std::optional<int> BandEditing::add (double frequency, double gain)
{
    const auto free = lowestFreeSlots();
    if (free.empty())
    {
        if (isAtBandCap() && onBandCapReached)
            onBandCapReached();
        return std::nullopt;
    }
    const int slot = free.front();
    // The slot's settings first, so the audio never plays the Band with what the slot held before.
    const BandSettings defaults;
    history.beginTransaction();
    set (parameters::shapeId (slot), static_cast<double> (defaults.shape));
    set (parameters::frequencyId (slot), frequency);
    set (parameters::gainId (slot), storedGain (gain));
    set (parameters::qId (slot), defaults.q);
    set (parameters::slopeId (slot), defaults.slope);
    set (parameters::brickwallId (slot), static_cast<double> (defaults.brickwall));
    set (parameters::placementId (slot), static_cast<double> (defaults.placement));
    set (parameters::dynamicRangeId (slot), defaults.dynamicRange);
    set (parameters::thresholdId (slot), defaults.threshold);
    set (parameters::thresholdAutoId (slot), static_cast<double> (defaults.thresholdAuto));
    set (parameters::attackId (slot), defaults.attack);
    set (parameters::releaseId (slot), defaults.release);
    set (parameters::dynamicsBypassId (slot), static_cast<double> (defaults.dynamicsBypass));
    set (parameters::bypassId (slot), 0.0);
    set (parameters::inUseId (slot), 1.0);
    history.endTransaction();
    return slot;
}

std::optional<int> BandEditing::grab (double frequency)
{
    history.beginTransaction();
    const auto slot = add (frequency, 0.0);
    if (! slot)
    {
        history.endTransaction();
        return slot;
    }
    beginDrag ({ *slot });
    grabbing = true;
    return slot;
}

void BandEditing::deleteBand (int slot)
{
    set (parameters::inUseId (slot), 0.0);
}

void BandEditing::deleteBands (const std::vector<int>& slotsToDelete)
{
    history.beginTransaction();
    for (int slot : slotsToDelete)
        deleteBand (slot);
    history.endTransaction();
}

void BandEditing::beginDrag (std::vector<int> slotsToDrag)
{
    endDrag();
    for (int slot : slotsToDrag)
    {
        const auto settings = band (slot);
        dragged.push_back ({ slot, settings.frequency, settings.gain, hasGain (settings.shape) });
        parameter (parameters::frequencyId (slot)).beginChangeGesture();
        if (dragged.back().movesGain)
            parameter (parameters::gainId (slot)).beginChangeGesture();
    }
}

void BandEditing::dragBy (double frequencyRatio, double gainOffset)
{
    if (dragged.empty())
        return;
    gainOffset = storedGain (gainOffset);
    // The furthest the group can go before one of its Bands leaves a range.
    const auto& frequencyRange = parameter (parameters::frequencyId (1)).getNormalisableRange();
    const auto& gainRange = parameter (parameters::gainId (1)).getNormalisableRange();
    for (const auto& d : dragged)
    {
        frequencyRatio = juce::jlimit (frequencyRange.start / d.frequency, frequencyRange.end / d.frequency, frequencyRatio);
        if (d.movesGain)
            gainOffset = juce::jlimit (gainRange.start - d.gain, gainRange.end - d.gain, gainOffset);
    }
    for (const auto& d : dragged)
    {
        setWithinGesture (parameters::frequencyId (d.slot), d.frequency * frequencyRatio);
        if (d.movesGain)
            setWithinGesture (parameters::gainId (d.slot), d.gain + gainOffset);
    }
}

void BandEditing::endDrag()
{
    for (const auto& d : dragged)
    {
        parameter (parameters::frequencyId (d.slot)).endChangeGesture();
        if (d.movesGain)
            parameter (parameters::gainId (d.slot)).endChangeGesture();
    }
    dragged.clear();
    if (std::exchange (grabbing, false))
        history.endTransaction();
}

void BandEditing::beginDynamicRangeDrag (int slot)
{
    endDynamicRangeDrag();
    rangeDragged = slot;
    history.beginTransaction();
    parameter (parameters::dynamicRangeId (slot)).beginChangeGesture();
}

void BandEditing::dragDynamicRangeTo (double heardEnd)
{
    if (rangeDragged == 0)
        return;
    Settings whole;
    reader.outputValues().readInto (whole);
    if (whole.gainScale < 0.01)
        return;
    const double stored = heardEnd / whole.gainScale - band (rangeDragged).gain;
    setWithinGesture (parameters::dynamicRangeId (rangeDragged), std::round (stored * 2.0) / 2.0);
}

void BandEditing::endDynamicRangeDrag()
{
    if (rangeDragged == 0)
        return;
    parameter (parameters::dynamicRangeId (std::exchange (rangeDragged, 0))).endChangeGesture();
    history.endTransaction();
}

void BandEditing::setDynamicRange (int slot, double dynamicRange)
{
    set (parameters::dynamicRangeId (slot), dynamicRange);
}

void BandEditing::nudge (const std::vector<int>& slotsToNudge, double semitones, double gainOffset)
{
    // A drag from where the Bands are, so they stop together as a drag's do.
    beginDrag (slotsToNudge);
    dragBy (std::pow (2.0, semitones / 12.0), gainOffset);
    endDrag();
}

void BandEditing::scaleQ (int slot, double factor)
{
    set (parameters::qId (slot), band (slot).q * factor);
}

void BandEditing::scaleQ (const std::vector<int>& slotsToScale, double factor)
{
    history.beginTransaction();
    for (int slot : slotsToScale)
        scaleQ (slot, factor);
    history.endTransaction();
}

void BandEditing::setShape (int slot, Shape shape)
{
    set (parameters::shapeId (slot), static_cast<double> (shape));
}

void BandEditing::editEach (const std::vector<int>& slotsToEdit, const std::function<void (int, const BandSettings&)>& edit)
{
    history.beginTransaction();
    for (int slot : slotsToEdit)
        edit (slot, band (slot));
    history.endTransaction();
}

void BandEditing::setBypass (const std::vector<int>& slotsToEdit, bool bypass)
{
    editEach (slotsToEdit, [&] (int slot, const BandSettings&) { set (parameters::bypassId (slot), bypass ? 1.0 : 0.0); });
}

void BandEditing::invertGain (const std::vector<int>& slotsToEdit)
{
    editEach (slotsToEdit, [&] (int slot, const BandSettings& settings) {
        if (! hasGain (settings.shape))
            return;
        set (parameters::gainId (slot), -settings.gain);
        set (parameters::dynamicRangeId (slot), -settings.dynamicRange);
    });
}

void BandEditing::clearDynamics (const std::vector<int>& slotsToEdit)
{
    const BandSettings defaults;
    editEach (slotsToEdit, [&] (int slot, const BandSettings& settings) {
        if (! hasDynamics (settings.shape))
            return;
        set (parameters::dynamicRangeId (slot), defaults.dynamicRange);
        set (parameters::thresholdId (slot), defaults.threshold);
        set (parameters::thresholdAutoId (slot), static_cast<double> (defaults.thresholdAuto));
        set (parameters::attackId (slot), defaults.attack);
        set (parameters::releaseId (slot), defaults.release);
        set (parameters::dynamicsBypassId (slot), static_cast<double> (defaults.dynamicsBypass));
        set (parameters::detectionSourceId (slot), static_cast<double> (defaults.detectionSource));
        set (parameters::detectionRangeId (slot), static_cast<double> (defaults.detectionRange));
        set (parameters::detectionLowId (slot), defaults.detectionLow);
        set (parameters::detectionHighId (slot), defaults.detectionHigh);
    });
}

void BandEditing::setShape (const std::vector<int>& slotsToEdit, Shape shape)
{
    editEach (slotsToEdit, [&] (int slot, const BandSettings&) { setShape (slot, shape); });
}

void BandEditing::setSlope (const std::vector<int>& slotsToEdit, double slope)
{
    editEach (slotsToEdit, [&] (int slot, const BandSettings& settings) {
        if (! hasSlope (settings.shape))
            return;
        set (parameters::slopeId (slot), slope);
        if (isCut (settings.shape))
            set (parameters::brickwallId (slot), 0.0);
    });
}

void BandEditing::setBrickwall (const std::vector<int>& slotsToEdit)
{
    editEach (slotsToEdit, [&] (int slot, const BandSettings& settings) {
        if (isCut (settings.shape))
            set (parameters::brickwallId (slot), 1.0);
    });
}

void BandEditing::setPlacement (const std::vector<int>& slotsToEdit, StereoPlacement placement)
{
    editEach (slotsToEdit, [&] (int slot, const BandSettings&) { set (parameters::placementId (slot), static_cast<double> (placement)); });
}

std::vector<int> BandEditing::split (const std::vector<int>& slotsToSplit)
{
    std::vector<int> stereo;
    for (int slot : slotsToSplit)
        if (const auto settings = band (slot); settings.inUse && settings.placement == StereoPlacement::Stereo)
            stereo.push_back (slot);
    std::sort (stereo.begin(), stereo.end(), [this] (int a, int b) { return std::pair (band (a).frequency, a) < std::pair (band (b).frequency, b); });

    // Every setting a Right half copies from its Stereo Band, by normalised value so it is exact.
    using IdOf = juce::String (*) (int);
    static constexpr std::array<IdOf, 17> copied {
        parameters::frequencyId,       parameters::gainId,           parameters::qId,             parameters::bypassId,
        parameters::shapeId,           parameters::slopeId,          parameters::brickwallId,     parameters::dynamicRangeId,
        parameters::thresholdId,       parameters::thresholdAutoId,  parameters::attackId,        parameters::releaseId,
        parameters::dynamicsBypassId,  parameters::detectionSourceId, parameters::detectionRangeId, parameters::detectionLowId,
        parameters::detectionHighId,
    };
    // Each Right half takes the next free slot, lowest first.
    const auto free = lowestFreeSlots();
    const auto wanted = stereo.size();
    stereo.resize (std::min (stereo.size(), free.size()));
    std::vector<int> lefts;
    history.beginTransaction();
    for (size_t i = 0; i < stereo.size(); ++i)
    {
        const int slot = stereo[i], right = free[i];
        // The new Band's settings first, so the audio never plays it with what the slot held before.
        for (auto idOf : copied)
        {
            auto& to = parameter (idOf (right));
            to.beginChangeGesture();
            to.setValueNotifyingHost (parameter (idOf (slot)).getValue());
            to.endChangeGesture();
        }
        set (parameters::placementId (right), static_cast<double> (StereoPlacement::Right));
        set (parameters::placementId (slot), static_cast<double> (StereoPlacement::Left));
        set (parameters::inUseId (right), 1.0);
        lefts.push_back (slot);
    }
    history.endTransaction();
    noteBlocked (wanted, lefts.size());
    std::sort (lefts.begin(), lefts.end());
    return lefts;
}

std::vector<int> BandEditing::paste (const std::vector<BandSettings>& bands)
{
    const auto free = lowestFreeSlots();
    // The lowest-Frequency Bands that fit, then back in the order given.
    std::vector<size_t> chosen (bands.size());
    std::iota (chosen.begin(), chosen.end(), size_t { 0 });
    std::stable_sort (chosen.begin(), chosen.end(), [&bands] (size_t a, size_t b) { return bands[a].frequency < bands[b].frequency; });
    chosen.resize (std::min (chosen.size(), free.size()));
    std::sort (chosen.begin(), chosen.end());

    std::vector<int> pasted;
    history.beginTransaction();
    for (size_t i : chosen)
    {
        const auto& pastedBand = bands[i];
        const int slot = free[pasted.size()];
        // The slot's settings first, so the audio never plays the Band with what the slot held before.
        set (parameters::bypassId (slot), static_cast<double> (pastedBand.bypass));
        set (parameters::shapeId (slot), static_cast<double> (pastedBand.shape));
        set (parameters::frequencyId (slot), pastedBand.frequency);
        set (parameters::gainId (slot), pastedBand.gain);
        set (parameters::qId (slot), pastedBand.q);
        set (parameters::slopeId (slot), pastedBand.slope);
        set (parameters::brickwallId (slot), static_cast<double> (pastedBand.brickwall));
        set (parameters::placementId (slot), static_cast<double> (pastedBand.placement));
        set (parameters::dynamicRangeId (slot), pastedBand.dynamicRange);
        set (parameters::thresholdId (slot), pastedBand.threshold);
        set (parameters::thresholdAutoId (slot), static_cast<double> (pastedBand.thresholdAuto));
        set (parameters::attackId (slot), pastedBand.attack);
        set (parameters::releaseId (slot), pastedBand.release);
        set (parameters::dynamicsBypassId (slot), static_cast<double> (pastedBand.dynamicsBypass));
        set (parameters::detectionSourceId (slot), static_cast<double> (pastedBand.detectionSource));
        set (parameters::detectionRangeId (slot), static_cast<double> (pastedBand.detectionRange));
        set (parameters::detectionLowId (slot), pastedBand.detectionLow);
        set (parameters::detectionHighId (slot), pastedBand.detectionHigh);
        set (parameters::inUseId (slot), 1.0);
        pasted.push_back (slot);
    }
    history.endTransaction();
    noteBlocked (bands.size(), pasted.size());
    return pasted;
}

} // namespace eq1
