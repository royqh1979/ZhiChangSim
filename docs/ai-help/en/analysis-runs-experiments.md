# Runs, What-if, Monte Carlo, and Sensitivity

## Ordinary Runs and What-if

`run_simulation` can run an unsaved model. Optional settings, `parameterValues`, `lookupChoices`, `randomSeed`, `assertionsEnabled`, and `targets` belong to the immutable request and do not modify QDS/dirty. A successful completed Run has an opaque `runId`.

Use `list_runs` for status/outdated identity, `describe_run` for metadata and inputs, and `get_run_series` for paginated scalar/array results. Delete results only when no longer needed. Outdated Runs retain historical value but are not current-model facts. Cancellation has no partial published Run.

For a What-if comparison, change only the intended inputs. Align integration method, TIME STEP, SAVEPER, external data, and random seed. A single deterministic Run is not a distribution analysis.

## Monte Carlo

Monte Carlo samples uncertain Model Parameters and computes output distributions. `sampleCount` is the total number of Cases, not samples per parameter; no extra baseline Case is executed. Zero declared parameters is legal for models containing random formulas.

Use QDS MonteCarloSettings or request overrides for settings, sampleCount, designSeed, runSeed, and targets. Numeric parameters can be fixed or independently sampled; Lookup parameters can be Fixed or Weighted Choices. The sampler does not infer correlations or a joint distribution. Express dependencies explicitly in model equations.

`summaries` contains count, mean, standard deviation/error, extrema, and quantiles for final values. `describe_monte_carlo` provides target Time bands; `get_monte_carlo_cases` pages actual input values, Lookup choices, seeds, and status. Fixed design/run seeds reproduce the same configuration.

Quantile bands describe simulated output distribution, not confidence intervals for fitted parameters. Failed Cases remain failed and are not zero. Preserve successfulCases/failedCases and Issues when interpreting results.

## Sensitivity

`run_sensitivity` requires explicit targets. Numeric parameters receive lower/upper perturbations from their ranges. A Lookup Model Parameter instead creates one scenario per non-base alternative and has no fabricated numeric bounds.

Results include five time-series metrics, numeric bars, categorical choiceBars/scenarios, and runCount. `describe_sensitivity` reads the stored result without rerunning. Use shared random-batch seeds where applicable to isolate parameter effects. Compare all relevant metrics and scenario labels rather than treating categorical choices as numeric means.

See `workforce-inventory.qds` for numeric experiments, `lookup-demand.qds` for categorical scenarios, and `demand-distributions.qds` for table-based distributions.
