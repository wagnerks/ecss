

# Struct ecss::Relations::RelationView::EdgeRef



[**ClassList**](annotated.md) **>** [**ecss**](namespaceecss.md) **>** [**Relations**](namespaceecss_1_1Relations.md) **>** [**RelationView**](classecss_1_1Relations_1_1RelationView.md) **>** [**EdgeRef**](structecss_1_1Relations_1_1RelationView_1_1EdgeRef.md)



_What a payload-carrying view yields: both endpoints plus the edge's data._ [More...](#detailed-description)

* `#include <Relations.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  EdgePtr | [**edge**](#variable-edge)  <br> |
















## Public Functions

| Type | Name |
| ---: | :--- |
|  Payload & | [**data**](#function-data) () noexcept const<br> |
|  EntityId | [**source**](#function-source) () noexcept const<br> |
|  EntityId | [**target**](#function-target) () noexcept const<br> |




























## Detailed Description


Constness comes from the pointer: a const [**Registry**](classecss_1_1Registry.md) gives const R&, a non-const one gives R&, and no cast is needed. 


    
## Public Attributes Documentation




### variable edge 

```C++
EdgePtr ecss::Relations::RelationView< Storage, Outgoing, WithPayload, Payload >::EdgeRef::edge;
```




<hr>
## Public Functions Documentation




### function data 

```C++
inline Payload & ecss::Relations::RelationView::EdgeRef::data () noexcept const
```




<hr>



### function source 

```C++
inline EntityId ecss::Relations::RelationView::EdgeRef::source () noexcept const
```




<hr>



### function target 

```C++
inline EntityId ecss::Relations::RelationView::EdgeRef::target () noexcept const
```




<hr>

------------------------------
The documentation for this class was generated from the following file `ecss/Relations.h`

