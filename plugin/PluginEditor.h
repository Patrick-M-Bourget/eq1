#pragma once

#include "BandEditing.h"
#include "BandPanel.h"
#include "DetectionRangeBar.h"
#include "DisplayRangeChip.h"
#include "EqDisplay.h"
#include "FooterBar.h"
#include "plugkit/ui/EditorShell.h"
#include "plugkit/ui/OutputMeter.h"
#include "plugkit/ui/Upgrade.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace eq1
{
using plugkit::ui::EditorTick;
using plugkit::ui::OutputMeter;

class PluginProcessor;

// The native editor (ADR 0002), on plugkit's editor shell (EditorShell), which gives it its header, keys, UI Scale,
// window and background (HANDOFF.md §4, §9B). eq1's body is the EQ display with the Output Meter's rail at its right;
// its footer is FooterBar. The selected Band's panel floats over the bottom of the display and Display Range sits at
// its top right. The rail keeps its width; the display takes the rest, flush to the window's left edge.
class PluginEditor final : public plugkit::ui::EditorShell
{
public:
    explicit PluginEditor (PluginProcessor& processor);

    // Any click in the editor hides the focus ring until a key brings it back (EditorShell), and the Hover Card
    // unless it is on the card.
    void mouseDown (const juce::MouseEvent& e) override;

    // The Tier's pieces (plugkit's Upgrade.h), when the processor has licensing: the prompt at the Band Cap, the
    // banner over a session over it, the License Key dialog and the header's Tier badge. nullptr without.
    plugkit::ui::UpgradePrompt* upgradePrompt() { return prompt.get(); }
    plugkit::ui::CapBanner* capBanner() { return banner.get(); }
    plugkit::ui::LicenseDialog* licenseDialog() { return dialog.get(); }
    plugkit::ui::TierBadge* tierBadge() { return badge.get(); }

private:
    void layOutBody (juce::Rectangle<int> area) override;

    PluginProcessor& eqProcessor;
    BandEditing editing;
    EqDisplay display;
    BandPanel panel;
    DetectionRangeBar detectionRange; // over the display, under the panel
    FooterBar footer;
    DisplayRangeChip displayRange;
    OutputMeter meter;
    // Follows whether the Output Meter is shown, restored with the plugin's state.
    struct MeterFollower final : EditorTick::Client
    {
        explicit MeterFollower (PluginEditor& e) : Client (static_cast<juce::Component&> (e.meter)), editor (e) {}
        void tick (double) override;
        PluginEditor& editor;
    } meterFollower { *this };

    std::unique_ptr<plugkit::ui::UpgradePrompt> prompt;
    std::unique_ptr<plugkit::ui::CapBanner> banner;
    std::unique_ptr<plugkit::ui::LicenseDialog> dialog;
    std::unique_ptr<plugkit::ui::TierBadge> badge;
    juce::Rectangle<int> displayArea;
    // Keeps the banner's count of Bands over the Band Cap.
    struct CapFollower final : EditorTick::Client
    {
        explicit CapFollower (PluginEditor& e) : Client (static_cast<juce::Component&> (e.display)), editor (e) {}
        void tick (double) override;
        PluginEditor& editor;
    };
    std::unique_ptr<CapFollower> capFollower;
    void setUpLicensing();
    void layOutLicensing();
};

} // namespace eq1
