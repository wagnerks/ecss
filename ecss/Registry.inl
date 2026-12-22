#pragma once
/**
 * @file
 * @brief The members of Registry that are called rather than inlined.
 *
 * What the header itself keeps is what gains from being inlined, and what depends on a component
 * type. These are worth a call, and the same for all types: a program built with ECSS_COMPILED has
 * them once, in src/ecss.cpp, and a header-only one in each file that uses them.
 * The contract of each is at its declaration.
 */

#include <ecss/Registry.h>

namespace ecss {

	template<bool ThreadSafe, typename Allocator>
	void Registry<ThreadSafe, Allocator>::update(bool withDefragment) noexcept requires(ThreadSafe) {
		mNodeBin.tick();    // superseded snapshots past their grace period
		const auto [begin, end] = registeredArrays();
		for (auto it = begin; it != end; ++it) {
			(*it)->tick();  // Free retired memory older than grace period
			(*it)->processPendingErases(withDefragment);
		}

		// The other half of clearAsync(): the ids it withheld are released here, once no
		// array is still carrying the clear it asked for. Until then an id handed back
		// would name a sector whose components are still there.
		if (mPendingEntityClear.load(std::memory_order_acquire)) {
			bool stillPending = false;
			for (auto it = begin; it != end; ++it) {
				if ((*it)->hasPendingClear()) { stillPending = true; break; }
			}
			// Arrays finish on different calls, and one that finished early may have been
			// filled again while the last was busy. Those components belong to ids about
			// to be released, so they go too -- or the ids wait for another call.
			for (auto it = begin; it != end && !stillPending; ++it) {
				if (!(*it)->empty() && !(*it)->tryClearImpl()) { stillPending = true; }
			}
			if (!stillPending) {
				clearRelations();   // outside the entities lock, see clear()
				std::unique_lock lock(mEntitiesMutex);
				mEntities.clear();
				mPendingEntityClear.store(false, std::memory_order_release);
			}
		}
	}

	template<bool ThreadSafe, typename Allocator>
	void Registry<ThreadSafe, Allocator>::update(bool withDefragment) noexcept requires(!ThreadSafe) {
		for (auto* array : mComponentsArrays) {
			if (withDefragment) {
				if (array->needDefragment()) {
					array->defragment();
				}
			}
		}
	}

	template<bool ThreadSafe, typename Allocator>
	size_t Registry<ThreadSafe, Allocator>::tick() noexcept {
		size_t freed = mNodeBin.tick();
		const auto [begin, end] = registeredArrays();
		for (auto it = begin; it != end; ++it) {
			freed += (*it)->tick();
		}
		return freed;
	}

	template<bool ThreadSafe, typename Allocator>
	void Registry<ThreadSafe, Allocator>::setRetireGracePeriod(uint32_t ticks) noexcept {
		if constexpr (ThreadSafe) {
			// Zero means "free on release, nothing lock-free is reading" -- true of
			// Registry<false> and of nothing else. Honouring it here would hand a reader
			// that is mid-walk a chunk that has already been freed, so it is clamped
			// rather than obeyed.
			assert(ticks != 0
				&& "a thread-safe registry cannot retire with no grace period; "
				   "lock-free readers need the blocks to outlive them");
			if (ticks == 0) { ticks = 1; }
		}

		// Remembered as well as applied. Arrays registered later used to be built with the
		// default and never told, so the setting quietly covered only whatever happened to
		// exist when it was called.
		mRetireGracePeriod.store(ticks, std::memory_order_seq_cst);

		const auto [begin, end] = registeredArrays();
		for (auto it = begin; it != end; ++it) {
			(*it)->setRetireGracePeriod(ticks);
		}
	}

	template<bool ThreadSafe, typename Allocator>
	void Registry<ThreadSafe, Allocator>::clear() noexcept {
		if constexpr (ThreadSafe) {
			{
				const auto [begin, end] = registeredArrays();
				for (auto it = begin; it != end; ++it) {
					(*it)->clear();
				}
			}

			// Before the entities lock, not under it. A thread holding a relation view may be
			// waiting for that lock (getAllEntities), and then neither side could move.
			clearRelations();
			std::unique_lock lock(mEntitiesMutex);
			mEntities.clear();
			mPendingEntityClear.store(false, std::memory_order_release);
		}
		else {
			for (auto* array : mComponentsArrays) {
				array->clear();
			}

			mEntities.clear();
			clearRelations();
		}
	}

	template<bool ThreadSafe, typename Allocator>
	void Registry<ThreadSafe, Allocator>::clearAsync() noexcept {
		if constexpr (ThreadSafe) {
			const auto [begin, end] = registeredArrays();
			for (auto it = begin; it != end; ++it) { (*it)->clearAsync(); }
			mPendingEntityClear.store(true, std::memory_order_release);
		}
		else {
			clear();
		}
	}

	template<bool ThreadSafe, typename Allocator>
	void Registry<ThreadSafe, Allocator>::defragment() noexcept {
		if constexpr(ThreadSafe) {
			const auto [begin, end] = registeredArrays();
			for (auto it = begin; it != end; ++it) {
				(*it)->defragment();
			}
		}
		else {
			for (auto* array : mComponentsArrays) {
				array->defragment();
			}
		}
	}

	template<bool ThreadSafe, typename Allocator>
	void Registry<ThreadSafe, Allocator>::destroyEntity(EntityId entityId) noexcept {
		// Presence check: cheap lock-free early-out.
		if (!mEntities.contains(entityId)) return;
		if (mDestroyListener) {
			mDestroyListener(entityId, mDestroyContext);
		}
		// Destroy components FIRST, under each array's write lock.
		destroySector(entityId);
		// Same for relations. If an edge outlived the id, the next entity that gets this id
		// would silently inherit the edge.
		const EntityId oneId[1] = { entityId };
		sweepRelations(oneId, oneId + 1);
		// Release the id only AFTER the components are gone. This ordering is what
		// closes the window where a concurrent takeEntity() could recycle the id while
		// destroySector was still walking the component arrays and would then destroy
		// the freshly emplaced components. It is program order, not the mutex, that
		// provided it -- so it survives the id set becoming lock-free.
		mEntities.erase(entityId);
	}

	template<bool ThreadSafe, typename Allocator>
	void Registry<ThreadSafe, Allocator>::destroyEntities(std::vector<EntityId>& entities) noexcept {
		if (entities.empty()) {
			return;
		}
		// Checking costs 0.18 ns per entity, sorting 3.4 on an already-ordered list and 47
		// on a shuffled one. Callers usually have order for free -- ids gathered by walking
		// a view or getAllEntities() come out ascending -- and were paying for a pass that
		// had nothing to do.
		if (!std::is_sorted(entities.begin(), entities.end())) {
			std::sort(entities.begin(), entities.end());
		}

		// After the sort, so that an id the list names twice is told of once: the listener
		// is where state kept outside the registry is freed.
		if (mDestroyListener) {
			EntityId told = INVALID_ID;
			for (const auto entityId : entities) {
				if (entityId != told && mEntities.contains(entityId)) {
					mDestroyListener(entityId, mDestroyContext);
				}
				told = entityId;
			}
		}

		auto destroyInArray = [&](auto* array, const EntityId* begin, const EntityId* end) {
			// The list is sorted, so from the first id past this array's sparse capacity
			// onwards nothing can be in it. Read under the caller's lock.
			const auto cap = static_cast<EntityId>(array->template sparseCapacity<false>());
			const EntityId* const trimmedEnd = std::lower_bound(begin, end, cap);
			if (trimmedEnd == begin) { return; }

			for (auto p = begin; p != trimmedEnd; ++p) {
				const auto idx = array->template findLinearIdx<false>(*p);
				if (idx != INVALID_IDX) { array->destroySectorAt(idx); }
			}
		};

		if constexpr (ThreadSafe) {
			const auto [begin, end] = registeredArrays();
			for (auto it = begin; it != end; ++it) {
				auto* array = *it;
				// Destroying in place moves no sector, so only the sectors being destroyed
				// need to be unpinned. exclusiveWhenQuiescent waited for every pin and hold
				// on the array instead, and one unrelated holder is enough to stall it: a
				// camera pinning a Transform stopped a world unload that never touched that
				// entity. This matches what destroySector() already did for a single id.
				//
				// The wait covers the whole list while destroyInArray trims it to the
				// array's capacity, and that direction is the safe one. Trimming the wait to
				// match would mean reading the capacity out here, before the lock; if it grew
				// in between, the destroy would reach an id nothing had waited for -- a
				// pinned sector destroyed underneath its holder.
				array->exclusiveWhenUnpinned(entities.data(), entities.data() + entities.size(), [&] {
					destroyInArray(array, entities.data(), entities.data() + entities.size());
				});
			}
		}
		else {
			for (auto* array : mComponentsArrays) {
				destroyInArray(array, entities.data(), entities.data() + entities.size());
			}
		}

		// Drop relations before the ids go back to the pool, same as destroyEntity(). One
		// lock per relation storage for the whole batch, not one per entity.
		sweepRelations(entities.data(), entities.data() + entities.size());

		// One operation per word rather than per id: the list is sorted by now, so runs of
		// ids share a word and clear together.
		mEntities.erase(entities.data(), entities.data() + entities.size());
	}

	template<bool ThreadSafe, typename Allocator>
	void Registry<ThreadSafe, Allocator>::destroySector(EntityId entityId) noexcept {
		if constexpr (ThreadSafe) {
			// Snapshot walk: this runs once per destroyEntity, and the old form took a
			// registry-global shared_lock and heap-copied the array list every time.
			const auto [begin, end] = registeredArrays();

			for (auto it = begin; it != end; ++it) {
				auto* array = *it;
				// Lock-free presence check first. Taking the write lock and only then asking
				// whether the entity is even in this array made destroyEntity cost one lock
				// acquisition per *registered* array rather than per array the entity is
				// actually in -- 20.7 ns with one array, 116 ns with nine.
				//
				// A concurrent addComponent for this entity could land just after the check,
				// but destroying an entity while another thread adds components to it is
				// already unordered; within one thread program order settles it.
				if (!array->template containsSector<false>(entityId)) {
					continue;
				}
				// In-place destroy of one sector: only that sector must be unpinned, and
				// the wait must not happen under the write lock (it would deadlock any
				// pin holder that still needs the shared lock).
				array->exclusiveWhenUnpinned(entityId, [&] {
					auto idx = array->template findLinearIdx<false>(entityId);
					if (idx != INVALID_IDX) { array->destroySectorAt(idx); }
				});
			}
		}
		else {
			for (auto array : mComponentsArrays) {
				auto idx = array->template findLinearIdx<false>(entityId);
				if (idx != INVALID_IDX) { array->destroySectorAt(idx); }
			}
		}
	}

	template<bool ThreadSafe, typename Allocator>
	void Registry<ThreadSafe, Allocator>::destroyMember(Memory::SectorsArray<ThreadSafe, Allocator>& array, const Memory::LayoutData& layout, EntityId entity) noexcept {
		if constexpr (ThreadSafe) {
			// Lock-free presence check before locking (see destroySector).
			if (!array.template containsSector<false>(entity)) {
				return;
			}
			// Destroys one member in place -- only that sector must be unpinned.
			array.exclusiveWhenUnpinned(entity, [&] {
				const auto idx = array.template findLinearIdx<false>(entity);
				if (idx != INVALID_IDX) { array.destroyMemberAt(idx, layout); }
			});
		}
		else {
			const auto idx = array.template findLinearIdx<false>(entity);
			if (idx != INVALID_IDX) { array.destroyMemberAt(idx, layout); }
		}
	}

	template<bool ThreadSafe, typename Allocator>
	void Registry<ThreadSafe, Allocator>::destroyMembers(Memory::SectorsArray<ThreadSafe, Allocator>& array, const Memory::LayoutData& layout, std::vector<EntityId>& entities) noexcept {
		const auto destroyListed = [&] {
			prepareEntities(entities, array.template sparseCapacity<false>());
			for (const auto sectorId : entities) {
				const auto idx = array.template findLinearIdx<false>(sectorId);
				if (idx != INVALID_IDX) { array.destroyMemberAt(idx, layout); }
			}
		};
		if constexpr (ThreadSafe) {
			// In place, as in destroyEntities(): only the named sectors have to be
			// unpinned. The wait covers the list as it came, before it is trimmed.
			array.exclusiveWhenUnpinned(entities.data(), entities.data() + entities.size(), destroyListed);
		}
		else {
			destroyListed();
		}
	}

	template<bool ThreadSafe, typename Allocator>
	std::shared_mutex& Registry<ThreadSafe, Allocator>::typeMutex(ECSType type) {
		{
			auto shared = std::shared_lock(mTypeMutexesGrowth);
			if (type < mTypeMutexes.size() && mTypeMutexes[type]) { return *mTypeMutexes[type]; }
		}
		auto unique = std::unique_lock(mTypeMutexesGrowth);
		if (type >= mTypeMutexes.size()) { mTypeMutexes.resize(static_cast<size_t>(type) + 1); }
		if (!mTypeMutexes[type]) { mTypeMutexes[type] = std::make_unique<std::shared_mutex>(); }
		return *mTypeMutexes[type];
	}

	template<bool ThreadSafe, typename Allocator>
	Memory::SectorsArray<ThreadSafe, Allocator>* Registry<ThreadSafe, Allocator>::arrayOfTypes(const ECSType* types, size_t count,
		const Memory::SectorLayoutMeta* (*layoutOf)(), uint32_t capacity, Allocator* allocator, bool tellIgnored) noexcept {
		Memory::SectorsArray<ThreadSafe, Allocator>* array = nullptr;
		{
			[[maybe_unused]] const auto lock = [&] {
				if constexpr (ThreadSafe) { return std::unique_lock(componentsArrayMapMutex); } else { return Dummy{}; }
			}();

			size_t present = 0;
			bool together = true;
			ECSType maxId = 0;
			for (size_t i = 0; i < count; ++i) {
				auto* const known = types[i] < mComponentsArraysMap.size() ? mComponentsArraysMap[types[i]] : nullptr;
				if (known) { ++present; }
				if (i == 0) { array = known; }
				together = together && known == array;
				maxId = std::max(maxId, types[i]);
			}

			if (present == count) {
				// Registering the same group twice is genuinely idempotent and should say
				// nothing. Asking to group types that already live in separate arrays is a
				// different thing: a component's layout is fixed when its array is created, so
				// the request cannot be honoured and never will be. It used to return without a
				// word, which meant a registerArray() written one line too late -- after the
				// addComponent() that registered the type implicitly -- looked exactly like one
				// that worked.
				//
				// A message rather than the assert of the case below. That one guards a state
				// that is actually broken -- a half-registered group. This is a missed
				// optimisation: everything still works, just in separate arrays. Aborting a debug
				// build over it would be out of proportion, and it would make the case untestable
				// in exactly the configuration CI runs.
				if (!together && tellIgnored) {
					reportGroupIgnored(*layoutOf(),
						"those types already have separate arrays, and a\n"
						"      component's layout is fixed when its array is created. Group them\n"
						"      before the first addComponent() or getComponentContainer() that\n"
						"      names them. Define ECSS_NO_GROUPING_WARNINGS to silence this.");
				}
				return array;
			}
			if (present != 0) {
				// Told of as well: the assert is compiled out of a release build, which left the
				// call returning in silence there, just as misleading as the case above.
				if (tellIgnored) {
					reportGroupIgnored(*layoutOf(),
						"some of those types already have arrays and some do\n"
						"      not, so the group cannot be formed. Register the whole group before\n"
						"      anything adds one of its members.");
				}
				assert(false && "Partial registerArray across mixed components is not allowed");
				return nullptr;
			}

			const auto* const layout = layoutOf();
			array = new Memory::SectorsArray<ThreadSafe, Allocator>(layout, allocator ? std::move(*allocator) : Allocator{});
			// Whatever setRetireGracePeriod() last asked for applies to this one too.
			// Only in the thread-safe build: the plain one deliberately runs at zero,
			// having no lock-free readers for the blocks to outlive.
			if constexpr (ThreadSafe) {
				array->setRetireGracePeriod(mRetireGracePeriod.load(std::memory_order_seq_cst));
			}
			mComponentsArrays.push_back(array);

			if (maxId >= mComponentsArraysMap.size()) {
				mComponentsArraysMap.resize(static_cast<size_t>(maxId) + 1);
				mComponentsLayoutsMap.resize(static_cast<size_t>(maxId) + 1);
				mComponentsMetaMap.resize(static_cast<size_t>(maxId) + 1);
			}
			for (size_t i = 0; i < count; ++i) {
				mComponentsArraysMap[types[i]] = array;
				// Each component's layout record is found once, here. Every later lookup would
				// otherwise re-derive it by scanning the layout's type tokens, which is what made
				// a grouped array cost more per query the more types it held.
				mComponentsLayoutsMap[types[i]] = &layout->getLayoutData(static_cast<uint8_t>(i));
				mComponentsMetaMap[types[i]] = layout;
			}
			publishRegistered();
		}

		array->reserve(capacity);
		return array;
	}

	template<bool ThreadSafe, typename Allocator>
	void Registry<ThreadSafe, Allocator>::reportGroupIgnored(const Memory::SectorLayoutMeta& group, const char* why) noexcept {
		std::fprintf(stderr, "ecss: registerArray<");
		const char* separator = "";
		for (const auto& component : group) {
			std::fprintf(stderr, "%s%.*s", separator, static_cast<int>(component.name.size()), component.name.data());
			separator = ", ";
		}
		std::fprintf(stderr, ">() was ignored: %s\n", why);
		std::fflush(stderr);
	}

	template<bool ThreadSafe, typename Allocator>
	void Registry<ThreadSafe, Allocator>::openForView(Memory::SectorsArray<ThreadSafe, Allocator>* const* arrays, const Memory::LayoutData* const* layouts, size_t count,
		[[maybe_unused]] Memory::StructuralHold* holds, TypeAccessInfo* types,
		Memory::SectorsArray<ThreadSafe, Allocator>** opened, typename Allocator::ChunksView* chunks) noexcept {
		uint8_t openedCount = 0;
		for (size_t i = 0; i < count; ++i) {
			types[i].typeAliveMask = layouts[i]->isAliveMask;
			types[i].typeOffsetInSector = layouts[i]->offset;
			auto* const array = arrays[i];
			if (array == arrays[0]) { continue; }

			uint8_t at = 0;
			while (at < openedCount && opened[at] != array) { ++at; }
			if (at == openedCount) {
				if constexpr (ThreadSafe) {
					if (holds) { holds[i] = array->holdStructure(); }
				}
				opened[at] = array;
				chunks[at] = array->loadChunks();
				++openedCount;
			}
			types[i].iteratorIdx = at;
		}
	}

	template<bool ThreadSafe, typename Allocator>
	void Registry<ThreadSafe, Allocator>::maintainOneInRotation() noexcept {
		// Not on every view. The rotation exists so an array nobody iterates is still
		// reached eventually, and once every kRotationStride views is enough for that.
		// Charging every view was measurable at +36 ns, a quarter of what opening a view
		// costs; the curve flattens by a stride of four (+23 ns) and gains nothing after,
		// so four it is -- four times the coverage of sixteen for the same price.
		// Racy on purpose: the ticket only decides whose turn it is.
		const auto ticket = mMaintainCursor.fetch_add(1, std::memory_order_relaxed);
		if ((ticket % kRotationStride) != 0) [[likely]] { return; }

		const auto [begin, end] = registeredArrays();
		const auto count = static_cast<size_t>(end - begin);
		if (count == 0) { return; }
		maintainArray(begin[(ticket / kRotationStride) % count]);
	}

	template<bool ThreadSafe, typename Allocator>
	void Registry<ThreadSafe, Allocator>::maintainArray(Memory::SectorsArray<ThreadSafe, Allocator>* array) noexcept {
		if constexpr (ThreadSafe) {
			// Neither bin is ticked here, and for the same reason. A grace period counts how
			// long a lock-free reader might still be walking a buffer that was replaced --
			// it is a claim about readers, not about how many views have opened since. This
			// runs per array per view, so ticking from here made the window collapse under
			// exactly the load it exists to survive: a loop that opens views quickly spends
			// the whole period in microseconds, and a program that opens none never spends
			// it at all. update() ticks both, at the rate a frame actually passes.
			array->processPendingErases(true);
		}
		else {
			// No holds exist here to make compaction unsafe, but a view that is already
			// open would still be reading the array this is about to move sectors in, and
			// the plain build has no way to know. Callers who nest views this way should
			// leave the switch off; the same rule as calling update() mid-iteration.
			if (array->needDefragment()) { array->defragment(); }
		}
	}

	template<bool ThreadSafe, typename Allocator>
	void Registry<ThreadSafe, Allocator>::publishRegistered() {
		using ArrayPtr = Memory::SectorsArray<ThreadSafe, Allocator>*;

		const size_t mapCount = mComponentsArraysMap.size();
		const size_t listCount = mComponentsArrays.size();

		// Every member is pointer-sized, and sizeof(Registered) is a multiple of that, so
		// laying the arrays out back to back keeps each of them aligned.
		static_assert(sizeof(Registered) % alignof(void*) == 0, "array suffix would be misaligned");
		const size_t bytes = sizeof(Registered)
			+ mapCount * sizeof(ArrayPtr)
			+ mapCount * sizeof(const Memory::LayoutData*)
			+ mapCount * sizeof(const Memory::SectorLayoutMeta*)
			+ listCount * sizeof(ArrayPtr);

		auto* raw = static_cast<std::byte*>(std::malloc(bytes));
		if (!raw) { return; }                     // out of memory: keep serving the old one
		auto* node = new (raw) Registered{};

		std::byte* cursor = raw + sizeof(Registered);
		const auto carve = [&cursor](size_t count, size_t size) {
			std::byte* p = cursor;
			cursor += count * size;
			return p;
		};
		node->mapCount = mapCount;
		node->map = reinterpret_cast<ArrayPtr*>(carve(mapCount, sizeof(ArrayPtr)));
		node->layout = reinterpret_cast<const Memory::LayoutData**>(carve(mapCount, sizeof(const Memory::LayoutData*)));
		node->meta = reinterpret_cast<const Memory::SectorLayoutMeta**>(carve(mapCount, sizeof(const Memory::SectorLayoutMeta*)));
		node->listCount = listCount;
		node->list = reinterpret_cast<ArrayPtr*>(carve(listCount, sizeof(ArrayPtr)));

		for (size_t i = 0; i < mapCount; ++i) {
			node->map[i] = mComponentsArraysMap[i];
			node->layout[i] = i < mComponentsLayoutsMap.size() ? mComponentsLayoutsMap[i] : nullptr;
			node->meta[i] = i < mComponentsMetaMap.size() ? mComponentsMetaMap[i] : nullptr;
		}
		for (size_t i = 0; i < listCount; ++i) { node->list[i] = mComponentsArrays[i]; }

		auto* superseded = mRegistered.exchange(node, std::memory_order_release);
		if (superseded) { mNodeBin.retire(superseded); }
	}

	template<bool ThreadSafe, typename Allocator>
	void Registry<ThreadSafe, Allocator>::sweepRelations(const EntityId* first, const EntityId* last) noexcept {
		if (first == last) { return; }
		for (auto* storage : relationSnapshot()) { storage->removeIncident(first, last); }
	}

#ifdef ECSS_COMPILED
	extern template class Registry<true, Memory::ChunksAllocator<8192>>;
	extern template class Registry<false, Memory::ChunksAllocator<8192>>;
#endif

} // namespace ecss
