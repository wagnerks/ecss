

# Struct ecss\_test::Ledger

**template &lt;class Tag&gt;**



[**ClassList**](annotated.md) **>** [**ecss\_test**](namespaceecss__test.md) **>** [**Ledger**](structecss__test_1_1Ledger.md)



[More...](#detailed-description)

* `#include <LifetimeProbe.h>`























## Public Static Attributes

| Type | Name |
| ---: | :--- |
|  std::set&lt; const void \* &gt; | [**alive**](#variable-alive)  <br> |
|  int | [**copiesBeforeThrow**](#variable-copiesbeforethrow)   = `-1`<br>_Copies left before a copy throws; negative means never._  |
|  size\_t | [**errors**](#variable-errors)   = `0`<br> |
|  std::mutex | [**mutex**](#variable-mutex)  <br> |
















## Public Static Functions

| Type | Name |
| ---: | :--- |
|  void | [**born**](#function-born) (const void \* p) <br> |
|  size\_t | [**count**](#function-count) () <br> |
|  void | [**died**](#function-died) (const void \* p) <br> |
|  bool | [**isAlive**](#function-isalive) (const void \* p) <br> |
|  void | [**reset**](#function-reset) () <br> |


























## Detailed Description


Every object of a probed type that is alive right now, by address. A destructor run on bytes nobody constructed, or a constructor run over a live object, is counted as an error  in any build, with or without a sanitizer. 


    
## Public Static Attributes Documentation




### variable alive 

```C++
std::set<const void*> ecss_test::Ledger< Tag >::alive;
```




<hr>



### variable copiesBeforeThrow 

_Copies left before a copy throws; negative means never._ 
```C++
int ecss_test::Ledger< Tag >::copiesBeforeThrow;
```




<hr>



### variable errors 

```C++
size_t ecss_test::Ledger< Tag >::errors;
```




<hr>



### variable mutex 

```C++
std::mutex ecss_test::Ledger< Tag >::mutex;
```




<hr>
## Public Static Functions Documentation




### function born 

```C++
static inline void ecss_test::Ledger::born (
    const void * p
) 
```




<hr>



### function count 

```C++
static inline size_t ecss_test::Ledger::count () 
```




<hr>



### function died 

```C++
static inline void ecss_test::Ledger::died (
    const void * p
) 
```




<hr>



### function isAlive 

```C++
static inline bool ecss_test::Ledger::isAlive (
    const void * p
) 
```




<hr>



### function reset 

```C++
static inline void ecss_test::Ledger::reset () 
```




<hr>

------------------------------
The documentation for this class was generated from the following file `tests/LifetimeProbe.h`

