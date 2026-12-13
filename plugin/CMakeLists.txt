# The Plugin Shell: the JUCE layer around the DSP Engine.
# CLAP comes from clap-juce-extensions until JUCE ships native CLAP, fetched and patched by plugkit (its README.md,
# "Building a plugin").
plugkit_fetch_clap_juce_extensions()
add_compile_options(${eq1_compile_options})

juce_add_plugin(eq1
    PRODUCT_NAME "eq1"
    COMPANY_NAME "eq1"
    BUNDLE_ID "com.pbourget.eq1"
    PLUGIN_MANUFACTURER_CODE Pmbg
    PLUGIN_CODE Eq01
    FORMATS VST3 AU AAX Standalone
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    IS_MIDI_EFFECT FALSE
    VST3_CATEGORIES Fx EQ
    AU_MAIN_TYPE kAudioUnitType_Effect
    AAX_CATEGORY AAX_ePlugInCategory_EQ
    COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(eq1 PRIVATE
    PluginProcessor.cpp
    Parameters.cpp
    BandEditing.cpp
    BandMenu.cpp
    BandPanel.cpp
    ShapeIcon.cpp
    HoverCard.cpp
    DetectionRangeBar.cpp
    DynamicRangeRing.cpp
    DynamicsSection.cpp
    EqDisplay.cpp
    display/CurvesLayer.cpp
    display/DisplayGeometry.cpp
    display/GhostLayer.cpp
    display/HandlesLayer.cpp
    DisplayRange.cpp
    DisplayRangeChip.cpp
    BandClipboard.cpp
    OutputPopover.cpp
    AnalyzerPopover.cpp
    FooterBar.cpp
    PluginEditor.cpp
    PresetIdentity.cpp)

# The Factory Presets, bundled into the plugin: every file in presets/factory, found again at each
# build (CONFIGURE_DEPENDS), so adding or removing one needs no edit here.
file(GLOB eq1_factory_preset_files CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/presets/factory/*.eq1preset")
juce_add_binary_data(eq1_factory_presets
    NAMESPACE FactoryPresets
    HEADER_NAME FactoryPresets.h
    SOURCES ${eq1_factory_preset_files})

# eq1 reads and writes no audio file and loads no image file: Presets are XML, the icons are SVG
# paths, the font is a TTF (plugkit-ui's), and the only image written is the screens tests' PNG. Every codec JUCE
# would otherwise compile in is off; the PNG writer, libpng and zlib stay for the screens tests.
target_compile_definitions(eq1 PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_USE_FLAC=0
    JUCE_USE_OGGVORBIS=0
    JUCE_USE_OPUS=0
    JUCE_USE_MP3AUDIOFORMAT=0
    JUCE_USE_WINDOWS_MEDIA_FORMAT=0
    JUCE_USE_WEBP=0)

target_link_libraries(eq1
    PRIVATE
        eq1::engine
        eq1_factory_presets
        # Staple, the UI kit, with its font, and the rest of the Plugin Shell eq1 shares with the suite (#231): its
        # sources compile here, with eq1's JUCE settings, and only here (plugkit's README.md, "Linking plugkit-ui").
        plugkit::ui
        juce::juce_audio_utils
        juce::juce_dsp
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags)

if(EQ1_LTO)
    target_link_libraries(eq1 PUBLIC juce::juce_recommended_lto_flags)
endif()

clap_juce_extensions_plugin(TARGET eq1
    CLAP_ID "com.pbourget.eq1"
    CLAP_FEATURES audio-effect equalizer mono stereo)

# Each format's binary is linked, stripped and signed by plugkit (its cmake/PlugkitPlugin.cmake): a shipping build
# (EQ1_STRIP left empty, so every configuration but Debug) is dead-stripped, keeps its debug information beside the
# bundle (a .dSYM on macOS, a PDB on Windows), is stripped of its local symbols and signed ad hoc again, bundle and
# all; EQ1_STRIP=ON strips every configuration and EQ1_STRIP=OFF none (scripts/check.sh sets it for its Release test
# builds). docs/performance.md, "Footprint".
plugkit_finish_plugin(eq1 STRIP "${EQ1_STRIP}")
