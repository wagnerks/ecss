// How long a lock-free reader may keep what it loaded. A buffer that is replaced goes to a
// RetireBin and is freed by the third tick() after that -- a count of calls, which knows nothing
// about readers. These tests stop a reader between loading a snapshot and using it, replace the
// snapshot, tick, and let the reader go on. Threads meet at latches; nothing here sleeps.
//
// Two kinds:
//   - within the grace period the reader is safe. That is the promise as it stands, and these run.
//   - past it the memory is gone under the reader. Those say what the library should promise and
//     does not yet, so they are DISABLED_ -- each fails today. Run them with
//     --gtest_also_run_disabled_tests; under AddressSanitizer the reader really does go on, and
//     the report names the read. Tying reclamation to readers instead of calls enables them.

#include <gtest/gtest.h>

#include <array>
#include <atomic>
#include <functional>
#include <latch>
#include <memory>
#include <thread>
#include <utility>
#include <vector>

#include <ecss/Registry.h>

#include "LifetimeProbe.h"

using namespace ecss;
using namespace ecss::Memory;

namespace {
	/// A reader that stops and waits to be let go on.
	struct Stop {
		std::latch reached{ 1 };
		std::latch resume{ 1 };
		void here() { reached.count_down(); resume.wait(); }
	};

	/// ChunksAllocator that calls back once, right after a chunk table has been loaded and
	/// before the caller has done anything with it. The hook belongs to the thread that set it.
	template<uint32_t Capacity>
	struct HookAllocator : ChunksAllocator<Capacity> {
		using Base = ChunksAllocator<Capacity>;

		typename Base::ChunksView loadChunks() const noexcept {
			const auto view = Base::loadChunks();
			if (onLoad) { std::exchange(onLoad, nullptr)(); }
			return view;
		}

		static inline thread_local std::function<void()> onLoad;
	};

	struct Value { int v; };
	struct Other { int v; };

	using SmallRegistry = Registry<true, ChunksAllocator<4>>;
	using HookedRegistry = Registry<true, HookAllocator<4>>;

	template<class Reg>
	std::vector<EntityId> fill(Reg& reg, size_t count) {
		std::vector<EntityId> ids;
		reg.takeEntities(count, ids);
		for (const auto id : ids) { reg.template addComponent<Value>(id, Value{ static_cast<int>(id) }); }
		return ids;
	}

	/// Appends far enough that every buffer of the array is replaced at least once.
	template<class Reg>
	void outgrow(Reg& reg) { fill(reg, 500); }

	/// Past the grace period a stopped reader may only go on where a sanitizer will catch it, or
	/// where nothing was freed after all.
	bool mayGoOn(size_t freed) { return ECSS_TEST_ASAN || freed == 0; }
}

// ------------------------------------------------------------------ the three tables on their own
//
// hasComponent() is two of these reads and nothing else -- the sparse entry, then the liveness
// word -- with no pin and no hold around them.

TEST(SnapshotLifetime, SparseSnapshotLastsTwoTicks) {
	Memory::detail::SparseMap<true> map;
	map.resize(16);
	map.set(3, 33);
	const auto old = map.loadView();

	map.resize(4096);
	ASSERT_NE(map.loadView().data, old.data) << "the table did not move, so nothing is tested";
	EXPECT_EQ(map.tickRetired(), 0u);
	EXPECT_EQ(map.tickRetired(), 0u);
	EXPECT_EQ(old.data[3], 33u);
	EXPECT_EQ(map.findIdx(3), 33u);
}

TEST(SnapshotLifetime, DISABLED_SparseSnapshotLastsAsLongAsItsReader) {
	Memory::detail::SparseMap<true> map;
	map.resize(16);
	map.set(3, 33);
	const auto old = map.loadView();
	map.resize(4096);
	size_t freed = 0;
	for (int i = 0; i < 3; ++i) { freed += map.tickRetired(); }
	EXPECT_EQ(freed, 0u) << "the table this reader is looking at was freed";
	if (mayGoOn(freed)) { EXPECT_EQ(old.data[3], 33u); }
}

TEST(SnapshotLifetime, DenseSnapshotLastsTwoTicks) {
	Memory::detail::DenseArrays<true> dense;
	dense.pushBack(7, 1u);
	dense.storeView(1);
	const auto old = dense.loadView();

	dense.reserve(4096);
	ASSERT_NE(dense.loadView().isAlive, old.isAlive);
	EXPECT_EQ(dense.tickRetired(), 0u);
	EXPECT_EQ(dense.tickRetired(), 0u);
	EXPECT_EQ(old.ids[0], 7u);
	EXPECT_EQ(old.isAlive[0], 1u);
}

TEST(SnapshotLifetime, DISABLED_DenseSnapshotLastsAsLongAsItsReader) {
	Memory::detail::DenseArrays<true> dense;
	dense.pushBack(7, 1u);
	dense.storeView(1);
	const auto old = dense.loadView();
	dense.reserve(4096);
	size_t freed = 0;
	for (int i = 0; i < 3; ++i) { freed += dense.tickRetired(); }
	EXPECT_EQ(freed, 0u) << "the ids and liveness words this reader is looking at were freed";
	if (mayGoOn(freed)) { EXPECT_EQ(old.ids[0], 7u); }
}

// ------------------------------------------------------------------ a view
//
// Its hold stops compaction. It does not stop growth, and growth replaces all three tables.

namespace {
	/// One reader stopped on its first element while the array is outgrown and @p maintain runs.
	/// @return what @p maintain freed, and the values the reader saw (empty if not let go on).
	std::pair<size_t, std::vector<int>> stopInsideAView(const std::function<size_t(SmallRegistry&)>& maintain) {
		SmallRegistry reg;
		const auto ids = fill(reg, 10);
		Stop stop;
		std::atomic<bool> goOn{ true };
		std::vector<int> seen;

		std::thread reader([&] {
			auto view = reg.view<Value>();
			auto it = view.begin();
			stop.here();
			if (!goOn) { return; }
			for (; it != view.end(); ++it) { seen.push_back(std::get<1>(*it)->v); }
		});
		stop.reached.wait();
		outgrow(reg);
		const size_t freed = maintain(reg);
		goOn = mayGoOn(freed);
		stop.resume.count_down();
		reader.join();
		return { freed, seen };
	}

	const std::vector<int> kFirstTen{ 0, 1, 2, 3, 4, 5, 6, 7, 8, 9 };
}

TEST(SnapshotLifetime, ViewGoesOnAfterTwoTicks) {
	const auto [freed, seen] = stopInsideAView([](auto& reg) { return reg.tick() + reg.tick(); });
	EXPECT_EQ(freed, 0u);
	EXPECT_EQ(seen, kFirstTen);
}

TEST(SnapshotLifetime, DISABLED_ViewGoesOnAfterThreeTicks) {
	const auto [freed, seen] = stopInsideAView([](auto& reg) { return reg.tick() + reg.tick() + reg.tick(); });
	EXPECT_EQ(freed, 0u) << "buffers an open view is walking were freed";
	EXPECT_EQ(seen, kFirstTen);
}

/// Three systems that each call update() once in a frame are three ticks in one frame.
TEST(SnapshotLifetime, DISABLED_ViewGoesOnAfterOneUpdateFromEachOfThreeThreads) {
	const auto [freed, seen] = stopInsideAView([](auto& reg) {
		std::atomic<size_t> total{ 0 };
		std::vector<std::thread> systems;
		for (int i = 0; i < 3; ++i) { systems.emplace_back([&] { total += reg.tick(); }); }
		for (auto& t : systems) { t.join(); }
		return total.load();
	});
	EXPECT_EQ(freed, 0u) << "the grace period went by within one frame";
	EXPECT_EQ(seen, kFirstTen);
}

/// The same with no second thread at all: a loop that adds as it goes and calls update().
TEST(SnapshotLifetime, DISABLED_LoopThatAppendsAndUpdatesGoesOn) {
	SmallRegistry reg;
	fill(reg, 10);
	size_t freed = 0;
	std::vector<int> seen;
	{
		auto view = reg.view<Value>();
		for (auto it = view.begin(); it != view.end(); ++it) {
			seen.push_back(std::get<1>(*it)->v);
			if (seen.size() == 1) {
				outgrow(reg);
				for (int i = 0; i < 3; ++i) { freed += reg.tick(); }
			}
			if (!mayGoOn(freed)) { break; }
		}
	}
	EXPECT_EQ(freed, 0u) << "buffers the loop is walking were freed";
	EXPECT_EQ(seen, kFirstTen);
}

// ------------------------------------------------------------------ pinComponent
//
// The address is worked out from the chunk table before the pin exists, so nothing holds the
// table during that step -- and an append does not wait for pins anyway.

namespace {
	/// A reader stopped inside pinComponent(), holding a chunk table and no pin yet. It cannot
	/// be called off from there, so past the grace period this is only for a sanitizer build.
	std::pair<size_t, int> stopInsidePin(int ticks) {
		HookedRegistry reg;
		const auto ids = fill(reg, 10);
		Stop stop;
		int seen = -1;

		std::thread reader([&] {
			HookAllocator<4>::onLoad = [&] { stop.here(); };
			if (const auto pin = reg.pinComponent<Value>(ids[6])) { seen = pin.get()->v; }
		});
		stop.reached.wait();
		outgrow(reg);
		size_t freed = 0;
		for (int i = 0; i < ticks; ++i) { freed += reg.tick(); }
		stop.resume.count_down();
		reader.join();
		return { freed, seen };
	}
}

TEST(SnapshotLifetime, PinTakenAcrossTwoTicks) {
	const auto [freed, seen] = stopInsidePin(2);
	EXPECT_EQ(freed, 0u);
	EXPECT_EQ(seen, 6);
}

TEST(SnapshotLifetime, DISABLED_PinTakenAcrossThreeTicks) {
	const auto [freed, seen] = stopInsidePin(3);
	EXPECT_EQ(freed, 0u) << "the chunk table the pin was being worked out from was freed";
	EXPECT_EQ(seen, 6);
}

// ------------------------------------------------------------------ the list of arrays
//
// destroyEntity(), destroyEntities(), update(), tick(), clear() and defragment() walk the
// published list of arrays, and can stay on one entry for as long as a pin or a destructor takes.
// Registering a type replaces the list.

namespace {
	struct SlowToDie {
		~SlowToDie() { if (auto* stop = at.exchange(nullptr)) { stop->here(); } }
		static inline std::atomic<Stop*> at{ nullptr };
	};
	struct After { int v; };
	template<int> struct Late { int v; };

	/// destroyEntity() stopped in the first array it visits while types are registered.
	/// @return what the ticks freed, and whether the entity's component in the array after
	///         that one was destroyed.
	std::pair<size_t, bool> stopInsideDestroyEntity(int ticks) {
		SmallRegistry reg;
		reg.registerArray<SlowToDie>();
		reg.registerArray<After>();
		const auto id = reg.takeEntity();
		reg.addComponent<SlowToDie>(id);
		reg.addComponent<After>(id, After{ 1 });

		Stop stop;
		std::thread destroyer([&] {
			SlowToDie::at = &stop;
			reg.destroyEntity(id);
		});
		stop.reached.wait();
		reg.registerArray<Late<0>>();
		reg.registerArray<Late<1>>();
		size_t freed = 0;
		for (int i = 0; i < ticks; ++i) { freed += reg.tick(); }
		stop.resume.count_down();
		destroyer.join();
		return { freed, !reg.hasComponent<After>(id) && !reg.contains(id) };
	}
}

TEST(SnapshotLifetime, ListOfArraysWalkedAcrossTwoTicks) {
	const auto [freed, destroyed] = stopInsideDestroyEntity(2);
	EXPECT_EQ(freed, 0u);
	EXPECT_TRUE(destroyed);
}

TEST(SnapshotLifetime, DISABLED_ListOfArraysWalkedAcrossThreeTicks) {
	const auto [freed, destroyed] = stopInsideDestroyEntity(3);
	EXPECT_EQ(freed, 0u) << "the list destroyEntity() is walking was freed";
	EXPECT_TRUE(destroyed);
}

// ------------------------------------------------------------------ what a hold does cover

namespace {
	struct ViewTag {};
	using Probe = ecss_test::Copyable<ViewTag>;
	using ProbeLog = ecss_test::Ledger<ViewTag>;
}

/// A view takes its size and its chunk table and holds the array. A compaction that gets in
/// before the hold leaves a size that counts slots the array no longer has.
TEST(ViewHold, CompactionWhileAViewIsBeingOpened) {
	ProbeLog::reset();
	{
		HookedRegistry reg;
		reg.setDefragmentThreshold<Probe>(0.f);
		std::vector<EntityId> ids;
		reg.takeEntities(8, ids);
		for (const auto id : ids) { reg.addComponent<Probe>(id, static_cast<int>(id)); }

		Stop stop;
		std::vector<int> seen;
		size_t dead = 0;
		std::thread reader([&] {
			HookAllocator<4>::onLoad = [&] { stop.here(); };
			auto view = reg.view<Probe>();
			view.each([&](Probe& p) {
				if (ProbeLog::isAlive(&p)) { seen.push_back(p.value); }
				else { ++dead; }
			});
		});
		stop.reached.wait();
		for (size_t i = 0; i < 4; ++i) { reg.destroyEntity(ids[i]); }
		reg.update(true);
		stop.resume.count_down();
		reader.join();

		EXPECT_EQ(dead, 0u) << "the view handed out components that do not exist";
		EXPECT_EQ(seen, (std::vector<int>{ 4, 5, 6, 7 }));
	}
	EXPECT_EQ(ProbeLog::errors, 0u);
}

/// The hold is on every array the view names, also on one that had memory but nothing in it when
/// the view was opened: components added there meanwhile are handed out like any others.
TEST(ViewHold, RangedViewHoldsAnArrayThatWasEmpty) {
	SmallRegistry reg;
	reg.setDefragmentThreshold<Other>(0.f);
	reg.reserve<Other>(4);
	const auto ids = fill(reg, 4);

	auto view = reg.view<Value, Other>(Ranges<EntityId>(Ranges<EntityId>::Range{ ids.front(), ids.back() + 1 }));
	reg.addComponent<Other>(ids[0], Other{ 10 });
	reg.addComponent<Other>(ids[1], Other{ 11 });
	const Other* second = nullptr;
	for (auto [id, value, other] : view) {
		if (id == ids[1]) { second = other; }
	}
	ASSERT_NE(second, nullptr);
	ASSERT_EQ(second->v, 11);

	reg.destroyComponent<Other>(ids[0]);
	reg.update(true);
	const auto* array = reg.getComponentContainer<Other>();
	EXPECT_EQ(reinterpret_cast<const std::byte*>(second), array->findSectorData(ids[1]))
		<< "compacted under an open view: its pointer names a slot the component has left";
}
