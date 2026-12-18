#include "AllocationCounter.h"

#include <cstdlib>
#include <new>

namespace
{
    thread_local std::size_t allocations = 0;

    void* allocate (std::size_t size)
    {
        ++allocations;

        if (auto* p = std::malloc (size > 0 ? size : 1))
            return p;

        throw std::bad_alloc();
    }
} // namespace

std::size_t allocationCount()   { return allocations; }

void* operator new (std::size_t size)                   { return allocate (size); }
void* operator new[] (std::size_t size)                 { return allocate (size); }
void operator delete (void* p) noexcept                 { std::free (p); }
void operator delete[] (void* p) noexcept               { std::free (p); }
void operator delete (void* p, std::size_t) noexcept    { std::free (p); }
void operator delete[] (void* p, std::size_t) noexcept  { std::free (p); }
