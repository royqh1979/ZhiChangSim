# Time, integration, and execution phases

## Settings

Simulation settings define `initialTime`, `finalTime`, `timeStep`, `savePeriod`, and `integrationMethod` (`euler` or `rk4`). SAVEPER controls stored output spacing; it does not replace the integration step. A shortened final step uses its actual duration. Align method, TIME STEP, and SAVEPER when comparing Runs.

Time functions expose `TIME()`, `INITIAL TIME()`, `FINAL TIME()`, and `TIME STEP()`. Do not assume SAVEPER changes the numerical integration itself.

## Phases

- **Initialization** establishes initial values and derived Data.
- **Runtime** evaluates expressions at the current time and integration stages.
- **Rate** supplies integration rates where required.
- **Commit** updates discrete state only at accepted full steps.

Euler and RK4 obey the same state-function phase contracts. RK4 intermediate stages must not repeatedly commit queues, batches, random design choices, or other discrete events. Random functions sample on actual evaluation, including integration stages, so different methods do not promise identical random sequences.

## State ownership

Each Run owns mutable state. Plans and published Runs do not share mutable work areas. Delays, smoothing, forecasts, trends, financial functions, queues, conveyors, and iterative solvers have their own state protocols. A stateful function cannot be moved into an arbitrary algebraic subexpression merely because its argument count is valid.

Dependencies determine evaluation order. Ordinary algebraic cycles are invalid unless a supported solver owns the cycle. State output and rate sampling can require split scheduling so a delay reads the correct previous/current state. `SIMULTANEOUS` and `FIND ZERO` have additional group and purity restrictions.

## Derived and external Data

Derived Data is generated during each Run initialization using that Run's Literal/Lookup inputs. External Data is loaded at analysis start and shared by all Runs/Cases in that analysis. Neither is an implicit per-step file read.

See `teacup.qds` for Euler/RK4 comparison and `supply-chain.qds` for delay/smoothing state.
