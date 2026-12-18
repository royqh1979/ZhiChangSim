# Scalar mathematics, reductions, time inputs, and history

Signatures use brackets for optional arguments. These functions still obey array broadcasting, NA, domain, and placement rules.

## Scalar mathematics and reductions

| Function | Meaning and key boundaries |
| --- | --- |
| `ABS(x)` | Absolute value. |
| `ARCCOS(x)`, `ARCSIN(x)` | Inverse cosine/sine; domain [-1,1]. |
| `ARCTAN(x)` | Inverse tangent. |
| `COS(x)`, `SIN(x)`, `TAN(x)` | Trigonometric functions. |
| `COSH(x)`, `SINH(x)`, `TANH(x)` | Hyperbolic functions. |
| `GAMMA LN(x)` | Log absolute gamma for the valid positive domain. |
| `EXP(x)`, `LN(x)`, `LOG10(x)` | Exponential, natural log, base-10 log; logs require positive input. |
| `LOG(x[,base])` | Natural log or logarithm with a valid optional base. |
| `SQRT(x)` | Square root; x must be nonnegative. |
| `POWER(x,y)` | Power; invalid non-finite domains fail. |
| `MODULO(x,y)` | Remainder with nonzero divisor. |
| `INT(x)`, `INTEGER(x)` | Truncation/integer conversion according to the numeric implementation. |
| `QUANTUM(x,q)` | Quantize x to a nonzero increment q. |
| `MIN(a[,b])`, `MAX(a[,b])` | Scalar pair or array reduction. |
| `VMIN(array)`, `VMAX(array)` | Whole-array minimum/maximum. |
| `SUM(array)`, `PROD(array)` | Sum/product reduction. |
| `MEAN(array)`, `STDDEV(array)` | Mean/standard-deviation reduction. |
| `SIZE(array)`, `ELMCOUNT(array)` | Array size/element count. |
| `RANK(array[,direction])` | Rank under the supported reduction contract. |
| `PI()`, `INF()` | Mathematical constants. |
| `XIDZ(a,b,na)`, `ZIDZ(a,b)` | Zero-denominator handling; XIDZ returns its NA argument for the defined 0/0 case, ZIDZ returns zero. |
| `IF THEN ELSE(condition,a,b)` | Conditional value with array broadcasting. |

## Time inputs

| Function | Meaning |
| --- | --- |
| `TIME()`, `INITIAL TIME()`, `FINAL TIME()`, `TIME STEP()` | Current and configured time values. |
| `STEP(height,start)` | Zero before start, then height. |
| `RAMP(slope,start[,end])` | Linear ramp between start and optional end, then held. |
| `PULSE(start,width[,repeat])` | XMILE-style pulse timing; see PULSE TRAIN for repeated pulses. |
| `VENSIM PULSE(start,width)` | Two-argument Vensim 0/1 pulse variant. |
| `PULSE TRAIN(start,width,repeat,final)` | Repeated pulse train through final time. |

Example: `STEP(50, 20)` adds 50 at TIME 20 and remains active. Compare responses using the same integration method and step.

## History and initialization

| Function | Meaning |
| --- | --- |
| `INITIAL(x)`, `INIT(x)` | Value of x at initialization. |
| `REINITIAL(x)` | Re-read the initialization expression under the current state protocol. |
| `PREVIOUS(x,initial)` | Previous accepted-step value, using initial before history exists. |
| `SAMPLE IF TRUE(condition,x,initial)` | Cache x when condition is true; NA conditions are invalid. |
| `ACTIVE INITIAL(runtime,initial)` | Runtime expression after initialization, initial expression during initialization. |
| `SELF()` | Current variable reference in supported array/evaluation contexts, not a general standalone simulation function. |

History functions are stateful even when their signatures look algebraic. Do not duplicate their commits into RK4 intermediate stages or use them to bypass an illegal algebraic cycle.
