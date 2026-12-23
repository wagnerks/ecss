

# Namespace ecss::types



[**Namespace List**](namespaces.md) **>** [**ecss**](namespaceecss.md) **>** [**types**](namespaceecss_1_1types.md)




















## Classes

| Type | Name |
| ---: | :--- |
| struct | [**SectorOffsets**](structecss_1_1types_1_1SectorOffsets.md) &lt;N&gt;<br>_Where each component of a sector starts, and how far apart two sectors are._  |






## Public Attributes

| Type | Name |
| ---: | :--- |
|  bool | [**areUnique**](#variable-areunique)   = `true`<br> |
|  bool | [**areUnique&lt; T, Ts... &gt;**](#variable-areunique-t-ts)   = `(!std::is\_same\_v&lt;T, Ts&gt; && ...) && areUnique&lt;Ts...&gt;`<br> |
|  bool | [**isLockFreeAtomic**](#variable-islockfreeatomic)   = `std::atomic&lt;T&gt;::is\_always\_lock\_free`<br>_Compile-time guard for state the design assumes is genuinely lock-free._  |
|  [**SectorOffsets**](structecss_1_1types_1_1SectorOffsets.md)&lt; sizeof...(Types)&gt; | [**sectorOffsets**](#variable-sectoroffsets)   = `layOut&lt;sizeof...(Types)&gt;({ sizeof(Types)... }, { alignof(Types)... })`<br>_The layout of a sector holding these components._  |
|  size\_t | [**typeIndex**](#variable-typeindex)   = `0`<br> |
|  size\_t | [**typeIndex&lt; T, Ts... &gt;**](#variable-typeindex-t-ts)   = `getIndex&lt;T, Ts...&gt;()`<br> |
















## Public Functions

| Type | Name |
| ---: | :--- |
|  int | [**getIndex**](#function-getindex) () <br> |
|  int | [**getIndex**](#function-getindex) (int x=0) <br> |
|  [**SectorOffsets**](structecss_1_1types_1_1SectorOffsets.md)&lt; N &gt; | [**layOut**](#function-layout) (const size\_t(&) sizes, const size\_t(&) alignments) <br>_Lay components out one after another, each aligned, in the order given. Told only the sizes and the alignments: it is the same for all packs of one length, where a tuple of the types would be another class to build for each._  |




























## Public Attributes Documentation




### variable areUnique 

```C++
bool ecss::types::areUnique;
```




<hr>



### variable areUnique&lt; T, Ts... &gt; 

```C++
bool ecss::types::areUnique< T, Ts... >;
```




<hr>



### variable isLockFreeAtomic 

_Compile-time guard for state the design assumes is genuinely lock-free._ 
```C++
bool ecss::types::isLockFreeAtomic;
```



A std::atomic whose payload exceeds the platform word size silently falls back to a lock table inside the standard library. Nothing at the call site says so, and the cost only shows up as readers that refuse to scale  which is exactly how a 16-byte std::atomic&lt;SparseView&gt; ended up serialising every sparse lookup in this library through a process-global spin lock.


Rule: every atomic on a hot path gets a static\_assert with this next to it. 


        

<hr>



### variable sectorOffsets 

_The layout of a sector holding these components._ 
```C++
SectorOffsets<sizeof...(Types)> ecss::types::sectorOffsets;
```




<hr>



### variable typeIndex 

```C++
size_t ecss::types::typeIndex;
```




<hr>



### variable typeIndex&lt; T, Ts... &gt; 

```C++
size_t ecss::types::typeIndex< T, Ts... >;
```




<hr>
## Public Functions Documentation




### function getIndex 

```C++
template<typename T, typename... Ts>
int ecss::types::getIndex () 
```




<hr>



### function getIndex 

```C++
template<typename T>
int ecss::types::getIndex (
    int x=0
) 
```




<hr>



### function layOut 

_Lay components out one after another, each aligned, in the order given. Told only the sizes and the alignments: it is the same for all packs of one length, where a tuple of the types would be another class to build for each._ 
```C++
template<size_t N>
SectorOffsets < N > ecss::types::layOut (
    const size_t(&) sizes,
    const size_t(&) alignments
) 
```




<hr>

------------------------------
The documentation for this class was generated from the following file `ecss/Types.h`

