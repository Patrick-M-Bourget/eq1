#include "EqBands.h"
#include "EditorHarness.h"
#include "FooterBar.h"
#include "PluginProcessor.h"
#include "plugkit/ui/OutputMeter.h"

#include "eq1/Response.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <functional>
#include <map>
#include <numbers>
#include <stdexcept>
#include <thread>

using Catch::Matchers::WithinAbs;
namespace parameterRanges = eq1::parameterRanges;

namespace
{

// The Shapes in Pro-Q 4's order (ADR 0003).
const juce::StringArray shapeNames { "Bell",      "Low Shelf", "Low Cut",    "High Shelf", "High Cut",
                                     "Notch",     "Band Pass", "Tilt Shelf", "Flat Tilt",  "All Pass" };

constexpr double sampleRate = 48000.0;

// A range's ends as the host parameter holds them.
float low (eq1::ParameterRange range) { return static_cast<float> (range.low); }
float high (eq1::ParameterRange range) { return static_cast<float> (range.high); }
constexpr int blockSize = 512;

juce::RangedAudioParameter& parameterNamed (juce::AudioProcessor& processor, const juce::String& id)
{
    for (auto* parameter : processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (parameter); ranged != nullptr && ranged->getParameterID() == id)
            return *ranged;
    FAIL ("No parameter " << id);
    throw std::logic_error ("unreachable");
}

void setParameter (juce::AudioProcessor& processor, const juce::String& id, float value)
{
    auto& parameter = parameterNamed (processor, id);
    parameter.setValueNotifyingHost (parameter.convertTo0to1 (value));
}

// Which part of a stereo signal the sine is in: the same on both channels, or inverted on the right.
enum class Content
{
    mid,
    side,
};

// Level change in dB of a steady sine through the processor, measured on the first channel. With
// sidechainFrequency, the Sidechain carries a full-scale sine at it on every channel.
double sineGainDb (juce::AudioProcessor& processor, double frequency, Content content = Content::mid, double sidechainFrequency = 0.0)
{
    const int numChannels = processor.getTotalNumInputChannels();
    const int mainChannels = processor.getMainBusNumInputChannels();
    juce::AudioBuffer<float> buffer (numChannels, blockSize);
    juce::MidiBuffer midi;
    double inputPower = 0.0, outputPower = 0.0;
    int n = 0;
    for (int block = 0; block < 64; ++block)
    {
        for (int i = 0; i < blockSize; ++i, ++n)
        {
            const auto s = static_cast<float> (std::sin (2.0 * std::numbers::pi * frequency * n / sampleRate));
            buffer.setSample (0, i, s);
            if (mainChannels > 1)
                buffer.setSample (1, i, content == Content::side ? -s : s);
            const auto sidechainSample = static_cast<float> (sidechainFrequency > 0.0 ? std::sin (2.0 * std::numbers::pi * sidechainFrequency * n / sampleRate) : 0.0);
            for (int ch = mainChannels; ch < numChannels; ++ch)
                buffer.setSample (ch, i, sidechainSample);
            if (block >= 32)
                inputPower += s * s;
        }
        processor.processBlock (buffer, midi);
        if (block >= 32)
            for (int i = 0; i < blockSize; ++i)
                outputPower += buffer.getSample (0, i) * buffer.getSample (0, i);
    }
    return 10.0 * std::log10 (outputPower / inputPower);
}

} // namespace

TEST_CASE ("Plugin reports zero latency")
{
    juce::ScopedJuceInitialiser_GUI juce;
    eq1::PluginProcessor processor;
    processor.prepareToPlay (sampleRate, blockSize);

    CHECK (processor.getLatencySamples() == 0);
}

TEST_CASE ("Moving the Bell's Gain changes the sound at its Frequency")
{
    juce::ScopedJuceInitialiser_GUI juce;
    eq1::PluginProcessor processor;
    processor.prepareToPlay (sampleRate, blockSize);

    setParameter (processor, "band1_in_use", 1.0f);
    setParameter (processor, "band1_frequency", 1000.0f);
    setParameter (processor, "band1_q", 1.0f);

    CHECK_THAT (sineGainDb (processor, 1000.0), WithinAbs (0.0, 0.05));

    setParameter (processor, "band1_gain", 12.0f);
    CHECK_THAT (sineGainDb (processor, 1000.0), WithinAbs (12.0, 0.1));

    setParameter (processor, "band1_gain", -9.0f);
    CHECK_THAT (sineGainDb (processor, 1000.0), WithinAbs (-9.0, 0.1));
}

TEST_CASE ("The host parameter layout is pinned: IDs, names, ranges, steps, defaults and choices")
{
    // Hosts store parameter IDs in sessions and automation as normalised (0 to 1) values, so after
    // release every field below is frozen: changing one remaps users' saved automation. A change
    // here must be deliberate and say so in its commit. Shape and Slope are frozen by ADR 0003.
    struct Control
    {
        const char* suffix;
        const char* name;
        const char* label;
        float start, end, interval;
        float defaultValue;
        float valueAtHalfway; // pins the mapping between normalised and plain values
        juce::StringArray choices;
    };
    const Control controls[] = {
        { "frequency", "Frequency", "Hz", low (parameterRanges::frequency), high (parameterRanges::frequency), 0.0f, 1000.0f, 547.7226f, {} },
        { "gain", "Gain", "dB", low (parameterRanges::gain), high (parameterRanges::gain), 0.0f, 0.0f, 0.0f, {} },
        { "q", "Q", "", low (parameterRanges::q), high (parameterRanges::q), 0.0f, 1.0f, 1.0f, {} },
        { "in_use", "In Use", "", 0.0f, 1.0f, 1.0f, 0.0f, 1.0f, {} },
        { "bypass", "Bypass", "", 0.0f, 1.0f, 1.0f, 0.0f, 1.0f, {} },
        { "shape", "Shape", "", 0.0f, 9.0f, 1.0f, 0.0f, 4.0f, shapeNames },
        { "slope", "Slope", "dB/oct", low (parameterRanges::slope), high (parameterRanges::slope), 0.0f, 12.0f, 48.0f, {} },
        { "brickwall", "Brickwall", "", 0.0f, 1.0f, 1.0f, 0.0f, 1.0f, {} },
        { "placement", "Stereo Placement", "", 0.0f, 4.0f, 1.0f, 0.0f, 2.0f, { "Stereo", "Left", "Right", "Mid", "Side" } },
        { "dynamic_range", "Dynamic Range", "dB", low (parameterRanges::dynamicRange), high (parameterRanges::dynamicRange), 0.0f, 0.0f, 0.0f, {} },
        // Auto Threshold is its own switch, not the top of Threshold (ADR 0003, Consequences).
        { "threshold", "Threshold", "dB", low (parameterRanges::threshold), high (parameterRanges::threshold), 0.0f, -30.0f, -30.0f, {} },
        { "threshold_auto", "Auto Threshold", "", 0.0f, 1.0f, 1.0f, 1.0f, 1.0f, {} },
        // 50% is Auto: the centre of the range, so not a special value at its end.
        { "attack", "Attack", "%", low (parameterRanges::timing), high (parameterRanges::timing), 0.0f, 50.0f, 50.0f, {} },
        { "release", "Release", "%", low (parameterRanges::timing), high (parameterRanges::timing), 0.0f, 50.0f, 50.0f, {} },
        { "dynamics_bypass", "Dynamics Bypass", "", 0.0f, 1.0f, 1.0f, 0.0f, 1.0f, {} },
        { "detection_source", "Detection Source", "", 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, { "Internal", "External" } },
        { "detection_range", "Detection Range", "", 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, { "Band", "Free" } },
        { "detection_low", "Detection Low", "Hz", low (parameterRanges::frequency), high (parameterRanges::frequency), 0.0f, 20.0f, 547.7226f, {} },
        { "detection_high", "Detection High", "Hz", low (parameterRanges::frequency), high (parameterRanges::frequency), 0.0f, 20000.0f, 547.7226f, {} },
    };

    juce::ScopedJuceInitialiser_GUI juce;
    eq1::PluginProcessor processor;

    std::map<juce::String, juce::RangedAudioParameter*> parameters;
    for (auto* parameter : processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (parameter))
            parameters[ranged->getParameterID()] = ranged;

    // The whole-plugin controls. Output Gain's bottom, -80 dB, is silence (-inf), and 0 dB is at the
    // centre of the range.
    const Control wholePlugin[] = {
        { "gain_scale", "Gain Scale", "%", low (parameterRanges::gainScale), high (parameterRanges::gainScale), 0.0f, 100.0f, 100.0f, {} },
        { "auto_gain", "Auto Gain", "", 0.0f, 1.0f, 1.0f, 0.0f, 1.0f, {} },
        { "output_gain", "Output Gain", "dB", low (parameterRanges::outputGain), high (parameterRanges::outputGain), 0.0f, 0.0f, 0.0f, {} },
        { "output_pan", "Output Pan", "%", low (parameterRanges::outputPan), high (parameterRanges::outputPan), 0.0f, 0.0f, 0.0f, {} },
        { "pan_mode", "Pan Mode", "", 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, { "L/R", "M/S" } },
        { "phase_invert", "Phase Invert", "", 0.0f, 1.0f, 1.0f, 0.0f, 1.0f, {} },
        { "global_bypass", "Global Bypass", "", 0.0f, 1.0f, 1.0f, 0.0f, 1.0f, {} },
        { "input_gain", "Input Gain", "dB", -24.0f, 24.0f, 0.0f, 0.0f, 0.0f, {} },
        { "input_pan", "Input Pan", "%", -100.0f, 100.0f, 0.0f, 0.0f, 0.0f, {} },
        { "mix", "Mix", "%", 0.0f, 100.0f, 0.0f, 100.0f, 50.0f, {} },
    };

    CHECK (parameters.size() == 24 * std::size (controls) + std::size (wholePlugin));
    const auto check = [&] (const Control& control, const juce::String& id, const juce::String& name) {
        CAPTURE (id);
        REQUIRE (parameters.contains (id));
        auto* parameter = parameters[id];
        const auto& range = parameter->getNormalisableRange();

        CHECK (parameter->getName (100) == name);
        CHECK (parameter->getLabel() == control.label);
        CHECK (range.start == control.start);
        CHECK (range.end == control.end);
        CHECK (range.interval == control.interval);
        // Within float precision of large defaults, such as 20 kHz.
        CHECK_THAT (parameter->convertFrom0to1 (parameter->getDefaultValue()),
                    WithinAbs (control.defaultValue, std::max (1.0e-4, 1.0e-6 * std::abs (control.defaultValue))));
        CHECK_THAT (parameter->convertFrom0to1 (0.5f), WithinAbs (control.valueAtHalfway, 1.0e-3));

        auto* choice = dynamic_cast<juce::AudioParameterChoice*> (parameter);
        CHECK ((choice != nullptr) == ! control.choices.isEmpty());
        if (choice != nullptr)
        {
            CHECK (choice->choices == control.choices);
            for (int index = 0; index < control.choices.size(); ++index)
                CHECK_THAT (parameter->convertTo0to1 (static_cast<float> (index)),
                            WithinAbs (index / (control.choices.size() - 1.0), 1.0e-6));
        }
        if (juce::String (control.suffix) == "slope")
        {
            CHECK (parameter->convertTo0to1 (0.0f) == 0.0f);
            CHECK (parameter->convertTo0to1 (high (parameterRanges::slope)) == 1.0f);
        }
    };
    for (int slot = 1; slot <= 24; ++slot)
        for (const auto& control : controls)
            check (control, "band" + juce::String (slot) + "_" + control.suffix, "Band " + juce::String (slot) + " " + control.name);
    for (const auto& control : wholePlugin)
        check (control, control.suffix, control.name);
}

TEST_CASE ("Looking up a missing parameter id fails safely, in a release build too: an inert parameter that reaches nothing")
{
    eq1::PluginProcessor processor;
    auto& state = processor.parameterState();
    const auto before = state.copyState().toXmlString();
    std::vector<float> values;
    for (auto* p : processor.getParameters())
        values.push_back (p->getValue());

    auto& missing = eq1::parameters::lookUp (state, "no_such_parameter");
    CHECK (missing.getName (100).isEmpty());
    missing.beginChangeGesture();
    missing.setValueNotifyingHost (1.0f);
    missing.endChangeGesture();
    CHECK (missing.getText (missing.getValue(), 10).isNotEmpty());

    // No host parameter moved, and the state is as it was.
    std::vector<float> after;
    for (auto* p : processor.getParameters())
        after.push_back (p->getValue());
    CHECK (after == values);
    CHECK (state.copyState().toXmlString() == before);
    // A parameter that is there is found.
    CHECK (&eq1::parameters::lookUp (state, eq1::parameters::gainId (3)) == state.getParameter (eq1::parameters::gainId (3)));
}

TEST_CASE ("A Band slot shapes the sound only when in use and not Bypassed")
{
    juce::ScopedJuceInitialiser_GUI juce;
    eq1::PluginProcessor processor;
    processor.prepareToPlay (sampleRate, blockSize);

    setParameter (processor, "band24_frequency", 1000.0f);
    setParameter (processor, "band24_gain", 12.0f);
    CHECK_THAT (sineGainDb (processor, 1000.0), WithinAbs (0.0, 0.05));

    setParameter (processor, "band24_in_use", 1.0f);
    CHECK_THAT (sineGainDb (processor, 1000.0), WithinAbs (12.0, 0.1));

    setParameter (processor, "band24_bypass", 1.0f);
    CHECK_THAT (sineGainDb (processor, 1000.0), WithinAbs (0.0, 0.05));

    setParameter (processor, "band24_bypass", 0.0f);
    CHECK_THAT (sineGainDb (processor, 1000.0), WithinAbs (12.0, 0.1));
}

TEST_CASE ("A producer can pick any Shape for a Band")
{
    juce::ScopedJuceInitialiser_GUI juce;
    eq1::PluginProcessor processor;
    processor.prepareToPlay (sampleRate, blockSize);

    juce::AudioParameterChoice* shape = nullptr;
    for (auto* parameter : processor.getParameters())
        if (auto* choice = dynamic_cast<juce::AudioParameterChoice*> (parameter); choice != nullptr && choice->getParameterID() == "band5_shape")
            shape = choice;
    REQUIRE (shape != nullptr);
    CHECK (shape->choices == shapeNames);

    setParameter (processor, "band5_in_use", 1.0f);
    setParameter (processor, "band5_frequency", 1000.0f);
    setParameter (processor, "band5_gain", 12.0f);
    setParameter (processor, "band5_slope", 24.0f);

    const auto pick = [&] (const char* name) { *shape = shape->choices.indexOf (name); };

    pick ("Low Shelf");
    CHECK_THAT (sineGainDb (processor, 100.0), WithinAbs (12.0, 0.1));
    CHECK_THAT (sineGainDb (processor, 10000.0), WithinAbs (0.0, 0.1));

    pick ("High Shelf");
    CHECK_THAT (sineGainDb (processor, 100.0), WithinAbs (0.0, 0.1));
    CHECK_THAT (sineGainDb (processor, 10000.0), WithinAbs (12.0, 0.1));

    pick ("Tilt Shelf");
    CHECK_THAT (sineGainDb (processor, 100.0), WithinAbs (-6.0, 0.1));
    CHECK_THAT (sineGainDb (processor, 10000.0), WithinAbs (6.0, 0.1));

    pick ("Flat Tilt");
    CHECK_THAT (sineGainDb (processor, 1000.0), WithinAbs (0.0, 0.1));
    CHECK_THAT (sineGainDb (processor, 2000.0), WithinAbs (1.2, 0.1));
}

TEST_CASE ("Saved state restores every Band setting, including Brickwall, dynamics and detection")
{
    juce::ScopedJuceInitialiser_GUI juce;
    eq1::PluginProcessor saved;
    setParameter (saved, "band7_in_use", 1.0f);
    setParameter (saved, "band7_shape", 4.0f); // High Cut
    setParameter (saved, "band7_frequency", 8000.0f);
    setParameter (saved, "band7_gain", -4.5f);
    setParameter (saved, "band7_q", 2.5f);
    setParameter (saved, "band7_slope", 37.5f);
    setParameter (saved, "band7_brickwall", 1.0f);
    setParameter (saved, "band7_placement", 3.0f); // Mid
    setParameter (saved, "band24_bypass", 1.0f);
    setParameter (saved, "band7_dynamic_range", -7.5f);
    setParameter (saved, "band7_threshold", -42.0f);
    setParameter (saved, "band7_threshold_auto", 0.0f);
    setParameter (saved, "band7_attack", 20.0f);
    setParameter (saved, "band7_release", 80.0f);
    setParameter (saved, "band7_dynamics_bypass", 1.0f);
    setParameter (saved, "band7_detection_source", 1.0f);
    setParameter (saved, "band7_detection_range", 1.0f);
    setParameter (saved, "band7_detection_low", 45.0f);
    setParameter (saved, "band7_detection_high", 180.0f);

    juce::MemoryBlock state;
    saved.getStateInformation (state);
    eq1::PluginProcessor restored;
    restored.setStateInformation (state.getData(), static_cast<int> (state.getSize()));

    const auto savedParameters = saved.getParameters();
    const auto restoredParameters = restored.getParameters();
    REQUIRE (savedParameters.size() == restoredParameters.size());
    for (int i = 0; i < savedParameters.size(); ++i)
    {
        auto* parameter = dynamic_cast<juce::RangedAudioParameter*> (restoredParameters[i]);
        REQUIRE (parameter != nullptr);
        CAPTURE (parameter->getParameterID());
        CHECK (parameter->getValue() == savedParameters[i]->getValue());
    }

    const auto value = [&] (const juce::String& id) {
        for (auto* parameter : restoredParameters)
            if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (parameter); ranged->getParameterID() == id)
                return ranged->convertFrom0to1 (ranged->getValue());
        FAIL ("No parameter " << id);
        return 0.0f;
    };
    CHECK (value ("band7_brickwall") == 1.0f);
    CHECK (value ("band7_placement") == 3.0f);
    CHECK (value ("band7_shape") == 4.0f);
    CHECK_THAT (value ("band7_slope"), WithinAbs (37.5, 1.0e-4));
    CHECK_THAT (value ("band7_dynamic_range"), WithinAbs (-7.5, 1.0e-4));
    CHECK_THAT (value ("band7_threshold"), WithinAbs (-42.0, 1.0e-4));
    CHECK (value ("band7_threshold_auto") == 0.0f);
    CHECK_THAT (value ("band7_attack"), WithinAbs (20.0, 1.0e-4));
    CHECK_THAT (value ("band7_release"), WithinAbs (80.0, 1.0e-4));
    CHECK (value ("band7_dynamics_bypass") == 1.0f);
    CHECK (value ("band7_detection_source") == 1.0f);
    CHECK (value ("band7_detection_range") == 1.0f);
    CHECK_THAT (value ("band7_detection_low"), WithinAbs (45.0, 1.0e-3));
    CHECK_THAT (value ("band7_detection_high"), WithinAbs (180.0, 1.0e-2));
}

TEST_CASE ("Hosts can use the plugin on mono and stereo tracks")
{
    juce::ScopedJuceInitialiser_GUI juce;
    eq1::PluginProcessor processor;
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();

    const auto supports = [&] (const juce::AudioChannelSet& in, const juce::AudioChannelSet& out) {
        return processor.checkBusesLayoutSupported (harness::layoutOf (in, out));
    };
    CHECK (supports (mono, mono));
    CHECK (supports (stereo, stereo));
    CHECK_FALSE (supports (mono, stereo));
    CHECK_FALSE (supports (stereo, mono));
}

TEST_CASE ("The plugin offers a stereo Sidechain, and accepts a mono one or none, on mono and stereo tracks")
{
    juce::ScopedJuceInitialiser_GUI juce;
    eq1::PluginProcessor processor;
    REQUIRE (processor.getBusCount (true) == 2);
    auto* sidechain = processor.getBus (true, 1);
    CHECK (sidechain->getName() == "Sidechain");
    CHECK (sidechain->getDefaultLayout() == juce::AudioChannelSet::stereo());
    CHECK_FALSE (sidechain->isMain());

    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    for (const auto& track : { mono, stereo })
        for (const auto& sidechainLayout : { juce::AudioChannelSet::disabled(), mono, stereo })
        {
            CAPTURE (track.getDescription(), sidechainLayout.getDescription());
            CHECK (processor.checkBusesLayoutSupported (harness::layoutOf (track, track, sidechainLayout)));
        }
    CHECK_FALSE (processor.checkBusesLayoutSupported (harness::layoutOf (stereo, stereo, juce::AudioChannelSet::create5point1())));
}

TEST_CASE ("An External Dynamic Band ducks on the Sidechain, mono or stereo, and not on the main input")
{
    const auto sidechainLayout = GENERATE (juce::AudioChannelSet::mono(), juce::AudioChannelSet::stereo());
    CAPTURE (sidechainLayout.getDescription());
    juce::ScopedJuceInitialiser_GUI juce;
    eq1::PluginProcessor processor;
    harness::useLayout (processor, juce::AudioChannelSet::stereo(), sidechainLayout);
    // A Bell on the bass at 100 Hz, ducked by a kick tone at 60 Hz in a Free Detection Range.
    setParameter (processor, "band1_in_use", 1.0f);
    setParameter (processor, "band1_frequency", 100.0f);
    setParameter (processor, "band1_dynamic_range", -10.0f);
    setParameter (processor, "band1_threshold_auto", 0.0f);
    setParameter (processor, "band1_threshold", -40.0f);
    setParameter (processor, "band1_detection_source", 1.0f); // External
    setParameter (processor, "band1_detection_range", 1.0f);  // Free
    setParameter (processor, "band1_detection_low", 40.0f);
    setParameter (processor, "band1_detection_high", 80.0f);

    CHECK_THAT (sineGainDb (processor, 100.0), WithinAbs (0.0, 0.1));
    CHECK_THAT (sineGainDb (processor, 100.0, Content::mid, 60.0), WithinAbs (-10.0, 0.1));
    // A Side Band hears a mono Sidechain too; a stereo one's Side is silent here.
    setParameter (processor, "band1_placement", 4.0f); // Side
    sineGainDb (processor, 100.0, Content::side, 60.0); // until the duck above has released
    CHECK_THAT (sineGainDb (processor, 100.0, Content::side, 60.0), WithinAbs (sidechainLayout.size() == 1 ? -10.0 : 0.0, 0.1));
}

TEST_CASE ("With the Sidechain disabled, an External Dynamic Band doesn't move")
{
    juce::ScopedJuceInitialiser_GUI juce;
    eq1::PluginProcessor processor;
    harness::useLayout (processor, juce::AudioChannelSet::stereo());
    setParameter (processor, "band1_in_use", 1.0f);
    setParameter (processor, "band1_dynamic_range", -10.0f);
    setParameter (processor, "band1_threshold_auto", 0.0f);
    setParameter (processor, "band1_threshold", -40.0f);
    setParameter (processor, "band1_detection_source", 1.0f);
    CHECK_THAT (sineGainDb (processor, 1000.0), WithinAbs (0.0, 0.01));
    CHECK (processor.liveGainDb (1) == 0.0);
}

TEST_CASE ("Offline rendering excludes held Solo and Detection Audition from the first sample")
{
    const bool audition = GENERATE (false, true);
    CAPTURE (audition);
    juce::ScopedJuceInitialiser_GUI juce;
    eq1::PluginProcessor reference, monitored;
    for (auto* processor : { &reference, &monitored })
    {
        harness::useLayout (*processor, juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo());
        setParameter (*processor, "band3_in_use", 1.0f);
        setParameter (*processor, "band3_frequency", 1000.0f);
        setParameter (*processor, "band3_gain", 12.0f);
        setParameter (*processor, "band3_detection_source", 1.0f);
    }
    if (audition)
        monitored.setDetectionAudition (3);
    else
        monitored.setSolo (3);

    juce::MidiBuffer midi;
    const auto matchesProgramme = [&] {
        juce::AudioBuffer<float> normal (4, blockSize);
        normal.clear();
        for (int i = 0; i < blockSize; ++i)
            normal.setSample (0, i, static_cast<float> (0.1 * std::cos (2.0 * std::numbers::pi * 1000.0 * i / sampleRate)));
        auto compared = normal;
        reference.processBlock (normal, midi);
        monitored.processBlock (compared, midi);
        return std::equal (normal.getReadPointer (0), normal.getReadPointer (0) + blockSize, compared.getReadPointer (0));
    };
    REQUIRE_FALSE (matchesProgramme());
    monitored.setNonRealtime (true);
    CHECK (matchesProgramme());
    CHECK ((audition ? monitored.detectionAuditionSlot() : monitored.soloSlot()) == 3);
    monitored.setNonRealtime (false);
    CHECK_FALSE (matchesProgramme());
    // A released button can still be fading as the host starts another bounce.
    monitored.setDetectionAudition (0);
    monitored.setSolo (0);
    CHECK_FALSE (matchesProgramme());
    monitored.setNonRealtime (true);
    CHECK (matchesProgramme());
}

TEST_CASE ("Holding Detection Audition plays the detection signal; it is not a host parameter and is not saved")
{
    juce::ScopedJuceInitialiser_GUI juce;
    eq1::PluginProcessor processor;
    harness::useLayout (processor, juce::AudioChannelSet::stereo(), juce::AudioChannelSet::stereo());
    setParameter (processor, "band3_in_use", 1.0f);
    setParameter (processor, "band3_frequency", 1000.0f);
    setParameter (processor, "band3_gain", 12.0f);
    setParameter (processor, "band3_detection_source", 1.0f);

    processor.setDetectionAudition (3);
    CHECK (processor.detectionAuditionSlot() == 3);
    // The main input isn't heard; the Sidechain in the Band's region is, at its own level.
    CHECK (sineGainDb (processor, 1000.0) < -100.0);
    CHECK_THAT (sineGainDb (processor, 1000.0, Content::mid, 1000.0), WithinAbs (0.0, 0.1));

    processor.setDetectionAudition (0);
    CHECK_THAT (sineGainDb (processor, 1000.0), WithinAbs (12.0, 0.1));

    for (auto* parameter : processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (parameter))
            CHECK_FALSE (ranged->getParameterID().containsIgnoreCase ("audition"));
    processor.setDetectionAudition (3);
    juce::MemoryBlock state;
    processor.getStateInformation (state);
    const auto tree = harness::savedState (state);
    REQUIRE (tree.isValid());
    CHECK (harness::savedNamesContaining (tree, "audition").isEmpty());
    eq1::PluginProcessor restored;
    restored.setDetectionAudition (2);
    restored.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    CHECK (restored.detectionAuditionSlot() == 0);
}

TEST_CASE ("The editor reads the Detection Level of the Band it meters; the metered Band is not a host parameter and is not saved")
{
    juce::ScopedJuceInitialiser_GUI juce;
    eq1::PluginProcessor processor;
    processor.prepareToPlay (sampleRate, blockSize);
    setParameter (processor, "band3_in_use", 1.0f);
    setParameter (processor, "band3_frequency", 1000.0f);

    // A full-scale sine in the Bell's region reads 0 dB.
    processor.setMeteredBand (3);
    CHECK (processor.meteredSlot() == 3);
    sineGainDb (processor, 1000.0);
    CHECK_THAT (processor.readDetectionLevel(), WithinAbs (0.0, 0.1));

    processor.setMeteredBand (0);
    sineGainDb (processor, 1000.0);
    CHECK_THAT (processor.readDetectionLevel(), WithinAbs (eq1::levelFloorDb, 0.0));

    for (auto* parameter : processor.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (parameter))
            CHECK_FALSE (ranged->getParameterID().containsIgnoreCase ("meter"));
    processor.setMeteredBand (3);
    juce::MemoryBlock state;
    processor.getStateInformation (state);
    const auto tree = harness::savedState (state);
    REQUIRE (tree.isValid());
    CHECK (harness::savedNamesContaining (tree, "metered").isEmpty());
    eq1::PluginProcessor restored;
    restored.setMeteredBand (2);
    restored.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    CHECK (restored.meteredSlot() == 0);
}

TEST_CASE ("Stereo Placement is available on stereo tracks only")
{
    juce::ScopedJuceInitialiser_GUI juce;
    eq1::PluginProcessor processor;

    harness::useLayout (processor, juce::AudioChannelSet::stereo());
    CHECK (processor.isStereoPlacementAvailable());
    harness::useLayout (processor, juce::AudioChannelSet::mono());
    CHECK_FALSE (processor.isStereoPlacementAvailable());
}

TEST_CASE ("On a mono track a Side Band has no effect, and its Stereo Placement comes back on stereo")
{
    juce::ScopedJuceInitialiser_GUI juce;
    eq1::PluginProcessor processor;
    harness::useLayout (processor, juce::AudioChannelSet::stereo());

    setParameter (processor, "band3_in_use", 1.0f);
    setParameter (processor, "band3_frequency", 1000.0f);
    setParameter (processor, "band3_gain", 12.0f);
    setParameter (processor, "band3_placement", 4.0f); // Side
    CHECK_THAT (sineGainDb (processor, 1000.0, Content::side), WithinAbs (12.0, 0.1));
    CHECK_THAT (sineGainDb (processor, 1000.0), WithinAbs (0.0, 0.05));

    harness::useLayout (processor, juce::AudioChannelSet::mono());
    CHECK_THAT (sineGainDb (processor, 1000.0), WithinAbs (0.0, 0.05));
    setParameter (processor, "band3_placement", 3.0f); // Mid
    CHECK_THAT (sineGainDb (processor, 1000.0), WithinAbs (12.0, 0.1));
    setParameter (processor, "band3_placement", 4.0f);

    harness::useLayout (processor, juce::AudioChannelSet::stereo());
    CHECK_THAT (sineGainDb (processor, 1000.0, Content::side), WithinAbs (12.0, 0.1));
    CHECK_THAT (sineGainDb (processor, 1000.0), WithinAbs (0.0, 0.05));
}

TEST_CASE ("Holding Solo plays only the Band's region, and letting go restores the EQ")
{
    juce::ScopedJuceInitialiser_GUI juce;
    eq1::PluginProcessor processor;
    processor.prepareToPlay (sampleRate, blockSize);
    setParameter (processor, "band3_in_use", 1.0f);
    setParameter (processor, "band3_frequency", 1000.0f);
    setParameter (processor, "band3_gain", 12.0f);
    CHECK_THAT (sineGainDb (processor, 1000.0), WithinAbs (12.0, 0.1));

    processor.setSolo (3);
    CHECK_THAT (sineGainDb (processor, 1000.0), WithinAbs (0.0, 0.1));
    CHECK (sineGainDb (processor, 100.0) < -15.0);

    processor.setSolo (0);
    CHECK_THAT (sineGainDb (processor, 1000.0), WithinAbs (12.0, 0.1));
}

TEST_CASE ("Solo is not a host parameter and is not saved with the session")
{
    juce::ScopedJuceInitialiser_GUI juce;
    eq1::PluginProcessor saved;
    for (auto* parameter : saved.getParameters())
        if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (parameter))
            CHECK_FALSE (ranged->getParameterID().containsIgnoreCase ("solo"));

    setParameter (saved, "band3_in_use", 1.0f);
    saved.setSolo (3);
    juce::MemoryBlock state;
    saved.getStateInformation (state);
    const auto tree = harness::savedState (state);
    REQUIRE (tree.isValid());
    CHECK (harness::savedNamesContaining (tree, "solo").isEmpty());

    eq1::PluginProcessor restored;
    restored.setSolo (5);
    restored.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    // Restoring a session lets go of any Solo.
    CHECK (restored.soloSlot() == 0);
}

TEST_CASE ("Restoring a session from another thread lets go of the Band panel's Solo")
{
    juce::ScopedJuceInitialiser_GUI juce;
    eq1::PluginProcessor saved;
    juce::MemoryBlock state;
    saved.getStateInformation (state);

    eq1::PluginProcessor restored;
    using Holder = eq1::PluginProcessor::SoloHolder;
    restored.holdSolo (4, Holder::panel);
    // Hosts may restore off the message thread.
    std::thread host ([&] { restored.setStateInformation (state.getData(), static_cast<int> (state.getSize())); });
    host.join();
    CHECK (restored.soloSlot() == 0);
    CHECK_FALSE (restored.holdsSolo (Holder::panel));
    CHECK_FALSE (restored.holdsSolo (Holder::display));
}

TEST_CASE ("A Dynamic Band on the host parameters moves its Live Gain, which the editor can read")
{
    juce::ScopedJuceInitialiser_GUI juce;
    eq1::PluginProcessor processor;
    processor.prepareToPlay (sampleRate, blockSize);
    setParameter (processor, "band2_in_use", 1.0f);
    setParameter (processor, "band2_gain", 4.0f);
    setParameter (processor, "band2_threshold_auto", 0.0f);
    setParameter (processor, "band2_threshold", -40.0f);
    CHECK_THAT (sineGainDb (processor, 1000.0), WithinAbs (4.0, 0.1));
    CHECK_THAT (processor.liveGainDb (2), WithinAbs (4.0, 1.0e-4));

    setParameter (processor, "band2_dynamic_range", -10.0f);
    CHECK_THAT (sineGainDb (processor, 1000.0), WithinAbs (-6.0, 0.1));
    CHECK_THAT (processor.liveGainDb (2), WithinAbs (-6.0, 0.05));

    setParameter (processor, "band2_dynamics_bypass", 1.0f);
    CHECK_THAT (sineGainDb (processor, 1000.0), WithinAbs (4.0, 0.1));
}

TEST_CASE ("Switching a Dynamic Band to a Shape without dynamics keeps its dynamics settings")
{
    juce::ScopedJuceInitialiser_GUI juce;
    eq1::PluginProcessor processor;
    processor.prepareToPlay (sampleRate, blockSize);
    setParameter (processor, "band1_in_use", 1.0f);
    setParameter (processor, "band1_dynamic_range", -10.0f);
    setParameter (processor, "band1_threshold_auto", 0.0f);
    setParameter (processor, "band1_threshold", -40.0f);
    setParameter (processor, "band1_shape", 5.0f); // Notch
    sineGainDb (processor, 1000.0);
    setParameter (processor, "band1_shape", 0.0f); // Bell
    CHECK_THAT (sineGainDb (processor, 1000.0), WithinAbs (-10.0, 0.1));
}

namespace
{
// A Bell at 1 kHz, +12 dB, in Band slot 1.
void useBell (juce::AudioProcessor& processor)
{
    setParameter (processor, "band1_in_use", 1.0f);
    setParameter (processor, "band1_frequency", 1000.0f);
    setParameter (processor, "band1_gain", 12.0f);
}
} // namespace

TEST_CASE ("Gain Scale on the host parameters scales every Band's Gain")
{
    juce::ScopedJuceInitialiser_GUI juce;
    eq1::PluginProcessor processor;
    processor.prepareToPlay (sampleRate, blockSize);
    useBell (processor);

    setParameter (processor, "gain_scale", 50.0f);
    CHECK_THAT (sineGainDb (processor, 1000.0), WithinAbs (6.0, 0.1));
    setParameter (processor, "gain_scale", high (parameterRanges::gainScale));
    CHECK_THAT (sineGainDb (processor, 1000.0), WithinAbs (24.0, 0.1));
}

TEST_CASE ("Output Gain on the host parameters sets the output level, its bottom silent")
{
    juce::ScopedJuceInitialiser_GUI juce;
    eq1::PluginProcessor processor;
    processor.prepareToPlay (sampleRate, blockSize);

    setParameter (processor, "output_gain", -6.0f);
    CHECK_THAT (sineGainDb (processor, 1000.0), WithinAbs (-6.0, 0.05));
    setParameter (processor, "output_gain", high (parameterRanges::outputGain));
    CHECK_THAT (sineGainDb (processor, 1000.0), WithinAbs (parameterRanges::outputGain.high, 0.05));
    setParameter (processor, "output_gain", low (parameterRanges::outputGain));
    CHECK (sineGainDb (processor, 1000.0) < -200.0);

    auto& outputGain = parameterNamed (processor, "output_gain");
    CHECK (outputGain.getText (0.0f, 100) == "-inf");
    CHECK_THAT (outputGain.getValueForText ("-inf"), WithinAbs (0.0, 1.0e-6));
}

TEST_CASE ("Output Gain at its default, and at the centre of its host range, is exactly 0 dB")
{
    juce::ScopedJuceInitialiser_GUI juce;
    eq1::PluginProcessor processor;
    auto& outputGain = parameterNamed (processor, "output_gain");
    auto* raw = processor.parameterState().getRawParameterValue ("output_gain");

    CHECK (raw->load() == 0.0f);
    outputGain.setValueNotifyingHost (0.25f);
    REQUIRE (raw->load() != 0.0f);
    outputGain.setValueNotifyingHost (0.5f);
    CHECK (raw->load() == 0.0f);
    CHECK (outputGain.getCurrentValueAsText() == "0.00");

    // A host a float step either side of the centre, or a session saved with the rounded-off default
    // (1.4e-6 dB), also gets 0 dB.
    outputGain.setValueNotifyingHost (std::nextafter (0.5f, 1.0f));
    CHECK (raw->load() == 0.0f);
    outputGain.setValueNotifyingHost (std::nextafter (0.5f, 0.0f));
    CHECK (raw->load() == 0.0f);
    setParameter (processor, "output_gain", 1.43051147e-6f);
    CHECK (raw->load() == 0.0f);
}

TEST_CASE ("With every parameter at its default, the output is the input bit for bit")
{
    juce::ScopedJuceInitialiser_GUI juce;
    eq1::PluginProcessor processor;
    const auto layout = GENERATE (juce::AudioChannelSet::mono(), juce::AudioChannelSet::stereo());
    harness::useLayout (processor, layout);

    juce::Random random (75);
    juce::AudioBuffer<float> buffer (processor.getTotalNumInputChannels(), blockSize);
    juce::MidiBuffer midi;
    for (int block = 0; block < 16; ++block)
    {
        buffer.clear();
        for (int ch = 0; ch < processor.getMainBusNumInputChannels(); ++ch)
            for (int i = 0; i < blockSize; ++i)
                buffer.setSample (ch, i, i % 4 == 0 ? (i % 8 == 0 ? 1.0f : -1.0f) : random.nextFloat() * 2.0f - 1.0f);
        const juce::AudioBuffer<float> input (buffer);
        processor.processBlock (buffer, midi);
        for (int ch = 0; ch < processor.getMainBusNumOutputChannels(); ++ch)
            for (int i = 0; i < blockSize; ++i)
                if (buffer.getSample (ch, i) != input.getSample (ch, i))
                    FAIL ("Block " << block << ", channel " << ch << ", sample " << i << ": " << input.getSample (ch, i) << " in, "
                                   << buffer.getSample (ch, i) << " out");
    }
}

TEST_CASE ("A block with no parameter or held-state change publishes no settings to the Engine")
{
    juce::ScopedJuceInitialiser_GUI juce;
    eq1::PluginProcessor processor;
    processor.prepareToPlay (sampleRate, blockSize);
    juce::AudioBuffer<float> buffer (processor.getTotalNumInputChannels(), blockSize);
    juce::MidiBuffer midi;
    const auto block = [&] {
        buffer.clear();
        processor.processBlock (buffer, midi);
    };

    block();
    CHECK (processor.settingsPublished() == 1);
    for (int i = 0; i < 8; ++i)
        block();
    CHECK (processor.settingsPublished() == 1);

    setParameter (processor, "band1_in_use", 1.0f);
    block();
    block();
    CHECK (processor.settingsPublished() == 2);

    // What the editor holds is part of the snapshot too.
    processor.setSolo (1);
    block();
    block();
    CHECK (processor.settingsPublished() == 3);

    // The first block after the host prepares again publishes, changed or not.
    processor.prepareToPlay (sampleRate, blockSize);
    block();
    block();
    CHECK (processor.settingsPublished() == 4);
}

TEST_CASE ("Auto Gain on the host parameters compensates the Bands' level by its estimate")
{
    juce::ScopedJuceInitialiser_GUI juce;
    eq1::PluginProcessor processor;
    processor.prepareToPlay (sampleRate, blockSize);
    useBell (processor);

    eq1::Settings settings;
    settings.bands[0] = { .inUse = true, .frequency = 1000.0, .gain = 12.0 };
    const double estimate = eq1::autoGainDb (settings, sampleRate);
    REQUIRE (estimate < -1.0);

    setParameter (processor, "auto_gain", 1.0f);
    CHECK_THAT (sineGainDb (processor, 1000.0), WithinAbs (12.0 + estimate, 0.1));
}

TEST_CASE ("Output Pan and Pan Mode on the host parameters balance the output, on stereo tracks only")
{
    juce::ScopedJuceInitialiser_GUI juce;
    eq1::PluginProcessor processor;
    harness::useLayout (processor, juce::AudioChannelSet::stereo());
    CHECK (processor.isOutputPanAvailable());

    // Fully right turns the left channel, where the level is measured, off.
    setParameter (processor, "output_pan", high (parameterRanges::outputPan));
    CHECK (sineGainDb (processor, 1000.0) < -200.0);
    setParameter (processor, "output_pan", -50.0f);
    CHECK_THAT (sineGainDb (processor, 1000.0), WithinAbs (0.0, 0.05));

    // In M/S, fully left keeps only the Mid: a Side signal goes silent, a Mid one passes.
    setParameter (processor, "pan_mode", 1.0f);
    setParameter (processor, "output_pan", low (parameterRanges::outputPan));
    CHECK (sineGainDb (processor, 1000.0, Content::side) < -200.0);
    CHECK_THAT (sineGainDb (processor, 1000.0), WithinAbs (0.0, 0.05));

    harness::useLayout (processor, juce::AudioChannelSet::mono());
    CHECK_FALSE (processor.isOutputPanAvailable());
    CHECK_THAT (sineGainDb (processor, 1000.0), WithinAbs (0.0, 0.05));
}

TEST_CASE ("Phase Invert on the host parameters flips the output's polarity")
{
    juce::ScopedJuceInitialiser_GUI juce;
    eq1::PluginProcessor processor;
    processor.prepareToPlay (sampleRate, blockSize);
    setParameter (processor, "phase_invert", 1.0f);

    juce::AudioBuffer<float> buffer (processor.getTotalNumInputChannels(), blockSize);
    juce::MidiBuffer midi;
    for (int block = 0; block < 32; ++block)
    {
        for (int ch = 0; ch < buffer.getNumChannels(); ++ch)
            for (int i = 0; i < blockSize; ++i)
                buffer.setSample (ch, i, 0.25f);
        processor.processBlock (buffer, midi);
    }
    CHECK_THAT (buffer.getSample (0, blockSize - 1), WithinAbs (-0.25, 1.0e-6));
    CHECK_THAT (buffer.getSample (1, blockSize - 1), WithinAbs (-0.25, 1.0e-6));
}

TEST_CASE ("Global Bypass on the host parameters passes the input through")
{
    juce::ScopedJuceInitialiser_GUI juce;
    eq1::PluginProcessor processor;
    processor.prepareToPlay (sampleRate, blockSize);
    useBell (processor);
    setParameter (processor, "output_gain", 9.0f);
    REQUIRE_THAT (sineGainDb (processor, 1000.0), WithinAbs (21.0, 0.1));

    setParameter (processor, "global_bypass", 1.0f);
    CHECK_THAT (sineGainDb (processor, 1000.0), WithinAbs (0.0, 1.0e-4));
}

TEST_CASE ("Saved state restores the output controls, Global Bypass included")
{
    juce::ScopedJuceInitialiser_GUI juce;
    eq1::PluginProcessor saved;
    const std::pair<const char*, float> values[] = { { "gain_scale", 150.0f },  { "auto_gain", 1.0f },    { "output_gain", -12.5f },
                                                     { "output_pan", 35.0f },   { "pan_mode", 1.0f },     { "phase_invert", 1.0f },
                                                     { "global_bypass", 1.0f } };
    for (const auto& [id, value] : values)
        setParameter (saved, id, value);

    juce::MemoryBlock state;
    saved.getStateInformation (state);
    eq1::PluginProcessor restored;
    restored.setStateInformation (state.getData(), static_cast<int> (state.getSize()));
    for (const auto& [id, value] : values)
        for (auto* parameter : restored.getParameters())
            if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (parameter); ranged->getParameterID() == id)
            {
                CAPTURE (id);
                CHECK_THAT (ranged->convertFrom0to1 (ranged->getValue()), WithinAbs (value, 1.0e-3));
            }
}

TEST_CASE ("At its smallest, at every UI Scale and on mono, the editor fits every control, the Band panel lies over the display and the meter beside it")
{
    juce::ScopedJuceInitialiser_GUI juce;
    eq1::PluginProcessor processor;
    const auto layout = GENERATE (juce::AudioChannelSet::stereo(), juce::AudioChannelSet::mono());
    const int percent = GENERATE (75, 100, 125, 150, 200);
    CAPTURE (percent);
    harness::useLayout (processor, layout);
    std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());
    auto* scaleMenu = harness::findChild<plugkit::ui::UiScaleMenu> (*editor);
    REQUIRE (scaleMenu != nullptr);
    scaleMenu->pick (percent);
    const auto* constrainer = editor->getConstrainer();
    REQUIRE (constrainer != nullptr);
    // 960 x 600 logical.
    CHECK (constrainer->getMinimumWidth() == juce::roundToInt (960 * percent / 100.0));
    CHECK (constrainer->getMinimumHeight() == juce::roundToInt (600 * percent / 100.0));
    editor->setSize (constrainer->getMinimumWidth(), constrainer->getMinimumHeight());
    // A Band selected, so the Band panel shows.
    processor.parameterState().getParameter ("band1_in_use")->setValueNotifyingHost (1.0f);
    harness::findChild<eq1::BandPanel> (*editor)->show (1);

    const auto inEditor = [&editor] (juce::Component& c) { return editor->getLocalArea (c.getParentComponent(), c.getBounds()); };
    // Visible, as are all its parents up to the editor (which isn't on screen here).
    const auto shown = [&editor] (juce::Component& c) {
        for (auto* p = &c; p != editor.get(); p = p->getParentComponent())
            if (! p->isVisible())
                return false;
        return true;
    };
    int found = 0;
    std::function<void (juce::Component&)> visit = [&] (juce::Component& component) {
        for (auto* child : component.getChildren())
        {
            const bool control = dynamic_cast<juce::Button*> (child) != nullptr || dynamic_cast<juce::Slider*> (child) != nullptr
                                 || dynamic_cast<juce::ComboBox*> (child) != nullptr || dynamic_cast<juce::Label*> (child) != nullptr;
            if (control && shown (*child))
            {
                CAPTURE (child->getName(), child->getTitle());
                ++found;
                CHECK (editor->getLocalBounds().contains (inEditor (*child)));
            }
            visit (*child);
        }
    };
    visit (*editor);
    // The header's, Display Range, the Clip Lights and the footer's, with no Band selected.
    CHECK (found >= 15);
    // And the output popover's, open above the footer.
    auto* readout = &harness::findChild<eq1::FooterBar> (*editor)->outputReadout();
    REQUIRE (readout != nullptr);
    readout->onClick();
    auto& popover = harness::findChild<eq1::FooterBar> (*editor)->getOutputPopover();
    REQUIRE (popover.isOpen());
    found = 0;
    visit (popover);
    CHECK (found == (layout == juce::AudioChannelSet::mono() ? 4 : 6));
    popover.close();

    auto* display = harness::findChild<eq1::EqDisplay> (*editor);
    auto* panel = harness::findChild<eq1::BandPanel> (*editor);
    auto* meter = harness::findChild<plugkit::ui::OutputMeter> (*editor);
    REQUIRE (display != nullptr);
    REQUIRE (panel != nullptr);
    REQUIRE (meter != nullptr);
    CHECK (display->getBounds().contains (panel->getBounds()));
    CHECK (meter->isVisible());
    CHECK (meter->getX() > display->getRight());
    CHECK (meter->getY() == display->getY());
    CHECK (meter->getHeight() == display->getHeight());
    CHECK (editor->getLocalBounds().contains (inEditor (*meter)));

    harness::writeSnapshot (*editor, "editor-" + juce::String (percent) + (layout == juce::AudioChannelSet::mono() ? "-mono" : "-stereo"), {}, 1.0f);
}
