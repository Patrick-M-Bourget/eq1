#pragma once

#include "plugkit/ui/eq/BandClipboard.h"
#include "plugkit/ui/eq/BandEditing.h"
#include "plugkit/ui/eq/BandMenu.h"
#include "plugkit/ui/eq/BandPanel.h"
#include "plugkit/ui/eq/BandParameters.h"
#include "plugkit/ui/eq/EqDisplay.h"
#include "plugkit/ui/eq/DynamicsSection.h"
#include "plugkit/ui/eq/EqHost.h"
#include "plugkit/ui/eq/HoverCard.h"

namespace eq1
{
class PluginProcessor;

namespace eq = plugkit::ui::eq;

// eq1's EQ display, Hover Card, Band editing and Band panel are plugkit's (lifted from eq1 for reverb1's Frequency view).
using eq::BandEditing;
using eq::BandPanel;
using eq::DynamicRangeRing;
using eq::EqDisplay;
using eq::HoverCard;

// eq1's 24 Bands for plugkit's EQ display, Hover Card and Band panel (plugkit/ui/eq/): eq1's parameter IDs, its
// dynamics fields beyond the EQ's (Threshold, Threshold Auto, Attack, Release and the Detection settings), and Gain
// Scale. A new Band takes the defaults of Threshold, Threshold Auto, Attack and Release but keeps its slot's Detection
// settings; Clear Dynamics resets them all.
eq::BandParameters bandParametersOf (PluginProcessor& processor);
std::unique_ptr<eq::DynamicsSection> dynamicsSectionFor (PluginProcessor& processor, eq::BandParameters& bands);

// What the EQ display and Band panel ask eq1 beyond its parameters: its PluginProcessor's undo history, Display Range,
// Live Gains, Solo, Metered Band, Global Bypass, Analyzer and clipboard format.
class EqHostOf final : public eq::EqHost
{
public:
    explicit EqHostOf (PluginProcessor& processor) : processor (processor) {}

    plugkit::ui::EditHistory& editHistory() override;
    double sampleRate() const override;
    bool isStereoPlacementAvailable() const override;
    int displayRangeDb() const override;
    void fitDisplayRangeToHeardGains() override;
    double liveGainDb (int slot) const override;
    bool hasSolo() const override { return true; }
    int soloSlot() const override;
    void holdSolo (int slot, SoloHolder holder) override;
    void releaseSolo (SoloHolder holder) override;
    void setMeteredBand (int slot) override;
    bool hasProcessedAudio() const override;
    const std::atomic<float>* globalBypass() const override;
    plugkit::ui::AnalyzerSettings analyzerSettings() const override;
    int readAnalysis (eq::Tap tap, float* destination, int maxSamples) override;
    void skipAnalysis (eq::Tap tap) override;
    int analysisCapacity() const override;
    eq::ClipboardFormat clipboardFormat() const override;

private:
    PluginProcessor& processor;
};

// Cut, Copy and Paste's text: an eq1Bands root stamped with the state version, brought up to date as a Preset is.
eq::ClipboardFormat clipboardFormat();

} // namespace eq1

namespace eq1::display
{
// The EQ display's layers and geometry, plugkit's.
using namespace plugkit::ui::eq;
using namespace plugkit::ui::display;
} // namespace eq1::display
