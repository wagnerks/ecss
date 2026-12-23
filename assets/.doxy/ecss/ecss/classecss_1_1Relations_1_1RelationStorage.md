

# Class ecss::Relations::RelationStorage

**template &lt;class R, bool ThreadSafe&gt;**



[**ClassList**](annotated.md) **>** [**ecss**](namespaceecss.md) **>** [**Relations**](namespaceecss_1_1Relations.md) **>** [**RelationStorage**](classecss_1_1Relations_1_1RelationStorage.md)



_Storage for one relation type._ [More...](#detailed-description)

* `#include <Relations.h>`



Inherits the following classes: [ecss::Relations::IRelationStorage](structecss_1_1Relations_1_1IRelationStorage.md)












## Classes

| Type | Name |
| ---: | :--- |
| struct | [**Edge**](structecss_1_1Relations_1_1RelationStorage_1_1Edge.md) <br> |














## Public Static Attributes

| Type | Name |
| ---: | :--- |
|  bool | [**kThreadSafe**](#variable-kthreadsafe)   = `ThreadSafe`<br> |




























## Public Functions

| Type | Name |
| ---: | :--- |
| virtual void | [**clearAll**](#function-clearall) () noexcept override<br>_Drop every edge, keeping the storage registered._  |
|  const Edge \* | [**edgeAt**](#function-edgeat-12) (uint32\_t index) noexcept const<br> |
|  Edge \* | [**edgeAt**](#function-edgeat-22) (uint32\_t index) noexcept<br> |
| virtual size\_t | [**edgeCount**](#function-edgecount) () noexcept override const<br> |
|  bool | [**hasRelation**](#function-hasrelation) (EntityId source, EntityId target) noexcept const<br> |
|  EdgeIndex | [**inHead**](#function-inhead) (EntityId target) noexcept const<br> |
|  SharedGuard&lt; ThreadSafe &gt; | [**lockShared**](#function-lockshared) () const<br> |
|  EdgeIndex | [**outHead**](#function-outhead) (EntityId source) noexcept const<br> |
|  void | [**relate**](#function-relate) (EntityId source, EntityId target, V && payload) noexcept<br>_Insert (source -&gt; target), or overwrite the payload of the existing edge._  |
|  void | [**relateOnly**](#function-relateonly) (EntityId source, EntityId target, V && payload) noexcept<br>_Drop every outgoing edge of_ `source` _, then insert (source -&gt; target), under one lock._ |
| virtual void | [**removeIncident**](#function-removeincident) (const EntityId \* first, const EntityId \* last) noexcept override<br>_Remove all edges of a batch of dying entities, under one lock._  |
|  void | [**removeIncoming**](#function-removeincoming) (EntityId target) noexcept<br> |
|  void | [**removeOutgoing**](#function-removeoutgoing) (EntityId source) noexcept<br> |
|  void | [**unrelate**](#function-unrelate) (EntityId source, EntityId target) noexcept<br> |
| virtual bool | [**validate**](#function-validate) () noexcept override const<br>_Every live edge is in both lists, degrees match list lengths, and no list points at a freed slot._  |
|   | [**~RelationStorage**](#function-relationstorage) () override<br> |


## Public Functions inherited from ecss::Relations::IRelationStorage

See [ecss::Relations::IRelationStorage](structecss_1_1Relations_1_1IRelationStorage.md)

| Type | Name |
| ---: | :--- |
| virtual void | [**clearAll**](structecss_1_1Relations_1_1IRelationStorage.md#function-clearall) () noexcept = 0<br>_Drop every edge, keeping the storage registered._  |
| virtual size\_t | [**edgeCount**](structecss_1_1Relations_1_1IRelationStorage.md#function-edgecount) () noexcept const = 0<br> |
| virtual void | [**removeIncident**](structecss_1_1Relations_1_1IRelationStorage.md#function-removeincident) (const EntityId \* first, const EntityId \* last) noexcept = 0<br>_Remove every edge that touches any id in [first, last)._  |
| virtual bool | [**validate**](structecss_1_1Relations_1_1IRelationStorage.md#function-validate) () noexcept const = 0<br>_Check the lists are consistent. For tests and debug builds._  |
| virtual  | [**~IRelationStorage**](structecss_1_1Relations_1_1IRelationStorage.md#function-irelationstorage) () = default<br> |






















































## Detailed Description


Edges sit in a pool and never move. Freed slots go to a free list. Each edge is in two doubly linked lists (source's outgoing, target's incoming), so removing a found edge is O(1).


@thread\_safety Internally synchronized in the thread-safe build. Reads take the shared lock (a query for the call, a view for as long as it lives), writes take the unique lock. Writing from a thread that holds a view deadlocks, because std::shared\_mutex is not recursive. 


    
## Public Static Attributes Documentation




### variable kThreadSafe 

```C++
bool ecss::Relations::RelationStorage< R, ThreadSafe >::kThreadSafe;
```




<hr>
## Public Functions Documentation




### function clearAll 

_Drop every edge, keeping the storage registered._ 
```C++
inline virtual void ecss::Relations::RelationStorage::clearAll () noexcept override
```



Implements [*ecss::Relations::IRelationStorage::clearAll*](structecss_1_1Relations_1_1IRelationStorage.md#function-clearall)


<hr>



### function edgeAt [1/2]

```C++
inline const Edge * ecss::Relations::RelationStorage::edgeAt (
    uint32_t index
) noexcept const
```




<hr>



### function edgeAt [2/2]

```C++
inline Edge * ecss::Relations::RelationStorage::edgeAt (
    uint32_t index
) noexcept
```




<hr>



### function edgeCount 

```C++
inline virtual size_t ecss::Relations::RelationStorage::edgeCount () noexcept override const
```



Implements [*ecss::Relations::IRelationStorage::edgeCount*](structecss_1_1Relations_1_1IRelationStorage.md#function-edgecount)


<hr>



### function hasRelation 

```C++
inline bool ecss::Relations::RelationStorage::hasRelation (
    EntityId source,
    EntityId target
) noexcept const
```




<hr>



### function inHead 

```C++
inline EdgeIndex ecss::Relations::RelationStorage::inHead (
    EntityId target
) noexcept const
```




<hr>



### function lockShared 

```C++
inline SharedGuard< ThreadSafe > ecss::Relations::RelationStorage::lockShared () const
```




<hr>



### function outHead 

```C++
inline EdgeIndex ecss::Relations::RelationStorage::outHead (
    EntityId source
) noexcept const
```




<hr>



### function relate 

_Insert (source -&gt; target), or overwrite the payload of the existing edge._ 
```C++
template<class V>
inline void ecss::Relations::RelationStorage::relate (
    EntityId source,
    EntityId target,
    V && payload
) noexcept
```




<hr>



### function relateOnly 

_Drop every outgoing edge of_ `source` _, then insert (source -&gt; target), under one lock._
```C++
template<class V>
inline void ecss::Relations::RelationStorage::relateOnly (
    EntityId source,
    EntityId target,
    V && payload
) noexcept
```




<hr>



### function removeIncident 

_Remove all edges of a batch of dying entities, under one lock._ 
```C++
inline virtual void ecss::Relations::RelationStorage::removeIncident (
    const EntityId * first,
    const EntityId * last
) noexcept override
```



For each id we empty the outgoing list, then the incoming one. Unlinking takes an edge out of both lists at once, so an edge is never seen twice. That covers a self-edge A -&gt; A and both ends dying in the same batch, with no extra bookkeeping. 


        
Implements [*ecss::Relations::IRelationStorage::removeIncident*](structecss_1_1Relations_1_1IRelationStorage.md#function-removeincident)


<hr>



### function removeIncoming 

```C++
inline void ecss::Relations::RelationStorage::removeIncoming (
    EntityId target
) noexcept
```




<hr>



### function removeOutgoing 

```C++
inline void ecss::Relations::RelationStorage::removeOutgoing (
    EntityId source
) noexcept
```




<hr>



### function unrelate 

```C++
inline void ecss::Relations::RelationStorage::unrelate (
    EntityId source,
    EntityId target
) noexcept
```




<hr>



### function validate 

_Every live edge is in both lists, degrees match list lengths, and no list points at a freed slot._ 
```C++
inline virtual bool ecss::Relations::RelationStorage::validate () noexcept override const
```



Implements [*ecss::Relations::IRelationStorage::validate*](structecss_1_1Relations_1_1IRelationStorage.md#function-validate)


<hr>



### function ~RelationStorage 

```C++
inline ecss::Relations::RelationStorage::~RelationStorage () override
```




<hr>

------------------------------
The documentation for this class was generated from the following file `ecss/Relations.h`

