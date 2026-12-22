#pragma once
/**
 * @file
 * @brief The members of PinCounters that are called rather than inlined: growth and waiting.
 *
 * Nothing here depends on a component type or on how the registry was set up, so a program built
 * with ECSS_COMPILED has it once, in src/ecss.cpp, and its other files need neither this nor
 * what it includes. The contract of each function is at its declaration.
 */

#include <ecss/threads/PinCounters.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>

namespace ecss::Threads {

namespace detail {

/// @brief Wait for @p word to stop reading @p expected, or give up at the deadline.
/// @return false if the deadline passed with the value unchanged.
///
/// std::atomic::wait has no timed form, and the case worth catching is exactly the one
/// where no notify is ever coming -- so this spins, then yields, then polls. The spin
/// covers the common handover, which is microseconds; the poll costs one wakeup per
/// millisecond on a wait that was going to be long anyway.
template <class T>
bool waitOrDeadline(const std::atomic<T>& word, T expected,
                    std::chrono::steady_clock::time_point deadline, bool bounded) noexcept {
	for (int i = 0; i < 64; ++i) {
		if (word.load(std::memory_order_acquire) != expected) { return true; }
		cpuRelax();
	}
	for (int i = 0; i < 64; ++i) {
		if (word.load(std::memory_order_acquire) != expected) { return true; }
		std::this_thread::yield();
	}
	while (word.load(std::memory_order_acquire) == expected) {
		if (bounded && std::chrono::steady_clock::now() > deadline) { return false; }
		std::this_thread::sleep_for(std::chrono::milliseconds(1));
	}
	return true;
}

/// @brief Report a wait that never ended, and stop. @see PinCounters::waitTimeoutSeconds
[[noreturn]] inline void reportStuckWait(const char* what) noexcept {
	std::fprintf(stderr,
		"ecss: %s did not complete within %u seconds.\n"
		"      A structural change waits for every pin and hold on the array to be\n"
		"      released. If this thread is itself holding a view on that array, it is\n"
		"      waiting for something only it can release, and will wait forever.\n"
		"      Close the view first, or use the deferred form -- clearAsync(),\n"
		"      eraseAsync(), Registry::update(), or an ecss::CommandBuffer.\n",
		what, PinCounters::waitTimeoutSeconds().load(std::memory_order_relaxed));
	std::fflush(stderr);
	std::abort();
}

/// @brief The deadline a wait starting now should honour.
inline std::chrono::steady_clock::time_point waitDeadline(bool& bounded) noexcept {
	const auto secs = PinCounters::waitTimeoutSeconds().load(std::memory_order_relaxed);
	bounded = secs != 0;
	return std::chrono::steady_clock::now() + std::chrono::seconds(secs ? secs : 1);
}

} // namespace detail

ECSS_INLINE void PinCounters::waitUntilChangeable(SectorId sid) const {
	assert(sid != INVALID_ID);

	// Nothing to wait for is the overwhelmingly common case, and it costs one load to
	// find out. Announcing first meant two atomic RMWs on a shared counter on every
	// single write, to advertise a wait that was not going to happen: measured at
	// 8.3 ns against 0.15 for checking first.
	auto& var = get(sid);
	if (var.load(std::memory_order_acquire) == 0) {
		return;
	}

	// Only this thread could release its own pin on sid, and it is here instead of
	// there, so the wait below would never end. Destroying or overwriting a component
	// you are holding a pin to is the usual way in. Checked here rather than above
	// because a zero count already proves this thread holds no pin on it.
	assert(!SelfWaitDebug::holdsPinOn(this, sid)
		&& "this thread already pins the sector it is trying to change in place -- "
		   "release the pin (or the component pointer that owns it) first");
	bool bounded = false;
	const auto deadline = detail::waitDeadline(bounded);
	WriterIntent intent(*this);
	for (;;) {
		if (var.load(std::memory_order_acquire) == 0) {
			return;
		}
		WaiterScope scope(mWaiters);
		// Re-sample once announced (seq_cst: same total order as unpin's decrement).
		// The pin may have been dropped between the load above and the announcement,
		// which would otherwise lose the wake-up.
		const auto c = var.load(std::memory_order_seq_cst);
		if (c == 0) {
			return;
		}
		if (!detail::waitOrDeadline(var, c, deadline, bounded)) {
			detail::reportStuckWait("waiting for a sector's pins to be released");
		}
	}
}

ECSS_INLINE void PinCounters::waitUntilQuiescent() const {
	// As in waitUntilChangeable: find out whether there is anything to wait for before
	// paying to announce a wait.
	if (!hasAnyPins()) {
		return;
	}

	// Same self-deadlock, wider: relocating sectors needs *every* pin and hold on the
	// array to be gone, and a live view on it is one of them. Adding a component that
	// lands in the middle, defragmenting, clearing, copying -- all of them come
	// through here, and all of them are illegal while iterating the same array,
	// because the relocation would invalidate the iterator doing the reading.
	assert(!SelfWaitDebug::holdsAnythingOn(this)
		&& "structural change to an array this thread is already iterating or pinning "
		   "-- end the view (or release the pin) before inserting, defragmenting, "
		   "clearing or copying it");
	bool bounded = false;
	const auto deadline = detail::waitDeadline(bounded);
	WriterIntent intent(*this);
	for (;;) {
		if (!hasAnyPins()) {
			return;
		}
		WaiterScope scope(mWaiters);

		// Sample the generation before re-checking, so a release that lands in between
		// still wakes us. Pins and holds are both summed across shards, so neither has a
		// single word left to wait on; every release bumps this one instead -- and only
		// once we have announced ourselves above, which is what keeps the release paths
		// off a shared cache line when nobody is waiting.
		const auto gen = mReleaseGeneration.load(std::memory_order_seq_cst);
		if (!hasAnyPins()) {
			return;
		}
		if (!detail::waitOrDeadline(mReleaseGeneration, gen, deadline, bounded)) {
			detail::reportStuckWait("waiting for an array to carry no pins and no holds");
		}
	}
}

ECSS_INLINE void PinCounters::waitForWritersToPass() const noexcept {
	// waitOrDeadline, not mWritersWaiting.wait(): this was the one wait in the file
	// still parking on std::atomic::wait directly, and that is not the same latency
	// everywhere. glibc backs it with a futex and the wake is immediate; libc++ on
	// Apple falls back to polling with exponential backoff when no platform primitive
	// is available, and the sleep grows into the hundreds of milliseconds. The notify
	// arrives on time and the sleeper notices it a quarter of a second later.
	//
	// A reader stands here holding nothing, so nobody is blocked behind it -- but it
	// is not making progress either, and a caller measuring throughput sees a stall
	// it cannot explain. The polling helper bounds that at a millisecond on every
	// platform, and brings the diagnostic every other wait here already had.
	bool bounded = false;
	const auto deadline = detail::waitDeadline(bounded);
	for (;;) {
		const auto w = mWritersWaiting.load(std::memory_order_acquire);
		if (w == 0) { return; }
		if (!detail::waitOrDeadline(mWritersWaiting, w, deadline, bounded)) {
			detail::reportStuckWait("a reader standing aside for structural writers");
		}
	}
}

ECSS_INLINE PinCounters::Counter* PinCounters::grow(size_t blockIndex) const {
	auto guard = std::lock_guard(mGrowMtx);

	const auto* cur = mTable.load(std::memory_order_relaxed);
	if (cur && blockIndex < cur->count) {
		return cur->blocks[blockIndex];
	}

	const size_t oldCount = cur ? cur->count : 0;
	// Grow geometrically so the number of superseded tables stays logarithmic.
	const size_t newCount = std::max(blockIndex + 1, oldCount * 2);

	auto** blocks = new Counter*[newCount];
	for (size_t i = 0; i < oldCount; ++i) { blocks[i] = cur->blocks[i]; }
	for (size_t i = oldCount; i < newCount; ++i) {
		auto* block = new Counter[BLOCK];
		for (size_t j = 0; j < BLOCK; ++j) { block[j].store(0, std::memory_order_relaxed); }
		blocks[i] = block;
		mBlocks.push_back(block);
	}

	auto* table = new Table{ newCount, blocks };
	// Superseded tables stay alive until destruction: a lock-free reader may still
	// hold a pointer to one, and they are only O(log maxId) small pointer arrays.
	mTables.push_back(table);
	mTable.store(table, std::memory_order_release);

	return blocks[blockIndex];
}

} // namespace ecss::Threads
