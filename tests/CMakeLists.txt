include(FetchContent)
FetchContent_Declare(Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG v3.16.1
    GIT_SHALLOW ON)
FetchContent_MakeAvailable(Catch2)
include(${Catch2_SOURCE_DIR}/extras/Catch.cmake)

add_executable(dsp_tests TestToneTests.cpp NoteTests.cpp AllocationCounter.cpp SynthTests.cpp PianoTests.cpp)
target_link_libraries(dsp_tests PRIVATE synth_dsp Catch2::Catch2WithMain)
catch_discover_tests(dsp_tests)

add_executable(engine_tests EngineMain.cpp AudioHostTests.cpp)
target_link_libraries(engine_tests PRIVATE synth_engine Catch2::Catch2)
catch_discover_tests(engine_tests)

# CPU budgets depend on the machine, so the benchmark is run by hand rather than by ctest.
add_executable(synth_bench Bench.cpp)
target_link_libraries(synth_bench PRIVATE synth_dsp)
