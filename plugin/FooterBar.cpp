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
OutputPopover::Options outputPopoverOptions()
{
    OutputPopover::Options options;
    options.autoGainTooltip = "Auto Gain: estimates level compensation from the EQ curve. Hover over Out to see the correction.";
    // Output Pan as a ring on the Output Gain knob (eq1#292), in place of the Pan slider.
    options.panRing = true;
    return options;
}

plugkit::ui::PluginFooter::Config footerConfig (PluginProcessor& processor)
{
    plugkit::ui::PluginFooter::Config config;
    config.outputGainId = parameters::outputGainId;
    config.outputSilentDb = parameters::outputGainSilentDb;
    config.popover = outputPopoverOptions();
    config.read = [&processor, estimatedFor = Settings {}, estimateDb = 0.0, estimatedRate = 0.0] () mutable {
        const auto settings = processor.hostSettings().read();
        const double db = settings.outputGainDb;
        double correction = 0.0;
        if (settings.autoGain && std::isfinite (db))
        {
            // A host can change the processing rate while the editor stays open.
            const double sampleRate = sampleRateOrAssumed (processor);
            if (const auto inputs = autoGainInputs (settings); ! juce::approximatelyEqual (estimatedRate, sampleRate) || inputs != estimatedFor)
            {
                estimateDb = autoGainDb (settings, sampleRate);
                estimatedFor = inputs;
                estimatedRate = sampleRate;
            }
            correction = estimateDb * settings.mix;
        }
        return plugkit::ui::PluginFooter::Reading { db, settings.globalBypass, false, correction };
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

    uiScaleMenu().onPicked = [this] (int percent) {
        if (onUiScalePicked != nullptr)
            onUiScalePicked (percent);
    };

    refresh();
}

FooterBar::~FooterBar()
{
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
