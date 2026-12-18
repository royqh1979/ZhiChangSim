# Lookup tables and Data

## Lookup

A Lookup maps strictly increasing finite X points to Y values. Continuous interpolation, discrete steps, and extrapolation are selected by the Lookup kind or an explicit Lookup function. A standalone Lookup has no time-series output; inspect the Variable or Flow that calls it.

An independent Lookup can hold ordered named alternatives. Each alternative has a stable `choiceKey`; `defaultChoiceKey` selects the current table. A Lookup Model Parameter uses this choice as a categorical input. Preserve all alternatives when editing one table. Do not silently discard non-default alternatives during export or replacement.

Example: `Demand Curve` in `lookup-demand.qds` has Base and High alternatives. A Variable calls `Demand Curve(TIME)`. Switching Current choice changes the table used by a new analysis without changing the call expression.

Editing table values makes old Runs definition-outdated but can reuse the bound execution Plan. Adding/removing an inline Lookup changes evaluation structure. Lookup choice-only changes reuse the Plan and do not make old Runs outdated.

## Data kinds

- **Raw Data** stores explicit time/value samples in `rawSeries`.
- **Derived Data** computes a full series during each Run initialization from that Run's inputs.
- **External Data** reads an authorized source when a new analysis starts.

Raw, Interpolate, HoldBackward, and LookForward access rules determine values between samples and outside the domain. `:NA:` is missing data, not zero. JSON Data samples use `null` for NA; NaN and Infinity are not JSON input numbers.

All Cases in one Monte Carlo/Sensitivity analysis share its external input snapshot. Repeated Runs within that analysis do not reread the file. A new analysis reads the source again. Derived Data is recalculated per Run and never written back to the Document or source file.

## External text input

`GET DIRECT DATA(file, delimiter, format, cell)` uses source-specific string arguments. Relative paths resolve against the authorized analysis base directory. Keep companion files beside the QDS, as in `external-sales.qds` plus `external-sales.csv`. A successful compile without the authorized data directory is not proof that external execution will succeed.

Do not place external file bytes in snapshots or assume a historical Run can reproduce a changed external source. The immutable Run stores its computed results and metadata; a new analysis observes the new source content.
