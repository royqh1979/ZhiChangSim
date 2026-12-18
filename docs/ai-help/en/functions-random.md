# Random distributions and reproducibility

Random functions sample on actual evaluation, including array elements and integration stages. Stream 0 uses the Run default stream. A nonzero Stream ID selects an independent stream; calls sharing an ID share its sequence. IDs are finite nonnegative integers no greater than 2^31−1.

Without a fixed NOISE SEED, an ordinary Run chooses a time-derived seed. A fixed seed reproduces an unchanged model and Plan. Different integration methods do not promise identical random sequences. Monte Carlo design seeds choose parameter samples; Run seeds drive model random functions.

## Simple distributions

| Function | Distribution |
| --- | --- |
| `RANDOM(min,max[,stream])` | Uniform on the open interval. |
| `NORMAL(mean,stddev[,stream])` | Normal; zero standard deviation returns the mean. |
| `LOGNORMAL(mean,stddev[,stream])` | Lognormal parameterized by output mean/stddev. |
| `POISSON(mean[,stream])` | Poisson integer distribution. |
| `EXPRND(mean[,stream])` | Exponential with positive mean. |

## Extended RANDOM distributions

Here `m,x` are truncation bounds and `s` is Stream ID. `h,r` are stretch/shift parameters where present. At most 2000 rejection samples are attempted before returning NA. RANDOM UNIFORM excludes endpoints; discrete functions only guarantee integer values before stretch/shift.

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

Example: `RANDOM UNIFORM(0, 20, 1)` samples between truncation bounds using independent Stream ID 1. In `RANDOM NORMAL(m,x,h,r,s)`, h is the mean and r the standard deviation; do not mistake h/r for generic location names in other distributions.

## Frequency, ECDF, and Piecewise PDF

Each function has a six-argument model-Lookup form and a seven-argument direct-array form:

```text
RANDOM FREQUENCY(lookup, m, x, h, r, s)
RANDOM FREQUENCY(xValues, weights, m, x, h, r, s)
RANDOM ECDF(lookup, m, x, h, r, s)
RANDOM ECDF(xValues, cumulative, m, x, h, r, s)
RANDOM PIECEWISE PDF(lookup, m, x, h, r, s)
RANDOM PIECEWISE PDF(xValues, density, m, x, h, r, s)
```

Direct tables must be nonempty one-dimensional arrays of equal length with strictly increasing finite X. Frequency weights are nonnegative with positive total. ECDF probabilities strictly increase in `(0,1]` and end at 1. Piecewise PDF densities are nonnegative with positive area. Table arrays do not add output dimensions.

Frequency Table, ECDF, and Piecewise PDF are distribution types; Inline table and Model Lookup are table sources. Do not treat Lookup as a fourth distribution type. See `demand-distributions.qds` for both forms and independent streams.
