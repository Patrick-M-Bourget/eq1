#include "Parameters.h"

#include "eq1/Settings.h"

#include <cmath>

namespace eq1::parameters
{

namespace
{

juce::String slotId (int slot, const char* control) { return "band" + juce::String (slot) + "_" + control; }
juce::String slotName (int slot, const char* control) { return "Band " + juce::String (slot) + " " + control; }

// A range that moves evenly in log space, as Frequency and Q are heard. The maths runs in double
// so a value set by the host survives save and reload exactly.
juce::NormalisableRange<float> logRange (ParameterRange range)
{
    return { static_cast<float> (range.low),
             static_cast<float> (range.high),
             [] (float start, float end, float normalised) {
                 return static_cast<float> (start * std::pow (double { end } / start, double { normalised }));
             },
             [] (float start, float end, float value) {
                 return static_cast<float> (std::log (double { value } / start) / std::log (double { end } / start));
             },
             [] (float, float, float value) { return value; } };
}

// A range that moves evenly.
juce::NormalisableRange<float> linearRange (ParameterRange range)
{
    return { static_cast<float> (range.low), static_cast<float> (range.high) };
}

// Fixed-precision text, so value -> text -> value -> text round-trips.
juce::AudioParameterFloatAttributes withText (int decimals, const juce::String& label = {})
{
    return juce::AudioParameterFloatAttributes()
        .withLabel (label)
        .withStringFromValueFunction ([decimals] (float value, int) { return juce::String (value, decimals); })
        .withValueFromStringFunction ([] (const juce::String& text) { return text.getFloatValue(); });
}

// Attack and Release in %, with their centre shown as Auto.
juce::AudioParameterFloatAttributes timingText()
{
    return juce::AudioParameterFloatAttributes()
        .withLabel ("%")
        .withStringFromValueFunction ([] (float value, int) { return juce::exactlyEqual (value, 50.0f) ? juce::String ("Auto") : juce::String (value, 1); })
        .withValueFromStringFunction ([] (const juce::String& text) {
            return text.trim().equalsIgnoreCase ("Auto") ? 50.0f : text.getFloatValue();
        });
}

} // namespace

juce::String frequencyId (int slot) { return slotId (slot, "frequency"); }
juce::String gainId (int slot) { return slotId (slot, "gain"); }
juce::String qId (int slot) { return slotId (slot, "q"); }
juce::String inUseId (int slot) { return slotId (slot, "in_use"); }
juce::String bypassId (int slot) { return slotId (slot, "bypass"); }
juce::String shapeId (int slot) { return slotId (slot, "shape"); }
juce::String slopeId (int slot) { return slotId (slot, "slope"); }
juce::String brickwallId (int slot) { return slotId (slot, "brickwall"); }
juce::String placementId (int slot) { return slotId (slot, "placement"); }
juce::String dynamicRangeId (int slot) { return slotId (slot, "dynamic_range"); }
juce::String thresholdId (int slot) { return slotId (slot, "threshold"); }
juce::String thresholdAutoId (int slot) { return slotId (slot, "threshold_auto"); }
juce::String attackId (int slot) { return slotId (slot, "attack"); }
juce::String releaseId (int slot) { return slotId (slot, "release"); }
juce::String dynamicsBypassId (int slot) { return slotId (slot, "dynamics_bypass"); }
juce::String detectionSourceId (int slot) { return slotId (slot, "detection_source"); }
juce::String detectionRangeId (int slot) { return slotId (slot, "detection_range"); }
juce::String detectionLowId (int slot) { return slotId (slot, "detection_low"); }
juce::String detectionHighId (int slot) { return slotId (slot, "detection_high"); }

const juce::StringArray& shapeNames()
{
    static const juce::StringArray names { "Bell",      "Low Shelf", "Low Cut",    "High Shelf", "High Cut",
                                           "Notch",     "Band Pass", "Tilt Shelf", "Flat Tilt",  "All Pass" };
    return names;
}

const juce::StringArray& placementNames()
{
    static const juce::StringArray names { "Stereo", "Left", "Right", "Mid", "Side" };
    return names;
}

const juce::StringArray& detectionSourceNames()
{
    static const juce::StringArray names { "Internal", "External" };
    return names;
}

const juce::StringArray& detectionRangeNames()
{
    static const juce::StringArray names { "Band", "Free" };
    return names;
}

juce::AudioProcessorValueTreeState::ParameterLayout createLayout()
{
    // The ranges are Pro-Q 4's (eq1/Settings.h, parameterRanges). Slope is one continuous range shared by
    // every Shape, and Brickwall a separate switch (ADR 0003). Threshold's Auto is a separate switch
    // (ADR 0003, Consequences), on by default; Attack and Release are Auto at 50%. The Free Detection
    // Range's limits span Frequency's range, from 20 Hz to 20 kHz by default.
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (int slot = 1; slot <= numBandSlots; ++slot)
    {
        layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { frequencyId (slot), 1 },
                                                                 slotName (slot, "Frequency"),
                                                                 logRange (parameterRanges::frequency),
                                                                 1000.0f,
                                                                 withText (1, "Hz")),
                    std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { gainId (slot), 1 },
                                                                 slotName (slot, "Gain"),
                                                                 linearRange (parameterRanges::gain),
                                                                 0.0f,
                                                                 withText (2, "dB")),
                    std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { qId (slot), 1 },
                                                                 slotName (slot, "Q"),
                                                                 logRange (parameterRanges::q),
                                                                 1.0f,
                                                                 withText (3)),
                    std::make_unique<juce::AudioParameterBool> (juce::ParameterID { inUseId (slot), 1 },
                                                                slotName (slot, "In Use"),
                                                                false),
                    std::make_unique<juce::AudioParameterBool> (juce::ParameterID { bypassId (slot), 1 },
                                                                slotName (slot, "Bypass"),
                                                                false),
                    std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { shapeId (slot), 1 },
                                                                  slotName (slot, "Shape"),
                                                                  shapeNames(),
                                                                  0),
                    std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { slopeId (slot), 1 },
                                                                 slotName (slot, "Slope"),
                                                                 linearRange (parameterRanges::slope),
                                                                 12.0f,
                                                                 withText (1, "dB/oct")),
                    std::make_unique<juce::AudioParameterBool> (juce::ParameterID { brickwallId (slot), 1 },
                                                                slotName (slot, "Brickwall"),
                                                                false),
                    std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { placementId (slot), 1 },
                                                                  slotName (slot, "Stereo Placement"),
                                                                  placementNames(),
                                                                  0),
                    std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { dynamicRangeId (slot), 1 },
                                                                 slotName (slot, "Dynamic Range"),
                                                                 linearRange (parameterRanges::dynamicRange),
                                                                 0.0f,
                                                                 withText (2, "dB")),
                    std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { thresholdId (slot), 1 },
                                                                 slotName (slot, "Threshold"),
                                                                 linearRange (parameterRanges::threshold),
                                                                 -30.0f,
                                                                 withText (1, "dB")),
                    std::make_unique<juce::AudioParameterBool> (juce::ParameterID { thresholdAutoId (slot), 1 },
                                                                slotName (slot, "Auto Threshold"),
                                                                true),
                    std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { attackId (slot), 1 },
                                                                 slotName (slot, "Attack"),
                                                                 linearRange (parameterRanges::timing),
                                                                 50.0f,
                                                                 timingText()),
                    std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { releaseId (slot), 1 },
                                                                 slotName (slot, "Release"),
                                                                 linearRange (parameterRanges::timing),
                                                                 50.0f,
                                                                 timingText()),
                    std::make_unique<juce::AudioParameterBool> (juce::ParameterID { dynamicsBypassId (slot), 1 },
                                                                slotName (slot, "Dynamics Bypass"),
                                                                false),
                    std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { detectionSourceId (slot), 1 },
                                                                  slotName (slot, "Detection Source"),
                                                                  detectionSourceNames(),
                                                                  0),
                    std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { detectionRangeId (slot), 1 },
                                                                  slotName (slot, "Detection Range"),
                                                                  detectionRangeNames(),
                                                                  0),
                    std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { detectionLowId (slot), 1 },
                                                                 slotName (slot, "Detection Low"),
                                                                 logRange (parameterRanges::frequency),
                                                                 20.0f,
                                                                 withText (1, "Hz")),
                    std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { detectionHighId (slot), 1 },
                                                                 slotName (slot, "Detection High"),
                                                                 logRange (parameterRanges::frequency),
                                                                 20000.0f,
                                                                 withText (1, "Hz")));
    }

    layout.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { gainScaleId, 1 },
                                                             "Gain Scale",
                                                             linearRange (parameterRanges::gainScale),
                                                             100.0f,
                                                             withText (1, "%")));
    // The Output section's (Auto Gain, Output Gain, Output Pan, Pan Mode, Phase Invert): plugkit's, with eq1's IDs,
    // ranges and texts, in this order.
    plugkit::ui::addOutputParameters (layout);
    layout.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { globalBypassId, 1 }, "Global Bypass", false));
    plugkit::ui::addInputParameters (layout);
    plugkit::ui::addMixParameter (layout);
    return layout;
}

juce::RangedAudioParameter& lookUp (juce::AudioProcessorValueTreeState& parameters, const juce::String& id)
{
    if (auto* found = parameters.getParameter (id))
        return *found;
    jassertfalse; // an id the layout doesn't have
    static juce::AudioParameterFloat inert { juce::ParameterID { "inert", 1 }, {}, juce::NormalisableRange<float> { 0.0f, 1.0f }, 0.0f };
    return inert;
}

SlotValues SlotValues::of (juce::AudioProcessorValueTreeState& parameters, int slot)
{
    return { parameters.getRawParameterValue (frequencyId (slot)), parameters.getRawParameterValue (gainId (slot)),
             parameters.getRawParameterValue (qId (slot)),         parameters.getRawParameterValue (inUseId (slot)),
             parameters.getRawParameterValue (bypassId (slot)),    parameters.getRawParameterValue (shapeId (slot)),
             parameters.getRawParameterValue (slopeId (slot)),     parameters.getRawParameterValue (brickwallId (slot)),
             parameters.getRawParameterValue (placementId (slot)),
             parameters.getRawParameterValue (dynamicRangeId (slot)),
             parameters.getRawParameterValue (thresholdId (slot)),
             parameters.getRawParameterValue (thresholdAutoId (slot)),
             parameters.getRawParameterValue (attackId (slot)),
             parameters.getRawParameterValue (releaseId (slot)),
             parameters.getRawParameterValue (dynamicsBypassId (slot)),
             parameters.getRawParameterValue (detectionSourceId (slot)),
             parameters.getRawParameterValue (detectionRangeId (slot)),
             parameters.getRawParameterValue (detectionLowId (slot)),
             parameters.getRawParameterValue (detectionHighId (slot)) };
}

BandSettings SlotValues::read() const
{
    return { .inUse = isOn (inUse),
             .bypass = isOn (bypass),
             .shape = static_cast<Shape> (juce::roundToInt (shape->load())),
             .frequency = frequency->load(),
             .gain = gain->load(),
             .q = q->load(),
             .slope = slope->load(),
             .brickwall = isOn (brickwall),
             .placement = static_cast<StereoPlacement> (juce::roundToInt (placement->load())),
             .detectionSource = static_cast<DetectionSource> (juce::roundToInt (detectionSource->load())),
             .detectionRange = static_cast<DetectionRange> (juce::roundToInt (detectionRange->load())),
             .detectionLow = detectionLow->load(),
             .detectionHigh = detectionHigh->load(),
             .dynamicRange = dynamicRange->load(),
             .threshold = threshold->load(),
             .thresholdAuto = isOn (thresholdAuto),
             .attack = attack->load(),
             .release = release->load(),
             .dynamicsBypass = isOn (dynamicsBypass) };
}

OutputValues OutputValues::of (juce::AudioProcessorValueTreeState& parameters)
{
    return { parameters.getRawParameterValue (gainScaleId), plugkit::ui::OutputParameterReader (parameters),
             parameters.getRawParameterValue (globalBypassId), parameters.getRawParameterValue ("input_gain"),
             parameters.getRawParameterValue ("input_pan"), parameters.getRawParameterValue ("mix") };
}

void OutputValues::readInto (Settings& settings) const
{
    const auto output = outputSection.read();
    settings.gainScale = gainScale->load() / 100.0;
    settings.inputGainDb = inputGain->load();
    settings.inputPan = inputPan->load() / 100.0;
    settings.mix = mix->load() / 100.0;
    settings.autoGain = outputSection.autoGain();
    settings.outputGainDb = output.gainDb;
    settings.outputPan = output.pan;
    settings.panMode = output.panMode;
    settings.phaseInvert = output.phaseInvert;
    settings.globalBypass = isOn (globalBypass);
}

SettingsReader::SettingsReader (juce::AudioProcessorValueTreeState& parameters) : outputs (OutputValues::of (parameters))
{
    for (int slot = 1; slot <= numBandSlots; ++slot)
        slots[static_cast<size_t> (slot - 1)] = SlotValues::of (parameters, slot);
}

Settings SettingsReader::read() const
{
    Settings settings;
    for (size_t i = 0; i < slots.size(); ++i)
        settings.bands[i] = slots[i].read();
    outputs.readInto (settings);
    return settings;
}

} // namespace eq1::parameters
