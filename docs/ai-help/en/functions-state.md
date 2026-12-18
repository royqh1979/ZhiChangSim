# Integration, delays, queues, and financial state

These functions own state or have special phases. Each Run owns independent state. A valid signature does not make arbitrary nesting or arbitrary algebraic cycles legal.

## Integration and delays

| Function | Meaning |
| --- | --- |
| `INTEG(rate,initial)`, `INTEGR(...)` | Accumulate rate from initial. |
| `DELAY(input,delay[,initial])` | Delay with the current variable-delay protocol. |
| `DELAY FIXED(input,delay,initial)` | Fixed-delay form. |
| `DELAY1(input,delay[,initial])`, `DELAY1I(input,delay,initial)` | First-order material delay. |
| `DELAY3(...)`, `DELAY3I(...)` | Third-order material delay. |
| `DELAY N(input,delay,initial,order)`, `DELAYN(...)` | Nth-order material delay; both registered spellings have the same semantics. |
| `DELAYP(input,delay)` | Pipeline material delay. |
| `SMOOTH(input,time[,initial])`, `SMTH1(...)`, `SMOOTHI(...)` | First-order information smoothing. |
| `SMOOTH3(...)`, `SMTH3(...)`, `SMOOTH3I(...)` | Third-order smoothing. |
| `SMTHN(input,time,initial,order)` | Nth-order smoothing. |
| `FORCST(input,time,horizon)`, `FORECAST(...)` | Forecast using integrated trend state. |
| `TREND(input,time,initial)` | Estimated trend with integrated state. |

`DELAY1(Orders, 3)` responds continuously; it is not a three-step instantaneous shift. `SMOOTH` smooths information rather than conserving a material queue. Delay order and initial expressions affect the internal levels, so compare complete trajectories rather than only the final value.

## Financial state

| Function | Meaning |
| --- | --- |
| `NPV(stream,discount,initial,factor)`, `NPVE(...)` | Net present value and equivalent periodic value conventions. |
| `DEPRECIATE BY SCHEDULE(stream,schedule,initial,time,fraction)` | Scheduled age-layer depreciation. |
| `DEPRECIATE STRAIGHTLINE(stream,time,initial,fraction)` | Straight-line depreciation. |
| `INTERNAL RATE OF RETURN(stream,initial,time,fraction)` | Period-based internal rate of return. |

These functions use explicit financial-period conventions. Align TIME STEP and SAVEPER with the intended period. They are not generic continuous-time interest formulas. See `financial-investment.qds` and `asset-depreciation.qds`.

## Queues, batches, conveyors, and mutable arrays

| Function | Meaning |
| --- | --- |
| `QUEUE FIFO(inflow,outflow,profile,initial,ageRange)` | Discrete oldest-first queue with initial profile normalization. |
| `QUEUE AGE AVERAGE(queue,quantile)` | Queue age average/quantile query. |
| `QUEUE AGE OLDEST(queue)` | Oldest queue age. |
| `QUEUE AGE IN RANGE(queue,min,max)` | Amount in an age range; NA bounds are open. |
| `DELAY BATCH(input,bsize,btime,inibatch,initime,inibacklog)` | Single-active-batch backlog and completion pulses. |
| `DELAY CONVEYOR(input,ctime,leak,initprofile,inittot,initctime)` | Continuous conveyor levels with leakage. |
| `SHIFT IF TRUE(target,condition,count,accumulate,initial)` | Shift a writable Stock/INTEG target on accepted steps; target must be the complete owner expression. |

Queue, conveyor, batch, and shift functions cannot be nested as arbitrary algebraic subexpressions. Inputs are sampled or committed at phases defined by the execution Plan. A completion pulse or shift occurs only at the accepted-step contract, not once per RK4 stage.
