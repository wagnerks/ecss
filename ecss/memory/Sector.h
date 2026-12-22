#pragma once

#include <atomic>
#include <cassert>
#include <cstddef>

#include <ecss/memory/SectorLayoutMeta.h>

namespace ecss::Memory {
	/**
	 * @brief Namespace containing static functions for component operations within sector data.
	 * 
	 * Sector is now a logical concept - a contiguous memory region storing multiple components.
	 * The metadata (id, isAliveData) is stored externally in SectorsArray for better cache locality.
	 * 
	 * Memory layout per sector slot:
	 * \code
	 * [SECTOR DATA at linearIdx]
	 * 0x + 0                          { Component0 }
	 * 0x + sizeof(Component0)         { Component1 }
	 * 0x + ... + sizeof(ComponentN)   { ComponentN }
	 * \endcode
	 * 
	 * External arrays in SectorsArray:
	 * - mIds[linearIdx]        -> SectorId
	 * - mIsAliveData[linearIdx] -> uint32_t bitfield of alive components
	 */
	namespace Sector {

		/** @brief Get a member pointer by offset if the corresponding liveness bit is set.
		 *  @param data Raw pointer to sector data
		 *  @param offset Byte offset of the component
		 *  @param mask Liveness bitmask for this component type
		 *  @param isAliveData Current alive state from external array
		 *  @return Pointer to T or nullptr if not alive.
		 * @thread_safety Internally synchronized. Pure: computes from the arguments it is given and
		 *                touches no shared state. Whether the data behind the pointer is stable is
		 *                the caller's question, settled by a pin or a structural hold.
		 */
		template<typename T>
		FORCE_INLINE T* getMember(std::byte* data, uint16_t offset, uint32_t mask, uint32_t isAliveData) noexcept {
			return (isAliveData & mask) ? reinterpret_cast<T*>(data + offset) : nullptr;
		}

		/** @overload const version */
		/// @thread_safety Internally synchronized. Pure: computes from the arguments it is given and
		///                touches no shared state. Whether the data behind the pointer is stable is
		///                the caller's question, settled by a pin or a structural hold.
		template<typename T>
		FORCE_INLINE const T* getMember(const std::byte* data, uint16_t offset, uint32_t mask, uint32_t isAliveData) noexcept {
			return (isAliveData & mask) ? reinterpret_cast<const T*>(data + offset) : nullptr;
		}

		/** @brief Get a member pointer using layout metadata; returns nullptr if not alive. */
		/// @thread_safety Internally synchronized. Pure: computes from the arguments it is given and
		///                touches no shared state. Whether the data behind the pointer is stable is
		///                the caller's question, settled by a pin or a structural hold.
		template<typename T>
		FORCE_INLINE T* getMember(std::byte* data, const LayoutData& layout, uint32_t isAliveData) noexcept {
			return getMember<T>(data, layout.offset, layout.isAliveMask, isAliveData);
		}

		/** @overload const version */
		/// @thread_safety Internally synchronized. Pure: computes from the arguments it is given and
		///                touches no shared state. Whether the data behind the pointer is stable is
		///                the caller's question, settled by a pin or a structural hold.
		template<typename T>
		FORCE_INLINE const T* getMember(const std::byte* data, const LayoutData& layout, uint32_t isAliveData) noexcept {
			return getMember<T>(data, layout.offset, layout.isAliveMask, isAliveData);
		}

		/** @brief Raw member address by byte offset from the sector data base. */
		/// @thread_safety Internally synchronized. Pure: computes from the arguments it is given and
		///                touches no shared state. Whether the data behind the pointer is stable is
		///                the caller's question, settled by a pin or a structural hold.
		FORCE_INLINE void* getMemberPtr(std::byte* data, uint16_t offset) noexcept {
			return data + offset;
		}

		/** @overload const version */
		/// @thread_safety Internally synchronized. Pure: computes from the arguments it is given and
		///                touches no shared state. Whether the data behind the pointer is stable is
		///                the caller's question, settled by a pin or a structural hold.
		FORCE_INLINE const void* getMemberPtr(const std::byte* data, uint16_t offset) noexcept {
			return data + offset;
		}

		/** @brief Check whether any masked bit is marked alive. */
		/// @thread_safety Internally synchronized. A test on a word the caller already loaded, so it
		///                answers about that sample and not about the sector as it is now.
		FORCE_INLINE bool isAlive(uint32_t isAliveData, uint32_t mask) noexcept {
			return isAliveData & mask;
		}

		/** @brief Check whether any bit is marked alive (sector has any live component). */
		/// @thread_safety Internally synchronized. A test on a word the caller already loaded, so it
		///                answers about that sample and not about the sector as it is now.
		FORCE_INLINE bool isSectorAlive(uint32_t isAliveData) noexcept {
			return isAliveData != 0;
		}

		/** @brief Set or clear bits in isAliveData.
		 *  @tparam ThreadSafe If true, uses atomic store for race-free lockless reads.
		 *  @param isAliveData Reference to alive data to modify
		 *  @param mask Bitmask of bits to modify
		 *  @param value If true, sets the bits; if false, clears them
		 *  @note When value == false, mask should already be ~mask
		 * @thread_safety Internally synchronized. One atomic read-modify-write on the liveness word
		 *                when ThreadSafe, a plain one otherwise. Publishing a component alive uses
		 *                release ordering, so a reader that sees the bit also sees the value.
		 *                Ordering the *sector* against relocation is a different question: only a
		 *                pin or a hold answers it.
		 */
		template<bool ThreadSafe = false>
		FORCE_INLINE void setAlive(uint32_t& isAliveData, uint32_t mask, bool value) noexcept {
			if constexpr (ThreadSafe) {
				// Setting alive publishes freshly-constructed bytes -> release (pairs with
				// the acquire load in IteratorAlive::operator*). Clearing has no data to
				// publish on this path -> relaxed is sufficient.
				if (value) std::atomic_ref(isAliveData).fetch_or(mask, std::memory_order_release);
				else       std::atomic_ref(isAliveData).fetch_and(mask, std::memory_order_relaxed);
			} else {
				if (value) isAliveData |= mask;
				else       isAliveData &= mask;
			}
		}

		/// @thread_safety Internally synchronized. One atomic read-modify-write on the liveness word
		///                when ThreadSafe, a plain one otherwise. Publishing a component alive uses
		///                release ordering, so a reader that sees the bit also sees the value.
		///                Ordering the *sector* against relocation is a different question: only a
		///                pin or a hold answers it.
		template<bool ThreadSafe = false>
		FORCE_INLINE void markAlive(uint32_t& isAliveData, uint32_t mask) noexcept {
			if constexpr (ThreadSafe) {
				// Release: orders the component construction in emplaceMember() before
				// the alive-bit publication so lockless readers in IteratorAlive::operator*
				// (which acquire-loads the same word) observe the fully-constructed bytes.
				// Cost: x86 unchanged (LOCK OR is already seq-cst).
				// ARM64: one-instruction release barrier -- only on the mutation path.
				std::atomic_ref(isAliveData).fetch_or(mask, std::memory_order_release);
			} else {
				isAliveData |= mask;
			}
		}

		template<bool ThreadSafe = false>
		FORCE_INLINE void markNotAlive(uint32_t& isAliveData, uint32_t mask) noexcept {
			if constexpr (ThreadSafe) {
				std::atomic_ref(isAliveData).fetch_and(mask, std::memory_order_relaxed);
			} else {
				isAliveData &= mask;
			}
		}

		/** @brief Fetch component pointer of type T using layout; may be nullptr if not alive. */
		template <typename T>
		const T* getComponent(const std::byte* data, uint32_t isAliveData, const SectorLayoutMeta* sectorLayout) {
			if (!data) {
				return nullptr;
			}
			const auto& layout = sectorLayout->getLayoutData<T>();
			return getMember<T>(data, layout.offset, layout.isAliveMask, isAliveData);
		}

		/** @overload non-const version */
		template <typename T>
		T* getComponent(std::byte* data, uint32_t isAliveData, const SectorLayoutMeta* sectorLayout) {
			if (!data) {
				return nullptr;
			}
			const auto& layout = sectorLayout->getLayoutData<T>();
			return getMember<T>(data, layout.offset, layout.isAliveMask, isAliveData);
		}

		/** @brief (Re)construct member T in place and mark it alive. Destroys previous value if present.
		 *  @tparam T Component type
		 *  @tparam TS If true, uses atomic store for race-free lockless reads.
		 *  @param data Raw pointer to sector data
		 *  @param isAliveData Reference to alive data (will be modified)
		 *  @param layout Layout data for this component type
		 *  @param args Constructor arguments
		 *  @return Pointer to constructed component
		 * @thread_safety Caller must ensure exclusive access. Constructs into the sector, then publishes the
		 *                liveness bit. Only sound where nobody else writes that component and the
		 *                sector cannot move -- under the owning array's write lock.
		 * @throws whatever T's constructor throws. The previous value is gone by then, so the
		 *         member is left not alive.
		 */
		template<typename T, bool TS = false, class ...Args>
		T* emplaceMember(std::byte* data, uint32_t& isAliveData, const LayoutData& layout, Args&&... args) {
			void* memberPtr = getMemberPtr(data, layout.offset);
			if constexpr (!std::is_trivially_destructible_v<T>) {
				if (isAlive(isAliveData, layout.isAliveMask)) {
					layout.functionTable.destructor(memberPtr);
				}
			}

			// Construct FIRST, then mark alive - ensures readers see fully constructed data
			T* result;
			if constexpr (std::is_nothrow_constructible_v<T, Args...>) {
				result = new(memberPtr) T(std::forward<Args>(args)...);
			}
			else {
				try { result = new(memberPtr) T(std::forward<Args>(args)...); }
				catch (...) {
					// The bit may still speak for the value destroyed above.
					markNotAlive<TS>(isAliveData, layout.isNotAliveMask);
					throw;
				}
			}
			markAlive<TS>(isAliveData, layout.isAliveMask);
			return result;
		}

		/** @brief Destroy a specific member if alive and clear its liveness bits.
		 *  @tparam ThreadSafe If true, uses atomic store for race-free lockless reads.
		 * @thread_safety Caller must ensure exclusive access. Runs a destructor and clears the liveness bit.
		 *                Needs the owning array's write lock, and that sector unpinned.
		 */
		template<bool ThreadSafe = false>
		inline void destroyMember(std::byte* data, uint32_t& isAliveData, const LayoutData& layout) {
			if (!layout.isTrivial) {
				if (isAlive(isAliveData, layout.isAliveMask)) {
					layout.functionTable.destructor(getMemberPtr(data, layout.offset));
				}
			}
			setAlive<ThreadSafe>(isAliveData, layout.isNotAliveMask, false);
		}

		/** @brief Destroy all alive members in sector data and clear liveness bits.
		 *  @tparam ThreadSafe If true, uses atomic store for race-free lockless reads.
		 * @thread_safety Caller must ensure exclusive access. Destroys every component in the sector. Needs the
		 *                owning array's write lock and that sector unpinned -- which is what
		 *                exclusiveWhenUnpinned() establishes for its callers.
		 */
		template<bool ThreadSafe = false>
		inline void destroySectorData(std::byte* data, uint32_t& isAliveData, const SectorLayoutMeta* layouts) {
			if (!data || !isSectorAlive(isAliveData)) {
				return;
			}

			if (!layouts->isTrivial()) {
				for (const auto& layout : *layouts) {
					if (isAlive(isAliveData, layout.isAliveMask)) {
						layout.functionTable.destructor(getMemberPtr(data, layout.offset));
					}
				}
			}
			if constexpr (ThreadSafe) {
				std::atomic_ref(isAliveData).store(0, std::memory_order_relaxed);
			} else {
				isAliveData = 0;
			}
		}

		/** @brief Copy-assign member T into destination and mark alive.
		 *  @tparam T Component type
		 *  @tparam TS If true, uses atomic store for race-free lockless reads.
		 */
		template<typename T, bool TS = false>
		T* copyMember(const T& from, std::byte* toData, uint32_t& toIsAlive, const LayoutData& layout) {
			assert(toData);
			Sector::destroyMember<TS>(toData, toIsAlive, layout);
			// Construct FIRST, then mark alive - ensures readers see fully constructed data
			T* result = new(getMemberPtr(toData, layout.offset)) T(from);
			setAlive<TS>(toIsAlive, layout.isAliveMask, true);
			return result;
		}

		/** @brief Move-assign member T into destination and mark alive.
		 *  @tparam T Component type
		 *  @tparam TS If true, uses atomic store for race-free lockless reads.
		 */
		template<typename T, bool TS = false>
		T* moveMember(T&& from, std::byte* toData, uint32_t& toIsAlive, const LayoutData& layout) {
			assert(toData);
			Sector::destroyMember<TS>(toData, toIsAlive, layout);
			// Construct FIRST, then mark alive - ensures readers see fully constructed data
			T* result = new(getMemberPtr(toData, layout.offset)) T(std::forward<T>(from));
			setAlive<TS>(toIsAlive, layout.isAliveMask, true);
			return result;
		}

		/** @brief Copy-assign an opaque member using layout function table.
		 *  @tparam ThreadSafe If true, uses atomic store for race-free lockless reads.
		 *  @throws std::logic_error if the component cannot be copied; the destination is untouched.
		 */
		template<bool ThreadSafe = false>
		inline void* copyMember(const void* from, std::byte* toData, uint32_t& toIsAlive, const LayoutData& layout) {
			assert(toData);
			if (from && !layout.isCopyable) { throwNotCopyable(); }
			Sector::destroyMember<ThreadSafe>(toData, toIsAlive, layout);

			auto ptr = getMemberPtr(toData, layout.offset);
			if (!from) {
				return ptr;
			}
			// Copy FIRST, then mark alive - ensures readers see fully constructed data
			layout.functionTable.copy(ptr, from);
			setAlive<ThreadSafe>(toIsAlive, layout.isAliveMask, true);
			return ptr;
		}

		/** @brief Move-assign an opaque member using layout function table.
		 *  @tparam ThreadSafe If true, uses atomic store for race-free lockless reads.
		 */
		template<bool ThreadSafe = false>
		inline void* moveMember(void* from, std::byte* toData, uint32_t& toIsAlive, const LayoutData& layout) {
			assert(toData);
			Sector::destroyMember<ThreadSafe>(toData, toIsAlive, layout);
			auto ptr = getMemberPtr(toData, layout.offset);
			if (!from) {
				return ptr;
			}
			// Move FIRST, then mark alive - ensures readers see fully constructed data
			layout.functionTable.move(ptr, from);
			setAlive<ThreadSafe>(toIsAlive, layout.isAliveMask, true);
			layout.functionTable.destructor(from);
			return ptr;
		}

		/** @brief Copy sector data from one location to another.
		 *  @tparam ThreadSafe If true, uses atomic store for race-free lockless reads.
		 *  @param fromData Source sector data
		 *  @param fromIsAlive Source alive state
		 *  @param toData Destination sector data
		 *  @param toIsAlive Reference to destination alive state (will be modified)
		 *  @param layouts Sector layout metadata
		 * @thread_safety Caller must ensure exclusive access. Copies a whole sector. Both sides must be held
		 *                still by their owning arrays.
		 * @throws std::logic_error if a component alive in the source cannot be copied; the
		 *         destination is untouched. Or whatever a copy constructor throws: the destination
		 *         then holds, and marks alive, the components copied before it.
		 */
		template<bool ThreadSafe = false>
		inline void copySectorData(const std::byte* fromData, uint32_t fromIsAlive,
		                           std::byte* toData, uint32_t& toIsAlive,
		                           const SectorLayoutMeta* layouts) {
			assert(fromData != toData);
			assert(fromData && toData);
			if (fromIsAlive & layouts->getNotCopyableMask()) { throwNotCopyable(); }
			Sector::destroySectorData<ThreadSafe>(toData, toIsAlive, layouts);

			for (const auto& layout : *layouts) {
				if (!isAlive(fromIsAlive, layout.isAliveMask)) {
					continue;
				}
				layout.functionTable.copy(getMemberPtr(toData, layout.offset),
				                          getMemberPtr(const_cast<std::byte*>(fromData), layout.offset));
				// One bit at a time, each after its object: a copy that throws must not leave
				// the rest of the sector claiming to exist.
				markAlive<ThreadSafe>(toIsAlive, layout.isAliveMask);
			}
		}

		/** @brief Move sector data from one location to another.
		 *  @tparam ThreadSafe If true, uses atomic store for race-free lockless reads.
		 *  @param fromData Source sector data
		 *  @param fromIsAlive Reference to source alive state (will be cleared)
		 *  @param toData Destination sector data
		 *  @param toIsAlive Reference to destination alive state (will be modified)
		 *  @param layouts Sector layout metadata
		 * @thread_safety Caller must ensure exclusive access. Moves a whole sector, which is relocation: the
		 *                array must be quiescent, not merely write-locked. A reader holding a pin or a
		 *                hold is looking at the bytes being moved.
		 */
		template<bool ThreadSafe = false>
		inline void moveSectorData(std::byte* fromData, uint32_t& fromIsAlive,
		                           std::byte* toData, uint32_t& toIsAlive,
		                           const SectorLayoutMeta* layouts) {
			assert(fromData != toData);
			assert(fromData && toData);
			Sector::destroySectorData<ThreadSafe>(toData, toIsAlive, layouts);

			if constexpr (ThreadSafe) {
				std::atomic_ref(toIsAlive).store(fromIsAlive, std::memory_order_relaxed);
			} else {
				toIsAlive = fromIsAlive;
			}

			for (const auto& layout : *layouts) {
				if (!isAlive(fromIsAlive, layout.isAliveMask)) {
					continue;
				}
				layout.functionTable.move(getMemberPtr(toData, layout.offset),
				                          getMemberPtr(fromData, layout.offset));
			}

			Sector::destroySectorData<ThreadSafe>(fromData, fromIsAlive, layouts);
		}

	} // namespace Sector

} // namespace ecss::Memory
