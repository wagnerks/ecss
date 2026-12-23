

# Class ecss::Relations::RelationView

**template &lt;class Storage, bool Outgoing, bool WithPayload, class Payload&gt;**



[**ClassList**](annotated.md) **>** [**ecss**](namespaceecss.md) **>** [**Relations**](namespaceecss_1_1Relations.md) **>** [**RelationView**](classecss_1_1Relations_1_1RelationView.md)



_Iterable range over one adjacency list, holding the storage's shared guard._ [More...](#detailed-description)

* `#include <Relations.h>`















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**EdgeRef**](structecss_1_1Relations_1_1RelationView_1_1EdgeRef.md) <br>_What a payload-carrying view yields: both endpoints plus the edge's data._  |
| class | [**iterator**](classecss_1_1Relations_1_1RelationView_1_1iterator.md) <br> |


## Public Types

| Type | Name |
| ---: | :--- |
| typedef std::conditional\_t&lt; std::is\_const\_v&lt; Payload &gt;, const Edge \*, Edge \* &gt; | [**EdgePtr**](#typedef-edgeptr)  <br> |




















## Public Functions

| Type | Name |
| ---: | :--- |
|   | [**RelationView**](#function-relationview-12) () = default<br> |
|   | [**RelationView**](#function-relationview-22) (StorageRef storage, EdgeIndex head, SharedGuard&lt; Storage::kThreadSafe &gt; guard) noexcept<br> |
|  iterator | [**begin**](#function-begin) () noexcept const<br> |
|  bool | [**empty**](#function-empty) () noexcept const<br> |
|  iterator | [**end**](#function-end) () noexcept const<br> |




























## Detailed Description


The lock lives as long as the view. While it is held no edge can be removed and no slot reused, so the indices the view walks stay valid. Changing the same relation while holding a view deadlocks. 


    
## Public Types Documentation




### typedef EdgePtr 

```C++
using ecss::Relations::RelationView< Storage, Outgoing, WithPayload, Payload >::EdgePtr =  std::conditional_t<std::is_const_v<Payload>, const Edge*, Edge*>;
```




<hr>
## Public Functions Documentation




### function RelationView [1/2]

```C++
ecss::Relations::RelationView::RelationView () = default
```




<hr>



### function RelationView [2/2]

```C++
inline ecss::Relations::RelationView::RelationView (
    StorageRef storage,
    EdgeIndex head,
    SharedGuard< Storage::kThreadSafe > guard
) noexcept
```




<hr>



### function begin 

```C++
inline iterator ecss::Relations::RelationView::begin () noexcept const
```




<hr>



### function empty 

```C++
inline bool ecss::Relations::RelationView::empty () noexcept const
```




<hr>



### function end 

```C++
inline iterator ecss::Relations::RelationView::end () noexcept const
```




<hr>

------------------------------
The documentation for this class was generated from the following file `ecss/Relations.h`

