#pragma once
/**
 * @file
 * @brief The id types, and nothing that costs anything to include.
 *
 * Most headers that name something from ecss name only an id: a component recording which
 * entity owns it, a system interface taking a list of entities to process, a renderer
 * keying a cache. None of them touch a Registry, and none of them should pay for one.
 *
 * Types.h cannot be that header. It carries the seqlock helpers, which want <atomic> and (on
 * MSVC) <intrin.h>, and the component names, which want <string_view>: tens of thousands of
 * preprocessed lines for a caller that wanted a uint32_t.
 *
 * Include this when an id is all that is needed; Types.h pulls it in, so everything that
 * already includes Types.h is unaffected.
 */

#include <cstdint>

// Definable from the build so it can be turned down to a plain inline. Forced inlining is
// what makes the hot paths hot, but it also means a caller's function grows by everything
// it touches, and MSVC's optimiser is superlinear in function size -- a translation unit
// that concentrated 64 component operations in one function spent 9 of its 11 seconds in
// the back end. Overriding is the way to find out whether that is what a slow TU is hitting.
#ifndef FORCE_INLINE
#  if defined(_MSC_VER)
#    define FORCE_INLINE __forceinline
#  elif defined(__GNUC__) || defined(__clang__)
#    define FORCE_INLINE inline __attribute__((always_inline))
#  else
#    define FORCE_INLINE inline
#  endif
#endif

// For the seldom-taken rest of a FORCE_INLINE function: inlined with it, it costs the common
// path its registers.
#if defined(_MSC_VER)
#  define ECSS_NOINLINE __declspec(noinline)
#elif defined(__GNUC__) || defined(__clang__)
#  define ECSS_NOINLINE __attribute__((noinline))
#else
#  define ECSS_NOINLINE
#endif

// For a function that is not a template and has its body in an .inl: a program built with
// ECSS_COMPILED has the one in src/ecss.cpp, a header-only one a copy in each file.
#ifdef ECSS_COMPILED
#  define ECSS_INLINE
#else
#  define ECSS_INLINE inline
#endif

// MSVC accepts [[no_unique_address]] but ignores it; only its own spelling saves the bytes.
#if defined(_MSC_VER)
#  define ECSS_NO_UNIQUE_ADDRESS [[msvc::no_unique_address]]
#else
#  define ECSS_NO_UNIQUE_ADDRESS [[no_unique_address]]
#endif

namespace ecss {
	using SectorId = uint32_t;
	using EntityId = SectorId;
	using ECSType = uint16_t;

	/// @brief Reserved id standing for "no sector".
	constexpr SectorId INVALID_ID = static_cast<SectorId>(~SectorId{ 0 });

	/// @brief Reserved linear index standing for "not present".
	constexpr uint32_t INVALID_IDX = static_cast<uint32_t>(~uint32_t{ 0 });
}
