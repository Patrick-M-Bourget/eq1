FetchContent_Declare(Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG v3.16.1
    GIT_SHALLOW TRUE
    SYSTEM)
FetchContent_MakeAvailable(Catch2)
add_compile_options(${eq1_compile_options})

include(Catch)

# One source per line, sorted, so tickets adding tests in parallel merge cleanly.
add_executable(eq1_engine_tests
    engine/AnalysisTapTest.cpp
    engine/BandSlotTest.cpp
    engine/BellStabilityTest.cpp
    engine/ClickFreeTest.cpp
    engine/DynamicsTest.cpp
    engine/FootprintTest.cpp
    engine/IdentitySectionsTest.cpp
    engine/NonFiniteInputTest.cpp
    engine/OutputLevelTest.cpp
    engine/OutputTest.cpp
    engine/RealtimeSafetyTest.cpp
    engine/RenderScenesTest.cpp
    engine/ResponseTest.cpp
    engine/RobustnessTest.cpp
    engine/SampleRateAndBlockSizeTest.cpp
    engine/SettingsHandoffTest.cpp
    engine/SoloTest.cpp
    engine/StereoPlacementTest.cpp
)
target_link_libraries(eq1_engine_tests PRIVATE eq1::engine plugkit::test_support Catch2::Catch2WithMain)
catch_discover_tests(eq1_engine_tests ADD_TAGS_AS_LABELS)

if(EQ1_BUILD_PLUGIN)
    # Host-level checks drive the Plugin Shell the way a host does. One source per line, as above.
    add_executable(eq1_plugin_tests
        plugin/ABCompareTest.cpp
        plugin/AccessibilityTest.cpp
        plugin/AnalyzerPopoverTest.cpp
        plugin/BandClipboardTest.cpp
        plugin/BandEditingTest.cpp
        plugin/BandMenuTest.cpp
        plugin/BandPanelTest.cpp
        plugin/DisplayLayersTest.cpp
        plugin/DisplayRangeTest.cpp
        plugin/DisplayRedrawTest.cpp
        plugin/EditHistoryTest.cpp
        plugin/EditorLayoutTest.cpp
        plugin/EditorTickTest.cpp
        plugin/EqDisplayTest.cpp
        plugin/FactoryPresetsTest.cpp
        plugin/HoverCardTest.cpp
        plugin/FooterTest.cpp
        plugin/TooltipTest.cpp
        plugin/HeaderTest.cpp
        plugin/HelpStripTest.cpp
        plugin/HostSessionTest.cpp
        plugin/KeyboardControlTest.cpp
        plugin/KnobReadoutTest.cpp
        plugin/OutputMeterTest.cpp
        plugin/PaintTimeTest.cpp
        plugin/PluginShellTest.cpp
        plugin/PresetBrowserTest.cpp
        plugin/PresetLibraryTest.cpp
        plugin/PresetTest.cpp
        plugin/StapleControlsTest.cpp
        plugin/StapleTest.cpp
        plugin/StateFuzzTest.cpp
        plugin/StateTest.cpp
        plugin/UiScaleTest.cpp
    )
    # plugkit-ui's headers, not its sources: they compile into eq1 alone (plugkit's README.md, "Linking plugkit-ui").
    target_include_directories(eq1_plugin_tests PRIVATE
        ${PROJECT_SOURCE_DIR}/plugin
        $<TARGET_PROPERTY:eq1,INCLUDE_DIRECTORIES>
        $<TARGET_PROPERTY:plugkit-ui,INTERFACE_INCLUDE_DIRECTORIES>)
    target_compile_definitions(eq1_plugin_tests PRIVATE
        $<TARGET_PROPERTY:eq1,COMPILE_DEFINITIONS>
        PLUGKIT_HARNESS_VAR_PREFIX="EQ1_"
        EQ1_TEST_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/plugin/fixtures"
        EQ1_FACTORY_PRESETS="${PROJECT_SOURCE_DIR}/presets/factory")
    target_link_libraries(eq1_plugin_tests PRIVATE eq1 eq1::engine plugkit::editor_harness Catch2::Catch2WithMain)
    # Tests tagged [clipboard] use the system clipboard, one per machine, so they never run at once.
    # This test dismisses a native menu and immediately sends Delete. Another test's
    # top-level editor can take foreground focus between those actions on Windows.
    catch_discover_tests(eq1_plugin_tests TEST_SPEC "~[clipboard]~[native-menu-focus]")
    catch_discover_tests(eq1_plugin_tests TEST_SPEC "[native-menu-focus]" PROPERTIES RUN_SERIAL TRUE)
    catch_discover_tests(eq1_plugin_tests TEST_SPEC "[clipboard]" PROPERTIES RESOURCE_LOCK system_clipboard)

    # Every parameter's text reads back through the CLAP, as a host converts it.
    plugkit_add_clap_text_test(eq1)
endif()

if(EQ1_BUILD_PLUGIN)
    # Hosts the built plugin through its VST3 or AU wrapper (scripts/check.sh validate).
    juce_add_console_app(eq1_sidechain_routing_check PRODUCT_NAME "eq1_sidechain_routing_check")
    target_sources(eq1_sidechain_routing_check PRIVATE host/SidechainRoutingCheck.cpp)
    target_compile_definitions(eq1_sidechain_routing_check PRIVATE
        JUCE_PLUGINHOST_VST3=1 JUCE_PLUGINHOST_AU=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
    target_link_libraries(eq1_sidechain_routing_check PRIVATE juce::juce_audio_processors juce::juce_recommended_config_flags)
    if(APPLE)
        target_link_libraries(eq1_sidechain_routing_check PRIVATE "-framework CoreAudioKit")
    endif()
endif()

# Measures the Engine's CPU load against its budget (scripts/check.sh cpu). Not a ctest test: it
# needs the machine to itself. It shares the Engine tests' helpers (engine/Measure.h), whose
# generators are Catch2's, so it links Catch2 without its main.
add_executable(eq1_cpu_budget cpu/CpuBudget.cpp)
target_link_libraries(eq1_cpu_budget PRIVATE eq1::engine Catch2::Catch2)

# Renders the null check's scenes through the Engine and compares two trees' renders
# (scripts/check.sh null). Not a ctest test; the scenes themselves are tested in eq1_engine_tests.
# Linked against the Engine only, and Catch2 without its main for the shared helpers' generators.
add_executable(eq1_render render/RenderTool.cpp)
target_link_libraries(eq1_render PRIVATE eq1::engine Catch2::Catch2)
# plugkit::test_support's headers only, for the shared helpers: linking it would replace operator new and delete in
# these tools (AllocationGuard).
foreach(tool eq1_cpu_budget eq1_render)
    target_include_directories(${tool} PRIVATE $<TARGET_PROPERTY:plugkit-test-support,INTERFACE_INCLUDE_DIRECTORIES>)
endforeach()
