# Distribution and sensitivity

## Monte Carlo: output distributions under uncertainty

Use Monte Carlo when model inputs are uncertain and you want the distribution of an output. Each parameter can remain fixed or have its own distribution. The sample count is the total number of Cases, not the number of samples per parameter. The default for a new configuration is 10,000; some compact examples intentionally save 200.

The experiment does not add a separate baseline Case. If a deterministic baseline matters, create an ordinary Run separately and explain why it is comparable.

### Configure an experiment

1. Open **Simulation → Monte Carlo**.
2. Set total sample count and choose each numeric parameter's distribution and truncation bounds.
3. For a Lookup parameter, choose Fixed or Weighted Choices.
4. Start the experiment and watch progress/cancellation.
5. Select a target and inspect Summary, Histogram, Box plot, and Time bands.
6. Export Cases, target summary, or time bands to CSV when further analysis is needed.

[workforce-inventory.qds](../../examples/workforce-inventory.qds) saves 200 Cases with uniform productivity and truncated-normal inventory coverage. [demand-distributions.qds](../../examples/demand-distributions.qds) compares Frequency Table, ECDF, and Piecewise PDF.

### Distribution type versus table source

Frequency Table, ECDF, and Piecewise PDF are three mathematical distribution forms. Inline table and Model Lookup are two ways to supply their X/Y data. Lookup is not a fourth distribution type.

- Frequency Table samples discrete values according to nonnegative weights.
- ECDF uses strictly increasing cumulative probabilities ending at 1.
- Piecewise PDF samples a nonnegative piecewise-linear density with positive area.

Cases CSV records actual numeric values and stable Lookup choices. Failed Cases remain failed; they are never converted to zero.

### Read the results

Summary includes count, mean, standard deviation/error, extrema, and quantiles. A histogram shows sample frequencies; a box plot summarizes central spread and tails. Time bands show P05–P95 and P25–P75 across the simulated output distribution.

These bands are not confidence intervals for a fitted parameter and do not express uncertainty caused solely by numerical integration. Interpret failed Cases and model validity before interpreting a smooth distribution.

![Monte Carlo distribution results](assets/monte-carlo-en.png)

### Dependence and seeds

Parameters are sampled independently. The sampler does not infer correlations or arbitrary joint distributions. Express relationships explicitly in model equations or derive dependent quantities from sampled primitives.

Design seeds control parameter designs; Run seeds control random functions inside each Case. Fixed seeds reproduce the same configuration. Different integration methods do not promise identical model random sequences.

## Sensitivity: compare bounded changes

Use Sensitivity to compare the effect of changing each declared input while other Cases share the same execution setup. Select one or more targets and start **Sensitivity to all**.

Numeric parameters receive lower/upper perturbations from their ranges. A Lookup Model Parameter produces one named scenario per non-base alternative; no numerical lower/upper values are invented.

Five metrics are calculated from the same Runs:

- mean absolute differences;
- sum of squares error;
- difference in variance;
- average value (integrated payoff percentage);
- final value (payoff percentage at FINAL TIME).

Switching target or displayed metric does not rerun the experiment. Numeric rows show both directions; Lookup rows retain every named scenario. Sorting uses the defined absolute score, while the actual signed metric remains available. Copy report exports the complete textual values, not only the visual bars.

Use `lookup-demand.qds` to compare numeric `Demand Scale` with categorical `Demand Curve`. Where applicable, scenarios share random-batch seeds so random noise does not masquerade as a parameter effect.

## Which tool should you use?

- One clean trajectory: ordinary Run.
- Immediate parameter exploration: Live.
- A timed intervention: Interactive.
- Input uncertainty and output distribution: Monte Carlo.
- Bounded one-parameter effects or named scenarios: Sensitivity.
- Structural explanation: causal and loop analysis.

Next: [Lookup, Data, and arrays](data-arrays.md).
