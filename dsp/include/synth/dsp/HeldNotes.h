#pragma once

#include <algorithm>
#include <array>

namespace synth::dsp
{
/** Keys currently held, oldest first. Never allocates. */
class HeldNotes
{
public:
    void press (int note)
    {
        if (note < 0 || note > 127)
            return;

        release (note);
        notes[static_cast<std::size_t> (count++)] = note;
    }

    void release (int note)
    {
        const auto end = notes.begin() + count;
        const auto newEnd = std::remove (notes.begin(), end, note);
        count = static_cast<int> (newEnd - notes.begin());
    }

    /** The most recently pressed key still held, or -1. */
    int latest() const  { return count > 0 ? notes[static_cast<std::size_t> (count - 1)] : -1; }

private:
    std::array<int, 128> notes {};
    int count = 0;
};
} // namespace synth::dsp
