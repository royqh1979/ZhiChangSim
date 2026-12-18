# Troubleshooting

Use the structured diagnostic first. Preserve its severity, code, element, and formula span. Avoid deleting a valid failing scenario merely to obtain a green check.

## The model saves but will not run

Saving is a file operation, not proof of validity. Choose **Model → Check Model**, then run formal compilation validation. Look for unknown symbols, missing equations, illegal Flow endpoints, unsupported functions, invalid array shapes, or state/solver placement errors.

## A Run is marked Outdated

The current model definition differs from the definition associated with that Run. Model Parameter value-only changes do not cause this state; equation, structure, non-parameter Literal, parameter-role, and similar definition changes do.

Keep the Run for history, but create a new Run for current-model conclusions. Do not apply parameters from an Outdated Run as if compatibility had been proven.

## A formula dependency is missing from the diagram

Check Model reports a note when a formula references an element without a corresponding Connector. Add the Connector if the visual documentation should show that dependency. A Connector that exists but is unused by the target formula instead produces a warning; remove it or correct the formula according to the intended model.

## External Data is missing or stale

Keep companion files at their configured relative paths and start a new analysis after changing them. Cases within one analysis intentionally share the same external snapshot. Changing a file does not trigger per-Case reloads and never rewrites an old Run.

NA is missing information, not zero. Review Raw/Interpolate/Hold settings before filling gaps.

## Monte Carlo results look discontinuous or contain failures

Check parameter truncation and table validity, random seeds, assertions, solver convergence, and failed Case count. Inspect Cases CSV for actual inputs and Lookup choices. Do not replace failed Cases with zero or interpret quantile bands as fitted-parameter confidence intervals.

## A sensitivity row has no numeric lower/upper values

An independent Lookup parameter is categorical. It produces named alternative scenarios, not numeric bounds. Read Base and Alternative names and use the actual signed metrics.

## A causal graph differs from Connectors on the canvas

Causes/Uses graphs use formula dependencies plus dynamic Flow-to-Stock relations. Connector annotations document intended structure and can support separate Sketch loop analysis. A drawn Connector alone does not create a computational dependency.

## A state or solver function is rejected

Check more than argument count. Delay/queue/conveyor/batch/shift functions have placement and commit rules. SIMULTANEOUS and FIND ZERO require permitted groups and restricted dependencies. Non-convergence and singular matrices are genuine failures, not values to replace with zero.

## Offline Help does not open

Verify that the installed `docs` directory remains beside the applications and contains the language-specific HTML entry. The Help action does not silently redirect to an online manual. Reinstall the documentation payload if local files are missing.

## AI-specific errors

- `path_outside_workspace`: choose a path under the explicitly authorized root.
- `file_changed` / `file_exists`: inspect the target and follow an explicit overwrite decision.
- `unknown_document` / `unknown_element`: reopen or list current identities rather than guessing.
- `stale_cursor`: restart pagination after edits or use the current Help version/topic/language.
- `cascade_required`: inspect the actual dependent deletion scope before authorizing it.
- `unsaved_changes`: save or obtain explicit discard authorization.

Help and Schema retrieval do not validate a model. After AI edits, compile-validate and run the numerical scenario that supports the requested conclusion.
