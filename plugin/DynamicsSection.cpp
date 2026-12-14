#include "DynamicsSection.h"

#include "Parameters.h"
#include "PluginProcessor.h"
#include "plugkit/ui/staple/Fonts.h"
#include "plugkit/ui/staple/Help.h"
#include "plugkit/ui/staple/Light.h"
#include "plugkit/ui/staple/Painting.h"
#include "staple/Tokens.h"

#include <utility>

namespace eq1
{
namespace
{
namespace tokens = staple::tokens;
namespace colour = tokens::colour;
} // namespace

//==============================================================================
class DynamicsSection::DetectionRangeButton final : public juce::Button
{
public:
    DetectionRangeButton() : juce::Button ("Detection Range")
    {
        setHasFocusOutline (true);
        setMouseClickGrabsKeyboardFocus (false);
    }

    void setFree (bool isFree)
    {
        if (std::exchange (free, isFree) != isFree)
        {
            repaint();
            if (auto* handler = getAccessibilityHandler())
                handler->notifyAccessibilityEvent (juce::AccessibilityEvent::valueChanged);
        }
    }
    bool isFree() const { return free; }
    juce::String text() const { return free ? "Free" : "Band"; }

    void paintButton (juce::Graphics& g, bool highlighted, bool down) override
    {
        const auto bounds = getLocalBounds().toFloat();
        g.setColour (staple::lit (colour::fill1, highlighted, down));
        g.fillRoundedRectangle (bounds, tokens::size::r2);
        const auto font = staple::font (tokens::size::fs2, staple::Weight::medium);
        constexpr float iconWidth = 14.0f, iconHeight = 12.0f, gap = 6.0f;
        const float textWidth = juce::GlyphArrangement::getStringWidth (font, text());
        auto content = bounds.withSizeKeepingCentre (iconWidth + gap + textWidth, bounds.getHeight());
        staple::drawIcon (g, free ? staple::Icon::detectionRangeFree : staple::Icon::detectionRangeBand,
                          content.removeFromLeft (iconWidth).withSizeKeepingCentre (iconWidth, iconHeight), colour::text1);
        content.removeFromLeft (gap);
        g.setColour (colour::text1);
        g.setFont (font);
        g.drawText (text(), content, juce::Justification::centredLeft, false);
    }

private:
    // A button read with its value: "Band" or "Free".
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
    {
        struct Value final : juce::AccessibilityTextValueInterface
        {
            explicit Value (DetectionRangeButton& b) : button (b) {}
            bool isReadOnly() const override { return true; }
            juce::String getCurrentValueAsString() const override { return button.text(); }
            void setValueAsString (const juce::String&) override {}
            DetectionRangeButton& button;
        };
        return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::button,
                                                             juce::AccessibilityActions().addAction (juce::AccessibilityActionType::press,
                                                                                                     [this] { triggerClick(); }),
                                                             juce::AccessibilityHandler::Interfaces { std::make_unique<Value> (*this) });
    }

    bool free = false;
};

//==============================================================================
DynamicsSection::DynamicsSection (PluginProcessor& p)
    : processor (p), panel (parameterRanges::threshold.low, parameterRanges::threshold.high, "Attack", "A", "Release", "R"),
      detectionRange (std::make_unique<DetectionRangeButton>())
{
    auto& threshold = panel.threshold();
    threshold.setAuto ("Auto", "A");
    // A newly metered Band starts from nothing rather than from the last one's falling level.
    threshold.readLevel = [this] {
        if (const int metered = processor.meteredSlot(); metered != meteredSlot)
        {
            meteredSlot = metered;
            panel.threshold().resetLevel();
        }
        return processor.readDetectionLevel();
    };

    // Detection Source: lit while External; a click switches it.
    detectionSource.setToggleable (true);
    detectionSource.setLitColour (colour::text1);
    detectionSource.setIconSize (14.0f);
    detectionSource.onClick = [this] {
        if (detectionSourceAttachment != nullptr)
            detectionSourceAttachment->setValueAsCompleteGesture (detectionSource.getToggleState() ? 0.0f : 1.0f);
        showChoices(); // the attachment doesn't call back for its own change
    };
    // Detection Audition lasts while the button is held, by the mouse or by Space; it lights while it lasts.
    audition.setToggleable (true);
    audition.setIconSize (13.0f);
    audition.onStateChange = [this] {
        if (audition.isDown() && slot != 0)
        {
            processor.setDetectionAudition (slot);
            audition.setToggleState (true, juce::dontSendNotification);
        }
        else if (! audition.isDown())
            releaseAudition();
    };
    detectionRange->onClick = [this] {
        if (detectionRangeAttachment != nullptr)
            detectionRangeAttachment->setValueAsCompleteGesture (detectionRange->isFree() ? 0.0f : 1.0f);
        showChoices();
    };
    // What each control does, for the help strip under the footer.
    staple::setHelp (threshold, "The level above which Gain starts to move; its top step is Auto", "Threshold");
    staple::setHelp (detectionSource, "Listens to the main input, or while lit, to the Sidechain", "Detection Source");
    staple::setHelp (audition, "Hold to hear what the Band's detector hears", "Detection Audition");
    staple::setHelp (*detectionRange, "Listens around the Band itself, or Free, in a range you set on the display", "Detection Range");
    staple::setHelp (panel.firstKnob(), "How fast Gain moves once the signal passes Threshold", "Attack");
    staple::setHelp (panel.secondKnob(), "How fast Gain returns once the signal falls back", "Release");
    panel.setIcons (&detectionSource, &audition);
    panel.setMiddle (detectionRange.get());
    addAndMakeVisible (panel);
    setSize (panel.getWidth(), panel.getHeight());
}

DynamicsSection::~DynamicsSection()
{
    releaseAudition();
}

void DynamicsSection::releaseAudition()
{
    audition.setToggleState (false, juce::dontSendNotification);
    if (processor.detectionAuditionSlot() != 0)
        processor.setDetectionAudition (0);
}

void DynamicsSection::setBandColour (juce::Colour colour)
{
    audition.setLitColour (colour);
    panel.setAccentColour (colour);
}

void DynamicsSection::show (int newSlot)
{
    releaseAudition();
    slot = newSlot;
    attackAttachment.reset();
    releaseAttachment.reset();
    thresholdAttachment.reset();
    detectionSourceAttachment.reset();
    detectionRangeAttachment.reset();
    if (slot == 0)
        return;

    auto& state = processor.parameterState();
    auto& attack = panel.firstKnob();
    auto& release = panel.secondKnob();
    attackAttachment = std::make_unique<SliderAttachment> (state, parameters::attackId (slot), attack);
    releaseAttachment = std::make_unique<SliderAttachment> (state, parameters::releaseId (slot), release);
    thresholdAttachment = std::make_unique<staple::ThresholdAttachment> (panel.threshold(), parameters::lookUp (state, parameters::thresholdId (slot)),
                                                                         &parameters::lookUp (state, parameters::thresholdAutoId (slot)),
                                                                         &processor.editHistory());
    const auto attach = [&] (const juce::String& id) {
        return std::make_unique<juce::ParameterAttachment> (parameters::lookUp (state, id), [this] (float) { showChoices(); });
    };
    detectionSourceAttachment = attach (parameters::detectionSourceId (slot));
    detectionRangeAttachment = attach (parameters::detectionRangeId (slot));

    const auto name = [&state] (const juce::String& id) { return parameters::lookUp (state, id).getName (100); };
    attack.describe (parameters::lookUp (state, parameters::attackId (slot)));
    release.describe (parameters::lookUp (state, parameters::releaseId (slot)));
    panel.threshold().setTitle (name (parameters::thresholdId (slot)));
    detectionSource.setTitle (name (parameters::detectionSourceId (slot)));
    detectionRange->setTitle (name (parameters::detectionRangeId (slot)));
    audition.setTitle ("Band " + juce::String (slot) + " Detection Audition");
    showChoices();
}

void DynamicsSection::showChoices()
{
    if (slot == 0)
        return;
    auto& state = processor.parameterState();
    const auto chosen = [&state] (const juce::String& id) { return parameters::isOn (parameters::lookUp (state, id)); };
    detectionSource.setToggleState (chosen (parameters::detectionSourceId (slot)), juce::dontSendNotification);
    detectionRange->setFree (chosen (parameters::detectionRangeId (slot)));
}

void DynamicsSection::resized()
{
    // The panel keeps its full size; while the section slides open or closed its own bounds clip it.
    panel.setTopLeftPosition (0, 0);
}

} // namespace eq1
