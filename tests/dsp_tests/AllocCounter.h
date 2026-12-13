#pragma once

// Test-only heap counter for the audio thread (spec 6: no allocation or free on the audio thread).
// begin() flags the calling thread and zeroes the counts; end() stops counting and returns them.
// macOS only: libmalloc's malloc_logger hook sees every malloc/calloc/realloc/free, and so every operator new and
// delete. Off macOS dsp_alloc builds AllocSkipMain.cpp instead and reports Skipped (Linux/Windows: Milestone 8).
namespace alloccounter
{
    struct Counts { int allocs = 0, frees = 0; };

    void begin();
    Counts end();
}
