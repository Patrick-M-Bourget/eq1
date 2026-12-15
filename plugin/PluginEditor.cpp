#include "PluginEditor.h"

#include "BandCap.h"
#include "LicenseConfig.h"
#include "PluginProcessor.h"
#include "plugkit/ui/staple/Help.h"
#include "staple/Tokens.h"
#include "staple/Wordmark.h"

#include "eq1/Engine.h"

namespace eq1
{

namespace layout = staple::tokens::layout;

PluginEditor::PluginEditor (PluginProcessor& p)
    : EditorShell (p, p.session(), { staple::wordmark, parameters::globalBypassId }), eqProcessor (p), editing (p, p.editHistory()), display (p, editing),
      panel (p, editing), detectionRange (p, editing, panel), footer (p), displayRange (p), meter (p)
{
    display.onSelectionChanged = [this] (int slot) { panel.show (slot); };
    panel.onSelectBand = [this] (int slot) { display.selectBand (slot); };
    content().addAndMakeVisible (display);
    content().addChildComponent (meter);
    // Over the display, so its clicks never reach it, and over the Detection Range bar.
    content().addChildComponent (detectionRange);
    content().addChildComponent (panel);
    // The display's Gain range, saved with the plugin; the display follows it on the tick.
    content().addAndMakeVisible (displayRange);

    // What they do, for the help strip under the footer; the display gives its handles' as the pointer moves.
    staple::setHelp (displayRange, "How many dB above and below 0 the display shows; the sound doesn't change", "Display Range");
    staple::setHelp (meter, "What eq1 sends on, per channel; click a Clip Light to put it out", "Output Meter");
    staple::setHelp (detectionRange, "The part of the spectrum the Band's detector listens to; drag its ends", "Detection Range");

    // The menu has set the session's UI Scale (plugkit's UiScaleMenu).
    footer.onUiScalePicked = [this] (int) { applyUiScale(); };
    footer.onMeterToggled = [this] { resized(); };

    // Tab's order, after the header (and the Preset browser while open): Display Range, the display and its Bands,
    // the Output Meter, the Band panel and its Detection Range bar; the footer comes last (open).
    int order = firstFocusOrder;
    for (juce::Component* child : std::initializer_list<juce::Component*> { &displayRange, &display, &meter, &panel, &detectionRange })
        child->setExplicitFocusOrder (order++);

    setUpLicensing();
    open (footer);
}

void PluginEditor::setUpLicensing()
{
    auto* entitlement = eqProcessor.entitlement();
    if (entitlement == nullptr)
        return;
    const plugkit::ui::UpgradeConfig config { .capLine = "The Free Tier plays up to " + juce::String (bandCap) + " Bands.",
                                              .checkoutUrl = licensing::checkoutUrl,
                                              .keyFileExtension = licensing::keyFileExtension,
                                              .openUrl = {} };
    prompt = std::make_unique<plugkit::ui::UpgradePrompt> (*entitlement, config);
    banner = std::make_unique<plugkit::ui::CapBanner>();
    dialog = std::make_unique<plugkit::ui::LicenseDialog> (*entitlement, config);
    badge = std::make_unique<plugkit::ui::TierBadge> (*entitlement);

    // Every action the Band Cap blocks shows the one prompt; the banner's Unlock too.
    editing.onBandCapReached = [this] { prompt->show(); };
    banner->onUnlock = [this] { prompt->show(); };
    prompt->onEnterLicenseKey = [this] { dialog->show(); };
    // The badge: the prompt on the Free Tier, else the dialog (who it's licensed to, or a key during a Trial).
    badge->onClick = [this]
    {
        if (eqProcessor.entitlement()->tier() == plugkit::ui::Tier::free)
            prompt->show();
        else
            dialog->show();
    };
    header().setTierBadge (badge.get(), [this] { return badge->idealWidth(); });
    staple::setHelp (*badge, "What this machine's eq1 allows: the Free Tier plays up to 6 Bands", "Tier");

    // Over the display and its panel, in that order.
    content().addChildComponent (*banner);
    content().addChildComponent (*prompt);
    content().addChildComponent (*dialog);
    capFollower = std::make_unique<CapFollower> (*this);
}

void PluginEditor::CapFollower::tick (double)
{
    const int over = countOverCap (editor.eqProcessor.hostSettings().read(), editor.eqProcessor.bandLimit());
    const auto message = over == 0 ? juce::String()
                                    : juce::String (over) + (over == 1 ? " Band" : " Bands") + " bypassed: the Free Tier plays "
                                          + juce::String (bandCap) + ".";
    if (message != editor.banner->message())
    {
        editor.banner->setMessage (message);
        editor.layOutLicensing();
    }
}

void PluginEditor::layOutLicensing()
{
    if (prompt == nullptr)
        return;
    const auto area = displayArea;
    constexpr int top = 10;
    banner->setBounds (juce::Rectangle<int> (banner->idealWidth(), plugkit::ui::CapBanner::height).withCentre ({ area.getCentreX(), area.getY() + top + plugkit::ui::CapBanner::height / 2 }));
    prompt->setBounds (prompt->idealSize().withCentre ({ area.getCentreX(), area.getY() + top + 56 + prompt->idealSize().getHeight() / 2 }));
    dialog->setBounds (dialog->idealSize().withCentre (area.getCentre()));
}

void PluginEditor::mouseDown (const juce::MouseEvent& e)
{
    EditorShell::mouseDown (e);
    display.pressedInEditor (e.eventComponent);
}

void PluginEditor::MeterFollower::tick (double)
{
    if (editor.meter.isVisible() != editor.eqProcessor.isOutputMeterShown())
        editor.resized();
}

void PluginEditor::layOutBody (juce::Rectangle<int> area)
{
    // The display runs flush to the window's left edge.
    area.setLeft (0);
    meter.setVisible (eqProcessor.isOutputMeterShown());
    if (meter.isVisible())
    {
        meter.setBounds (area.removeFromRight (layout::meterWidth));
        area.removeFromRight (layout::gap);
    }
    display.setBounds (area);

    // Over the display: Display Range at its top right and the Band panel centred along its bottom.
    constexpr int displayRangeRight = 6, displayRangeTop = 8, displayRangeHeight = 24;
    const int displayRangeWidth = displayRange.getIdealWidth();
    displayRange.setBounds (area.getRight() - displayRangeRight - displayRangeWidth, area.getY() + displayRangeTop, displayRangeWidth, displayRangeHeight);
    panel.setAnchor ({ area.getCentreX(), area.getBottom() - layout::bandPanelAboveBottom });
    detectionRange.setDisplayBounds (area);
    displayArea = area;
    layOutLicensing();
}

} // namespace eq1
