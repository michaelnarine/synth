cmake_minimum_required(VERSION 3.24)

set(CMAKE_OSX_DEPLOYMENT_TARGET "12.0" CACHE STRING "Minimum macOS version")
project(synth VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# JUCE comes from our own submodule. Tracktion's nested JUCE submodule stays uninitialised.
add_subdirectory(third_party/JUCE EXCLUDE_FROM_ALL)
add_subdirectory(third_party/tracktion_engine/modules EXCLUDE_FROM_ALL)

add_subdirectory(dsp)
add_subdirectory(engine)
add_subdirectory(app)

include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
