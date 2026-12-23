

# Struct ecss\_test::Copyable

**template &lt;class Tag&gt;**



[**ClassList**](annotated.md) **>** [**ecss\_test**](namespaceecss__test.md) **>** [**Copyable**](structecss__test_1_1Copyable.md)



[_**Copyable**_](structecss__test_1_1Copyable.md) _and movable; a copy throws when the ledger says so._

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
|   | [**Copyable**](#function-copyable-13) (const [**Copyable**](structecss__test_1_1Copyable.md) & o) <br> |
|   | [**Copyable**](#function-copyable-23) ([**Copyable**](structecss__test_1_1Copyable.md) && o) noexcept<br> |
|   | [**Copyable**](#function-copyable-33) (int v=0) <br> |
|  [**Copyable**](structecss__test_1_1Copyable.md) & | [**operator=**](#function-operator) (const [**Copyable**](structecss__test_1_1Copyable.md) &) = default<br> |
|  [**Copyable**](structecss__test_1_1Copyable.md) & | [**operator=**](#function-operator_1) ([**Copyable**](structecss__test_1_1Copyable.md) &&) noexcept<br> |
|   | [**~Copyable**](#function-copyable) () <br> |




























## Public Types Documentation




### typedef Log 

```C++
using ecss_test::Copyable< Tag >::Log =  Ledger<Tag>;
```




<hr>
## Public Attributes Documentation




### variable value 

```C++
int ecss_test::Copyable< Tag >::value;
```




<hr>
## Public Functions Documentation




### function Copyable [1/3]

```C++
inline ecss_test::Copyable::Copyable (
    const Copyable & o
) 
```




<hr>



### function Copyable [2/3]

```C++
inline ecss_test::Copyable::Copyable (
    Copyable && o
) noexcept
```




<hr>



### function Copyable [3/3]

```C++
inline explicit ecss_test::Copyable::Copyable (
    int v=0
) 
```




<hr>



### function operator= 

```C++
Copyable & ecss_test::Copyable::operator= (
    const Copyable &
) = default
```




<hr>



### function operator= 

```C++
Copyable & ecss_test::Copyable::operator= (
    Copyable &&
) noexcept
```




<hr>



### function ~Copyable 

```C++
inline ecss_test::Copyable::~Copyable () 
```




<hr>

------------------------------
The documentation for this class was generated from the following file `tests/LifetimeProbe.h`

