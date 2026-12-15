#include "PresetIdentity.h"

#include "FactoryPresets.h"

namespace eq1
{

namespace
{
const juce::Identifier presetType { "eq1" };

// Each bundled file, named by its file (UTF-8: Factory names hold an en dash, "Drums – Kick In Punch").
std::vector<PresetLibrary::FactoryPresetData> factoryPresetData()
{
    return PresetLibrary::bundledFactoryPresets (
        { FactoryPresets::namedResourceListSize, FactoryPresets::namedResourceList, FactoryPresets::originalFilenames, FactoryPresets::getNamedResource },
        presetFileExtension);
}
} // namespace

PresetLibrary presetLibrary (juce::File userFolder)
{
    return PresetLibrary ({ productName, presetFileExtension, presetType, factoryPresetData() }, std::move (userFolder));
}

std::vector<PresetLibrary::FactoryPreset> factoryPresets()
{
    return presetLibrary().factoryPresets();
}

juce::ValueTree readPreset (const juce::File& file)
{
    return presetLibrary().read (file);
}

Session::Config sessionConfig (juce::File userSettingsFile, juce::File presetFolder)
{
    Session::Config config;
    config.productName = productName;
    config.presetFileExtension = presetFileExtension;
    config.presetType = presetType;
    config.factoryPresets = factoryPresetData();
    config.userSettingsFile = std::move (userSettingsFile);
    config.presetFolder = std::move (presetFolder);
    return config;
}

} // namespace eq1
