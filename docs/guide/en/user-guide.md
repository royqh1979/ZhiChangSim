---
title: "ZhiChangSim User Guide"
lang: en
---

# ZhiChangSim User Guide

ZhiChangSim is a system dynamics modeling and simulation application. This guide uses the models installed in the `examples` directory. Open a linked model with **File → Open** if your browser does not pass QDS files to the application. Use **Simulation → Run** for an ordinary run, and **Help → Modeling Language Reference** for equation semantics.

## 1. First model and result

Start with [teacup.qds](../../examples/teacup.qds). It describes tea cooling toward room temperature while a heater adds heat.

1. Open the model and run it. The canvas chart shows temperature over time.
2. Select **Live simulation** and adjust `Characteristic Time`, `Room Temperature`, the initial `Teacup Temperature`, or `Heating Rate` in the Parameter Panel. The chart recalculates from the initial time after each input change.
3. Select **Take snapshot** to preserve the current live result as a named Run.
4. Compare Euler and RK4 under **Simulation settings → Integration Method**, keeping the same inputs and time step.

A Run is an immutable historical result. Changing parameters for the next run does not rewrite an existing Run. Model Parameter value changes reuse the executable plan; structural or non-parameter definition changes can make old Runs outdated.

## 2. Build a stock-and-flow model

Use the drawing toolbar to create Stocks, Variables, Flows, Clouds, and Connectors. Double-click a semantic element to edit its name and equation. A Stock has an initial equation and accumulates inflows minus outflows; a Flow has its own rate equation. A Cloud represents an unlimited source or sink.

- Use **Edit → Undo/Redo** for editing operations.
- Use **Check Model** to diagnose missing equations, unknown references, invalid structure, and graph/equation inconsistencies.
- Use **Units Check** for dimensional diagnostics. Units do not silently convert values.
- Connectors document causal structure. A Connector used without a corresponding formula dependency produces a warning; a formula dependency without a Connector produces a lower-severity note.

Save native work as `.qds`. XMILE and compatible MDL files are interchange formats; QDS is the complete document and workspace format.

## 3. Feedback, scenarios, and multiple Runs

Open [workforce-inventory.qds](../../examples/workforce-inventory.qds). Sales rise from 100 to 150 at month 20. Inventory and workforce adjust through production and hiring feedback rather than jumping instantly.

1. Run the model and inspect `Inventory` and `Workforce`.
2. Switch between the Default and Analysis Views. Views contain projections of the same definitions, not copies of the model.
3. Create Runs with different Model Parameters. In the Run list, use **Apply Model Parameters from Run** on a Current Run to copy its parameters to the model without starting another Run.
4. Use **Compare Parameters** to display parameter values from selected Current Runs. Outdated or unknown Runs remain identifiable but do not contribute comparable values.
5. Open **Causes Tree**, **Uses Tree**, **Causal Chain**, **Loop Analysis**, and **Units Check** from the Model menu.
6. Use **Causes Strip** to compare a result with its direct causes on a shared time axis.

[lookup-demand.qds](../../examples/lookup-demand.qds) adds named Lookup alternatives. Change `Demand Curve` between Base and High in the Model Parameters page or its canvas ComboBox. At TIME 2.5 and 10, Base gives 30 and 100; High gives 50 and 120. Named Runs and snapshots retain both numeric and Lookup inputs.

## 4. Interactive investigation

Live simulation recomputes the whole trajectory after a parameter change. Interactive simulation instead lets you inspect and modify current scalar values while moving through execution steps.

With `workforce-inventory.qds`:

1. Start **Interactive simulation**.
2. Edit a current scalar value, then use Forward and Backward to inspect the branch.
3. Use **Hold/Unhold** to keep a value fixed or restore its equation.
4. Review **Edit history** and save a snapshot at the endpoint.

Interactive editing represents intervention in the current trajectory. It is different from editing the model definition or preparing a Model Parameter for a future ordinary Run.

## 5. Monte Carlo distribution analysis

Monte Carlo analysis samples uncertain Model Parameters and reports the distribution of selected outputs. The sample count is the total number of cases, not a count per parameter. It does not run a separate baseline case.

- In `workforce-inventory.qds`, 200 saved cases sample productivity uniformly and inventory coverage from a truncated normal distribution.
- In [demand-distributions.qds](../../examples/demand-distributions.qds), Base Demand uses an ECDF, Contract Demand a Frequency Table, and Custom Demand a Piecewise PDF. Each distribution can use an inline table or a model Lookup.
- In `lookup-demand.qds`, Demand Curve uses weighted Base/High choices with weights 3/1.

Start **Monte Carlo...**, choose a target, and inspect Summary, Histogram, Box plot, and Time bands. Quantile bands describe the simulated output distribution; they are not confidence intervals for a fitted parameter. Failed cases remain failed and are not converted to zero. Fixed design/run seeds make the same configuration reproducible.

## 6. Sensitivity analysis

Select one or more result targets and start **Sensitivity to all...**. Numeric parameters receive lower/upper perturbations. A Lookup Model Parameter instead produces one scenario per non-base alternative and therefore has no invented numeric bounds.

Use `lookup-demand.qds` to compare numeric Demand Scale rows with the categorical Demand Curve scenarios. All scenarios share the same random-batch seeds where applicable. The report provides multiple time-series metrics; changing the displayed metric does not rerun the analysis.

## 7. Assertions and valid behavior

Open [assertion-checking.qds](../../examples/assertion-checking.qds).

1. Enable **Assertion Checking** and run with the default Demand. The model completes.
2. Increase Demand to 20 and run again. A conditional assertion is violated and the Run finishes as failed.
3. Use Model Check diagnostics to locate the relevant element or assertion.
4. Edit element Boundary Checks in the Definition Editor and conditional assertions in the Model panel.

Boundary Checks define allowed element values. Conditional Assertions combine a precondition with consequences. Assertion Checking is optional; a disabled checker does not silently rewrite the assertions.

## 8. External and derived Data

Keep [external-sales.qds](../../examples/external-sales.qds) and [external-sales.csv](../../examples/external-sales.csv) together. `Observed Sales` at TIME 0 through 4 is 100, 120, NA, 150, 170 with Raw access. Interpolate mode fills TIME 2 with 135.

Change Sales Scale to 2 and run again. `Scaled Sales` becomes 200, 240, NA, 300, 340. Derived Data is initialized for the new Run; the source CSV and historical Runs are not rewritten. External files are read for a new analysis and shared by the cases within that analysis.

## 9. Delays and smoothing

Open [supply-chain.qds](../../examples/supply-chain.qds). Orders step from 100 to 150 at TIME 5. Production responds through `DELAY1(...,3)` and shipments through `SMOOTH(...,2)`. Production approaches the new order rate continuously rather than jumping at TIME 8.

Compare time constants, Euler/RK4, and TIME STEP while keeping the same business inputs. Delays and smoothing store Run state; they are not algebraic scaling functions.

## 10. Arrays, allocation, and matrices

### Market allocation

[market-allocation.qds](../../examples/market-allocation.qds) compares `ALLOC P` + `MARKETP` with `ALLOCATE BY PRIORITY` across Boston, Dayton, and Fresno. Final demand and shipments are both 9. The last array dimension is the allocation dimension where required by the function contract.

### Sorting and ranking

[array-operations.qds](../../examples/array-operations.qds) sorts five company revenues. Ascending values are 2500, 3000, 5000, 6000, 8000; descending values are the reverse. It demonstrates `VECTOR SORT ORDER`, `VECTOR RANK`, and `VECTOR REORDER`.

### Matrix inversion

[matrix-analysis.qds](../../examples/matrix-analysis.qds) contains scalar-batch and multi-batch matrix inversions. The inverse of `[[4,7],[2,6]]` in logical row-major order is `0.6, -0.7, -0.2, 0.4`.

Array results are real multi-element values. Do not interpret only the first displayed value as the complete array.

## 11. Finance functions

[financial-investment.qds](../../examples/financial-investment.qds) demonstrates NPV, NPVE, and internal rate of return. Its one-year TIME STEP and SAVEPER align with the financial-period convention. `Investment Return` starts at 0.2.

[asset-depreciation.qds](../../examples/asset-depreciation.qds) uses a five-period schedule with weights 0.4, 0.15, 0.15, 0.15, 0.15. Depreciation at TIME 0 and 12 is 0.4 and 0.55. Financial functions use explicit period conventions; they are not generic continuous-time interest formulas.

## 12. Macros

Open [macro-reporting.qds](../../examples/macro-reporting.qds). The `Summarize` macro returns total, minimum, and maximum output for production lines A/B/C. The expected values are 60, 10, and 30.

Edit the macro from **Model panel → Macros**. Macro parameters, local equations, outputs, and defaults are expanded statically during compilation. Direct or indirect recursive macros are rejected. Changing a macro requires a new plan for the next Run and does not alter historical Runs.

## 13. Algebraic systems and root finding

Open [market-equilibrium.qds](../../examples/market-equilibrium.qds). `SIMULTANEOUS` solves an interdependent market-price group, while `FIND ZERO` searches for the capacity that makes its residual zero. Expected results are Market Price 2, Sales Capacity 3, and Capacity Residual 0.

These solvers require specific dependency and purity constraints. An arbitrary circular formula is not automatically solvable. Diagnostics for illegal nesting, state side effects, non-convergence, or invalid parameters must be preserved rather than bypassed.

## 14. Runs, files, and reproducibility

- Runs are stored separately from QDS in the configured results directory; QDS stores the model, layout, and workspace.
- Use **Manage Runs...** to load, unload, rename, or remove catalog entries without embedding results in the document.
- For comparisons, align integration method, TIME STEP, SAVEPER, external data, and random seeds.
- A fixed NOISE SEED makes an unchanged ordinary Run reproducible. Independent nonzero Stream IDs isolate random subsequences.
- An Outdated Run remains useful history but is not a current-model result.

## 15. Offline help and examples

**Help → User Guide** (F1) opens this guide. **Help → Modeling Language Reference** opens the complete modeling-language manual. Both use the active interface language and local files installed beside the application. The `skills` directory contains the optional AI modeling Agent Skill; it is not required for GUI use.
