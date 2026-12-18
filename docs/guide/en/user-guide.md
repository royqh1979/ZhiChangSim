# Overview and features

ZhiChangSim helps you express a system as stocks, flows, variables, and causal relationships; simulate its behavior over time; and examine how inputs and structure explain that behavior. A model is not only a diagram: equations define computation, while Views control how the same definitions are presented.

This overview introduces what the application does. Later chapters explain complete workflows and their limits. The Modeling Language Reference defines exact formula semantics.

## First model

1. Start `ZhiChangSim.exe` and choose **File → Open**.
2. Open [teacup.qds](../../examples/teacup.qds) from the installed examples.
3. Choose **Simulation → Run**. The Chart shows tea temperature changing over time.
4. Enable **Live simulation** and move a parameter Slider. The trajectory is recalculated from the initial time with the new input.
5. Choose **Take snapshot** to preserve the current Live result as an immutable named Run.

Save a complete working document as `.qds`. XMILE and compatible MDL are interchange/import formats; they do not replace QDS for complete layout and Workspace persistence.

![Stock–Flow editor and model diagram](assets/editor-en.png)

## Complete feature guide

| Feature | Purpose and user-visible result | Main entry and important boundary |
| --- | --- | --- |
| Native documents | Save model equations, Views, Layers, visualization objects, settings, and Workspace together. | **File → Open / Save / Save As**. QDS is the authoritative editable document. |
| XMILE and MDL exchange | Open compatible external system-dynamics models or export XMILE for interchange. | **File → Open / Export XMILE**. Unsupported structures are diagnosed rather than silently discarded. |
| Stock–Flow editing | Create Stocks, Flows, Variables, Clouds, and formulas that describe accumulation and material transfer. | Drawing toolbar and Definition Editor. Flow endpoints define positive direction; a Cloud is not a Stock. |
| Causal-loop drawing | Add Connector polarity, delay marks, and named reinforcing/balancing loop identifiers. | Connector and Loop tool groups. Annotations explain structure but do not replace equations. |
| Multiple Views and Layers | Organize several presentations of one model and control visibility, locking, and layout per View. | View tabs and Layer panel. A View is not a model copy; deleting a projection is different from deleting a definition. |
| Model panel | Find actual model definitions, create supported definitions, edit them, and add eligible elements to the current View. | **View → Panels → Model**. Only non-empty categories are shown. |
| Model validation | Diagnose unknown symbols, invalid equations, illegal endpoints, graph/equation inconsistency, and compilation errors. | **Model → Check Model**. Saving a draft does not prove that it can run. |
| Units Check | Check dimensional consistency, including Flow-to-Stock units per time. | **Model → Units Check**. It does not convert values automatically. |
| Model Parameters | Expose a literal Variable, numeric Stock initial value, constant Flow, or independent Lookup choice as an input. | Simulation Settings → Model Parameters or Definition Editor. Only eligible scalar literals and Lookup choices qualify. |
| Element controls and Parameter Panels | Adjust numeric inputs with Sliders and categorical Lookup inputs with ComboBoxes, directly on a View. | Drawing toolbar, element controls, and Parameter Panel Settings. Panels reference parameters; they do not create parameter eligibility. |
| Live simulation | Recompute the complete trajectory after each parameter change and compare the temporary curve with named Runs. | **Simulation → Live simulation**. One analysis session shares external data and a session random-seed policy. |
| Interactive simulation | Step through execution, inspect current scalar values, apply Set/Hold/Unhold interventions, and revisit branches. | **Simulation → Interactive simulation** and the step toolbar. This changes the current trajectory, not the model definition. |
| Snapshots | Preserve the current Live or Interactive result and its inputs as a named immutable Run. | **Take snapshot**. A Snapshot does not overwrite earlier Runs. |
| Named Runs and persistence | Store each Run separately as `.qdsrun`, discover results when reopening a model, and explicitly load them for analysis. | **Simulation → Manage Runs**. Runs are not embedded in QDS; the results directory is configurable. |
| Graphs and data tables | Inspect one or more Runs on a shared time axis and copy read-only numerical results. | **Simulation → Graph / Table**, or create a Canvas Chart. Array element display has specific pagination/UI limits; computation is still complete. |
| Causes Strip | Compare a result with its direct causes on synchronized time axes. | **Simulation → Causes Strip**, or a Causes Strip Canvas Chart. It explains direct drivers, not statistical causality. |
| Compare Parameters | Display Model Parameters from selected Current Runs side by side. | Run results → Compare. There is no artificial baseline or difference column; Outdated Runs do not contribute values. |
| Causes/Uses graphs | Draw upstream and downstream formula dependencies, adjust depth, locate elements, copy the graph, or save PNG. | Select one element, then **Model → Causes Tree / Uses Tree**. Connector appearance alone does not define computation. |
| Causal Chain | Enumerate directed dependency paths between a source and target. | Select at least two elements, then **Model → Causal Chain**. The AI protocol returns the shortest path. |
| Loop Analysis | Enumerate feedback loops, inspect link and overall polarity, and locate a loop on the canvas. | **Model → Loop Analysis**. Equation and Sketch sources are distinct; manual Loop Identifiers are not rewritten. |
| Monte Carlo | Sample uncertain Model Parameters and inspect final-value statistics, histograms, box plots, time bands, and Cases. | **Simulation → Monte Carlo**. Sample count is total Cases; no extra baseline Case is run. |
| Sensitivity | Compare lower/upper numeric parameter perturbations and named Lookup scenarios for one or more targets. | **Simulation → Sensitivity to all**. Results provide five metrics; changing the displayed metric does not rerun Cases. |
| Lookup alternatives | Store named tables in one Lookup and select a Base/High-style scenario without editing the formula. | Definition Editor and Model Parameters. A Lookup itself has no output series. |
| Raw, derived, and external Data | Use stored samples, per-Run derived series, or CSV/TAB/TXT/DAT inputs under explicit NA and interpolation rules. | Data Definition Editor and Data functions. A new analysis reloads external input; Cases in one analysis share it. |
| Arrays and dimensions | Model element-wise equations, broadcasting, subscripts, reductions, allocation, ordering, and batched matrices. | Model panel → Dimensions and array formulas. Ordinary subscripts are one-based; values are logically row-major. |
| Macros | Define reusable statically expanded equations with inputs, locals, defaults, nested calls, and multiple outputs. | Model panel → Macros. Recursive macros are rejected. |
| Assertions | Declare element boundaries and conditional business constraints that can fail a Run when violated. | Definition Editor, Model panel → Assertions, and Assertion Checking. Disabling checking does not delete definitions. |
| State functions and solvers | Use delays, smoothing, queues, conveyors, finance, simultaneous equations, and root finding with explicit state protocols. | Modeling Language Reference. Valid argument count alone does not make placement legal. |
| Offline bilingual Help | Read this guide and the language reference without a network connection and switch documentation language in the browser. | **Help → User Guide** (F1) or **Help → Modeling Language Reference**. The browser choice does not change app language. |
| Headless AI application | Let an MCP client create/edit/validate/save QDS, run analyses, inspect structure, and render static model-View PNG/JPEG. | `zhichangsim-ai --workspace-root <authorized directory>`. It has no traditional UI and never saves implicitly. |

## Choose the right analysis

- Use **Live** when you want immediate, repeatable whole-trajectory feedback while adjusting inputs.
- Use **Interactive** when the question concerns an intervention at a particular execution step.
- Use **Monte Carlo** when inputs are uncertain and the desired result is a distribution, not one “best” trajectory.
- Use **Sensitivity** when you want to compare the effect of bounded parameter changes or named Lookup choices.
- Use **causal analysis** when the question is which model relationships produce or use a variable, before interpreting numerical correlations.

Continue with [Modeling and diagrams](modeling.md), or open [workforce-inventory.qds](../../examples/workforce-inventory.qds) for a complete feedback model.
