#include <cstdio>

// dsp_alloc off macOS: the allocation counter only hooks libmalloc, so report Skipped (ctest SKIP_RETURN_CODE 77)
// rather than false zeros. Linux/Windows counters: Milestone 8.
int main()
{
    std::puts ("SKIPPED: allocation counter is macOS-only until Milestone 8");
    return 77;
}
