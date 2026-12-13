#pragma once

// Marks a function Clang's RealtimeSanitizer and -Wfunction-effects check as non-blocking
// (no allocation, locks or I/O). Expands to nothing on compilers without the attribute.
#if defined (__has_cpp_attribute)
 #if __has_cpp_attribute (clang::nonblocking)
  #define DSPCORE_NONBLOCKING [[clang::nonblocking]]
 #endif
#endif

#ifndef DSPCORE_NONBLOCKING
 #define DSPCORE_NONBLOCKING
#endif
