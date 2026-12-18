#pragma once

#include <cstdint>

namespace synth::dsp
{
/** Turns a raw channel message into calls on an instrument. Channels are 1 to 16.
    Per-note expression follows MPE: pitch bend, pressure and timbre (CC 74) arrive per channel.
*/
template <typename Instrument>
void handleMidi (Instrument& instrument, const std::uint8_t* data, int size)
{
    if (size < 2 || data[0] < 0x80 || data[0] >= 0xf0)
        return;

    const int status = data[0] & 0xf0;
    const int channel = (data[0] & 0x0f) + 1;
    const int first = data[1] & 0x7f;
    const int second = size > 2 ? data[2] & 0x7f : 0;
    const auto unit = [] (int value) { return static_cast<float> (value) / 127.0f; };

    switch (status)
    {
        case 0x90:
            if (second > 0)
                instrument.noteOn (channel, first, unit (second));
            else
                instrument.noteOff (channel, first);
            break;

        case 0x80:  instrument.noteOff (channel, first); break;
        case 0xa0:  instrument.polyPressure (channel, first, unit (second)); break;
        case 0xd0:  instrument.channelPressure (channel, unit (first)); break;

        case 0xe0:
            instrument.pitchBend (channel, static_cast<float> (((second << 7) | first) - 8192) / 8192.0f);
            break;

        case 0xb0:
            switch (first)
            {
                case 1:     instrument.modWheel (unit (second)); break;
                case 64:    instrument.sustainPedal (channel, second >= 64); break;
                case 66:    instrument.sostenutoPedal (channel, second >= 64); break;
                case 67:    instrument.softPedal (second >= 64); break;
                case 74:    instrument.timbre (channel, unit (second)); break;
                case 120:   instrument.allSoundOff(); break;
                case 123:   instrument.allNotesOff(); break;
                default:    break;
            }
            break;

        default:
            break;
    }
}
} // namespace synth::dsp
