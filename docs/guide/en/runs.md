# Runs and results

A Run turns a quantitative model's definitions, inputs, and simulation settings into time series you can inspect. It is both a calculation and a historical record: later parameter or equation edits do not silently rewrite a saved result.

A pure CLD has no equations or numerical state and needs no Run. This chapter covers Stock–Flow models and other quantitative models with executable equations.

## Start with a business question

In [workforce-inventory.qds](../../examples/workforce-inventory.qds), the question is: how do inventory and workforce adjust after sales increase from 100 to 150 at month 20? Before running, identify what you expect to observe. `Inventory` should initially fall; `Workforce` should take time to reach its new target; production and inventory should then adjust.

1. Open the model and keep the default inputs.
2. Enter a recognizable **Run name** in the toolbar, such as `Base sales step`. A new name creates a new result. Running with an existing name prompts before overwriting it.
3. Choose **Simulation → Run**. The status bar reports compilation, execution, and completion. Failure or cancellation does not delete an earlier result with the same name.
4. Inspect the Inventory Chart on the canvas, or choose **Simulation → Graph** and switch between `Inventory` and `Workforce` in the Variable selector.
5. Open **Table** to check exact values, then return to the graph to explain the step, delay, and oscillation.

Forming an expectation first helps distinguish surprising but legitimate behavior from a model error. Inventory's failure to recover immediately is consistent with an explicit workforce-adjustment process. If the sales step had no effect at all, Flow endpoints and equation dependencies would deserve investigation.

## Read Graph and Table

**Graph** overlays loaded Runs so you can compare one Variable under different inputs. Colors match Canvas Charts. Zoom, pan, restore the full range, and hover for sample values. A constant result is a valid horizontal line and should not be mistaken for fluctuation because of axis scaling.

**Table** presents read-only series over time. It uses the sorted union of time points across Runs. When a Run has no sample at a displayed time, its cell is blank rather than interpolated. Select and copy cells as TAB-separated values for a spreadsheet; editing the table is not a way to change a Run or model.

A failed or cancelled Run retains only its computed sample prefix and reports its status. Its last computed point must not be presented as the configured stop time.

![Run results and charts](assets/runs-en.png)

Canvas Charts keep frequently used single-Variable graphs or Causes Strips in a View. The Run results dialog is convenient for switching Variables, inspecting tables, and comparing Runs. Both read the same Run collection rather than calculating separate results.

## Why a Run is immutable history

Each Run stores its settings, numeric and Lookup inputs, Variable metadata, causal information, Issues, and results. New inputs create new executions without modifying old Runs. Even same-name replacement occurs only after the new Run succeeds.

The interface distinguishes:

- **Current**: the Run's model definition still matches the current definition;
- **Outdated**: equations, structure, non-parameter Literals, parameter roles, simulation settings, or other definitions have changed;
- **Unknown**: an external result, for example, cannot establish compatibility with the current definition.

Changing only a Model Parameter value or current Lookup choice does not make old Runs Outdated because each Run retains its inputs. An Outdated Run remains useful history but cannot support a conclusion about the current model. After undo, status may conservatively remain Outdated even when content appears restored; create a new Run when current evidence is required.

When comparing behavior, align integration method, `TIME STEP`, `SAVEPER`, external data, and random-seed policy. Otherwise, execution conditions rather than the business input may explain the difference.

## What QDS and .qdsrun each store

A `.qds` is the editable model document: definitions, equations, Views, Layers, Charts, Parameter Panels, and settings. A `.qdsrun` is one historical execution, with its metadata and series.

```text
model.qds                 current editable model
results directory/*.qdsrun independent named Run histories
```

The default companion directory keeps results near the model. **Simulation settings → Results** can select another directory. Since QDS does not embed Runs, copying only the QDS does not carry result history with it. Include the result directory and external-data companions when moving or archiving a project.

## Discover, load, and manage Runs

Opening a model discovers files in its result directory, but discovery does not load them. Use **Simulation → Manage Runs** to decide which results are available for analysis:

1. Open the manager and review files, residency, state, and per-entry diagnostics.
2. Select the Runs to load. Loaded Runs become available to Graph, Table, Causes Strip, and other analysis.
3. Rename, reload, unload, refresh, or delete as needed.
4. Read the actual error when a file is missing or externally changed; do not assume it loaded.

Unloading removes a Run from the current analysis session without deleting its file. Each Canvas Chart also has its own Run visibility selections, so a loaded Run need not appear in every chart.

## Compare the inputs behind the curves

When curves differ, ask which inputs produced them. Select multiple Current Runs and open **Compare Parameters** to see all numeric and Lookup Model Parameters side by side.

This view has no mandatory baseline or difference column. It compares inputs, not complete model definitions or time series. Outdated or Unknown Runs retain their names and explanations but contribute no parameter values. Missing inputs are not filled with zero or current Document values.

To continue from a historical experiment, right-click a Current Run in Run results and choose **Apply Model Parameters from Run**. One undoable transaction copies only matching current Model Parameters, including numeric values and Lookup choices.

Review the applied values and explicitly start a new Run if needed. The operation does not restore non-parameter Literals, equations, or parameter roles; it does not rerun automatically or make an Outdated Run compatible.

## Choose an ordinary Run or a Snapshot

Use an ordinary Run for a clean execution from model initial conditions with explicit inputs. Use **Take snapshot** during Live or Interactive simulation when the current exploration branch is the experiment you want to retain. A Snapshot becomes a named Run with the same graphing, parameter-comparison, and persistence behavior.

An Interactive Snapshot stores output history and an intervention log for inspection. It is not a resumable internal simulation session and cannot be used to continue stepping.

## Reproducibility and interpretation checklist

- Is the result Current, Outdated, or Unknown?
- Do compared Runs use the same integration method, time step, and save spacing?
- Do Run metadata and Lookup choices match the intended experiment?
- Has external data changed since the historical Run? Did one analysis intentionally share an input snapshot?
- Does the model contain randomness, and are the relevant actual or batch seeds recorded?
- Are failed Cases, cancellation, and assertion violations preserved rather than converted to zero?
- Can the behavioral difference be traced to a particular equation, input, or structural mechanism?

Continue with [Understand structure and behavior](causal-analysis.md), [Parameters and interaction](parameters.md), or [Uncertainty and sensitivity](experiments.md).
