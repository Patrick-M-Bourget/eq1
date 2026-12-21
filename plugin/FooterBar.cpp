#include "FooterBar.h"

#include "Parameters.h"
#include "PluginProcessor.h"
#include "plugkit/ui/Accessibility.h"
#include "plugkit/ui/AssumedSampleRate.h"
#include "eq1/Response.h"

#include <cmath>
#include <limits>

namespace eq1
{
using plugkit::ui::sampleRateOrAssumed;

namespace
{
// plugkit's output popover with eq1's Output Meter toggle and eq1's Auto Gain tooltip; its parameter IDs are eq1's.
OutputPopover::Options outputPopoverOptions (PluginProcessor& p)
{
    OutputPopover::Options options;
    options.isMeterShown = [&p] { return p.isOutputMeterShown(); };
    options.setMeterShown = [&p] (bool shown) { p.setOutputMeterShown (shown); };
    options.autoGainTooltip = "Auto Gain: compensates the output level so EQ changes are heard without a loudness bias";
    // Output Pan as a ring on the Output Gain knob (eq1#292), in place of the Pan slider.
    options.panRing = true;
    return options;
}

plugkit::ui::PluginFooter::Config footerConfig (PluginProcessor& processor)
{
    plugkit::ui::PluginFooter::Config config;
    config.outputGainId = parameters::outputGainId;
    config.outputSilentDb = parameters::outputGainSilentDb;
    config.popover = outputPopoverOptions (processor);
    config.read = [&processor, estimatedFor = Settings {}, estimateDb = 0.0, estimated = false] () mutable {
        const auto settings = processor.hostSettings().read();
        double db = settings.outputGainDb;
        if (settings.autoGain && std::isfinite (db))
        {
            // Worked out again only when the Bands or Gain Scale change, at the rate the curve is drawn at.
            if (const auto inputs = autoGainInputs (settings); ! estimated || inputs != estimatedFor)
            {
                const double sampleRate = sampleRateOrAssumed (processor);
                estimateDb = autoGainDb (settings, sampleRate);
                estimatedFor = inputs;
                estimated = true;
            }
            db += estimateDb;
        }
        return plugkit::ui::PluginFooter::Reading { db, settings.globalBypass };
    };
    return config;
}
} // namespace

FooterBar::FooterBar (PluginProcessor& p)
    : PluginFooter (p, p.parameterState(), p.session(), footerConfig (p)), processor (p),
      analyzerPopover ([&p] { return p.analyzerSettings(); }, [&p] (const auto& settings) { p.setAnalyzerSettings (settings); })
{
    auto& state = processor.parameterState();
    analyzerPopover.attachTo (*this, analyzer, analyzerLabel);
    analyzerPopover.onSettingsChanged = [this] { showAnalyzerSources(); };

    gainScaleAttachment = std::make_unique<SliderAttachment> (state, parameters::gainScaleId, gainScale);
    gainScale.describe (parameters::lookUp (state, parameters::gainScaleId));
    addRight (gainScale);
    outputPopover().onMeterToggled = [this] {
        if (onMeterToggled != nullptr)
            onMeterToggled();
    };

    uiScaleMenu().onPicked = [this] (int percent) {
        if (onUiScalePicked != nullptr)
            onUiScalePicked (percent);
    };

    refresh();
}

FooterBar::~FooterBar()
{
    outputPopover().onMeterToggled = nullptr;
    analyzerPopover.onClose = nullptr;
}

bool FooterBar::tickItems (const Reading& reading)
{
    if (reading.notApplied != gainScale.isNotApplied())
        gainScale.setNotApplied (reading.notApplied);
    showAnalyzerSources();
    return false;
}

void FooterBar::showAnalyzerSources()
{
    const auto text = plugkit::ui::analyzerButtonText (processor.analyzerSettings());
    if (text != analyzer.getButtonText())
    {
        analyzer.setButtonText (text);
        resized();
    }
}

} // namespace eq1
