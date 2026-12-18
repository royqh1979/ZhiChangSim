# Allocation, Data access, and algebraic solvers

## Allocation and market functions

| Function | Meaning |
| --- | --- |
| `ALLOCATE BY PRIORITY(request,priority,supply,width,size)` | Allocate supply by stable priority across the final dimension. |
| `ALLOCATE AVAILABLE(request,profile,supply)` | Allocate using four-value demand profiles. Integer profile variants are rejected where unspecified. |
| `ALLOC P(request,priority,width,marketPriority)` | Supplied fraction/area for one request at a market priority. |
| `MARKETP(request,priority,width,supply,size)` | Solve market priority for the request set. |
| `DEMAND AT PRICE(request,profile,price)` | Demand response from a four-value profile. |
| `SUPPLY AT PRICE(supply,profile,price)` | Supply response using the corresponding price profile. |

Requests, supplies, probabilities, widths, and profile types have nonnegative, finite, and range restrictions. Allocation uses the final dimension where required. `ALLOC P` and `MARKETP` are complementary: MARKETP solves the market priority used by ALLOC P. Compare complete allocation vectors and conservation, not just one element. See `market-allocation.qds`.

## Data access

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

Data access follows the selected Raw/Interpolate/Hold rule and NA behavior. A recognized function name does not imply every source is implemented. GET VDF DATA must not be presented as working ordinary simulation.

## Algebraic solvers

| Function | Meaning |
| --- | --- |
| `SIMULTANEOUS(equations,initial)` | Solve a valid simultaneous algebraic group. |
| `FIND ZERO(xs,z,zs,xi,n,skip,tol,maxIter,method)` | Solve scaled scalar/vector residuals with the restricted Broyden protocol. |

FIND ZERO must be the entire right-hand side and reference a residual variable in the same permitted group. Random, external-loading, nested-solver, output-side-effect, and illegal state dependencies are rejected. It supports scaled vector residuals, batches, initial-value reuse, and method-controlled reset. Non-convergence fails the Run; never turn it into zero. See `market-equilibrium.qds`.

## Registered but unsupported interfaces

`X IF MISSING(a,b)`, `TIME SHIFT(x,shift)`, `CUMULATE(x)`, and `CUMULATEF(x)` are compatibility registrations with `simulationSupported=false`. Do not use them as working ordinary Run functions.
