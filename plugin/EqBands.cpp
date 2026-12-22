#include "EqBands.h"

#include "Parameters.h"
#include "PluginProcessor.h"
#include "plugkit/ui/AssumedSampleRate.h"

namespace eq1
{
namespace
{
AnalysisTap analysisTapOf (eq::Tap tap)
{
    switch (tap)
    {
        case eq::Tap::preEq: return AnalysisTap::PreEq;
        case eq::Tap::postEq: return AnalysisTap::PostEq;
        case eq::Tap::sidechain: return AnalysisTap::Sidechain;
    }
    return AnalysisTap::PreEq;
}

PluginProcessor::SoloHolder soloHolderOf (eq::EqHost::SoloHolder holder)
{
    return holder == eq::EqHost::SoloHolder::display ? PluginProcessor::SoloHolder::display : PluginProcessor::SoloHolder::panel;
}

// The field a parameter ID names after its "bandN_" prefix.
juce::String fieldOf (juce::String (*idOf) (int)) { return idOf (1).fromFirstOccurrenceOf ("_", false, false); }
} // namespace

eq::BandParameters bandParametersOf (PluginProcessor& processor)
{
    const BandSettings defaults;
    std::vector<eq::BandParameters::ExtraField> extras {
        { .name = fieldOf (parameters::thresholdId), .defaultValue = defaults.threshold },
        { .name = fieldOf (parameters::thresholdAutoId), .defaultValue = defaults.thresholdAuto ? 1.0 : 0.0 },
        { .name = fieldOf (parameters::attackId), .defaultValue = defaults.attack },
        { .name = fieldOf (parameters::releaseId), .defaultValue = defaults.release },
        { .name = fieldOf (parameters::detectionSourceId), .defaultValue = static_cast<double> (defaults.detectionSource), .setOnAdd = false },
        { .name = fieldOf (parameters::detectionRangeId), .defaultValue = static_cast<double> (defaults.detectionRange), .setOnAdd = false },
        { .name = fieldOf (parameters::detectionLowId), .defaultValue = defaults.detectionLow, .setOnAdd = false },
        { .name = fieldOf (parameters::detectionHighId), .defaultValue = defaults.detectionHigh, .setOnAdd = false },
    };
    eq::BandParameters bands (processor.parameterState(), numBandSlots, eq::BandParameters::eq1Ids(), std::move (extras));
    // As the Settings reader reads it: the parameter is in %.
    bands.gainScale = [gainScale = processor.parameterState().getRawParameterValue (parameters::gainScaleId)] { return gainScale->load() / 100.0; };
    return bands;
}

std::unique_ptr<eq::DynamicsSection> dynamicsSectionFor (PluginProcessor& processor, eq::BandParameters& bands)
{
    eq::DynamicsSection::Detector detector {
        [&processor] (int slot) { return processor.meteredSlot() == slot ? processor.readDetectionLevel() : -100.0; },
        [&processor] (int slot) { processor.setDetectionAudition (slot); },
        [&processor] { return processor.getChannelCountOfBus (true, 1) > 0; }
    };
    return std::make_unique<eq::DynamicsSection> (bands, processor.editHistory(), std::move (detector));
}

plugkit::ui::EditHistory& EqHostOf::editHistory() { return processor.editHistory(); }
double EqHostOf::sampleRate() const { return plugkit::ui::sampleRateOrAssumed (processor); }
bool EqHostOf::isStereoPlacementAvailable() const { return processor.isStereoPlacementAvailable(); }
int EqHostOf::displayRangeDb() const { return processor.displayRangeDb(); }
void EqHostOf::fitDisplayRangeToHeardGains() { processor.fitDisplayRangeToHeardGains(); }
double EqHostOf::liveGainDb (int slot) const { return processor.liveGainDb (slot); }
int EqHostOf::soloSlot() const { return processor.soloSlot(); }
void EqHostOf::holdSolo (int slot, SoloHolder holder) { processor.holdSolo (slot, soloHolderOf (holder)); }
void EqHostOf::releaseSolo (SoloHolder holder) { processor.releaseSolo (soloHolderOf (holder)); }
void EqHostOf::setMeteredBand (int slot) { processor.setMeteredBand (slot); }
bool EqHostOf::hasProcessedAudio() const { return processor.hasProcessedAudio(); }
const std::atomic<float>* EqHostOf::globalBypass() const { return processor.hostSettings().outputValues().globalBypass; }
plugkit::ui::AnalyzerSettings EqHostOf::analyzerSettings() const { return processor.analyzerSettings(); }
int EqHostOf::readAnalysis (eq::Tap tap, float* destination, int maxSamples)
{
    return processor.readAnalysis (analysisTapOf (tap), destination, maxSamples);
}
void EqHostOf::skipAnalysis (eq::Tap tap) { processor.skipAnalysis (analysisTapOf (tap)); }
int EqHostOf::analysisCapacity() const { return processor.analysisCapacity(); }
eq::ClipboardFormat EqHostOf::clipboardFormat() const { return eq1::clipboardFormat(); }

eq::ClipboardFormat clipboardFormat()
{
    eq::ClipboardFormat format;
    format.type = "eq1Bands";
    format.version = PluginProcessor::stateVersion;
    // No version has yet changed what a Band holds; the clipboard began at 3.
    format.migrate = [] (juce::ValueTree& tree) {
        static_assert (PluginProcessor::stateVersion == 3, "A new state version may change what a Band holds: add its step here");
        if (static_cast<int> (tree.getProperty ("version", 0)) < 3)
            tree.setProperty ("version", 3, nullptr);
    };
    return format;
}

} // namespace eq1
