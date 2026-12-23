

# Struct ecss::Relations::Adjacency



[**ClassList**](annotated.md) **>** [**ecss**](namespaceecss.md) **>** [**Relations**](namespaceecss_1_1Relations.md) **>** [**Adjacency**](structecss_1_1Relations_1_1Adjacency.md)



[_**Adjacency**_](structecss_1_1Relations_1_1Adjacency.md) _list head for one entity in one direction._

* `#include <Relations.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  uint32\_t | [**degree**](#variable-degree)   = `0`<br>_List length. Lets a lookup walk the shorter of the two lists._  |
|  EdgeIndex | [**head**](#variable-head)   = `kNoEdge`<br> |












































## Public Attributes Documentation




### variable degree 

_List length. Lets a lookup walk the shorter of the two lists._ 
```C++
uint32_t ecss::Relations::Adjacency::degree;
```




<hr>



### variable head 

```C++
EdgeIndex ecss::Relations::Adjacency::head;
```




<hr>

------------------------------
The documentation for this class was generated from the following file `ecss/Relations.h`

