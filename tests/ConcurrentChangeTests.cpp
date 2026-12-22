// What one thread may see, or lose, while another changes the shape of the same array; and the
// bookkeeping of slots and ids that die and are used again.
#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <iterator>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include <ecss/CommandBuffer.h>
#include <ecss/Registry.h>

using namespace ecss;

namespace ConcurrentChange {
	using namespace std::chrono_literals;
	using Clock = std::chrono::steady_clock;
	using Array = Memory::SectorsArray<true>;

	struct Value { uint32_t v; };

	/// Unfinished for as long as its constructor sleeps.
	struct Slow {
		static constexpr uint32_t kReady = 42;
		explicit Slow(std::chrono::milliseconds time) : mark(1) { std::this_thread::sleep_for(time); mark = kReady; }
		uint32_t mark;
	};

	struct MoveOnly {
		explicit MoveOnly(int v) : value(std::make_unique<int>(v)) {}
		std::unique_ptr<int> value;
	};

	/// Runs @p fn on another thread. False if it is still not done after @p limit; that thread is
	/// then left behind, so what it uses must be static.
	template<class Fn>
	bool finishes(Fn fn, std::chrono::milliseconds limit = 5000ms) {
		auto done = std::make_shared<std::atomic<bool>>(false);
		std::thread([fn, done] { fn(); done->store(true); }).detach();
		for (const auto end = Clock::now() + limit; !done->load() && Clock::now() < end;) { std::this_thread::sleep_for(1ms); }
		return done->load();
	}

	/// Runs @p reader(thread) over and over on @p count threads while @p writer runs once here.
	template<class Reader, class Writer>
	void beside(int count, Reader reader, Writer writer) {
		std::atomic<bool> stop{ false };
		std::vector<std::thread> threads;
		for (int t = 0; t < count; ++t) { threads.emplace_back([&, t] { while (!stop.load()) { reader(t); } }); }
		writer();
		stop.store(true);
		for (auto& thread : threads) { thread.join(); }
	}

	void fillEven(Registry<>& reg, uint32_t count) {
		for (uint32_t i = 0; i < count; ++i) { reg.addComponent<Value>(i * 2, Value{ i * 2 }); }
	}

	// ----------------------------------------------------------------- sectors on the move

	TEST(ConcurrentChange, AViewNeverOpensInTheMiddleOfAnInsert) {
		constexpr uint32_t kCount = 60000;
		constexpr uint32_t kInserts = 600;
		Registry<> reg;
		fillEven(reg, kCount);

		std::atomic<uint64_t> wrong{ 0 }, seen{ 0 };
		beside(3, [&](int t) {
			const uint32_t from = 20000 + static_cast<uint32_t>(t) * 20000;
			for (auto [entity, value] : reg.view<Value>(Ranges<EntityId>(Ranges<EntityId>::Range(from, from + 200)))) {
				seen.fetch_add(1, std::memory_order_relaxed);
				if (value->v != entity) { wrong.fetch_add(1, std::memory_order_relaxed); }
			}
			std::this_thread::sleep_for(20us);
		}, [&] {
			for (uint32_t i = 0; i < kInserts; ++i) { reg.addComponent<Value>(i * 2 + 1, Value{ i * 2 + 1 }); }
		});

		EXPECT_GT(seen.load(), 0u);
		EXPECT_EQ(wrong.load(), 0u);
		// Nor does an insert get lost to a view that was only opening.
		EXPECT_EQ(reg.getComponentContainer<Value>()->size(), kCount + kInserts);
		for (uint32_t i = 0; i < kInserts; ++i) {
			const auto pinned = reg.pinComponent<Value>(i * 2 + 1);
			ASSERT_TRUE(pinned) << i;
			ASSERT_EQ(pinned->v, i * 2 + 1);
		}
	}

	TEST(ConcurrentChange, HasComponentIsRightWhileSectorsMove) {
		constexpr uint32_t kCount = 60000;
		Registry<> reg;
		fillEven(reg, kCount);

		std::atomic<uint64_t> missing{ 0 }, invented{ 0 };
		beside(3, [&](int t) {
			for (uint32_t i = 0; i < 1000; ++i) {
				const uint32_t id = (20000 + static_cast<uint32_t>(t) * 6000 + i * 74) % (kCount * 2) & ~1u;
				if (!reg.hasComponent<Value>(id)) { missing.fetch_add(1, std::memory_order_relaxed); }
				if (reg.hasComponent<Value>(id | 1u) && (id | 1u) > 2000) { invented.fetch_add(1, std::memory_order_relaxed); }
			}
		}, [&] {
			for (uint32_t i = 0; i < 600; ++i) { reg.addComponent<Value>(i * 2 + 1, Value{ 0 }); }
		});
		EXPECT_EQ(missing.load(), 0u);
		EXPECT_EQ(invented.load(), 0u);
	}

	/// A component that asks about its own array while the array is moving it.
	struct Curious {
		inline static Registry<>* reg = nullptr;
		Curious() = default;
		Curious(Curious&& other) noexcept : v(other.v) { ask(); }
		Curious& operator=(Curious&&) noexcept = default;
		~Curious() { ask(); }
		static void ask() { if (reg) { (void)reg->hasComponent<Curious>(1); } }
		uint32_t v = 0;
	};

	TEST(ConcurrentChange, AMovedComponentMayAskAboutItsOwnArray) {
		static Registry<> reg;
		Curious::reg = &reg;
		EXPECT_TRUE(finishes([] {
			for (const uint32_t id : { 2u, 4u, 6u, 1u }) { reg.addComponent<Curious>(id); }
			reg.destroyComponent<Curious>(2);
			reg.defragment();
			reg.clear();
		}));
		Curious::reg = nullptr;
	}

	TEST(ConcurrentChange, APinHoldsAgainstTryDefragment) {
		Registry<> reg;
		for (uint32_t i = 0; i < 3000; ++i) { reg.addComponent<Value>(i, Value{ i }); }
		auto* array = reg.getComponentContainer<Value>();

		std::atomic<uint64_t> wrong{ 0 };
		beside(4, [&](int t) {
			for (uint32_t i = 0; i < 200; ++i) {
				const uint32_t id = 1500 + (static_cast<uint32_t>(t) * 100 + i * 37) % 1400;
				const auto pinned = reg.pinComponent<Value>(id);
				for (int look = 0; pinned && look < 30; ++look) {
					if (pinned->v != id) { wrong.fetch_add(1, std::memory_order_relaxed); break; }
				}
			}
		}, [&] {
			for (const auto end = Clock::now() + 500ms; Clock::now() < end;) {
				for (uint32_t i = 0; i < 700; i += 7) { reg.destroyComponent<Value>(i); }
				array->tryDefragment();
				for (uint32_t i = 0; i < 700; i += 7) { reg.addComponent<Value>(i, Value{ i }); }
			}
		});
		EXPECT_EQ(wrong.load(), 0u);
	}

	TEST(ConcurrentChange, TwoArraysCopiedIntoEachOtherDoNotDeadlock) {
		static std::unique_ptr<Array> a(Array::create<Value>()), b(Array::create<Value>());
		for (uint32_t i = 0; i < 50; ++i) { a->push<Value>(i, Value{ i }); b->push<Value>(i, Value{ i }); }
		EXPECT_TRUE(finishes([] {
			std::thread other([] { for (int i = 0; i < 3000; ++i) { *a = *b; } });
			for (int i = 0; i < 3000; ++i) { *b = *a; }
			other.join();
		}, 20000ms));
	}

	// ------------------------------------------------- what need not wait for an open view

	TEST(ConcurrentChange, AnUnfinishedAppendIsNotGivenOut) {
		Registry<> reg;
		for (EntityId i = 0; i < 10; ++i) { reg.addComponent<Slow>(i, 0ms); }
		auto* array = reg.getComponentContainer<Slow>();
		std::thread writer([&] { reg.addComponent<Slow>(10, 200ms); });
		while (array->size() < 11) { std::this_thread::yield(); }

		int given = 0, unfinished = 0;
		reg.view<Slow>().each([&](Slow& slow) { ++given; unfinished += slow.mark != Slow::kReady; });
		writer.join();
		EXPECT_GE(given, 10);
		EXPECT_EQ(unfinished, 0);

		given = 0;
		reg.view<Slow>().each([&](Slow&) { ++given; });
		EXPECT_EQ(given, 11);
	}

	TEST(ConcurrentChange, AnUnfinishedReuseOfADeadSlotIsNotGivenOut) {
		Registry<> reg;
		for (EntityId i = 0; i < 10; ++i) { reg.addComponent<Slow>(i, 0ms); }
		reg.destroyComponent<Slow>(5);
		std::atomic<bool> started{ false };
		std::thread writer([&] { started = true; reg.addComponent<Slow>(5, 200ms); });
		while (!started) { std::this_thread::yield(); }
		std::this_thread::sleep_for(50ms);

		int unfinished = 0;
		reg.view<Slow>().each([&](Slow& slow) { unfinished += slow.mark != Slow::kReady; });
		writer.join();
		EXPECT_EQ(unfinished, 0);
	}

	TEST(ConcurrentChange, ABatchDestroyDoesNotWaitForAnOpenView) {
		static Registry<> reg;
		for (uint32_t i = 0; i < 100; ++i) { reg.addComponent<Value>(i, Value{ i }); }
		const auto hold = reg.getComponentContainer<Value>()->holdStructure();
		EXPECT_TRUE(finishes([] { std::vector<EntityId> ids{ 4, 3, 4, 100000, INVALID_ID }; reg.destroyComponent<Value>(ids); }));
		EXPECT_FALSE(reg.hasComponent<Value>(3));
		EXPECT_FALSE(reg.hasComponent<Value>(4));
		EXPECT_TRUE(reg.hasComponent<Value>(5));
	}

	TEST(ConcurrentChange, ABatchAboveEverythingStoredDoesNotWaitForAnOpenView) {
		static Registry<> reg;
		for (uint32_t i = 0; i < 100; ++i) { reg.addComponent<Value>(i, Value{ i }); }
		const auto hold = reg.getComponentContainer<Value>()->holdStructure();
		EXPECT_TRUE(finishes([] {
			std::vector<std::pair<EntityId, Value>> batch{ { 200, { 200 } }, { 201, { 201 } } };
			reg.insertBulk<Value>(batch.begin(), batch.end());
		}));
		EXPECT_TRUE(reg.hasComponent<Value>(201));
	}

	// ----------------------------------------------------------------------- put-off erases

	TEST(ConcurrentChange, APutOffEraseSparesWhatWasAddedAfterIt) {
		Registry<> reg;
		for (uint32_t i = 0; i < 10; ++i) { reg.addComponent<Value>(i, Value{ i }); }
		auto* array = reg.getComponentContainer<Value>();
		{ const auto pinned = reg.pinComponent<Value>(5); array->eraseAsync(5); array->eraseAsync(6, 1); }
		{ const auto pinned = reg.pinComponent<Value>(7); array->eraseAsync(7); }

		reg.addComponent<Value>(5, Value{ 555 });
		std::vector<std::pair<EntityId, Value>> batch{ { 7, { 777 } } };
		reg.insertBulk<Value>(batch.begin(), batch.end());
		reg.update();

		ASSERT_TRUE(reg.hasComponent<Value>(5));
		EXPECT_EQ(reg.pinComponent<Value>(5)->v, 555u);
		ASSERT_TRUE(reg.hasComponent<Value>(7));
		EXPECT_EQ(reg.pinComponent<Value>(7)->v, 777u);
		EXPECT_FALSE(reg.hasComponent<Value>(6));
	}

	TEST(ConcurrentChange, AMovedArrayCarriesOutItsPutOffErases) {
		Registry<> from, to;
		for (uint32_t i = 0; i < 10; ++i) { from.addComponent<Value>(i, Value{ i }); }
		auto* array = from.getComponentContainer<Value>();
		{ const auto pinned = from.pinComponent<Value>(5); array->eraseAsync(5); }
		to.insert<Value>(std::move(*array));
		EXPECT_FALSE(to.hasComponent<Value>(5));
		EXPECT_TRUE(to.hasComponent<Value>(6));
	}

	TEST(ConcurrentChange, EraseAsyncOfAnIdThatCannotBeErasesNothing) {
		static Registry<> reg;
		for (uint32_t i = 0; i < 10; ++i) { reg.addComponent<Value>(i, Value{ i }); }
		EXPECT_TRUE(finishes([] {
			auto* array = reg.getComponentContainer<Value>();
			array->eraseAsync(INVALID_ID);
			array->eraseAsync(INVALID_ID - 3, 100);
			array->eraseAsync(8, static_cast<size_t>(-1));   // to the end, not round it
		}));
		EXPECT_TRUE(reg.hasComponent<Value>(0));
		EXPECT_TRUE(reg.hasComponent<Value>(7));
		EXPECT_FALSE(reg.hasComponent<Value>(8));
		EXPECT_FALSE(reg.hasComponent<Value>(9));
	}

	// ------------------------------------------------------------------ slots used again

	template<class Reg> class SlotReuse : public ::testing::Test {};
	using BothRegistries = ::testing::Types<Registry<true>, Registry<false>>;
	TYPED_TEST_SUITE(SlotReuse, BothRegistries);

	TYPED_TEST(SlotReuse, AnIdUsedAgainInItsPlaceLeavesNothingToCompact) {
		TypeParam reg;
		for (uint32_t i = 0; i < 100; ++i) { reg.template addComponent<Value>(i, Value{ i }); }
		auto* array = reg.template getComponentContainer<Value>();
		for (uint32_t round = 0; round < 15; ++round) {
			reg.template destroyComponent<Value>(50);
			EXPECT_EQ(array->getDefragmentationSize(), 1u);
			reg.template addComponent<Value>(50, Value{ round });
			EXPECT_EQ(array->getDefragmentationSize(), 0u);
		}
		reg.template destroyComponent<Value>(50);
		std::vector<std::pair<EntityId, Value>> batch{ { 20, { 1 } }, { 50, { 2 } } };
		reg.template insertBulk<Value>(batch.begin(), batch.end());
		EXPECT_EQ(array->getDefragmentationSize(), 0u);
		EXPECT_EQ(array->size(), 100u);
	}

	TYPED_TEST(SlotReuse, AMiddleInsertIsNotLeftCountedAsDead) {
		TypeParam reg;
		for (uint32_t i = 0; i < 10; ++i) { reg.template addComponent<Value>(i * 2, Value{ i }); }
		reg.template addComponent<Value>(5, Value{ 5 });
		EXPECT_EQ(reg.template getComponentContainer<Value>()->getDefragmentationSize(), 0u);
		int count = 0;
		reg.template view<Value>().each([&](Value&) { ++count; });
		EXPECT_EQ(count, 11);
	}

	template<class Mode> class ErasedIds : public ::testing::Test {};
	using BothModes = ::testing::Types<std::true_type, std::false_type>;
	TYPED_TEST_SUITE(ErasedIds, BothModes);

	TYPED_TEST(ErasedIds, StayErasedWhenSectorsMove) {
		using Sectors = Memory::SectorsArray<TypeParam::value>;
		std::unique_ptr<Sectors> array(Sectors::template create<Value>());
		for (uint32_t i = 0; i < 10; ++i) { array->template push<Value>(i * 2, Value{ i * 2 }); }
		array->erase(5);                                      // the sector of id 10, its slot left
		ASSERT_FALSE(array->containsSector(10));

		array->template push<Value>(1, Value{ 1 });           // moves it right
		EXPECT_FALSE(array->containsSector(10));
		array->erase(0, 1, true);                             // moves it left
		EXPECT_FALSE(array->containsSector(10));

		std::unique_ptr<Sectors> other(Sectors::template create<Value>());
		*other = *array;
		EXPECT_FALSE(other->containsSector(10));
		EXPECT_TRUE(other->containsSector(12));
		*other = std::move(*array);
		EXPECT_FALSE(other->containsSector(10));
		EXPECT_TRUE(other->containsSector(12));

		other->template push<Value>(10, Value{ 100 });        // and comes back once
		EXPECT_TRUE(other->containsSector(10));
		EXPECT_EQ(other->getDefragmentationSize(), 0u);
		EXPECT_EQ(other->size(), 10u);
	}

	TYPED_TEST(ErasedIds, ALoopOfErasesReachesTheEnd) {
		using Sectors = Memory::SectorsArray<TypeParam::value>;
		for (const bool defragment : { false, true }) {
			std::unique_ptr<Sectors> array(Sectors::template create<Value>());
			for (uint32_t i = 0; i < 10; ++i) { array->template push<Value>(i, Value{ i }); }
			int steps = 0;
			for (auto it = array->begin(); it != array->end() && steps < 100; ++steps) { it = array->erase(it, defragment); }
			EXPECT_EQ(steps, 10);
			for (uint32_t i = 0; i < 10; ++i) { EXPECT_FALSE(array->containsSector(i)); }
		}
	}

	// --------------------------------------------------------------------------- batches

	TYPED_TEST(SlotReuse, SmallBatchesDoNotReallocateEveryTime) {
		TypeParam reg;
		std::vector<std::pair<EntityId, Value>> batch;
		uint32_t id = 0;
		const auto add = [&](uint32_t count) {
			batch.clear();
			for (uint32_t i = 0; i < count; ++i, ++id) { batch.push_back({ id, { id } }); }
			reg.template insertBulk<Value>(batch.begin(), batch.end());
		};
		add(10000);
		auto* array = reg.template getComponentContainer<Value>();
		size_t moved = 0;
		const void* before = &array->getIsAliveRef(0);
		for (int i = 0; i < 300; ++i) {
			add(10);
			const void* now = &array->getIsAliveRef(0);
			moved += now != before;
			before = now;
		}
		EXPECT_LE(moved, 2u);
	}

	TYPED_TEST(SlotReuse, ABatchTakesComponentsThatOnlyMove) {
		TypeParam reg;
		uint32_t next = 0;
		reg.template addComponents<MoveOnly>([&]() -> std::pair<EntityId, MoveOnly> {
			const uint32_t i = next++;
			return { i < 10 ? i * 2 : INVALID_ID, MoveOnly(static_cast<int>(i)) };
		});
		std::vector<std::pair<EntityId, MoveOnly>> middle;
		middle.emplace_back(7, MoveOnly(70));
		middle.emplace_back(3, MoveOnly(30));
		reg.template insertBulk<MoveOnly>(std::make_move_iterator(middle.begin()), std::make_move_iterator(middle.end()));

		std::vector<int> values;
		reg.template view<MoveOnly>().each([&](MoveOnly& m) { values.push_back(*m.value); });
		EXPECT_EQ(values, (std::vector<int>{ 0, 1, 30, 2, 3, 70, 4, 5, 6, 7, 8, 9 }));
	}

	TEST(ConcurrentChange, ACommandBufferTakesComponentsThatOnlyMove) {
		Registry<> reg;
		CommandBuffer<> commands;
		commands.addComponent<MoveOnly>(1, 10);
		commands.addComponent<MoveOnly>(2, 20);
		commands.apply(reg);
		commands.addComponent<MoveOnly>(3, 30);
		commands.addComponent<MoveOnly>(3, 31);
		commands.destroyComponent<MoveOnly>(1);
		commands.apply(reg);
		EXPECT_FALSE(reg.hasComponent<MoveOnly>(1));
		EXPECT_EQ(*reg.pinComponent<MoveOnly>(2)->value, 20);
		EXPECT_EQ(*reg.pinComponent<MoveOnly>(3)->value, 31);
	}

	// ------------------------------------------------------------------------------- ids

	TEST(ConcurrentChange, IdsStayDenseWhenManyThreadsTakeThem) {
		IdSet<EntityId, true> ids;
		constexpr int kThreads = 8;
		constexpr uint32_t kEach = 30000;
		std::vector<std::thread> threads;
		std::vector<uint32_t> highest(kThreads, 0);
		for (int t = 0; t < kThreads; ++t) {
			threads.emplace_back([&, t] { for (uint32_t i = 0; i < kEach; ++i) { highest[t] = std::max(highest[t], ids.take()); } });
		}
		for (auto& thread : threads) { thread.join(); }
		EXPECT_EQ(ids.size(), kThreads * size_t{ kEach });
		EXPECT_LT(*std::max_element(highest.begin(), highest.end()), kThreads * kEach + 1024);
	}

	TEST(ConcurrentChange, OneThreadAfterManyGetsAscendingIdsAgain) {
		IdSet<EntityId, true> ids;
		std::vector<std::thread> threads;
		for (int t = 0; t < 8; ++t) { threads.emplace_back([&] { for (int i = 0; i < 20000; ++i) { ids.take(); } }); }
		for (auto& thread : threads) { thread.join(); }

		// What the many left unfilled is within one window; past it the order is strict.
		for (int i = 0; i < 1024; ++i) { ids.take(); }
		EntityId last = ids.take();
		for (int i = 0; i < 100000; ++i) {
			const auto id = ids.take();
			ASSERT_EQ(id, last + 1);
			last = id;
		}
	}

	TEST(ConcurrentChange, AnIdGivenBackIsFoundAgain) {
		IdSet<EntityId, true> ids;
		constexpr int kThreads = 8;
		std::vector<std::thread> threads;
		for (int t = 0; t < kThreads; ++t) {
			threads.emplace_back([&, t] {
				std::vector<EntityId> mine;
				uint32_t random = 12345u + static_cast<uint32_t>(t);
				for (int i = 0; i < 40000; ++i) {
					random = random * 1664525u + 1013904223u;
					if (mine.size() < 500 || (random >> 16) % 2) { mine.push_back(ids.take()); }
					else { std::swap(mine[(random >> 8) % mine.size()], mine.back()); ids.erase(mine.back()); mine.pop_back(); }
				}
				for (const auto id : mine) { ids.erase(id); }
			});
		}
		for (auto& thread : threads) { thread.join(); }
		ASSERT_EQ(ids.size(), 0u);
		uint32_t highest = 0;
		for (uint32_t i = 0; i < 100000; ++i) { highest = std::max(highest, ids.take()); }
		EXPECT_LT(highest, 100000u + 1024u);
	}
}
