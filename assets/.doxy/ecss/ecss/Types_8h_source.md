

# File Types.h

[**File List**](files.md) **>** [**ecss**](dir_194708e763cf312315c6b23555bce86f.md) **>** [**Types.h**](Types_8h.md)

[Go to the documentation of this file](Types_8h.md)


```C++
#pragma once

#include <atomic>
#include <cstdio>
#include <string_view>
#include <type_traits>

#include <ecss/Fwd.h>

#if defined(_MSC_VER)
#  include <intrin.h>
#endif

namespace ecss {
    FORCE_INLINE void cpuRelax() noexcept {
#if defined(_MSC_VER)
#  if defined(_M_X64) || defined(_M_IX86)
        _mm_pause();
#  elif defined(_M_ARM64)
        __yield();
#  endif
#else
#  if defined(__x86_64__) || defined(__i386__)
        __builtin_ia32_pause();
#  elif defined(__aarch64__)
        __asm__ __volatile__("yield" ::: "memory");
#  endif
#endif
    }

    namespace types {
        template<typename T>
        inline constexpr bool isLockFreeAtomic = std::atomic<T>::is_always_lock_free;

        template<size_t N>
        struct SectorOffsets {
            size_t offsets[N]{};
            size_t stride = 0;
        };

        template<size_t N>
        consteval SectorOffsets<N> layOut(const size_t (&sizes)[N], const size_t (&alignments)[N]) {
            const auto alignUp = [](size_t at, size_t alignment) { return (at + alignment - 1) / alignment * alignment; };
            SectorOffsets<N> sector;
            size_t end = 0;
            size_t widest = 1;
            for (size_t i = 0; i < N; ++i) {
                sector.offsets[i] = alignUp(end, alignments[i]);
                end = sector.offsets[i] + sizes[i];
                widest = widest < alignments[i] ? alignments[i] : widest;
            }
            sector.stride = alignUp(end, widest);
            return sector;
        }

        template<typename... Types>
        inline constexpr SectorOffsets<sizeof...(Types)> sectorOffsets = layOut<sizeof...(Types)>({ sizeof(Types)... }, { alignof(Types)... });

        template<typename...>
        constexpr bool areUnique = true;

        template<typename T, typename... Ts>
        constexpr bool areUnique<T, Ts...> = (!std::is_same_v<T, Ts> && ...) && areUnique<Ts...>;

        template <typename T>
        constexpr int getIndex(int x = 0) { return -1; }

        template<typename T, typename... Ts>
        constexpr int getIndex() { constexpr bool matches[] = { std::is_same_v<T, Ts>... };
            for (size_t i = 0; i < sizeof...(Ts); ++i) if (matches[i]) return static_cast<int>(i); return -1;
        }

        template<typename...>
        constexpr size_t typeIndex = 0;
        template<typename T, typename... Ts>
        constexpr size_t typeIndex<T, Ts...> = getIndex<T, Ts...>();
    }

    template<class T>
    struct AllowNonTrivial : std::false_type {};

    using TrivialityReporter = void (*)(std::string_view typeName);

    namespace detail {
        template<class T>
        constexpr std::string_view typeName() noexcept {
#if defined(_MSC_VER)
            constexpr std::string_view signature = __FUNCSIG__;
            constexpr std::string_view open = "typeName<";
            auto begin = signature.find(open) + open.size();
            const auto end = signature.rfind('>');
            // MSVC spells out the class-key; nobody wants to read "struct" in a diagnostic.
            for (const std::string_view key : { "struct ", "class ", "enum ", "union " }) {
                if (signature.compare(begin, key.size(), key) == 0) { begin += key.size(); break; }
            }
#else
            constexpr std::string_view signature = __PRETTY_FUNCTION__;
            const auto begin = signature.find("T = ") + 4;
            // clang ends the clause at the bracket ("[T = Heavy]"); gcc lists the other
            // substitutions after a semicolon ("[with T = Heavy; std::string_view = ...]").
            const auto semicolon = signature.find(';', begin);
            const auto end = semicolon != std::string_view::npos ? semicolon : signature.rfind(']');
#endif
            return begin < end ? signature.substr(begin, end - begin) : signature;
        }

        inline TrivialityReporter& trivialityReporter() noexcept {
            static TrivialityReporter reporter = [](std::string_view name) {
                std::fprintf(stderr,
                    "ecss: component '%.*s' is not trivially copyable, so its array gives up the\n"
                    "      raw-bytes paths: every middle insert, defragment and copy runs a move\n"
                    "      constructor plus a destructor per element instead of one memmove.\n"
                    "      Usually a virtual function (often inherited) or a mutex member. If it is\n"
                    "      deliberate, specialize ecss::AllowNonTrivial<T> for it.\n",
                    static_cast<int>(name.size()), name.data());
                std::fflush(stderr);
            };
            return reporter;
        }
    }

    inline void setTrivialityReporter(TrivialityReporter reporter) noexcept {
        detail::trivialityReporter() = reporter;
    }

    namespace detail {
        template<class T>
        struct [[deprecated("ecss: this component is not trivially copyable, so its array gives up the "
                            "raw-bytes paths -- every middle insert, defragment and copy runs a move "
                            "constructor plus a destructor per element instead of one memmove. Usually "
                            "the cause is a virtual function (often an inherited base) or a mutex "
                            "member. If it is deliberate, specialize ecss::AllowNonTrivial<T> for it.")]]
        NonTrivialComponent {};

        template<class T>
        void checkTriviality() noexcept {
#ifndef ECSS_NO_TRIVIALITY_WARNINGS
            if constexpr (!std::is_trivially_copyable_v<T> && !AllowNonTrivial<T>::value) {
                [[maybe_unused]] NonTrivialComponent<T> diagnostic{};

                [[maybe_unused]] static const bool reported = [] {
                    if (const auto reporter = trivialityReporter()) { reporter(typeName<T>()); }
                    return true;
                }();
            }
#endif
        }
    }
}

```


