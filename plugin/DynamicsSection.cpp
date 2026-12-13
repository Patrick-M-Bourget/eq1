#include "DynamicsSection.h"

#include "Parameters.h"
#include "PluginProcessor.h"
#include "plugkit/ui/staple/Fonts.h"
#include "plugkit/ui/staple/Light.h"
#include "plugkit/ui/staple/Painting.h"
#include "staple/Tokens.h"

#include <tuple>

namespace eq1
{
namespace
{
namespace tokens = staple::tokens;
namespace colour = tokens::colour;
namespace layout = tokens::layout;

// Threshold's top in dB; the fader's position above it is Auto.
constexpr double thresholdTopDb = parameterRanges::threshold.high;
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
    : processor (p), threshold (parameterRanges::threshold.low, thresholdTopDb), detectionRange (std::make_unique<DetectionRangeButton>()), attack (tokens::knob::small, "Attack"),
      release (tokens::knob::small, "Release")
{
    threshold.setAuto ("Auto", "A");
    // A newly metered Band starts from nothing rather than from the last one's falling level.
    threshold.readLevel = [this] {
        if (const int metered = processor.meteredSlot(); metered != meteredSlot)
        {
            meteredSlot = metered;
            threshold.resetLevel();
        }
        return processor.readDetectionLevel();
    };
    threshold.onDragStart = [this] {
        thresholdDragging = true;
        thresholdAttachment->beginGesture();
        thresholdAutoAttachment->beginGesture();
    };
    threshold.onDragEnd = [this] {
        thresholdAttachment->endGesture();
        thresholdAutoAttachment->endGesture();
        thresholdDragging = false;
    };
    threshold.onValueChange = [this] { storeThreshold(); };
    addAndMakeVisible (threshold);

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
    for (auto* button : std::initializer_list<juce::Component*> { &detectionSource, &audition, detectionRange.get() })
        addAndMakeVisible (*button);

    const std::tuple<staple::Knob*, juce::Label*, const char*> knobLabels[] = { { &attack, &attackLabel, "A" }, { &release, &releaseLabel, "R" } };
    for (auto [knob, label, text] : knobLabels)
    {
        knob->setLabel (label); // its Knob Readout covers it
        label->setText (text, juce::dontSendNotification);
        label->setFont (staple::font (tokens::size::fs1));
        label->setColour (juce::Label::textColourId, colour::text3);
        label->setJustificationType (juce::Justification::centredTop);
        label->setBorderSize ({});
        // The knob is titled with its parameter's name, so a screen reader doesn't stop at the label too.
        label->setAccessible (false);
        label->setInterceptsMouseClicks (false, false);
        addAndMakeVisible (*label);
    }
    for (auto* knob : { &attack, &release })
    {
        knob->setBipolar (true);
        addAndMakeVisible (*knob);
    }

    // Tab's order: the fader, then the column top to bottom, left to right.
    int order = 0;
    for (juce::Component* control : std::initializer_list<juce::Component*> { &threshold, &detectionSource, &audition, detectionRange.get(), &attack, &release })
        control->setExplicitFocusOrder (++order);
    setSize (layout::dynamicsSectionWidth, layout::dynamicsSectionHeight);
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
    attack.setArcColour (colour);
    release.setArcColour (colour);
}

void DynamicsSection::show (int newSlot)
{
    releaseAudition();
    slot = newSlot;
    attackAttachment.reset();
    releaseAttachment.reset();
    thresholdAttachment.reset();
    thresholdAutoAttachment.reset();
    detectionSourceAttachment.reset();
    detectionRangeAttachment.reset();
    if (slot == 0)
        return;

    auto& state = processor.parameterState();
    attackAttachment = std::make_unique<SliderAttachment> (state, parameters::attackId (slot), attack);
    releaseAttachment = std::make_unique<SliderAttachment> (state, parameters::releaseId (slot), release);
    const auto attach = [&] (const juce::String& id, std::function<void()> shown) {
        return std::make_unique<juce::ParameterAttachment> (parameters::lookUp (state, id), [shown] (float) { shown(); });
    };
    thresholdAttachment = attach (parameters::thresholdId (slot), [this] { showThreshold(); });
    thresholdAutoAttachment = attach (parameters::thresholdAutoId (slot), [this] { showThreshold(); });
    detectionSourceAttachment = attach (parameters::detectionSourceId (slot), [this] { showChoices(); });
    detectionRangeAttachment = attach (parameters::detectionRangeId (slot), [this] { showChoices(); });

    const auto name = [&state] (const juce::String& id) { return parameters::lookUp (state, id).getName (100); };
    attack.describe (parameters::lookUp (state, parameters::attackId (slot)));
    release.describe (parameters::lookUp (state, parameters::releaseId (slot)));
    threshold.setTitle (name (parameters::thresholdId (slot)));
    detectionSource.setTitle (name (parameters::detectionSourceId (slot)));
    detectionRange->setTitle (name (parameters::detectionRangeId (slot)));
    audition.setTitle ("Band " + juce::String (slot) + " Detection Audition");
    showThreshold();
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

void DynamicsSection::showThreshold()
{
    if (slot == 0)
        return;
    // From the parameters themselves: while their listeners are told of a change, the raw values may
    // not have caught up yet.
    auto& state = processor.parameterState();
    const auto& level = parameters::lookUp (state, parameters::thresholdId (slot));
    const bool automatic = parameters::isOn (parameters::lookUp (state, parameters::thresholdAutoId (slot)));
    threshold.setValue (automatic ? threshold.autoPosition() : level.convertFrom0to1 (level.getValue()), juce::dontSendNotification);
}

void DynamicsSection::storeThreshold()
{
    if (slot == 0 || thresholdAttachment == nullptr)
        return;
    const double value = threshold.getValue();
    const bool automatic = threshold.isAuto (value);
    // A drag is one gesture on both parameters; a key step or a typed value is one undo step too.
    if (thresholdDragging)
    {
        thresholdAutoAttachment->setValueAsPartOfGesture (automatic ? 1.0f : 0.0f);
        if (! automatic)
            thresholdAttachment->setValueAsPartOfGesture (static_cast<float> (value));
    }
    else
    {
        processor.editHistory().beginTransaction();
        thresholdAutoAttachment->setValueAsCompleteGesture (automatic ? 1.0f : 0.0f);
        if (! automatic)
            thresholdAttachment->setValueAsCompleteGesture (static_cast<float> (value));
        processor.editHistory().endTransaction();
    }
    // The attachments don't call back for their own changes: a key step shows what was stored, such
    // as Auto at its top position. A mouse drag carries on from where it is.
    if (! threshold.isMouseButtonDown())
        showThreshold();
}

void DynamicsSection::paint (juce::Graphics& g)
{
    g.setColour (colour::surface1);
    g.fillRoundedRectangle (juce::Rectangle<int> (layout::dynamicsSectionWidth, layout::dynamicsSectionHeight).toFloat(), tokens::size::r3);
}

void DynamicsSection::resized()
{
    // Laid out at the section's full width; while it slides open or closed its own bounds clip it.
    auto area = juce::Rectangle<int> (layout::dynamicsSectionWidth, layout::dynamicsSectionHeight)
                    .reduced (layout::dynamicsSectionPaddingX, layout::dynamicsSectionPaddingY);
    threshold.setBounds (area.removeFromLeft (layout::faderWidth).withSizeKeepingCentre (layout::faderWidth, layout::faderTrack));
    area.removeFromLeft (layout::dynamicsSectionGap);
    auto column = area.removeFromLeft (layout::dynamicsColumnWidth);

    // The column, top to bottom with the space between: the two toggles at its right, the Detection
    // Range switch, and Attack and Release with their labels.
    constexpr int icon = layout::dynamicsIcon, iconGap = 4, knobLabelGap = 1, labelHeight = 12, knobGap = 10;
    const int knob = static_cast<int> (tokens::knob::small);
    const int knobRow = knob + knobLabelGap + labelHeight;
    const int spare = (column.getHeight() - icon - layout::detectionRangeButtonHeight - knobRow) / 2;
    auto toggles = column.removeFromTop (icon);
    audition.setBounds (toggles.removeFromRight (icon));
    toggles.removeFromRight (iconGap);
    detectionSource.setBounds (toggles.removeFromRight (icon));
    column.removeFromTop (spare);
    detectionRange->setBounds (column.removeFromTop (layout::detectionRangeButtonHeight));
    auto knobs = column.removeFromBottom (knobRow).withSizeKeepingCentre (2 * knob + knobGap, knobRow);
    const std::pair<staple::Knob*, juce::Label*> columns[] = { { &attack, &attackLabel }, { &release, &releaseLabel } };
    for (auto [k, label] : columns)
    {
        auto place = knobs.removeFromLeft (knob);
        knobs.removeFromLeft (knobGap);
        const int side = k->getIdealSize();
        k->setBounds (juce::Rectangle<int> (side, side).withCentre ({ place.getCentreX(), place.getY() + knob / 2 }));
        label->setBounds (place.withTop (place.getY() + knob + knobLabelGap).withWidth (knob));
    }
}

} // namespace eq1
