#include "PresetIdentity.h"

#include "FactoryPresets.h"

namespace eq1
{

namespace
{
const juce::Identifier presetType { "eq1" };

std::vector<PresetLibrary::FactoryPresetData> factoryPresetData()
{
    std::vector<PresetLibrary::FactoryPresetData> presets;
    for (int i = 0; i < FactoryPresets::namedResourceListSize; ++i)
    {
        int size = 0;
        const auto* data = FactoryPresets::getNamedResource (FactoryPresets::namedResourceList[i], size);
        // Filenames are UTF-8: Factory names hold an en dash ("Drums – Kick In Punch").
        presets.push_back ({ juce::String::fromUTF8 (FactoryPresets::originalFilenames[i]).upToLastOccurrenceOf (presetFileExtension, false, false),
                             data,
                             size });
    }
    return presets;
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
