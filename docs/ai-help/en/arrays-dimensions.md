# Arrays, dimensions, and element access

## Dimensions and values

A Dimension is an ordered set of named elements or a sized range. Define it before use with `define_dimension`; the first AI protocol does not update or delete dimensions. Array elements declare ordered `dimensions`, an Apply-to-All equation, and optional `elementEquations` specializations.

Array values have a shape and logical row-major order. The last dimension varies fastest in flat values. Do not confuse logical row-major storage with a display convention or take the first value as the whole result. `get_run_series` returns array-specific dimension and value information with pagination.

## Broadcasting and mapping

Scalar values broadcast across compatible output dimensions. Inputs with the same dimensions in a different order are mapped by dimension name. Missing dimensions, incompatible extents, and attempts to drop input dimensions are errors unless a function explicitly defines a reduction.

Array state, macro instances, delays, and random samples are independent per logical element unless a function explicitly defines a vector-wide operation.

## Subscripts

Ordinary subscripts are one-based:

```text
A[2]
A[Boston]
A[Location.Chicago]
```

`*` selects a whole dimension, `a:b` selects a range, and omitted trailing subscripts act as wildcards. `@n` refers to the current output equation's nth dimension. `dimension!` marks a reduction subscript consumed by operations such as VECTOR SELECT.

Out-of-range, non-integer, or non-finite ordinary scalar subscripts follow the array-access rules; they are not rounded arbitrarily. Postfix `'` transposes an array.

## Reductions and element access functions

`SUM`, `PROD`, `MEAN`, `STDDEV`, `MIN`, `MAX`, `VMIN`, `VMAX`, `SIZE`, `ELMCOUNT`, and `RANK` provide whole-array or reduction behavior according to their signatures. `VECTOR ELM MAP` instead uses a zero-based flat offset; do not confuse it with ordinary one-based subscripts.

See `array-operations.qds` for sorting/ranking, `matrix-analysis.qds` for batched final-two-dimension matrices, and `market-allocation.qds` for allocation along the final dimension.
