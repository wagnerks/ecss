

# Class ecss::Relations::RelationTypeIdGenerator



[**ClassList**](annotated.md) **>** [**ecss**](namespaceecss.md) **>** [**Relations**](namespaceecss_1_1Relations.md) **>** [**RelationTypeIdGenerator**](classecss_1_1Relations_1_1RelationTypeIdGenerator.md)



_Dense sequential ids for relation types._ [More...](#detailed-description)

* `#include <Relations.h>`







































## Public Static Functions

| Type | Name |
| ---: | :--- |
|  uint32\_t | [**count**](#function-count) () noexcept<br> |
|  uint32\_t | [**getId**](#function-getid) () noexcept<br> |


























## Detailed Description


Separate from component ids, so `struct Parent {}` can be both a component and a relation without the two getting mixed up. 


    
## Public Static Functions Documentation




### function count 

```C++
static inline uint32_t ecss::Relations::RelationTypeIdGenerator::count () noexcept
```




<hr>



### function getId 

```C++
template<class R>
static inline uint32_t ecss::Relations::RelationTypeIdGenerator::getId () noexcept
```




<hr>

------------------------------
The documentation for this class was generated from the following file `ecss/Relations.h`

