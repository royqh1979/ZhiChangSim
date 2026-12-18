# Understand structure and behavior

Once a model is drawn or computed, the next task is usually explanation. Which assumptions create feedback? What produces a result, and what does that result influence? ZhiChangSim provides three complementary views:

- **Sketch loops** read Connectors and declared polarity, supporting pure CLDs and diagram-level review of mixed models;
- **Equation dependencies** reveal computational relationships through Causes/Uses Trees, Causal Chain, and the Equations source in Loop Analysis;
- **Numerical histories** align a result with its direct causes in Causes Strip.

Treating these as interchangeable leads to familiar mistakes: assuming a drawn arrow creates a computation, or interpreting model dependencies as statistical evidence from observed data.

## Loop Analysis: examine feedback in the Sketch or Equations {#loop-analysis}

Use **Model → Loop Analysis** to explain how a process reinforces an initial change or counteracts a deviation. It needs no Run, so it works for pure CLDs and for quantitative models that have not yet been executed.

### Read Sketch loops in a pure CLD

Open [cld-subscription-service.qds](../../examples/cld-subscription-service.qds), choose **Model → Loop Analysis**, and confirm that **Source** is **Sketch**. You should see:

```text
Reinforcing: Active Customers → Customer Referrals → New Customers → Active Customers
Balancing: Active Customers → Service Load → Response Time → Customer Satisfaction
           → Customer Referrals → New Customers → Active Customers
```

Every link in the first loop is positive, so an initial change returns in the same direction. The second has one negative link, so the returning influence opposes the initial change. In general, an even number of negative links produces reinforcing feedback and an odd number produces balancing feedback. Unknown or contradictory link information leaves the loop Unknown.

Double-click a result to highlight the loop. Right-click **Select Loop in Canvas** to select real, currently visible items. Temporary analysis highlights create no Connectors and change neither Layers nor manual Loop Identifiers.

Switch the source to **Equations** and the result is empty: this example has no equations. The empty result applies only to that source. Manual R1/B1 identifiers neither supply topology nor update themselves from analysis.

### Compare the two sources in a quantitative model

Open [workforce-inventory.qds](../../examples/workforce-inventory.qds). Models with equations default to **Equations**, which reads formula dependencies and adds dynamic Flow→Stock relations: inflow increases a Stock and outflow decreases it. A Stock's initial-value equation is not treated as a runtime cause.

**Sketch** reads only ordinary Connectors and declared polarity. It does not parse equations or infer Stock/Flow dynamics. If the sources report different loops, check whether:

- the diagram omits a real equation dependency;
- a Connector records an intended influence that the equation does not implement;
- declared polarity contradicts a locally inferable equation sign;
- an empty result in one source has been incorrectly generalized to the other.

The topologies are deliberately not merged. That preserves their usefulness as a cross-check: automatically replacing declared structure with equations would hide the discrepancies you want to find.

### Interpret the result within its limits

Loop Analysis reports paths and local link signs. It does not calculate loop gain or infer polarity from simulation curves. Reinforcing feedback does not guarantee unlimited growth, and balancing feedback does not guarantee rapid stability. Relative loop strength, nonlinearity, and delay require equation review and, where appropriate, quantitative experiments.

A result limit prevents excessive elementary-loop output in complex models. A truncation warning means unlisted loops may remain; narrow the scope to a selected Variable or adjust the limit. Arrays are represented at Variable granularity, so the result does not establish that every array element has the same loop.

## Causes and Uses Trees: trace upstream and downstream dependencies

Use a Causes Tree to ask what produces a Variable, or a Uses Tree to ask what it affects. These trees analyze equation dependencies and dynamic Flow relations, not the visual appearance of Connectors. They do not require a Run.

### Expand upstream and downstream from Inventory

Open [workforce-inventory.qds](../../examples/workforce-inventory.qds), select `Inventory`, and choose **Model → Causes Tree**. The defaults are Causes depth 2 and Uses depth 0. **Uses Tree** opens the same dialog with the opposite defaults.

1. Increase **Causes depth** to follow more upstream drivers to the left.
2. Increase **Uses depth** to show downstream consequences to the right. Both directions can remain visible.
3. Follow `productivity → production → Inventory`. Productivity is a cause because the equation uses it, not simply because an arrow happens to be drawn.
4. Continue through `target workforce → net hire rate → Workforce → production` to see the second route through workforce targets and hiring adjustment.
5. Double-click a node to locate the model element and inspect its equation or diagram context.

Repeated Variables remain on separate paths because those paths represent different mechanisms. `(cycle)` means recursion reached an ancestor and stopped that branch; it does not remove feedback from the model.

Stock analysis uses runtime dynamic structure rather than treating the initial-value equation as a continuing cause. Flow→Stock relations make net flows and their drivers visible. Arrays appear at Variable granularity, and macro-expanded references are included.

### Copy or export the complete graph

- **Fit to Window** scales the complete graph into the available area.
- Mouse-wheel zoom switches to manual scale; drag to pan.
- **Copy** places the complete white-background graph on the clipboard.
- **Save PNG** writes the complete scene regardless of viewport zoom or scrolling.

The export is a causal-structure graph, not a time-series chart or editable model View. An open dialog does not recompute as the model changes. Reopen it after model edits when you need a refreshed graph.

## Causal Chain: focus on paths between two elements

When a tree has too many branches and you care about a particular source and target, select at least two model elements and choose **Model → Causal Chain**. Set the endpoints and number of chains to display. The dialog lists directed simple paths and reports an empty state when none exists.

For `productivity → Inventory`, Workforce–Inventory contains two important paths:

```text
productivity → production → Inventory
productivity → target workforce → net hire rate → Workforce → production → Inventory
```

The first acts through production directly. The second passes through workforce targets and hiring. Causal Chain makes that mechanism difference visible instead of merely reporting that a dependency exists.

## Causes Strip: align direct causes with the result over time

A topology graph tells you what influences what, but not when those values moved in a particular Run. **Simulation → Causes Strip** answers a different question: which immediate drivers moved when the result moved? A Causes Strip Canvas Chart can keep the same analysis in a View.

1. Run a quantitative model or load an existing Run.
2. Open **Simulation → Causes Strip** and select a result Variable and one or more Runs.
3. The result appears first, followed by strips for its direct causes. Synchronized time axes make steps, turning points, and delays easier to align.
4. For `Inventory`, compare `production` and `sales`, then relate their movement to the workforce-adjustment path to explain the initial decline and recovery.

Causes Strip shows numerical histories; a causal tree shows dependency topology. Historical Runs use their own stored cause mappings, so editing current equations does not rewrite an old Run's explanation. A missing historical cause series is not filled in from the current Document.

## Check Model and Units Check: test internal consistency

Structural explanation needs validation alongside it. **Model → Check Model** collects syntax, reference, endpoint, initialization, array, and run-readiness Issues, and compares Connectors with equations. **Model → Units Check** examines dimensions in arithmetic, functions, and Flow→Stock relations.

Read three kinds of evidence together:

- structural and compilation Issues show whether definitions are legal and executable;
- causal paths and loops show what mechanisms those definitions form;
- unit consistency shows whether the equations make dimensional sense.

Units Check neither inserts conversion factors nor prevents every Run. Passing it does not validate the business assumptions, while a causally plausible equation can still be dimensionally wrong.

## Choose the right lens

| Question | Tool | Run required? |
| --- | --- | --- |
| Which feedback loops are declared in a pure CLD? | Loop Analysis, Sketch source | No |
| Which loops exist in the actual equations? | Loop Analysis, Equations source | No |
| What are a Variable's upstream causes or downstream uses? | Causes Tree / Uses Tree | No |
| Which influence paths connect two elements? | Causal Chain | No |
| How did direct causes move with a result during execution? | Causes Strip | Yes |
| Are the diagram, equations, and units consistent? | Check Model / Units Check | No |

These tools explain assumptions inside a model; they do not estimate real-world statistical causal effects from data. Continue with [Runs and results](runs.md) or [Parameters and interaction](parameters.md) to compare behavior under different inputs.
