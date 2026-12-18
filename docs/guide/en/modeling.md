# Build your first models

This chapter offers two complete starting points. The first uses a causal loop diagram to explain growth and constraint in a subscription service, with no equations or Run. The second uses a Stock–Flow model to explain inventory and workforce behavior after a sales shock, ending with your first quantitative simulation.

Choose the path that matches your current question. They share document and diagram tools, covered later in the chapter, but neither is a prerequisite for the other.

## Before you start: open an example

Start `ZhiChangSim.exe`, choose **File → Open**, and browse to the installed `examples` directory. You will use:

- [cld-subscription-service.qds](../../examples/cld-subscription-service.qds), a purely qualitative CLD;
- [workforce-inventory.qds](../../examples/workforce-inventory.qds), a complete quantitative model.

The central canvas shows the model diagram. Use the **Model**, **Layer**, and **Model validation** panels as needed; restore a closed panel through **View → Panels**. Charts in the View or results window display behavior for quantitative models.

## Qualitative path: map feedback with a causal loop diagram {#qualitative-path}

### The business question: why growth may slow itself down

A subscription service often contains two mechanisms at once. Existing customers generate referrals, referrals bring new customers, and those customers may generate further referrals. At the same time, more customers increase service load. After a delay, response time rises, satisfaction falls, and referrals weaken.

The question here is not how many customers there will be next month. It is which mechanisms jointly shape growth. A CLD puts those causal assumptions on one page so their directions and feedback can be examined.

### Why the diagram is structured this way

Six Variables separate the concepts that matter to the discussion: `Active Customers`, `Customer Referrals`, `New Customers`, `Service Load`, `Response Time`, and `Customer Satisfaction`. The diagram does not pretend that each has already been measured precisely. It uses them as meaningful endpoints for causal influences.

Read an arrow as “a change in this factor influences that factor.” A `+` means the factors move in the same direction: more customers increase service load. A `−` means they move in opposite directions: longer response time reduces satisfaction. These signs describe local influence, not whether something is desirable or whether its numerical value is positive.

The double-line Delay mark on `Service Load → Response Time` indicates that the effect takes time to appear. It does not reverse the positive polarity.

### Read the two loops in the example

1. Open `cld-subscription-service.qds`.
2. Follow the all-positive path `Active Customers → Customer Referrals → New Customers → Active Customers`. This is the mechanism labeled **R1 Referral Growth**.
3. Follow `Active Customers → Service Load → Response Time → Customer Satisfaction → Customer Referrals → New Customers → Active Customers`. It contains one negative link and forms balancing feedback, labeled **B1 Service Pressure**.
4. Notice that both loops share `Customer Referrals → New Customers → Active Customers`. Growth and constraint are overlapping mechanisms in one system, not unrelated stories.

R means reinforcing and B means balancing. Reinforcing feedback amplifies an initial change; balancing feedback counteracts it. The labels alone cannot tell you which loop is stronger or whether the overall system will grow, stabilize, or oscillate.

### Check the diagram with Loop Analysis

1. Choose **Model → Loop Analysis**.
2. Since the model has no equations, **Source** defaults to **Sketch**. The result should list exactly one Reinforcing and one Balancing loop with the paths above.
3. Double-click the Balancing result to highlight its links. Right-click and choose **Select Loop in Canvas** to select and locate the real, currently visible Variables and Connectors.
4. Switch **Source** to **Equations**. The result is empty because there are no equation dependencies. That does not contradict the two loops found in the Sketch.
5. As an experiment, right-click `Response Time → Customer Satisfaction` and change its Polarity from `−` to `+`. Sketch analysis now classifies the former Balancing loop as Reinforcing. The manual **B1** icon does not rename itself. Undo the edit to restore the example.

**Sketch** reads only ordinary Connector topology and declared polarity. **Equations** reads equation dependencies and, in quantitative models, dynamic Flow relations. Manual R1/B1 identifiers explain the diagram; they do not generate analysis results. The sources do not fill in one another's links, so different results in a mixed model are a prompt to compare declared structure with computational structure.

There is no need to click Run for this example. Without equations, its value lies in examining structure and assumptions rather than producing numerical output.

### Create your own CLD

1. Use the **Variable** tool and click to place concepts on the canvas. Choose names that participants can discuss in business language rather than starting with abstract abbreviations.
2. Choose Connector, **Connector+**, or **Connector−** from the Connector tool group, then click the source and target in sequence. You can change **Polarity** later from the context menu.
3. Enable **Delay mark** when an influence takes meaningful time to appear. Do not add delays everywhere merely to make the picture look more systemic.
4. Place an L, Reinforcing Loop, or Balancing Loop identifier and double-click it to edit its name. These identifiers support communication; they do not replace analysis.
5. Choose **File → Save** and save the work as `.qds`.

Try explaining every loop to someone unfamiliar with the model. If the explanation requires many assumptions absent from the diagram, clarify the Variables or Connectors. If an influence has no defensible polarity, leave it unmarked. The loop remains visible with unknown polarity instead of receiving an unjustified R/B label.

## Quantitative path: explain dynamic behavior with Stocks and Flows {#quantitative-path}

### The business question: what happens after a sudden sales increase

A business plans production from sales, target inventory, and the inventory gap, then adjusts its workforce through hiring. At month 20, `sales` rises from 100 to 150 per month. Higher sales immediately consume more inventory, but production cannot catch up immediately because it depends on workforce, and workforce adjustment takes time.

The useful result is not only the eventual inventory level. You also need to see how far inventory falls, how workforce catches up, and whether the adjustment overshoots or oscillates. A quantitative model turns those questions into time paths.

### Why this model needs Stocks, Flows, and Variables

A **Stock** carries history forward. Today's inventory reflects accumulated production and deliveries; today's workforce reflects earlier net hiring. `Inventory` and `Workforce` therefore represent levels that cannot simply reset at each step.

A **Flow** is a rate that changes a Stock. `production` adds to inventory and `sales` removes it; `net hire rate` changes workforce. Their units include per-time, such as `Widget/Month` or `Person/Month`. Flow endpoints define positive material movement, so you do not maintain a separate manual equation for Stock addition and subtraction.

**Variables** express external inputs, goals, and intermediate calculations. Sales and inventory coverage determine target inventory. The inventory gap and adjustment time determine inventory correction, which contributes to target production and hence target workforce. `productivity` connects workforce to production. These explicit links let you inspect how the sales shock travels through both inventory and hiring adjustments.

### Complete your first Run

1. Open `workforce-inventory.qds`.
2. Keep the default inputs and simulation settings, then choose **Simulation → Run**. The toolbar Run name distinguishes results; the default is sufficient for this first pass.
3. Inspect the `Inventory` Chart on the canvas. After the sales step at month 20, inventory initially falls and then recovers as production and hiring adjust, with oscillation and gradual convergence.
4. Choose **Simulation → Graph** and use the Variable selector in Run results to switch to `Workforce`. Observe its delayed adjustment toward the new target.
5. Return to `Inventory` and open **Table** to inspect values at particular times. The table is read-only; you can copy it to a spreadsheet, but editing cells does not change the model.

The curves show the adjustment path implied by the current equations, initial values, time step, and parameters. They are not an automatic forecast of a real company. Different adjustment times, productivity, or target-inventory rules can produce different behavior.

### Check the model before experimenting

Choose **Model → Check Model** and **Model → Units Check**. The first checks equations, references, endpoints, and diagram/equation consistency; the second checks dimensions. No issues from these checks means no problems were found by those tests, not that reality has validated the business assumptions.

Then use the Parameter Panel to change `productivity`, `inventory coverage`, `time to correct inventory`, or `time to adjust workforce`. Run again with a different Run name and compare the adjustment paths, not just the endpoints. See [Parameters and interaction](parameters.md) and [Runs and results](runs.md).

### Create your own quantitative model

1. Write one sentence describing the behavior to explain, such as “how inventory recovers after an order step.” This guides the time horizon, observed Variables, and delays you need.
2. Identify levels that carry the past forward and represent them as **Stocks**. Give each a meaningful initial value and unit.
3. Connect Stocks or Clouds with **Flows** representing real processes that increase or decrease those levels. A Cloud is an unlimited source or sink beyond the model boundary, not another Stock.
4. Use **Variables** for external inputs, targets, and intermediate relationships. Double-click an element to edit its name, equation, initial value, unit, and comment. The Stock editor handles the initial value and endpoint-derived net flow; you do not rewrite an integral equation manually.
5. In **Simulation settings → Time Bounds**, check start/stop time, time unit, `TIME STEP`, and `SAVEPER`. Choose Euler or RK4 on the **Integration Method** page. Save spacing controls output samples, not integration accuracy.
6. Run the model and unit checks before simulation. Write down the expected direction of behavior so an unexpected curve becomes a diagnostic clue.

A minimal inventory relationship can be read as “starting from an initial value, accumulate production minus shipments.” In the modeling language:

```text
Inventory = INTEGR(Production - Shipments, 100)
Production = 20
Shipments = 18
```

On the diagram, Production flows into Inventory and Shipments flows out. The endpoints already determine the signs; do not implement the same material transfer again through unrelated manual updates.

## Shared diagram and document tools

### What Connectors and equations each own

A Connector records that the modeler intends one element to influence another. An equation defines how a quantitative model actually computes. In an equation-based model, the two should tell a compatible story, but neither automatically generates the other:

- a Connector unused by the target equation produces a Warning;
- an equation reference without a corresponding Connector produces a Note;
- empty-equation Variables are exempt, so a pure CLD does not receive these consistency warnings merely for being qualitative.

This separation makes discrepancies visible. Decide which side represents the intended business assumption before adding a link or reference just to clear a message.

### Views and Layers: change the presentation, not the model

A **View** stores projections of shared definitions plus its own Charts, Parameter Panels, Comments, and Loop Identifiers. New or duplicate Views can separate a full analysis layout from a management summary while retaining one set of equations.

**Layers** control visibility and locking within the active View and help organize background information, controls, and analysis objects. Hiding a projection changes neither its equation nor its Run.

**Add to View** adds the explicit eligible selection; it does not copy every nearby Connector. Flow display also depends on visible Stock endpoints. **Remove from View** removes only the current projection. **Delete from Model** removes the definition and dependent structure, so check the confirmation scope carefully.

### Work from definitions in the Model panel

Open the Model panel through **View → Panels → Model**. It lists non-empty categories, supports search and locate/edit actions, and creates supported definitions through **New**. Dragging an eligible element into the current View does not duplicate an existing projection.

The panel is especially useful when a definition exists but is absent from the current View, and for maintaining Lookups, Data, Dimensions, and Macros. A tidy View and the existence of a definition are separate concerns.

### Save and exchange work

Save complete work as `.qds`, including the model, layout, Views, Layers, Workspace, and settings. Named Runs are independent `.qdsrun` files and are not embedded in QDS. When moving a model that uses external CSV or similar resources, preserve their relative locations too.

XMILE and compatible MDL support import or interchange; **File → Export XMILE** handles supported quantitative structures. Interchange formats do not necessarily carry every View or extension. Unsupported content receives explicit diagnostics, and these formats are not lossless substitutes for QDS.

## Practical review after modeling

- Is the purpose to discuss mechanisms or calculate behavior, and is that clear to the reader?
- Does every polarity have a local explanation rather than merely producing a desired R/B label?
- Does every Stock genuinely carry history, with meaningful initial values, Flow directions, and units?
- Have you found the business reason behind any diagram/equation mismatch?
- Did you state the expected behavior and choose a time horizon and integration settings that can reveal it?
- Does a second View still use the same definitions, and do external companion files travel with the model?

Continue with [Understand structure and behavior](causal-analysis.md) for qualitative analysis, or [Runs and results](runs.md) for quantitative work.
