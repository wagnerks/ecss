

# File Relations.h



[**FileList**](files.md) **>** [**ecss**](dir_194708e763cf312315c6b23555bce86f.md) **>** [**Relations.h**](Relations_8h.md)

[Go to the source code of this file](Relations_8h_source.md)

_Typed directed relations between entities._ [More...](#detailed-description)

* `#include <atomic>`
* `#include <cassert>`
* `#include <concepts>`
* `#include <memory>`
* `#include <mutex>`
* `#include <shared_mutex>`
* `#include <type_traits>`
* `#include <vector>`
* `#include <ecss/Fwd.h>`













## Namespaces

| Type | Name |
| ---: | :--- |
| namespace | [**ecss**](namespaceecss.md) <br> |
| namespace | [**Relations**](namespaceecss_1_1Relations.md) <br> |


## Classes

| Type | Name |
| ---: | :--- |
| struct | [**Adjacency**](structecss_1_1Relations_1_1Adjacency.md) <br>[_**Adjacency**_](structecss_1_1Relations_1_1Adjacency.md) _list head for one entity in one direction._ |
| class | [**BlockArray**](classecss_1_1Relations_1_1BlockArray.md) &lt;class T, BlockShift&gt;<br>_Growable array of trivially-constructible T indexed by a dense id._  |
| struct | [**IRelationStorage**](structecss_1_1Relations_1_1IRelationStorage.md) <br>_Base without R, so the registry can sweep and validate every storage._  |
| class | [**RelationStorage**](classecss_1_1Relations_1_1RelationStorage.md) &lt;class R, ThreadSafe&gt;<br>_Storage for one relation type._  |
| struct | [**Edge**](structecss_1_1Relations_1_1RelationStorage_1_1Edge.md) <br> |
| class | [**RelationTypeIdGenerator**](classecss_1_1Relations_1_1RelationTypeIdGenerator.md) <br>_Dense sequential ids for relation types._  |
| class | [**RelationView**](classecss_1_1Relations_1_1RelationView.md) &lt;class Storage, Outgoing, WithPayload, class Payload&gt;<br>_Iterable range over one adjacency list, holding the storage's shared guard._  |
| struct | [**EdgeRef**](structecss_1_1Relations_1_1RelationView_1_1EdgeRef.md) <br>_What a payload-carrying view yields: both endpoints plus the edge's data._  |
| class | [**iterator**](classecss_1_1Relations_1_1RelationView_1_1iterator.md) <br> |
| struct | [**StructuralMutex**](structecss_1_1Relations_1_1StructuralMutex.md) &lt;ThreadSafe&gt;<br>_Per-storage structural lock, compiled away in the non-thread-safe build._  |
| struct | [**StructuralMutex&lt; false &gt;**](structecss_1_1Relations_1_1StructuralMutex_3_01false_01_4.md) &lt;&gt;<br> |
| struct | [**Guard**](structecss_1_1Relations_1_1StructuralMutex_3_01false_01_4_1_1Guard.md) &lt;&gt;<br> |


















































## Detailed Description


A component describes one entity. A relation is a directed edge between two entities, like "player holds sword". Each relation type has its own storage: a pool of edges that never move, each linked into its source's outgoing list and its target's incoming list. 


    

------------------------------
The documentation for this class was generated from the following file `ecss/Relations.h`

