#include "OutputPopover.h"

#include "Parameters.h"
#include "PluginProcessor.h"
#include "plugkit/ui/staple/Fonts.h"
#include "plugkit/ui/staple/Light.h"
#include "plugkit/ui/staple/Painting.h"
#include "staple/Tokens.h"
#include "plugkit/ui/staple/controls/TextChip.h"

#include <cmath>

namespace eq1
{

namespace
{
namespace colour = staple::tokens::colour;
namespace size = staple::tokens::size;

constexpr int edge = staple::tokens::popover::edge;
// The paddings are inside the card's edge; the readout row is the prototype's 13.5 px, rounded up.
constexpr int cardWidth = 176, paddingTop = 14, paddingSide = 12, paddingBottom = 10, gap = 12;
constexpr int knobDiameter = 64, toggleHeight = 30, toggleGap = 4;
constexpr int chipHeight = 20, chipPadding = 6;
constexpr int cardHeight = edge + paddingTop + knobDiameter + gap + PopoverSlider::height + gap + 1 + gap + toggleHeight + paddingBottom + edge;
} // namespace

juce::String outputPanText (double pan, bool midSide)
{
    const int percent = juce::roundToInt (pan);
    if (percent == 0)
        return "Centre";
    return juce::String (std::abs (percent)) + (percent < 0 ? (midSide ? " M" : " L") : (midSide ? " S" : " R"));
}

// Pan Mode's chip: "L/R" or "M/S"; a click switches.
class OutputPopover::PanModeChip final : public staple::TextChip
{
public:
    PanModeChip() : staple::TextChip ("Pan Mode", Look::filled, size::fs1, staple::Weight::semiBold)
    {
        setClickingTogglesState (true);
        setTitle ("Pan Mode");
        setTextIsValue (true);
        buttonStateChanged();
    }

    void buttonStateChanged() override
    {
        const bool midSide = getToggleState();
        setButtonText (midSide ? "M/S" : "L/R");
        setTooltip (midSide ? "Pan Mode M/S: Output Pan balances Mid against Side. Click for L/R"
                            : "Pan Mode L/R: Output Pan balances Left against Right. Click for M/S");
    }

    int idealWidth() const
    {
        return staple::textWidth (textFont(), "M/S") + 2 * chipPadding;
    }

    void paintButton (juce::Graphics& g, bool highlighted, bool down) override
    {
        const float alpha = staple::enabledAlpha (*this);
        g.setColour (staple::lit (colour::fill1, highlighted, down).withMultipliedAlpha (alpha));
        g.fillRoundedRectangle (getLocalBounds().toFloat(), size::r1);
        g.setFont (textFont());
        g.setColour ((highlighted || down ? colour::text1 : colour::text2).withMultipliedAlpha (alpha));
        g.drawText (getButtonText(), getLocalBounds(), juce::Justification::centred, false);
    }
};

OutputPopover::OutputPopover (PluginProcessor& p)
    : processor (p), outputGain (static_cast<float> (knobDiameter), "Output Gain"), panMode (std::make_unique<PanModeChip>()),
      phaseInvert ("Phase Invert", staple::Icon::phaseInvert), autoGain ("Auto Gain", std::nullopt, "A"),
      showMeter ("Output Meter", staple::Icon::meter)
{
    auto& state = processor.parameterState();
    outputGain.setArcColour (colour::curveMain);
    outputGain.setBipolar (true);
    outputGainAttachment = std::make_unique<SliderAttachment> (state, parameters::outputGainId, outputGain);
    outputGain.describe (parameters::lookUp (state, parameters::outputGainId));
    // Whole percent, 5 a key (1 with Shift), double-click to centre; its ends and its readout beneath it.
    outputPan.setArrowSteps (5.0, 1.0);
    outputPan.setDoubleClickReturnValue (true, 0.0);
    outputPan.setDragStep (1.0);
    outputPan.setTooltip ("Output Pan: drag; double-click to centre");
    outputPan.readout = [this] (double pan) -> PopoverSlider::Readout {
        const bool midSide = panMode->getToggleState();
        return { midSide ? "Mid" : "L", outputPanText (pan, midSide), midSide ? "Side" : "R" };
    };
    outputPanAttachment = std::make_unique<SliderAttachment> (state, parameters::outputPanId, outputPan);
    outputPan.describe (parameters::lookUp (state, parameters::outputPanId));
    panModeAttachment = std::make_unique<ButtonAttachment> (state, parameters::panModeId, *panMode);
    phaseInvertAttachment = std::make_unique<ButtonAttachment> (state, parameters::phaseInvertId, phaseInvert);
    autoGainAttachment = std::make_unique<ButtonAttachment> (state, parameters::autoGainId, autoGain);
    panMode->setTitle (parameters::lookUp (state, parameters::panModeId).getName (100));
    phaseInvert.setTitle (parameters::lookUp (state, parameters::phaseInvertId).getName (100));
    autoGain.setTitle (parameters::lookUp (state, parameters::autoGainId).getName (100));

    phaseInvert.setTooltip ("Phase Invert");
    autoGain.setTooltip ("Auto Gain: compensates the output level so EQ changes are heard without a loudness bias");
    showMeter.setTooltip ("Show or hide the Output Meter");
    showMeter.onClick = [this] {
        processor.setOutputMeterShown (showMeter.getToggleState());
        if (onMeterToggled != nullptr)
            onMeterToggled();
    };
    // Output Pan's readout names Pan Mode's sides.
    panMode->onStateChange = [this] { outputPan.repaint(); };

    int order = 0;
    for (juce::Component* control : std::initializer_list<juce::Component*> { &outputGain, panMode.get(), &outputPan, &phaseInvert, &autoGain, &showMeter })
    {
        control->setExplicitFocusOrder (++order);
        addAndMakeVisible (*control);
    }

    setCardSize (cardWidth, cardHeight);
    followProcessor();
}

OutputPopover::~OutputPopover() = default;

juce::String OutputPopover::panReadout() const
{
    return outputPanText (outputPan.getValue(), panMode->getToggleState());
}

void OutputPopover::followProcessor()
{
    showMeter.setToggleState (processor.isOutputMeterShown(), juce::dontSendNotification);
    // The track can change between mono and stereo while the editor is open.
    const bool stereo = processor.isOutputPanAvailable();
    if (outputPan.isEnabled() != stereo || panMode->isEnabled() != stereo)
    {
        outputPan.setEnabled (stereo);
        panMode->setEnabled (stereo);
        repaint();
    }
}

void OutputPopover::paint (juce::Graphics& g)
{
    staple::Popover::paint (g);
    // The line between Output Pan and the toggles.
    g.setColour (colour::line2);
    g.fillRect (outputPan.getX(), outputPan.getBottom() + gap, outputPan.getWidth(), 1);
}

void OutputPopover::resized()
{
    auto area = getCardBounds().reduced (edge).withTrimmedTop (paddingTop).withTrimmedBottom (paddingBottom).reduced (paddingSide, 0);
    auto knobRow = area.removeFromTop (knobDiameter);
    const int knobSize = outputGain.getIdealSize();
    // The face centred in the row, its shadow below.
    outputGain.setSize (knobSize, knobSize);
    outputGain.setTopLeftPosition (knobRow.getCentre() - outputGain.getFaceCentre().roundToInt());
    panMode->setBounds (knobRow.removeFromBottom (chipHeight).removeFromRight (panMode->idealWidth()));
    area.removeFromTop (gap);
    outputPan.setBounds (area.removeFromTop (PopoverSlider::height));
    area.removeFromTop (gap + 1 + gap);
    auto toggles = area.removeFromTop (toggleHeight);
    const int toggleWidth = (toggles.getWidth() - 2 * toggleGap) / 3;
    for (auto* toggle : { &phaseInvert, &autoGain, &showMeter })
    {
        toggle->setBounds (toggles.removeFromLeft (toggleWidth));
        toggles.removeFromLeft (toggleGap);
    }
}

} // namespace eq1
