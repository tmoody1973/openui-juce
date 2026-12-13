#include "AllocCounter.h"

#include <atomic>
#include <cstdint>
#include <pthread.h>

namespace
{
    std::atomic<bool> counting { false };
    pthread_t countedThread {};
    std::atomic<int> allocs { 0 }, frees { 0 };

    bool countedHere() { return counting.load() && pthread_equal (pthread_self(), countedThread); }
}

typedef void (alloccounter_logger_t) (uint32_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uint32_t);
extern "C" alloccounter_logger_t* malloc_logger;   // libmalloc's stack-logging hook

namespace
{
    // Type bits from libmalloc's stack_logging.h: 2 allocate, 4 deallocate (realloc sets both).
    void allocCounterLog (uint32_t type, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uint32_t)
    {
        if (! countedHere())
            return;

        if (type & 2u) ++allocs;
        if (type & 4u) ++frees;
    }
}

namespace alloccounter
{
    void begin()
    {
        countedThread = pthread_self();
        allocs = 0;
        frees = 0;
        malloc_logger = allocCounterLog;
        counting = true;
    }

    Counts end()
    {
        counting = false;
        malloc_logger = nullptr;
        return { allocs.load(), frees.load() };
    }
}
