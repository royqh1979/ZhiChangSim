# Expressions, names, units, and missing values

## Expressions

Equations support numeric literals, variable references, function calls, parentheses, unary `+`/`-`, `*`, `/`, `+`, `-`, right-associative power `^`, comparisons, logical operators, and conditional expressions. Use `IF THEN ELSE(condition, a, b)` for an explicit conditional value. Array transpose uses postfix `'`.

Function names are case-insensitive and multi-word names are written as shown in the function topics. Argument count alone does not make a call legal: state, solver, Data, and vector functions also have placement and dependency rules.

Use `displayName` for user-facing text and `nameKey` for protocol references. Names containing spaces or punctuation can require quoted formula references. Let Core rename references; do not run a separate text-replacement algorithm over formulas.

## Literals

A numeric literal may be positive or negative. An expression containing a reference or function is not a literal even if its current value is constant. This distinction controls Model Parameter eligibility and definition-revision behavior.

## NA and non-finite values

`:NA:` denotes missing data where supported. JSON uses `null` for Data NA. NA is not zero and is not interchangeable with an ordinary numeric NaN. Each function defines NA propagation or open-boundary behavior; never replace a failed or missing Case with zero.

`INF()` represents infinity for mathematical expressions and validation examples. Ordinary simulation generally diagnoses non-finite results rather than accepting them silently. JSON requests require finite numbers.

## Units

Unit expressions support multiplication, division, powers, recognized SI units, and derived units. Flow units must be compatible with Stock units per time. Units Check diagnoses inconsistencies; it does not automatically convert values or guarantee that every unit issue blocks a Run.

Graph/equation consistency is separate from dimensional analysis. A correct unit does not prove a correct causal structure, and a Connector annotation does not prove a formula dependency.

## Diagnostics

Unknown symbols, unsupported functions, wrong argument counts, invalid domains, singular matrices, illegal state placement, unsupported external sources, and solver non-convergence are errors. Preserve `code`, `elementNameKey`, and `span` from structured Issues. Spans use QString character positions, not UTF-8 byte offsets. Repair the reported cause and compile again rather than deleting the scenario.
