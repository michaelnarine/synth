#include <synth/dsp/HeldNotes.h>
#include <synth/dsp/SpscQueue.h>

#include <catch2/catch_test_macros.hpp>

#include <thread>

using namespace synth::dsp;

TEST_CASE ("the latest held note wins and releasing falls back")
{
    HeldNotes held;
    CHECK (held.latest() == -1);

    held.press (60);
    held.press (64);
    held.press (60);
    CHECK (held.latest() == 60);

    held.release (60);
    CHECK (held.latest() == 64);

    held.release (64);
    held.release (64);
    CHECK (held.latest() == -1);
}

TEST_CASE ("queue rejects items when full")
{
    SpscQueue<int, 4> queue;
    CHECK (queue.push (1));
    CHECK (queue.push (2));
    CHECK (queue.push (3));
    CHECK_FALSE (queue.push (4));

    int item = 0;
    CHECK (queue.pop (item));
    CHECK (item == 1);
    CHECK (queue.push (4));
}

TEST_CASE ("queue keeps order across threads")
{
    constexpr int total = 100000;
    SpscQueue<int, 64> queue;

    std::thread producer ([&]
    {
        for (int i = 0; i < total;)
            if (queue.push (i))
                ++i;
    });

    int expected = 0, item = 0;
    bool inOrder = true;

    while (expected < total)
        if (queue.pop (item))
            inOrder = inOrder && item == expected++;

    producer.join();
    CHECK (inOrder);
}
