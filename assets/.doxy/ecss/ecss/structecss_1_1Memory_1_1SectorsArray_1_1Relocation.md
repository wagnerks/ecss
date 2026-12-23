

# Struct ecss::Memory::SectorsArray::Relocation



[**ClassList**](annotated.md) **>** [**ecss**](namespaceecss.md) **>** [**Memory**](namespaceecss_1_1Memory.md) **>** [**SectorsArray**](classecss_1_1Memory_1_1SectorsArray.md) **>** [**Relocation**](structecss_1_1Memory_1_1SectorsArray_1_1Relocation.md)



_RAII publication of "sectors are being moved", for those who look without a pin._ [More...](#detailed-description)

* `#include <SectorsArray.h>`





















## Public Attributes

| Type | Name |
| ---: | :--- |
|  const [**SectorsArray**](classecss_1_1Memory_1_1SectorsArray.md) & | [**arr**](#variable-arr)  <br> |
|  bool | [**nested**](#variable-nested)   = `false`<br> |
















## Public Functions

| Type | Name |
| ---: | :--- |
|   | [**Relocation**](#function-relocation-12) (const [**Relocation**](structecss_1_1Memory_1_1SectorsArray_1_1Relocation.md) &) = delete<br> |
|   | [**Relocation**](#function-relocation-22) (const [**SectorsArray**](classecss_1_1Memory_1_1SectorsArray.md) & owner) noexcept<br> |
|  [**Relocation**](structecss_1_1Memory_1_1SectorsArray_1_1Relocation.md) & | [**operator=**](#function-operator) (const [**Relocation**](structecss_1_1Memory_1_1SectorsArray_1_1Relocation.md) &) = delete<br> |
|   | [**~Relocation**](#function-relocation) () <br> |


## Public Static Functions

| Type | Name |
| ---: | :--- |
|  void | [**begin**](#function-begin) (const [**SectorsArray**](classecss_1_1Memory_1_1SectorsArray.md) & arr) noexcept<br> |
|  void | [**end**](#function-end) (const [**SectorsArray**](classecss_1_1Memory_1_1SectorsArray.md) & arr) noexcept<br> |


























## Detailed Description


A hold and hasComponent() do not care about a sector changed in place, only about sectors changing places. So this is separate from the epoch above, and the same handshake: it is published before the writer's last look at the holds, and a hold is published before its owner looks here. Made under the write lock; one inside another counts as one. 


    
## Public Attributes Documentation




### variable arr 

```C++
const SectorsArray& ecss::Memory::SectorsArray< ThreadSafe, Allocator >::Relocation::arr;
```




<hr>



### variable nested 

```C++
bool ecss::Memory::SectorsArray< ThreadSafe, Allocator >::Relocation::nested;
```




<hr>
## Public Functions Documentation




### function Relocation [1/2]

```C++
ecss::Memory::SectorsArray::Relocation::Relocation (
    const Relocation &
) = delete
```




<hr>



### function Relocation [2/2]

```C++
inline explicit ecss::Memory::SectorsArray::Relocation::Relocation (
    const SectorsArray & owner
) noexcept
```




<hr>



### function operator= 

```C++
Relocation & ecss::Memory::SectorsArray::Relocation::operator= (
    const Relocation &
) = delete
```




<hr>



### function ~Relocation 

```C++
inline ecss::Memory::SectorsArray::Relocation::~Relocation () 
```




<hr>
## Public Static Functions Documentation




### function begin 

```C++
static inline void ecss::Memory::SectorsArray::Relocation::begin (
    const SectorsArray & arr
) noexcept
```




<hr>



### function end 

```C++
static inline void ecss::Memory::SectorsArray::Relocation::end (
    const SectorsArray & arr
) noexcept
```




<hr>

------------------------------
The documentation for this class was generated from the following file `ecss/memory/SectorsArray.h`

