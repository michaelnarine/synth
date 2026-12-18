#pragma once

#include <cstddef>

/** How many times this thread has allocated with `new`. */
std::size_t allocationCount();
