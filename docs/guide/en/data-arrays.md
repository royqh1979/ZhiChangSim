# Lookup, Data, and arrays

## Lookup tables and alternatives

A Lookup maps strictly increasing X points to Y values. Continuous, discrete, and extrapolating behavior is explicit. Since a standalone Lookup has no result series, inspect the Variable or Flow that calls it.

Open [lookup-demand.qds](../../examples/lookup-demand.qds) and edit `Demand Curve`. Base and High are named alternatives with stable choice keys. Change Current choice in Model Parameters or the canvas ComboBox, then create separate Runs:

- Base at TIME 2.5 and 10 gives 30 and 100.
- High at the same times gives 50 and 120.

Changing a table definition makes old Runs Outdated even though the execution Plan can be reused. Changing only the Current choice does not change the model definition. Named Runs and Snapshots record the choice.

## Raw and derived Data

Raw Data stores explicit time/value samples. Derived Data computes a series during each Run initialization using that Run's inputs. Derived results are not saved back into the Document.

Raw, Interpolate, HoldBackward, and LookForward determine access between samples and outside the domain. `:NA:` means missing—not zero. Interpolation does not invent values where the selected rule forbids it.

## External files

Open [external-sales.qds](../../examples/external-sales.qds) while keeping `external-sales.csv` beside it. With Raw access, `Observed Sales` at TIME 0…4 is 100, 120, NA, 150, 170. Interpolate fills TIME 2 with 135.

Change `Sales Scale` to 2 and run again. `Scaled Sales` becomes 200, 240, NA, 300, 340 because derived Data is reinitialized for that Run. The source CSV and old Run remain unchanged.

Every new analysis reads external sources. All Cases within that analysis share the same input snapshot, so repeated parameter Cases do not reread the file. A historical Run cannot guarantee reproduction of a source that later changed; its computed results remain immutable.

## Arrays and dimensions

A Dimension is an ordered set of elements or a sized range. Arrays declare ordered dimensions and can specialize Apply-to-All equations with element equations. Values have a logical row-major layout.

Ordinary subscripts are one-based:

```text
A[2]
A[Boston]
A[Location.Chicago]
```

`*` selects a dimension, `a:b` selects a range, omitted trailing subscripts act as wildcards, `@n` refers to the current output dimension, and `dimension!` marks a reduction subscript. Scalars broadcast; identical dimensions in a different order are mapped by name. Missing or incompatible dimensions are errors.

### Examples

- [array-operations.qds](../../examples/array-operations.qds): sorting returns the order used to rearrange company revenues; ascending values are 2500, 3000, 5000, 6000, 8000.
- [matrix-analysis.qds](../../examples/matrix-analysis.qds): INVERT MATRIX operates on final two dimensions, with independent batches in preceding dimensions.
- [market-allocation.qds](../../examples/market-allocation.qds): allocation operates across the required final dimension and conserves total supply/demand under the example conditions.

Do not interpret the first displayed array value as the entire array. Use complete array-result APIs/tests where the current GUI has limited element-wise presentation. See the Modeling Language Reference for exact signatures and NA rules.

Next: [Advanced modeling](advanced.md).
