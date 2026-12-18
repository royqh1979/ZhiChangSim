# Troubleshooting

Preserve the symptom and diagnostic before changing the model. Severity, code, element, and formula span usually reveal more than a generic “Run failed” message. Do not delete a legitimate failing scenario merely to obtain a green check, and do not replace failed results with zero.

## Identify the layer where the problem occurs

1. **Diagram assumptions**: do the Variables, Connectors, polarity, and delays of a pure CLD express the intended mechanisms?
2. **Model definitions**: are equations, names, endpoints, Arrays, units, and parameter roles valid?
3. **Execution conditions**: do time bounds, integration, external data, random seeds, and solvers meet their requirements?
4. **Result interpretation**: is the correct Variable and Run selected, and is an Outdated or failed result being mistaken for current success?
5. **File state**: are QDS, `.qdsrun`, and external companion files still at their expected locations?

This order avoids repeated chart adjustments when the underlying problem is still in an equation or input.

## A pure CLD has no Run or numerical result

A pure CLD supports qualitative structural analysis, and its Variables may have no equations. It needs no Run, and R/B Loop Identifiers do not create time series.

Choose **Model → Loop Analysis** and confirm **Source** is **Sketch**. For an equation-free model, an empty result under **Equations** is expected. If your goal has changed to calculating quantities and time paths, define Stocks, Flows, equations, initial values, units, and time settings explicitly rather than adding arbitrary numbers to the CLD.

## Loop Analysis is empty or differs from expectations

Check **Source** first:

- **Sketch** reads ordinary Connector topology and declared polarity, not equations or Flow→Stock dynamics;
- **Equations** reads formula dependencies and dynamic Flow relations without filling gaps from Connectors;
- manual Loop Identifiers neither generate results nor rename themselves after analysis.

Then check that a path actually closes, whether unmarked Connectors lead to Unknown, and whether the result limit truncated output. Different source results often identify a discrepancy between declared and computational structure. Merging the topologies would hide that evidence.

## The model saves but will not run

Saving proves that the document can be written, not that it has an executable definition. Choose **Model → Check Model**, then attempt a formal Run to obtain compilation diagnostics.

Check for:

- unknown names and missing or incomplete equations;
- illegal Flow endpoints or unsupported functions;
- missing Array dimensions, shape conflicts, or invalid subscripts;
- ordinary algebraic cycles, illegal state-function placement, or invalid solver groups;
- non-finite values, failure to advance time, or runtime Assertion failures.

An empty equation is valid content in a pure CLD but not for a Variable expected to compute. Filling every CLD Variable with zero just to run would change the purpose of the model.

## An equation dependency is missing from the diagram, or a Connector is warned about

**Check Model** compares declared diagram structure with actual equations:

- an equation reference without a corresponding Connector produces a Note;
- a Connector unused by the target equation produces a Warning;
- empty-equation Variables are exempt from both checks.

Add a Connector if the diagram should document that dependency. Remove or correct a Connector if it is a refactoring remnant or drawing error. If the equation itself conflicts with the business assumption, fix the equation rather than adjusting only the picture to silence the warning.

Causes/Uses Trees and Causal Chain use equation dependencies and dynamic Flow relations, so a difference from canvas Connectors is not necessarily a display defect.

## A Run is marked Outdated or Unknown

Outdated means that the current model definition differs from the definition associated with the Run. Equations, structure, non-parameter Literals, parameter roles, and simulation settings can cause it. Changing only a Model Parameter value or current Lookup choice does not.

Keep the old Run as history and create a new Run for current-model conclusions. **Apply Model Parameters from Run** works only for a loaded Current Run and cannot prove compatibility for an Outdated result. Unknown status likewise requires reading its explanation rather than guessing parameter values or forcing a comparison.

## A curve appears unchanged or the change is hard to explain

- Confirm the Variable selector in Run results, which is independent of the canvas selection.
- Check that the new Run is loaded and notice whether old Runs remain overlaid.
- Use **Compare Parameters** to verify actual numeric inputs and Lookup choices.
- Check whether you changed only a View projection, Layer, parameter range, or Chart setting; those do not change model computation.
- Start a new analysis after changing external data. A Live session intentionally shares files loaded at session start.
- Use **Causes Strip** to align direct drivers, then Causes Tree or Causal Chain to trace the relevant equations.

Integration method, time step, save spacing, and random seeds can also create differences. Align them before attributing a change to a business input.

## External Data is missing, contains NA, or does not update

Keep companion files at their configured relative paths and check file format, delimiter, and cell settings. Start a new analysis after editing a file. Cases in one session or experiment intentionally share an external snapshot rather than rereading per Case.

`:NA:` means missing information, not zero. Review Raw, Interpolate, HoldBackward, and LookForward access before deciding whether a gap should remain, interpolate, or use a neighboring sample. Derived Data is recomputed with a new Run's inputs at initialization, but is not written back to CSV or an old Run.

## Live simulation does not update as expected

Confirm that **Live simulation** is enabled, that the edited input is a declared Model Parameter, and that its value actually changed. Layout, parameter-range, and pure Chart-configuration changes do not trigger model recalculation.

Rapid changes use latest-input-wins and do not preserve every intermediate result. The temporary Live curve is not a named Run; use **Take snapshot** to retain one. Structural editing is locked during the session, so end Live before changing equations.

## An Interactive intervention does not persist

An ordinary Set on a Variable or Flow lasts only for the current actual integration step; the next Forward restores its equation. Use the pin **Hold** action for a persistent value. After **Unhold**, normal evaluation resumes on the next Forward. A Stock Set continues from the new current state.

Backward truncates the later branch and edit history; it is not document undo. Snapshots are available at the final time and preserve immutable output and logs, not a resumable internal session.

## Monte Carlo results look wrong or contain failures

Check parameter distributions, truncation, table validity, random seeds, Assertions, and solver convergence. Use Cases CSV to inspect actual inputs, Lookup choices, and seeds for failed Cases rather than relying on a smooth histogram.

Time bands are not fitted-parameter confidence intervals, and failed Cases cannot be replaced with zero. If results are excessively wide, first assess whether the input distributions are reasonable, then check whether some parameter combinations drive the model into invalid regions.

## A Sensitivity row has no numeric lower/upper values

An independent Lookup parameter is categorical and produces named alternatives rather than numeric perturbations. Read Base/Alternative names and the signed metrics. For numeric parameters, review the declared range; that range is not an output clamp.

## A state function, matrix, or solver is rejected

Check more than argument count. Delay, queue, conveyor, batch, and shift functions have placement, initialization, and commit rules. `SIMULTANEOUS` and `FIND ZERO` require valid groups and restricted dependencies. Matrix inversion requires the correct final two dimensions and nonsingular input.

Non-convergence, singular matrices, and illegal state placement are genuine failures. Returning zero would conceal the problem and distort subsequent statistics. See the [Modeling Language Reference](modeling-reference.md) for exact constraints.

## Historical Runs or result files cannot be found

QDS does not embed Runs. Check the directory under **Simulation settings → Results**, then use **Simulation → Manage Runs** to distinguish discovered files from loaded results. A Run must be loaded before it can appear in analysis; each Canvas Chart also has independent visibility selections.

Unloading does not delete a file. When moving a model, include its `.qdsrun` result directory and external-data companions as needed.

## Offline Help does not open

Verify that the `docs` directory beside the application still exists and contains the language-specific `user-guide.html` and `modeling-reference.html`. If you did not select **Offline Help Documentation**, run the installer again and select that component. Help does not silently redirect to an online manual when local files are missing. Example links in the guide also require the **Examples** component.

## AI-specific errors

- `path_outside_workspace`: choose a path under the explicitly authorized root.
- `file_changed` / `file_exists`: inspect the target and make an explicit overwrite decision.
- `unknown_document` / `unknown_element`: reopen or list current identities rather than guessing old names.
- `stale_cursor`: restart pagination after edits or use the current Help version, topic, and language.
- `cascade_required`: inspect the actual dependent deletion scope before authorizing it.
- `unsaved_changes`: save or obtain explicit discard authorization.

Help and Schema retrieval do not validate a model. After AI edits, compile-validate and execute the numerical scenario supporting the requested conclusion. For a pure CLD, validate the Sketch structure instead of requiring a Run.
