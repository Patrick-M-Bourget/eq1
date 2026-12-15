#include "PluginProcessor.h"

#include "LicenseConfig.h"
#include "Parameters.h"
#include "PluginEditor.h"
#include "plugkit/ui/PresetSettings.h"
#include "staple/Tokens.h"

#include <cmath>

namespace eq1
{
using plugkit::ui::restoredNumber;

namespace
{
void migrate (juce::ValueTree& state);

Session::Config withEq1State (Session::Config config)
{
    using namespace staple::tokens::layout;
    config.stateVersion = PluginProcessor::stateVersion;
    config.migrate = migrate;
    config.window = { .defaultSize = { windowWidth, windowHeight },
                      .minimum = { minimumWidth, minimumHeight },
                      .maximum = { maximumWidth, maximumHeight } };
    return config;
}
} // namespace

PluginProcessor::PluginProcessor (juce::File userSettingsFile, juce::File presetFolder, std::optional<plugkit::ui::Entitlement::Config> licensing)
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withInput ("Sidechain", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      parameters (*this, nullptr, "eq1", parameters::createLayout()),
      pluginSession (*this, parameters, withEq1State (sessionConfig (std::move (userSettingsFile), std::move (presetFolder))))
{
    if (licensing)
        licence = std::make_unique<plugkit::ui::Entitlement> (std::move (*licensing));
    seenGains = currentHeardGains();
}

plugkit::ui::Entitlement::Config PluginProcessor::licensingConfig()
{
    return { .product = licensing::product,
             .company = licensing::company,
             .majorVersion = licensing::majorVersion,
             .publicKey = licensing::publicKey };
}

void PluginProcessor::prepareToPlay (double sampleRate, int maximumExpectedSamplesPerBlock)
{
    engine.prepare (sampleRate, maximumExpectedSamplesPerBlock, getTotalNumOutputChannels());
    processedAudio.store (false, std::memory_order_relaxed);
    publishedSincePrepare = false;
}

bool PluginProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    // Mono and stereo tracks, the same in and out, with a stereo, mono or no Sidechain.
    const auto& main = layouts.getMainOutputChannelSet();
    const auto sidechain = layouts.getChannelSet (true, 1);
    return layouts.getMainInputChannelSet() == main
           && (main == juce::AudioChannelSet::mono() || main == juce::AudioChannelSet::stereo())
           && (sidechain.isDisabled() || sidechain == juce::AudioChannelSet::mono() || sidechain == juce::AudioChannelSet::stereo());
}

void PluginProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    // The Engine flushes subnormal numbers for its own duration (plugkit's dsp/include/plugkit/NoSubnormals.h); nothing
    // here computes on the audio.
    // Host Automation arrives on the audio thread, so the snapshot is taken here, once per block.
    // The Band Cap: under the Free Tier, the Bands after the first 6 in use are bypassed here, never in the host
    // parameters, so the saved state and Host Automation keep them.
    auto settings = withBandCap (reader.read(), bandLimit());
    settings.soloSlot = heldSoloSlot.load();
    settings.auditionSlot = heldAuditionSlot.load();
    settings.meteredSlot = heldMeteredSlot.load();
    // Published only when it differs from the last one: a block with no edits does no settings work.
    if (! publishedSincePrepare || settings != publishedSettings)
    {
        publishedSettings = settings;
        publishedSincePrepare = true;
        engine.setSettings (settings);
        publications.fetch_add (1, std::memory_order_relaxed);
    }

    auto main = getBusBuffer (buffer, false, 0);
    const auto sidechainBuffer = getBusBuffer (buffer, true, 1);
    const ConstAudioBlock sidechain { sidechainBuffer.getArrayOfReadPointers(), sidechainBuffer.getNumChannels(), sidechainBuffer.getNumSamples() };
    engine.process ({ main.getArrayOfWritePointers(), main.getNumChannels(), main.getNumSamples() },
                    sidechain.numChannels > 0 ? &sidechain : nullptr);
    processedAudio.store (true, std::memory_order_relaxed);
}

juce::AudioProcessorEditor* PluginProcessor::createEditor()
{
    return new PluginEditor (*this);
}

namespace
{
const juce::Identifier versionProperty { "version" }, displayRangeProperty { "displayRangeDb" }, outputMeterShownProperty { "outputMeterShown" };

// Brings a saved state from an older version up to stateVersion, one version at a time.
void migrate (juce::ValueTree& state)
{
    const int version = state.getProperty (versionProperty, 0);
    // 0 to 1: the state gained its version and nothing else.
    if (version < 1)
        state.setProperty (versionProperty, 1, nullptr);
    // 1 to 2: A/B Compare. The settings are side A's, and B is a copy of them.
    if (version < 2)
    {
        state.appendChild (ABCompare::initialState(), nullptr);
        state.setProperty (versionProperty, 2, nullptr);
    }
    // 2 to 3: each side's Loaded Preset. Neither side has one.
    if (version < 3)
        state.setProperty (versionProperty, 3, nullptr);
}
const juce::Identifier analyzerType { "Analyzer" }, showPreEqProperty { "showPreEq" }, showPostEqProperty { "showPostEq" },
    showSidechainProperty { "showSidechain" },
    rangeProperty { "rangeDb" }, speedProperty { "speed" }, resolutionProperty { "resolution" }, analyzerTiltProperty { "tiltDbPerOctave" },
    peakHoldProperty { "peakHold" };

juce::ValueTree toTree (const AnalyzerSettings& a)
{
    return juce::ValueTree (analyzerType)
        .setProperty (showPreEqProperty, a.showPreEq, nullptr)
        .setProperty (showPostEqProperty, a.showPostEq, nullptr)
        .setProperty (showSidechainProperty, a.showSidechain, nullptr)
        .setProperty (rangeProperty, a.rangeDb, nullptr)
        .setProperty (speedProperty, static_cast<int> (a.speed), nullptr)
        .setProperty (resolutionProperty, static_cast<int> (a.resolution), nullptr)
        .setProperty (analyzerTiltProperty, a.tiltDbPerOctave, nullptr)
        .setProperty (peakHoldProperty, a.peakHold, nullptr);
}

template <typename Enum>
Enum restoredChoice (const juce::var& saved, Enum defaultValue, Enum first, Enum last)
{
    return static_cast<Enum> (
        juce::roundToInt (restoredNumber (saved, static_cast<double> (defaultValue), static_cast<double> (first), static_cast<double> (last))));
}

AnalyzerSettings fromTree (const juce::ValueTree& tree)
{
    const AnalyzerSettings defaults;
    const int range = tree.getProperty (rangeProperty, defaults.rangeDb);
    return { .showPreEq = tree.getProperty (showPreEqProperty, defaults.showPreEq),
             .showPostEq = tree.getProperty (showPostEqProperty, defaults.showPostEq),
             .showSidechain = tree.getProperty (showSidechainProperty, defaults.showSidechain),
             .rangeDb = range == 60 || range == 120 ? range : 90,
             .speed = restoredChoice (tree.getProperty (speedProperty, static_cast<int> (defaults.speed)), defaults.speed, AnalyzerSpeed::verySlow, AnalyzerSpeed::veryFast),
             .resolution = restoredChoice (tree.getProperty (resolutionProperty, static_cast<int> (defaults.resolution)),
                                           defaults.resolution,
                                           AnalyzerResolution::low,
                                           AnalyzerResolution::maximum),
             .tiltDbPerOctave = restoredNumber (tree.getProperty (analyzerTiltProperty, defaults.tiltDbPerOctave), defaults.tiltDbPerOctave, 0.0, 6.0),
             .peakHold = tree.getProperty (peakHoldProperty, defaults.peakHold) };
}
} // namespace

AnalyzerSettings PluginProcessor::analyzerSettings() const
{
    const juce::SpinLock::ScopedLockType lock (analyzerLock);
    return analyzer;
}

void PluginProcessor::setAnalyzerSettings (const AnalyzerSettings& settings)
{
    const juce::SpinLock::ScopedLockType lock (analyzerLock);
    analyzer = settings;
}

void PluginProcessor::setDisplayRangeDb (int rangeDb)
{
    displayRange = rangeDb == 6 || rangeDb == 30 ? rangeDb : 12;
}

HeardGains PluginProcessor::currentHeardGains() const
{
    return heardGains (reader.read());
}

void PluginProcessor::fitDisplayRangeToHeardGains()
{
    if (pluginSession.editHistory().isEditing())
        return;
    const int begun = restoresBegun.load();
    const auto now = currentHeardGains();
    const juce::SpinLock::ScopedLockType lock (seenGainsLock);
    // A restore in progress, or one since this look began, sets the range and what is seen itself.
    if (restoresBegun.load() != begun || restoresDone.load() != begun)
        return;
    setDisplayRangeDb (fittedDisplayRangeDb (displayRangeDb(), seenGains, now));
    seenGains = now;
}

void PluginProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = pluginSession.saved();
    state.setProperty (displayRangeProperty, displayRangeDb(), nullptr);
    state.setProperty (outputMeterShownProperty, isOutputMeterShown(), nullptr);
    state.appendChild (toTree (analyzerSettings()), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void PluginProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes); xml != nullptr && xml->hasTagName (parameters.state.getType()))
    {
        setSolo (0);
        setDetectionAudition (0);
        setMeteredBand (0);
        clearClipLights();
        {
            const juce::SpinLock::ScopedLockType lock (seenGainsLock);
            ++restoresBegun;
        }
        pluginSession.restore (juce::ValueTree::fromXml (*xml), [this] (juce::ValueTree& state) {
            setDisplayRangeDb (state.getProperty (displayRangeProperty, 12));
            state.removeProperty (displayRangeProperty, nullptr);
            // Shown in a session saved before the Output Meter.
            setOutputMeterShown (state.getProperty (outputMeterShownProperty, true));
            state.removeProperty (outputMeterShownProperty, nullptr);
            if (auto saved = state.getChildWithName (analyzerType); saved.isValid())
            {
                setAnalyzerSettings (fromTree (saved));
                state.removeChild (saved, nullptr);
            }
        });
        const auto restored = currentHeardGains();
        const juce::SpinLock::ScopedLockType lock (seenGainsLock);
        seenGains = restored;
        ++restoresDone;
    }
}

} // namespace eq1

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new eq1::PluginProcessor (plugkit::ui::UserSettings::defaultFile (eq1::productName), {}, eq1::PluginProcessor::licensingConfig());
}
