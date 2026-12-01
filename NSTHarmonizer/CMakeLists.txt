cmake_minimum_required(VERSION 3.22)

project(NSTHarmonizer VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

option(NSTH_BUILD_PLUGIN "Build the JUCE plugin (AU on macOS, VST3 + Standalone everywhere)" ON)
option(NSTH_BUILD_TESTS "Build the DSP test suite" ON)

# ---------------------------------------------------------------- DSP core
# Plain C++17, no JUCE: shared by the plugin and the tests.
add_library(nsth_dsp STATIC
    Source/dsp/PitchDetector.cpp
    Source/dsp/Harmony.cpp
    Source/dsp/HarmonizerEngine.cpp
    Source/dsp/FactoryPresets.cpp)
target_include_directories(nsth_dsp PUBLIC Source/dsp)
set_target_properties(nsth_dsp PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    target_compile_options(nsth_dsp PRIVATE /W4)
else()
    target_compile_options(nsth_dsp PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()

if(NSTH_BUILD_TESTS)
    add_executable(nsth_tests tests/EngineTests.cpp)
    target_link_libraries(nsth_tests PRIVATE nsth_dsp)
    enable_testing()
    add_test(NAME engine_tests COMMAND nsth_tests)
endif()

# ------------------------------------------------------------------ plugin
if(NSTH_BUILD_PLUGIN)
    add_subdirectory(cmake/juce)
    include(cmake/Plugin.cmake)
endif()
