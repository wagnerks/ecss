---
hide:
  - navigation
---

# Architecture Overview

`ECSS` centers on a minimal set of cooperating header‑only primitives that implement a sector (chunk) based ECS with deterministic layout, optional component grouping, and explicit maintenance (update / defrag). This document drills into the main subsystems and their interaction.

---

## 1. Core Concepts
- **EntityId**: Dense integral id (recycled). Maps in O(1) to a sector pointer through a sparse+direct table.
- **Component**: Plain struct. No inheritance or virtual cost expected. Users may group selected types.
- **Sector**: Fixed layout memory block: `[SectorHeader | CompA | CompB | ...]` for one entity across a specific grouped set.
- **SectorsArray<Ts...>**: Container that owns sectors of the grouped component set `Ts...` (possibly a single `T`). Handles allocation, iteration, erase, defrag, pin checks.
- **Registry<ThreadSafe>**: Orchestrates multiple `SectorsArray` instances, reflection (dense type ids), entity lifecycle, cross‑array views.
- **PinCounters**: Lightweight safety gate for relocation / destruction while readers observe sectors.
- **RetireAllocator / RetireBin**: Deferred reclamation of replaced pointer maps to avoid ABA / use‑after‑free in lock‑free read paths.

> Note: Costs (insert / erase / defrag) are always scoped per `SectorsArray`, never across the entire registry. A random insertion only shifts within the affected array.  

---

## 2. Memory Layout
```
[Chunk]
  ├─ sector 0: [Hdr | CompA | CompB]
  ├─ sector 1: [Hdr | CompA | CompB]
  ├─ ... up to chunk capacity (power‑of‑two growth)
```
- **Chunk Growth**: Capacity doubles (or power‑of‑two progression) to keep reallocation count low while preserving intra‑chunk address stability.
- **Header**: Stores entity id + 32‑bit (or similar) liveness mask (one bit per grouped type) enabling selective dead marking without tearing apart grouped data.
- **Offsets**: Computed at compile time in `SectorLayoutMeta.h`; inner loops avoid dynamic lookups or string hashing.
- **Grouping**: Only opt in where locality matters. Non‑grouped components get their own array (acts like a micro‑archetype only for that type).

---

## 3. Entity Lifecycle Flow
```
 takeEntity() -> (id pool / recycled) -> id reserved
 addComponent<T>(id):
   if array for T not present -> create/register
   place sector (or member) & mark alive bit
 destroyEntity(id):
   tell the destroy listener -> destroy components in place, array by array
   -> remove relations -> give the id back (last)
 update():
   free retired buffers past their grace period
   process deferred erasures (reclaim holes)
   attempt defragmentation (heuristic; skips arrays being iterated)
```
Dead members remain until maintenance to keep fast inner loops (simple mask test) and amortize compaction.

Batch forms exist for every step and are markedly cheaper than the per-entity ones:
`takeEntities`, `insertBulk` / `addComponents`, `destroyEntities`, and `CommandBuffer` for
recording changes during iteration and applying them after. See
[Batching & Deferral](batching.md).

### Whose id is it
An id is a number that is used again. It goes back to the pool only after the last component and
relation of its entity are gone, so whoever gets it next starts empty. What the library promises
around that, in `Registry<true>`:

| Situation | Promise |
|-----------|---------|
| `takeEntity()` while that id is being destroyed | Does not return it until the destruction is over |
| One id twice in a `destroyEntities()` list | Destroyed once, and the listener told once |
| An erase put off by a pin (`eraseAsync`), then the entity destroyed | The erase is dropped with it; the next owner of the id is not touched |
| `clearAsync()` finishing over several `update()`s | Ids are given back only once every array is empty; entities made meanwhile are cleared with the rest |

And what it leaves to the caller:

- **One destroyer per entity.** `destroyEntity(id)` from two threads at once is not safe when a
  third takes ids: the slower one may destroy the entity that was given the id meanwhile.
- **Adding to an entity, or relating it, while another thread destroys it.** The component or the
  edge may land after its array was already swept, and stays there for the next owner of the id.
- **An id kept past its entity's death** -- in a variable, or in a recorded `CommandBuffer` --
  names whoever has it now. `contains(id)` cannot tell the two apart.
- **`clear()` while other threads take or destroy ids.** See `IdSet`.

---

## 4. Iteration Modes
- **Full linear**: range‑for over `SectorsArray` (all sectors, including dead bits masked by component presence checks).
- **Alive component iteration**: Skip sectors where target component liveness bit is 0.
- **Ranged**: Use `Ranges` to iterate a subset of entity id intervals (reduces cache pollution with sparse workloads).
- **View<Main, Others...>**: Iterate alive sectors of the main component array; project foreign components via direct id→sector lookup (O(1) each). Grouped members of the main array require only offset arithmetic.

Cost characteristics aim for branch‑lean loops: liveness mask test + (optional) pointer projection.

---

## 5. Threading & Concurrency (when `Registry<true>`) 
| Aspect | Mechanism |
|--------|-----------|
| Reads (iteration / lookup) | No lock. Seqlock-published snapshots of the sparse map, the dense arrays and the chunk table |
| Iteration | A *structural hold* on the array — "do not compact this", counted per thread rather than per sector |
| Pointer retention | A *pin* on one sector — "do not move this one" — validated against a structural epoch |
| Append | Unique lock only. Relocates nothing and names a sector that cannot be pinned yet, so no epoch and no wait |
| Relocating change (middle insert / defrag / clear / copy) | Unique lock + wait for pins and holds to drain, always outside the lock |
| In-place change (destroy / overwrite a member) | Unique lock + that one sector unpinned |
| Reclamation | Retire old buffers, freed by the third `tick()` / `update()` after that (see below) |

Pins and holds provide precise blocking: only the arrays actually being restructured wait, and
only for readers of that array.

### How long a snapshot lasts
A lock-free reader loads a pointer to a table and then reads the table. Growing an array replaces
its tables; the old ones are retired, and freed by the third `tick()` after that. `update()` ticks
once per call. The count is of *calls*: it does not know whether anyone is still reading. So:

> A reader must be done with what it loaded before the third `tick()` / `update()` that follows,
> counting the calls of every thread.

For a lookup (`hasComponent`, `contains`, `pinComponent`, a sparse read) that is a few
instructions, and with one `update()` a frame it takes a thread held up for more than two frames
inside one of them to break it. For what stays open longer it is yours to keep:

| Reader | What it keeps | Until |
|--------|---------------|-------|
| A view | Ids, liveness words and the chunk table, as they were when it was opened. Its hold stops compaction, not growth | It is destroyed |
| `pinComponent` | The chunk table, while it works out the address. The pin itself needs none of this: a sector never leaves its chunk while pinned | It returns |
| `destroyEntity`, `destroyEntities`, `update`, `clear`, `defragment` | The list of arrays; registering a component type replaces it. These can take as long as a pin or a destructor does | They return |

- Do not add to an array and call `update()` three times inside one loop over a view of it.
- Call `update()` from one place per frame. Three systems calling it once each is a whole grace
  period in one frame.
- A view that lives across frames needs `setRetireGracePeriod()` set to more ticks than that.
- Register component types at startup.

The id set is outside this: its tables are kept until the registry dies, and so are the pin
counters.

### What the guarantee covers

The machinery above protects an array's *shape*. A component's *value* is not covered: two
threads on one component type, one of them writing, is a race the container does not prevent
and cannot prevent cheaply — a lock or a pin per element costs 27 ns against 0.5 for an
iteration step.

`Registry::access<Read<T>, Write<U>>()` supplies the missing guarantee at the granularity
systems work at, a reader-writer lock per component type taken once per system.
`Registry::setAccessTracking(true)` finds the places that needed one, in debug builds only.

!!! warning "The waiting is per array, and it includes you"
    A thread that holds a view or a pin on an array and then makes a relocating change to *that
    array* waits for something only it could release. Debug builds assert and name the rule;
    release builds block. See [Batching & Deferral](batching.md).

    A lock of your own closes the same circle through another thread: one holds the lock and adds
    a component that has to wait for the views, the other has a view open and wants the lock.
    Take such a lock before the view, not inside the loop over it, as `access<>` does.

---

## 6. Pin Counters
- Each sector has a small ref count + aggregate mask for quick non‑zero checks.
- Iteration optionally pins sectors (or groups) if relocation risk exists.
- Defragmentation first performs an opportunistic check; if any pin active, it may abort early to keep frame budget stable.

---

## 7. Defragmentation Strategy
1. **Deferred Erase**: Mark dead bits; fragmentation metric increments.
2. **Heuristic**: If `(dead / total) > threshold` schedule compaction.
3. **Compaction**: Pack alive runs left; update id→ptr map only for moved sectors (O(moved)).
4. **Abort Condition**: Active pins -> opportunistic attempt aborts.

Manual overrides allow explicit `defragment()` per array or threshold adjustment per component set.

---

## 8. Reflection & Type Ids
`ReflectionHelper` assigns dense incremental `ECSType` values at registration time. Usage:
- Map component types to their owning `SectorsArray`.
- Avoid string hashing / `type_index` in hot paths.
Ids come from one process-wide counter, so a given component type has the same id in every
`Registry`. That is deliberate: a lookup has to identify the type somehow, and a dense global
id reads as a constant where hashing a type token would cost. It is also what lets an array
built by one registry be handed to another.

Multiple worlds work and never collide, since an id names a type rather than a slot. What they
share is the id *space*: a registry's per-type table is sized by the highest global id it uses,
not by how many types it holds, so a world using ten types in a process that defines four
hundred still indexes a four-hundred-entry table. An unused entry costs 32 bytes: a null
pointer in the live map, and three more in the published snapshot readers walk -- the array,
its layout record, and the layout that record was resolved against.

Making the index per registry was measured and rejected: it costs an extra dependent load on
every lookup that names a component type, about 0.3 ns, which is roughly 6% of `hasComponent`
and lands on `pinComponent`, `addComponent`, `destroyComponent`, `insertBulk` and every view
construction (once per component type in the pack). The memory it saves is real only when a
registry uses a small fraction of the process's types.

---

## 9. Error Handling Philosophy
- Debug builds: assertions (invalid id, duplicate grouping, out‑of‑bounds, conflicting layouts).
- Release builds: assume validated usage to minimize checks (fewer branches in inner loops).
- What would corrupt memory quietly is refused in every build:
    - at compile time: a component with `alignas` past `alignof(std::max_align_t)` (8 on MSVC,
      16 on most others), a sector larger than 64 KB, a pointer or reference as a component;
    - `std::logic_error`: copying an array that holds a component with no copy constructor;
    - `std::bad_alloc`: no memory for a chunk or a table.
- `Registry` and the inserting members of `SectorsArray` are `noexcept`, so an exception there --
  one of these, or from a component's constructor -- ends the program. Copying a `SectorsArray`
  directly lets it through: a refused copy leaves the destination as it was, one that fails half
  way leaves it empty.

---

## 10. Differences vs Traditional Archetype ECS
| Traditional Archetypes | `ECSS` Approach |
|------------------------|-----------------|
| Entity moves between full archetype tables when composition changes | Only grouped sets share storage; adding unrelated component just touches its own array |
| Potential explosion of archetype combinations | Explicit opt‑in grouping keeps combination count controlled |
| Central structural churn on component add/remove | Localized mutation (only affected arrays) |
| Complex query planner | Straightforward view: main + projected foreign arrays |

Result: predictable performance and simpler mental model for targeted locality.

---

## 11. Hot Path Anatomy (View Iteration)
Pseudocode (conceptual):
```cpp
for (Sector* s : mainArray) {
    if (!s->aliveMaskBit(MainIdx)) continue;
    auto* mainComp = s->componentPtr<Main>();
    auto* other    = lookupForeign<Other>(s->id); // O(1) direct map
    // ... user function ...
}
```
No variant visitation, no dynamic dispatch; only mask test + pointer arithmetic + optional projection.

---

## 12. Memory Safety & Relocation

### Trivial vs Non‑Trivial Type Handling
The system automatically detects component triviality at compile time via `SectorLayoutMeta::isTrivial()`:

| Operation | Trivial Types | Non‑Trivial Types |
|-----------|--------------|-------------------|
| Defragmentation | `memmove` (batch) | Per‑element move ctor + dtor |
| Shift (insert middle) | `memmove` (batch) | Per‑element move (reverse order for right‑shift) |
| Copy array | `memcpy` (batch) | Per‑element copy ctor; refused if a component alive in it has none |
| Move array | Pointer swap | Pointer swap (same) |
| Erase | Mark dead bit | Mark dead + dtor call |

### Implementation Details
- `SectorLayoutMeta` stores a `trivial` flag computed from `std::is_trivially_copyable` for all grouped types.
- Computing that flag also names any component that turned out non‑trivial, since the cost is otherwise invisible: a compiler warning, plus one runtime report through `ecss::setTrivialityReporter` for the projects where the compile‑time half is swallowed (a PCH is a system header). Silence per type with `ecss::AllowNonTrivial<T>`, or entirely with `ECSS_NO_TRIVIALITY_WARNINGS`. See the [FAQ](faq.md#q-what-if-a-component-is-nontrivial).
- When `isTrivial() == true`: `ChunksAllocator::moveSectorsDataTrivial()` uses raw `memmove`.
- When `isTrivial() == false`: `Sector::moveSectorData()` invokes move constructors, properly destructs source, and placement‑news into destination.
- Shift operations iterate in correct order (backwards for right‑shift) to avoid overwriting source before move.

### Pin Safety
- Pins ensure no reader references stale addresses during relocation.
- Defragmentation aborts opportunistically if any pinned sector blocks movement.

> **Recommendation**: Keep components trivially movable/destructible whenever possible. If **all** grouped members in a `SectorsArray` are trivial, random (non‑tail) insertions and defragment moves degrade to `memmove` of contiguous bytes, greatly improving worst‑case cost. This advantage is per `SectorsArray` — having trivial components in one array does not affect others.

> **Non‑trivial types are fully supported**: `std::string`, `std::vector`, custom RAII types all work correctly. The system properly invokes constructors/destructors during all structural operations (copy, move, defragment, shift). Performance is lower than trivial types but correctness is guaranteed.

### What a component type must be
- **Movable, and the move must not throw.** Relocation moves sectors in place and has no way back; a move that throws ends the program.
- **Not necessarily copyable.** Move-only components can be added, moved in, relocated, and moved with their array. Copying the array throws `std::logic_error` if any is alive -- also for a type whose bytes could be copied but whose copy constructor is deleted.
- **Aligned to no more than `std::max_align_t`.** Chunks come from `calloc`. For SIMD data, store it unaligned and load it with the unaligned instructions, or keep a handle to aligned storage of your own.

---

## 13. Configuration Points
- `ThreadSafe` template parameter on `Registry`.
- Per grouped set defrag threshold setter.
- Optional explicit grouping via `registerArray<A,B,...>()`.
- `update()` cadence (e.g. once per frame) to amortize maintenance. In the thread-safe build
  placement is free: nothing in it waits, so it may be called from anywhere, including from
  inside iteration, and more than once. In the plain build it compacts outright, with no
  holds to tell it a view is open -- there, call it between passes.
- `setAutoMaintenance(bool)` to move the erase and compaction pass onto view creation. It does
  not replace `update()`: freeing retired memory is still done there, because a grace period
  counts how long a reader might still hold a buffer, not how many views have opened since.
- `Registry::setRetireGracePeriod(ticks)` sets that period for every array it owns, including
  ones registered later. Fixed at zero in the non-thread-safe build, where there are no
  lock-free readers to outlive. It counts calls to `tick()` / `update()` from any thread, not
  frames and not readers -- see [How long a snapshot lasts](#how-long-a-snapshot-lasts).
- `ECSS_BUILD_STATIC` in CMake (`ECSS_COMPILED` and `src/ecss.cpp` without it) to compile what is
  the same for every component type once for the program instead of in each file. The bodies are
  in `*.inl` beside the headers; what is inlined in hot loops stays in the headers either way.

---

## 14. Performance Intent (Qualitative)
- O(1) id→sector lookup.
- Append / tail insert amortized O(1).
- Random middle insert cost limited to shifting within the single affected `SectorsArray` (faster when trivial: raw `memmove`).
- Defrag proportional to moved sectors, early abort to keep worst‑case jitter low.

---

## 15. Extensibility Notes
- Additional component metadata (e.g., custom allocators, debug instrumentation) can wrap arrays without altering iteration semantics.
- Future systems (e.g., scheduling) can pin sector ranges for deterministic SOA transformations.

---

## 16. Summary
`ECSS` trades universal automatic archetype re‑composition for explicit, controllable grouping and deterministic low‑overhead memory management. The architecture emphasizes:
- Small surface area
- Predictable cache behavior
- Optional concurrency
- Cheap structural mutation isolated to the minimum necessary storage
- Improved random insertion & relocation speed when arrays use only trivial components

Refer back to the index or examples for practical usage patterns.
