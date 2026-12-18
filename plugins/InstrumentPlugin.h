#pragma once

#include <synth/dsp/Midi.h>

#include <tracktion_engine/tracktion_engine.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

namespace synth
{
namespace te = tracktion::engine;

/** Describes one automatable control of an instrument. The ID is saved in projects and
    presets, so never rename one.
*/
struct ParamSpec
{
    const char* id;
    const char* name;
    const char* group;
    float min, max, defaultValue;
    float centre = 0.0f;                // value in the middle of the knob; 0 for a straight line
    const char* choices = nullptr;      // "A|B|C" for a stepped control
    float step = 0.0f;                  // 1 for whole numbers
};

/** Shared base for the Tracktion plugins that wrap our `dsp` instruments. */
class Instrument : public te::Plugin
{
public:
    using te::Plugin::Plugin;

    struct Control
    {
        ParamSpec spec;
        te::AutomatableParameter::Ptr parameter;
    };

    const std::vector<Control>& getControls() const     { return controls; }

    /** Which keys are currently held down, for the on-screen keyboard. */
    bool isKeyHeld (int note) const
    {
        return note >= 0 && note < 128 && (heldKeys[static_cast<std::size_t> (note / 64)].load() >> (note % 64) & 1u) != 0;
    }

    void resetToDefaults()
    {
        for (auto& control : controls)
            control.parameter->setParameter (control.spec.defaultValue, juce::sendNotification);
    }

    bool takesMidiInput() override                      { return true; }
    bool takesAudioInput() override                     { return true; }
    bool isSynth() override                             { return true; }
    bool producesAudioWhenNoAudioInput() override       { return true; }
    bool noTail() override                              { return false; }
    BusLayout getBusses() const override                { return BusLayout::singleStereoInOut(); }
    int getNumOutputChannelsGivenInputs (int) override  { return 2; }
    juce::String getSelectableDescription() override    { return getName(); }
    // Both can arrive on the message thread, so they only leave a note for the audio thread.
    void midiPanic() override                           { panic = true; }
    void reset() override                               { panic = true; }

    void restorePluginStateFromValueTree (const juce::ValueTree& v) override
    {
        for (std::size_t i = 0; i < controls.size(); ++i)
        {
            const juce::Identifier id (controls[i].spec.id);
            const auto value = v.hasProperty (id) ? static_cast<float> (v[id]) : controls[i].spec.defaultValue;
            controls[i].parameter->setParameter (value, juce::sendNotification);
        }
    }

protected:
    void addControl (const ParamSpec& spec)
    {
        juce::NormalisableRange<float> range (spec.min, spec.max, spec.choices != nullptr ? 1.0f : spec.step);

        if (spec.centre > spec.min && spec.centre < spec.max)
            range.setSkewForCentre (spec.centre);

        const auto choices = juce::StringArray::fromTokens (spec.choices != nullptr ? spec.choices : "", "|", {});

        auto value = std::make_unique<juce::CachedValue<float>>();
        value->referTo (state, juce::Identifier (spec.id), getUndoManager(), spec.defaultValue);

        auto* parameter = choices.isEmpty()
            ? addParam (spec.id, spec.name, range)
            : addParam (spec.id, spec.name, range,
                        [choices] (float v) { return choices[juce::roundToInt (v)]; },
                        [choices] (const juce::String& s) { return static_cast<float> (juce::jmax (0, choices.indexOf (s))); });

        parameter->attachToCurrentValue (*value);
        controls.push_back ({ spec, parameter });
        values.push_back (std::move (value));
    }

    void detachControls()
    {
        notifyListenersOfDeletion();

        for (auto& control : controls)
            control.parameter->detachFromCurrentValue();
    }

    /** Sends one block of MIDI and audio through a `dsp` instrument, in time order. */
    template <typename Engine>
    void process (Engine& instrument, const te::PluginRenderContext& context)
    {
        if (context.destBuffer == nullptr)
            return;

        const juce::ScopedNoDenormals noDenormals;
        auto& buffer = *context.destBuffer;
        auto* left = buffer.getWritePointer (0, context.bufferStartSample);
        const bool stereo = buffer.getNumChannels() > 1;
        auto* right = stereo ? buffer.getWritePointer (1, context.bufferStartSample) : nullptr;

        const auto render = [&] (int start, int length)
        {
            if (stereo)
            {
                instrument.render (left + start, right + start, length);
                return;
            }

            // A mono destination gets the average of the two sides.
            std::array<float, 64> l, r;

            for (int done = 0; done < length;)
            {
                const auto n = juce::jmin (64, length - done);
                l.fill (0.0f);
                r.fill (0.0f);
                instrument.render (l.data(), r.data(), n);

                for (int i = 0; i < n; ++i)
                    left[start + done + i] += 0.5f * (l[static_cast<std::size_t> (i)] + r[static_cast<std::size_t> (i)]);

                done += n;
            }
        };

        if (panic.exchange (false))
            handleAllSoundOff (instrument);

        int rendered = 0;

        if (auto* midi = context.bufferForMidiMessages)
        {
            if (midi->isAllNotesOff)
                handleAllSoundOff (instrument);

            for (const auto& message : *midi)
            {
                const auto time = juce::roundToInt ((message.getTimeStamp() + context.midiBufferOffset) * sampleRate);
                const auto position = juce::jlimit (rendered, context.bufferNumSamples, time);

                if (position > rendered)
                {
                    render (rendered, position - rendered);
                    rendered = position;
                }

                trackHeldKeys (message);
                dsp::handleMidi (instrument, message.getRawData(), message.getRawDataSize());
            }
        }

        if (context.bufferNumSamples > rendered)
            render (rendered, context.bufferNumSamples - rendered);
    }

    void clearHeldKeys()
    {
        for (auto& word : heldKeys)
            word = 0;
    }

private:
    template <typename Engine>
    void handleAllSoundOff (Engine& instrument)
    {
        instrument.allSoundOff();
        clearHeldKeys();
    }

    void trackHeldKeys (const juce::MidiMessage& m)
    {
        if (m.isAllNotesOff() || m.isAllSoundOff())
            clearHeldKeys();

        if (! m.isNoteOnOrOff())
            return;

        auto& word = heldKeys[static_cast<std::size_t> (m.getNoteNumber() / 64)];
        const auto bit = std::uint64_t { 1 } << (m.getNoteNumber() % 64);

        if (m.isNoteOn())
            word.fetch_or (bit);
        else
            word.fetch_and (~bit);
    }

    std::vector<Control> controls;
    std::vector<std::unique_ptr<juce::CachedValue<float>>> values;
    std::array<std::atomic<std::uint64_t>, 2> heldKeys {};
    std::atomic<bool> panic { false };
};
} // namespace synth
