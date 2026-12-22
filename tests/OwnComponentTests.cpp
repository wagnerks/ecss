// A component added from a reference to one the same array stores. Which of these are sound is
// part of the contract (see SectorsArray::refuseOwnComponent): the sound ones have to give the
// right value in every build, the others have to stop a debug build with the reason.

#include <gtest/gtest.h>

#include <string>
#include <type_traits>

#include <ecss/Registry.h>

using namespace ecss;

namespace {
	struct Pod { int v; int w; };
	struct Other { int v; };

	static_assert(types::areUnique<>);
	static_assert(types::areUnique<Pod, Other, int>);
	static_assert(!types::areUnique<Pod, Pod, Other>);
	static_assert(!types::areUnique<Pod, Other, Pod>);
	static_assert(!types::areUnique<Pod, Other, Other>, "a repeat past the first type counts too");

	const std::string kLong(64, 'x');
}

template<class ModeTag>
struct OwnComponent : ::testing::Test {
	using Reg = Registry<ModeTag::value, Memory::ChunksAllocator<4>>;
	Reg reg;

	void fillPods() {
		// Six sectors in chunks of four: what moves is spread over two chunks.
		for (const EntityId id : { 10u, 20u, 30u, 40u, 50u, 60u }) { pods[id / 10] = reg.template addComponent<Pod>(id, Pod{ int(id), int(id) + 1 }); }
	}
	/// Read out of the array: the plain registry has no pins to ask for.
	template<class T>
	const T& stored(EntityId id) {
		const auto* array = reg.template getComponentContainer<T>();
		return *Memory::Sector::getComponent<T>(array->findSectorData(id), array->getIsAlive(id), array->getLayout());
	}
	int podOf(EntityId id) { return this->template stored<Pod>(id).v; }

	Pod* pods[7]{};
};

using OwnModes = ::testing::Types<std::false_type, std::true_type>;
TYPED_TEST_SUITE(OwnComponent, OwnModes);

TYPED_TEST(OwnComponent, AppendedFromAStoredOne) {
	this->fillPods();
	this->reg.template addComponent<Pod>(70, *this->pods[3]);
	EXPECT_EQ(this->podOf(70), 30);
	EXPECT_EQ(this->podOf(30), 30);
}

TYPED_TEST(OwnComponent, InsertedFromOneThatStaysWhereItIs) {
	this->fillPods();
	this->reg.template addComponent<Pod>(35, *this->pods[3]);
	EXPECT_EQ(this->podOf(35), 30);
	EXPECT_EQ(this->podOf(40), 40);
}

TYPED_TEST(OwnComponent, OverwrittenFromAnotherEntity) {
	auto* source = this->reg.template addComponent<std::string>(10, kLong);
	this->reg.template addComponent<std::string>(20, std::string(64, 'y'));
	this->reg.template addComponent<std::string>(20, *source);
	EXPECT_EQ(this->template stored<std::string>(20), kLong);
	EXPECT_EQ(this->template stored<std::string>(10), kLong);
}

TYPED_TEST(OwnComponent, BuiltFromItsNeighbourInTheGroup) {
	this->reg.template registerArray<Pod, Other>();
	auto* pod = this->reg.template addComponent<Pod>(10, Pod{ 7, 8 });
	this->reg.template addComponent<Other>(10, pod->w);
	this->reg.template addComponent<Other>(10, pod->v);     // and again, over the first
	EXPECT_EQ(this->template stored<Other>(10).v, 7);
}

TYPED_TEST(OwnComponent, InsertedFromACopy) {
	this->fillPods();
	const Pod value = *this->pods[3];
	Pod* added = this->reg.template addComponent<Pod>(15, value);   // a const T is a value like any other
	EXPECT_EQ(added->v, 30);
	EXPECT_EQ(this->podOf(15), 30);
	EXPECT_EQ(this->podOf(20), 20);
}

TYPED_TEST(OwnComponent, ADeadEntryIsTakenBackFromAStoredOne) {
	this->fillPods();
	this->reg.template destroyComponent<Pod>(20);
	this->reg.template addComponent<Pod>(20, *this->pods[5]);
	EXPECT_EQ(this->podOf(20), 50);
}

#ifndef NDEBUG
template<class ModeTag>
struct OwnComponentDeathTest : OwnComponent<ModeTag> {
	void SetUp() override { GTEST_FLAG_SET(death_test_style, "threadsafe"); }
};
TYPED_TEST_SUITE(OwnComponentDeathTest, OwnModes);

TYPED_TEST(OwnComponentDeathTest, InsertedFromOneItMoves) {
	this->fillPods();
	EXPECT_DEATH(this->reg.template addComponent<Pod>(15, *this->pods[2]), "from a reference to one stored in the same array");
	EXPECT_DEATH(this->reg.template addComponent<Pod>(15, *this->pods[6]), "from a reference to one stored in the same array");
}

TYPED_TEST(OwnComponentDeathTest, BuiltFromPartsOfOneItMoves) {
	this->fillPods();
	EXPECT_DEATH(this->reg.template addComponent<Pod>(15, 0, this->pods[3]->w), "from a reference to one stored in the same array");
}

TYPED_TEST(OwnComponentDeathTest, ReplacedByItself) {
	auto* source = this->reg.template addComponent<std::string>(10, kLong);
	EXPECT_DEATH(this->reg.template addComponent<std::string>(10, *source), "from a reference to one stored in the same array");
}
#endif
