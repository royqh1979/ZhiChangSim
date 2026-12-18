# Lookup, Data, and arrays

Simple equations are not always the clearest way to represent real inputs. You may need points that describe a nonlinear relationship, a time series of observations or external values, or dimensions that repeat a relationship across regions, products, or batches. Lookup, Data, and Arrays address those distinct needs.

## Lookup: express a nonlinear relationship as an inspectable table

Use a Lookup when input and output are related but a linear equation is inappropriate: demand may pass through distinct phases, or a policy response may follow an empirical curve. Supply strictly increasing X points and corresponding Y values, then choose continuous, discrete, or extrapolating behavior.

Open [lookup-demand.qds](../../examples/lookup-demand.qds) and edit `Demand Curve`. The Base table represents default demand and High represents a stronger-demand scenario. The difference is concentrated in an inspectable table instead of duplicated calling equations.

1. Inspect Base's X/Y points and Continuous type in the Definition Editor.
2. Run the model and inspect `Curve Demand`, which calls the Lookup. A standalone Lookup has no time series. Base gives 30 and 100 at TIME=2.5 and 10.
3. In the Lookup group under **Simulation settings → Model Parameters**, change Current choice to High, apply it, and create another Run. The corresponding values are 50 and 120.
4. Use the ComboBox in the canvas Parameter Panel to switch Base/High. With Live enabled, a choice change recalculates the complete trajectory.
5. Preserve separate named Runs and use **Compare Parameters** to verify which table each execution used.

Alternatives have stable choice keys, and Runs and Snapshots record the selection. Changing only Current choice leaves the model definition unchanged and old Runs Current. Editing points, table type, or alternative definitions is a definition change and makes old Runs Outdated.

A Lookup does not establish causality or decide what should happen beyond its data domain. Before switching Continuous, Discrete, or Extrapolate, explain why that behavior is appropriate between samples and outside their range.

## Data: distinguish stored samples, derived series, and external input

### Raw Data

Raw Data stores explicit time/value samples for observations, historical records, or known plans. Access modes such as Raw, Interpolate, HoldBackward, and LookForward define values between samples and outside the domain.

`:NA:` means missing information, not zero. When no observation exists, retaining NA is often more honest than inserting zero. Whether interpolation is appropriate depends on the business meaning and access rule.

### Derived Data

Derived Data constructs a complete series during each Run's initialization using that Run's inputs. For example, historical sales remain unchanged while a scaled series reflects the current business factor. Derived output belongs to the Run; it is not written back to the Document or Raw Data.

### External Data

External Data reads supported sources such as CSV, TAB, TXT, and DAT. Every new analysis reloads the source. All Cases within one ordinary analysis, Live/Interactive session, or experiment share its input snapshot so files cannot change midway through comparable Cases.

A historical Run preserves computed results but does not embed a complete archive of the external file. If the source later changes, the old Run remains immutable, but the current file alone cannot guarantee reproduction of its original inputs.

## Work through missing values and derived series in External Sales

Open [external-sales.qds](../../examples/external-sales.qds) with `external-sales.csv` beside it. The model represents historical sales with a missing record at TIME=2. `Observed Sales` uses the original series, while `Scaled Sales` derives an adjusted series from `Sales Scale`.

1. Keep Raw access and run. `Observed Sales` at TIME=0…4 should be 100, 120, NA, 150, 170.
2. Change `Historical Sales` to Interpolate and run again. TIME=2 now uses 135 from adjacent samples. This is an explicit access choice, not automatic repair of every gap.
3. Restore Raw, set `Sales Scale` to 2, and create a new Run. `Scaled Sales` should be 200, 240, NA, 300, 340.
4. Compare the old Run. The CSV, original series, and old result are unchanged; the new Run initialized its derived series with a different parameter value.
5. After editing the CSV, start a new analysis to read it. Do not move the file unless you also update the Data path.

The example separates two ideas: a saved result remains valid as a historical record, while reproducing its external input requires source-version management. Archive the model, `.qdsrun`, and external source together when that matters.

## Arrays and Dimensions: express a family of relationships once

When regions, companies, or batches follow the same relationship, Arrays avoid large sets of nearly identical Variables. A **Dimension** defines an ordered set of elements or a sized range. An Array declares its ordered Dimensions. An apply-to-all equation can express the common rule, with element equations for special cases.

Ordinary subscripts are one-based:

```text
A[2]
A[Boston]
A[Location.Chicago]
```

`*` selects a whole dimension, `a:b` selects a range, omitted trailing subscripts act as wildcards, `@n` identifies the current output dimension, and `dimension!` marks a reduction subscript. Scalars broadcast across compatible dimensions. Identical dimensions in different orders map by name. Missing dimensions, incompatible extents, or unintended dimension removal produce errors.

### Understand result shape through business examples

- [array-operations.qds](../../examples/array-operations.qds): five company revenues are 5000, 3000, 8000, 2500, 6000. Sorting and reordering produce ascending values 2500, 3000, 5000, 6000, 8000, illustrating the difference among sort order, rank, and the original array.
- [matrix-analysis.qds](../../examples/matrix-analysis.qds): INVERT MATRIX operates on the final two dimensions; preceding dimensions form independent batches. Do not confuse a batch dimension with a matrix row or column.
- [market-allocation.qds](../../examples/market-allocation.qds): regions receive limited supply according to demand and priority. Final total demand is 9 and supply is sufficient, so `Total Shipments` ends at 9; the example also checks conservation through allocation.

Array computation is complete, but element-wise GUI result presentation is currently limited. The first displayed value is not the whole Array, and a single scalar curve should not be used to summarize every element. See the [Modeling Language Reference](modeling-reference.md) for exact signatures, subscripts, NA propagation, and matrix rules.

## Choose the appropriate representation

| What you need to express | Recommended tool | Key review |
| --- | --- | --- |
| A nonlinear input–output relationship | Lookup | Increasing X and appropriate between-sample/domain behavior |
| Multiple named versions of one relationship | Lookup alternatives | Does each Run record its actual choice? |
| Explicit time/value samples | Raw Data | Missing values and access rules |
| A series regenerated from each execution's inputs | Derived Data | Run-initialization semantics |
| A time series in an external file | External Data | Relative paths, analysis snapshot, and source version |
| Repeated relationships across regions, products, or batches | Arrays and Dimensions | Shape, subscripts, broadcasting, and element-wise results |

Continue with [Advanced modeling](advanced.md) for delays, financial state, Macros, and solvers.
