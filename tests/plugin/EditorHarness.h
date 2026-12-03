#pragma once

#include "EqDisplay.h"
#include "PluginProcessor.h"
#include "display/DisplayGeometry.h"
#include "plugkit/ui/EditorTick.h"
#include "plugkit/ui/staple/TipWatchdog.h"
#include "plugkit/ui/staple/controls/Tween.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace eq1
{
using plugkit::ui::EditorTick;
} // namespace eq1

namespace harness
{

// The first child of parent, at any depth, that is a T and passes test.
template <typename T>
T* findChild (juce::Component& parent, std::function<bool (T&)> test = [] (T&) { return true; })
{
    for (auto* child : parent.getChildren())
    {
        if (auto* found = dynamic_cast<T*> (child); found != nullptr && test (*found))
            return found;
        if (auto* found = findChild<T> (*child, test))
            return found;
    }
    return nullptr;
}

// The folder EQ1_SCREENS names, where renders for checking by hand against the prototype go
// (scripts/check.sh screens <dir> runs every hidden [.screens] test with it); empty when unset. The one
// place a test reads an EQ1_ environment variable.
inline juce::String snapshotFolder() { return juce::SystemStats::getEnvironmentVariable ("EQ1_SCREENS", {}); }

// Writes image as <name>.png into the snapshot folder, if one is set.
inline void writeSnapshot (const juce::Image& image, const juce::String& name)
{
    const auto folder = snapshotFolder();
    if (folder.isEmpty())
        return;
    REQUIRE (image.isValid());
    const auto file = juce::File (folder).getChildFile (name + ".png");
    file.getParentDirectory().createDirectory();
    file.deleteFile();
    juce::FileOutputStream stream (file);
    REQUIRE (stream.openedOk());
    CHECK (juce::PNGImageFormat().writeImageToStream (image, stream));
}

// Renders area of component (all of it when empty) at scale and writes it as name (above); renders
// nothing when no snapshot folder is set.
inline void writeSnapshot (juce::Component& component, const juce::String& name, juce::Rectangle<int> area = {}, float scale = 2.0f)
{
    if (snapshotFolder().isEmpty())
        return;
    writeSnapshot (component.createComponentSnapshot (area.isEmpty() ? component.getLocalBounds() : area, true, scale), name);
}

// A width x height image that paint draws on, ready to read: a software image (or one of type) whose
// Graphics is gone before it's returned. A GPU-backed image (Direct2D on Windows) holds its drawing
// until its context ends, so a pixel read while the Graphics is open sees nothing there, on Windows
// only. The one place a test opens a Graphics on an image.
template <typename Paint>
juce::Image paintImage (int width, int height, Paint&& paint, const juce::ImageType& type = juce::SoftwareImageType())
{
    juce::Image image (juce::Image::ARGB, width, height, true, type);
    {
        juce::Graphics g (image);
        paint (g);
    }
    return image;
}

// A mouse event on target at position, in its own pixels, with mods held: pressed at downAt
// (position unless given), and the clicks-th click.
inline juce::MouseEvent mouseEvent (juce::Component& target, juce::Point<float> position, juce::ModifierKeys mods = {},
                                    std::optional<juce::Point<float>> downAt = std::nullopt, int clicks = 1)
{
    const auto now = juce::Time::getCurrentTime();
    const auto pressedAt = downAt.value_or (position);
    return { juce::Desktop::getInstance().getMainMouseSource(),
             position,
             mods,
             juce::MouseInputSource::defaultPressure,
             juce::MouseInputSource::defaultOrientation,
             juce::MouseInputSource::defaultRotation,
             juce::MouseInputSource::defaultTiltX,
             juce::MouseInputSource::defaultTiltY,
             &target,
             &target,
             now,
             pressedAt,
             now,
             clicks,
             position != pressedAt };
}

// One notch of a mouse wheel turned down.
inline juce::MouseWheelDetails wheelTurn()
{
    juce::MouseWheelDetails wheel {};
    wheel.deltaY = 0.1f;
    return wheel;
}

// The key with Shift held.
inline juce::KeyPress withShift (juce::KeyPress key) { return { key.getKeyCode(), juce::ModifierKeys::shiftModifier, 0 }; }

// The menu item with this text, at any depth: its action, as a pick from the open menu runs it.
inline std::function<void()> actionOf (const juce::PopupMenu& menu, const juce::String& text)
{
    for (juce::PopupMenu::MenuItemIterator it (menu, true); it.next();)
        if (it.getItem().text == text)
            return it.getItem().action;
    return {};
}

// The open popup menu's window (a window of its own, which JUCE names "menu"), or nullptr.
inline juce::Component* openMenu()
{
    auto& desktop = juce::Desktop::getInstance();
    for (int i = desktop.getNumComponents(); --i >= 0;)
        if (auto* window = desktop.getComponent (i); window->getName() == "menu" && window->isVisible())
            return window;
    return nullptr;
}

// A click on opener while the menu it opened is open, as JUCE delivers it in a host: the menu is modal,
// so the press goes to the menu, not to opener, and the menu closes a moment later (JUCE posts the
// close, so that the press can't open it again). A release before that close JUCE drops; one after it,
// as in a slower click, reaches opener: this sends that one.
inline void clickOpenerOfOpenMenu (juce::Component& opener)
{
    REQUIRE (openMenu() != nullptr);
    juce::PopupMenu::dismissAllActiveMenus();
    const auto centre = opener.getLocalBounds().getCentre().toFloat();
    opener.mouseUp (mouseEvent (opener, centre));
}

// A layout with the given main input and output, and Sidechain (disabled unless given).
inline juce::AudioProcessor::BusesLayout layoutOf (const juce::AudioChannelSet& in,
                                                  const juce::AudioChannelSet& out,
                                                  const juce::AudioChannelSet& sidechain = juce::AudioChannelSet::disabled())
{
    juce::AudioProcessor::BusesLayout layout;
    layout.inputBuses.add (in);
    layout.inputBuses.add (sidechain);
    layout.outputBuses.add (out);
    return layout;
}

// Switches the main input and output to channels, with sidechain, and prepares to play at 48 kHz in
// blocks of 512, as a host does.
inline void useLayout (juce::AudioProcessor& processor,
                       const juce::AudioChannelSet& channels,
                       const juce::AudioChannelSet& sidechain = juce::AudioChannelSet::disabled())
{
    REQUIRE (processor.setBusesLayout (layoutOf (channels, channels, sidechain)));
    processor.prepareToPlay (48000.0, 512);
}

// Lets JUCE's timers run for milliseconds: until a timer started now with that interval has fired.
// JUCE fires timers in the order they fall due, so every timer due sooner has fired by then, however
// late a busy machine's timer thread runs them (giving up after 10 s). Tests wait with this, never a
// loop of their own: a wall-clock wait ends before the timers run on a loaded CI runner. It doesn't
// see an animation through, though: a repeating timer (a Tween's 60 Hz frames) fires once for all
// the frames a stalled timer thread missed, so a 180 ms pop-in can still be halfway in after
// settle (300). Waits on an animation's end go through settleAnimations or settleUntil (below).
inline void settle (int milliseconds = 60)
{
    struct Probe final : juce::Timer
    {
        bool fired = false;
        void timerCallback() override
        {
            fired = true;
            stopTimer();
        }
    } probe;
    probe.startTimer (milliseconds);
    const auto giveUp = juce::Time::getMillisecondCounter() + static_cast<juce::uint32> (milliseconds + 10000);
    while (! probe.fired && juce::Time::getMillisecondCounter() < giveUp)
    {
        juce::Timer::callPendingTimersSynchronously();
        juce::Thread::sleep (5);
    }
}

// Lets JUCE's timers run until done() is true, giving up after 10 s; returns done(). What a test
// checks once an animation or a run of timer callbacks has ended (a popover popped in) waits with
// this, not with a fixed settle (ms): the deadline only bounds a real failure, so a slow machine
// doesn't fail the test.
inline bool settleUntil (const std::function<bool()>& done)
{
    const auto giveUp = juce::Time::getMillisecondCounter() + 10000u;
    while (! done() && juce::Time::getMillisecondCounter() < giveUp)
        settle (16);
    return done();
}

// Lets JUCE's timers run for milliseconds (settle), so what they start has started, then until no
// Tween is easing (settleUntil): what a test checks where an animation ends (a popover popped in, the
// Band panel faded or slid open, an A/B switch's letters) waits with this.
inline void settleAnimations (int milliseconds = 60)
{
    settle (milliseconds);
    if (! settleUntil ([] { return staple::Tween::numberEasing() == 0; }))
        FAIL ("settleAnimations gave up after 10 s with " << staple::Tween::numberEasing()
                                                         << " animation(s) still easing");
}

// Counts the times a component is shown and hidden while this lives. A check that something stays shown or hidden
// through a wait counts what happened across it, so a hide and show again (or a show and hide again) in the middle
// fails it, as a look at the wait's end alone would miss.
struct VisibilityChanges final : juce::ComponentListener
{
    explicit VisibilityChanges (juce::Component& c) : component (c) { component.addComponentListener (this); }
    ~VisibilityChanges() override { component.removeComponentListener (this); }
    VisibilityChanges (const VisibilityChanges&) = delete;
    VisibilityChanges& operator= (const VisibilityChanges&) = delete;

    void componentVisibilityChanged (juce::Component& c) override { ++(c.isVisible() ? shows : hides); }

    juce::Component& component;
    int shows = 0, hides = 0;
};

// Counts the repaints asked of a component, standing in for its drawing (it draws nothing, children
// included). Installed with countRepaintsOf, through setCachedComponentImage, which owns it: a test that
// renders the component afterwards takes it off first (setCachedComponentImage (nullptr)). JUCE asks a
// component's cached image before anything else about a repaint, so every repaint() is counted, whether
// or not a window would paint it.
struct RepaintCounter final : juce::CachedComponentImage
{
    int count = 0;
    void paint (juce::Graphics&) override {}
    bool invalidateAll() override { return ++count > 0; }
    bool invalidate (const juce::Rectangle<int>&) override { return ++count > 0; }
    void releaseResources() override {}
};

// Counts component's repaints from now on (RepaintCounter), not the one installing the counter asks
// for; component owns the counter.
inline RepaintCounter& countRepaintsOf (juce::Component& component)
{
    auto* counter = new RepaintCounter();
    component.setCachedComponentImage (counter);
    counter->count = 0;
    return *counter;
}

// Checks that component, just opened, is drawn at the start of its pop-in (staple::popInTransform):
// smaller than endsAt, where it ends up in its parent's coordinates, about the same centre, 3 px lower.
inline void checkPopInStart (const juce::Component& component, juce::Rectangle<float> endsAt)
{
    using Catch::Matchers::WithinAbs;
    REQUIRE (component.isTransformed());
    const auto drawn = endsAt.transformedBy (component.getTransform());
    CHECK (drawn.getWidth() < endsAt.getWidth());
    CHECK_THAT (drawn.getCentreX(), WithinAbs (endsAt.getCentreX(), 1.0e-3));
    CHECK_THAT (drawn.getCentreY(), WithinAbs (endsAt.getCentreY() + 3.0f, 1.0e-3));
}

// A window's peer the OS never sees: its hit-test is its bounds, so a pointer event lands where the test puts it
// whatever else is on screen. A real window's peer asks the OS which window is frontmost at the point, and a test's
// window is behind the terminal's. It never paints, and has focus. A test stands in for the OS with visible (false:
// the host hid the window itself, which JUCE doesn't hear of) and covered (where another window is over it).
struct FakePeer final : juce::ComponentPeer
{
    FakePeer (juce::Component& c, int flags) : ComponentPeer (c, flags), bounds (c.getBounds()) {}

    void* getNativeHandle() const override { return nullptr; }
    void setVisible (bool v) override { visible = v; }
    void setTitle (const juce::String&) override {}
    void setBounds (const juce::Rectangle<int>& b, bool) override { bounds = b; }
    juce::Rectangle<int> getBounds() const override { return bounds; }
    juce::Point<float> localToGlobal (juce::Point<float> p) override { return p + bounds.getPosition().toFloat(); }
    juce::Point<float> globalToLocal (juce::Point<float> p) override { return p - bounds.getPosition().toFloat(); }
    using ComponentPeer::globalToLocal;
    using ComponentPeer::localToGlobal;
    void setMinimised (bool m) override { minimised = m; }
    bool isMinimised() const override { return minimised; }
    bool isShowing() const override { return visible && ! minimised; }
    void setFullScreen (bool) override {}
    bool isFullScreen() const override { return false; }
    void setIcon (const juce::Image&) override {}
    bool contains (juce::Point<int> p, bool) const override
    {
        return isShowing() && bounds.withZeroOrigin().contains (p) && ! covered.contains (p);
    }
    OptionalBorderSize getFrameSizeIfPresent() const override { return {}; }
    juce::BorderSize<int> getFrameSize() const override { return {}; }
    bool setAlwaysOnTop (bool) override { return true; }
    void toFront (bool) override {}
    void toBehind (ComponentPeer*) override {}
    bool isFocused() const override { return true; }
    void grabFocus() override {}
    void repaint (const juce::Rectangle<int>&) override {}
    void performAnyPendingRepaintsNow() override {}
    void setAlpha (float) override {}
    juce::StringArray getAvailableRenderingEngines() override { return {}; }
    void textInputRequired (juce::Point<int>, juce::TextInputTarget&) override {}

    juce::Rectangle<int> bounds;
    // The part of the window another window is over, in the window's coordinates.
    juce::Rectangle<int> covered;
    bool visible = false, minimised = false;
};

// The host's window holding content (an editor), as a plugin wrapper's window does, on a FakePeer. A test puts the
// pointer on it as the OS does, through the window's peer, so JUCE's MouseInputSource decides which component is
// under the pointer and sends the enters and exits, rather than the test calling a control's handlers.
struct HostWindow final : juce::Component
{
    explicit HostWindow (juce::Component& content)
    {
        setBounds (content.getBounds().withPosition (80, 80));
        addAndMakeVisible (content);
        addToDesktop (0);
        setVisible (true);
    }

    ~HostWindow() override
    {
        removeFromDesktop();
        removeAllChildren();
    }

    HostWindow (const HostWindow&) = delete;
    HostWindow& operator= (const HostWindow&) = delete;

    juce::ComponentPeer* createNewPeer (int flags, void*) override { return new FakePeer (*this, flags); }

    // The pointer at at, in c's coordinates: a move, or a drag while mods hold a button.
    void pointerAt (juce::Component& c, juce::Point<float> at, juce::ModifierKeys mods = {})
    {
        pointerAtWindow (getLocalPoint (&c, at), mods);
    }

    // The pointer at at, in the window's coordinates, which may be outside it.
    void pointerAtWindow (juce::Point<float> at, juce::ModifierKeys mods = {})
    {
        sent (at, mods);
        getPeer()->handleMouseEvent (juce::MouseInputSource::InputSourceType::mouse, at, mods, juce::MouseInputSource::defaultPressure,
                                     juce::MouseInputSource::defaultOrientation, juce::Time::currentTimeMillis());
    }

    // The left button pressed at at, in c's coordinates, and held while this lives (dragTo moves it so); released where
    // the pointer last was when it goes, so a failed check can't leave JUCE's button down for the tests after.
    class ButtonHeld
    {
    public:
        ButtonHeld (HostWindow& w, juce::Component& c, juce::Point<float> at) : window (w) { dragTo (c, at); }
        ~ButtonHeld() { window.pointerAtWindow (window.lastPointer); }
        ButtonHeld (const ButtonHeld&) = delete;
        ButtonHeld& operator= (const ButtonHeld&) = delete;

        void dragTo (juce::Component& c, juce::Point<float> at) { window.pointerAt (c, at, juce::ModifierKeys::leftButtonModifier); }

    private:
        HostWindow& window;
    };

    // A wheel turn with the pointer at at, in c's coordinates.
    void wheelAt (juce::Component& c, juce::Point<float> at)
    {
        sent (getLocalPoint (&c, at), {});
        getPeer()->handleMouseWheel (juce::MouseInputSource::InputSourceType::mouse, lastPointer, juce::Time::currentTimeMillis(), wheelTurn());
    }

    // The pointer again where it last was, as JUCE's fake move after a component is shown, hidden or moved sends it:
    // that one comes through the message loop, which the harness doesn't run.
    void pointerAgain() { pointerAtWindow (lastPointer, lastMods); }

    // The pointer moved to at, in c's coordinates, as the OS has it, with no event: as when another window over this
    // one takes the pointer's events. A tip's watchdog (staple::TipWatchdog) reads the pointer from here, where every
    // other call above puts it too, rather than from the machine's real mouse.
    void pointerUnseen (juce::Component& c, juce::Point<float> at) { osPointer = getLocalPoint (&c, at); }

    // How the OS can have the pointer leave a control without sending the window an event.
    enum class UnseenExit
    {
        offTheControl,     // another window over this one took the pointer's events as it moved
        overAnotherWindow, // another window came over the control, under the pointer
        windowHidden,      // the host hid the window itself
    };

    static const char* describe (UnseenExit how)
    {
        switch (how)
        {
            case UnseenExit::offTheControl: return "off the control";
            case UnseenExit::overAnotherWindow: return "over another window";
            case UnseenExit::windowHidden: return "in a window the host hid";
        }
        return "";
    }

    // The pointer, on control, leaves it as how says, with no event: moved to to (in control's coordinates) unseen,
    // another window over all of control, or the window hidden.
    void pointerLeavesUnseen (UnseenExit how, juce::Component& control, juce::Point<float> to)
    {
        switch (how)
        {
            case UnseenExit::offTheControl: pointerUnseen (control, to); break;
            case UnseenExit::overAnotherWindow: peer().covered = getLocalArea (&control, control.getLocalBounds()); break;
            case UnseenExit::windowHidden: peer().visible = false; break;
        }
    }

    FakePeer& peer() { return dynamic_cast<FakePeer&> (*getPeer()); }

private:
    juce::Point<float> lastPointer;
    juce::ModifierKeys lastMods;
    juce::Point<float> osPointer;
    staple::TipWatchdog::ScopedPointerSource pointerStandIn { [this] { return localPointToGlobal (osPointer); } };

    void sent (juce::Point<float> at, juce::ModifierKeys mods)
    {
        lastPointer = osPointer = at;
        lastMods = mods;
    }
};

// The editor in a window of its own, as a host shows it, so it takes keyboard focus. Keys go through
// the window, to the focused control and up through its parents, as the user's do; the mouse goes
// straight to the EQ display.
struct OpenEditor
{
    juce::ScopedJuceInitialiser_GUI juce;
    eq1::PluginProcessor processor;
    std::unique_ptr<juce::AudioProcessorEditor> editor { processor.createEditor() };
    eq1::EqDisplay& display = *findChild<eq1::EqDisplay> (*editor);

    OpenEditor()
    {
        editor->addToDesktop (0);
        editor->setVisible (true);
    }

    ~OpenEditor()
    {
        juce::PopupMenu::dismissAllActiveMenus();
        editor.reset();
    }

    // The editor's one tick (EditorTick), which its components follow the processor on.
    eq1::EditorTick& editorTick() { return dynamic_cast<eq1::EditorTick::Host&> (*editor).editorTick(); }

    juce::RangedAudioParameter& parameter (const juce::String& id) { return *processor.parameterState().getParameter (id); }
    float value (const juce::String& id) { return processor.parameterState().getRawParameterValue (id)->load(); }
    float value (int slot, const char* control) { return value ("band" + juce::String (slot) + "_" + control); }

    void set (const juce::String& id, float plain) { parameter (id).setValueNotifyingHost (parameter (id).convertTo0to1 (plain)); }
    void set (int slot, const char* control, float plain) { set ("band" + juce::String (slot) + "_" + control, plain); }

    void addBand (int slot, float frequency, float gain, float shape = 0.0f)
    {
        set (slot, "shape", shape);
        set (slot, "frequency", frequency);
        set (slot, "gain", gain);
        set (slot, "in_use", 1.0f);
    }

    // Lets the editor's timers run for milliseconds, so it shows what the parameters hold (harness::settle).
    void settle (int milliseconds = 60) { harness::settle (milliseconds); }
    // Lets them run until done() is true (harness::settleUntil).
    bool settleUntil (const std::function<bool()>& done) { return harness::settleUntil (done); }
    // Lets them run, then until every animation has ended (harness::settleAnimations).
    void settleAnimations (int milliseconds = 60) { harness::settleAnimations (milliseconds); }

    // Where the display draws a Band at frequency with Gain 0: on a log scale from 10 Hz to 30 kHz,
    // halfway down.
    juce::Point<float> at (double frequency) const
    {
        return { static_cast<float> (std::log (frequency / 10.0) / std::log (3000.0) * display.getWidth()),
                 static_cast<float> (display.getHeight()) * 0.5f };
    }

    // Where the display draws a Band at frequency with Heard Gain db, under the Display Range.
    juce::Point<float> at (double frequency, double db) const
    {
        const eq1::display::DisplayGeometry geometry { .width = display.getWidth(), .height = display.getHeight(), .rangeDb = processor.displayRangeDb() };
        return { geometry.xOf (frequency), geometry.yOf (db) };
    }

    // A mouse event on the display (harness::mouseEvent).
    juce::MouseEvent mouseEvent (juce::Point<float> position, juce::ModifierKeys mods, juce::Point<float> downAt)
    {
        return harness::mouseEvent (display, position, mods, downAt);
    }

    // Rests the pointer at position on the display until done() is true, giving up after 3 s: what waits
    // on a rest (the Hover Card's 300 ms) goes through this. JUCE's Desktop timer can send the machine's
    // real mouse to the display meanwhile, which ends the rest, so the pointer is sent again every
    // 100 ms; resting at the same place doesn't restart a rest. Returns done().
    bool restUntil (juce::Point<float> position, const std::function<bool()>& done)
    {
        for (int tries = 0; tries < 30 && ! done(); ++tries)
        {
            display.mouseMove (mouseEvent (position, {}, position));
            settle (100);
        }
        return done();
    }

    // A press at from, a drag to to and a release.
    void drag (juce::Point<float> from, juce::Point<float> to, juce::ModifierKeys mods)
    {
        display.mouseDown (mouseEvent (from, mods, from));
        display.mouseDrag (mouseEvent (to, mods, from));
        display.mouseUp (mouseEvent (to, mods.withoutMouseButtons(), from));
    }

    // A left-click on the display, as on a Band's handle to select it.
    void click (juce::Point<float> position)
    {
        const juce::ModifierKeys left (juce::ModifierKeys::leftButtonModifier);
        display.mouseDown (mouseEvent (position, left, position));
        display.mouseUp (mouseEvent (position, {}, position));
    }

    // Where c is, in the editor's coordinates.
    juce::Rectangle<int> inEditor (juce::Component& c) const { return editor->getLocalArea (&c, c.getLocalBounds()); }

    // The first showing child of the editor that is a T titled title (any T without one).
    template <typename T = juce::Component>
    T& showing (const juce::String& title = {})
    {
        auto found = findAll<T> ([&title] (T& c) { return (title.isEmpty() || c.getTitle() == title) && c.isShowing(); });
        INFO ("Nothing showing is titled " << title);
        REQUIRE_FALSE (found.empty());
        return *found.front();
    }

    // Every child of the editor, at any depth, that is a T and passes test.
    template <typename T>
    std::vector<T*> findAll (std::function<bool (T&)> test = [] (T&) { return true; })
    {
        std::vector<T*> found;
        std::function<void (juce::Component&)> visit = [&] (juce::Component& parent) {
            for (auto* child : parent.getChildren())
            {
                if (auto* t = dynamic_cast<T*> (child); t != nullptr && test (*t))
                    found.push_back (t);
                visit (*child);
            }
        };
        visit (*editor);
        return found;
    }

    // A key pressed and released in the window, as the user types it.
    bool press (const juce::KeyPress& key)
    {
        const bool used = hold (key);
        release();
        return used;
    }
    // A key pressed, or auto-repeated while held, without its release.
    bool hold (const juce::KeyPress& key)
    {
        editor->getPeer()->handleKeyUpOrDown (true);
        return editor->getPeer()->handleKeyPress (key);
    }
    void release() { editor->getPeer()->handleKeyUpOrDown (false); }
};


// Saved sessions, decoded and restored as a host does.

// Restores a session into processor, as a host does: the block as saved, or a state as XML.
inline void restoreState (juce::AudioProcessor& processor, const juce::MemoryBlock& saved)
{
    processor.setStateInformation (saved.getData(), static_cast<int> (saved.getSize()));
}

inline void restoreState (juce::AudioProcessor& processor, const juce::XmlElement& xml)
{
    juce::MemoryBlock saved;
    juce::AudioProcessor::copyXmlToBinary (xml, saved);
    restoreState (processor, saved);
}

// The first host parameter whose value isn't finite and in range, named with its value: its normalised
// value within 0 to 1 and its plain one within the parameter's range. Empty when every one is.
inline juce::String firstParameterOutOfRange (juce::AudioProcessor& processor)
{
    for (auto* p : processor.getParameters())
    {
        auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p);
        if (ranged == nullptr)
            return p->getName (64) + ": not a RangedAudioParameter";
        const float normalised = ranged->getValue();
        if (! std::isfinite (normalised) || normalised < 0.0f || normalised > 1.0f)
            return ranged->getParameterID() + ": normalised " + juce::String (normalised);
        const float plain = ranged->convertFrom0to1 (normalised);
        const auto& range = ranged->getNormalisableRange();
        if (! std::isfinite (plain) || plain < range.start || plain > range.end)
            return ranged->getParameterID() + ": " + juce::String (plain) + " outside " + juce::String (range.start) + " to " + juce::String (range.end);
    }
    return {};
}

// A saved session decoded as setStateInformation reads it. The saved block starts with a binary
// header, so its raw bytes (MemoryBlock::toString) never show the XML.
inline std::unique_ptr<juce::XmlElement> savedXml (const juce::MemoryBlock& saved)
{
    return juce::AudioProcessor::getXmlFromBinary (saved.getData(), static_cast<int> (saved.getSize()));
}

inline juce::ValueTree savedState (const juce::MemoryBlock& saved)
{
    const auto xml = savedXml (saved);
    return xml != nullptr ? juce::ValueTree::fromXml (*xml) : juce::ValueTree();
}

// The session state a processor saves, decoded. A test that also restores the session saves the block
// once with getStateInformation and decodes that instead.
inline juce::MemoryBlock savedBlock (juce::AudioProcessor& processor)
{
    juce::MemoryBlock saved;
    processor.getStateInformation (saved);
    return saved;
}

inline std::unique_ptr<juce::XmlElement> savedXml (juce::AudioProcessor& processor) { return savedXml (savedBlock (processor)); }

inline juce::ValueTree savedState (juce::AudioProcessor& processor) { return savedState (savedBlock (processor)); }

// Every name a setting could be saved under, at any depth: each child's type, each property's name,
// and the value of each "id" property (host parameters are saved as children with an id).
inline juce::StringArray savedNames (const juce::ValueTree& tree)
{
    juce::StringArray names { tree.getType().toString() };
    for (int i = 0; i < tree.getNumProperties(); ++i)
    {
        const auto name = tree.getPropertyName (i);
        names.add (name.toString());
        if (name.toString() == "id")
            names.add (tree.getProperty (name).toString());
    }
    for (const auto& child : tree)
        names.addArray (savedNames (child));
    return names;
}

// The saved names containing word, ignoring case: empty when nothing is saved under it.
inline juce::StringArray savedNamesContaining (const juce::ValueTree& tree, const juce::String& word)
{
    juce::StringArray found;
    for (const auto& name : savedNames (tree))
        if (name.containsIgnoreCase (word))
            found.add (name);
    return found;
}

} // namespace harness
