#pragma once

#include <array>
#include <atomic>
#include <cstddef>

namespace synth::dsp
{
/** Lock-free queue for one producer thread and one consumer thread.
    Holds up to Capacity - 1 items. Producers on several threads must serialise themselves.
*/
template <typename Item, std::size_t Capacity>
class SpscQueue
{
public:
    bool push (const Item& item)
    {
        const auto write = writeIndex.load (std::memory_order_relaxed);
        const auto next = (write + 1) % Capacity;

        if (next == readIndex.load (std::memory_order_acquire))
            return false;

        items[write] = item;
        writeIndex.store (next, std::memory_order_release);
        return true;
    }

    bool pop (Item& item)
    {
        const auto read = readIndex.load (std::memory_order_relaxed);

        if (read == writeIndex.load (std::memory_order_acquire))
            return false;

        item = items[read];
        readIndex.store ((read + 1) % Capacity, std::memory_order_release);
        return true;
    }

private:
    std::array<Item, Capacity> items {};
    std::atomic<std::size_t> writeIndex { 0 }, readIndex { 0 };
};
} // namespace synth::dsp
