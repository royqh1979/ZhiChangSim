# Advanced modeling

Advanced functions represent processes that ordinary algebra and basic Stock–Flow structure may not express clearly: material delay, information smoothing, periodic cash flows, discrete queues, and constrained algebraic solutions. Before using one, confirm that the business problem actually needs the extra state or execution rules. A more complicated function is not automatically a more realistic model.

This chapter explains when to choose these tools, how to read the examples, and which limits matter. The [Modeling Language Reference](modeling-reference.md) defines exact signatures, argument order, and evaluation phases.

## Delays and smoothing: distinguish material and information processes

Open [supply-chain.qds](../../examples/supply-chain.qds). Orders step from 100 to 150 at TIME=5. Production responds through `DELAY1(...,3)`, shipments pass through `SMOOTH(...,2)`, and Inventory accumulates production minus shipments.

The time constants represent different mechanisms:

- a first-order material delay represents work in process, with output approaching the new rate continuously rather than jumping after three steps;
- information smoothing represents gradual recognition of a signal, not a material-conserving queue.

Run the model and compare `Order Rate`, `Production`, `Shipments`, and `Inventory` to follow the order step through these processes. Keep business inputs aligned when comparing time constants, and avoid changing several conditions at once when comparing Euler/RK4 or time steps.

State functions have initialization, runtime, and commit protocols, and each Run owns independent state. Correct argument count alone does not make every placement legal. RK4 intermediate stages must not repeatedly commit discrete queues, batches, or shifts.

## Financial state: align model time with financial periods

[financial-investment.qds](../../examples/financial-investment.qds) uses annual `TIME STEP` and `SAVEPER` to demonstrate NPV, NPVE, and INTERNAL RATE OF RETURN. The project has a cash inflow of 100 in year 1, an outflow of 40 in year 3, and a 10% discount rate. `Investment Return` initially evaluates to 0.2, or 20%.

[asset-depreciation.qds](../../examples/asset-depreciation.qds) uses a five-period schedule of 0.4, 0.15, 0.15, 0.15, and 0.15. `Depreciation` is 0.4 at TIME=0 and 0.55 at TIME=12.

These functions follow explicit financial-period conventions rather than generic continuous-time interest formulas. Align time units, integration and save steps, and cash-flow timing with the intended period, and inspect the complete cash-flow history instead of relying only on a final indicator.

## Macros: reuse equations with explicit inputs and outputs

When several production lines or business units need the same calculations, a Macro can maintain the rules in one place instead of copying equations. Open [macro-reporting.qds](../../examples/macro-reporting.qds). `Summarize` returns total, minimum, and maximum output for three lines: 60, 10, and 30.

Macros support inputs, default expressions, local equations, nested calls, and multiple outputs. Each call is statically expanded at compilation into an independent instance with its own locals and state. Macros are not runtime recursive interpreters. Direct or indirect recursion is rejected, and actual arguments must obey the evaluation-phase protocol.

A Macro change affects the next compilation and new Runs without rewriting historical Runs. Macros can also hide dependencies if used only to reduce visible complexity, so use causal analysis to confirm that call relationships remain understandable.

## Assertions: make unacceptable business states explicit failures

A structurally valid, dimensionally consistent model can still produce unacceptable business behavior. Assertions express those constraints in the model instead of relying on someone to notice them in a graph.

Open [assertion-checking.qds](../../examples/assertion-checking.qds):

1. Enable **Assertion Checking** and run with default `Demand`; the Run completes.
2. Increase `Demand` to 20 and run again. A conditional inventory or service-capacity constraint is violated, and the Run fails.
3. Read the Issue in **Model validation** and locate the corresponding element or Assertion.

A **Boundary Check** declares an element's acceptable range. A **Conditional Assertion** requires all consequents to hold when its precondition is true. Disabling checking retains the definitions but skips them for that execution. Keep failing scenarios for diagnosis; disabling Assertions or replacing failed values with zero must not be used to present an invalid case as successful.

## Algebraic systems and root finding: solve only valid structures

Open [market-equilibrium.qds](../../examples/market-equilibrium.qds). `SIMULTANEOUS` solves a permitted market-price group, and `FIND ZERO` searches for capacity that makes its residual zero. A Run should produce `Market Price=2`, `Sales Capacity=3`, and `Capacity Residual=0`.

Solvers do not make arbitrary circular equations solvable. They require particular group membership, purity, and dependency constraints. Random or external-loading dependencies, nested solvers, output side effects, and illegal state placement are rejected. Non-convergence is a real failure, not a reason to return zero or reuse an earlier answer.

First express the business problem as the quantities and equations that must hold simultaneously, then check whether the model meets the solver contract. Ordinary dynamic feedback is usually clearer as Stocks, Flows, and delays.

## Queues, batches, conveyors, and array shifts

Queue, batch, Conveyor, and array-shift functions manage specialized mutable state, with some updates occurring only after a full integration step is accepted. A discrete oldest-first queue and continuous information smoothing both involve delay, but they are not interchangeable mechanisms.

These functions commonly require a complete owner expression, particular profiles, initialization, and phase placement. They cannot be nested arbitrarily as ordinary algebraic subexpressions. Review the full language-reference contract and test conservation, ordering, and failure behavior in a small business scenario before adopting them.

## Integration and execution: test sensitivity to discretization

Euler and RK4 use the same model definitions but evaluate state protocols at different stages. `TIME STEP` controls integration; `SAVEPER` controls stored output spacing and is not a substitute for integration accuracy. A shortened final step uses its actual duration.

If results depend on step size, repeat with a smaller `TIME STEP` and compare key behavior. Align integration method and step size when comparing with another tool. A difference between two discretizations alone does not establish which model is business-correct; equations, state functions, and parameters still need review.

## Review before using advanced constructs

- Does the business process require this state or solver, or would ordinary Stock–Flow structure be clearer?
- Are time units, financial periods, delay constants, and integration settings consistent?
- Do function placement, initialization, array shape, and dependencies meet the contract?
- Are assertion failures, non-convergence, and non-finite values retained as genuine Issues?
- Can you explain the result through a formal example or minimal scenario rather than relying on a successful Run status?

For specific symptoms, continue with [Troubleshooting](troubleshooting.md). For precise formula semantics, use the [Modeling Language Reference](modeling-reference.md).
