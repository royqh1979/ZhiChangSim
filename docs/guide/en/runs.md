# Runs and results

## Immutable Runs

A Run is a historical execution with its own settings, Literal/Lookup inputs, variable metadata, causal information, Issues, and results. Editing inputs for the next execution never rewrites an existing Run. Model Parameter value-only changes keep old Runs current; structural, non-parameter definition, or parameter-role changes make them Outdated.

An Outdated Run can still explain an earlier experiment, but must not be presented as the result of the current model. When comparing behavior, align integration method, TIME STEP, SAVEPER, external data, and random-seed policy.

## Run storage and loading

Runs are stored as independent `.qdsrun` files, not embedded in QDS. The default companion location keeps results near the model; Simulation Settings → Results can select another directory.

**Simulation → Manage Runs** distinguishes discovered files from loaded results:

1. Open the model to discover its Run catalog.
2. Select the files to load.
3. Rename, reload, unload, refresh, or delete entries through the manager.
4. Read per-entry errors instead of assuming a missing or externally changed file was loaded.

Loading makes a Run available to analysis. Visibility in each Canvas Chart is a separate per-Chart choice. Unloading does not have to erase that choice; deleting a result is a different operation.

## Graphs and tables

**Graph** opens the analysis-results view; a Canvas Chart keeps a configurable plot inside a View. Use the Run legend to select curves, hover for point values, and choose line, line-with-points, or scatter presentation where available. Causes Strip is a separate Chart type.

The Data tab is a read-only series table. Select cells and copy TAB-separated values to a spreadsheet. Do not edit the table expecting the Run or model to change.

![Run results and charts](assets/runs-en.png)

## Compare Parameters

Select multiple Current Runs and open **Compare Parameters** to inspect their numeric and Lookup Model Parameters side by side. This view answers “which inputs produced these experiments?” It deliberately has no mandatory baseline and no difference column.

Outdated or unknown Runs retain their identity and an explanation but do not contribute parameter values. Comparison of complete model definitions or time-series differences is a separate analysis topic, not what this tab does.

## Apply Model Parameters from Run

Right-click a Current Run in the Run results list and choose **Apply Model Parameters from Run**. The application copies only matching current Model Parameters—numeric values and Lookup choices—in one undoable transaction. It does not:

- restore every non-parameter Literal;
- change equations or parameter roles;
- rerun the old experiment automatically;
- make an Outdated Run compatible with the current definition.

After applying, review the values and explicitly start a new Run if needed.

## Reproducibility checklist

- Is the model definition Current rather than Outdated?
- Are numerical integration and save spacing aligned?
- Are Model Parameters and Lookup choices known from the Run metadata?
- Has external data changed since the historical Run?
- Is the model stochastic, and is the relevant seed recorded?
- Are failed Cases or assertion violations being retained rather than converted to zero?

Next: [Causal and model analysis](causal-analysis.md).
