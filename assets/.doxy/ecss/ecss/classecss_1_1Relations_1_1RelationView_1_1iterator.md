

# Class ecss::Relations::RelationView::iterator



[**ClassList**](annotated.md) **>** [**ecss**](namespaceecss.md) **>** [**Relations**](namespaceecss_1_1Relations.md) **>** [**RelationView**](classecss_1_1Relations_1_1RelationView.md) **>** [**iterator**](classecss_1_1Relations_1_1RelationView_1_1iterator.md)










































## Public Functions

| Type | Name |
| ---: | :--- |
|   | [**iterator**](#function-iterator-12) () = default<br> |
|   | [**iterator**](#function-iterator-22) (StorageRef storage, EdgeIndex at) noexcept<br> |
|  auto | [**operator\***](#function-operator) () noexcept const<br> |
|  iterator & | [**operator++**](#function-operator_1) () noexcept<br> |
|  bool | [**operator==**](#function-operator_2) (const iterator & other) noexcept const<br> |




























## Public Functions Documentation




### function iterator [1/2]

```C++
ecss::Relations::RelationView::iterator::iterator () = default
```




<hr>



### function iterator [2/2]

```C++
inline ecss::Relations::RelationView::iterator::iterator (
    StorageRef storage,
    EdgeIndex at
) noexcept
```




<hr>



### function operator\* 

```C++
inline auto ecss::Relations::RelationView::iterator::operator* () noexcept const
```




<hr>



### function operator++ 

```C++
inline iterator & ecss::Relations::RelationView::iterator::operator++ () noexcept
```




<hr>



### function operator== 

```C++
inline bool ecss::Relations::RelationView::iterator::operator== (
    const iterator & other
) noexcept const
```




<hr>

------------------------------
The documentation for this class was generated from the following file `ecss/Relations.h`

