

# File LifetimeProbe.h



[**FileList**](files.md) **>** [**tests**](dir_59425e443f801f1f2fd8bbe4959a3ccf.md) **>** [**LifetimeProbe.h**](LifetimeProbe_8h.md)

[Go to the source code of this file](LifetimeProbe_8h_source.md)



* `#include <cstddef>`
* `#include <mutex>`
* `#include <set>`
* `#include <stdexcept>`













## Namespaces

| Type | Name |
| ---: | :--- |
| namespace | [**ecss\_test**](namespaceecss__test.md) <br> |


## Classes

| Type | Name |
| ---: | :--- |
| struct | [**Copyable**](structecss__test_1_1Copyable.md) &lt;class Tag&gt;<br>[_**Copyable**_](structecss__test_1_1Copyable.md) _and movable; a copy throws when the ledger says so._ |
| struct | [**Ledger**](structecss__test_1_1Ledger.md) &lt;class Tag&gt;<br> |
| struct | [**MoveOnly**](structecss__test_1_1MoveOnly.md) &lt;class Tag&gt;<br>_Owns something: it can be handed over and never duplicated._  |

















































## Macros

| Type | Name |
| ---: | :--- |
| define  | [**ECSS\_TEST\_ASAN**](LifetimeProbe_8h.md#define-ecss_test_asan)  `0`<br> |
| define  | [**ECSS\_TEST\_TSAN**](LifetimeProbe_8h.md#define-ecss_test_tsan)  `0`<br> |

## Macro Definition Documentation





### define ECSS\_TEST\_ASAN 

```C++
#define ECSS_TEST_ASAN `0`
```




<hr>



### define ECSS\_TEST\_TSAN 

```C++
#define ECSS_TEST_TSAN `0`
```




<hr>

------------------------------
The documentation for this class was generated from the following file `tests/LifetimeProbe.h`

