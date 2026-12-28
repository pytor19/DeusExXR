// Included before every C++ file of the Visual Studio build: the GCC and Clang built-ins that the engine uses.
#pragma once

#include <intrin.h>

#define __builtin_prefetch(address, ...) _mm_prefetch(reinterpret_cast<const char*>(address), _MM_HINT_T0)
#define __builtin_expect(value, expected) (value)
