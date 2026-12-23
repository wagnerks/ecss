

# Class ecss::Relations::BlockArray

**template &lt;class T, uint32\_t BlockShift&gt;**



[**ClassList**](annotated.md) **>** [**ecss**](namespaceecss.md) **>** [**Relations**](namespaceecss_1_1Relations.md) **>** [**BlockArray**](classecss_1_1Relations_1_1BlockArray.md)



_Growable array of trivially-constructible T indexed by a dense id._ [More...](#detailed-description)

* `#include <Relations.h>`





































## Public Functions

| Type | Name |
| ---: | :--- |
|  void | [**clear**](#function-clear) () noexcept<br> |
|  uint32\_t | [**committedEnd**](#function-committedend) () noexcept const<br>_One past the highest index any committed block can hold._  |
|  T & | [**ensure**](#function-ensure) (uint32\_t index) <br>_Reach_ `index` _, committing its block if absent._ |
|  const T \* | [**find**](#function-find-12) (uint32\_t index) noexcept const<br> |
|  T \* | [**find**](#function-find-22) (uint32\_t index) noexcept<br> |




























## Detailed Description


Blocks are allocated once and never moved, so element addresses stay valid. Only blocks for ids actually in use get allocated, so a relation between fifty entities doesn't cost an array as big as the highest entity id. 


    
## Public Functions Documentation




### function clear 

```C++
inline void ecss::Relations::BlockArray::clear () noexcept
```




<hr>



### function committedEnd 

_One past the highest index any committed block can hold._ 
```C++
inline uint32_t ecss::Relations::BlockArray::committedEnd () noexcept const
```




<hr>



### function ensure 

_Reach_ `index` _, committing its block if absent._
```C++
inline T & ecss::Relations::BlockArray::ensure (
    uint32_t index
) 
```




<hr>



### function find [1/2]

```C++
inline const T * ecss::Relations::BlockArray::find (
    uint32_t index
) noexcept const
```




<hr>



### function find [2/2]

```C++
inline T * ecss::Relations::BlockArray::find (
    uint32_t index
) noexcept
```




<hr>

------------------------------
The documentation for this class was generated from the following file `ecss/Relations.h`

