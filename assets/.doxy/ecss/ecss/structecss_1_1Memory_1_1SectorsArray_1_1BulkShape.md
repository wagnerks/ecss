

# Struct ecss::Memory::SectorsArray::BulkShape



[**ClassList**](annotated.md) **>** [**BulkShape**](structecss_1_1Memory_1_1SectorsArray_1_1BulkShape.md)



_What one pass over a batch tells: its size and whether the cheap path can apply._ 






















## Public Attributes

| Type | Name |
| ---: | :--- |
|  bool | [**ascending**](#variable-ascending)   = `true`<br>_Strictly._  |
|  size\_t | [**count**](#variable-count)   = `0`<br> |
|  SectorId | [**maxId**](#variable-maxid)   = `0`<br> |
|  SectorId | [**minId**](#variable-minid)   = `0`<br>_The first id; the lowest one if ascending._  |












































## Public Attributes Documentation




### variable ascending 

_Strictly._ 
```C++
bool ecss::Memory::SectorsArray< ThreadSafe, Allocator >::BulkShape::ascending;
```




<hr>



### variable count 

```C++
size_t ecss::Memory::SectorsArray< ThreadSafe, Allocator >::BulkShape::count;
```




<hr>



### variable maxId 

```C++
SectorId ecss::Memory::SectorsArray< ThreadSafe, Allocator >::BulkShape::maxId;
```




<hr>



### variable minId 

_The first id; the lowest one if ascending._ 
```C++
SectorId ecss::Memory::SectorsArray< ThreadSafe, Allocator >::BulkShape::minId;
```




<hr>

------------------------------
The documentation for this class was generated from the following file `ecss/memory/SectorsArray.h`

