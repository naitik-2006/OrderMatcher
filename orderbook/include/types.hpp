#pragma once

#include <cstdint>
#include <cstddef>

#if defined(_MSC_VER)
    // MSVC
    #define FORCE_INLINE __forceinline

#elif defined(__GNUC__) || defined(__clang__)
    // GCC / Clang
    #define FORCE_INLINE __attribute__((always_inline)) inline

#else
    // Unknown compiler — fall back to regular inline
    #define FORCE_INLINE inline

#endif

using OrderIdx = uint32_t;
using Price = uint32_t;
using Volume = uint32_t;
using OrderId = uint64_t;
using Timestamp = uint64_t;

static inline constexpr size_t CAPACITY = 100000;
static inline constexpr OrderIdx INVALID_INDEX = UINT32_MAX;