#include "EqDisplay.h"

#include "BandClipboard.h"
#include "BandMenu.h"
#include "Parameters.h"
#include "PluginProcessor.h"
#include "plugkit/ui/display/AnalyzerLayer.h"
#include "display/CurvesLayer.h"
#include "plugkit/ui/display/EdgeFadeLayer.h"
#include "plugkit/ui/display/GridLayer.h"
#include "display/HandlesLayer.h"
#include "plugkit/ui/Accessibility.h"
#include "plugkit/ui/AssumedSampleRate.h"
#include "plugkit/ui/ShowMenu.h"
#include "plugkit/ui/staple/LookAndFeel.h"
#include "plugkit/ui/staple/WindowBackground.h"
#include "plugkit/ui/staple/controls/Overlay.h"

#include <cmath>

namespace eq1::display
{
using plugkit::ui::display::analyzerScaleLabels;
using plugkit::ui::display::EdgeFadeOverlay;
using plugkit::ui::display::EdgeFades;
using plugkit::ui::display::edgeFadeOverlay;
using plugkit::ui::display::gridLabels;
using plugkit::ui::display::paintAnalyzer;
using plugkit::ui::display::paintEdgeFades;
using plugkit::ui::display::paintGrid;
using plugkit::ui::display::spectrumYAt;
} // namespace eq1::display

namespace eq1
{
namespace accessibility = plugkit::ui::accessibility;
using plugkit::ui::assumedSampleRate;
using plugkit::ui::sampleRateOrAssumed;
using plugkit::ui::showMenu;

namespace
{
constexpr float handleRadius = display::DisplayGeometry::handleRadius;
} // namespace

class EqDisplay::BandHandle final : public juce::Component
{
public:
    BandHandle (EqDisplay& d, int s) : display (d), slot (s)
    {
        setName ("Band " + juce::String (slot));
        setTitle (getName());
        setInterceptsMouseClicks (false, false);
        setWantsKeyboardFocus (true);
    }

    void focusGained (FocusChangeType) override
    {
        if (display.selected != std::set<int> { slot })
            display.select ({ slot });
    }
    void focusLost (FocusChangeType) override { display.endHeldNudge(); }

    // Tells a screen reader when what it reads has changed: the Band moved, by any means.
    void announce()
    {
        auto text = display.spokenBand (slot);
        if (text == spoken)
            return;
        spoken = std::move (text);
        if (auto* handler = getAccessibilityHandler())
            handler->notifyAccessibilityEvent (juce::AccessibilityEvent::valueChanged);
    }

    EqDisplay& display;
    const int slot;

private:
    // Read-only: the keys and the Band panel adjust the Band.
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
    {
        return accessibility::handler (*this, juce::AccessibilityRole::slider, [this] { return display.spokenBand (slot); });
    }

    juce::String spoken;
};

class EqDisplay::DynamicRangeHandleElement final : public juce::Component
{
public:
    DynamicRangeHandleElement (EqDisplay& d, int s) : display (d), slot (s)
    {
        setName ("Band " + juce::String (slot) + " Dynamic Range Handle");
        setTitle (getName());
        setInterceptsMouseClicks (false, false);
        setWantsKeyboardFocus (true);
    }

    void focusGained (FocusChangeType) override
    {
        if (display.selected != std::set<int> { slot })
            display.select ({ slot });
    }
    void focusLost (FocusChangeType) override { display.endHeldNudge(); }

    bool keyPressed (const juce::KeyPress& key) override
    {
        const int code = key.getKeyCode();
        const auto mods = key.getModifiers();
        if ((code != juce::KeyPress::upKey && code != juce::KeyPress::downKey)
            || (mods.getRawFlags() & ~juce::ModifierKeys::shiftModifier & juce::ModifierKeys::allKeyboardModifiers) != 0)
            return false;
        staple::LookAndFeel::keyUsed (*this);
        const double step = mods.isShiftDown() ? 0.5 : 1.0;
        display.stepDynamicRange (slot, code == juce::KeyPress::upKey ? step : -step);
        return true;
    }

    // Tells a screen reader when the Dynamic Range has changed, by any means.
    void announce()
    {
        auto text = value();
        if (text == spoken)
            return;
        spoken = std::move (text);
        if (auto* handler = getAccessibilityHandler())
            handler->notifyAccessibilityEvent (juce::AccessibilityEvent::valueChanged);
    }

    EqDisplay& display;
    const int slot;

private:
    juce::String value() const
    {
        const auto& parameter = parameters::lookUp (display.processor.parameterState(), parameters::dynamicRangeId (slot));
        return accessibility::spokenValue (parameter, parameter.getValue());
    }
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override
    {
        return accessibility::handler (*this, juce::AccessibilityRole::slider, [this] { return value(); });
    }

    juce::String spoken;
};

EqDisplay::EqDisplay (PluginProcessor& p, BandEditing& e)
    : EditorTick::Client (static_cast<juce::Component&> (*this)), processor (p), editing (e), output (p.hostSettings().outputValues()), card (p, e)
{
    setName ("EQ Display");
    setTitle ("EQ display");
    setWantsKeyboardFocus (true);
    for (int slot = 1; slot <= numBandSlots; ++slot)
    {
        auto& handle = handles[static_cast<size_t> (slot - 1)];
        handle = std::make_unique<BandHandle> (*this, slot);
        addChildComponent (*handle);
        auto& dynamicRangeHandle = dynamicRangeHandleElements[static_cast<size_t> (slot - 1)];
        dynamicRangeHandle = std::make_unique<DynamicRangeHandleElement> (*this, slot);
        addChildComponent (*dynamicRangeHandle);
    }
    shown = heardSettings();
    // The taps filled up while no editor read them: the first frame shows only audio from now on.
    for (auto tap : { AnalysisTap::PreEq, AnalysisTap::PostEq, AnalysisTap::Sidechain })
        processor.skipAnalysis (tap);
    // An editor opened under Global Bypass shows it at once.
    globalBypassFade = isGlobalBypassOn() ? 1.0f : 0.0f;
}

bool EqDisplay::updateAnalyzer (double seconds)
{
    analyzer = processor.analyzerSettings();
    const double sampleRate = sampleRateOrAssumed (processor);

    // Peak Hold starts afresh on a spectrum it wasn't held for last frame: switched to, or turned on.
    // The spectrum forgets it too when prepared again for a new Resolution or sample rate.
    auto* toHold = analyzer.peakHold ? spectrumToGrab() : nullptr;
    if (toHold != nullptr && toHold != held)
        toHold->clearPeakHold();
    held = toHold;

    const std::pair<AnalysisTap, AnalyzerSpectrum*> taps[] = { { AnalysisTap::PreEq, &preEq },
                                                               { AnalysisTap::PostEq, &postEq },
                                                               { AnalysisTap::Sidechain, &sidechain } };
    const bool showing[] = { analyzer.showPreEq, analyzer.showPostEq, analyzer.showSidechain };
    for (size_t i = 0; i < std::size (taps); ++i)
    {
        auto [tap, spectrum] = taps[i];
        if (! spectrum->isPrepared() || ! juce::exactlyEqual (spectrum->getSampleRate(), sampleRate)
            || spectrum->getResolution() != analyzer.resolution)
            spectrum->prepare (sampleRate, analyzer.resolution);
        // Always drained, so the taps hold only the newest samples when a spectrum is shown again;
        // analysed only when shown. The buffer takes a whole tap, so one read drains it.
        if (const auto capacity = static_cast<size_t> (processor.analysisCapacity()); tapSamples.size() != capacity)
            tapSamples = std::vector<float> (capacity);
        const int count = processor.readAnalysis (tap, tapSamples.data(), static_cast<int> (tapSamples.size()));
        spectrum->push (tapSamples.data(), count);
        // A spectrum turned on starts afresh, as when the editor opens, rather than from where it froze
        // when it was turned off.
        if (showing[i] && ! spectrumShown[i])
            spectrum->forgetShown();
        spectrumShown[i] = showing[i];
        if (showing[i])
            spectrum->update (seconds, analyzer.speed);
    }
    return analyzer.showPreEq || analyzer.showPostEq || analyzer.showSidechain;
}

const AnalyzerSpectrum& EqDisplay::spectrum (AnalysisTap tap) const
{
    return tap == AnalysisTap::PreEq ? preEq : tap == AnalysisTap::PostEq ? postEq : sidechain;
}

float EqDisplay::spectrumYAt (const AnalyzerSpectrum& spectrum, float x) const
{
    return display::spectrumYAt (geometry(), analyzer, spectrum, x);
}

AnalyzerSpectrum* EqDisplay::spectrumToGrab()
{
    return analyzer.showPostEq ? &postEq : analyzer.showPreEq ? &preEq : nullptr;
}

Settings EqDisplay::heardSettings() const
{
    auto settings = editing.settings();
    for (auto& band : settings.bands)
        band = scaledByGainScale (band, settings.gainScale);
    return settings;
}

EqDisplay::~EqDisplay()
{
    endHeldNudge();
    releaseSolo();
}

void EqDisplay::resized()
{
    placeHandles();
}

void EqDisplay::placeHandles()
{
    ++placements;
    const bool reorder = focusedSlot() == 0;
    std::vector<int> inUse;
    for (int slot = 1; slot <= numBandSlots; ++slot)
    {
        const auto& band = shown.bands[static_cast<size_t> (slot - 1)];
        auto& handle = *handles[static_cast<size_t> (slot - 1)];
        handle.setVisible (band.inUse);
        if (! band.inUse)
            continue;
        inUse.push_back (slot);
        handle.announce();
        handle.setBounds (juce::Rectangle<float> (handleRadius * 2.0f, handleRadius * 2.0f).withCentre (handleOf (band)).getSmallestIntegerContainer());
    }
    std::array<bool, numBandSlots> handleShown {};
    for (const auto& dynamicRangeHandle : display::dynamicRangeHandles (geometry(), frame()))
    {
        handleShown[static_cast<size_t> (dynamicRangeHandle.slot - 1)] = true;
        auto& element = *dynamicRangeHandleElements[static_cast<size_t> (dynamicRangeHandle.slot - 1)];
        element.setBounds (display::dynamicRangeHandleArea (dynamicRangeHandle.centre).getSmallestIntegerContainer());
        element.announce();
    }
    for (int slot = 1; slot <= numBandSlots; ++slot)
        dynamicRangeHandleElements[static_cast<size_t> (slot - 1)]->setVisible (handleShown[static_cast<size_t> (slot - 1)]);
    if (! reorder)
        return;
    // By Frequency, the lower Band Slot first on a tie (std::stable_sort keeps slot order), each Dynamic
    // Range Handle after its Band.
    std::stable_sort (inUse.begin(), inUse.end(), [this] (int a, int b) {
        return shown.bands[static_cast<size_t> (a - 1)].frequency < shown.bands[static_cast<size_t> (b - 1)].frequency;
    });
    for (size_t i = 0; i < inUse.size(); ++i)
    {
        handles[static_cast<size_t> (inUse[i] - 1)]->setExplicitFocusOrder (2 * static_cast<int> (i) + 1);
        dynamicRangeHandleElements[static_cast<size_t> (inUse[i] - 1)]->setExplicitFocusOrder (2 * static_cast<int> (i) + 2);
    }
}

int EqDisplay::dynamicRangeHandleAt (juce::Point<float> position) const
{
    const auto dynamicRangeHandles = display::dynamicRangeHandles (geometry(), frame());
    for (auto dynamicRangeHandle = dynamicRangeHandles.rbegin(); dynamicRangeHandle != dynamicRangeHandles.rend(); ++dynamicRangeHandle)
        if (display::dynamicRangeHandleArea (dynamicRangeHandle->centre).contains (position))
            return dynamicRangeHandle->slot;
    return 0;
}

void EqDisplay::stepDynamicRange (int slot, double db)
{
    if (! nudging)
    {
        processor.editHistory().beginTransaction();
        nudging = true;
    }
    editing.setDynamicRange (slot, editing.band (slot).dynamicRange + db);
    shown = heardSettings();
    placeHandles();
    repaint();
}

juce::String EqDisplay::spokenBand (int slot) const
{
    auto& state = processor.parameterState();
    const auto band = editing.band (slot);
    const auto value = [&state] (const juce::String& id) {
        const auto& parameter = parameters::lookUp (state, id);
        return accessibility::spokenValue (parameter, parameter.getValue());
    };
    juce::StringArray parts { parameters::shapeNames()[static_cast<int> (band.shape)], value (parameters::frequencyId (slot)) };
    if (hasGain (band.shape))
        parts.add (value (parameters::gainId (slot)));
    parts.add ("Q " + value (parameters::qId (slot)));
    if (band.bypass)
        parts.add ("Bypassed");
    if (isDynamic (band))
        parts.add ("Dynamic Band");
    return parts.joinIntoString (", ");
}

std::unique_ptr<juce::AccessibilityHandler> EqDisplay::createAccessibilityHandler()
{
    return accessibility::handler (*this, juce::AccessibilityRole::group, nullptr);
}

int EqDisplay::focusedSlot() const
{
    for (const auto& handle : handles)
        if (handle->hasKeyboardFocus (false))
            return handle->slot;
    for (const auto& dynamicRangeHandle : dynamicRangeHandleElements)
        if (dynamicRangeHandle->hasKeyboardFocus (false))
            return dynamicRangeHandle->slot;
    return 0;
}

void EqDisplay::releaseSolo()
{
    processor.releaseSolo (PluginProcessor::SoloHolder::display);
    showSolo();
}

void EqDisplay::showSolo()
{
    if (processor.soloSlot() == soloedSlot)
        return;
    soloedSlot = processor.soloSlot();
    repaint();
}

void EqDisplay::tick (double seconds)
{
    if (heldSlot != 0 && juce::Time::getMillisecondCounter() - heldSince >= soloHoldMilliseconds)
    {
        processor.holdSolo (heldSlot, PluginProcessor::SoloHolder::display);
        heldSlot = 0;
    }
    // A Band deleted, or taken out of use by automation, while Soloed by a held handle lets go of its
    // Solo for good.
    if (processor.soloSlot() != 0 && ! editing.band (processor.soloSlot()).inUse)
        releaseSolo();
    // Solo held here or on the Band panel draws its cue.
    showSolo();
    updateCard();
    // A Heard Gain changed beyond the Display Range, from anywhere, zooms it out.
    processor.fitDisplayRangeToHeardGains();
    const bool fading = stepFades (seconds);
    const bool analyzing = updateAnalyzer (seconds);

    const bool messageExpired = allInUseMessageUntil != 0 && juce::Time::getMillisecondCounter() > allInUseMessageUntil;
    if (messageExpired)
        allInUseMessageUntil = 0;
    // Host Automation, the Band panel and a restored state change the parameters and the range too.
    const auto latest = heardSettings();
    const int range = processor.displayRangeDb();
    // Dynamic Bands move by themselves.
    bool liveGainsMoved = false;
    for (int slot = 1; slot <= numBandSlots; ++slot)
    {
        const double live = drawnGain (slot, latest.bands[static_cast<size_t> (slot - 1)]);
        liveGainsMoved = liveGainsMoved || ! juce::exactlyEqual (live, shownLiveGains[static_cast<size_t> (slot - 1)]);
        shownLiveGains[static_cast<size_t> (slot - 1)] = live;
    }
    // What needs the next frame soon: a spectrum, a fade or a Live Gain moving, a wait on the pointer
    // (a held handle's Solo, the Hover Card's rest and hide) or the message's end.
    wantsFrames = analyzing || fading || liveGainsMoved || heldSlot != 0 || restingSlot != 0 || card.shownSlot() != 0 || allInUseMessageUntil != 0;

    // The handles move, and their values are read out, only when the Bands or the range shown change:
    // an Analyzer frame, a fade or a Live Gain moves only what is painted.
    if (latest != shown || range != shownRangeDb)
    {
        shown = latest;
        shownRangeDb = range;
        // A Band deleted from elsewhere is no longer selected.
        auto stillInUse = selected;
        std::erase_if (stillInUse, [this] (int slot) { return ! shown.bands[static_cast<size_t> (slot - 1)].inUse; });
        if (stillInUse != selected)
            select (stillInUse); // places the handles
        else
            placeHandles();
        repaint();
    }
    else if (analyzing || fading || liveGainsMoved || messageExpired)
    {
        repaint();
    }
}

bool EqDisplay::isGlobalBypassOn() const
{
    return parameters::isOn (output.globalBypass);
}

bool EqDisplay::stepFades (double seconds)
{
    const auto elapsed = static_cast<float> (seconds * 1000.0); // ms
    const auto toward = [elapsed] (float& fade, bool on, int milliseconds) {
        const float target = on ? 1.0f : 0.0f;
        const float moved = juce::jlimit (fade - elapsed / static_cast<float> (milliseconds), fade + elapsed / static_cast<float> (milliseconds), target);
        const bool changed = ! juce::exactlyEqual (moved, fade);
        fade = moved;
        return changed;
    };
    namespace motion = staple::tokens::motion;
    bool moved = toward (globalBypassFade, isGlobalBypassOn(), motion::globalBypassFadeMs);
    for (int slot = 1; slot <= numBandSlots; ++slot)
        moved = toward (hoverFades[static_cast<size_t> (slot - 1)], slot == hoveredSlot, motion::hoverFadeMs) || moved;
    // The ghost fades in as it appears, and goes at once.
    if (ghost())
        moved = toward (ghostFade, true, staple::tokens::ghost::fadeInMs) || moved;
    else if (std::exchange (ghostFade, 0.0f) > 0.0f)
        moved = true;
    return moved;
}

std::optional<display::Ghost> EqDisplay::ghost() const
{
    // A menu is modal while it shows.
    if (isPressed() || juce::ModalComponentManager::getInstance()->getNumModalComponents() > 0 || card.shownSlot() != 0)
        return std::nullopt;
    int inUse = 0;
    for (const auto& band : shown.bands)
        inUse += band.inUse ? 1 : 0;
    if (inUse == numBandSlots)
        return std::nullopt;
    if (pointer)
    {
        if (slotAt (*pointer) != 0 || dynamicRangeHandleAt (*pointer) != 0 || areaUnderPointer() != 0)
            return std::nullopt;
        return display::ghostBell (geometry(), *pointer);
    }
    if (inUse == 0)
        return display::restingGhost (geometry());
    return std::nullopt;
}

void EqDisplay::parentHierarchyChanged()
{
    auto& layer = staple::overlayLayerFor (*this);
    if (&layer != this && card.getParentComponent() != &layer)
        layer.addChildComponent (card);
}

void EqDisplay::showCard (int slot)
{
    // Where the Band is now, whatever moved it.
    const auto band = heardSettings().bands[static_cast<size_t> (slot - 1)];
    auto* layer = card.getParentComponent();
    if (layer == nullptr)
        return;
    card.show (slot, layer->getLocalPoint (this, handleOf (band)), layer->getLocalArea (this, getLocalBounds()));
}

bool EqDisplay::isPressed() const { return dragging || marquee || rangeDragSlot != 0 || pressedOnEmpty || grabFrequency; }

void EqDisplay::pressedInEditor (const juce::Component* pressed)
{
    if (card.shownSlot() != 0 && ! card.contains (pressed))
        hideCard();
}

void EqDisplay::hideCard()
{
    card.hide();
    restingSlot = 0;
    cardLeftSince.reset();
}

void EqDisplay::updateCard()
{
    const auto now = juce::Time::getMillisecondCounter();
    if (const int slot = card.shownSlot(); slot != 0)
    {
        // Deleted, or taken out of use from anywhere: gone at once. Otherwise it follows its Band.
        if (! editing.band (slot).inUse)
        {
            hideCard();
            return;
        }
        showCard (slot);
        if (card.isHeld() || card.isPointerOver() || (pointer && slotAt (*pointer) == slot))
            cardLeftSince.reset();
        else if (! cardLeftSince)
            cardLeftSince = now;
        else if (now - *cardLeftSince >= static_cast<juce::uint32> (staple::tokens::motion::hoverFadeMs))
            hideCard();
        return;
    }
    if (restingSlot != 0 && ! isPressed() && now - restingSince >= static_cast<juce::uint32> (staple::tokens::hoverCard::restMs))
        showCard (std::exchange (restingSlot, 0));
}

void EqDisplay::mouseMove (const juce::MouseEvent& e)
{
    wake(); // the hover and ghost fades, and the rest, start on the next frame
    // The pointer resting on a handle shows its card; moving on or off starts the rest afresh.
    if (const int handle = slotAt (e.position); handle != restingSlot || pointer != e.position)
    {
        restingSlot = handle;
        restingSince = juce::Time::getMillisecondCounter();
    }
    pointer = e.position;
    // While a card is up, another handle's replaces it at once.
    if (card.shownSlot() != 0 && restingSlot != 0 && restingSlot != card.shownSlot())
        showCard (std::exchange (restingSlot, 0));
    if (ghost() || ghostFade > 0.0f)
        repaint();
    // A handle, or else a Band's filled curve.
    hoveredSlot = slotAt (e.position);
    if (hoveredSlot == 0)
        hoveredSlot = bandAreaAt (e.position);
}

void EqDisplay::mouseExit (const juce::MouseEvent&)
{
    wake();
    hoveredSlot = 0;
    restingSlot = 0;
    pointer.reset();
    repaint();
}

display::DisplayGeometry EqDisplay::geometry() const
{
    return { .width = getWidth(), .height = getHeight(), .rangeDb = processor.displayRangeDb() };
}

float EqDisplay::xOf (double frequency) const { return geometry().xOf (frequency); }
double EqDisplay::frequencyAt (float x) const { return geometry().frequencyAt (x); }
float EqDisplay::yOf (double db) const { return geometry().yOf (db); }
double EqDisplay::dbAt (float y) const { return geometry().dbAt (y); }
juce::Point<float> EqDisplay::handleOf (const BandSettings& band) const { return display::handleOf (geometry(), band); }

double EqDisplay::drawnGain (int slot, const BandSettings& band) const
{
    return isDynamic (band) && band.inUse && ! band.dynamicsBypass ? processor.liveGainDb (slot) : band.gain;
}

int EqDisplay::slotAt (juce::Point<float> position) const
{
    // A selected handle wins where handles overlap, as it is drawn on top, then the highest slot. Each
    // reaches as far as it is drawn, and at least 9 px.
    namespace handle = staple::tokens::handle;
    for (const bool onTop : { true, false })
        for (int slot = numBandSlots; slot >= 1; --slot)
        {
            const auto& band = shown.bands[static_cast<size_t> (slot - 1)];
            const bool isSelected = selected.contains (slot);
            const float reach = std::max (handle::hitRadius, (isSelected ? handle::selectedDiameter : handle::diameter) / 2.0f);
            if (band.inUse && isSelected == onTop && handleOf (band).getDistanceFrom (position) <= reach)
                return slot;
        }
    return 0;
}

void EqDisplay::select (std::set<int> slots)
{
    selected = std::move (slots);
    // The Band panel rebuilds itself and lets go of its Solo when told, so it hears only of a change
    // of the Band it shows, not of every mouse move of a marquee.
    const int shown = selected.empty() ? 0 : *selected.rbegin();
    if (std::exchange (panelSlot, shown) != shown && onSelectionChanged)
        onSelectionChanged (shown);
    // The selected Band shows its Dynamic Range Handle.
    placeHandles();
    repaint();
}

display::DisplayFrame EqDisplay::frame() const
{
    display::DisplayFrame result { .bands = shown,
                                   .selected = selected,
                                   .soloedSlot = soloedSlot,
                                   .dragging = dragging,
                                   .marquee = marquee,
                                   .allInUseMessage = allInUseMessageUntil != 0,
                                   // Before the host has prepared the plugin, the curves are drawn as at assumedSampleRate.
                                   .sampleRate = sampleRateOrAssumed (processor),
                                   .mono = ! processor.isStereoPlacementAvailable(),
                                   .hover = hoverFades,
                                   .globalBypass = globalBypassFade };
    for (int slot = 1; slot <= numBandSlots; ++slot)
        result.drawnGains[static_cast<size_t> (slot - 1)] = drawnGain (slot, shown.bands[static_cast<size_t> (slot - 1)]);
    return result;
}

int EqDisplay::bandAreaAt (juce::Point<float> position) const
{
    return display::bandAreaAt (geometry(), frame(), position);
}

int EqDisplay::areaUnderPointer() const
{
    jassert (pointer);
    // Brought up to date first, so its generation stands for the curves as they are now.
    curves.update (geometry(), frame());
    if (! pointerArea || pointerArea->pointer != *pointer || pointerArea->generation != curves.generation())
        pointerArea = PointerArea { *pointer, curves.generation(), bandAreaAt (*pointer) };
    return pointerArea->slot;
}

const display::EdgeFadeOverlay& EqDisplay::edgeFadeAt (float scale)
{
    const auto* window = getParentComponent();
    // The window's background is painted over its content's bounds, which this is a child of.
    jassert (window == nullptr || (window->getPosition().isOrigin() && dynamic_cast<const juce::AudioProcessorEditor*> (window->getParentComponent()) != nullptr));
    const auto windowBounds = window != nullptr ? window->getLocalBounds() : getLocalBounds();
    const EdgeFadeFor wanted { getBounds(), windowBounds, scale };
    if (edgeFadeFor != wanted)
    {
        edgeFadeFor = wanted;
        namespace layout = staple::tokens::layout;
        const display::EdgeFades fades { .top = layout::fadeTop, .bottom = layout::fadeBottom, .left = layout::fadeLeft, .right = layout::fadeRight };
        edgeFade = display::edgeFadeOverlay (geometry(), fades, scale, [&] (juce::Graphics& g) {
            g.addTransform (juce::AffineTransform::translation (-getPosition().toFloat()));
            staple::paintWindowBackground (g, windowBounds.toFloat());
        });
    }
    return edgeFade;
}

void EqDisplay::paint (juce::Graphics& g)
{
    const auto shape = geometry();
    const auto frame = this->frame();
    // The grid stays drawn as lines: a few dozen rectangles, which cost less than drawing an image of
    // the display's size over it (docs/performance.md, "Paint time").
    display::paintGrid (g, shape);
    display::paintAnalyzer (g, shape, { .settings = analyzer, .preEq = preEq, .postEq = postEq, .sidechain = sidechain, .held = held });
    curves.update (shape, frame);
    curves.paint (g, frame);
    const auto shownGhost = ghostFade > 0.0f ? ghost() : std::nullopt;
    if (shownGhost)
        display::paintGhostCurve (g, shape, *shownGhost, frame.sampleRate, ghostFade);
    // The handles, the labels and the ghost's line, glow and readout go over the edge fades, unfaded.
    display::paintEdgeFades (g, edgeFadeAt (g.getInternalContext().getPhysicalPixelScaleFactor()));
    // Where the display starts in the window, whose top left is on a whole device pixel: the cached
    // layers draw from their images only where this is one too.
    const auto origin = getPosition().toFloat();
    gridLabelImages.paint (g, origin, shownGhost ? display::fadedForGhost (display::gridLabels (shape), shape, *shownGhost) : display::gridLabels (shape));
    analyzerLabelImages.paint (g, origin, display::analyzerScaleLabels (shape, analyzer));
    if (shownGhost)
        display::paintGhostMarker (g, shape, *shownGhost, ghostFade);
    display::paintHandles (g, shape, frame, handleShadows, origin);
}

void EqDisplay::mouseDown (const juce::MouseEvent& e)
{
    wake(); // a held handle's Solo waits from here
    // Any press here hides the card; a press on a handle then selects and drags it.
    hideCard();
    // Right-click, or Ctrl-click on macOS: never a Solo, a drag or a marquee.
    if (e.mods.isPopupMenu())
    {
        if (! dragging && ! marquee)
            showMenu (e);
        return;
    }
    if (! e.mods.isLeftButtonDown())
        return;
    grabKeyboardFocus();
    dragStart = e.position;
    const bool adding = e.mods.isShiftDown() || e.mods.isCommandDown();
    const int slot = slotAt (e.position);
    if (const int handleSlot = slot == 0 ? dynamicRangeHandleAt (e.position) : 0; handleSlot != 0)
    {
        // A Dynamic Range Handle: never a Band drag, a marquee or a Solo.
        if (selected != std::set<int> { handleSlot })
            select ({ handleSlot });
        const auto& band = shown.bands[static_cast<size_t> (handleSlot - 1)];
        rangeDragSlot = handleSlot;
        rangeDragStartEnd = band.gain + band.dynamicRange;
        editing.beginDynamicRangeDrag (handleSlot);
        return;
    }
    if (slot == 0 && ! adding)
    {
        // Spectrum Grab: pressing on the spectrum, near its drawn line, grabs the peak there once the
        // mouse moves.
        if (const auto* spectrum = spectrumToGrab(); spectrum != nullptr && std::abs (spectrumYAt (*spectrum, e.position.x) - e.position.y) <= 12.0f)
        {
            grabFrequency = spectrum->peakNear (frequencyAt (e.position.x));
            return;
        }
    }
    if (slot == 0)
    {
        pressedOnEmpty = true;
        pressAdding = adding;
        return;
    }

    if (adding)
    {
        // Shift or Cmd toggles the Band; one added can be dragged with the rest at once.
        auto toggled = selected;
        if (! toggled.erase (slot))
            toggled.insert (slot);
        select (toggled);
        if (! selected.contains (slot))
            return;
    }
    else if (! selected.contains (slot))
    {
        select ({ slot });
    }
    if (! adding)
    {
        heldSlot = slot;
        heldSince = juce::Time::getMillisecondCounter();
    }
    editing.beginDrag (std::vector<int> (selected.begin(), selected.end()));
    dragging = true;
}

void EqDisplay::mouseDrag (const juce::MouseEvent& e)
{
    if (rangeDragSlot != 0)
    {
        // The range's end follows the mouse from where it was.
        editing.dragDynamicRangeTo (rangeDragStartEnd + dbAt (e.position.y) - dbAt (dragStart.y));
        shown = heardSettings();
        placeHandles();
        repaint();
        return;
    }
    // Moving before the hold Solos makes it a drag; once Soloed, the Band can be dragged while heard.
    if (heldSlot != 0 && e.getDistanceFromDragStart() > dragThreshold)
        heldSlot = 0;
    if (grabFrequency && e.getDistanceFromDragStart() > dragThreshold)
    {
        if (const auto grabbed = editing.grab (*grabFrequency))
        {
            select ({ *grabbed });
            dragging = grabbing = true;
        }
        else
        {
            allInUseMessageUntil = juce::Time::getMillisecondCounter() + 2500;
        }
        grabFrequency.reset();
    }
    if (pressedOnEmpty && ! marquee && e.getDistanceFromDragStart() > dragThreshold)
    {
        selectedBeforeMarquee = pressAdding ? selected : std::set<int> {};
        marquee = juce::Rectangle<float> (dragStart, dragStart);
    }
    if (marquee)
    {
        marquee = juce::Rectangle<float> (dragStart, e.position);
        auto inside = selectedBeforeMarquee;
        for (int slot = 1; slot <= numBandSlots; ++slot)
        {
            const auto& band = shown.bands[static_cast<size_t> (slot - 1)];
            if (band.inUse && marquee->contains (handleOf (band)))
                inside.insert (slot);
        }
        select (inside);
        return;
    }
    if (! dragging)
        return;
    // A grabbed Band stays on its peak: the drag sets its Gain.
    const double frequencyRatio = grabbing ? 1.0 : frequencyAt (e.position.x) / frequencyAt (dragStart.x);
    editing.dragBy (frequencyRatio, dbAt (e.position.y) - dbAt (dragStart.y));
    shown = heardSettings();
    repaint();
}

void EqDisplay::mouseUp (const juce::MouseEvent&)
{
    if (std::exchange (rangeDragSlot, 0) != 0)
        editing.endDynamicRangeDrag();
    if (std::exchange (pressedOnEmpty, false) && ! marquee)
    {
        // A click: inside a Band's filled curve selects it (Shift or Cmd toggles it), on empty space
        // clears the selection.
        const int slot = bandAreaAt (dragStart);
        auto toggled = pressAdding ? selected : std::set<int> {};
        if (slot != 0 && ! toggled.erase (slot))
            toggled.insert (slot);
        select (toggled);
    }
    if (dragging)
    {
        // The drag's Gain offset follows the mouse under the range it began with, so the range zooms
        // only now.
        editing.endDrag();
        processor.fitDisplayRangeToHeardGains();
    }
    dragging = grabbing = false;
    heldSlot = 0;
    releaseSolo();
    grabFrequency.reset();
    marquee.reset();
    repaint();
}

void EqDisplay::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() || slotAt (e.position) != 0)
        return;
    if (const int handleSlot = dynamicRangeHandleAt (e.position); handleSlot != 0)
    {
        editing.setDynamicRange (handleSlot, 0.0);
        shown = heardSettings();
        placeHandles();
        repaint();
        return;
    }
    if (const auto slot = editing.add (frequencyAt (e.position.x), dbAt (e.position.y)))
    {
        shown = heardSettings();
        select ({ *slot });
        return;
    }
    allInUseMessageUntil = juce::Time::getMillisecondCounter() + 2500;
    repaint();
}

void EqDisplay::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    // The Band under the mouse, or else the selected ones.
    std::set<int> targets;
    if (const int slot = slotAt (e.position); slot != 0)
        targets = { slot };
    else
        targets = selected;
    const double factor = std::pow (2.0, static_cast<double> (wheel.deltaY) * (wheel.isReversed ? -1.0 : 1.0));
    editing.scaleQ ({ targets.begin(), targets.end() }, factor);
    shown = heardSettings();
    repaint();
}

void EqDisplay::showMenu (const juce::MouseEvent& e)
{
    grabKeyboardFocus();
    eq1::showMenu (rightClickAt (e.position), *this, juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
}

juce::PopupMenu EqDisplay::rightClickAt (juce::Point<float> position)
{
    const int slot = slotAt (position);
    if (slot != 0 && ! selected.contains (slot))
        select ({ slot });
    const juce::Component::SafePointer<EqDisplay> display (this);
    const BandMenu menu { editing,
                          slot == 0 ? std::vector<int> {} : std::vector<int> (selected.begin(), selected.end()),
                          processor.isStereoPlacementAvailable(),
                          [display] {
                              if (display != nullptr)
                                  display->deleteSelection();
                          },
                          [display] {
                              if (display != nullptr)
                                  display->selectAll();
                          },
                          [display] (std::vector<int> slots) {
                              if (display != nullptr)
                                  display->select ({ slots.begin(), slots.end() });
                          },
                          juce::SystemClipboard::getTextFromClipboard(),
                          [] (const juce::String& text) { juce::SystemClipboard::copyTextToClipboard (text); } };
    return menu.build();
}

void EqDisplay::selectAll()
{
    std::set<int> inUse;
    for (int slot = 1; slot <= numBandSlots; ++slot)
        if (editing.band (slot).inUse)
            inUse.insert (slot);
    select (inUse);
}

void EqDisplay::copySelection()
{
    juce::SystemClipboard::copyTextToClipboard (copiedText (editing, { selected.begin(), selected.end() }));
}

bool EqDisplay::paste()
{
    const auto bands = clipboardBands (juce::SystemClipboard::getTextFromClipboard());
    if (bands.empty())
        return false;
    // With no free Band Slot nothing is pasted, but the key is still eq1's, not the host's.
    const auto pasted = editing.paste (bands);
    if (! pasted.empty())
    {
        select ({ pasted.begin(), pasted.end() });
        shown = heardSettings();
    }
    return true;
}

void EqDisplay::deleteSelection()
{
    editing.deleteBands ({ selected.begin(), selected.end() });
    select ({});
    shown = heardSettings();
    placeHandles();
}

void EqDisplay::nudgeSelection (double semitones, double heardDb)
{
    if (! nudging)
    {
        processor.editHistory().beginTransaction();
        nudging = true;
    }
    editing.nudge ({ selected.begin(), selected.end() }, semitones, heardDb);
    shown = heardSettings();
    placeHandles();
    repaint();
}

void EqDisplay::endHeldNudge()
{
    if (! std::exchange (nudging, false))
        return;
    processor.editHistory().endTransaction();
    // As after a drag, a Gain moved beyond the Display Range zooms it out.
    processor.fitDisplayRangeToHeardGains();
}

bool EqDisplay::keyStateChanged (bool isKeyDown)
{
    if (! isKeyDown)
        endHeldNudge();
    return false;
}

void EqDisplay::focusLost (FocusChangeType)
{
    endHeldNudge();
}

bool EqDisplay::keyPressed (const juce::KeyPress& key)
{
    if ((key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey) && ! selected.empty())
    {
        // A Band with focus hands it to the next Band in Tab's order that is left, else the one before,
        // else the display.
        const int focused = focusedSlot();
        BandHandle* next = nullptr;
        if (focused != 0)
        {
            std::vector<BandHandle*> order;
            for (auto& handle : handles)
                if (handle->isVisible() && (handle->slot == focused || ! selected.contains (handle->slot)))
                    order.push_back (handle.get());
            std::stable_sort (order.begin(), order.end(), [] (auto* a, auto* b) { return a->getExplicitFocusOrder() < b->getExplicitFocusOrder(); });
            const auto at = std::find_if (order.begin(), order.end(), [focused] (auto* h) { return h->slot == focused; });
            if (std::next (at) != order.end())
                next = *std::next (at);
            else if (at != order.begin())
                next = *std::prev (at);
        }
        deleteSelection();
        if (next != nullptr)
            next->grabKeyboardFocus();
        else if (focused != 0)
            grabKeyboardFocus();
        return true;
    }
    const auto mods = key.getModifiers();
    const int code = key.getKeyCode();
    const bool horizontal = code == juce::KeyPress::leftKey || code == juce::KeyPress::rightKey;
    const bool vertical = code == juce::KeyPress::upKey || code == juce::KeyPress::downKey;
    if ((horizontal || vertical) && ! selected.empty()
        && (mods.getRawFlags() & ~juce::ModifierKeys::shiftModifier & juce::ModifierKeys::allKeyboardModifiers) == 0)
    {
        staple::LookAndFeel::keyUsed (*this);
        const double sign = code == juce::KeyPress::rightKey || code == juce::KeyPress::upKey ? 1.0 : -1.0;
        const bool fine = mods.isShiftDown();
        if (horizontal)
            nudgeSelection (sign * (fine ? 0.1 : 1.0), 0.0);
        else
            nudgeSelection (0.0, sign * (fine ? 0.05 : 0.5));
        return true;
    }
    if (key == juce::KeyPress ('a', juce::ModifierKeys::commandModifier, 0))
    {
        selectAll();
        return true;
    }
    const bool cut = key == juce::KeyPress ('x', juce::ModifierKeys::commandModifier, 0);
    if ((cut || key == juce::KeyPress ('c', juce::ModifierKeys::commandModifier, 0)) && ! selected.empty())
    {
        copySelection();
        if (cut)
            deleteSelection();
        return true;
    }
    if (key == juce::KeyPress ('v', juce::ModifierKeys::commandModifier, 0))
        return paste();
    return false;
}

} // namespace eq1
