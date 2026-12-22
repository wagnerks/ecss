#pragma once
// Shared by the tests that ask "was that object ever constructed, and only once".

#include <cstddef>
#include <mutex>
#include <set>
#include <stdexcept>

#if defined(__SANITIZE_ADDRESS__)
#	define ECSS_TEST_ASAN 1
#elif defined(__has_feature)
#	if __has_feature(address_sanitizer)
#		define ECSS_TEST_ASAN 1
#	endif
#endif
#ifndef ECSS_TEST_ASAN
#	define ECSS_TEST_ASAN 0
#endif

#if defined(__SANITIZE_THREAD__)
#	define ECSS_TEST_TSAN 1
#elif defined(__has_feature)
#	if __has_feature(thread_sanitizer)
#		define ECSS_TEST_TSAN 1
#	endif
#endif
#ifndef ECSS_TEST_TSAN
#	define ECSS_TEST_TSAN 0
#endif

namespace ecss_test {
	/// Every object of a probed type that is alive right now, by address. A destructor run on
	/// bytes nobody constructed, or a constructor run over a live object, is counted as an
	/// error -- in any build, with or without a sanitizer.
	template<class Tag>
	struct Ledger {
		static void born(const void* p) {
			auto lock = std::lock_guard(mutex);
			if (!alive.insert(p).second) { ++errors; }
		}
		static void died(const void* p) {
			auto lock = std::lock_guard(mutex);
			if (alive.erase(p) == 0) { ++errors; }
		}
		static void reset() {
			auto lock = std::lock_guard(mutex);
			alive.clear();
			errors = 0;
			copiesBeforeThrow = -1;
		}
		static bool isAlive(const void* p) {
			auto lock = std::lock_guard(mutex);
			return alive.count(p) != 0;
		}
		static size_t count() {
			auto lock = std::lock_guard(mutex);
			return alive.size();
		}

		static inline std::mutex mutex;
		static inline std::set<const void*> alive;
		static inline size_t errors = 0;
		/// Copies left before a copy throws; negative means never.
		static inline int copiesBeforeThrow = -1;
	};

	/// Copyable and movable; a copy throws when the ledger says so.
	template<class Tag>
	struct Copyable {
		using Log = Ledger<Tag>;

		explicit Copyable(int v = 0) : value(v) { Log::born(this); }
		Copyable(const Copyable& o) : value(o.value) {
			if (Log::copiesBeforeThrow == 0) { throw std::runtime_error("copy refused by the test"); }
			if (Log::copiesBeforeThrow > 0) { --Log::copiesBeforeThrow; }
			Log::born(this);
		}
		Copyable(Copyable&& o) noexcept : value(o.value) { o.value = -1; Log::born(this); }
		Copyable& operator=(const Copyable&) = default;
		Copyable& operator=(Copyable&&) noexcept = default;
		~Copyable() { Log::died(this); }

		int value;
	};

	/// Owns something: it can be handed over and never duplicated.
	template<class Tag>
	struct MoveOnly {
		using Log = Ledger<Tag>;

		explicit MoveOnly(int v = 0) : value(v) { Log::born(this); }
		MoveOnly(MoveOnly&& o) noexcept : value(o.value) { o.value = -1; Log::born(this); }
		MoveOnly& operator=(MoveOnly&&) noexcept = default;
		MoveOnly(const MoveOnly&) = delete;
		MoveOnly& operator=(const MoveOnly&) = delete;
		~MoveOnly() { Log::died(this); }

		int value;
	};
}
