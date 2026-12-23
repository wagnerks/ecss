#pragma once
/**
 * @file
 * @brief The members of SectorsArray that are called rather than inlined.
 *
 * What the header itself keeps is what gains from being inlined, and what depends on a component
 * type. These are worth a call, and the same for all types: a program built with ECSS_COMPILED has
 * them once, in src/ecss.cpp, and a header-only one in each file that uses them.
 * The contract of each is at its declaration.
 */

#include <ecss/memory/SectorsArray.h>

#include <cstdio>
#include <cstdlib>
#include <thread>

namespace ecss::Memory {

template<bool ThreadSafe, typename Allocator>
SectorsArray<ThreadSafe, Allocator>::LockedSlot::LockedSlot(SectorsArray& array, SectorId sectorId) noexcept requires(ThreadSafe) : mArray(array) {
	const auto place = [&] {
		if (array.mHasPendingErase.load(std::memory_order_relaxed)) [[unlikely]] { array.erasePutOff(sectorId); }
		const auto slot = array.tryAcquireSlotImpl(sectorId);
		mPos = slot.pos;
		mDead = slot.dead;
		return mPos != kNoSlot;
	};
	for (;;) {
		array.mtx.lock();

		// An append past the end relocates no existing sector and names one that does
		// not exist yet, so no pin can refer to it and nothing has to be announced.
		// The sector becomes visible carrying isAlive == 0, and emplaceMember sets the
		// bit with a release store once the component is constructed, so a reader that
		// finds it either skips it or sees it whole -- the liveness word already does
		// what the epoch would have done here.
		//
		// Whether an insert is an append is only visible under the lock, which is why
		// this is a check here rather than a wait outside. Skipping both the pin wait
		// and the epoch takes a thread-safe append from 49.2 ns to about 34.
		mPos = array.tryAppendSlotImpl(sectorId);
		if (mPos != kNoSlot) { return; }

		// Everything else either writes an existing sector in place or shifts others.
		// Publish the epoch first and read the pin state after: whichever side goes
		// second sees the other, so a pin validated in between cannot survive this.
		StructuralEdit::begin(array);
		const bool unpinned = array.mPinsCounter.canMoveSector(sectorId);
		if (unpinned && place()) {
			mHeld = Held::Edit;
			return;
		}
		StructuralEdit::end(array);
		array.mtx.unlock();

		// Declined: a middle insert with something pinned somewhere else.
		if (unpinned) { break; }

		// Waiting is now the exception rather than the entry condition -- an uncontended
		// insert never announces writer intent at all. It still happens outside the lock:
		// blocking on a pin while holding it deadlocks every pin holder that needs the
		// shared lock again.
		array.mPinsCounter.waitUntilChangeable(sectorId);
	}

	// As in exclusiveWhenQuiescent(). The intent stays announced until the insert is done: taken
	// back between the wait and the lock, it let in every reader it had held off.
	Threads::PinCounters::WriterIntent::begin(array.mPinsCounter);
	for (;;) {
		array.mPinsCounter.waitUntilQuiescent();
		array.mtx.lock();
		StructuralEdit::begin(array);
		Relocation::begin(array);
		if (!array.mPinsCounter.hasAnyPins()) {
			(void)place();
			mHeld = Held::Array;
			return;
		}
		Relocation::end(array);
		StructuralEdit::end(array);
		array.mtx.unlock();
	}
}

template<bool ThreadSafe, typename Allocator>
void SectorsArray<ThreadSafe, Allocator>::LockedSlot::letGo() noexcept requires(ThreadSafe) {
	if (mDead) { mArray.uncountDeadSlot(); }
	if (mHeld == Held::Array) { Relocation::end(mArray); }
	StructuralEdit::end(mArray);
	mArray.mtx.unlock();
	// The readers held off are let in last.
	if (mHeld == Held::Array) { Threads::PinCounters::WriterIntent::end(mArray.mPinsCounter); }
}

#ifndef NDEBUG
template<bool ThreadSafe, typename Allocator>
void SectorsArray<ThreadSafe, Allocator>::refusePartsOfOwn(SectorId sectorId, const LayoutData& layout, std::initializer_list<std::uintptr_t> parts) const {
	const auto refusePartsIn = [&](const std::byte* begin, size_t bytes) {
		const auto from = reinterpret_cast<std::uintptr_t>(begin);
		for (const auto part : parts) {
			if (part - from < bytes) { reportOwnComponent(); }
		}
	};

	if (sectorId < mSparseMap.capacity()) {
		if (const auto live = mSparseMap.findIdx(sectorId); live != INVALID_IDX) {
			refusePartsIn(mAllocator.at(live) + layout.offset, layout.size);
			return;
		}
	}

	const auto count = sizeImpl();
	auto moved = findInsertPositionImpl(sectorId, count);
	if (moved < count && mDenseArrays.idAt(moved) == sectorId) { return; }   // a dead entry is reused in place
	while (moved < count) {
		const auto run = std::min(count - moved, Allocator::mChunkCapacity - (moved & (Allocator::mChunkCapacity - 1)));
		refusePartsIn(mAllocator.at(moved), run * getLayout()->getTotalSize());
		moved += run;
	}
}

template<bool ThreadSafe, typename Allocator>
[[noreturn]] void SectorsArray<ThreadSafe, Allocator>::reportOwnComponent() {
	std::fprintf(stderr,
		"ecss: a component is being added from a reference to one stored in the same array,\n"
		"      and adding it moves or destroys that one before it is read.\n"
		"      Copy the value first: const T value = *stored; reg.addComponent<T>(id, value).\n");
	std::fflush(stderr);
	assert(false && "ecss: component added from its own array (see stderr)");
	std::abort();
}
#endif

template<bool ThreadSafe, typename Allocator>
void SectorsArray<ThreadSafe, Allocator>::standAside() const requires(ThreadSafe) {
	if (Threads::PinCounters::threadHoldsNothing()) {
		mPinsCounter.waitForWritersToPass();
		return;
	}
	for (int spins = 0; spins < kWriterYields && mPinsCounter.writersWaiting(); ++spins) {
		std::this_thread::yield();
	}
}

template<bool ThreadSafe, typename Allocator>
void SectorsArray<ThreadSafe, Allocator>::waitOutRelocationOf(uint64_t epoch) const requires(ThreadSafe) {
	for (int spins = 0; mMoveEpoch.load(std::memory_order_acquire) == epoch; ++spins) {
		if (spins < kWriterYields) { cpuRelax(); }
		else { std::this_thread::yield(); }
	}
}

template<bool ThreadSafe, typename Allocator>
StructuralHold SectorsArray<ThreadSafe, Allocator>::holdStructure() const requires(ThreadSafe) {
	// Same courtesy the pin path pays: a few threads building views in a loop would
	// otherwise keep the array permanently held and compaction would never run.
	yieldToWriters();
	StructuralHold hold(mPinsCounter);
	// A change that begins from here on sees the hold and stands back. One already running
	// may have looked before the hold was there, and it is moving sectors right now.
	waitOutRelocation();
	return hold;
}

template<bool ThreadSafe, typename Allocator>
bool SectorsArray<ThreadSafe, Allocator>::tryClearImpl() requires(ThreadSafe) {
	// Announce, as tryDefragmentImpl() does: readers that hold nothing stand aside, so a
	// busy array is usually free by the next call rather than perpetually skipped.
	Threads::PinCounters::WriterIntent intent(mPinsCounter);
	if (mPinsCounter.hasAnyPins()) { return false; }

	auto lock = writeLock();
	StructuralEdit edit(*this);
	Relocation moving(*this);
	// Re-checked after the epoch is published, as everywhere else.
	if (mPinsCounter.hasAnyPins()) { return false; }

	clearImpl();
	mHasPendingClear.store(false, std::memory_order_release);
	return true;
}

template<bool ThreadSafe, typename Allocator>
void SectorsArray<ThreadSafe, Allocator>::eraseAsync(SectorId id, size_t count) requires(ThreadSafe) {
	// Note: Uses shared_lock for initial lookup, unique_lock for actual modification.
	// Early exit optimization if sector not found. Element deletion may be deferred.
	// Ids past the sparse map are not here, and INVALID_ID is one of them.
	const size_t capacity = mSparseMap.capacity();
	const size_t last = id < capacity ? id + std::min(count, capacity - id) : 0;
	for (size_t i = id; i < last; ++i) {
		eraseAsyncImpl(static_cast<SectorId>(i));
	}
}

template<bool ThreadSafe, typename Allocator>
bool SectorsArray<ThreadSafe, Allocator>::tryDefragmentImpl() requires(ThreadSafe) {
	// Announce the attempt even though we will not block on it: readers back off for a
	// bounded spin when a writer is waiting (see yieldToWriters), so an array that is
	// busy this time is usually free the next.
	Threads::PinCounters::WriterIntent intent(mPinsCounter);
	if (mPinsCounter.hasAnyPins()) {
		return false;
	}

	auto lock = writeLock();
	StructuralEdit edit(*this);
	Relocation moving(*this);
	// Re-checked after the epoch is published, as everywhere else: a pin taken in between
	// observes the odd epoch and retries, so it cannot be live across the relocation.
	if (mPinsCounter.hasAnyPins()) {
		return false;
	}
	defragmentImpl();
	return true;
}

template<bool ThreadSafe, typename Allocator>
uint32_t SectorsArray<ThreadSafe, Allocator>::aliveWordAfterMove(SectorId id) const noexcept requires(ThreadSafe) {
	for (;;) {
		waitOutRelocation();
		const auto epoch = mMoveEpoch.load(std::memory_order_acquire);
		const uint32_t alive = sampleAliveWord(id);
		if ((epoch & 1ull) && isMovingHere()) { return alive; }
		std::atomic_thread_fence(std::memory_order_acquire);
		if ((epoch & 1ull) == 0 && mMoveEpoch.load(std::memory_order_relaxed) == epoch) { return alive; }
	}
}

template<bool ThreadSafe, typename Allocator>
PinnedSector SectorsArray<ThreadSafe, Allocator>::pinSectorImpl(SectorId id) const requires(ThreadSafe) {
	yieldToWriters();
	for (;;) {
		const auto epoch = mStructEpoch.load(std::memory_order_seq_cst);
		if (epoch & 1ull) { cpuRelax(); continue; } // a writer is mid-edit

		const auto idx = mSparseMap.findIdx(id);
		if (idx == INVALID_IDX) { return PinnedSector{}; }

		// loadAliveWord rather than isAliveAt: idx can be stale relative to the live dense
		// arrays, and the snapshot is bounds-checked, returning "not alive" out of range.
		PinnedSector pin(mPinsCounter, id, dataAt(idx), loadAliveWord<ThreadSafe>(idx));
		if (mStructEpoch.load(std::memory_order_seq_cst) == epoch) { return pin; }
		// otherwise the pin is dropped by its destructor and we start over
	}
}

template<bool ThreadSafe, typename Allocator>
PinnedSector SectorsArray<ThreadSafe, Allocator>::pinSectorAtImpl(size_t idx) const requires(ThreadSafe) {
	yieldToWriters();
	for (;;) {
		const auto epoch = mStructEpoch.load(std::memory_order_seq_cst);
		if (epoch & 1ull) { cpuRelax(); continue; }

		const auto view = mDenseArrays.loadView();
		if (idx >= view.size) { return PinnedSector{}; }

		PinnedSector pin(mPinsCounter, loadId(view.ids, idx), dataAt(static_cast<uint32_t>(idx)),
		                 loadAliveAcquire(view.isAlive, idx));
		if (mStructEpoch.load(std::memory_order_seq_cst) == epoch) { return pin; }
	}
}

template<bool ThreadSafe, typename Allocator>
PinnedSector SectorsArray<ThreadSafe, Allocator>::pinBackSectorImpl() const requires(ThreadSafe) {
	yieldToWriters();
	for (;;) {
		const auto epoch = mStructEpoch.load(std::memory_order_seq_cst);
		if (epoch & 1ull) { cpuRelax(); continue; }

		const auto view = mDenseArrays.loadView();
		if (view.size == 0) { return PinnedSector{}; }
		const size_t idx = view.size - 1;

		PinnedSector pin(mPinsCounter, loadId(view.ids, idx), dataAt(static_cast<uint32_t>(idx)),
		                 loadAliveAcquire(view.isAlive, idx));
		if (mStructEpoch.load(std::memory_order_seq_cst) == epoch) { return pin; }
	}
}

template<bool ThreadSafe, typename Allocator>
void SectorsArray<ThreadSafe, Allocator>::shrinkToFitImpl() {
	const auto sz = sizeImpl();
	mAllocator.deallocate(sz, mAllocator.capacity());
	mDenseArrays.shrinkToFit(sz);
}

template<bool ThreadSafe, typename Allocator>
void SectorsArray<ThreadSafe, Allocator>::clearImpl() {
	auto sz = sizeImpl();
	if (sz) {
		if (!getLayout()->isTrivial()) {
			for (size_t i = 0; i < sz; ++i) {
				Sector::destroySectorData<ThreadSafe>(mAllocator.at(i), mDenseArrays.isAliveAt(i), getLayout());
			}
		}
		// Clear sparse map -- reset only the live slots (== the dense id set).
		// The remaining slots are already INVALID, so an O(sparseCapacity) fill
		// is wasteful when ids are sparse. Must run before mDenseArrays.clear().
		for (size_t i = 0; i < sz; ++i) {
			mSparseMap.set(mDenseArrays.idAt(i), INVALID_IDX);
		}
		mDenseArrays.clear(0);
		mPendingErase.clear();
		mHasPendingErase.store(false, std::memory_order_release);
		mSize.store(0, std::memory_order_relaxed);
		mDefragmentSize.store(0, std::memory_order_relaxed);
		// Note: retired memory is drained on destruction, not here
		// to avoid freeing memory while readers might still hold view pointers
	}
}

template<bool ThreadSafe, typename Allocator>
void SectorsArray<ThreadSafe, Allocator>::reserveImpl(uint32_t newCapacity) {
	if (mAllocator.capacity() < newCapacity) {
		mAllocator.allocate(newCapacity);
		mDenseArrays.reserve(newCapacity);
	}
	if (mSparseMap.capacity() < newCapacity) {
		mSparseMap.resize(newCapacity);
	}
	if constexpr (ThreadSafe) {
		if (newCapacity > 0) {
			mPinsCounter.reserve(newCapacity - 1);
		}
	}
}

template<bool ThreadSafe, typename Allocator>
size_t SectorsArray<ThreadSafe, Allocator>::findInsertPositionImpl(SectorId sectorId, size_t validSize) const {
	if (validSize == 0) return 0;
	if (mDenseArrays.idAt(validSize - 1) < sectorId) return validSize;
	if (mDenseArrays.idAt(0) >= sectorId) return 0;

	// Binary search. The previous form kept `right` as the answer and narrowed until
	// right-left == 1, which never inspected index 0 and so returned 1 instead of 0
	// when sectorId equalled idAt(0) -- landing a resurrected id *after* its own dead
	// dense entry and producing a duplicate. This is a plain lower_bound.
	size_t left = 0, right = validSize;
	while (left < right) {
		size_t mid = left + (right - left) / 2;
		if (mDenseArrays.idAt(mid) < sectorId) left = mid + 1;
		else right = mid;
	}
	return left;
}

template<bool ThreadSafe, typename Allocator>
typename SectorsArray<ThreadSafe, Allocator>::AcquiredSlot SectorsArray<ThreadSafe, Allocator>::tryAcquireSlotImpl(SectorId sectorId) {
	// Expand sparse map if needed
	if (sectorId >= mSparseMap.capacity()) [[unlikely]] {
		mSparseMap.resize(static_cast<size_t>(sectorId) + 1);
	}

	// Check if already exists (thread-safe read)
	if (const auto existing = mSparseMap.findIdx(sectorId); existing != INVALID_IDX) [[unlikely]] {
		return { existing, isDeadAt(existing) };
	}

	// Ensure chunk memory available
	auto sz = sizeImpl();
	mAllocator.allocate(sz + 1);

	const size_t pos = sz;
	const bool isAppend = (pos == 0) || (sectorId > mDenseArrays.idAt(pos - 1));

	if (isAppend) [[likely]] {
		return { appendSlotImpl(sectorId, sz), false };
	}

	const size_t insertPos = findInsertPositionImpl(sectorId, pos);

	// A deferred erase (erase(..., defragment=false) / eraseAsync) clears the sparse
	// slot but leaves the dense entry in place. Without this check the id would be
	// inserted a second time: the dense array would hold a duplicate (breaking the
	// sorted-ids invariant every binary search relies on) and the next defragmentImpl
	// would clear the sparse entry on behalf of the *dead* twin, orphaning the live
	// sector -- present when iterating, absent from every lookup.
	if (insertPos < pos && mDenseArrays.idAt(insertPos) == sectorId) [[unlikely]] {
		mSparseMap.set(sectorId, static_cast<uint32_t>(insertPos));
		return { insertPos, isDeadAt(insertPos) };
	}

	// Genuine middle insert: shiftRightImpl relocates every sector from insertPos on,
	// so nothing at all may be pinned. Decline instead of waiting here -- we hold the
	// write lock, and blocking on pins under it deadlocks any pin holder that needs
	// the shared lock again.
	Relocation moving(*this);
	if constexpr (ThreadSafe) {
		// Not asked again of a caller that has settled it: what is counted by now belongs to
		// a reader that stands waiting for the move to end, and declining would lose the insert.
		if (!moving.nested && mPinsCounter.hasAnyPins()) {
			return { kNoSlot, false };
		}
	}

	mDenseArrays.resize(sz + 1, sz);
	mSize.store(sz + 1, std::memory_order_relaxed);

	if (insertPos != sz) {
		shiftRightImpl(insertPos, 1);
	}

	mDenseArrays.setIdAt(insertPos, sectorId);
	mDenseArrays.setAliveAt(insertPos, 0);
	// Store data pointer + linear index (linearIdx written first, then data atomically)
	mSparseMap.set(sectorId, static_cast<uint32_t>(insertPos));

	mDenseArrays.storeView(sizeImpl());

	// Until its component is built the slot is a dead one, and each() counts on that.
	if constexpr (ThreadSafe) { incDefragmentSize(); }
	return { insertPos, ThreadSafe };
}

template<bool ThreadSafe, typename Allocator>
void SectorsArray<ThreadSafe, Allocator>::reserveBulkImpl(const BulkShape& shape) {
	const size_t size = sizeImpl() + shape.count;
	mAllocator.allocate(size);
	mDenseArrays.reserveToGrow(size);
	if (static_cast<size_t>(shape.maxId) >= mSparseMap.capacity()) {
		mSparseMap.resize(static_cast<size_t>(shape.maxId) + 1);
	}
}

template<bool ThreadSafe, typename Allocator>
void SectorsArray<ThreadSafe, Allocator>::eraseRangeImpl(size_t beginIdx, size_t count, bool defragment) {
	count = std::min(count, sizeImpl() - beginIdx);
	for (size_t i = beginIdx; i < beginIdx + count; ++i) {
		auto id = mDenseArrays.idAt(i);
		if (id < mSparseMap.capacity()) {
			mSparseMap.set(id, INVALID_IDX);
		}
		destroySectorAt(i);
	}

	if (defragment) {
		// Every slot of the range is dead and counted by now, and all of them go away here.
		const auto dead = mDefragmentSize.load(std::memory_order_relaxed);
		mDefragmentSize.store(dead - std::min(dead, static_cast<uint32_t>(count)), std::memory_order_relaxed);
		shiftLeftImpl(beginIdx + count, count);
		auto newSz = sizeImpl() - count;
		mSize.store(newSz, std::memory_order_relaxed);
		mDenseArrays.resize(newSz, newSz);
		mDenseArrays.storeView(newSz);
	}
}

template<bool ThreadSafe, typename Allocator>
bool SectorsArray<ThreadSafe, Allocator>::processPendingErasesImpl() requires(ThreadSafe) {
	if (!mPendingErase.empty()) {
		auto tmp = std::move(mPendingErase);
		mPendingErase.clear(); // moved-from vectors are only "valid but unspecified"
		mHasPendingErase.store(false, std::memory_order_release);
		std::sort(tmp.begin(), tmp.end());
		tmp.erase(std::unique(tmp.begin(), tmp.end()), tmp.end());

		for (auto id : tmp) {
			auto idx = findLinearIdxImpl(id);
			if (idx == INVALID_IDX) continue;

			if (mPinsCounter.canMoveSector(id)) {
				mSparseMap.set(id, INVALID_IDX);
				destroySectorAt(idx);
			} else {
				mPendingErase.push_back(id);
				mHasPendingErase.store(true, std::memory_order_release);
			}
		}
	}

	return needDefragment<false>();
}

template<bool ThreadSafe, typename Allocator>
void SectorsArray<ThreadSafe, Allocator>::defragmentImpl() {
	Relocation moving(*this);
	if constexpr (ThreadSafe) {
		// As in tryAcquireSlotImpl(): a caller that has settled it is not asked again.
		if (!moving.nested && mPinsCounter.hasAnyPins()) return;
	}

	size_t read = 0, write = 0, deleted = 0;
	const size_t n = sizeImpl();
	const bool isTrivial = getLayout()->isTrivial();

	while (read < n) {
		// Skip dead slots
		while (read < n && !Sector::isSectorAlive(mDenseArrays.isAliveAt(read))) {
			mSparseMap.set(mDenseArrays.idAt(read), INVALID_IDX);
			++read; ++deleted;
		}
		if (read >= n) break;

		// Find run of alive slots
		size_t runBeg = read;
		while (read < n && Sector::isSectorAlive(mDenseArrays.isAliveAt(read))) {
			++read;
		}
		const size_t runLen = read - runBeg;

		// Move run to write position
		if (write != runBeg) {
			if (isTrivial) {
				// Trivial types: fast memmove
			mAllocator.moveSectorsDataTrivial(write, runBeg, runLen);
			for (size_t i = 0; i < runLen; ++i) {
					mDenseArrays.setIdAt(write + i, mDenseArrays.idAt(runBeg + i));
					mDenseArrays.setAliveAt(write + i, mDenseArrays.isAliveAt(runBeg + i));
					mSparseMap.set(mDenseArrays.idAt(write + i), static_cast<uint32_t>(write + i));
				}
			} else {
				// Non-trivial types: proper move semantics for each sector
				// moveSectorData handles isAlive state, we just need to update id and sparse map
				for (size_t i = 0; i < runLen; ++i) {
					Sector::moveSectorData(
						mAllocator.at(runBeg + i), mDenseArrays.isAliveAt(runBeg + i),
						mAllocator.at(write + i), mDenseArrays.isAliveAt(write + i),
						getLayout());
					mDenseArrays.setIdAt(write + i, mDenseArrays.idAt(runBeg + i));
					mSparseMap.set(mDenseArrays.idAt(write + i), static_cast<uint32_t>(write + i));
				}
			}
		}
		write += runLen;
	}

	auto newSz = n - deleted;
	mSize.store(newSz, std::memory_order_relaxed);
	// Compaction drops every sector with no live component, so by construction there
	// are now zero dead slots. Subtracting `deleted` instead would let the counter
	// drift upward whenever a dead slot was resurrected (destroyComponent + re-add)
	// and never compacted, leaving needDefragment() permanently true.
	mDefragmentSize.store(0, std::memory_order_relaxed);
	mDenseArrays.resize(newSz, newSz);
	mDenseArrays.storeView(newSz);
	// Note: do NOT shrinkToFit() here. Compaction reclaims dead slots, but
	// keeping capacity avoids realloc churn on add/remove workloads that
	// defragment every frame. Callers that want memory returned to the OS
	// call shrinkToFit() explicitly.
}

#ifdef ECSS_COMPILED
extern template class SectorsArray<true, ChunksAllocator<8192>>;
extern template class SectorsArray<false, ChunksAllocator<8192>>;
#endif

} // namespace ecss::Memory
