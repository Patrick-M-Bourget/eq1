// When a Knob Readout (staple::KnobTooltip) goes, with the pointer driven through the editor's window as the OS drives
// it (harness::HostWindow): JUCE's MouseInputSource decides which component is under the pointer and sends the enters
// and exits, so the Readout hears of the pointer only when JUCE tells it, as in a host.

#include "DynamicRangeRing.h"
#include "EditorHarness.h"
#include "plugkit/ui/staple/TipWatchdog.h"
#include "plugkit/ui/staple/controls/Knob.h"
#include "plugkit/ui/staple/controls/KnobTooltip.h"
#include "plugkit/ui/staple/controls/Overlay.h"

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <optional>

using Catch::Matchers::WithinAbs;

namespace
{

// The editor in a host's window, a Bell Band selected so the Band panel shows its Frequency knob, with the label under
// it that the knob's Readout covers, and its Gain knob with the Dynamic Range ring. The panel has a Small Knob beside
// its own, in the same body, without a label, and another at the foot of the layer the Readouts show on, whose Readout
// sits above it: eq1's one Small Knob, the Slope, draws as a button.
struct Hosted : harness::OpenEq1Editor
{
    harness::HostWindow window { *editor };
    staple::Knob small { staple::tokens::knob::small, "Small" }, atFoot { staple::tokens::knob::small, "At Foot" };
    // A ring with its own Readout content that takes no typing, which eq1's one ring, the Dynamic Range, does.
    struct UntypeableLane final : staple::Knob::RingHandler
    {
        void paintRing (juce::Graphics&, staple::Knob&, juce::Point<float>, float, float) override {}
        juce::String ringTitle() override { return "Untypeable"; }
        juce::String ringValue() override { return "+6.0 dB"; }
    } untypeableLane;

    Hosted()
    {
        addBand (1, 1000.0f, 0.0f);
        settle();
        click (at (1000.0));
        settleAnimations (300);
        auto& layer = staple::overlayLayerFor (frequency());
        layer.addAndMakeVisible (small);
        small.setBounds (300, 40, small.getIdealSize(), small.getIdealSize());
        layer.addAndMakeVisible (atFoot);
        // At the layer's foot as far as the window shows it, which may cut the layer short.
        const int foot = std::min (layer.getHeight(), layer.getLocalPoint (&window, juce::Point<int> (0, window.getHeight())).y);
        atFoot.setBounds (300, foot - atFoot.getIdealSize(), atFoot.getIdealSize(), atFoot.getIdealSize());
    }

    ~Hosted()
    {
        for (auto* c : std::initializer_list<juce::Component*> { &small, &atFoot })
            c->getParentComponent()->removeChildComponent (c);
    }

    // The Frequency knob, which the Band panel gives its label, with the Gain knob beside it hidden: a move to the far
    // corner of its Readout crosses Gain's face, which hands the Readout to Gain (one at a time on the layer).
    staple::Knob& labelFrequency()
    {
        auto& knob = frequency();
        REQUIRE (knob.getLabel() != nullptr);
        gain().setVisible (false);
        return knob;
    }

    staple::Knob& frequency() { return knobNamed ("Frequency"); }
    staple::Knob& gain() { return knobNamed ("Gain"); }

    // The Gain knob, which a Bell's Band panel gives the Dynamic Range ring (its 12 px lane at r + 10), whose Readout
    // content is its own and wider than the knob's.
    staple::Knob& ringedGain()
    {
        auto& knob = gain();
        REQUIRE (knob.isOnRing (knob.getFaceCentre().translated (knob.getFaceRadius() + staple::tokens::knob::ringOffset, 0.0f)));
        return knob;
    }

    // The Gain knob with a ring that takes no typing in place of its Dynamic Range ring (untypeableLane).
    staple::Knob& untypeableRingedGain()
    {
        gain().setRing (&untypeableLane);
        return gain();
    }

    // The Gain knob's Dynamic Range ring.
    eq1::DynamicRangeRing& dynamicRange()
    {
        auto found = findAll<eq1::DynamicRangeRing>();
        REQUIRE (found.size() == 1);
        return *found.front();
    }

    staple::Knob& knobNamed (const juce::String& name)
    {
        auto found = findAll<staple::Knob> ([&] (staple::Knob& k) { return k.getName() == name && k.isShowing(); });
        REQUIRE (found.size() == 1);
        return *found.front();
    }

    static juce::Component* underPointer() { return juce::Desktop::getInstance().getMainMouseSource().getComponentUnderMouse(); }

    // The pointer on knob's face, which shows its Readout.
    void hover (staple::Knob& knob)
    {
        window.pointerAt (knob, knob.getFaceCentre());
        REQUIRE (underPointer() == &knob);
        REQUIRE (knob.isTooltipShown());
    }

    // Two clicks at at, in c's coordinates, through the window.
    void doubleClick (juce::Component& c, juce::Point<float> at)
    {
        for (int click = 0; click < 2; ++click)
        {
            window.pointerAt (c, at, juce::ModifierKeys::leftButtonModifier);
            window.pointerAt (c, at);
        }
    }
};

// A point in knob's bounds but off its round face, beside it: in the margin its shadow takes round the face (20 px at a
// regular Knob, 11 px at a Small one), which its hitTest leaves to its parent.
juce::Point<float> marginBeside (staple::Knob& knob)
{
    const auto centre = knob.getFaceCentre();
    const auto margin = static_cast<float> (knob.getWidth()) - (centre.x + knob.getFaceRadius());
    const juce::Point<float> at { centre.x + knob.getFaceRadius() + margin / 2.0f, centre.y };
    REQUIRE (knob.getLocalBounds().toFloat().contains (at));
    REQUIRE_FALSE (knob.hitTest (juce::roundToInt (at.x), juce::roundToInt (at.y)));
    return at;
}

// A rest of the pointer from now: the time it has lasted, and the watchdog's periods it has lasted, counted by a timer
// of its own at TipWatchdog::periodMs. A loaded machine's timer thread runs that timer late just as it runs the
// watchdog's, so it counts the watchdog's checks where a wall clock can't.
struct Rest final : private juce::Timer
{
    Rest() { startTimer (staple::TipWatchdog::periodMs); }
    ~Rest() override { stopTimer(); }

    juce::uint32 elapsedMs() const { return juce::Time::getMillisecondCounter() - startedAt; }
    int periods = 0;

private:
    void timerCallback() override { ++periods; }
    const juce::uint32 startedAt = juce::Time::getMillisecondCounter();
};

// Lets the timers run, the pointer sent again where it is each round, until done() is true (harness::settleUntil).
bool restUntil (harness::HostWindow& window, const std::function<bool()>& done)
{
    return harness::settleUntil ([&] {
        window.pointerAgain();
        return done();
    });
}

// A point right of knob, outside its bounds.
juce::Point<float> rightOf (staple::Knob& knob) { return { static_cast<float> (knob.getWidth()) + 10.0f, knob.getFaceCentre().y }; }

// The unit step at degrees up from level, right, round a face's centre (screen y runs down).
juce::Point<float> direction (float degrees)
{
    return { std::cos (juce::degreesToRadians (degrees)), -std::sin (juce::degreesToRadians (degrees)) };
}

// The radius of a ringed knob's hit area, the outer edge of the band the ring takes presses on: the Gain knob's 12 px
// lane at r + 10 (ringedGain), pressed on a band ringHitWidth wide where that is wider (plugkit #311), derived here once
// from the tokens, as Knob::hitRadius is the knob's own.
float ringOuterRadius (staple::Knob& knob)
{
    return knob.getFaceRadius() + staple::tokens::knob::ringOffset
           + std::max (staple::tokens::knob::ringLane, staple::tokens::knob::ringHitWidth) / 2.0f;
}

// The radius of the middle of a ringed knob's lane.
float ringMiddleRadius (staple::Knob& knob) { return knob.getFaceRadius() + staple::tokens::knob::ringOffset; }

} // namespace

namespace
{
// The pointer walked from a to b, both in the window's coordinates, a few px per event, as a hand moves it slowly;
// each() runs after every step.
void walk (harness::HostWindow& window, juce::Point<float> a, juce::Point<float> b, const std::function<void()>& each)
{
    constexpr float stepPx = 3.0f;
    const int steps = std::max (1, static_cast<int> (std::ceil (a.getDistanceFrom (b) / stepPx)));
    for (int i = 1; i <= steps; ++i)
    {
        window.pointerAtWindow (a + (b - a) * (static_cast<float> (i) / static_cast<float> (steps)));
        each();
    }
}

// The knob with a label, whose Readout covers the label from its top, 20 px under the face; or without, whose Readout
// is 6 px under the face.
staple::Knob& labelledOrNot (Hosted& e, bool labelled) { return labelled ? e.labelFrequency() : e.small; }
} // namespace

namespace
{
// The knobs the way to the Readout is checked on: one with a label, a Small one without, a Small one with its Readout
// above it, and one with a ring, whose hit area reaches the ring's outer edge.
enum class Kind
{
    labelled,
    small,
    readoutAbove,
    ringed
};

// The knob of a kind in e, set up as the kind says, and what the kind is, for the test's INFO.
struct KnobOfKind
{
    staple::Knob& knob;
    const char* description;
};

KnobOfKind knobOf (Hosted& e, Kind kind)
{
    switch (kind)
    {
        case Kind::labelled: return { e.labelFrequency(), "a knob with a label" };
        case Kind::small: return { e.small, "a Small knob without one" };
        case Kind::readoutAbove: return { e.atFoot, "a Small knob with its Readout above it" };
        case Kind::ringed: return { e.ringedGain(), "a knob with a ring" };
    }
    return { e.small, "" };
}

// Points on knob's hit area, on its half away from its Readout, off the face's centre with the Readout below (y flips
// when it's above): round the face near its edge, from level with the centre over the top; round the ring's lane where
// it has one; and two starts whose moves to the Readout's near corners run close to the way's edge (a Small face's top
// left, the ring's left just below its centre's level).
std::vector<juce::Point<float>> startsAwayFromReadout (staple::Knob& knob, Kind kind)
{
    std::vector<juce::Point<float>> starts;
    const float r = knob.getFaceRadius();
    for (const float degrees : { 0.0f, 30.0f, 60.0f, 90.0f, 120.0f, 150.0f, 180.0f })
    {
        starts.push_back (direction (degrees) * (0.9f * r));
        if (kind == Kind::ringed)
            starts.push_back (direction (degrees) * ringMiddleRadius (knob));
    }
    if (kind == Kind::small || kind == Kind::readoutAbove)
        starts.push_back ({ -13.0f, -7.0f });
    if (kind == Kind::ringed)
        starts.push_back ({ -46.0f, 5.0f });
    return starts;
}
} // namespace

namespace
{
// The radius of knob's hit area: its face's, or its ring's outer edge.
float hitRadius (staple::Knob& knob, Kind kind)
{
    return kind == Kind::ringed ? ringOuterRadius (knob) : knob.getFaceRadius();
}

// A point just inside knob's hit area, on side (-1 left, 1 right), height px from its centre's level away from its
// Readout.
juce::Point<float> justInside (Hosted& e, staple::Knob& knob, Kind kind, float side, float height)
{
    const auto centre = e.window.getLocalPoint (&knob, knob.getFaceCentre());
    const float r = hitRadius (knob, kind);
    const float awayFromReadout = kind == Kind::readoutAbove ? 1.0f : -1.0f;
    return { centre.x + side * (std::sqrt (r * r - height * height) - 1.0f), centre.y + awayFromReadout * height };
}

// Whether the Readout showing is wider than knob's hit area: the way to it then reaches out beside the hit area level
// with its centre. eq1's ringed Gain knob's is, on its ring, where the Readout is the Dynamic Range's.
bool isReadoutWiderThanHitArea (staple::Knob& knob, Kind kind)
{
    return static_cast<float> (knob.getKnobTooltip()->getWidth()) > 2.0f * hitRadius (knob, kind);
}
} // namespace

// The way to the Readout reaches out beside the hit area only below where the lines from the Readout's far corners
// touch it: above that, and level with the centre where the Readout is narrower than the hit area.
TEST_CASE ("A Knob Readout hides at once when the pointer leaves its knob sideways above where the way to it reaches out")
{
    Hosted e;
    const auto kind = GENERATE (Kind::labelled, Kind::small, Kind::readoutAbove, Kind::ringed);
    const auto of = knobOf (e, kind);
    INFO (of.description);
    auto& knob = of.knob;
    e.hover (knob);
    const auto side = GENERATE (-1.0f, 1.0f);
    const auto height = GENERATE (0.0f, 0.85f);
    INFO ((side < 0 ? "Left, " : "Right, ") << height << " of the radius from the centre's level");
    const auto onEdge = justInside (e, knob, kind, side, height * hitRadius (knob, kind));
    e.window.pointerAtWindow (onEdge);
    REQUIRE (Hosted::underPointer() == &knob);
    REQUIRE (knob.isTooltipShown());
    if (height < 0.5f && isReadoutWiderThanHitArea (knob, kind))
        return; // the way reaches out level with the centre (the case below)

    // 2 px off the hit area, sideways.
    e.window.pointerAtWindow (onEdge.translated (side * 3.0f, 0.0f));
    REQUIRE (Hosted::underPointer() != &knob);
    CHECK_FALSE (knob.isTooltipShown());
}

namespace
{
// The shortest distance from p to the segment from a to b.
float distanceToSegment (juce::Point<float> p, juce::Point<float> a, juce::Point<float> b)
{
    const auto ab = b - a;
    const float t = juce::jlimit (0.0f, 1.0f, (p - a).getDotProduct (ab) / ab.getDotProduct (ab));
    return p.getDistanceFrom (a + ab * t);
}
} // namespace

// The ring's Readout (eq1's Dynamic Range one, 136 px) is wider than the knob's own (86 px), and the way to it is built
// from it: the content that showed as the pointer left the ring stays until the pointer is back on the face or ring,
// read again as the knob's value and the ring's move on the way (automation, eq1's Dynamic Range).
TEST_CASE ("A ring's own Knob Readout keeps its content on every straight move from the ring, past the face, to its corners")
{
    Hosted e;
    auto& knob = e.ringedGain();
    auto& ring = e.dynamicRange();
    const auto centre = e.window.getLocalPoint (&knob, knob.getFaceCentre());
    const float r = knob.getFaceRadius();
    e.hover (knob);
    auto& readout = *knob.getKnobTooltip();
    const auto ownCard = e.window.getLocalArea (&readout, readout.getLocalBounds()).toFloat();
    const auto ownTitle = readout.titleText();
    const auto ringTitle = ring.ringTitle();
    REQUIRE (ownTitle != ringTitle);

    int moves = 0;
    for (const float degrees : { 0.0f, 30.0f, 60.0f, 90.0f, 120.0f, 150.0f, 180.0f })
    {
        const auto from = centre + direction (degrees) * ringMiddleRadius (knob);
        e.window.pointerAtWindow (from);
        REQUIRE (Hosted::underPointer() == &knob);
        REQUIRE (knob.isTooltipShown());
        REQUIRE (readout.titleText() == ringTitle);
        const auto card = e.window.getLocalArea (&readout, readout.getLocalBounds()).toFloat();
        REQUIRE (card.getWidth() > ownCard.getWidth());

        const auto inside = card.reduced (1.0f);
        for (const auto target : { inside.getTopLeft(), inside.getTopRight(), inside.getBottomLeft(), inside.getBottomRight() })
        {
            // Past the face, not over it: back on the face, the Readout is the knob's own again.
            if (distanceToSegment (centre, from, target) <= r + 2.0f)
                continue;
            ++moves;
            INFO ("From " << (from - centre).toString() << " off the face's centre to " << (target - centre).toString());
            e.window.pointerAtWindow (from);
            REQUIRE (readout.titleText() == ringTitle);
            const auto gainBefore = knob.getValue(), rangeBefore = ring.getValue();
            int lostAt = 0, changedAt = 0, step = 0;
            walk (e.window, from, target, [&] {
                ++step;
                if (step == 4)
                    knob.setValue (gainBefore + 1.0);
                if (step == 6)
                    ring.setValue (rangeBefore + (rangeBefore > 0.0 ? -3.0 : 3.0)); // calls knob.ringChanged
                if (lostAt == 0 && ! knob.isTooltipShown())
                    lostAt = step;
                if (changedAt == 0 && e.window.getLocalArea (&readout, readout.getLocalBounds()).toFloat() != card)
                    changedAt = step;
            });
            REQUIRE (step > 6);
            CHECK (lostAt == 0);
            CHECK (changedAt == 0);
            CHECK (Hosted::underPointer() == &readout);
            CHECK (readout.titleText() == ringTitle);
            CHECK (ring.getValue() != rangeBefore);
            CHECK (readout.valueText() == ring.ringValue());
            knob.setValue (gainBefore);
            ring.setValue (rangeBefore);
        }
    }
    REQUIRE (moves >= 4);

    // Back on the face: the knob's own.
    e.window.pointerAtWindow (centre);
    CHECK (readout.titleText() == ownTitle);
    CHECK (e.window.getLocalArea (&readout, readout.getLocalBounds()).toFloat() == ownCard);
}

namespace
{
// Where the pointer lands round a ringed knob's outer edge, at fractional positions as the UI Scale gives them. JUCE
// finds the component under the pointer at the whole pixel nearest it, so it can be on the knob at a position just
// outside the edge, or off it at one just inside.
enum class Edge
{
    // Guards: on the ring at its position and at its pixel alike, so they pass whether the knob reads the ring at
    // either (Knob::isOnRingAsHit).
    exactly,
    justInside,
    // The case that fails if the knob reads the ring at the pointer's position rather than its pixel: JUCE has the
    // pointer on the knob, at its pixel on the ring, while its position is off the ring.
    justOutsideOnItsPixel,
    // A guard too: JUCE has the pointer off the knob, which hears nothing there to read the ring by, so the Readout
    // keeps its content as the pointer leaving keeps it, wherever the knob reads the ring.
    justOutsideOffItsPixel
};

const char* describe (Edge edge)
{
    switch (edge)
    {
        case Edge::exactly: return "exactly on the ring's outer edge";
        case Edge::justInside: return "just inside it";
        case Edge::justOutsideOnItsPixel: return "just outside it, its nearest whole pixel on the ring";
        case Edge::justOutsideOffItsPixel: return "just outside it, its nearest whole pixel off the ring";
    }
    return "";
}

// A point near 30 degrees above level, right of the face's centre, in the window's coordinates, edge's distance from
// the ring's outer edge (radius) as JUCE sees it.
std::optional<juce::Point<float>> pointByEdge (Hosted& e, staple::Knob& knob, float radius, Edge edge)
{
    const auto centre = knob.getFaceCentre();
    for (float degrees = 30.0f; degrees < 40.0f; degrees += 0.25f)
    {
        for (float off = 0.05f; off < 0.5f; off += 0.05f)
        {
            const float distance = edge == Edge::exactly ? radius : edge == Edge::justInside ? radius - off : radius + off;
            const auto at = e.window.getLocalPoint (&knob, centre + direction (degrees) * distance);
            const bool onItsPixel = knob.getLocalPoint (&e.window, at).roundToInt().toFloat().getDistanceFrom (centre) <= radius;
            if (edge != Edge::justOutsideOnItsPixel && edge != Edge::justOutsideOffItsPixel)
                return at;
            if (onItsPixel == (edge == Edge::justOutsideOnItsPixel))
                return at;
        }
    }
    return std::nullopt;
}
} // namespace

TEST_CASE ("A ring's own Knob Readout keeps its content as the pointer leaves the ring across its outer edge")
{
    Hosted e;
    auto& knob = e.ringedGain();
    const auto ringTitle = e.dynamicRange().ringTitle();
    const float radius = ringOuterRadius (knob);
    const auto edge = GENERATE (Edge::exactly, Edge::justInside, Edge::justOutsideOnItsPixel, Edge::justOutsideOffItsPixel);
    INFO ("The pointer lands " << describe (edge));
    const auto at = pointByEdge (e, knob, radius, edge);
    REQUIRE (at.has_value());

    // On the ring at 30 degrees, then out to the edge.
    e.window.pointerAt (knob, knob.getFaceCentre() + direction (30.0f) * ringMiddleRadius (knob));
    REQUIRE (knob.isTooltipShown());
    auto& readout = *knob.getKnobTooltip();
    REQUIRE (readout.titleText() == ringTitle);
    e.window.pointerAtWindow (*at);
    CHECK (readout.titleText() == ringTitle);

    // On toward the Readout's far bottom corner.
    const auto card = e.window.getLocalArea (&readout, readout.getLocalBounds()).toFloat();
    walk (e.window, *at, card.reduced (1.0f).getBottomRight(), [&] {
        CHECK (knob.isTooltipShown());
        CHECK (readout.titleText() == ringTitle);
    });
    CHECK (Hosted::underPointer() == &readout);
}

// A press where JUCE finds the knob under the pointer, just outside the ring's outer edge, goes to the ring, as the
// pointer there is on it. On eq1's Dynamic Range ring, a press starts the ring's drag: the drag moves the Band's Dynamic
// Range, not its Gain.
TEST_CASE ("A press just outside a ring's outer edge, on its nearest whole pixel, goes to the ring")
{
    Hosted e;
    auto& knob = e.ringedGain();
    auto& ring = e.dynamicRange();
    const float radius = ringOuterRadius (knob);
    const auto at = pointByEdge (e, knob, radius, Edge::justOutsideOnItsPixel);
    REQUIRE (at.has_value());
    e.window.pointerAtWindow (*at);
    REQUIRE (Hosted::underPointer() == &knob);
    const auto before = knob.getValue(), rangeBefore = ring.getValue();
    {
        harness::HostWindow::ButtonHeld held (e.window, knob, knob.getLocalPoint (&e.window, *at));
        held.dragTo (knob, knob.getLocalPoint (&e.window, *at).translated (0.0f, -40.0f));
    }
    CHECK (ring.getValue() != rangeBefore);
    CHECK (knob.getValue() == before);
}

namespace
{
// The pointer on the Gain knob's ring, then straight onto its Readout's centre in one move, which leaves the face
// alone: the Readout keeps the ring's content.
staple::KnobTooltip& ontoRingsReadout (Hosted& e, staple::Knob& knob)
{
    e.window.pointerAt (knob, knob.getFaceCentre() + direction (30.0f) * ringMiddleRadius (knob));
    REQUIRE (knob.isTooltipShown());
    REQUIRE (knob.isTooltipOnRing());
    auto& readout = *knob.getKnobTooltip();
    e.window.pointerAt (readout, readout.getLocalBounds().toFloat().getCentre());
    REQUIRE (Hosted::underPointer() == &readout);
    REQUIRE (knob.isTooltipOnRing());
    return readout;
}

// value typed into the open field, and Enter.
void typeAndEnter (staple::KnobTooltip& readout, const juce::String& value)
{
    REQUIRE (readout.getEditor() != nullptr);
    readout.getEditor()->setText (value);
    readout.getEditor()->keyPressed (juce::KeyPress (juce::KeyPress::returnKey));
    REQUIRE_FALSE (readout.isEditing());
}
} // namespace

TEST_CASE ("A double-click on a ring's own Knob Readout opens no field when the ring takes no typing")
{
    Hosted e;
    auto& readout = ontoRingsReadout (e, e.untypeableRingedGain());
    e.doubleClick (readout, readout.getLocalBounds().toFloat().getCentre());
    CHECK_FALSE (readout.isEditing());
}

TEST_CASE ("A double-click on a ringed knob's own Knob Readout types into the knob")
{
    Hosted e;
    auto& knob = e.ringedGain();
    auto& ring = e.dynamicRange();
    e.hover (knob);
    auto& readout = *knob.getKnobTooltip();
    e.window.pointerAt (readout, readout.getLocalBounds().toFloat().getCentre());
    REQUIRE_FALSE (knob.isTooltipOnRing());
    const auto rangeBefore = ring.getValue();

    e.doubleClick (readout, readout.getLocalBounds().toFloat().getCentre());
    REQUIRE (readout.isEditing());
    typeAndEnter (readout, "4");

    CHECK (std::abs (knob.getValue() - 4.0) < 0.05);
    CHECK (ring.getValue() == rangeBefore);
}

TEST_CASE ("Typing +3 into the Gain knob's ring Readout sets the Band's Dynamic Range, and leaves its Gain")
{
    Hosted e;
    auto& knob = e.ringedGain();
    auto& ring = e.dynamicRange();
    auto& readout = ontoRingsReadout (e, knob);
    REQUIRE (readout.titleText() == ring.ringTitle());
    const auto gainBefore = e.value (1, "gain");

    e.doubleClick (readout, readout.getLocalBounds().toFloat().getCentre());
    REQUIRE (readout.isEditing());
    typeAndEnter (readout, "+3");

    CHECK_THAT (e.value (1, "dynamic_range"), WithinAbs (3.0, 1.0e-4));
    CHECK (e.value (1, "gain") == gainBefore);
    CHECK (readout.valueText() == ring.ringValue());
}

TEST_CASE ("A double-click on a ring's own Knob Readout types into the ring, wherever the pointer goes while typing")
{
    Hosted e;
    auto& knob = e.ringedGain();
    auto& ring = e.dynamicRange();
    auto& readout = ontoRingsReadout (e, knob);
    const auto gainBefore = knob.getValue();

    e.doubleClick (readout, readout.getLocalBounds().toFloat().getCentre());
    REQUIRE (readout.isEditing());
    CHECK (readout.getEditor()->getText() == ring.ringValue().upToFirstOccurrenceOf (" dB", false, false));
    // Onto the face while typing, where the Readout shows the knob's own content.
    e.window.pointerAt (knob, knob.getFaceCentre());
    REQUIRE_FALSE (knob.isTooltipOnRing());
    typeAndEnter (readout, "+3");

    CHECK_THAT (ring.getValue(), WithinAbs (3.0, 1.0e-4));
    CHECK (knob.getValue() == gainBefore);
}

TEST_CASE ("A Knob Readout keeps the ring's content while a value is typed into it, wherever the pointer goes")
{
    Hosted e;
    auto& knob = e.ringedGain();
    auto& ring = e.dynamicRange();
    auto& readout = ontoRingsReadout (e, knob);
    const auto ringTitle = ring.ringTitle(), ringValue = ring.ringValue();
    e.doubleClick (readout, readout.getLocalBounds().toFloat().getCentre());
    REQUIRE (readout.isEditing());

    // Onto the face while typing: the field is still the ring's, and so is the card round it.
    e.window.pointerAt (knob, knob.getFaceCentre());
    REQUIRE_FALSE (knob.isTooltipOnRing());
    CHECK (readout.titleText() == ringTitle);
    CHECK (readout.valueText() == ringValue);

    // Once the field closes, the card shows what is under the pointer: the knob's own.
    typeAndEnter (readout, "+3");
    CHECK (readout.titleText() != ringTitle);
    CHECK (readout.titleText() == knob.tooltipTitle());
}

// Closely packed knobs, as on eq1's Band panel: the way to one knob's Readout crosses its neighbour's face.
TEST_CASE ("One Knob Readout shows at a time: a neighbour's hides it on the way to it, unless it is being typed into")
{
    Hosted e;
    // The Band panel's Frequency knob and the Gain knob beside it.
    auto& a = e.frequency();
    auto& b = e.gain();
    REQUIRE (a.getParentComponent() == b.getParentComponent());

    const bool typing = GENERATE (false, true);
    INFO ((typing ? "a's Readout is being typed into" : "a's Readout is not being typed into"));
    e.hover (a);
    auto& readoutA = *a.getKnobTooltip();
    if (typing)
    {
        readoutA.startEditing();
        REQUIRE (readoutA.isEditing());
    }

    const auto onB = e.window.getLocalPoint (&b, b.getFaceCentre());
    int both = 0, step = 0;
    walk (e.window, e.window.getLocalPoint (&a, a.getFaceCentre()), onB, [&] {
        ++step;
        if (! typing && both == 0 && a.isTooltipShown() && b.isTooltipShown())
            both = step;
    });
    REQUIRE (Hosted::underPointer() == &b);
    CHECK (b.isTooltipShown());
    CHECK (both == 0);
    CHECK (a.isTooltipShown() == typing);

    // Through the watchdogs' checks, and the pointer again on b, which JUCE's Desktop timer may have moved to the
    // machine's real mouse meanwhile.
    harness::settle (3 * staple::TipWatchdog::periodMs);
    e.window.pointerAgain();
    CHECK (b.isTooltipShown());
    CHECK (a.isTooltipShown() == typing);
    if (typing)
        CHECK (readoutA.isEditing());
}
