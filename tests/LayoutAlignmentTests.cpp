// Where a component lands in memory, for every layout the library accepts: the base of each
// chunk, the stride from sector to sector and the offsets inside a grouped sector. What it does
// not accept -- alignas past max_align_t, a sector past 64 KB -- is refused at compile time, and
// tests/compile_fail/ checks that the refusal is there and says why.

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <new>
#include <string>
#include <vector>

#include <ecss/Registry.h>

#include "LifetimeProbe.h"

using namespace ecss;
using namespace ecss::Memory;

namespace {
	template<class T>
	bool alignedFor(const void* p) { return reinterpret_cast<std::uintptr_t>(p) % alignof(T) == 0; }

	struct Byte { std::uint8_t v; };
	struct Half { std::uint16_t v; };
	struct alignas(std::max_align_t) Widest { std::array<std::uint8_t, alignof(std::max_align_t)> v; };
	struct Text { std::string v; };

	/// Counts every construction and destruction that happened at a misaligned address, so a
	/// relocation through a wrong slot is caught even if nothing looks at the slot afterwards.
	struct alignas(std::max_align_t) SelfChecked {
		explicit SelfChecked(int x = 0) : v(x) { check(); }
		SelfChecked(const SelfChecked& o) : v(o.v) { check(); }
		SelfChecked(SelfChecked&& o) noexcept : v(o.v) { check(); }
		SelfChecked& operator=(const SelfChecked&) = default;
		~SelfChecked() { check(); }

		void check() const { if (!alignedFor<SelfChecked>(this)) { ++misaligned; } }

		int v;
		static inline int misaligned = 0;
	};

	/// Four sectors a chunk, so forty of them cross ten chunk boundaries.
	using SmallChunks = ChunksAllocator<4>;
}

template<class ModeTag>
struct LayoutAlignment : ::testing::Test {
	static constexpr bool kThreadSafe = ModeTag::value;
	using Array = SectorsArray<kThreadSafe, SmallChunks>;

	static std::unique_ptr<Array> make() {
		return std::unique_ptr<Array>(Array::template create<Byte, Widest, Half, SelfChecked, Text>());
	}

	static void put(Array& arr, SectorId id) {
		arr.template emplace<Byte>(id, Byte{ static_cast<std::uint8_t>(id) });
		Widest w{};
		w.v.fill(static_cast<std::uint8_t>(id + 1));
		arr.template emplace<Widest>(id, w);
		arr.template emplace<Half>(id, Half{ static_cast<std::uint16_t>(id * 3) });
		arr.template emplace<SelfChecked>(id, static_cast<int>(id * 7));
		arr.template emplace<Text>(id, Text{ "text of entity " + std::to_string(id) });
	}

	template<class T, class Arr>
	static const T* get(const Arr& arr, SectorId id) {
		const auto* p = Sector::getComponent<T>(arr.findSectorData(id), arr.getIsAlive(id), arr.getLayout());
		EXPECT_NE(p, nullptr) << "entity " << id;
		EXPECT_TRUE(alignedFor<T>(p)) << "entity " << id << " at " << p;
		return p;
	}

	template<class Arr>
	static void check(const Arr& arr, const std::vector<SectorId>& ids) {
		ASSERT_EQ(arr.size(), ids.size());
		for (const auto id : ids) {
			EXPECT_EQ(get<Byte>(arr, id)->v, static_cast<std::uint8_t>(id));
			EXPECT_EQ(get<Widest>(arr, id)->v.back(), static_cast<std::uint8_t>(id + 1));
			EXPECT_EQ(get<Half>(arr, id)->v, static_cast<std::uint16_t>(id * 3));
			EXPECT_EQ(get<SelfChecked>(arr, id)->v, static_cast<int>(id * 7));
			EXPECT_EQ(get<Text>(arr, id)->v, "text of entity " + std::to_string(id));
		}

		// Every chunk's own base, and the step to the next sector, not only the slots in use.
		const auto chunks = arr.loadChunks();
		const auto& layout = *arr.getLayout();
		EXPECT_EQ(layout.getTotalSize() % alignof(std::max_align_t), 0u);
		EXPECT_EQ(chunks.sectorSize, layout.getTotalSize());
		for (size_t c = 0; c < chunks.count; ++c) {
			EXPECT_TRUE(alignedFor<std::max_align_t>(chunks.chunks[c])) << "chunk " << c;
		}
	}
};

using Modes = ::testing::Types<std::false_type, std::true_type>;
TYPED_TEST_SUITE(LayoutAlignment, Modes);

TYPED_TEST(LayoutAlignment, HoldsThroughEveryStructuralChange) {
	using Fix = LayoutAlignment<TypeParam>;
	SelfChecked::misaligned = 0;
	{
		auto arr = Fix::make();
		std::vector<SectorId> ids;

		// Appends, then ids that land in the middle and shift everything after them.
		for (SectorId id = 0; id < 80; id += 2) { Fix::put(*arr, id); }
		for (SectorId id = 79; id > 40; id -= 2) { Fix::put(*arr, id); }
		for (SectorId id = 0; id <= 40; id += 2) { ids.push_back(id); }
		for (SectorId id = 41; id < 80; ++id) { ids.push_back(id); }
		Fix::check(*arr, ids);

		// Erase with the gap closed, then dead slots closed by compaction.
		arr->erase(3, 5, true);
		ids.erase(ids.begin() + 3, ids.begin() + 8);
		Fix::check(*arr, ids);

		arr->erase(10);
		arr->erase(17);
		arr->defragment();
		ids.erase(ids.begin() + 17);
		ids.erase(ids.begin() + 10);
		Fix::check(*arr, ids);

		// Copies: the same chunk size, and one where every sector changes its place in a chunk.
		const auto same = std::make_unique<typename Fix::Array>(*arr);
		Fix::check(*same, ids);
		using Other = SectorsArray<Fix::kThreadSafe, ChunksAllocator<16>>;
		auto wider = std::make_unique<Other>(*arr);
		Fix::check(*wider, ids);

		// Moves, likewise.
		const auto moved = std::make_unique<typename Fix::Array>(std::move(*arr));
		Fix::check(*moved, ids);
		const auto narrowed = std::make_unique<typename Fix::Array>(std::move(*wider));
		Fix::check(*narrowed, ids);
	}
	EXPECT_EQ(SelfChecked::misaligned, 0);
}

/// Offsets and the stride are uint16_t. The largest sector that fits must work to its last
/// byte, in every chunk -- the first one past it does not compile.
TEST(LayoutLimits, SectorOfTheLargestSize) {
	struct Whole { std::array<std::uint8_t, 65535> bytes; };
	static_assert(sizeof(Whole) == 65535);

	using Arr = SectorsArray<false, ChunksAllocator<2>>;
	std::unique_ptr<Arr> arr(Arr::create<Whole>());
	ASSERT_EQ(arr->getLayout()->getTotalSize(), 65535u);

	auto value = std::make_unique<Whole>();
	for (SectorId id = 0; id < 5; ++id) {
		value->bytes.fill(static_cast<std::uint8_t>(id + 1));
		arr->insert(id, *value);
	}
	for (SectorId id = 0; id < 5; ++id) {
		const auto* w = reinterpret_cast<const Whole*>(arr->findSectorData(id));
		EXPECT_EQ(w->bytes.front(), id + 1);
		EXPECT_EQ(w->bytes.back(), id + 1) << "a neighbour wrote over the end of sector " << id;
	}
}

TEST(LayoutLimits, LastOffsetInAGroupedSector) {
	struct Bulk { std::array<std::uint8_t, 65528> bytes; };
	struct Tail { std::uint32_t v; };

	using Arr = SectorsArray<true, ChunksAllocator<2>>;
	std::unique_ptr<Arr> arr(Arr::create<Bulk, Tail>());
	EXPECT_EQ(arr->getLayoutData<Tail>().offset, 65528u);
	EXPECT_EQ(arr->getLayout()->getTotalSize(), 65532u);

	auto bulk = std::make_unique<Bulk>();
	for (SectorId id = 0; id < 5; ++id) {
		bulk->bytes.fill(static_cast<std::uint8_t>(id));
		arr->insert(id, *bulk);
		arr->insert<Tail>(id, Tail{ 0xA0000000u + id });
	}
	arr->erase(1);
	arr->defragment();
	for (const SectorId id : { 0u, 2u, 3u, 4u }) {
		const auto* data = arr->findSectorData(id);
		const auto* tail = Sector::getComponent<Tail>(data, arr->getIsAlive(id), arr->getLayout());
		ASSERT_NE(tail, nullptr);
		EXPECT_TRUE(alignedFor<Tail>(tail));
		EXPECT_EQ(tail->v, 0xA0000000u + id);
		EXPECT_EQ(reinterpret_cast<const Bulk*>(data)->bytes.back(), id);
	}
}

/// No memory for a chunk used to be an assert, so a release build put a null chunk into the
/// table and the next insert wrote through it. The size asked for here, 128 TB in one chunk, is
/// one no machine grants, so nothing is really allocated.
TEST(LayoutLimits, NoMemoryForAChunkIsReportedAndLeavesTheArrayWhole) {
#if ECSS_TEST_ASAN || ECSS_TEST_TSAN
	GTEST_SKIP() << "the sanitizer's allocator ends the process instead of returning null";
#else
	struct Whole { std::array<std::uint8_t, 65535> bytes; };
	using Arr = SectorsArray<true, ChunksAllocator<(1u << 31)>>;
	std::unique_ptr<Arr> arr(Arr::create<Whole>());

	EXPECT_THROW(arr->reserve(1), std::bad_alloc);

	EXPECT_EQ(arr->capacity(), 0u) << "a chunk that was never allocated is counted";
	EXPECT_EQ(arr->loadChunks().count, 0u) << "a null chunk was published to the readers";
	EXPECT_TRUE(arr->empty());
	EXPECT_FALSE(arr->containsSector(0));
#endif
}
