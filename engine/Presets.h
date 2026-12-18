#pragma once

#include <utility>
#include <vector>

namespace synth
{
/** A built-in sound: the controls that differ from their defaults. */
struct FactoryPreset
{
    const char* name;
    std::vector<std::pair<const char*, float>> values;
};

const std::vector<FactoryPreset>& synthPresets();
const std::vector<FactoryPreset>& pianoPresets();
} // namespace synth
