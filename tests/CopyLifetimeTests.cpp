// What a copy of an array may claim to hold. A liveness bit is a promise that a constructor ran
// at that address, so every test here counts constructions and destructions by address (see
// LifetimeProbe.h) and holds in any build: a destructor run on bytes nobody constructed is an
// error in the ledger, not a crash that may or may not happen.

#include <gtest/gtest.h>

#include <memory>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>

#include <ecss/Registry.h>

#include "LifetimeProbe.h"

using namespace ecss;
using namespace ecss::Memory;

namespace {
	struct CopyTag {};
	struct MoveTag {};
	using Shared = ecss_test::Copyable<CopyTag>;
	using Owner = ecss_test::MoveOnly<MoveTag>;
	using SharedLog = ecss_test::Ledger<CopyTag>;
	using OwnerLog = ecss_test::Ledger<MoveTag>;

	static_assert(!std::is_copy_constructible_v<Owner> && std::is_move_constructible_v<Owner>);

	/// Bytes that could be copied, of a type that says they must not be.
	struct Handle {
		explicit Handle(int v = 0) : value(v) {}
		Handle(const Handle&) = delete;
		Handle& operator=(const Handle&) = delete;
		Handle(Handle&&) = default;
		Handle& operator=(Handle&&) = default;
		int value;
	};
	static_assert(std::is_trivially_copyable_v<Handle> && !std::is_copy_constructible_v<Handle>);

	template<class T, class Arr>
	const T* get(const Arr& arr, SectorId id) {
		return Sector::getComponent<T>(arr.findSectorData(id), arr.getIsAlive(id), arr.getLayout());
	}
}

template<class ModeTag>
struct CopyLifetime : ::testing::Test {
	static constexpr bool kTS = ModeTag::value;
	using Array = SectorsArray<kTS, ChunksAllocator<4>>;
	/// The other threading mode and another chunk size: the paths that cannot adopt anything.
	using Foreign = SectorsArray<!kTS, ChunksAllocator<16>>;

	void SetUp() override { SharedLog::reset(); OwnerLog::reset(); }
	void TearDown() override {
		EXPECT_EQ(SharedLog::count(), 0u) << "copyable components left undestroyed";
		EXPECT_EQ(OwnerLog::count(), 0u) << "move-only components left undestroyed";
		EXPECT_EQ(SharedLog::errors, 0u) << "a copyable component was destroyed or built twice";
		EXPECT_EQ(OwnerLog::errors, 0u) << "a move-only component was destroyed without being built";
	}

	template<class... Ts>
	static std::unique_ptr<Array> make() { return std::unique_ptr<Array>(Array::template create<Ts...>()); }
};

using CopyModes = ::testing::Types<std::false_type, std::true_type>;
TYPED_TEST_SUITE(CopyLifetime, CopyModes);

TYPED_TEST(CopyLifetime, ArrayHoldingMoveOnlyComponentsIsNotCopied) {
	using Fix = CopyLifetime<TypeParam>;
	auto source = Fix::template make<Owner>();
	for (SectorId id = 0; id < 10; ++id) { source->template emplace<Owner>(id, static_cast<int>(id)); }

	EXPECT_THROW((typename Fix::Array(*source)), std::logic_error);
	EXPECT_THROW((typename Fix::Foreign(*source)), std::logic_error);

	EXPECT_EQ(OwnerLog::count(), 10u);
	for (SectorId id = 0; id < 10; ++id) { EXPECT_EQ(get<Owner>(*source, id)->value, static_cast<int>(id)); }
}

TYPED_TEST(CopyLifetime, RefusedAssignmentLeavesTheDestinationAsItWas) {
	using Fix = CopyLifetime<TypeParam>;
	auto source = Fix::template make<Shared, Owner>();
	auto target = Fix::template make<Shared, Owner>();
	source->template emplace<Shared>(1, 1);
	source->template emplace<Owner>(7, 7);
	target->template emplace<Shared>(3, 30);
	target->template emplace<Owner>(4, 40);

	EXPECT_THROW((*target = *source), std::logic_error);

	EXPECT_EQ(target->size(), 2u);
	ASSERT_NE(get<Shared>(*target, 3), nullptr);
	ASSERT_NE(get<Owner>(*target, 4), nullptr);
	EXPECT_EQ(get<Shared>(*target, 3)->value, 30);
	EXPECT_EQ(get<Owner>(*target, 4)->value, 40);
	EXPECT_FALSE(target->containsSector(7));
}

/// The limit is on what is stored, not on what the layout could store: a group with a move-only
/// member copies as long as no sector has one.
TYPED_TEST(CopyLifetime, GroupWithNoMoveOnlyComponentAliveIsCopied) {
	using Fix = CopyLifetime<TypeParam>;
	auto source = Fix::template make<Shared, Owner>();
	for (SectorId id = 0; id < 9; ++id) { source->template emplace<Shared>(id, static_cast<int>(id)); }
	source->template emplace<Owner>(20, 20);
	source->erase(source->findLinearIdx(20));

	const typename Fix::Array same(*source);
	const typename Fix::Foreign foreign(*source);
	for (SectorId id = 0; id < 9; ++id) {
		ASSERT_NE(get<Shared>(same, id), nullptr);
		ASSERT_NE(get<Shared>(foreign, id), nullptr);
		EXPECT_EQ(get<Shared>(same, id)->value, static_cast<int>(id));
		EXPECT_EQ(get<Shared>(foreign, id)->value, static_cast<int>(id));
		EXPECT_EQ(get<Owner>(same, id), nullptr);
	}
	EXPECT_EQ(SharedLog::count(), 27u);
}

/// Trivially copyable is about bytes. A type that deletes its copy constructor asked for one
/// owner, and copying the bytes behind its back makes two.
TYPED_TEST(CopyLifetime, TrivialTypeWithADeletedCopyIsNotCopied) {
	using Fix = CopyLifetime<TypeParam>;
	auto source = Fix::template make<Handle>();
	const typename Fix::Array empty(*source);
	EXPECT_TRUE(empty.empty());

	source->template emplace<Handle>(0, 5);
	EXPECT_THROW((typename Fix::Array(*source)), std::logic_error);
	EXPECT_EQ(get<Handle>(*source, 0)->value, 5);
}

TYPED_TEST(CopyLifetime, CopyThatThrowsHalfwayLeavesNothingBehind) {
	using Fix = CopyLifetime<TypeParam>;
	auto source = Fix::template make<Shared>();
	for (SectorId id = 0; id < 10; ++id) { source->template emplace<Shared>(id, static_cast<int>(id)); }
	auto target = Fix::template make<Shared>();
	target->template emplace<Shared>(2, 2);

	SharedLog::copiesBeforeThrow = 6;
	EXPECT_THROW((typename Fix::Array(*source)), std::runtime_error);
	EXPECT_EQ(SharedLog::count(), 11u) << "the six copies made before the throw were not destroyed";

	SharedLog::copiesBeforeThrow = 6;
	EXPECT_THROW((*target = *source), std::runtime_error);
	SharedLog::copiesBeforeThrow = -1;
	EXPECT_EQ(SharedLog::count(), 10u);
	EXPECT_EQ(target->size(), 0u);
	for (SectorId id = 0; id < 10; ++id) { EXPECT_FALSE(target->containsSector(id)); }

	// Empty and whole: it takes components and a copy like any other array.
	target->template emplace<Shared>(5, 50);
	EXPECT_EQ(get<Shared>(*target, 5)->value, 50);
	*target = *source;
	EXPECT_EQ(target->size(), 10u);
	EXPECT_EQ(get<Shared>(*target, 9)->value, 9);
}

/// Everything short of a copy is what move-only components are for.
TYPED_TEST(CopyLifetime, MoveOnlyComponentsLiveThroughRelocation) {
	using Fix = CopyLifetime<TypeParam>;
	auto arr = Fix::template make<Shared, Owner>();
	for (SectorId id = 0; id < 40; id += 2) { arr->template emplace<Owner>(id, static_cast<int>(id)); }
	for (SectorId id = 39; id < 40; id -= 2) { arr->template insert<Owner>(id, Owner(static_cast<int>(id))); }
	arr->template emplace<Owner>(10, 10);            // over a live one
	arr->erase(5);
	arr->erase(6);
	arr->defragment();
	EXPECT_EQ(OwnerLog::count(), 38u);

	typename Fix::Array same(std::move(*arr));       // chunks change owner
	typename Fix::Foreign foreign(std::move(same));  // every sector moves
	EXPECT_EQ(OwnerLog::count(), 38u);
	for (SectorId id = 0; id < 40; ++id) {
		const auto* owner = get<Owner>(foreign, id);
		if (id == 5 || id == 6) { EXPECT_EQ(owner, nullptr); continue; }
		ASSERT_NE(owner, nullptr) << id;
		EXPECT_TRUE(OwnerLog::isAlive(owner)) << id;
		EXPECT_EQ(owner->value, static_cast<int>(id));
	}
}

TYPED_TEST(CopyLifetime, MoveOnlyComponentsThroughTheRegistry) {
	Registry<TypeParam::value, ChunksAllocator<4>> reg;
	reg.template registerArray<Shared, Owner>();
	std::vector<EntityId> ids;
	reg.takeEntities(20, ids);
	for (const auto id : ids) {
		reg.template addComponent<Owner>(id, static_cast<int>(id));
		reg.template addComponent<Shared>(id, static_cast<int>(id));
	}
	reg.template addComponent<Owner>(ids[3], Owner(300));
	reg.template destroyComponent<Owner>(ids[4]);
	reg.destroyEntity(ids[5]);
	EXPECT_EQ(OwnerLog::count(), 18u);
	EXPECT_EQ(SharedLog::count(), 19u);
	reg.defragment();
	size_t sum = 0;
	for (auto [id, owner] : reg.template view<Owner>()) {
		EXPECT_TRUE(OwnerLog::isAlive(owner));
		EXPECT_EQ(owner->value, id == ids[3] ? 300 : static_cast<int>(id));
		++sum;
	}
	EXPECT_EQ(sum, 18u);
	reg.clear();
	EXPECT_EQ(OwnerLog::count(), 0u);
}

/// The sector level, where a copy meets one member at a time.
TYPED_TEST(CopyLifetime, SectorNeverClaimsAMemberItDidNotBuild) {
	const std::unique_ptr<SectorLayoutMeta> meta(SectorLayoutMeta::create<Shared, Owner>());
	alignas(std::max_align_t) std::byte from[64], to[64];
	ASSERT_LE(meta->getTotalSize(), sizeof(from));
	uint32_t fromAlive = 0, toAlive = 0;
	constexpr bool TS = TypeParam::value;
	Sector::emplaceMember<Shared, TS>(from, fromAlive, meta->getLayoutData<Shared>(), 1);
	Sector::emplaceMember<Owner, TS>(from, fromAlive, meta->getLayoutData<Owner>(), 2);
	Sector::emplaceMember<Shared, TS>(to, toAlive, meta->getLayoutData<Shared>(), 9);

	EXPECT_THROW((Sector::copySectorData<TS>(from, fromAlive, to, toAlive, meta.get())), std::logic_error);
	EXPECT_EQ(toAlive, meta->getLayoutData<Shared>().isAliveMask) << "refused, and still changed the target";

	const auto& owner = meta->getLayoutData<Owner>();
	EXPECT_THROW((Sector::copyMember<TS>(from + owner.offset, to, toAlive, owner)), std::logic_error);
	EXPECT_EQ(Sector::getMember<Owner>(to, owner, toAlive), nullptr);

	Sector::destroySectorData<TS>(from, fromAlive, meta.get());
	Sector::destroySectorData<TS>(to, toAlive, meta.get());
}

TYPED_TEST(CopyLifetime, ReplacingAMemberWithOneThatThrowsLeavesItAbsent) {
	const std::unique_ptr<SectorLayoutMeta> meta(SectorLayoutMeta::create<Shared>());
	const auto& layout = meta->getLayoutData<Shared>();
	alignas(std::max_align_t) std::byte data[sizeof(Shared)];
	uint32_t alive = 0;
	constexpr bool TS = TypeParam::value;
	const Shared value(5);

	Sector::emplaceMember<Shared, TS>(data, alive, layout, value);
	SharedLog::copiesBeforeThrow = 0;
	EXPECT_THROW((Sector::emplaceMember<Shared, TS>(data, alive, layout, value)), std::runtime_error);
	SharedLog::copiesBeforeThrow = -1;
	EXPECT_EQ(alive, 0u) << "the old value is gone and the new one was never built";
	Sector::destroySectorData<TS>(data, alive, meta.get());
}
