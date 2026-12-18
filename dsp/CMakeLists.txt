# Pure C++: must not depend on JUCE or Tracktion.
add_library(synth_dsp INTERFACE)
target_include_directories(synth_dsp INTERFACE include)
target_compile_features(synth_dsp INTERFACE cxx_std_20)
