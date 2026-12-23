

# Struct ecss::Relations::IRelationStorage



[**ClassList**](annotated.md) **>** [**ecss**](namespaceecss.md) **>** [**Relations**](namespaceecss_1_1Relations.md) **>** [**IRelationStorage**](structecss_1_1Relations_1_1IRelationStorage.md)



_Base without R, so the registry can sweep and validate every storage._ 

* `#include <Relations.h>`





Inherited by the following classes: [ecss::Relations::RelationStorage](classecss_1_1Relations_1_1RelationStorage.md)
































## Public Functions

| Type | Name |
| ---: | :--- |
| virtual void | [**clearAll**](#function-clearall) () noexcept = 0<br>_Drop every edge, keeping the storage registered._  |
| virtual size\_t | [**edgeCount**](#function-edgecount) () noexcept const = 0<br> |
| virtual void | [**removeIncident**](#function-removeincident) (const EntityId \* first, const EntityId \* last) noexcept = 0<br>_Remove every edge that touches any id in [first, last)._  |
| virtual bool | [**validate**](#function-validate) () noexcept const = 0<br>_Check the lists are consistent. For tests and debug builds._  |
| virtual  | [**~IRelationStorage**](#function-irelationstorage) () = default<br> |




























## Public Functions Documentation




### function clearAll 

_Drop every edge, keeping the storage registered._ 
```C++
virtual void ecss::Relations::IRelationStorage::clearAll () noexcept = 0
```




<hr>



### function edgeCount 

```C++
virtual size_t ecss::Relations::IRelationStorage::edgeCount () noexcept const = 0
```




<hr>



### function removeIncident 

_Remove every edge that touches any id in [first, last)._ 
```C++
virtual void ecss::Relations::IRelationStorage::removeIncident (
    const EntityId * first,
    const EntityId * last
) noexcept = 0
```




<hr>



### function validate 

_Check the lists are consistent. For tests and debug builds._ 
```C++
virtual bool ecss::Relations::IRelationStorage::validate () noexcept const = 0
```




<hr>



### function ~IRelationStorage 

```C++
virtual ecss::Relations::IRelationStorage::~IRelationStorage () = default
```




<hr>

------------------------------
The documentation for this class was generated from the following file `ecss/Relations.h`

