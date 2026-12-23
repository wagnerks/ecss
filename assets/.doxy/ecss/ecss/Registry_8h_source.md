

# File Registry.h

[**File List**](files.md) **>** [**ecss**](dir_194708e763cf312315c6b23555bce86f.md) **>** [**Registry.h**](Registry_8h.md)

[Go to the documentation of this file](Registry_8h.md)


```C++
#pragma once

 // ecss - Entity Component System with Sectors
 // "Sectors" refers to the logic of storing components.
 // Multiple components of different types can be stored in one memory location, which I've named a "sector."

#include <algorithm>
#include <array>
#include <atomic>
#include <iterator>
#include <shared_mutex>
#include <tuple>
#include <vector>

#include <ecss/Access.h>
#include <ecss/AccessTracker.h>
#include <ecss/IdSet.h>
#include <ecss/Ranges.h>
#include <ecss/Relations.h>
#include <ecss/memory/Reflection.h>
#include <ecss/memory/SectorsArray.h>
#include <ecss/memory/Sector.h>

namespace ecss {

    template<class T>
    struct PinnedComponent {
        PinnedComponent(const PinnedComponent& other) = delete;
        PinnedComponent(PinnedComponent&& other) noexcept = default;
        PinnedComponent& operator=(const PinnedComponent& other) = delete;
        PinnedComponent& operator=(PinnedComponent&& other) noexcept = default;
        PinnedComponent() = default;

        PinnedComponent(Memory::PinnedSector&& pinnedSector, T* ptr) : sec(std::move(pinnedSector)), ptr(ptr) {}

        ~PinnedComponent() { release(); }

        T* get() const noexcept { return ptr; }

        T* operator->() const noexcept { return ptr; }

        T& operator* () const noexcept { return *ptr; }

        explicit operator bool() const noexcept { return ptr != nullptr; }

        void release() { sec.release(); ptr = nullptr; }

    private:
        Memory::PinnedSector sec;   
        T* ptr = nullptr;           
    };

    template <bool ThreadSafe, typename Allocator, bool Ranged, typename T, typename ...ComponentTypes>
    class ArraysView;

    struct TypeAccessInfo {
        static constexpr uint8_t kMainIteratorIdx = 255; 

        uint32_t typeAliveMask      = 0; 
        uint16_t typeOffsetInSector = 0; 
        uint8_t  iteratorIdx        = kMainIteratorIdx; 
    };

    template<bool ThreadSafe = true, typename Allocator = Memory::ChunksAllocator<8192>>
    class Registry final {
        template <bool TS, typename Alloc, bool Ranged, typename T, typename ...ComponentTypes>
        friend class ArraysView;

        template <bool TS, typename Alloc>
        friend class Registry;

    public:
        template<typename T>
        FORCE_INLINE static ECSType componentTypeId() noexcept { return Memory::DenseTypeIdGenerator::getTypeId<T>(); }

    public:
        Registry(const Registry& other) noexcept = delete;
        Registry& operator=(const Registry& other) noexcept = delete;
        Registry(Registry&& other) noexcept = delete;
        Registry& operator=(Registry&& other) noexcept = delete;

    public:
        Registry() noexcept {
            if constexpr (!ThreadSafe) {
                // No lock-free readers here, so a superseded snapshot has nothing to outlive.
                mNodeBin.setGracePeriod(0);
            }
        }

        ~Registry() noexcept {
            for (auto array : mComponentsArrays) delete array;
            // Superseded snapshots are in the bin, which frees them on destruction; the one
            // still published is not, so it is freed here.
            std::free(mRegistered.load(std::memory_order_relaxed));
        }

        void update(bool withDefragment = true) noexcept requires(ThreadSafe);

        void update(bool withDefragment = true) noexcept requires(!ThreadSafe);

        size_t tick() noexcept;

        void setRetireGracePeriod(uint32_t ticks) noexcept;

    public:
        template <class T>
        FORCE_INLINE bool hasComponent(EntityId entity) noexcept {
            // lookupComponentAccess, not getComponentAccess: a question must not register the
            // type it is asking about. The latter creates the array on first use, so
            // hasComponent<T>() on a type nothing had ever added allocated one to answer false
            // -- and left T registered on its own, which quietly put a later
            // registerArray<T, U>() beyond reach.
            const auto access = lookupComponentAccess<T>();
            if (!access) { return false; }
            auto container = access.array;
            // No pin and no lock: this hands out no pointer, so there is nothing to keep
            // alive. The slot lookup and the alive word both go through the lock-free
            // snapshots (SparseMap seqlock + DenseArrays seqlock), which is exactly what
            // ArraysView::getComponent already does. Pinning here cost two seq_cst RMWs
            // plus a potential wake syscall, and the shared lock serialised every reader,
            // for an answer that is inherently a point-in-time sample either way.
            // But a sample of something that was true at some moment, also while sectors are being
            // moved: see aliveWordOf(). It never resolves the sector's data pointer, which this
            // answer does not need.
            return Memory::Sector::isAlive(container->aliveWordOf(entity), access.layout->isAliveMask);
        }

        template<class T>
        [[nodiscard]] PinnedComponent<T> pinComponent(EntityId entity) noexcept requires(ThreadSafe)  {
            auto* container = getComponentContainer<T>();
            auto pinnedSector = container->pinSector(entity);
            if (!pinnedSector) { return {}; }

            auto component = Memory::Sector::getComponent<T>(pinnedSector.getData(), pinnedSector.getIsAlive(), container->getLayout());
            return component ? PinnedComponent<T>{ std::move(pinnedSector), component } : PinnedComponent<T>{};
        }

        template <class T, class ...Args>
        FORCE_INLINE T* addComponent(EntityId entity, Args&&... args) noexcept {
            T* component;
            {
                const auto guard = detail::writeScope<T>(componentTypeId<T>());
                component = getComponentContainer<T>()->template push<T>(entity, std::forward<Args>(args)...);
            }
            if (const auto* hook = addHook<T>(); hook && component) {
                hook->listener(entity, hook->context);
            }
            return component;
        }

        template <class T, typename Func>
        void addComponents(Func&& func) {
            // Drain the generator first. Holding the write lock across it saved the per-element
            // lock traffic but still inserted one id at a time, so a generator that emitted ids
            // out of order paid O(M*N): each middle insert shifts the tail and rewrites the
            // sparse entry of every sector it passes. Sorting the batch once and merging it is
            // linear instead -- see SectorsArray::insertBulk.
            //
            // The generator therefore runs outside the lock now. Its side effects are no longer
            // serialised with the insertion, but the insertion itself is still one atomic batch,
            // and a generator that touched this same container under the lock would have
            // deadlocked before.
            std::vector<std::pair<EntityId, T>> batch;
            auto f = std::forward<Func>(func);
            for (auto res = f(); res.first != INVALID_ID; res = f()) {
                batch.emplace_back(res.first, std::move(res.second));
            }
            if (batch.empty()) { return; }
            {
                const auto guard = detail::writeScope<T>(componentTypeId<T>());
                getComponentContainer<T>()->template insertBulk<T>(
                    std::make_move_iterator(batch.begin()), std::make_move_iterator(batch.end()));
            }
            tellAdded<T>(batch.begin(), batch.end());
        }

        template <class T, class It>
        void insertBulk(It first, It last) {
            {
                const auto guard = detail::writeScope<T>(componentTypeId<T>());
                getComponentContainer<T>()->template insertBulk<T>(first, last);
            }
            tellAdded<T>(first, last);
        }

        template <class T>
        void destroyComponent(EntityId entity) noexcept {
            const auto guard = detail::writeScope<T>(componentTypeId<T>());
            const auto access = getComponentAccess<T>();
            if (access) { destroyMember(*access.array, *access.layout, entity); }
        }

        template <class T>
        void destroyComponent(std::vector<EntityId>& entities) noexcept {
            if (entities.empty()) {return;}
            const auto guard = detail::writeScope<T>(componentTypeId<T>());

            const auto access = getComponentAccess<T>();
            if (access) { destroyMembers(*access.array, *access.layout, entities); }
        }

        template<typename T, bool TS, typename Alloc>
        FORCE_INLINE void insert(const Memory::SectorsArray<TS, Alloc>& array) noexcept { *getComponentContainer<T>() = array; }

        template<typename T, bool TS, typename Alloc>
        FORCE_INLINE void insert(Memory::SectorsArray<TS, Alloc>&& array) noexcept { *getComponentContainer<T>() = std::move(array); }

    public:
        void setAutoMaintenance(bool enabled) noexcept { storeAutoMaintenance(enabled); }

        template <typename... Claims>
        [[nodiscard]] detail::AccessGuard access() {
            static_assert(sizeof...(Claims) > 0, "name at least one component type");
            static_assert(types::areUnique<std::remove_cv_t<typename Claims::Component>...>,
                "a component type is claimed twice in one access(): Write<T> alone covers reading too");
            std::array<detail::AccessGuard::Entry, sizeof...(Claims)> claims{
                detail::AccessGuard::Entry{
                    &typeMutex(componentTypeId<typename Claims::Component>()),
                    componentTypeId<typename Claims::Component>(),
                    Claims::kWrites,
                    false }...
            };
            return detail::AccessGuard(claims);
        }

        void setAccessTracking(bool enabled) noexcept {
#ifndef NDEBUG
            detail::AccessTracker::setEnabled(enabled);
#else
            (void)enabled;
#endif
        }

        [[nodiscard]] bool autoMaintenance() const noexcept { return loadAutoMaintenance(); }

        template<typename... Components>
        FORCE_INLINE auto view(const Ranges<EntityId>& ranges) noexcept {
            maintainFor<Components...>();
            return ArraysView<ThreadSafe, Allocator, true, Components...>{ this, ranges };
        }

        template<typename... Components>
        FORCE_INLINE auto view() noexcept {
            maintainFor<Components...>();
            return ArraysView<ThreadSafe, Allocator, false, Components...>{this};
        }

        template<typename... Components, typename Func>
        inline void forEachAsync(const std::vector<EntityId>& entities, Func&& func) noexcept requires(ThreadSafe)
        {
            if (entities.empty()) { return; }
            auto f = std::forward<Func>(func);
            for (const auto& entity : entities) { withPinned<Components...>(entity, f); }
        }

    public:
        // ===== Relations =====================================================
        //
        // Typed directed edges between entities. Each relation type gets its own storage,
        // separate from components. A pair (source, target) holds at most one edge per type.
        //
        // The one rule callers must keep: a view of R holds R's lock, so do not change R
        // (relate, unrelate, destroy an entity, clear) on the same thread while a view of R
        // is alive. That deadlocks. Collect what you need first, then mutate.

        template<RelationTag R>
        void relate(EntityId source, EntityId target) noexcept {
            relationStorage<R>(true)->relate(source, target, R{});
        }

        template<RelationPayload R>
        void relate(EntityId source, EntityId target, R payload) noexcept {
            relationStorage<R>(true)->relate(source, target, std::move(payload));
        }

        template<RelationTag R>
        void relateOnly(EntityId source, EntityId target) noexcept {
            relationStorage<R>(true)->relateOnly(source, target, R{});
        }

        template<RelationPayload R>
        void unrelate(EntityId source, EntityId target) noexcept {
            if (auto* s = relationStorage<R>(false)) { s->unrelate(source, target); }
        }

        template<RelationPayload R>
        [[nodiscard]] bool hasRelation(EntityId source, EntityId target) const noexcept {
            const auto* s = relationStorage<R>(false);
            return s && s->hasRelation(source, target);
        }

        template<RelationPayload R>
        [[nodiscard]] auto targets(EntityId source) const {
            return makeRelationView<R, true, false, const R>(relationStorage<R>(false), source);
        }

        template<RelationPayload R>
        [[nodiscard]] auto sources(EntityId target) const {
            return makeRelationView<R, false, false, const R>(relationStorage<R>(false), target);
        }

        template<RelationPayload R>
        [[nodiscard]] auto relationsFrom(EntityId source) { return makeRelationView<R, true, true, R>(relationStorage<R>(false), source); }

        template<RelationPayload R>
        [[nodiscard]] auto relationsFrom(EntityId source) const { return makeRelationView<R, true, true, const R>(relationStorage<R>(false), source); }

        template<RelationPayload R>
        [[nodiscard]] auto relationsTo(EntityId target) { return makeRelationView<R, false, true, R>(relationStorage<R>(false), target); }

        template<RelationPayload R>
        [[nodiscard]] auto relationsTo(EntityId target) const { return makeRelationView<R, false, true, const R>(relationStorage<R>(false), target); }

        template<RelationPayload R>
        void removeRelationsFrom(EntityId source) noexcept {
            if (auto* s = relationStorage<R>(false)) { s->removeOutgoing(source); }
        }

        template<RelationPayload R>
        void removeRelationsTo(EntityId target) noexcept {
            if (auto* s = relationStorage<R>(false)) { s->removeIncoming(target); }
        }

        void removeAllRelations(EntityId entity) noexcept {
            const EntityId one[1] = { entity };
            sweepRelations(one, one + 1);
        }

        [[nodiscard]] size_t relationTypeCount() const noexcept {
            if constexpr (ThreadSafe) {
                auto lock = std::shared_lock(mRelationsMutex);
                return mRelationList.size();
            }
            else { return mRelationList.size(); }
        }

        template<RelationPayload R>
        [[nodiscard]] size_t relationEdgeCount() const noexcept {
            const auto* s = relationStorage<R>(false);
            return s ? s->edgeCount() : 0u;
        }

        [[nodiscard]] bool validateRelationStructure() const noexcept {
            for (auto* storage : relationSnapshot()) {
                if (!storage->validate()) { return false; }
            }
            return true;
        }

    public:
        // ===== Container management ==========================================

        template <class... Components>
        FORCE_INLINE void reserve(uint32_t newCapacity) noexcept { (getComponentContainer<Components>()->reserve(newCapacity), ...); }

        void clear() noexcept;

        void clearAsync() noexcept;

        void defragment() noexcept;

        template<typename... ComponentTypes>
        void registerArray(uint32_t capacity = 0, Allocator allocator = {}) noexcept {
            (void)arrayOf<ComponentTypes...>(capacity, &allocator);
        }

        template <class T>
        [[nodiscard]] Memory::SectorsArray<ThreadSafe, Allocator>* getComponentContainer() noexcept {
            // Lock-free: one acquire load of the published snapshot. This is on the entry of
            // every single registry call, and taking a registry-global shared_lock here made
            // all of them contend on one cache line (measured ~300x per-op latency at 32
            // threads). The snapshot is safe because registration is append-only -- an entry,
            // once set, is never cleared or repointed before destruction.
            const auto componentType = componentTypeId<T>();
            if (const auto* node = mRegistered.load(std::memory_order_acquire)) [[likely]] {
                if (componentType < node->mapCount) {
                    if (auto* array = node->map[componentType]) [[likely]] {
                        return array;
                    }
                }
            }

            return arrayOf<T>(0, nullptr);
        }

        struct ComponentAccess {
            Memory::SectorsArray<ThreadSafe, Allocator>* array = nullptr;
            const Memory::LayoutData* layout = nullptr;
            explicit operator bool() const noexcept { return array != nullptr; }
        };

        template <class T>
        [[nodiscard]] FORCE_INLINE ComponentAccess getComponentAccess() noexcept {
            if (const auto access = lookupComponentAccess<T>()) [[likely]] {
                return access;
            }
            // First use of T: register it, then look again. Written as a second lookup rather
            // than a recursive call because GCC rejects always_inline on a function that calls
            // itself, even down a branch taken once per component type.
            (void)arrayOf<T>(0, nullptr);
            return lookupComponentAccess<T>();
        }

        template <class T>
        [[nodiscard]] FORCE_INLINE ComponentAccess lookupComponentAccess() noexcept {
            const auto componentType = componentTypeId<T>();
            if (const auto* node = mRegistered.load(std::memory_order_acquire)) [[likely]] {
                if (componentType < node->mapCount) {
                    if (auto* array = node->map[componentType]) [[likely]] {
                        const auto* layout = node->layout[componentType];
                        if (layout && node->meta[componentType] == array->getLayout()) [[likely]] {
                            return { array, layout };
                        }
                        // Repointed since registration: fall back to asking the array itself.
                        return { array, &array->template getLayoutData<T>() };
                    }
                }
            }
            return {};
        }

    public:
        // ===== Entities API ===================================================

        FORCE_INLINE bool contains(EntityId entityId) const noexcept { return mEntities.contains(entityId); }

        FORCE_INLINE EntityId takeEntity() noexcept { return mEntities.take(); }

        using DestroyListener = void (*)(EntityId entityId, void* context);

        void setDestroyListener(DestroyListener listener, void* context = nullptr) noexcept {
            mDestroyListener = listener;
            mDestroyContext = context;
        }

        using AddListener = void (*)(EntityId entityId, void* context);

        template <class T>
        void setAddListener(AddListener listener, void* context = nullptr) noexcept {
            const auto type = componentTypeId<T>();
            if (type >= mAddHooks.size()) {
                mAddHooks.resize(static_cast<size_t>(type) + 1);
            }
            mAddHooks[type] = { listener, context };
        }

        FORCE_INLINE void takeEntities(size_t count, std::vector<EntityId>& out) noexcept {
            mEntities.take(count, out);
        }

        FORCE_INLINE std::vector<EntityId> getAllEntities() const noexcept
        {
            if constexpr (ThreadSafe) {
                // Shared here only to exclude clear(), which is the one operation the id set
                // cannot absorb concurrently. take/erase run lock-free alongside.
                auto lock = std::shared_lock(mEntitiesMutex); return mEntities.getAll();
            }
            else {
                return mEntities.getAll();
            }
        }

        void destroyEntity(EntityId entityId) noexcept;

        void destroyEntities(std::vector<EntityId>& entities) noexcept;

        template<typename T>
        FORCE_INLINE void defragment() noexcept { if (auto container = getComponentContainer<T>()) { container->defragment();} }

        template<typename T>
        FORCE_INLINE void setDefragmentThreshold(float threshold) { if (auto container = getComponentContainer<T>()) { container->setDefragmentThreshold(threshold); } }

    private:
        void destroySector(EntityId entityId) noexcept;

        void destroyMember(Memory::SectorsArray<ThreadSafe, Allocator>& array, const Memory::LayoutData& layout, EntityId entity) noexcept;

        void destroyMembers(Memory::SectorsArray<ThreadSafe, Allocator>& array, const Memory::LayoutData& layout, std::vector<EntityId>& entities) noexcept;

        template<class... Ts, class F>
        void withPinned(EntityId entity, F&& f) noexcept requires(ThreadSafe) {
            auto pins = std::make_tuple(pinComponent<Ts>(entity)...);
            std::apply([&](auto&... pc) { std::forward<F>(f)(entity, pc.get()...); }, pins);
        }

        static void prepareEntities(std::vector<EntityId>& entities, size_t sparseCapacity) {
            if (entities.empty()) { return; }
            std::sort(entities.begin(), entities.end());

            if (entities.front() >= sparseCapacity) {
                entities.clear();
                return;
            }

            if (entities.back() >= sparseCapacity) {
                int distance = static_cast<int>(entities.size());
                for (auto it = entities.rbegin(); it != entities.rend(); ++it) {
                    if (*it < sparseCapacity) {
                        break;
                    }
                    distance--;
                }

                entities.erase(entities.begin() + distance, entities.end());
            }
        }

    private:
        struct Registered {
            size_t mapCount = 0;
            Memory::SectorsArray<ThreadSafe, Allocator>** map = nullptr;
            const Memory::LayoutData** layout = nullptr;
            const Memory::SectorLayoutMeta** meta = nullptr;
            size_t listCount = 0;
            Memory::SectorsArray<ThreadSafe, Allocator>** list = nullptr;
        };

        std::shared_mutex& typeMutex(ECSType type);

        template<typename... ComponentTypes>
        Memory::SectorsArray<ThreadSafe, Allocator>* arrayOf(uint32_t capacity, Allocator* allocator) noexcept {
#ifdef ECSS_NO_GROUPING_WARNINGS
            constexpr bool tellIgnored = false;
#else
            constexpr bool tellIgnored = true;
#endif
            const ECSType types[] = { componentTypeId<ComponentTypes>()... };
            return arrayOfTypes(types, sizeof...(ComponentTypes),
                &Memory::SectorsArray<ThreadSafe, Allocator>::template layoutOf<ComponentTypes...>,
                capacity, allocator, tellIgnored);
        }

        Memory::SectorsArray<ThreadSafe, Allocator>* arrayOfTypes(const ECSType* types, size_t count,
            const Memory::SectorLayoutMeta* (*layoutOf)(), uint32_t capacity, Allocator* allocator, bool tellIgnored) noexcept;

        static void reportGroupIgnored(const Memory::SectorLayoutMeta& group, const char* why) noexcept;

        static void openForView(Memory::SectorsArray<ThreadSafe, Allocator>* const* arrays, const Memory::LayoutData* const* layouts, size_t count,
            [[maybe_unused]] Memory::StructuralHold* holds, TypeAccessInfo* types,
            Memory::SectorsArray<ThreadSafe, Allocator>** opened, typename Allocator::ChunksView* chunks) noexcept;

        template<typename... Components>
        FORCE_INLINE void maintainFor() noexcept {
            if (!loadAutoMaintenance()) [[likely]] { return; }
            (maintainArray(getComponentContainer<Components>()), ...);
            maintainOneInRotation();
        }

        void maintainOneInRotation() noexcept;

        static constexpr size_t kRotationStride = 4;

        void maintainArray(Memory::SectorsArray<ThreadSafe, Allocator>* array) noexcept;

        void publishRegistered();

        std::pair<Memory::SectorsArray<ThreadSafe, Allocator>* const*, Memory::SectorsArray<ThreadSafe, Allocator>* const*>
        registeredArrays() const noexcept {
            if (const auto* node = mRegistered.load(std::memory_order_acquire)) {
                return { node->list, node->list + node->listCount };
            }
            return { nullptr, nullptr };
        }

    private:
        static_assert(types::isLockFreeAtomic<Registered*>, "the registered-arrays snapshot must be lock-free");
        std::vector<const Memory::LayoutData*>       mComponentsLayoutsMap;
        std::vector<const Memory::SectorLayoutMeta*> mComponentsMetaMap;

        std::vector<std::unique_ptr<std::shared_mutex>> mTypeMutexes;
        mutable std::shared_mutex mTypeMutexesGrowth;

        FORCE_INLINE bool loadAutoMaintenance() const noexcept {
            if constexpr (ThreadSafe) {
                return std::atomic_ref<bool>(const_cast<bool&>(mAutoMaintenance))
                    .load(std::memory_order_relaxed);
            }
            else {
                return mAutoMaintenance;
            }
        }

        FORCE_INLINE void storeAutoMaintenance(bool value) noexcept {
            if constexpr (ThreadSafe) {
                std::atomic_ref<bool>(mAutoMaintenance).store(value, std::memory_order_relaxed);
            }
            else {
                mAutoMaintenance = value;
            }
        }

    private:
        // ===== Relations: storage lookup, views, sweep =======================

        template<class R>
        using RelationStorageT = Relations::RelationStorage<R, ThreadSafe>;

        template<class R>
        RelationStorageT<R>* relationStorage(bool create) {
            const uint32_t id = Relations::RelationTypeIdGenerator::getId<R>();
            if constexpr (ThreadSafe) {
                {
                    auto lock = std::shared_lock(mRelationsMutex);
                    if (id < mRelationStorages.size() && mRelationStorages[id]) {
                        return static_cast<RelationStorageT<R>*>(mRelationStorages[id].get());
                    }
                }
                if (!create) { return nullptr; }
                auto lock = std::unique_lock(mRelationsMutex);
                // Check again under the unique lock, or two threads using R for the first time
                // would each create a storage.
                if (id >= mRelationStorages.size()) { mRelationStorages.resize(id + 1); }
                if (!mRelationStorages[id]) {
                    mRelationStorages[id] = std::make_unique<RelationStorageT<R>>();
                    mRelationList.push_back(mRelationStorages[id].get());
                }
                return static_cast<RelationStorageT<R>*>(mRelationStorages[id].get());
            }
            else {
                if (id < mRelationStorages.size() && mRelationStorages[id]) {
                    return static_cast<RelationStorageT<R>*>(mRelationStorages[id].get());
                }
                if (!create) { return nullptr; }
                if (id >= mRelationStorages.size()) { mRelationStorages.resize(id + 1); }
                mRelationStorages[id] = std::make_unique<RelationStorageT<R>>();
                mRelationList.push_back(mRelationStorages[id].get());
                return static_cast<RelationStorageT<R>*>(mRelationStorages[id].get());
            }
        }

        template<class R>
        const RelationStorageT<R>* relationStorage(bool create) const {
            assert(!create && "a const Registry cannot create a relation storage");
            (void)create;
            const uint32_t id = Relations::RelationTypeIdGenerator::getId<R>();
            if constexpr (ThreadSafe) {
                auto lock = std::shared_lock(mRelationsMutex);
                return id < mRelationStorages.size() && mRelationStorages[id]
                    ? static_cast<const RelationStorageT<R>*>(mRelationStorages[id].get()) : nullptr;
            }
            else {
                return id < mRelationStorages.size() && mRelationStorages[id]
                    ? static_cast<const RelationStorageT<R>*>(mRelationStorages[id].get()) : nullptr;
            }
        }

        template<class R, bool Outgoing, bool WithPayload, class Payload, class StoragePtr>
        static auto makeRelationView(StoragePtr storage, EntityId id) {
            using View = Relations::RelationView<RelationStorageT<R>, Outgoing, WithPayload, Payload>;
            if (!storage) { return View{}; }
            auto guard = storage->lockShared();
            const auto head = Outgoing ? storage->outHead(id) : storage->inHead(id);
            return View{ storage, head, std::move(guard) };
        }

        [[nodiscard]] std::vector<Relations::IRelationStorage*> relationSnapshot() const {
            if constexpr (ThreadSafe) {
                auto lock = std::shared_lock(mRelationsMutex);
                return mRelationList;
            }
            else { return mRelationList; }
        }

        void sweepRelations(const EntityId* first, const EntityId* last) noexcept;

        void clearRelations() noexcept {
            for (auto* storage : relationSnapshot()) { storage->clearAll(); }
        }

    private:
        std::atomic<uint32_t> mRetireGracePeriod{ Memory::RetireBin::DEFAULT_GRACE_PERIOD };

        bool mAutoMaintenance = false;

        mutable std::atomic<size_t> mMaintainCursor{ 0 };

        std::atomic<Registered*> mRegistered{ nullptr }; 
        mutable Memory::RetireBin mNodeBin;


        IdSet<EntityId, ThreadSafe> mEntities;

        DestroyListener mDestroyListener = nullptr; 
        void* mDestroyContext = nullptr;

        struct AddHook {
            AddListener listener = nullptr;
            void* context = nullptr;
        };
        std::vector<AddHook> mAddHooks;

        template <class T>
        FORCE_INLINE const AddHook* addHook() const noexcept {
            const auto type = componentTypeId<T>();
            return type < mAddHooks.size() && mAddHooks[type].listener ? &mAddHooks[type] : nullptr;
        }

        template <class T, class It>
        void tellAdded(It first, It last) {
            if (const auto* hook = addHook<T>()) {
                for (auto it = first; it != last; ++it) {
                    hook->listener((*it).first, hook->context);
                }
            }
        }

        std::vector<Memory::SectorsArray<ThreadSafe, Allocator>*> mComponentsArraysMap;

        std::vector<Memory::SectorsArray<ThreadSafe, Allocator>*> mComponentsArrays;

        std::vector<std::unique_ptr<Relations::IRelationStorage>> mRelationStorages;
        std::vector<Relations::IRelationStorage*> mRelationList;

        struct Dummy{};
        std::atomic<bool> mPendingEntityClear{ false };
        mutable std::conditional_t<ThreadSafe, std::shared_mutex, Dummy> mEntitiesMutex;          
        mutable std::conditional_t<ThreadSafe, std::shared_mutex, Dummy> componentsArrayMapMutex; 
        mutable std::conditional_t<ThreadSafe, std::shared_mutex, Dummy> mRelationsMutex;          
    };

    namespace detail {
        template<bool ThreadSafe, class Callback>
        FORCE_INLINE void forEachAliveSlot(
            void* const* chunks, size_t numChunks, size_t size,
            const uint32_t* isAliveData, uint32_t aliveMask,
            size_t stride, size_t chunkCapacity,
            Callback&& callback)
        {
            size_t idx = 0;
            for (size_t chunkIdx = 0; chunkIdx < numChunks && idx < size; ++chunkIdx) {
                auto* base = static_cast<std::byte*>(chunks[chunkIdx]);
                const size_t chunkEnd = std::min(idx + chunkCapacity, size);
                if constexpr (ThreadSafe) {
                    // Read a block of liveness words, then walk the block. Each word is still read
                    // once and still atomically -- another thread may be destroying a component in
                    // place -- but the atomic reads are no longer interleaved with the callback.
                    //
                    // That interleaving was the whole cost. std::atomic_ref with relaxed ordering
                    // compiles to a plain move on its own (checked: identical instructions to a
                    // direct read), but sitting in the same loop body as an inlined callback it
                    // stopped MSVC optimizing the body at all, and the thread-safe build ran at
                    // twice the plain one over a grouped array. Split, the two are level again.
                    constexpr size_t kAliveBlock = 64;
                    uint32_t alive[kAliveBlock];
                    size_t localIdx = 0;
                    while (idx < chunkEnd) {
                        const size_t n = std::min(kAliveBlock, chunkEnd - idx);
                        for (size_t k = 0; k < n; ++k) {
                            alive[k] = Memory::detail::loadRelaxed<ThreadSafe>(isAliveData, idx + k);
                        }
                        for (size_t k = 0; k < n; ++k) {
                            if ((alive[k] & aliveMask) == aliveMask) {
                                callback(base + (localIdx + k) * stride);
                            }
                        }
                        idx += n;
                        localIdx += n;
                    }
                }
                else {
                    // Nothing to order against here, so the straight loop stays: blocking it would
                    // only add a buffer the plain build has no use for, and it measured slower.
                    for (size_t localIdx = 0; idx < chunkEnd; ++idx, ++localIdx) {
                        if ((isAliveData[idx] & aliveMask) == aliveMask) {
                            callback(base + localIdx * stride);
                        }
                    }
                }
            }
        }
    }

    template <bool ThreadSafe, typename Allocator, bool Ranged, typename T, typename ...CompTypes>
    class ArraysView final {
        using Sectors = Memory::SectorsArray<ThreadSafe, Allocator>;
        using SectorsIt = Sectors::IteratorAlive;
        using TypeInfo = TypeAccessInfo;
        using SlotInfo = typename Sectors::SlotInfo;

        constexpr static size_t CTCount = sizeof...(CompTypes);
        constexpr static size_t TypesCount = sizeof...(CompTypes) + 1;
        static_assert(TypesCount <= TypeInfo::kMainIteratorIdx - 1, "Too many component types for int8_t iteratorIdx");

    public:
        struct EndIterator {};

        class Iterator {
        public:
            using iterator_category = std::forward_iterator_tag;
            using value_type = std::tuple<EntityId, T*, CompTypes*...>;
            using difference_type = std::ptrdiff_t;
            using pointer = value_type*;
            using reference = value_type&;

        public:
            Iterator() noexcept = default;

            Iterator(Sectors* const (&arrays)[TypesCount], Memory::StructuralHold* holds, SectorsIt iterator, const Ranges<EntityId>* rangeFilter = nullptr) noexcept
                : mIterator(std::move(iterator)), mRangeFilter(rangeFilter) {
                const Memory::LayoutData* const layouts[] = {
                    &arrays[0]->template getLayoutData<T>(), &arrays[getIndex<CompTypes>()]->template getLayoutData<CompTypes>()... };
                Registry<ThreadSafe, Allocator>::openForView(arrays, layouts, TypesCount, holds, mTypeAccessInfo, mSecondaryArrays, mSecondaryChunks);
                mMainOffset = mTypeAccessInfo[0].typeOffsetInSector;
                skipOutOfRange();
            }

            bool isGrouped() const noexcept { return mSecondaryArrays[0] == nullptr; }

            FORCE_INLINE value_type operator*() const noexcept { 
                auto slot = *mIterator;
                return { slot.id, 
                         reinterpret_cast<T*>(slot.data + mMainOffset), 
                         getComponent<CompTypes>(slot)... }; 
            }
            FORCE_INLINE Iterator& operator++() noexcept {
                ++mIterator;
                skipOutOfRange();
                return *this;
            }

            FORCE_INLINE bool operator!=(const Iterator& other) const noexcept { return mIterator != other.mIterator; }
            FORCE_INLINE bool operator==(const Iterator& other) const noexcept { return mIterator == other.mIterator; }

            // Alive iterator self-checks end condition by returning nullptr.
            FORCE_INLINE bool operator==(const EndIterator&) const noexcept { return !mIterator; }
            FORCE_INLINE bool operator!=(const EndIterator&) const noexcept { return static_cast<bool>(mIterator); }
            FORCE_INLINE friend bool operator==(const EndIterator endIt, const Iterator& it) noexcept { return it == endIt; }
            FORCE_INLINE friend bool operator!=(const EndIterator endIt, const Iterator& it) noexcept { return it != endIt; }

            template<typename Func>
            FORCE_INLINE bool tryInvoke(Func&& func) const noexcept {
                auto slot = *mIterator;
                T* main = reinterpret_cast<T*>(slot.data + mMainOffset);
                if (!(slot.isAlive & mTypeAccessInfo[0].typeAliveMask)) return false;
                
                if constexpr (sizeof...(CompTypes) == 0) {
                    func(*main);
                    return true;
                } else {
                    // Recursive template expansion - no tuple allocation
                    return tryInvokeRec(std::forward<Func>(func), slot, main);
                }
            }

        private:
            template<typename Func, typename... Got>
            FORCE_INLINE bool tryInvokeRec(Func&& func, const SlotInfo& slot, T* main, Got*... got) const noexcept {
                if constexpr (sizeof...(Got) == sizeof...(CompTypes)) {
                    // All components collected - invoke
                    func(*main, (*got)...);
                    return true;
                } else {
                    // Get next component type
                    using Next = std::tuple_element_t<sizeof...(Got), std::tuple<CompTypes...>>;
                    Next* next = getComponent<Next>(slot);
                    if (!next) return false;
                    return tryInvokeRec(std::forward<Func>(func), slot, main, got..., next);
                }
            }

        private:
            template<typename ComponentType>
            FORCE_INLINE ComponentType* getComponent(const SlotInfo& slot) const noexcept {
                constexpr auto idx = getIndex<ComponentType>();
                const auto& info = mTypeAccessInfo[idx];

                if (info.iteratorIdx == TypeInfo::kMainIteratorIdx) [[likely]] {
                    return (slot.isAlive & info.typeAliveMask) ? reinterpret_cast<ComponentType*>(slot.data + info.typeOffsetInSector) : nullptr;
                }
            // Lock-free: one sparse load for the linear index, one alive-word load through the
            // dense seqlock, then the address from the chunk snapshot cached at construction.
            // Resolving through findSlot() instead would re-read the chunk seqlock per element.
            auto* arr = mSecondaryArrays[info.iteratorIdx];
            const auto linearIdx = arr->template findLinearIdx<false>(slot.id);
            if (linearIdx == INVALID_IDX) [[unlikely]] {
                return nullptr;
            }
            // The alive word goes through the seqlock snapshot (loadView) so we don't race
            // with a concurrent push_back reallocating the isAlive vector; RetireAllocator
            // keeps the old buffer valid, so the snapshot is always safe.
            const auto isAlive = arr->loadAliveWord(linearIdx);
            if (!(isAlive & info.typeAliveMask)) [[unlikely]] {
                return nullptr;
            }
            auto* data = arr->dataAt(mSecondaryChunks[info.iteratorIdx], linearIdx);
            return data ? reinterpret_cast<ComponentType*>(data + info.typeOffsetInSector) : nullptr;
            }

        private:
            FORCE_INLINE void skipOutOfRange() {
                if (!mRangeFilter) return;
                while (mIterator) {
                    auto slot = *mIterator;
                    if (mRangeFilter->contains(slot.id)) return;
                    EntityId next{};
                    if (!mRangeFilter->nextStartAfter(slot.id, next)) {
                        mIterator.becomeEnd();
                        return;
                    }
                    mIterator.advanceToId(next);
                }
            }

            TypeInfo        mTypeAccessInfo[TypesCount];
            Sectors*        mSecondaryArrays[CTCount ? CTCount : 1] = {};
            typename Allocator::ChunksView mSecondaryChunks[CTCount ? CTCount : 1] = {};
            SectorsIt       mIterator;
            const Ranges<EntityId>* mRangeFilter = nullptr;
            uint16_t        mMainOffset = 0;
        };

        FORCE_INLINE Iterator begin() const noexcept { return mBeginIt; }

        FORCE_INLINE EndIterator end() const noexcept { return {}; }

    public:
        explicit ArraysView(Registry<ThreadSafe, Allocator>* manager) noexcept requires (!Ranged) { init(manager, nullptr); }
        explicit ArraysView(Registry<ThreadSafe, Allocator>* manager, const Ranges<EntityId>& ranges = {}) noexcept requires (Ranged) { init(manager, &ranges); }

        ArraysView(const ArraysView&) = delete;
        ArraysView& operator=(const ArraysView&) = delete;
        ArraysView(ArraysView&&) = delete;
        ArraysView& operator=(ArraysView&&) = delete;

        FORCE_INLINE bool empty() const noexcept { return mBeginIt == end(); }

        template<typename Func>
        FORCE_INLINE void each(Func&& func) const {
            if constexpr (sizeof...(CompTypes) == 0 && !Ranged) {
                // Single component fast path - direct chunk iteration
                eachSingle(std::forward<Func>(func));
            } else if constexpr (!Ranged) {
                // Try grouped multi-component fast path
                eachGrouped(std::forward<Func>(func));
            } else {
                for (auto it = mBeginIt; it != end(); ++it) {
                    auto val = *it;
                    auto* main = std::get<1>(val);
                    if (main) {
                        std::apply([&](auto, auto* m, auto*... rest) {
                            if constexpr (sizeof...(rest) == 0) {
                                func(*m);
                            } else if ((rest && ...)) {
                                func(*m, (*rest)...);
                            }
                        }, val);
                    }
                }
            }
        }

    private:
        template<typename Func>
        FORCE_INLINE void eachSingle(Func&& func) const requires (sizeof...(CompTypes) == 0 && !Ranged) {
            if (!mMainArray || mSize == 0) return;
            const auto& layout = mMainArray->template getLayoutData<T>();

            const auto offset = layout.offset;
            auto view = mMainArray->mDenseArrays.loadView();
            
            // One component per sector, no padding around it, and nothing dead in the array:
            // each chunk is then a plain T[] and every slot is live. Saying that outright is
            // worth doing because the general loop takes the stride as a runtime value, so it
            // cannot turn base + i * stride into typed indexing and never vectorizes. Measured
            // over a million sectors under clang: 0.97 ms against 0.46, and the checksum then
            // matches a raw loop over a std::vector exactly -- same summation order, so the
            // same vectorization. MSVC gains little from it but loses nothing.
            //
            // Liveness is not skipped so much as already answered: a single-type sector stops
            // being alive the moment its only component goes, and that is exactly when
            // destroyComponent bumps the dead count this checks.
            if (mMainArray->getLayout()->getTypesCount() == 1
                && mMainArray->mAllocator.mSectorSize == sizeof(T)
                && offset == 0
                && mMainArray->template getDefragmentationSize<false>() == 0) {
                constexpr size_t cap =
                    std::remove_reference_t<decltype(mMainArray->mAllocator)>::mChunkCapacity;
                // Except the one an append on another thread is still building.
                const size_t built = mMainArray->withoutUnbuiltTail(mSize);
                size_t idx = 0;
                for (size_t c = 0; c < mChunksCount && idx < built; ++c) {
                    T* p = reinterpret_cast<T*>(mChunksSnapshot[c]);
                    const size_t cnt = std::min(cap, built - idx);
                    for (size_t i = 0; i < cnt; ++i) { func(p[i]); }
                    idx += cnt;
                }
                return;
            }
            detail::forEachAliveSlot<ThreadSafe>(
                mChunksSnapshot, mChunksCount, mSize,
                view.isAlive, layout.isAliveMask,
                mMainArray->mAllocator.mSectorSize,
                std::remove_reference_t<decltype(mMainArray->mAllocator)>::mChunkCapacity,
                [&](std::byte* slot) { func(*reinterpret_cast<T*>(slot + offset)); }
            );
        }

        template<typename Func>
        FORCE_INLINE void eachGrouped(Func&& func) const requires (sizeof...(CompTypes) > 0 && !Ranged) {
            if (!mMainArray || mSize == 0) return;
            
            if (!mIsGrouped) {
                for (auto it = mBeginIt; it != end(); ++it) {
                    it.tryInvoke(std::forward<Func>(func));
                }
                return;
            }

            const uint16_t mainOff = mMainArray->template getLayoutData<T>().offset;
            const std::array<uint16_t, CTCount> compOffs{
                mMainArray->template getLayoutData<CompTypes>().offset...
            };

            uint32_t combinedMask = 0;
            combinedMask |= mMainArray->template getLayoutData<T>().isAliveMask;
            ((combinedMask |= mMainArray->template getLayoutData<CompTypes>().isAliveMask), ...);

            auto view = mMainArray->mDenseArrays.loadView();
            detail::forEachAliveSlot<ThreadSafe>(
                mChunksSnapshot, mChunksCount, mSize,
                view.isAlive, combinedMask,
                mMainArray->mAllocator.mSectorSize,
                std::remove_reference_t<decltype(mMainArray->mAllocator)>::mChunkCapacity,
                [&](std::byte* slot) {
                    func(*reinterpret_cast<T*>(slot + mainOff),
                         *reinterpret_cast<CompTypes*>(slot + compOffs[types::typeIndex<CompTypes, CompTypes...>])...);
                }
            );
        }

    private:
        void init(Registry<ThreadSafe, Allocator>* manager, [[maybe_unused]] const Ranges<EntityId>* ranges) {
            static_assert(types::areUnique<T, CompTypes...>, "Duplicates detected in types");
            Sectors* const arrays[] = {
                manager->template getComponentContainer<T>(), manager->template getComponentContainer<CompTypes>()... };
            mMainArray = arrays[0];

            Memory::StructuralHold* holds = nullptr;
            if constexpr (Ranged) {
                // Entity ids, as they are asked for: they are filtered during iteration.
                mRanges = *ranges;
                mRanges.mergeIntersections();
            }
            if constexpr (ThreadSafe) {
                // A hold, not a pin: what iteration needs is that the array is not
                // compacted, and a hold expresses exactly that without every thread
                // piling onto one sector counter. Also when the array is empty: a secondary
                // one with memory to spare may be added to while the view is open, and
                // those components are handed out like any others.
                bool reads = true;
                if constexpr (Ranged) { reads = !mRanges.empty(); }
                if (reads) { holds = mHolds; }
                // The hold first. Until it is taken the array may be compacted, and a size
                // read before that counts slots the array no longer has -- each() would walk
                // them, handing out components that were moved away or destroyed.
                if (holds) { holds[0] = mMainArray->holdStructure(); }
            }

            // No lock: the size, the chunk table and the dense view all come from
            // lock-free snapshots, and the hold keeps what they describe where it is.
            mSize = mMainArray->template size<false>();
            const auto chunks = mMainArray->mAllocator.loadChunks();
            mChunksSnapshot = chunks.chunks;
            mChunksCount = chunks.count;

            // Determine iteration bounds
            size_t startIdx = 0;
            size_t endIdx = mSize;
            const Ranges<EntityId>* filter = nullptr;
            if constexpr (Ranged) {
                filter = &mRanges;
                if (!mRanges.empty()) {
                    startIdx = mMainArray->firstNotBelow(mRanges.ranges.front().first, mSize);
                    endIdx = mMainArray->firstNotBelow(mRanges.ranges.back().second, mSize);
                }
            }

            // Note: isPacked=false because we're filtering by a specific component's alive mask,
            // not just checking if any component is alive. mDefragmentSize==0 only means no dead
            // sectors, not that all sectors have this specific component.
            mBeginIt = Iterator{ arrays, holds,
                SectorsIt(mMainArray, startIdx, endIdx, mMainArray->template getLayoutData<T>().isAliveMask, false), filter };
            mIsGrouped = mBeginIt.isGrouped();
        }

        template<typename ComponentType>
        FORCE_INLINE static size_t consteval getIndex() noexcept {
            if constexpr (std::is_same_v<T, ComponentType>) { return 0; }
            else { return types::typeIndex<ComponentType, CompTypes...> + 1; }
        }

    private:
        struct Dummy{};
        std::conditional_t<ThreadSafe, Memory::StructuralHold[TypesCount], Dummy> mHolds;

#ifndef NDEBUG
        std::array<detail::AccessScope, TypesCount> mReadScopes{
            detail::readScope<T>(Registry<ThreadSafe, Allocator>::template componentTypeId<T>()),
            detail::readScope<CompTypes>(Registry<ThreadSafe, Allocator>::template componentTypeId<CompTypes>())...
        };
#endif
        Iterator mBeginIt;                                   

        Sectors* mMainArray = nullptr;
        void* const* mChunksSnapshot = nullptr;
        size_t mChunksCount = 0;
        size_t mSize = 0;
        bool mIsGrouped = false;
        std::conditional_t<Ranged, Ranges<EntityId>, Dummy> mRanges;
    };
} // namespace ecss

#include <ecss/Registry.inl>
```


