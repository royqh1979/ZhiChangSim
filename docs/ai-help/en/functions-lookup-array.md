# Lookup, vector, selection, and matrix functions

## Lookup operations

| Function | Meaning |
| --- | --- |
| `lookupName(x)` | Call an independent Lookup; `LOOKUP(x)` is the registered generic form where supported. |
| `WITH LOOKUP(x,table)` | Apply an explicit table definition. |
| `LOOKUP EXTRAPOLATE(table,x)` | Interpolate and linearly extrapolate. |
| `LOOKUP FORWARD(table,x)` | Forward/step lookup behavior. |
| `LOOKUP BACKWARD(table,x)` | Backward/step lookup behavior. |
| `LOOKUP AREA(table,x0,x1)` | Area under the piecewise table between bounds. |
| `LOOKUP INVERT(table,y)` | First x inversion; out-of-range/NA input returns NA. |
| `LOOKUP SLOPE(table,x,mode)` | Segment slope; outside mode 0 gives 0, 1 nearest segment, -1 NA. |
| `VECTOR ELM MAP(vector,offset)` | Zero-based flat offset mapping. |
| `VECTOR LOOKUP(vector,x,xmin,xmax,mode)` | Treat the last dimension as equally spaced table X; modes 0–9 cover value, area, forward/backward, extrapolation, inversion, and slope. |

An independent Lookup call uses the currently selected Run input table. Explicit table operations still require legal shapes and strictly increasing finite X where applicable. Do not confuse a Lookup object with the Variable that exposes its result series.

## Vector selection and ordering

| Function | Meaning |
| --- | --- |
| `VECTOR SELECT(values,selection,missing,action,mode)` | Select using reduction subscripts; invalid action/mode is rejected. |
| `VECTOR SORT ORDER(vector,direction)` | Return a stable ordering permutation along the last dimension. |
| `VECTOR RANK(vector,direction)` | Return ranks along the last dimension. |
| `VECTOR REORDER(vector,order)` | Reorder using a valid permutation. |
| `INVERT MATRIX(matrix,n)` | Invert square n-by-n matrices in the final two dimensions; batch prefixes are independent. |

`VECTOR SORT ORDER` returns a permutation, not the sorted values; pass that order to `VECTOR REORDER`. `VECTOR RANK` returns ranks. Direction and action/mode values are protocol values, not arbitrary booleans.

For `INVERT MATRIX(matrix, 2)`, the final two dimensions are 2×2 and any preceding dimensions form independent batches. A singular matrix is an error; do not replace it with a zero matrix. Logical values remain row-major. See `array-operations.qds` and `matrix-analysis.qds`.
