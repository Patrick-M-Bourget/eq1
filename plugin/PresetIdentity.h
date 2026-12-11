#pragma once

#include "plugkit/ui/PresetLibrary.h"
#include "plugkit/ui/Session.h"

#include <juce_core/juce_core.h>

#include <vector>

namespace eq1
{
using plugkit::ui::PresetLibrary;
using plugkit::ui::Session;

// What plugkit's Session and PresetLibrary know of eq1: its product name, which names the User Preset
// folder (Documents/eq1/Presets) and the per-user settings (UserSettings), a Preset file's extension,
// and the Factory Presets bundled with it. A Preset's root type is the saved state's, "eq1".
inline const juce::String productName { "eq1" };
inline const juce::String presetFileExtension { ".eq1preset" };

// eq1's Preset Library, its User Presets in userFolder, or Documents/eq1/Presets when that is empty.
PresetLibrary presetLibrary (juce::File userFolder = {});
// The Factory Presets, by name, and a Preset file's contents (PresetLibrary::read), for eq1's library.
std::vector<PresetLibrary::FactoryPreset> factoryPresets();
juce::ValueTree readPreset (const juce::File& file);

// eq1's session: the Session::Config its processor is built with, but for the migration and the window, which
// the processor adds. userSettingsFile and presetFolder as PluginProcessor takes them.
Session::Config sessionConfig (juce::File userSettingsFile, juce::File presetFolder);

} // namespace eq1
