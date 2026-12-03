#include "FooterBar.h"

#include "Parameters.h"
#include "PluginProcessor.h"
#include "plugkit/ui/Accessibility.h"
#include "plugkit/ui/AssumedSampleRate.h"
#include "plugkit/ui/ShowMenu.h"
#include "plugkit/ui/UiScale.h"
#include "plugkit/ui/ValueText.h"
#include "plugkit/ui/staple/Fonts.h"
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
using plugkit::ui::showMenu;
namespace uiScale = plugkit::ui::uiScale;
namespace valueText = plugkit::ui::valueText;

namespace
{
namespace colour = staple::tokens::colour;
namespace size = staple::tokens::size;

constexpr int readoutHeight = 28, gainScaleWidth = 54, outputWidth = 70, readoutPadding = 10;
constexpr int footerGap = 18, bypassedOverlap = 10, analyzerLabelGap = 8;
const juce::String bypassedText { "Bypassed" };

juce::Font readoutFont() { return staple::font (size::fs3); }
juce::Font bypassedFont() { return staple::font (size::fs3, staple::Weight::medium); }
} // namespace

juce::String outputReadoutText (double db)
{
    const bool silent = ! std::isfinite (db) || db <= parameters::outputGainSilentDb;
    return valueText::signedDb (silent ? -std::numeric_limits<double>::infinity() : db, { .plusAtZero = true });
}

GainScaleReadout::GainScaleReadout() : KeyboardSlider ("Gain Scale")
{
    setSliderStyle (juce::Slider::LinearBarVertical);
    setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    setArrowSteps (5.0, 1.0);
    setDoubleClickReturnValue (true, 100.0);
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    setTooltip ("Gain Scale: scales every Band's Gain and Dynamic Range. Drag up or down; double-click for 100%");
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

OutputReadout::OutputReadout() : staple::TextChip (outputReadoutText (0.0), Look::plain)
{
    setName ("Output");
    setTitle ("Output");
    setTextIsValue (true);
    setTooltip ("Output: Output Gain, with Auto Gain's estimate while Auto Gain is on. Drag up or down; double-click for 0 dB; "
                "click for the output controls");
    setInk (colour::text1);
    setWantsKeyboardFocus (true);
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
}

OutputReadout::Gain::Gain() : KeyboardSlider ("Output Gain") {}

double OutputReadout::Gain::valueDraggedBy (double from, float pixels, bool fine)
{
    return staple::draggedAlongRange (*this, from, pixels, fine);
}

void OutputReadout::mouseDown (const juce::MouseEvent& e)
{
    staple::TextChip::mouseDown (e);
    // A double-click's second press sets 0 dB, and a drag from it carries on from there.
    if (isEnabled() && e.mods.isLeftButtonDown() && e.getNumberOfClicks() >= 2)
        gain.startMouseDrag (e);
}

void OutputReadout::mouseDrag (const juce::MouseEvent& e)
{
    staple::TextChip::mouseDrag (e);
    if (! isEnabled() || ! e.mouseWasDraggedSinceMouseDown())
        return;
    // A drag counts from the press, once it has moved far enough not to be a click.
    if (! gain.isMouseDragging())
        gain.startMouseDrag (e.withNewPosition (e.mouseDownPosition));
    gain.continueMouseDrag (e);
}

void OutputReadout::mouseUp (const juce::MouseEvent& e)
{
    gain.endMouseDrag();
    // A drag isn't a click, nor is a double-click's second one: released as not pressed, it leaves the
    // popover as it was (open, from the double-click's first).
    if (e.mouseWasDraggedSinceMouseDown() || e.getNumberOfClicks() >= 2)
        setState (buttonNormal);
    staple::TextChip::mouseUp (e);
}

bool OutputReadout::keyPressed (const juce::KeyPress& key)
{
    if (gain.keyPressed (key))
    {
        staple::LookAndFeel::keyUsed (*this);
        return true;
    }
    return staple::TextChip::keyPressed (key);
}

bool OutputReadout::keyStateChanged (bool isKeyDown)
{
    gain.keyStateChanged (isKeyDown);
    return staple::TextChip::keyStateChanged (isKeyDown);
}

void OutputReadout::focusLost (FocusChangeType cause)
{
    gain.focusLost (cause);
    staple::TextChip::focusLost (cause);
}

void OutputReadout::setNotApplied (bool n)
{
    notApplied = n;
    setInk (n ? colour::text4 : colour::text1);
}

void OutputReadout::setOpen (bool o)
{
    open = o;
    repaint();
}

void OutputReadout::paintButton (juce::Graphics& g, bool highlighted, bool down)
{
    if (open)
    {
        g.setColour (colour::fill2);
        g.fillRoundedRectangle (getLocalBounds().toFloat(), size::r2);
    }
    staple::TextChip::paintButton (g, highlighted && ! open, down && ! open);
}

UiScaleMenu::UiScaleMenu() : staple::IconButton ("UI Scale", staple::Icon::uiScale)
{
    setTitle ("UI Scale");
    setTooltip ("UI Scale");
    setIconSize (14.0f);
    onClick = [this] {
        showMenu (menu(), *this, juce::PopupMenu::Options().withTargetComponent (this), [safe = juce::Component::SafePointer<UiScaleMenu> (this)] (int picked) {
            if (safe != nullptr && picked > 0)
                safe->pick (picked);
        });
    };
}

juce::PopupMenu UiScaleMenu::menu() const
{
    juce::PopupMenu items;
    items.addSectionHeader ("UI Scale");
    for (int percent : uiScale::percents)
        items.addItem (percent, valueText::percent (percent), true, percent == shown);
    return items;
}

void UiScaleMenu::pick (int percent)
{
    shown = percent;
    if (onPicked != nullptr)
        onPicked (percent);
}

std::unique_ptr<juce::AccessibilityHandler> UiScaleMenu::createAccessibilityHandler()
{
    return accessibility::handler (*this, juce::AccessibilityRole::button, [this] { return valueText::percent (shown); }, [this] { triggerClick(); });
}

FooterBar::FooterBar (PluginProcessor& p)
    : EditorTick::Client (static_cast<juce::Component&> (*this)), processor (p), analyzerPopover (p), outputPopover (p)
{
    bypassedFade.apply = [this] (float) { repaint(); };
    auto& state = processor.parameterState();

    globalBypass.setClickingTogglesState (true);
    globalBypass.setOffLook (true);
    globalBypass.setIconSize (14.0f);
    globalBypassAttachment = std::make_unique<ButtonAttachment> (state, parameters::globalBypassId, globalBypass);
    globalBypass.setTitle (parameters::lookUp (state, parameters::globalBypassId).getName (100));
    globalBypass.setTooltip ("Global Bypass (Cmd/Ctrl+B)");
    globalBypass.onStateChange = [this] { showBypass(); };
    addAndMakeVisible (globalBypass);

    analyzerLabel.setText ("Analyzer", juce::dontSendNotification);
    analyzerLabel.setFont (staple::font (size::fs3));
    analyzerLabel.setColour (juce::Label::textColourId, colour::text2);
    analyzerLabel.setBorderSize ({});
    analyzerLabel.setInterceptsMouseClicks (false, false);
    analyzerLabel.setAccessible (false); // the button carries the name
    addAndMakeVisible (analyzerLabel);
    analyzer.onClick = [this] {
        if (analyzerPopover.isOpen())
            analyzerPopover.close();
        else
            analyzerPopover.openFrom (analyzer, analyzerLabel);
    };
    addAndMakeVisible (analyzer);
    // Back in the footer, hidden, once closed.
    analyzerPopover.onClose = [this] { addChildComponent (analyzerPopover); };
    analyzerPopover.onSettingsChanged = [this] { showAnalyzerSources(); };
    addChildComponent (analyzerPopover);

    gainScaleAttachment = std::make_unique<SliderAttachment> (state, parameters::gainScaleId, gainScale);
    gainScale.describe (parameters::lookUp (state, parameters::gainScaleId));
    addAndMakeVisible (gainScale);

    outputGainAttachment = std::make_unique<SliderAttachment> (state, parameters::outputGainId, output.outputGain());
    // The readout follows a drag at once, rather than at the next tick.
    output.outputGain().onValueChange = [this] { showOutputLevel(); };
    output.onClick = [this] {
        if (outputPopover.isOpen())
            outputPopover.close();
        else
        {
            outputPopover.openFrom (output);
            output.setOpen (outputPopover.isOpen());
        }
    };
    addAndMakeVisible (output);
    // Back in the footer, hidden, once closed.
    outputPopover.onClose = [this] {
        output.setOpen (false);
        addChildComponent (outputPopover);
    };
    outputPopover.onMeterToggled = [this] {
        if (onMeterToggled != nullptr)
            onMeterToggled();
    };
    addChildComponent (outputPopover);

    uiScale.onPicked = [this] (int percent) {
        if (onUiScalePicked != nullptr)
            onUiScalePicked (percent);
    };
    addAndMakeVisible (uiScale);

    // On-screen order.
    int order = 0;
    for (juce::Component* child : std::initializer_list<juce::Component*> { &globalBypass, &analyzer, &gainScale, &output, &uiScale })
        child->setExplicitFocusOrder (++order);

    showBypass();
    showOutputLevel();
    showAnalyzerSources();
}

FooterBar::~FooterBar()
{
    outputPopover.onClose = nullptr;
    analyzerPopover.onClose = nullptr;
}

void FooterBar::showUiScale (int percent)
{
    uiScale.show (percent);
}

void FooterBar::toggleGlobalBypass()
{
    globalBypass.setToggleState (! globalBypass.getToggleState(), juce::sendNotificationSync);
}

void FooterBar::tick (double)
{
    showBypass();
    showOutputLevel();
    showAnalyzerSources();
}

void FooterBar::showBypass()
{
    const bool on = globalBypass.getToggleState();
    if (on == bypassedShown)
        return;
    bypassedShown = on;
    bypassedFade.jump (0.0f);
    if (on)
        bypassedFade.towards (1.0f);
    gainScale.setNotApplied (on);
    output.setNotApplied (on);
    resized();
    repaint();
}

void FooterBar::showOutputLevel()
{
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
    const auto text = outputReadoutText (db);
    if (text != output.getButtonText())
    {
        output.setButtonText (text);
        resized();
    }
}

void FooterBar::showAnalyzerSources()
{
    const auto text = analyzerButtonText (processor.analyzerSettings());
    if (text != analyzer.getButtonText())
    {
        analyzer.setButtonText (text);
        resized();
    }
}

void FooterBar::paint (juce::Graphics& g)
{
    if (! bypassedShown)
        return;
    // "Bypassed" fades in beside Global Bypass over dur2.
    const auto font = bypassedFont();
    const int width = staple::textWidth (font, bypassedText);
    g.setFont (font);
    g.setColour (colour::stateOff.withMultipliedAlpha (bypassedFade.value()));
    g.drawText (bypassedText, globalBypass.getRight() + footerGap - bypassedOverlap, 0, width, getHeight(), juce::Justification::centredLeft, false);
}

void FooterBar::resized()
{
    // Padded 0 0 0 6.
    auto row = getLocalBounds().withTrimmedLeft (6);
    row = row.withSizeKeepingCentre (row.getWidth(), readoutHeight);

    globalBypass.setBounds (row.removeFromLeft (readoutHeight));
    row.removeFromLeft (footerGap);
    if (bypassedShown)
    {
        const int width = staple::textWidth (bypassedFont(), bypassedText);
        row.removeFromLeft (width - bypassedOverlap + footerGap);
    }
    // "Analyzer", then its button, 8 apart.
    const int labelWidth = staple::textWidth (analyzerLabel.getFont(), analyzerLabel.getText());
    analyzerLabel.setBounds (row.removeFromLeft (labelWidth));
    row.removeFromLeft (analyzerLabelGap);
    analyzer.setBounds (row.removeFromLeft (analyzer.getIdealWidth()));

    uiScale.setBounds (row.removeFromRight (readoutHeight));
    row.removeFromRight (footerGap);
    // The readouts, 2 apart, 4 in from the UI Scale menu's gap.
    row.removeFromRight (4);
    output.setBounds (row.removeFromRight (std::max (outputWidth, output.getIdealWidth() + 2 * (readoutPadding - 6))));
    row.removeFromRight (2);
    const int gainScaleText = staple::textWidth (readoutFont(), "200%");
    gainScale.setBounds (row.removeFromRight (std::max (gainScaleWidth, gainScaleText + 2 * readoutPadding)));
}

} // namespace eq1
