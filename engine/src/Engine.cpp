#include "eq1/Engine.h"

#include "AutoGain.h"
#include "plugkit/Crossfade.h"
#include "DetectionLevelTap.h"
#include "Dynamics.h"
#include "plugkit/LatestValue.h"
#include "plugkit/NoSubnormals.h"
#include "plugkit/OutputLevelTap.h"
#include "plugkit/OutputStage.h"
#include "plugkit/Placement.h"
#include "plugkit/RunGrid.h"
#include "plugkit/TapRing.h"
#include "plugkit/Smoother.h"
#include "Solo.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <span>
#include <vector>

namespace eq1
{

using plugkit::LatestValue;
using plugkit::NoSubnormals;
using plugkit::OutputLevelTap;

// An Analyzer tap's ring of mono samples (docs/performance.md, "Footprint").
using AnalysisFifo = plugkit::MeanTap;
using plugkit::Smoother;
using plugkit::encodeMid;
using plugkit::encodeSide;
using plugkit::glideTimeConstantSeconds;
using plugkit::placedSample;
using plugkit::routePlacement;
using plugkit::runSamples;

namespace
{
// The Output stage's settings (plugkit's OutputStage, after every Band): Output Gain, Output Pan, Pan Mode and Phase
// Invert, as Settings holds them.
plugkit::OutputSettings outputSettingsOf (const Settings& settings)
{
    return { .gainDb = settings.outputGainDb, .pan = settings.outputPan, .panMode = settings.panMode, .phaseInvert = settings.phaseInvert };
}
} // namespace

struct Engine::Impl
{
    int numChannels = 0;

    LatestValue<Settings> handoff;
    Settings settings;          // the newest settings the audio thread has taken
    bool settingsChanged = false;
    bool snapToSettings = true; // after prepare, settings apply at once instead of gliding
    std::atomic<std::uint64_t> settingsApplications { 0 };

    std::array<Band, numBandSlots> bands;
    std::array<Dynamics, numBandSlots> dynamics;
    // Where the next sample falls in the grid of runs of runSamples samples that starts at
    // prepare() and carries across process() calls. A Dynamic Band's filter over a run follows what
    // its detector heard up to the run's start, so the output doesn't depend on how blocks cut runs.
    int gridPosition = 0;
    std::uint64_t gridRun = 0; // the run in progress, counted from prepare(), so a Band knows which run it missed
    std::array<std::atomic<double>, numBandSlots> liveGains {}; // for the display, after each block
    static_assert (std::atomic<double>::is_always_lock_free, "process() never locks");
    plugkit::InputStage input;
    Smoother dryShare;
    std::vector<std::array<float, runSamples>> parallel;
    plugkit::OutputStage output;

    // Global Bypass: bypassMix crossfades from the processed output (0) to the input (1), copied into dry.
    Smoother bypassMix;
    std::vector<std::array<float, runSamples>> dry; // per channel

    // Auto Gain's estimate is worked out over several blocks, at most a point every
    // samplesPerAutoGainPoint samples, so a new estimate takes about 40 ms at 48 kHz.
    static constexpr int samplesPerAutoGainPoint = 2;
    double sampleRate = 48000.0;
    AutoGainEstimate autoGain;
    Settings estimated; // the settings of the estimate running or last finished: only Bands and Gain Scale count
    bool estimateStale = false;
    std::vector<float*> subBlock; // per channel
    std::array<const float*, 2> sidechainSubBlock {}; // the Sidechain's first two channels

    // What plays instead of the EQ's output while the editor holds it: a Band's Solo, or its Detection
    // Audition. Changing any of it fades the old one out before the new one fades in.
    struct Held
    {
        int slot = 0; // 0 for none
        bool audition = false;
        StereoPlacement placement = StereoPlacement::Stereo;
        DetectionSource source = DetectionSource::Internal; // Detection Audition only: switching it crossfades

        bool operator== (const Held&) const = default;
    };

    // Solo: the region filter, run on the part of the input the Soloed Band processes. Detection
    // Audition: the auditioned Band's detection signal. heldMix crossfades between the EQ's output
    // (0) and them (1).
    Band soloRegion;
    Smoother heldMix;
    Held playing; // what heldMix fades in, and soloRegion is set up for
    // What the settings ask for. A different one than is playing waits for that one to fade out.
    Held wanted;
    BandSettings wantedSoloRegion;
    std::vector<std::array<float, runSamples>> soloPart; // per channel
    std::vector<float*> soloPartChannels;

    bool heldAudible() const { return heldMix.value() > 0.0 || heldMix.isMoving(); }

    // The part of the piece of a run the Soloed Band processes, into soloPart. Returns how many channels
    // it has: all of them for Stereo, one for Left, Right, Mid and Side, none for Side on mono.
    int takeSoloPart (float* const* channels, int channelCount, int count)
    {
        return routePlacement (
            playing.placement, channelCount,
            [&] (int part, int ch) { std::copy (channels[ch], channels[ch] + count, soloPart[static_cast<size_t> (part)].data()); },
            [&] (bool mid) {
                for (int i = 0; i < count; ++i)
                    soloPart[0][static_cast<size_t> (i)] = mid ? encodeMid (channels[0][i], channels[1][i])
                                                                : encodeSide (channels[0][i], channels[1][i]);
            });
    }

    // What plays on output channel ch at sample i: for Solo, the region, decoded back to where it came
    // from; for Detection Audition, the detection signal.
    float heldSample (int partChannels, int ch, int i) const
    {
        if (playing.audition)
            return dynamics[static_cast<size_t> (playing.slot - 1)].auditionSample (numChannels, ch, i);
        if (partChannels == 0)
            return 0.0f;
        return placedSample (playing.placement, numChannels, ch,
                             [&] (int part) { return soloPart[static_cast<size_t> (part)][static_cast<size_t> (i)]; });
    }

    // The metered Band Slot, 0 for none: one in use, not Bypassed, whose Shape has dynamics.
    int meteredSlot = 0;
    DetectionLevelTap detectionLevel;

    AnalysisFifo preEq, postEq, sidechain;

    AnalysisFifo& fifoFor (AnalysisTap tap)
    {
        switch (tap)
        {
            case AnalysisTap::PreEq: return preEq;
            case AnalysisTap::PostEq: return postEq;
            case AnalysisTap::Sidechain: return sidechain;
        }
        return preEq;
    }

    // The Output Level: one tap per channel the Engine was prepared with, in an array for the most
    // channels any layout allows, so a re-prepare to another channel count never frees or moves a
    // tap while the editor's meter reads it.
    static constexpr int maxOutputLevelChannels = 2;
    std::array<OutputLevelTap, maxOutputLevelChannels> outputLevels;
    std::atomic<int> outputLevelChannels { 0 };

    void applySettings()
    {
        // A snapshot equal to the settings playing is no work: a host automating nothing sends the
        // same values block after block.
        if (const auto* latest = handoff.takeLatest(); latest != nullptr && *latest != settings)
        {
            settings = *latest;
            settingsChanged = true;
        }
        if (! settingsChanged)
            return;
        settingsApplications.fetch_add (1, std::memory_order_relaxed);
        for (size_t band = 0; band < bands.size(); ++band)
        {
            const auto playing = scaledByGainScale (settings.bands[band], settings.gainScale);
            bands[band].setSettings (eqPart (playing), snapToSettings);
            dynamics[band].setSettings (playing, snapToSettings);
        }
        if (snapToSettings)
        {
            // The first estimate is worked out at once, so the output starts at the right level.
            estimated = settings;
            autoGain.start (settings);
            autoGain.advance (AutoGainEstimate::numPoints);
            estimateStale = false;
        }
        else if (settings.bands != estimated.bands || settings.gainScale != estimated.gainScale)
        {
            estimateStale = true;
        }
        input.setSettings ({ settings.inputGainDb, settings.inputPan }, snapToSettings);
        const double dryAmount = 1 - std::clamp (settings.mix, 0.0, 1.0);
        if (snapToSettings)
            dryShare.reset (dryAmount);
        else
            dryShare.setTarget (dryAmount);
        updateOutput (snapToSettings);
        if (snapToSettings)
            bypassMix.reset (settings.globalBypass ? 1.0 : 0.0);
        else
            bypassMix.setTarget (settings.globalBypass ? 1.0 : 0.0);

        const auto bandIn = [&] (int slot) -> const BandSettings* {
            const bool valid = slot >= 1 && slot <= numBandSlots && settings.bands[static_cast<size_t> (slot - 1)].inUse;
            return valid ? &settings.bands[static_cast<size_t> (slot - 1)] : nullptr;
        };
        wanted = {};
        // A host can start rendering without another prepare. Drop just the audition
        // crossfade immediately, preserving EQ, detector and output filter histories.
        if (! settings.monitoringAllowed)
            heldMix.reset (0.0);
        else if (const auto* band = bandIn (settings.auditionSlot); band != nullptr && hasDynamics (band->shape))
        {
            wanted = { .slot = settings.auditionSlot, .audition = true, .placement = band->placement, .source = band->detectionSource };
        }
        else if (const auto* soloed = bandIn (settings.soloSlot))
        {
            wanted = { .slot = settings.soloSlot, .placement = soloed->placement };
            wantedSoloRegion = soloRegionOf (*soloed);
            // The playing Solo follows its Band's edits.
            if (playing == wanted && ! snapToSettings)
                soloRegion.setSettings (eqPart (wantedSoloRegion), false);
        }
        const auto* metered = bandIn (settings.meteredSlot);
        const int newMeteredSlot = metered != nullptr && ! metered->bypass && hasDynamics (metered->shape) ? settings.meteredSlot : 0;
        if (newMeteredSlot != meteredSlot)
            detectionLevel.clear();
        meteredSlot = newMeteredSlot;
        for (size_t band = 0; band < dynamics.size(); ++band)
            dynamics[band].setMetered (meteredSlot == static_cast<int> (band) + 1);
        if (snapToSettings)
        {
            heldMix.reset (0.0);
            startWantedHeld (true);
        }
        settingsChanged = false;
        snapToSettings = false;
    }

    void updateOutput (bool snap) { output.setSettings (outputSettingsOf (settings), settings.autoGain ? autoGain.db() * settings.mix : 0.0, snap); }

    // Once a block: carries on with the Auto Gain estimate, starting a new one once the last has
    // finished if the Bands have changed since, and glides the output to it when it finishes.
    void updateAutoGain (int numSamples)
    {
        if (! autoGain.running())
        {
            if (! estimateStale)
                return;
            estimated = settings;
            autoGain.start (settings);
            estimateStale = false;
        }
        if (autoGain.advance ((numSamples + samplesPerAutoGainPoint - 1) / samplesPerAutoGainPoint))
            updateOutput (false);
    }

    // Starts playing the wanted Solo or Detection Audition, once nothing else is audible; with snap,
    // at full level at once.
    void startWantedHeld (bool snap)
    {
        playing = wanted;
        if (playing.slot == 0)
            return;
        // A newly Soloed Band's region starts at once; the crossfade to it is heldMix's.
        if (! playing.audition)
            soloRegion.setSettings (eqPart (wantedSoloRegion), true);
        if (snap)
            heldMix.reset (1.0);
        else
            heldMix.setTarget (1.0);
    }

    // Once a block: fades in the wanted Solo or Detection Audition, or fades out a different one
    // first, so moving Solo to another Band, or changing the Soloed Band's Stereo Placement,
    // crossfades through the EQ's output. An auditioned Band's detector runs until it has faded out.
    std::span<const size_t> updateHeld (std::array<size_t, numBandSlots>& detectors)
    {
        if (wanted.slot != 0 && playing == wanted)
            heldMix.setTarget (1.0);
        else if (heldAudible())
            heldMix.setTarget (0.0);
        else
            startWantedHeld (false);
        // Identify the detectors that need attention once per block instead of
        // visiting every slot twice per 16-sample run. A fade may end in this block.
        size_t count = 0;
        for (size_t band = 0; band < dynamics.size(); ++band)
        {
            dynamics[band].setAuditioned (playing.audition && playing.slot == static_cast<int> (band) + 1 && heldAudible());
            if (dynamics[band].needsProcessing())
                detectors[count++] = band;
        }
        return std::span (detectors).first (count);
    }
};

Engine::Engine() : impl (std::make_unique<Impl>()) {}
Engine::~Engine() = default;

void Engine::prepare (double sampleRate, int, int numChannels)
{
    impl->numChannels = numChannels;
    impl->sampleRate = sampleRate;
    impl->gridPosition = 0;
    impl->gridRun = 0;
    for (auto& band : impl->bands)
        band.prepare (sampleRate, numChannels);
    for (auto& dynamics : impl->dynamics)
        dynamics.prepare (sampleRate);
    impl->input.prepare (sampleRate, numChannels);
    impl->parallel.assign (static_cast<size_t> (numChannels), {});
    impl->dryShare.configure (glideTimeConstantSeconds * sampleRate, 1.0e-6);
    impl->dryShare.reset (0);
    impl->output.prepare (sampleRate, numChannels);
    impl->autoGain.prepare (sampleRate);
    impl->bypassMix.configure (glideTimeConstantSeconds * sampleRate, 1.0e-6);
    impl->bypassMix.reset (0.0);
    impl->dry.assign (static_cast<size_t> (numChannels), {});
    impl->subBlock.assign (static_cast<size_t> (numChannels), nullptr);
    impl->soloRegion.prepare (sampleRate, numChannels);
    impl->heldMix.configure (glideTimeConstantSeconds * sampleRate, 1.0e-6);
    impl->heldMix.reset (0.0);
    impl->soloPart.assign (static_cast<size_t> (std::max (numChannels, 1)), {});
    impl->soloPartChannels.clear();
    for (auto& part : impl->soloPart)
        impl->soloPartChannels.push_back (part.data());
    impl->settingsChanged = true;
    impl->snapToSettings = true;
    impl->preEq.prepare (sampleRate);
    impl->postEq.prepare (sampleRate);
    impl->sidechain.prepare (sampleRate);
    const int outputLevelChannels = std::clamp (numChannels, 0, Impl::maxOutputLevelChannels);
    for (int ch = 0; ch < outputLevelChannels; ++ch)
        impl->outputLevels[static_cast<size_t> (ch)].prepare (sampleRate);
    impl->outputLevelChannels.store (outputLevelChannels, std::memory_order_release);
}

void Engine::setSettings (const Settings& settings)
{
    impl->handoff.publish (settings);
}

void Engine::process (AudioBlock main, const ConstAudioBlock* sidechain)
{
    const NoSubnormals noSubnormals;
    impl->applySettings();
    std::array<size_t, numBandSlots> detectors;
    const auto listening = impl->updateHeld (detectors);
    impl->updateAutoGain (main.numSamples);

    // Dynamics still advance independently for metering, audition and pending fades.
    std::array<Band*, numBandSlots> activeBands;
    size_t activeCount = 0;
    for (auto& band : impl->bands)
        if (! band.skipIfSilent (impl->gridRun, impl->gridPosition, main.numSamples))
            activeBands[activeCount++] = &band;

    const int channels = std::min (main.numChannels, impl->numChannels);
    // A Sidechain without channels, or shorter than the block, counts as none connected.
    const bool sidechainConnected = sidechain != nullptr && sidechain->numChannels > 0 && sidechain->numSamples >= main.numSamples;
    if (sidechainConnected)
        impl->sidechain.push (plugkit::ConstAudioBlock { sidechain->channels, sidechain->numChannels, main.numSamples });
    const int sidechainChannels = sidechainConnected ? std::min (sidechain->numChannels, 2) : 0;

    double loudestDetection = Dynamics::nothingHeardDb;
    for (int start = 0, count = 0; start < main.numSamples; start += count)
    {
        // The rest of the grid's run, or of the block where it ends first, leaving the run open.
        const int position = impl->gridPosition;
        count = std::min (runSamples - position, main.numSamples - start);
        for (int ch = 0; ch < channels; ++ch)
            impl->subBlock[static_cast<size_t> (ch)] = main.channels[ch] + start;
        for (int ch = 0; ch < sidechainChannels; ++ch)
            impl->sidechainSubBlock[static_cast<size_t> (ch)] = sidechain->channels[ch] + start;

        const bool bypassing = impl->bypassMix.value() > 0.0 || impl->bypassMix.isMoving();
        if (bypassing)
            for (int ch = 0; ch < channels; ++ch)
                std::copy (impl->subBlock[static_cast<size_t> (ch)], impl->subBlock[static_cast<size_t> (ch)] + count,
                           impl->dry[static_cast<size_t> (ch)].data());

        const plugkit::AudioBlock part { impl->subBlock.data(), channels, count };
        impl->input.process (part);
        impl->preEq.push (plugkit::ConstAudioBlock { part.channels, channels, count });
        const bool blending = impl->dryShare.value() > 0 || impl->dryShare.isMoving();
        if (blending)
            for (int ch = 0; ch < channels; ++ch)
                std::copy_n (part.channels[ch], count, impl->parallel[static_cast<size_t> (ch)].data());
        const bool holding = impl->heldAudible();
        const int partChannels = holding && ! impl->playing.audition ? impl->takeSoloPart (impl->subBlock.data(), channels, count) : 0;

        // Detection hears the main input before the EQ (or the Sidechain), so every Band's detector runs first.
        for (const auto band : listening)
            impl->dynamics[band].hear (impl->subBlock.data(), channels, impl->sidechainSubBlock.data(), sidechainChannels, impl->gridRun, position, count);
        if (impl->meteredSlot != 0)
        {
            // An infinite input's level isn't held for the Detection Level: the detector starts afresh at the next run.
            const double heard = impl->dynamics[static_cast<size_t> (impl->meteredSlot - 1)].detectionLevelDb();
            if (std::isfinite (heard))
                loudestDetection = std::max (loudestDetection, heard);
        }
        for (auto* band : std::span (activeBands).first (activeCount))
            band->process (impl->subBlock.data(), channels, impl->gridRun, position, count);

        if (blending)
            plugkit::crossfade (impl->dryShare, part, [&] (int ch, int i) {
                return impl->parallel[static_cast<size_t> (ch)][static_cast<size_t> (i)];
            });
        if (holding)
        {
            if (partChannels > 0)
                impl->soloRegion.process (impl->soloPartChannels.data(), partChannels, impl->gridRun, position, count);
            // A full mix plays the region exactly (plugkit::crossfade copies it).
            plugkit::crossfade (impl->heldMix, { impl->subBlock.data(), channels, count },
                                [&] (int ch, int i) { return impl->heldSample (partChannels, ch, i); });
        }

        impl->output.process ({ impl->subBlock.data(), channels, count });

        if (bypassing)
            plugkit::crossfade (impl->bypassMix, { impl->subBlock.data(), channels, count },
                                [&] (int ch, int i) { return impl->dry[static_cast<size_t> (ch)][static_cast<size_t> (i)]; });

        // A non-finite input sample never reaches the output (docs/adr/0008-performance-never-costs-sound.md,
        // "Non-finite input"): whatever the input or a Band's state made of it plays as 0. The Bands
        // and detectors it got into start afresh at the next run.
        for (int ch = 0; ch < channels; ++ch)
        {
            float* samples = impl->subBlock[static_cast<size_t> (ch)];
            for (int i = 0; i < count; ++i)
                samples[i] = std::isfinite (samples[i]) ? samples[i] : 0.0f;
        }

        // At the run's end, each detector moves its Band over the next run.
        impl->gridPosition = position + count;
        if (impl->gridPosition == runSamples)
        {
            for (const auto band : listening)
                impl->bands[band].setDynamicOffset (impl->dynamics[band].finishRun());
            impl->gridPosition = 0;
            ++impl->gridRun;
        }
    }

    impl->postEq.push (plugkit::ConstAudioBlock { main.channels, channels, main.numSamples });
    for (int ch = 0; ch < std::min (channels, Impl::maxOutputLevelChannels); ++ch)
        impl->outputLevels[static_cast<size_t> (ch)].process (main.channels[ch], main.numSamples);
    impl->detectionLevel.hold (loudestDetection);
    for (size_t band = 0; band < impl->bands.size(); ++band)
        impl->liveGains[band].store (impl->bands[band].liveGainDb(), std::memory_order_relaxed);
}

double Engine::liveGainDb (int slot) const
{
    return slot >= 1 && slot <= numBandSlots ? impl->liveGains[static_cast<size_t> (slot - 1)].load (std::memory_order_relaxed) : 0.0;
}

int Engine::outputLevelChannels() const
{
    return impl->outputLevelChannels.load (std::memory_order_acquire);
}

OutputLevel Engine::readOutputLevel (int channel)
{
    return channel >= 0 && channel < outputLevelChannels() ? impl->outputLevels[static_cast<size_t> (channel)].read() : OutputLevel {};
}

double Engine::readDetectionLevel()
{
    return impl->detectionLevel.read();
}

std::uint64_t Engine::settingsApplied() const
{
    return impl->settingsApplications.load (std::memory_order_relaxed);
}

std::uint64_t Engine::sectionsSkipped() const
{
    std::uint64_t total = 0;
    for (const auto& band : impl->bands)
        total += band.sectionsSkipped();
    return total;
}

int Engine::analysisCapacity() const
{
    return impl->preEq.capacity();
}

int Engine::readAnalysis (AnalysisTap tap, float* destination, int maxSamples) { return impl->fifoFor (tap).pop (destination, maxSamples); }

void Engine::skipAnalysis (AnalysisTap tap) { impl->fifoFor (tap).skip(); }

} // namespace eq1
