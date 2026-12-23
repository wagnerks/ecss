

# Struct ecss::Relations::StructuralMutex

**template &lt;bool ThreadSafe&gt;**



[**ClassList**](annotated.md) **>** [**ecss**](namespaceecss.md) **>** [**Relations**](namespaceecss_1_1Relations.md) **>** [**StructuralMutex**](structecss_1_1Relations_1_1StructuralMutex.md)



_Per-storage structural lock, compiled away in the non-thread-safe build._ [More...](#detailed-description)

* `#include <Relations.h>`





































## Public Functions

| Type | Name |
| ---: | :--- |
|  std::shared\_lock&lt; std::shared\_mutex &gt; | [**shared**](#function-shared) () const<br> |
|  std::unique\_lock&lt; std::shared\_mutex &gt; | [**unique**](#function-unique) () const<br> |




























## Detailed Description


Reads take a shared lock instead of going lock-free. Edges don't move, but that is not enough: a freed slot can be given to another edge while a reader still holds its index. With the lock held, nobody can remove an edge while someone is reading. 


    
## Public Functions Documentation




### function shared 

```C++
inline std::shared_lock< std::shared_mutex > ecss::Relations::StructuralMutex::shared () const
```




<hr>



### function unique 

```C++
inline std::unique_lock< std::shared_mutex > ecss::Relations::StructuralMutex::unique () const
```




<hr>

------------------------------
The documentation for this class was generated from the following file `ecss/Relations.h`

