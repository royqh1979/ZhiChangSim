# Overview and modeling paths

ZhiChangSim supports two ways to represent a system: **causal loop diagrams (CLDs) for qualitative analysis and systems thinking, and system-dynamics Stock–Flow models for quantitative analysis and simulation.** The right starting point depends on the question you need to answer, not on whether you are comfortable writing equations.

## Start with the question

Some discussions first need a clear account of the mechanisms involved. In a subscription service, more customers may generate more referrals. At the same time, growth may increase service pressure and eventually weaken referrals. A causal loop diagram makes those influence directions, feedback paths, and delays visible so a team can examine the assumptions together. It helps explain what reinforces growth and what counteracts it. A pure CLD has no equations or numerical inputs, so it needs no Run and cannot tell you how many customers there will be or when a response will occur.

Other questions require numbers. After a sudden increase in sales, how far will inventory fall, and how long will hiring and production take to restore it? Influence directions alone cannot answer that. You also need to define how inventory accumulates, how production and hiring change it, and which initial values and units apply. A Stock–Flow model turns those assumptions into computable equations; a Run produces behavior over time that you can inspect and compare.

| Your question | Where to start | What you can learn | What it does not establish |
| --- | --- | --- | --- |
| Which mechanisms reinforce or counteract one another? | A causal loop diagram | Causal assumptions, feedback paths, polarity, and delays | Numerical forecasts, exact timing, or loop strength |
| How will the system behave over time? | A Stock–Flow model | Time series, adjustment and recovery paths, and differences between input scenarios | A guarantee about reality beyond the model assumptions |
| Do you need both mechanism discussion and numerical experiments? | Diagrams and equations in one model | A shared context for checking explanations against behavior | An automatically merged, single causal topology |

Drawing a CLD can clarify an early discussion, but a CLD is also a complete analysis in its own right, not merely a draft for quantitative work. Conversely, a model with well-defined equations does not need a Connector for every reference just to appear complete.

## Two guided paths

### Qualitative: referral growth and service pressure

Open [cld-subscription-service.qds](../../examples/cld-subscription-service.qds) and follow the relationships among existing customers, referrals, new customers, service load, response time, and satisfaction. One feedback path reinforces referral growth; another constrains growth through service pressure. **Model → Loop Analysis** with the **Sketch** source checks these loops and lets you locate their actual elements on the canvas.

This path requires no equations, simulation settings, or Run. See the [CLD walkthrough](modeling.md#qualitative-path) for the complete workflow and interpretation.

### Quantitative: inventory recovery after a sales shock

Open [workforce-inventory.qds](../../examples/workforce-inventory.qds) and observe `Inventory` and `Workforce` after sales increase at month 20. Neither inventory nor workforce can adjust instantly. The system first moves away from its target and then recovers through production and hiring, potentially oscillating along the way.

For a first run, simply open the model and choose **Simulation → Run**. You can then inspect graphs, adjust parameters, compare Runs, or trace equation dependencies. The [Stock–Flow walkthrough](modeling.md#quantitative-path) explains the business problem and expected behavior.

![Stock–Flow editor and model diagram](assets/editor-en.png)

## Capabilities that support both paths

These tools help you edit, check, explain, and preserve a model. They are not additional modeling methodologies.

### Organize definitions and diagrams

- A **QDS document** stores model definitions, equations, Views, Layers, Charts, Parameter Panels, and simulation settings. It is the authoritative editable file. Use **File → Open / Save / Save As** for normal work. XMILE and compatible MDL support interchange or import; they do not replace QDS for complete Workspace persistence.
- **Stocks, Flows, Variables, and Clouds** express quantitative structure. **Connectors** express causal influences, while **Loop Identifiers** name important feedback in a presentation. Connector polarity and Delay are declarations on the diagram; the receiving equation remains authoritative for computation.
- **Views and Layers** provide different presentations of the same definitions. An analysis layout and a management summary can share one set of equations. **Remove from View** removes a projection; **Delete from Model** removes the definition.
- The **Model panel** finds, creates, and edits definitions and adds eligible elements to the current View. It is another way to work with the model, not a second model.

### Check consistency

- **Model → Check Model** checks names, equations, endpoints, arrays, and run readiness, and compares Connectors with equation dependencies. Saving a draft does not prove that it can run.
- **Model → Units Check** checks dimensional consistency, including whether Flow units match Stock units per unit of time. It does not convert values automatically or replace structural validation.
- **Loop Analysis** can read Connectors and declared polarity from the **Sketch**, or equation dependencies and dynamic Flow relations from **Equations**. The sources stay separate. Reinforcing/balancing labels describe link signs; they do not measure loop gain or guarantee overall stability.

Pure CLD work primarily uses Sketch loop analysis and diagram review. Quantitative work also needs equation, unit, and compilation checks. Neither source automatically rewrites manual R1/B1 Loop Identifiers.

### Run, compare, and preserve results

- A **Run** is one historical execution of a quantitative model with particular inputs, settings, and external data. Use **Graph** and **Table** in **Run results** to inspect time series, or keep frequently used plots in Canvas Charts.
- Each named Run is stored separately as `.qdsrun`, outside the `.qds`. After reopening a model, use **Simulation → Manage Runs** to discover and explicitly load results. Unloading a result and deleting its file are different operations.
- **Compare Parameters** places numeric and Lookup inputs from selected Current Runs side by side. It answers which inputs produced the experiments; it does not impose a baseline or calculate complete model/time-series differences.
- **Apply Model Parameters from Run** copies matching inputs back to the current model for further work. It neither reruns the experiment nor makes an Outdated Run current.

### Explore inputs and interventions

- **Model Parameters** identify inputs intended for adjustment and analysis. Numeric parameters can be literal Variables, numeric Stock initial values, or constant Flows. An independent Lookup can be a categorical parameter with named alternatives.
- A **Parameter Panel** and element controls provide Sliders and Lookup selectors. They reference eligible parameters; they do not turn arbitrary Variables into parameters.
- **Live simulation** recalculates the whole trajectory from the initial time after an input changes. It is useful for exploring direction, magnitude, nonlinearity, and thresholds. **Take snapshot** preserves the current Live result as a named Run.
- **Interactive simulation** gives you explicit Forward/Backward control and lets you change scalar current values at chosen execution points. Interventions belong to the session and do not rewrite equations or parameters in QDS.

### Explain structure and behavior

- **Causes Tree** and **Uses Tree** expand upstream and downstream equation dependencies. Adjust depth, locate elements, copy the graph, or save a PNG.
- **Causal Chain** lists directed dependency paths between a source and target when a full tree would obscure the route you need to explain.
- **Causes Strip** places a result and its direct causes on synchronized time axes. It shows numerical histories, complementing the topology shown by a causal tree.
- These tools explain relationships inside the model. They do not estimate statistical causal effects from observations. Pure CLD analysis starts instead from Connectors and their declared polarity.

### Analyze uncertainty and bounded changes

- **Monte Carlo** samples uncertain inputs and provides final-value statistics, histograms, box plots, time bands, and Cases. The sample count is the total number of Cases; no additional baseline Case is executed.
- **Sensitivity** compares lower/upper numeric perturbations and named Lookup scenarios. Five metrics are available from the same Runs, so changing the displayed metric does not rerun the experiment.
- Monte Carlo addresses output distributions; Sensitivity addresses the effects of bounded input changes. Neither is an optimizer, and neither automatically learns correlations among parameters.

### Work with data and advanced constructs

- A **Lookup** represents a nonlinear relationship and can hold named alternatives such as Base and High. An independent Lookup has no output series of its own; inspect the Variable or Flow that calls it.
- **Data** supports stored samples, per-Run derived series, and CSV/TAB/TXT/DAT external inputs. Missing `:NA:` is not zero, and all Cases in one analysis share an external-input snapshot.
- **Arrays** and Dimensions express repeated relationships across regions, products, or batches, including element-wise equations, broadcasting, subscripts, reductions, allocation, ordering, and batched matrices. Element-wise GUI presentation is currently limited; the first displayed value is not the whole result.
- **Macros** encapsulate reusable equations, and **Assertions** declare element boundaries and conditional business constraints. Delays, smoothing, queues, conveyors, financial functions, and algebraic solvers have their own state and placement rules. Consult the [Modeling Language Reference](modeling-reference.md) before using them.

### Documentation and automation

**Help → User Guide** (F1) and **Help → Modeling Language Reference** open this local documentation. Select the **AI Application** component during installation to include the separate headless `zhichangsim-ai` application and modeling skill. MCP clients can use them to create, validate, save, and analyze QDS files inside an explicitly authorized workspace. The application never saves implicitly and is not required for ordinary modeling.

## Where to go next

- To discuss mechanisms, feedback, and delays, read the [CLD walkthrough](modeling.md#qualitative-path), then [Loop Analysis](causal-analysis.md#loop-analysis).
- To calculate and explain behavior over time, read the [quantitative walkthrough](modeling.md#quantitative-path), then [Runs and results](runs.md).
- For immediate input exploration or timed interventions, read [Parameters and interaction](parameters.md).
- For input uncertainty or parameter effects, read [Uncertainty and sensitivity](experiments.md).
- For a specific formula, data, result-file, or diagnostic problem, use [Troubleshooting](troubleshooting.md).
