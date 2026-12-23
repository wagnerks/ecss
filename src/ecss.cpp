/**
 * @file
 * @brief The code of ECSS that is the same for every component type, compiled once for a program.
 *
 * ECSS is header-only unless ECSS_COMPILED is defined; then this file has to be in the program,
 * and the macro defined for every file that includes ECSS, this one among them. In CMake
 * ECSS_BUILD_STATIC=ON does both. It must also agree with the rest of the program on NDEBUG.
 *
 * Only registries with the default allocator are here. One with an allocator of its own is made
 * from the headers in each file that uses it, as in a header-only program.
 */
#ifndef ECSS_COMPILED
#  error "Define ECSS_COMPILED for every file of the program that includes ECSS, or leave src/ecss.cpp out."
#endif

#include <ecss/Registry.h>
#include <ecss/threads/PinCounters.inl>

template struct ecss::Memory::ChunksAllocator<8192>;

template class ecss::Memory::SectorsArray<true, ecss::Memory::ChunksAllocator<8192>>;
template class ecss::Memory::SectorsArray<false, ecss::Memory::ChunksAllocator<8192>>;

template class ecss::Registry<true, ecss::Memory::ChunksAllocator<8192>>;
template class ecss::Registry<false, ecss::Memory::ChunksAllocator<8192>>;
