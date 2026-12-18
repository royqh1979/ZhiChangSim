# Macros, Boundary Checks, and Conditional Assertions

## Macros

Macros support inputs, default expressions, local equations, nested calls, and multiple outputs. They are statically expanded into an independent execution model, not evaluated by textual substitution or a recursive runtime interpreter.

Actual arguments are evaluated once at the defined phase. Each expanded call has independent local variables and state. Input names, outputs, and locals must be unique within scope. Direct or indirect recursion is rejected. Array arguments and state arguments retain their dimension and phase contracts.

Use `put_macro` with complete MacroDefinitionData: displayName, parameters, equations, and outputs. `remove_macro` uses the complete signature. Changing a macro body or signature requires a new Plan for the next Run; historical Runs do not change.

Example: the `Summarize` macro in `macro-reporting.qds` returns total, minimum, and maximum for three production lines. A multi-output call must bind every declared output according to Core rules rather than assuming only the first output.

## Boundary Checks

A Boundary Check declares optional minimum and maximum values for an element. With Assertion Checking enabled, a violation is a runtime assertion failure, not merely a warning. Boundary definitions remain in QDS when checking is disabled. A negative Flow lower boundary also controls the bidirectional-flow visual annotation; the runtime checking switch does not change that geometry.

## Conditional Assertions

A Conditional Assertion contains `displayName`, `enabled`, `precondition`, and one or more `consequences`. When Assertion Checking is enabled and precondition is true, every consequence must hold. A violation produces a structured diagnostic and a Failed Run.

Use `put_assertion` for complete ConditionalAssertionData and `remove_assertion` with its nameKey. Do not encode a consequence as an unconditional requirement if it only applies under a precondition. Conversely, do not disable checking to make an invalid scenario appear successful.

Boundary and conditional assertions complement structural validation, dimensional checks, and solver diagnostics. See `assertion-checking.qds` for a passing baseline and a Demand-induced violation.
