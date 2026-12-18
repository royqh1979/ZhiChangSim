# Causal and model analysis

These tools explain model structure. They do not estimate statistical causal effects from data. Formula dependencies determine computational Causes/Uses; Connector annotations document intended structure and support sketch-only loop analysis.

## Draw a Causes or Uses graph

Open [workforce-inventory.qds](../../examples/workforce-inventory.qds), select `Inventory`, and choose **Model → Causes Tree**. The graph opens with Causes depth 2 and Uses depth 0. **Uses Tree** opens the same graph with the opposite defaults.

1. Increase Causes depth to follow upstream drivers further left.
2. Increase Uses depth to show downstream consequences to the right; the two directions can be visible together.
3. Follow the arrows. `productivity → production → Inventory` is a real dependency path in this model.
4. Continue through `target workforce → net hire rate → Workforce → production` to see why the adjustment is delayed.
5. Double-click a node to locate the corresponding model element.

The graph preserves repeated variables on different paths. A node marked `(cycle)` identifies recursive ancestry and stops that branch; it does not delete the cycle from the model.

Stock analysis uses dynamic structure rather than treating the Stock initial-value formula as a runtime cause. Flow-to-Stock relations are included so net flows and their drivers remain visible. Arrays appear at variable granularity, and macro-expanded references are included.

## Fit, zoom, copy, and save PNG

- **Fit to Window** scales the complete graph into the available view.
- Mouse-wheel zoom switches from automatic fit to manual scale; drag to pan.
- **Copy** places the complete white-background graph image on the clipboard.
- **Save PNG** writes the complete scene, independent of current viewport zoom or scrolling.

The exported image contains names, arrows, and cycle annotations visible in the analysis scene. It is a causal-structure graph, not a result time-series chart and not the editable model View. Reopen the analysis after model edits when you need a newly computed graph; an already open dialog is an opening-time snapshot.

## Causal Chain

Select at least two model elements and choose **Model → Causal Chain**. Select source and target endpoints and choose how many chains to display. The dialog lists directed simple paths and reports an empty state if no path exists.

In the Workforce–Inventory model, `productivity → Inventory` has two meaningful paths:

```text
productivity → production → Inventory
productivity → target workforce → net hire rate → Workforce → production → Inventory
```

The chain view is useful when a tree contains too many branches and you need to explain a particular influence path.

## Causes Strip

Choose **Simulation → Causes Strip** or configure a Canvas Chart with that type. Select a result variable and one or more Runs. The view places the result and its direct causes on synchronized time axes.

Use it to answer “which immediate drivers moved when this result moved?” A causal tree shows dependency topology; Causes Strip shows numerical histories. Historical Runs use their own cause mappings, so changing the current formula does not rewrite the explanation of an old Run.

## Loop Analysis

**Model → Loop Analysis** enumerates elementary feedback loops. Use all-model or selected-variable scope, choose Equations or Sketch source, and set a result limit. The report shows each path, link polarity, overall reinforcing/balancing/unknown polarity, and truncation.

An even number of negative links produces reinforcing feedback; an odd number produces balancing feedback. Unknown or contradictory information must remain unknown rather than being forced into a preferred label. Double-click or use the context menu to locate/highlight actual model elements. Temporary overlays for missing projections do not create new definitions.

Equation and Sketch sources are different contracts. A mixed model must not merge two different topologies into one apparently authoritative loop set.

## Units and consistency checks

**Units Check** complements causal analysis: a causally plausible equation can still be dimensionally wrong. **Check Model** additionally compares Connectors with formula dependencies. Read all three kinds of evidence before changing a model:

- structural/compilation Issues;
- causal dependency and feedback paths;
- dimensional consistency.

Next: [Distribution and sensitivity](experiments.md).
