

# Class ecss::Memory::SectorsArray::LockedSlot



[**ClassList**](annotated.md) **>** [**LockedSlot**](classecss_1_1Memory_1_1SectorsArray_1_1LockedSlot.md)



_The array held for one insertion, and the slot a component of any type goes into._ [More...](#detailed-description)






































## Public Functions

| Type | Name |
| ---: | :--- |
|   | [**LockedSlot**](#function-lockedslot-12) (const LockedSlot &) = delete<br> |
|   | [**LockedSlot**](#function-lockedslot-22) ([**SectorsArray**](classecss_1_1Memory_1_1SectorsArray.md) & array, SectorId sectorId) noexcept<br> |
|  LockedSlot & | [**operator=**](#function-operator) (const LockedSlot &) = delete<br> |
|  size\_t | [**pos**](#function-pos) () const<br> |
|   | [**~LockedSlot**](#function-lockedslot) () <br> |




























## Detailed Description


Finding the slot is most of an insertion and is the same for every component type, so it is code of its own, there once. The typed caller builds the component at pos() while this lives; when it goes, the slot is counted as filled and the array is let go.


Appends and overwrites only need the target sector unpinned. A middle insert also shifts every following sector, so it additionally needs quiescence  but that is only discoverable under the lock, hence the two tiers: tryAcquireSlotImpl declines with kNoSlot, the lock is released, and the insert goes the way of every other change that moves sectors. @thread\_safety Internally synchronized; blocks. Two tiers, because how much it must wait for is only knowable under the lock. An append or an overwrite of an existing id proceeds immediately; an id landing in the middle needs the array quiescent, and that wait happens after the lock is dropped. 


    
## Public Functions Documentation




### function LockedSlot [1/2]

```C++
LockedSlot::LockedSlot (
    const LockedSlot &
) = delete
```




<hr>



### function LockedSlot [2/2]

```C++
LockedSlot::LockedSlot (
    SectorsArray & array,
    SectorId sectorId
) noexcept
```




<hr>



### function operator= 

```C++
LockedSlot & LockedSlot::operator= (
    const LockedSlot &
) = delete
```




<hr>



### function pos 

```C++
inline size_t LockedSlot::pos () const
```




<hr>



### function ~LockedSlot 

```C++
inline LockedSlot::~LockedSlot () 
```




<hr>

------------------------------
The documentation for this class was generated from the following file `ecss/memory/SectorsArray.h`

