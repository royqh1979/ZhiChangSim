---
title: "ZhiChangSim Modeling Language Reference"
lang: en
---

# ZhiChangSim Modeling Language Reference

This manual defines model and computation semantics. Function names are case-insensitive and may be written with spaces as shown. Examples use uppercase names for readability. See the [User Guide](user-guide.md) for operating instructions.

## 1. Model elements and equations

- **Stock**: has an initial equation and accumulates inflows minus outflows. It is the preferred representation for an accumulated level.
- **Flow**: has a rate equation and connects Stocks and/or Clouds. Endpoint direction determines its contribution to each Stock.
- **Variable**: has an ordinary equation, optional dimensions and element-specific equations. A numeric literal Variable can be declared a Model Parameter.
- **Cloud**: an unlimited material source or sink; it has no result series.
- **Lookup**: a named table without its own output series. Variables or Flows call it.
- **Data**: a raw, derived, or external time series used through data-access functions.
- **Connector**: documents a causal dependency. Positive/negative polarity and delay marks are annotations; the receiving equation determines computation.
- **Loop Identifier**: a named reinforcing/balancing/general causal-loop annotation, not a numerical solver.

The definition and its View projections are separate. Moving or hiding a projection does not change equation semantics. A Connector is documentation of structure; graph/equation consistency diagnostics compare it with actual formula dependencies.

## 2. Expressions, names, and values

Equations support numbers, variable references, function calls, parentheses, unary `+`/`-`, `*`, `/`, `+`, `-`, right-associative power `^`, comparisons, logical operators, and conditional expressions. Use `IF THEN ELSE(condition, a, b)` for an explicit conditional value. Names containing spaces or punctuation may require quoted references when imported or edited.

Numeric literals can be positive or negative. An expression containing a reference or function is not a literal even if its current value is constant. `:NA:` denotes missing data where supported. `INF()` represents infinity and is primarily useful for mathematical expressions or validation examples; non-finite results in ordinary simulation generally produce diagnostics rather than being silently accepted.

Array subscripts are one-based. Out-of-range, non-integer, or non-finite ordinary scalar subscripts follow the array-access rules rather than being rounded arbitrarily. Array transpose uses postfix `'`.

## 3. Model Parameters and inputs

Three scalar numeric forms can be Model Parameters:

1. a literal Variable;
2. a numeric Stock initial value;
3. a constant Flow.

A parameter may have minimum, maximum, and step metadata for interactive controls and sensitivity ranges. Changing only a parameter value does not change the model definition revision or require plan recompilation. Changing its parameter role, structure, equation, or a non-parameter literal is a definition change even where plan reuse is technically possible.

An independent Lookup can also be a categorical Model Parameter. Its Current choice selects one named alternative for the next analysis. Numeric parameters and Lookup choices are recorded with Runs and snapshots. Monte Carlo can assign independent distributions to parameters; more elaborate dependencies should be expressed explicitly in model equations rather than assumed by the sampler.

## 4. Arrays and dimensions

A Dimension is an ordered set of elements or a sized range. Arrays have ordered dimensions, a shape, and logical row-major values. Element equations can override or specialize an apply-to-all equation.

- Scalar values broadcast across compatible output dimensions.
- Inputs with the same dimensions in a different order are mapped by dimension name.
- Missing dimensions, incompatible extents, or attempts to drop input dimensions are errors.
- `A[2]`, `A[Boston]`, `A[Location.Chicago]` select elements.
- `*` selects a whole dimension; `a:b` selects a range; omitted trailing subscripts behave as wildcards.
- `@n` refers to the current output equation's nth dimension.
- `dimension!` marks a reduction subscript consumed by operations such as VECTOR SELECT.
- `SUM`, `PROD`, `MEAN`, `STDDEV`, `MIN`, `MAX`, `VMIN`, `VMAX`, `SIZE`, and `ELMCOUNT` provide whole-array or reduction operations according to their signatures.

Array state, macro instances, delays, and random samples are independent per logical element unless a function explicitly defines a vector-wide operation.

## 5. Lookup tables

A Lookup maps X to Y using strictly increasing finite X points. Supported table behavior includes continuous interpolation, discrete steps, and extrapolation according to the selected Lookup kind or explicit function.

Independent Lookups can contain named alternatives with stable choice keys and a default choice. Table values are analysis inputs held by an immutable Run request; editing a table makes old Runs outdated but does not require a different bound call layout. Adding or removing an inline Lookup changes evaluation structure.

A standalone Lookup does not produce its own time series. Inspect the Variable or Flow that calls it. See [lookup-demand.qds](../../examples/lookup-demand.qds) and [demand-distributions.qds](../../examples/demand-distributions.qds).

## 6. Data and external inputs

- **Raw Data** stores explicit time/value samples.
- **Derived Data** computes a series from model inputs during Run initialization.
- **External Data** loads an authorized source for a new analysis.

Raw, interpolated, and hold-style access determine how values between or outside samples are obtained. Missing values can remain `:NA:`; interpolation does not invent data where the selected access rule forbids it. All cases in one analysis share its external input snapshot. Derived series are recomputed from the inputs of each Run and are not saved back into the Document.

External Data functions use source-specific string arguments. Relative paths are resolved against the authorized analysis base directory. Keep companion files beside the QDS as in [external-sales.qds](../../examples/external-sales.qds).

## 7. Units, NA, and diagnostics

Unit expressions support multiplication, division, powers, and recognized SI and derived units. Flow units must be compatible with Stock units per time. Units Check diagnoses dimensional inconsistencies; it does not automatically convert values or prevent every Run.

`:NA:` is a missing-value marker, not zero and not an ordinary numeric NaN. Functions define their own NA propagation or open-boundary behavior. Invalid domains, singular matrices, unknown symbols, unsupported functions, illegal state placement, and solver non-convergence are errors. Do not replace a failed case with zero when analyzing results.

Connector/equation consistency is separate from dimensional checking: a Connector without a corresponding formula dependency produces a warning; a formula dependency without a Connector produces a note.

## 8. Time, integration, and evaluation phases

Simulation settings define INITIAL TIME, FINAL TIME, TIME STEP, and SAVEPER. SAVEPER controls stored output spacing; it does not replace the integration step. Euler and RK4 evaluate state functions according to their phase contracts. A shortened final step uses its actual duration.

Initialization expressions establish initial values. Runtime expressions are evaluated at the current point and integration stages. Commit-phase functions update discrete state only at accepted full steps. RK4 intermediate stages must not repeatedly commit queues, batches, random design choices, or other discrete events.

Dependencies determine evaluation order. Ordinary algebraic cycles are invalid unless a supported solver owns the cycle. State output and rate sampling can require split scheduling so a delay reads the correct previous/current state.

## 9. State functions and solvers

`INTEG`/`INTEGR` create accumulated state. Delays, smoothing, forecast, trend, financial functions, queues, and conveyors have their own state protocols. Each Run owns mutable state; Plans and published Runs do not share mutable work areas.

`SIMULTANEOUS` solves a permitted algebraic simultaneous group. `FIND ZERO` must be the entire right-hand side and references a residual variable in the same permitted group. Random, external-loading, nested-solver, output-side-effect, and illegal state dependencies are rejected. FIND ZERO supports scaled vector residuals, batches, initial-value reuse, and method-controlled reset; non-convergence fails the Run.

## 10. Randomness and reproducibility

Random functions sample on actual evaluation, including array elements and integration stages. Stream 0 uses the Run default stream. A nonzero Stream ID selects an independent stream; calls sharing an ID share its sequence. IDs are finite nonnegative integers no greater than 2^31−1.

Without a fixed NOISE SEED, each ordinary Run chooses a time-derived seed. A fixed seed reproduces an unchanged model and execution plan. Different integration methods do not promise identical random sequences. Live/interactive sessions use their session seed policy to isolate parameter effects.

Extended RANDOM functions use `m,x` truncation bounds, `h,r` stretch/shift where present, and `s` Stream ID. At most 2000 rejection samples are attempted before returning NA. RANDOM UNIFORM excludes endpoints; discrete functions only guarantee integer values before stretch/shift.

## 11. Macros

Macros support inputs, default expressions, local equations, nested calls, and multiple outputs. They are statically expanded into an independent execution model, not evaluated by textual substitution or a recursive runtime interpreter.

Actual arguments are evaluated once at the defined phase. Each expanded call has independent local variables and state. Input names, outputs, and locals must be unique within their scope. Direct or indirect recursion is rejected. Changing a macro body or signature requires recompilation for the next Run; historical Runs are unchanged. See [macro-reporting.qds](../../examples/macro-reporting.qds).

## 12. Assertions and model checks

A **Boundary Check** declares an optional minimum and maximum for an element. A **Conditional Assertion** has an enabled flag, a precondition, and one or more consequent expressions (stored in the `consequences` protocol field). When Assertion Checking is enabled, a true precondition requires all consequents to hold. A violation produces a diagnostic and a Failed Run; it is not a warning that can silently become a successful result.

Assertion definitions remain in QDS when checking is disabled. Boundary and conditional assertions complement, rather than replace, structural validation, dimensional checks, and solver diagnostics. See [assertion-checking.qds](../../examples/assertion-checking.qds).

## 13. Built-in function catalog

Signatures use optional arguments in brackets. Complex vector/state functions must satisfy their placement and dependency restrictions in addition to argument count.

### 13.1 Scalar mathematics and array reductions

| Function | Meaning and key boundaries |
| --- | --- |
| `ABS(x)` | Absolute value. |
| `ARCCOS(x)`, `ARCSIN(x)` | Inverse cosine/sine; domain [-1,1]. |
| `ARCTAN(x)` | Inverse tangent. |
| `COS(x)`, `SIN(x)`, `TAN(x)` | Trigonometric functions. |
| `COSH(x)`, `SINH(x)`, `TANH(x)` | Hyperbolic functions. |
| `GAMMA LN(x)` | Log absolute gamma for the valid positive domain. |
| `EXP(x)`, `LN(x)`, `LOG10(x)` | Exponential, natural log, base-10 log; logs require positive input. |
| `LOG(x[,base])` | Natural log or logarithm with an optional valid base. |
| `SQRT(x)` | Square root; x must be nonnegative. |
| `POWER(x,y)` | x raised to y; invalid non-finite domains fail. |
| `MODULO(x,y)` | Remainder with nonzero divisor. |
| `INT(x)`, `INTEGER(x)` | Truncation/integer conversion according to the numeric implementation. |
| `QUANTUM(x,q)` | Quantize x to a nonzero q increment. |
| `MIN(a[,b])`, `MAX(a[,b])` | Scalar pair or array reduction. |
| `VMIN(array)`, `VMAX(array)` | Whole-array minimum/maximum. |
| `SUM(array)`, `PROD(array)` | Sum/product reduction. |
| `MEAN(array)`, `STDDEV(array)` | Mean and standard deviation reduction. |
| `SIZE(array)`, `ELMCOUNT(array)` | Array size/element count. |
| `RANK(array[,direction])` | Rank values along the supported reduction contract. |
| `PI()`, `INF()` | Mathematical constants. |
| `XIDZ(a,b,na)`, `ZIDZ(a,b)` | Division with explicit zero-denominator handling; XIDZ returns its NA argument for the defined 0/0 case, ZIDZ returns zero. |
| `IF THEN ELSE(condition,a,b)` | Conditional value with normal array broadcasting. |

### 13.2 Time inputs and history

| Function | Meaning |
| --- | --- |
| `TIME()`, `INITIAL TIME()`, `FINAL TIME()`, `TIME STEP()` | Current and configured time values. |
| `STEP(height,start)` | Zero before start, then height. |
| `RAMP(slope,start[,end])` | Linear ramp between start and optional end, then held. |
| `PULSE(start,width[,repeat])` | XMILE-style pulse timing; see PULSE TRAIN for repeated pulses. |
| `VENSIM PULSE(start,width)` | Two-argument Vensim 0/1 pulse variant. |
| `PULSE TRAIN(start,width,repeat,final)` | Repeated pulse train through final time. |
| `INITIAL(x)`, `INIT(x)` | Value of x at initialization. |
| `REINITIAL(x)` | Re-read the initialization expression under the current state protocol. |
| `PREVIOUS(x,initial)` | Previous accepted-step value, using initial before history exists. |
| `SAMPLE IF TRUE(condition,x,initial)` | Cache x when condition is true; NA conditions are invalid. |
| `ACTIVE INITIAL(runtime,initial)` | Runtime value after initialization, initial expression during initialization. |
| `SELF()` | Current variable reference in supported array/evaluation contexts, not a general standalone simulation function. |

### 13.3 Integration, delays, and financial state

| Function | Meaning |
| --- | --- |
| `INTEG(rate,initial)`, `INTEGR(...)` | Accumulate rate from initial. |
| `DELAY(input,delay[,initial])` | Delay with the current variable-delay protocol. |
| `DELAY FIXED(input,delay,initial)` | Fixed-delay form. |
| `DELAY1(input,delay[,initial])`, `DELAY1I(input,delay,initial)` | First-order material delay. |
| `DELAY3(...)`, `DELAY3I(...)` | Third-order material delay. |
| `DELAY N(input,delay,initial,order)`, `DELAYN(...)` | Nth-order material delay; both registered spellings are equivalent. |
| `DELAYP(input,delay)` | Pipeline material delay. |
| `SMOOTH(input,time[,initial])`, `SMTH1(...)`, `SMOOTHI(...)` | First-order information smoothing. |
| `SMOOTH3(...)`, `SMTH3(...)`, `SMOOTH3I(...)` | Third-order smoothing. |
| `SMTHN(input,time,initial,order)` | Nth-order smoothing. |
| `FORCST(input,time,horizon)`, `FORECAST(...)` | Forecast using integrated trend state. |
| `TREND(input,time,initial)` | Estimated trend with integrated state. |
| `NPV(stream,discount,initial,factor)`, `NPVE(...)` | Net present value and equivalent periodic value conventions. |
| `DEPRECIATE BY SCHEDULE(stream,schedule,initial,time,fraction)` | Scheduled age-layer depreciation. |
| `DEPRECIATE STRAIGHTLINE(stream,time,initial,fraction)` | Straight-line depreciation. |
| `INTERNAL RATE OF RETURN(stream,initial,time,fraction)` | Period-based internal rate of return. |

### 13.4 Queues, batches, conveyors, and mutable arrays

| Function | Meaning |
| --- | --- |
| `QUEUE FIFO(inflow,outflow,profile,initial,ageRange)` | Discrete oldest-first queue with initial profile normalization. |
| `QUEUE AGE AVERAGE(queue,quantile)` | Queue age average/quantile query. |
| `QUEUE AGE OLDEST(queue)` | Oldest queue age. |
| `QUEUE AGE IN RANGE(queue,min,max)` | Amount in an age range; NA bounds are open. |
| `DELAY BATCH(input,bsize,btime,inibatch,initime,inibacklog)` | Single-active-batch backlog and completion pulses. |
| `DELAY CONVEYOR(input,ctime,leak,initprofile,inittot,initctime)` | Continuous conveyor levels with leakage. |
| `SHIFT IF TRUE(target,condition,count,accumulate,initial)` | Shift a writable Stock/INTEG target on accepted steps; target must be the complete owner expression. |

Queue, conveyor, batch, and shift functions own state and cannot be nested as arbitrary algebraic subexpressions. Their inputs are sampled or committed at the phases defined by the execution plan.

### 13.5 Lookup functions

| Function | Meaning |
| --- | --- |
| `lookupName(x)` | Call an independent Lookup; `LOOKUP(x)` is the registered generic form where supported. |
| `WITH LOOKUP(x,table)` | Apply an explicit table definition. |
| `LOOKUP EXTRAPOLATE(table,x)` | Interpolate and linearly extrapolate. |
| `LOOKUP FORWARD(table,x)` | Forward/step lookup behavior. |
| `LOOKUP BACKWARD(table,x)` | Backward/step lookup behavior. |
| `LOOKUP AREA(table,x0,x1)` | Area under the piecewise table between bounds. |
| `LOOKUP INVERT(table,y)` | First x inversion; out-of-range/NA input returns NA. |
| `LOOKUP SLOPE(table,x,mode)` | Segment slope; outside mode 0 gives 0, 1 nearest segment, -1 NA. |
| `VECTOR ELM MAP(vector,offset)` | Zero-based flat offset mapping. |
| `VECTOR LOOKUP(vector,x,xmin,xmax,mode)` | Treat the last dimension as equally spaced table X; modes 0–9 cover value, area, forward/backward, extrapolation, inversion, and slope. |

### 13.6 Vector, selection, and matrix functions

| Function | Meaning |
| --- | --- |
| `VECTOR SELECT(values,selection,missing,action,mode)` | Select using reduction subscripts; invalid action/mode is rejected. |
| `VECTOR SORT ORDER(vector,direction)` | Return a stable ordering permutation along the last dimension. |
| `VECTOR RANK(vector,direction)` | Return ranks along the last dimension. |
| `VECTOR REORDER(vector,order)` | Reorder using a valid permutation. |
| `INVERT MATRIX(matrix,n)` | Invert square n-by-n matrices in the final two dimensions; batch prefixes are independent. |

### 13.7 Allocation and market functions

| Function | Meaning |
| --- | --- |
| `ALLOCATE BY PRIORITY(request,priority,supply,width,size)` | Allocate supply by stable priority across the final dimension. |
| `ALLOCATE AVAILABLE(request,profile,supply)` | Allocate using four-value demand profiles. Integer profile variants are rejected where unspecified. |
| `ALLOC P(request,priority,width,marketPriority)` | Supplied fraction/area for one request at a market priority. |
| `MARKETP(request,priority,width,supply,size)` | Solve market priority for the request set. |
| `DEMAND AT PRICE(request,profile,price)` | Demand response from a four-value profile. |
| `SUPPLY AT PRICE(supply,profile,price)` | Supply response using the corresponding price profile. |

Requests, supplies, probabilities, widths, and profile types have nonnegative/finite/range restrictions. See [market-allocation.qds](../../examples/market-allocation.qds).

### 13.8 Data access

| Function | Meaning |
| --- | --- |
| `GET DATA AT TIME(data,time)` | Value at a time under the Data access rule. |
| `GET DATA BETWEEN TIMES(data,from,to)` | Values/series over a time interval. |
| `GET DATA FIRST TIME(data)`, `GET DATA LAST TIME(data)` | First/last available time. |
| `GET DATA TOTAL POINTS(data)` | Number of samples. |
| `GET DATA MIN(data,from,to)`, `GET DATA MAX(...)` | Extrema over a time range. |
| `GET DATA MEAN(data,from,to)`, `GET DATA MEDIAN(...)`, `GET DATA STDV(...)` | Statistics over a time range. |
| `GET DIRECT DATA(file,delimiter,format,cell)` | Read a supported external text source; source-specific arguments are strings. |
| `GET VDF DATA(...)` | Registered four-argument VDF interface but not supported by the current simulation engine. |

### 13.9 Algebraic solvers

| Function | Meaning |
| --- | --- |
| `SIMULTANEOUS(equations,initial)` | Solve a valid simultaneous algebraic group. |
| `FIND ZERO(xs,z,zs,xi,n,skip,tol,maxIter,method)` | Solve scaled scalar/vector residuals with the restricted Broyden protocol. |

### 13.10 Simple random distributions

| Function | Distribution |
| --- | --- |
| `RANDOM(min,max[,stream])` | Uniform on the open interval. |
| `NORMAL(mean,stddev[,stream])` | Normal; zero standard deviation returns the mean. |
| `LOGNORMAL(mean,stddev[,stream])` | Lognormal parameterized by output mean/stddev. |
| `POISSON(mean[,stream])` | Poisson integer distribution. |
| `EXPRND(mean[,stream])` | Exponential with positive mean. |

### 13.11 Extended RANDOM distributions

Here `m,x` are truncation bounds and `s` is Stream ID. `h,r` are stretch/shift parameters where present.

| Function | Base distribution and extra parameters |
| --- | --- |
| `RANDOM 0 1()` | Uniform 0–1 using the default stream. |
| `RANDOM UNIFORM(m,x,s)` | Uniform without separate stretch/shift. |
| `RANDOM EXPONENTIAL(m,x,h,r,s)` | Unit-mean exponential. |
| `RANDOM GAMMA(m,x,order,h,r,s)` | Gamma; order below 1 follows the documented fallback/warning. |
| `RANDOM WEIBULL(m,x,shape,h,r,s)` | Weibull normalized to unit pre-transform mean. |
| `RANDOM NORMAL(m,x,h,r,s)` | Normal mean h and standard deviation r. |
| `RANDOM POISSON(m,x,mean,h,r,s)` | Poisson with nonnegative mean. |
| `RANDOM BINOMIAL(m,x,p,n,h,r,s)` | Binomial probability p and rounded nonnegative n. |
| `RANDOM NEGATIVE BINOMIAL(m,x,p,n,s)` | Negative binomial including the required success-count offset. |
| `RANDOM BETA(m,x,a,b,h,r,s)` | Beta with positive a,b. |
| `RANDOM TRIANGULAR(m,x,start,peak,end,s)` | Triangular with start < end and peak within the range. |
| `RANDOM LOOKUP(lookup,m,x,h,r,s)` | Sample a nonnegative piecewise-linear Lookup density. |

### 13.12 Frequency, ECDF, and Piecewise PDF

Each function has a six-argument model-Lookup form and a seven-argument direct-array form:

```text
RANDOM FREQUENCY(lookup, m, x, h, r, s)
RANDOM FREQUENCY(xValues, weights, m, x, h, r, s)
RANDOM ECDF(lookup, m, x, h, r, s)
RANDOM ECDF(xValues, cumulative, m, x, h, r, s)
RANDOM PIECEWISE PDF(lookup, m, x, h, r, s)
RANDOM PIECEWISE PDF(xValues, density, m, x, h, r, s)
```

Direct tables must be nonempty one-dimensional arrays of equal length with strictly increasing finite X. Frequency weights are nonnegative with positive total. ECDF probabilities strictly increase in `(0,1]` and end at 1. Piecewise PDF densities are nonnegative with positive area. Table arrays do not add output dimensions. See [demand-distributions.qds](../../examples/demand-distributions.qds).

### 13.13 Registered interfaces outside ordinary simulation

`X IF MISSING(a,b)`, `TIME SHIFT(x,shift)`, `CUMULATE(x)`, and `CUMULATEF(x)` remain registered compatibility interfaces with `simulationSupported=false`. They must not be presented as working ordinary Run functions. Likewise, a recognized name with the wrong argument count, an unsupported source type, or an illegal state/solver context still produces a diagnostic.
