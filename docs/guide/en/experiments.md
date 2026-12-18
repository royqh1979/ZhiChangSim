# Uncertainty and sensitivity

An ordinary Run asks what behavior one set of inputs produces. When one set is no longer enough, distinguish two questions:

- Inputs are uncertain, and you want to know the range and shape of possible outputs: use **Monte Carlo**.
- Inputs have explicit bounds or named alternatives, and you want to compare the effect of each change: use **Sensitivity**.

Both execute multiple simulations, but their results have different meanings. Monte Carlo Cases have no business sequence, and one sample is not a typical scenario; interpret the statistical properties of the whole collection. Sensitivity scenarios are deliberately constructed comparisons that can be interpreted row by row.

## Monte Carlo: propagate input distributions to output distributions

### When to use it

In [workforce-inventory.qds](../../examples/workforce-inventory.qds), productivity may not be known as exactly 1, and inventory coverage may also be uncertain. Running only the most likely values would hide the spread of inventory-recovery paths across plausible inputs. Monte Carlo represents those inputs as distributions and examines the resulting distribution of targets such as `Inventory`.

It propagates uncertainty; it does not search for optimal parameters or fit the model to observed data. You supply the distribution assumptions, and conclusions remain conditional on those assumptions and the model structure.

### Configure and run an experiment

1. Open the model and choose **Simulation → Monte Carlo**.
2. Set the total sample count. New configurations default to 10,000; compact examples may save 200 for convenient exploration. This is the total number of experiment Cases, not a sample count per parameter.
3. Keep each numeric parameter Fixed or assign a distribution, then review truncation bounds. For Lookup parameters, choose a Fixed alternative or Weighted Choices.
4. Start the experiment and monitor progress or cancel it. No extra baseline Case is executed. If a deterministic baseline matters, create an ordinary Run separately and make the execution settings comparable.
5. Select a target and inspect **Summary**, **Histogram**, **Box plot**, and **Time bands**.
6. Export Cases, target summary, or time bands to CSV for further analysis. Cases CSV records actual values, Lookup choices, and relevant seed information for tracing unusual samples.

`workforce-inventory.qds` already stores 200 Cases: `productivity` uses Uniform(0.8, 1.2), and `inventory coverage` uses Normal(3, 0.3) truncated to 1–5. Start it directly to inspect final-value spread and time-varying quantile ranges.

### Read the statistical views

**Summary** reports count, mean, standard deviation/error, extrema, and quantiles for a quick view of center and spread. **Histogram** shows sample frequencies and can reveal skew, multiple modes, or unusual tails. **Box plot** summarizes the central range and outliers but should not replace inspection of actual Cases.

**Time bands** show P05–P95 and P25–P75 output ranges. They describe the spread of Case results at each time under the chosen input distributions and model randomness. They are not confidence intervals for fitted parameters and do not isolate numerical-integration error.

A smooth distribution does not prove that every Case succeeded. Before interpreting means and quantiles, check failed Case counts, assertion violations, solver convergence, and model validity. Failed Cases remain failed; converting them to zero would distort the analysis.

![Monte Carlo distribution results](assets/monte-carlo-en.png)

### Distribution form and table source are separate choices

[demand-distributions.qds](../../examples/demand-distributions.qds) demonstrates three table-based mathematical distributions:

- **Frequency Table** samples discrete values using nonnegative weights;
- **ECDF** uses strictly increasing cumulative probabilities ending at 1;
- **Piecewise PDF** samples a nonnegative piecewise-linear density with positive area.

Each can obtain its X/Y data from an **Inline table** or a **Model Lookup**. Those are data-source choices, not additional distribution types. The example combines historical orders, contract batches, and custom demand into replenishment, making the support and shape of the three distributions easier to compare.

### Independence, model randomness, and seeds

Parameters are sampled independently from their assigned distributions. The sampler does not infer correlations or arbitrary joint distributions. Express business dependence explicitly in model equations or derive related quantities from shared sampled primitives.

Random functions inside the model also contribute output uncertainty. A design seed controls the parameter design, while Run seeds control random functions within Cases. Fixed seeds reproduce the corresponding configuration. Different integration methods do not promise identical model random sequences, so reproduction also requires consistent integration settings.

## Sensitivity: compare bounded changes and named scenarios

### When to use it

Use **Simulation → Sensitivity to all** when you have declared parameter ranges and want to compare which inputs have greater effects on a target, or when you need to explain a small set of Base/High scenarios. Directions and scenario names remain visible, making this view useful for examining individual levers.

Numeric parameters receive lower and upper perturbations from their declared ranges. Independent Lookup parameters are categorical: each non-base alternative produces a named scenario rather than invented numeric bounds.

### Compare numeric and categorical inputs in Lookup Demand

1. Open [lookup-demand.qds](../../examples/lookup-demand.qds).
2. Select `Total Demand` on the canvas; use the selection controls to add targets if needed.
3. Start **Sensitivity to all** and confirm the targets.
4. The `Demand Scale` row shows lower/upper numeric perturbations. The `Demand Curve` row identifies the current Base choice and shows the High scenario band.
5. Switch targets or displayed metrics to compare direction and relative influence. Switching does not rerun the experiment.

Where applicable, scenarios share random-batch seeds so different noise realizations do not masquerade as parameter effects. Numeric rows retain both directions and Lookup rows retain every named alternative. Sorting uses the defined absolute score while the signed metric remains available.

### What the five metrics emphasize

The same Runs provide five metrics:

- mean absolute differences;
- sum of squares error;
- difference in variance;
- average value (integrated payoff percentage);
- final value (payoff percentage at FINAL TIME).

Mean absolute difference and sum of squares error emphasize differences across the trajectory. Difference in variance focuses on spread. Average and final-value metrics emphasize whole-period performance and endpoint performance respectively. No metric is universally best: concern about final inventory and concern about shortage risk throughout recovery can justify different choices.

**Copy report** exports the complete textual values for use in other documents, not just the visual bars.

## Common interpretation limits

- Sensitivity is not global optimization; it compares declared ranges or alternatives.
- Monte Carlo is not parameter calibration; input distributions and model assumptions bound the value of its output distribution.
- Adding targets does not automatically add Cases, and changing a displayed metric does not rerun them.
- Cancellation is not success. Preserve actual inputs and diagnostics for failed Cases.
- Before using experiment results for a real decision, review the equations, external data, time settings, and business assumptions behind them.

Continue with [Lookup, Data, and arrays](data-arrays.md) to organize the data and scenarios used by these experiments.
