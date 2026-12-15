#pragma once

#include "BandCap.h"
#include "DisplayRange.h"
#include "Parameters.h"
#include "PresetIdentity.h"
#include "eq1/Engine.h"
#include "plugkit/ui/AnalyzerSettings.h"
#include "plugkit/ui/ClipLights.h"
#include "plugkit/ui/Licensing.h"
#include "plugkit/ui/OutputLevelSource.h"
#include "plugkit/ui/Session.h"
#include "plugkit/ui/UiScale.h"
#include "staple/Tokens.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <cstdint>
#include <memory>
#include <optional>

namespace eq1
{
using plugkit::ui::ABCompare;
using plugkit::ui::AnalyzerResolution;
using plugkit::ui::AnalyzerSettings;
using plugkit::ui::AnalyzerSpeed;
using plugkit::ui::CompareSide;
using plugkit::ui::EditHistory;
namespace uiScale = plugkit::ui::uiScale;

class PluginProcessor final : public juce::AudioProcessor, public plugkit::ui::OutputLevelSource
{
public:
    // userSettingsFile keeps the UI Scale last picked, across instances (UserSettings). Without one, as in
    // tests, nothing is kept and a new instance opens at 100%. presetFolder is where User Presets are kept,
    // or Documents/eq1/Presets when it is empty. licensing is the machine's Tier (plugkit's Entitlement, ADR 0004):
    // the plugin passes licensingConfig(); without one, as in tests, nothing is capped (bandLimit() is 24).
    explicit PluginProcessor (juce::File userSettingsFile = {}, juce::File presetFolder = {},
                              std::optional<plugkit::ui::Entitlement::Config> licensing = std::nullopt);

    // eq1's Tier settings (LicenseConfig.h) with the machine's default files.
    static plugkit::ui::Entitlement::Config licensingConfig();

    // The machine's Tier, or nullptr when this instance has no licensing (tests). Message thread only, but tier() and
    // isPro() are safe from any thread.
    plugkit::ui::Entitlement* entitlement() { return licence.get(); }
    // How many Bands may process: the Band Cap under the Free Tier, else every Band Slot. From any thread.
    int bandLimit() const { return licence != nullptr && ! licence->isPro() ? bandCap : numBandSlots; }

    void prepareToPlay (double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    // False on a mono track, where the editor offers no Stereo Placement. Each Band keeps its stored
    // Stereo Placement there, and the sound follows what a mono signal has: all Mid, Left and Right the same.
    bool isStereoPlacementAvailable() const { return getMainBusNumOutputChannels() > 1; }

    // False on a mono track, where the editor offers no Output Pan or Pan Mode; they keep their
    // values and have no effect there.
    bool isOutputPanAvailable() const { return getMainBusNumOutputChannels() > 1; }

    // The host parameters and the editor's settings, saved with the plugin.
    juce::AudioProcessorValueTreeState& parameterState() { return parameters; }

    // The host parameters as Settings: the one table of them, which the audio thread and the editor
    // both read, from any thread.
    const parameters::SettingsReader& hostSettings() const { return reader; }

    // The session state (plugkit's Session), which the header's Preset group takes. The calls below are its own.
    Session& session() { return pluginSession; }

    // The undo history of the editor's edits. It outlives the editor, and restoring a session empties it.
    EditHistory& editHistory() { return pluginSession.editHistory(); }

    // A/B Compare: which side the host parameters hold, from any thread; selecting a side and copying
    // the side you're on to the other side, each one undo step, from the message thread only.
    CompareSide compareSide() const { return pluginSession.compareSide(); }
    void selectCompareSide (CompareSide side) { pluginSession.selectCompareSide (side); }
    void copyToOther() { pluginSession.copyToOther(); }

    // The settings a Preset holds, from the side you're on, in the saved state's format.
    juce::ValueTree presetState() { return pluginSession.presetState(); }
    // Puts a Preset's settings on the side you're on and makes it the side's Loaded Preset, named
    // name, as one undo step, bringing an older version of the format up to date first. Anything that
    // isn't a Preset changes nothing and returns false. folder is where the browser lists it, empty for
    // a Preset from elsewhere (ABCompare::loadedPresetFolder). Message thread only.
    bool loadPreset (const juce::ValueTree& preset, const juce::String& name, const juce::String& folder = {})
    {
        return pluginSession.loadPreset (preset, name, folder);
    }
    // The side you're on was saved as a Preset (presetState()) named name, into folder: it becomes the
    // side's Loaded Preset, as one undo step. Message thread only.
    void presetSaved (const juce::ValueTree& preset, const juce::String& name, const juce::String& folder = {})
    {
        pluginSession.presetSaved (preset, name, folder);
    }
    // The Loaded Preset of the side you're on, or an empty name for none, and whether the side is
    // Modified. Message thread only.
    juce::String loadedPresetName() const { return pluginSession.loadedPresetName(); }
    // The folder the side's Loaded Preset was last loaded or saved in, in memory only (ABCompare).
    juce::String loadedPresetFolder() const { return pluginSession.loadedPresetFolder(); }
    bool isLoadedPresetModified() const { return pluginSession.isLoadedPresetModified(); }

    // The Display Range, +/- this many dB: 6, 12 or 30. Saved with the plugin, whether picked by hand
    // or zoomed out by fitDisplayRangeToHeardGains().
    int displayRangeDb() const { return displayRange.load(); }
    void setDisplayRangeDb (int rangeDb);
    // The editor's look at the Bands, each frame while it is open and when a drag ends: when a Band's
    // Heard Gain has changed since the last look to beyond the Display Range, the range zooms out to
    // fit it (fittedDisplayRangeDb). Nothing while an edit is in progress, so a drag zooms when it
    // ends. Restoring a session takes its Bands as seen, and a look that overlaps a restore from
    // another thread changes nothing, so the restored range is the one shown. Message thread only.
    void fitDisplayRangeToHeardGains();

    // Solo, while the editor holds a Band: its Band Slot (1 to 24), or 0. Not a host parameter, not
    // saved, not undoable; restoring a session lets go of it.
    void setSolo (int slot)
    {
        soloHolder = SoloHolder::none;
        heldSoloSlot = slot;
    }
    int soloSlot() const { return heldSoloSlot.load(); }
    // The editor's two ways to hold Solo share it: holding takes Solo over from the other, and letting
    // go releases it only while this holder still has it, so neither lets go of the other's Solo.
    // The editor holds and releases it on the message thread; a host may restore a session, which lets
    // go of it, from another thread.
    enum class SoloHolder
    {
        none,
        display, // a held handle
        panel    // the Band panel's Solo button
    };
    void holdSolo (int slot, SoloHolder holder)
    {
        heldSoloSlot = slot;
        soloHolder = holder;
    }
    void releaseSolo (SoloHolder holder)
    {
        if (soloHolder.load() == holder)
            setSolo (0);
    }
    bool holdsSolo (SoloHolder holder) const { return soloHolder.load() == holder; }

    // Detection Audition, while the editor holds it: the Band Slot (1 to 24) whose detection signal
    // plays instead of the output, or 0. Like Solo: not a host parameter, not saved, let go on restore.
    void setDetectionAudition (int slot) { heldAuditionSlot = slot; }
    int detectionAuditionSlot() const { return heldAuditionSlot.load(); }

    // The Metered Band, while the editor shows it: its Band Slot (1 to 24), or 0. Like Solo: not a host
    // parameter, not saved, let go on restore.
    void setMeteredBand (int slot) { heldMeteredSlot = slot; }
    int meteredSlot() const { return heldMeteredSlot.load(); }
    // The Metered Band's Detection Level, in dB on Threshold's scale: the loudest since the last read,
    // or levelFloorDb. From one reader thread, the message thread.
    double readDetectionLevel() { return engine.readDetectionLevel(); }

    // A Band Slot's Live Gain in dB, as Gain Scale plays it, for the display: from any thread. Only
    // meaningful once audio has been processed since the host last prepared the plugin.
    double liveGainDb (int slot) const { return engine.liveGainDb (slot); }
    bool hasProcessedAudio() const { return processedAudio.load (std::memory_order_relaxed); }
    // How many Settings snapshots processBlock() has published to the Engine: the first block after
    // prepareToPlay(), then each block whose snapshot differs from the last published, so a block with
    // no parameter or held-state change publishes nothing. From any thread, for tests.
    std::uint64_t settingsPublished() const { return publications.load (std::memory_order_relaxed); }

    AnalyzerSettings analyzerSettings() const;
    void setAnalyzerSettings (const AnalyzerSettings& settings);

    // The Engine's analysis taps, for the Analyzer: from one reader thread, the message thread.
    int readAnalysis (AnalysisTap tap, float* destination, int maxSamples) { return engine.readAnalysis (tap, destination, maxSamples); }
    // Drops what a tap kept while nothing read it, so the next read is current audio.
    void skipAnalysis (AnalysisTap tap) { engine.skipAnalysis (tap); }
    int analysisCapacity() const { return engine.analysisCapacity(); }

    // The Output Meter. The Engine's Output Level of a channel (0 to outputLevelChannels() - 1), from
    // one reader thread, the message thread. A peak read above 0 dBFS lights that channel's Clip Light,
    // which stays lit, editor or not, until clearClipLights() or a restored session puts both out.
    int outputLevelChannels() const override { return engine.outputLevelChannels(); }
    OutputLevel readOutputLevel (int channel) override { return clipLights.note (channel, engine.readOutputLevel (channel)); }
    bool isClipLit (int channel) const override { return clipLights.isLit (channel); }
    void clearClipLights() override { clipLights.clear(); }
    // Whether the editor shows the Output Meter. Saved with the session, not in Presets, not undoable.
    bool isOutputMeterShown() const { return outputMeterShown.load(); }
    void setOutputMeterShown (bool shown) { outputMeterShown = shown; }

    // The editor's window: its size in logical pixels (as at 100%) and its UI Scale in percent (one of
    // uiScale::percents). Saved with the session, not in Presets, not undoable. Message thread only.
    juce::Point<int> editorSize() const { return pluginSession.editorSize(); }
    void setEditorSize (juce::Point<int> logical) { pluginSession.setEditorSize (logical); }
    // An instance that has never had a UI Scale, new or from a session saved before it, takes the one
    // last picked in any instance here, and keeps it from then on.
    int uiScalePercent() { return pluginSession.uiScalePercent(); }
    // The UI Scale picked by hand: this instance's, and the default for new ones.
    void pickUiScale (int percent) { pluginSession.pickUiScale (percent); }

    // The version of the saved state's format. setStateInformation() brings older states up to it one
    // version at a time, and loads what it knows of newer ones. 0 is the state from before it had a
    // version. Bump it, and add a step to the migration, whenever the format changes.
    static constexpr int stateVersion = 3;

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

private:
    juce::AudioProcessorValueTreeState parameters;
    parameters::SettingsReader reader { parameters }; // read on the audio thread too
    // The undo history, A/B Compare, the window's size and UI Scale, and the save and restore order (plugkit's
    // Session); the Display Range, the Output Meter and the Analyzer are eq1's view, which it adds.
    Session pluginSession;

    // The machine's Tier, which every block's Band Cap reads; null without licensing (tests).
    std::unique_ptr<plugkit::ui::Entitlement> licence;
    Engine engine;
    // Kept out of the parameter state, which a host may save from another thread, and written into
    // a copy of it when saving.
    std::atomic<int> displayRange { 12 };
    std::atomic<bool> outputMeterShown { true };
    // The Heard Gains at the editor's last look, or as a session restored them: not saved, and kept
    // while the editor is closed.
    HeardGains seenGains;
    juce::SpinLock seenGainsLock; // a host may restore a session from another thread
    // Restores begun and done, each counted under seenGainsLock: a look that overlaps a restore
    // leaves the Display Range and seenGains to it.
    std::atomic<int> restoresBegun { 0 }, restoresDone { 0 };
    HeardGains currentHeardGains() const;
    std::atomic<int> heldSoloSlot { 0 };
    std::atomic<SoloHolder> soloHolder { SoloHolder::none };
    std::atomic<bool> processedAudio { false };
    // The last snapshot published to the Engine, kept on the audio thread; the first block after
    // prepareToPlay() publishes whatever it reads.
    Settings publishedSettings;
    std::atomic<bool> publishedSincePrepare { false };
    std::atomic<std::uint64_t> publications { 0 };
    std::atomic<int> heldAuditionSlot { 0 };
    std::atomic<int> heldMeteredSlot { 0 };
    plugkit::ui::ClipLights clipLights; // not saved
    AnalyzerSettings analyzer;
    mutable juce::SpinLock analyzerLock; // the editor sets it while a host may be saving

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PluginProcessor)
};

} // namespace eq1
