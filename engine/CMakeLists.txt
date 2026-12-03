# The DSP Engine: plain C++, no dependency on JUCE's plugin wrapper or UI.
add_compile_options(${eq1_compile_options})
add_library(eq1_engine STATIC
    src/Engine.cpp
    src/AutoGain.cpp
    src/Band.cpp
    src/Dynamics.cpp
    src/Response.cpp
)
add_library(eq1::engine ALIAS eq1_engine)

target_include_directories(eq1_engine PUBLIC include PRIVATE src)
target_compile_features(eq1_engine PUBLIC cxx_std_20)
# The shared Engine pieces (#231): public, as eq1/Settings.h and eq1/Engine.h name plugkit's Shape, StereoPlacement
# and OutputLevel.
target_link_libraries(eq1_engine PUBLIC plugkit::dsp)

if(MSVC)
    target_compile_options(eq1_engine PRIVATE /W4)
else()
    target_compile_options(eq1_engine PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wconversion)
endif()
