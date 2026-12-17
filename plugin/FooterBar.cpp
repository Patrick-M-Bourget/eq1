#include "FooterBar.h"

#include "Parameters.h"
#include "PluginProcessor.h"
#include "plugkit/ui/Accessibility.h"
#include "plugkit/ui/AssumedSampleRate.h"
#include "plugkit/ui/ValueText.h"
#include "plugkit/ui/staple/Fonts.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/Light.h"
#include "plugkit/ui/staple/LookAndFeel.h"
#include "plugkit/ui/staple/controls/Knob.h"

#include "eq1/Response.h"

#include <cmath>
#include <limits>

namespace eq1
{
namespace accessibility = plugkit::ui::accessibility;
using plugkit::ui::sampleRateOrAssumed;
namespace valueText = plugkit::ui::valueText;

namespace
{
namespace colour = staple::tokens::colour;
namespace size = staple::tokens::size;
// The footer's inset, item height, gaps and Output's least width are the suite's (plugkit's tokens::footer, from
// eq1's); the readouts' padding and Gain Scale's least width are eq1's own.
namespace footer = staple::tokens::footer;

constexpr int gainScaleWidth = 54, readoutPadding = 10;

juce::Font readoutFont() { return staple::font (size::fs3); }
} // namespace

GainScaleReadout::GainScaleReadout() : KeyboardSlider ("Gain Scale")
{
    setSliderStyle (juce::Slider::LinearBarVertical);
    setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    setArrowSteps (5.0, 1.0);
    setDoubleClickReturnValue (true, 100.0);
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    staple::setHelp (*this, "Scales every Band's Gain and Dynamic Range; drag up or down, double-click for 100%");
}

void GainScaleReadout::setNotApplied (bool n)
{
    notApplied = n;
    repaint();
}

juce::String GainScaleReadout::text() const { return valueText::percent (getValue()); }

void GainScaleReadout::paint (juce::Graphics& g)
{
    g.setFont (readoutFont());
    g.setColour ((notApplied ? colour::text4 : colour::text1).withMultipliedAlpha (staple::enabledAlpha (*this)));
    g.drawText (text(), getLocalBounds().reduced (readoutPadding, 0), juce::Justification::centred, false);
}

void GainScaleReadout::mouseDown (const juce::MouseEvent& e)
{
    if (isEnabled() && e.mods.isLeftButtonDown())
        startMouseDrag (e);
}

void GainScaleReadout::mouseDrag (const juce::MouseEvent& e)
{
    continueMouseDrag (e);
}

void GainScaleReadout::mouseUp (const juce::MouseEvent&)
{
    endMouseDrag();
}

double GainScaleReadout::valueDraggedBy (double from, float pixels, bool fine)
{
    return juce::jlimit (getMinimum(), getMaximum(), static_cast<double> (juce::roundToInt (from + pixels * (fine ? 0.25 : 1.0))));
}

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
    config.globalBypassId = parameters::globalBypassId;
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
    analyzerLabel.setText ("Analyzer", juce::dontSendNotification);
    analyzerLabel.setFont (staple::font (size::fs3));
    analyzerLabel.setColour (juce::Label::textColourId, colour::text2);
    analyzerLabel.setBorderSize ({});
    analyzerLabel.setInterceptsMouseClicks (false, false);
    analyzerLabel.setAccessible (false); // the button carries the name
    addLeft (analyzerLabel, [this] { return staple::textWidth (analyzerLabel.getFont(), analyzerLabel.getText()); });
    analyzer.onClick = [this] {
        if (analyzerPopover.isOpen())
            analyzerPopover.close();
        else
            analyzerPopover.openFrom (analyzer, analyzerLabel);
    };
    addLeft (analyzer);
    // Back in the footer, hidden, once closed.
    analyzerPopover.onClose = [this] { addChildComponent (analyzerPopover); };
    analyzerPopover.onSettingsChanged = [this] { showAnalyzerSources(); };
    addChildComponent (analyzerPopover);

    gainScaleAttachment = std::make_unique<SliderAttachment> (state, parameters::gainScaleId, gainScale);
    gainScale.describe (parameters::lookUp (state, parameters::gainScaleId));
    addRight (gainScale, [] { return std::max (gainScaleWidth, staple::textWidth (readoutFont(), "200%") + 2 * readoutPadding); });
    outputPopover().onMeterToggled = [this] {
        if (onMeterToggled != nullptr)
            onMeterToggled();
    };

    uiScaleMenu().onPicked = [this] (int percent) {
        if (onUiScalePicked != nullptr)
            onUiScalePicked (percent);
    };

    // What the footer's controls do, for the help strip under it (the Analyzer button and Gain Scale give their own).
    staple::setHelp (globalBypass(), "Passes the input through unprocessed (Cmd/Ctrl+B)", "Global Bypass");
    staple::setHelp (outputReadout(), "Output Gain: drag up or down, or click for Output Pan, Phase Invert and Auto Gain", "Output");
    staple::setHelp (uiScaleMenu(), "How large eq1 is drawn; the sound doesn't change", "UI Scale");

    refresh();
}

FooterBar::~FooterBar()
{
    outputPopover().onMeterToggled = nullptr;
    analyzerPopover.onClose = nullptr;
}

void FooterBar::toggleGlobalBypass()
{
    auto& button = globalBypass().button();
    button.setToggleState (! button.getToggleState(), juce::sendNotificationSync);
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
