

# Struct ecss\_test::MoveOnly

**template &lt;class Tag&gt;**



[**ClassList**](annotated.md) **>** [**ecss\_test**](namespaceecss__test.md) **>** [**MoveOnly**](structecss__test_1_1MoveOnly.md)



_Owns something: it can be handed over and never duplicated._ 

* `#include <LifetimeProbe.h>`

















## Public Types

| Type | Name |
| ---: | :--- |
| typedef [**Ledger**](structecss__test_1_1Ledger.md)&lt; Tag &gt; | [**Log**](#typedef-log)  <br> |




## Public Attributes

| Type | Name |
| ---: | :--- |
|  int | [**value**](#variable-value)  <br> |
















## Public Functions

| Type | Name |
| ---: | :--- |
|   | [**MoveOnly**](#function-moveonly-13) (const [**MoveOnly**](structecss__test_1_1MoveOnly.md) &) = delete<br> |
|   | [**MoveOnly**](#function-moveonly-23) (int v=0) <br> |
|   | [**MoveOnly**](#function-moveonly-33) ([**MoveOnly**](structecss__test_1_1MoveOnly.md) && o) noexcept<br> |
|  [**MoveOnly**](structecss__test_1_1MoveOnly.md) & | [**operator=**](#function-operator) (const [**MoveOnly**](structecss__test_1_1MoveOnly.md) &) = delete<br> |
|  [**MoveOnly**](structecss__test_1_1MoveOnly.md) & | [**operator=**](#function-operator_1) ([**MoveOnly**](structecss__test_1_1MoveOnly.md) &&) noexcept<br> |
|   | [**~MoveOnly**](#function-moveonly) () <br> |




























## Public Types Documentation




### typedef Log 

```C++
using ecss_test::MoveOnly< Tag >::Log =  Ledger<Tag>;
```




<hr>
## Public Attributes Documentation




### variable value 

```C++
int ecss_test::MoveOnly< Tag >::value;
```




<hr>
## Public Functions Documentation




### function MoveOnly [1/3]

```C++
ecss_test::MoveOnly::MoveOnly (
    const MoveOnly &
) = delete
```




<hr>



### function MoveOnly [2/3]

```C++
inline explicit ecss_test::MoveOnly::MoveOnly (
    int v=0
) 
```




<hr>



### function MoveOnly [3/3]

```C++
inline ecss_test::MoveOnly::MoveOnly (
    MoveOnly && o
) noexcept
```




<hr>



### function operator= 

```C++
MoveOnly & ecss_test::MoveOnly::operator= (
    const MoveOnly &
) = delete
```




<hr>



### function operator= 

```C++
MoveOnly & ecss_test::MoveOnly::operator= (
    MoveOnly &&
) noexcept
```




<hr>



### function ~MoveOnly 

```C++
inline ecss_test::MoveOnly::~MoveOnly () 
```




<hr>

------------------------------
The documentation for this class was generated from the following file `tests/LifetimeProbe.h`

