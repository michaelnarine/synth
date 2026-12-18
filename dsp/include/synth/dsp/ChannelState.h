#pragma once

#include <array>

namespace synth::dsp
{
/** Controller values for the 16 channels, shared by the instruments.

    In MPE mode channel 1 is the master channel: its bend, pedals and pressure apply to every
    note, and the other channels each carry one note's expression.
*/
struct ChannelState
{
    struct Channel
    {
        float bend = 0.0f;          // -1 to 1
        float pressure = 0.0f;      // 0 to 1
        float timbre = 0.5f;        // 0 to 1, centre is neutral
        bool sustain = false;
    };

    std::array<Channel, 17> channels {};
    bool mpe = false;

    static bool isValid (int channel)       { return channel >= 1 && channel <= 16; }
    Channel& operator[] (int channel)       { return channels[static_cast<std::size_t> (isValid (channel) ? channel : 0)]; }

    bool isSustained (int channel)          { return (*this)[channel].sustain || (mpe && channels[1].sustain); }

    float bendSemitones (int channel, float range)
    {
        if (! mpe || channel == 1)
            return (*this)[channel].bend * range;

        return (*this)[channel].bend * 48.0f + channels[1].bend * range;
    }

    void reset()
    {
        channels.fill ({});
    }
};
} // namespace synth::dsp
