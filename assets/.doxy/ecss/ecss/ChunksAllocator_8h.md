

# File ChunksAllocator.h



[**FileList**](files.md) **>** [**ecss**](dir_194708e763cf312315c6b23555bce86f.md) **>** [**memory**](dir_3333283e221f8a8f53c5923bc4c386e0.md) **>** [**ChunksAllocator.h**](ChunksAllocator_8h.md)

[Go to the source code of this file](ChunksAllocator_8h_source.md)



* `#include <algorithm>`
* `#include <atomic>`
* `#include <bit>`
* `#include <cassert>`
* `#include <cstdlib>`
* `#include <cstring>`
* `#include <new>`
* `#include <vector>`
* `#include <ecss/Types.h>`
* `#include <ecss/Ranges.h>`
* `#include <ecss/memory/SectorLayoutMeta.h>`
* `#include <ecss/memory/RetireAllocator.h>`













## Namespaces

| Type | Name |
| ---: | :--- |
| namespace | [**ecss**](namespaceecss.md) <br> |
| namespace | [**Memory**](namespaceecss_1_1Memory.md) <br> |


## Classes

| Type | Name |
| ---: | :--- |
| struct | [**ChunksAllocator**](structecss_1_1Memory_1_1ChunksAllocator.md) &lt;ChunkCapacity&gt;<br>_Chunked memory allocator for sector data._  |
| struct | [**ChunksView**](structecss_1_1Memory_1_1ChunksAllocator_1_1ChunksView.md) <br>_Consistent {chunk table, count} pair for lock-free readers._  |
| struct | [**Cursor**](structecss_1_1Memory_1_1ChunksAllocator_1_1Cursor.md) <br>[_**Cursor**_](structecss_1_1Memory_1_1ChunksAllocator_1_1Cursor.md) _for linear iteration over sector data._ |
| struct | [**RangesCursor**](structecss_1_1Memory_1_1ChunksAllocator_1_1RangesCursor.md) <br>[_**Cursor**_](structecss_1_1Memory_1_1ChunksAllocator_1_1Cursor.md) _for ranged iteration over sector data._ |



















































------------------------------
The documentation for this class was generated from the following file `ecss/memory/ChunksAllocator.h`

