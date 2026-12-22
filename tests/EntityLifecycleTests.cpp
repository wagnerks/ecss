// From destroyEntity() to the id being handed out again. The id goes back last, after every
// component and relation, so a new entity starts empty -- as long as one caller does the
// destroying. These tests stop one operation half way with a latch, let the rest of the program
// go on, and look at what the next owner of the id got.

#include <gtest/gtest.h>

#include <atomic>
#include <latch>
#include <map>
#include <thread>
#include <vector>

#include <ecss/Registry.h>

#include "LifetimeProbe.h"

using namespace ecss;
using namespace ecss::Memory;

namespace {
	struct Stop {
		std::latch reached{ 1 };
		std::latch resume{ 1 };
		void here() { reached.count_down(); resume.wait(); }
	};

	struct Value { int v; };
	struct Other { int v; };

	/// Stops the thread that destroys one, once.
	struct SlowToDie {
		~SlowToDie() { if (auto* stop = at.exchange(nullptr)) { stop->here(); } }
		static inline std::atomic<Stop*> at{ nullptr };
	};
}

// ------------------------------------------------------------------ one id, two destroyers

/// B asks whether the id is alive and is stopped. A destroys it, C is given the same id and
/// builds on it. B goes on -- and must find that its entity is gone, not destroy C's.
/// DISABLED_ because destroyEntity() has no single owner of the destruction yet: it fails.
TEST(EntityLifecycle, DISABLED_LateDestroyerDoesNotTakeTheNextOwnersEntity) {
	Registry<true> reg;
	const auto id = reg.takeEntity();
	reg.addComponent<Value>(id, Value{ 1 });

	Stop stop;
	static thread_local bool stopsHere = false;
	reg.setDestroyListener([](EntityId, void* context) {
		if (std::exchange(stopsHere, false)) { static_cast<Stop*>(context)->here(); }
	}, &stop);

	std::thread late([&] { stopsHere = true; reg.destroyEntity(id); });
	stop.reached.wait();

	reg.destroyEntity(id);
	const auto next = reg.takeEntity();
	const bool reissued = next == id;
	if (reissued) { reg.addComponent<Value>(next, Value{ 2 }); }
	stop.resume.count_down();
	late.join();

	// Either answer keeps the promise: the id was held back until both were done with it, or it
	// was handed out and left alone.
	if (reissued) {
		EXPECT_TRUE(reg.contains(next)) << "the id was freed under its new owner";
		EXPECT_TRUE(reg.hasComponent<Value>(next)) << "the new owner's component was destroyed";
	}
}

/// What holds today: the id is not free while any component of the old entity is still there.
TEST(EntityLifecycle, IdIsHeldUntilItsComponentsAreGone) {
	Registry<true> reg;
	reg.registerArray<Value>();
	reg.registerArray<SlowToDie>();
	const auto id = reg.takeEntity();
	reg.addComponent<Value>(id, Value{ 1 });
	reg.addComponent<SlowToDie>(id);

	Stop stop;
	std::thread destroyer([&] { SlowToDie::at = &stop; reg.destroyEntity(id); });
	stop.reached.wait();
	EXPECT_TRUE(reg.contains(id));
	std::vector<EntityId> taken;
	reg.takeEntities(200, taken);
	for (const auto other : taken) { EXPECT_NE(other, id); }
	stop.resume.count_down();
	destroyer.join();

	EXPECT_FALSE(reg.contains(id));
	const auto next = reg.takeEntity();
	EXPECT_EQ(next, id);
	EXPECT_FALSE(reg.hasComponent<Value>(next));
	EXPECT_FALSE(reg.hasComponent<SlowToDie>(next));
}

// ------------------------------------------------------------------ one call, one id, twice

template<class ModeTag>
struct BulkDestroy : ::testing::Test {};
using LifecycleModes = ::testing::Types<std::false_type, std::true_type>;
TYPED_TEST_SUITE(BulkDestroy, LifecycleModes);

TYPED_TEST(BulkDestroy, IdNamedTwiceIsDestroyedOnce) {
	Registry<TypeParam::value> reg;
	std::vector<EntityId> ids;
	reg.takeEntities(8, ids);
	for (const auto id : ids) { reg.template addComponent<Value>(id, Value{ static_cast<int>(id) }); }

	std::map<EntityId, int> told;
	reg.setDestroyListener([](EntityId id, void* context) {
		++(*static_cast<std::map<EntityId, int>*>(context))[id];
	}, &told);

	std::vector<EntityId> doomed{ ids[5], ids[2], ids[5], ids[2], ids[2] };
	reg.destroyEntities(doomed);

	EXPECT_EQ(told, (std::map<EntityId, int>{ { ids[2], 1 }, { ids[5], 1 } }))
		<< "whoever frees something in the listener frees it once per call";
	EXPECT_EQ(reg.template getComponentContainer<Value>()->getDefragmentationSize(), 2u);
	EXPECT_FALSE(reg.contains(ids[2]));
	EXPECT_FALSE(reg.contains(ids[5]));
	EXPECT_EQ(reg.getAllEntities().size(), 6u);
}

/// The count of dead slots decides when an array is compacted. One slot is one slot, however
/// many calls agreed that it is dead.
TYPED_TEST(BulkDestroy, DeadSlotIsCountedOnce) {
	Registry<TypeParam::value> reg;
	std::vector<EntityId> ids;
	reg.takeEntities(10, ids);
	for (const auto id : ids) { reg.template addComponent<Value>(id, Value{ 0 }); }
	auto* array = reg.template getComponentContainer<Value>();

	reg.template destroyComponent<Value>(ids[0]);
	reg.template destroyComponent<Value>(ids[1]);
	EXPECT_EQ(array->getDefragmentationSize(), 2u);
	reg.destroyEntity(ids[0]);
	std::vector<EntityId> rest{ ids[1] };
	reg.destroyEntities(rest);
	EXPECT_EQ(array->getDefragmentationSize(), 2u);
}

// ------------------------------------------------------------------ work left for later

/// An erase put off because of a pin names a sector by its entity id. Once that sector is dead
/// the wish is granted; the id may be somebody else's by the time the queue is read.
TEST(DeferredWork, ErasePutOffForOneEntityDoesNotHitTheNext) {
	for (const bool bulk : { false, true }) {
		Registry<true> reg;
		const auto id = reg.takeEntity();
		reg.addComponent<Value>(id, Value{ 1 });
		auto* array = reg.getComponentContainer<Value>();
		{
			const auto pin = reg.pinComponent<Value>(id);
			array->eraseAsync(id);
			ASSERT_TRUE(reg.hasComponent<Value>(id)) << "pinned, so it had to be put off";
		}
		if (bulk) { std::vector<EntityId> one{ id }; reg.destroyEntities(one); }
		else { reg.destroyEntity(id); }

		const auto next = reg.takeEntity();
		ASSERT_EQ(next, id);
		reg.addComponent<Value>(next, Value{ 2 });
		reg.update(true);
		ASSERT_TRUE(reg.hasComponent<Value>(next)) << "erased for a wish about the entity before it";
		EXPECT_EQ(reg.pinComponent<Value>(next)->v, 2);
	}
}

/// The same within one entity: the component was destroyed by hand and a new one put in.
TEST(DeferredWork, ErasePutOffForAComponentDoesNotHitItsReplacement) {
	Registry<true> reg;
	const auto id = reg.takeEntity();
	reg.addComponent<Value>(id, Value{ 1 });
	{
		const auto pin = reg.pinComponent<Value>(id);
		reg.getComponentContainer<Value>()->eraseAsync(id);
	}
	reg.destroyComponent<Value>(id);
	reg.addComponent<Value>(id, Value{ 2 });
	reg.update(true);
	EXPECT_TRUE(reg.hasComponent<Value>(id));
}

/// The deferred clear waits for busy arrays, so arrays finish on different update()s. Ids go
/// back at the end: whatever is alive then must not be left with an id that is free.
TEST(DeferredWork, ClearSpreadOverUpdatesFreesNoIdThatStillHasComponents) {
	Registry<true> reg;
	std::vector<EntityId> ids;
	reg.takeEntities(4, ids);
	for (const auto id : ids) {
		reg.addComponent<Value>(id, Value{ 1 });
		reg.addComponent<Other>(id, Other{ 1 });
	}
	EntityId made{};
	{
		auto busy = reg.view<Value>();
		reg.clearAsync();
		reg.update();
		ASSERT_FALSE(reg.hasComponent<Other>(ids[0]));
		ASSERT_TRUE(reg.hasComponent<Value>(ids[0])) << "a view is open on it";
		made = reg.takeEntity();
		reg.addComponent<Other>(made, Other{ 2 });
	}
	reg.update();
	reg.update();

	EXPECT_EQ(reg.contains(made), reg.hasComponent<Other>(made))
		<< "a component left alive under an id that is free: the next entity gets it";
	const auto next = reg.takeEntity();
	EXPECT_FALSE(reg.hasComponent<Value>(next));
	EXPECT_FALSE(reg.hasComponent<Other>(next));
}
