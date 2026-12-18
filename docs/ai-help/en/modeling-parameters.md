# Model Parameters and value inputs

## Eligible numeric parameters

Exactly three scalar numeric forms can be Model Parameters:

1. a numeric literal Variable;
2. a numeric Stock initial value;
3. a constant numeric Flow.

Set `modelParameter=true` and provide `parameterRange` with finite `minimum`, `maximum`, and positive `step` metadata as required by Core validation. A reference, arithmetic expression, function call, array, or non-finite value is not an eligible literal. New native elements are non-parameters by default.

The range drives interactive controls and sensitivity perturbation. It does not clamp ordinary formula results. Removing the parameter role removes its range semantics and can disable existing panel members or experiment configurations; restore the role or explicitly repair the configuration rather than hiding the error.

## Lookup parameters

An independent Lookup can be a categorical Model Parameter. Its Current choice is a stable `choiceKey` from its named alternatives. It has no invented numeric minimum/maximum. Numeric and Lookup inputs are both recorded in Runs and snapshots.

## Definition and Plan revisions

Changing only an existing Model Parameter value or Current Lookup choice does not advance the model definition revision, does not make old Runs outdated, and reuses the compiled Plan. Changing the parameter role, an equation, model structure, or a non-parameter literal is a definition change even when a lower-level implementation could technically reuse some compiled state.

Plan reuse is not the definition of model equivalence. Historical Runs remain immutable. `Apply Model Parameters from Run` in the GUI copies only current Model Parameters; it does not restore every literal or rerun an old result.

## What-if inputs

`run_simulation` accepts temporary `parameterValues` and `lookupChoices`. These belong to that Run request and do not modify QDS or dirty state. Keep integration settings, external data, and random seed aligned when comparing a baseline with an intervention.

Monte Carlo assigns independent distributions to declared parameters. It does not infer a joint distribution or correlations. If inputs are related, express the dependency explicitly with non-parameter model equations or derive dependent values from sampled primitives.

See `teacup.qds` for all three numeric parameter forms and `lookup-demand.qds` for categorical choices.
