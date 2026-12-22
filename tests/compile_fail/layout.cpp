// One refusal per ECSS_CASE; case 0 is the control that has to compile. See the compile-fail
// block of CMakeLists.txt, which also names the message each case has to produce.
#include <cstddef>
#include <cstdint>

#include <ecss/Registry.h>

using namespace ecss;

struct Fine { double v; };
struct Tag { int v; };
struct alignas(32) Aligned32 { float v[8]; };
struct alignas(64) Aligned64 { float v[16]; };
struct alignas(128) Aligned128 { float v[32]; };
struct Over64K { std::uint8_t bytes[65536]; };
struct Half64K { std::uint8_t bytes[32768]; };
struct OtherHalf64K { std::uint8_t bytes[32768]; };

int main() {
	Registry<true> reg;
#if ECSS_CASE == 0
	reg.addComponent<Fine>(reg.takeEntity(), Fine{ 1.0 });
#elif ECSS_CASE == 1
	reg.addComponent<Aligned32>(reg.takeEntity());
#elif ECSS_CASE == 2
	reg.addComponent<Aligned64>(reg.takeEntity());
#elif ECSS_CASE == 3
	reg.addComponent<Aligned128>(reg.takeEntity());
#elif ECSS_CASE == 4
	reg.registerArray<Fine, Aligned32>();      // one member of a group is enough
#elif ECSS_CASE == 5
	reg.addComponent<Over64K>(reg.takeEntity());
#elif ECSS_CASE == 6
	reg.registerArray<Half64K, OtherHalf64K>(); // each fits, the sector does not
#elif ECSS_CASE == 7
	Memory::ChunksAllocator<0x80000001u> chunks; // rounds up to 2^32, which wraps to zero
	(void)chunks;
#elif ECSS_CASE == 8
	reg.registerArray<Fine, Half64K, Fine>();
#elif ECSS_CASE == 9
	reg.registerArray<Fine, Tag, Tag>();       // the repeat is not of the first type
#elif ECSS_CASE == 10
	(void)reg.view<Fine, Tag, Tag>();
#elif ECSS_CASE == 11
	(void)reg.access<Read<Fine>, Write<Fine>>();
#endif
}
