

# Namespace ecss::Relations



[**Namespace List**](namespaces.md) **>** [**ecss**](namespaceecss.md) **>** [**Relations**](namespaceecss_1_1Relations.md)




















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**Adjacency**](structecss_1_1Relations_1_1Adjacency.md) <br>[_**Adjacency**_](structecss_1_1Relations_1_1Adjacency.md) _list head for one entity in one direction._ |
| class | [**BlockArray**](classecss_1_1Relations_1_1BlockArray.md) &lt;class T, BlockShift&gt;<br>_Growable array of trivially-constructible T indexed by a dense id._  |
| struct | [**IRelationStorage**](structecss_1_1Relations_1_1IRelationStorage.md) <br>_Base without R, so the registry can sweep and validate every storage._  |
| class | [**RelationStorage**](classecss_1_1Relations_1_1RelationStorage.md) &lt;class R, ThreadSafe&gt;<br>_Storage for one relation type._  |
| class | [**RelationTypeIdGenerator**](classecss_1_1Relations_1_1RelationTypeIdGenerator.md) <br>_Dense sequential ids for relation types._  |
| class | [**RelationView**](classecss_1_1Relations_1_1RelationView.md) &lt;class Storage, Outgoing, WithPayload, class Payload&gt;<br>_Iterable range over one adjacency list, holding the storage's shared guard._  |
| struct | [**StructuralMutex**](structecss_1_1Relations_1_1StructuralMutex.md) &lt;ThreadSafe&gt;<br>_Per-storage structural lock, compiled away in the non-thread-safe build._  |
| struct | [**StructuralMutex&lt; false &gt;**](structecss_1_1Relations_1_1StructuralMutex_3_01false_01_4.md) &lt;&gt;<br> |


## Public Types

| Type | Name |
| ---: | :--- |
| enum uint32\_t | [**EdgeIndex**](#enum-edgeindex)  <br>_Index into a relation storage's edge pool._  |
| typedef decltype(std::declval&lt; const [**StructuralMutex**](structecss_1_1Relations_1_1StructuralMutex.md)&lt; ThreadSafe &gt; & &gt;().shared()) | [**SharedGuard**](#typedef-sharedguard)  <br> |




## Public Attributes

| Type | Name |
| ---: | :--- |
|  EdgeIndex | [**kNoEdge**](#variable-knoedge)   = `static\_cast&lt;EdgeIndex&gt;(~uint32\_t{ 0 })`<br> |
















## Public Functions

| Type | Name |
| ---: | :--- |
|  FORCE\_INLINE constexpr EdgeIndex | [**edgeIndex**](#function-edgeindex) (uint32\_t v) noexcept<br> |
|  FORCE\_INLINE constexpr uint32\_t | [**raw**](#function-raw) (EdgeIndex e) noexcept<br> |




























## Public Types Documentation




### enum EdgeIndex 

_Index into a relation storage's edge pool._ 
```C++
enum ecss::Relations::EdgeIndex;
```



A separate type, not a bare uint32\_t. An Edge holds two EntityId and four EdgeIndex of the same width, and mixing them up would compile without a word. 


        

<hr>



### typedef SharedGuard 

```C++
using ecss::Relations::SharedGuard =  decltype(std::declval<const StructuralMutex<ThreadSafe>&>().shared());
```




<hr>
## Public Attributes Documentation




### variable kNoEdge 

```C++
EdgeIndex ecss::Relations::kNoEdge;
```




<hr>
## Public Functions Documentation




### function edgeIndex 

```C++
FORCE_INLINE constexpr EdgeIndex ecss::Relations::edgeIndex (
    uint32_t v
) noexcept
```




<hr>



### function raw 

```C++
FORCE_INLINE constexpr uint32_t ecss::Relations::raw (
    EdgeIndex e
) noexcept
```




<hr>

------------------------------
The documentation for this class was generated from the following file `ecss/Relations.h`

