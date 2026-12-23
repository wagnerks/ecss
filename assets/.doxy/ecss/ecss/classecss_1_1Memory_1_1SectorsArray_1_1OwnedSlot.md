

# Class ecss::Memory::SectorsArray::OwnedSlot



[**ClassList**](annotated.md) **>** [**OwnedSlot**](classecss_1_1Memory_1_1SectorsArray_1_1OwnedSlot.md)



_The same for callers that already own the quiescence precondition: the single-threaded build, and TS=false under a lock of the caller's. @thread\_safety Caller must ensure exclusive access._ 






































## Public Functions

| Type | Name |
| ---: | :--- |
|   | [**OwnedSlot**](#function-ownedslot-12) (const OwnedSlot &) = delete<br> |
|   | [**OwnedSlot**](#function-ownedslot-22) ([**SectorsArray**](classecss_1_1Memory_1_1SectorsArray.md) & array, SectorId sectorId) <br> |
|  OwnedSlot & | [**operator=**](#function-operator) (const OwnedSlot &) = delete<br> |
|  size\_t | [**pos**](#function-pos) () const<br> |
|   | [**~OwnedSlot**](#function-ownedslot) () <br> |




























## Public Functions Documentation




### function OwnedSlot [1/2]

```C++
OwnedSlot::OwnedSlot (
    const OwnedSlot &
) = delete
```




<hr>



### function OwnedSlot [2/2]

```C++
inline OwnedSlot::OwnedSlot (
    SectorsArray & array,
    SectorId sectorId
) 
```




<hr>



### function operator= 

```C++
OwnedSlot & OwnedSlot::operator= (
    const OwnedSlot &
) = delete
```




<hr>



### function pos 

```C++
inline size_t OwnedSlot::pos () const
```




<hr>



### function ~OwnedSlot 

```C++
inline OwnedSlot::~OwnedSlot () 
```




<hr>

------------------------------
The documentation for this class was generated from the following file `ecss/memory/SectorsArray.h`

