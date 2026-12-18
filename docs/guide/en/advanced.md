# Advanced modeling

## Delays and smoothing

Open [supply-chain.qds](../../examples/supply-chain.qds). Orders step from 100 to 150 at TIME 5. Production responds through `DELAY1(...,3)` and shipments through `SMOOTH(...,2)`.

A first-order delay approaches the new rate continuously; it does not hold the old value for three steps and then jump. Smoothing filters information and is not a material-conserving queue. Compare time constants and integration settings while keeping business inputs aligned.

State functions have initialization, runtime, rate, and commit contracts. Each Run owns its state. RK4 intermediate stages must not repeatedly commit discrete queues, batches, or shifts.

## Financial state

[financial-investment.qds](../../examples/financial-investment.qds) demonstrates NPV, NPVE, and INTERNAL RATE OF RETURN with annual TIME STEP/SAVEPER. [asset-depreciation.qds](../../examples/asset-depreciation.qds) uses a five-period schedule and age-layer depreciation.

These functions use explicit financial-period conventions, not generic continuous-time interest formulas. Align model time settings with the intended financial period and inspect the whole cash-flow history.

## Macros

Open [macro-reporting.qds](../../examples/macro-reporting.qds). `Summarize` returns total, minimum, and maximum output for three production lines: 60, 10, and 30.

Macros have inputs, default expressions, local equations, and one or more outputs. They are statically expanded; each call owns independent locals and state. Actual arguments are evaluated according to their phase contract. Direct or indirect recursion is invalid. Changing a macro requires a new Plan for the next Run but never rewrites historical Runs.

## Assertions

Open [assertion-checking.qds](../../examples/assertion-checking.qds). With Assertion Checking enabled and default Demand, the model completes. Increase Demand to 20 and run again: the conditional business constraint is violated and the Run fails.

A Boundary Check defines element limits. A Conditional Assertion has a precondition and consequences. Disabling checking retains the definitions; it must not be used to disguise an invalid scenario as a valid result. Assertion Issues complement structural and unit diagnostics.

## Algebraic systems and root finding

Open [market-equilibrium.qds](../../examples/market-equilibrium.qds). `SIMULTANEOUS` solves a permitted market-price group and `FIND ZERO` searches for capacity that makes its residual zero. Expected results are Market Price 2, Sales Capacity 3, and Capacity Residual 0.

An arbitrary circular formula does not automatically become solvable. Solvers require specific group membership, purity, and dependency constraints. Random/external-loading dependencies, nested solvers, output side effects, and illegal state placement are rejected. Non-convergence fails the Run rather than returning zero.

## Queues, batches, conveyors, and array shifts

These functions represent specialized mutable state and accepted-step events. They cannot be nested as arbitrary algebraic expressions. Consult the language reference for complete owner-expression, profile, initialization, and phase requirements before using them.

## Integration and execution settings

Euler and RK4 use the same model definitions but evaluate state protocols at different stages. SAVEPER controls stored output spacing, not the integration step. A shortened final step uses its actual duration. When a result depends on step size, repeat with a smaller TIME STEP and compare the behavior rather than assuming the first discretization is exact.

Next: [Troubleshooting](troubleshooting.md) and the [Modeling Language Reference](modeling-reference.md).
