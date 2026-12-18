# Parameters and interaction

## Model Parameters

Model Parameters identify the inputs intended for interactive adjustment and analysis. Three numeric forms qualify: a literal Variable, a numeric Stock initial value, and a constant Flow. An independent Lookup can instead be a categorical parameter whose named alternatives represent scenarios.

Set the parameter role and range in Simulation Settings or the Definition Editor. The range supplies Slider and sensitivity bounds; it is not a general output clamp. Removing the role can disable existing panel members and experiment rows, so recheck those configurations after a role change.

Only a parameter value or current Lookup choice can change without advancing the model definition revision. Changing structure, an equation, a non-parameter literal, or the parameter role is a definition change even if some compiled state can be reused.

## Parameter Panels

Create one or more Parameter Panels from the drawing toolbar. In Panel Settings, select the numeric and Lookup parameters to display. A numeric row contains name/current value and a compact Slider; a Lookup row presents named alternatives. Panels have no scrolling layout—resize the panel to fit its members.

Element-level controls and all panels observe the same values. A panel does not make an ordinary Variable a parameter; its members must reference eligible definitions.

![Live simulation with parameter controls](assets/live-en.png)

## Live simulation

Live answers: “How does the whole trajectory change when this input is different?”

1. Open [teacup.qds](../../examples/teacup.qds) and run once.
2. Enable **Live simulation**. The model is locked against structural editing while the session is active.
3. Change `Characteristic Time`, `Room Temperature`, the Stock initial temperature, or `Heating Rate`.
4. Observe that the temporary Live curve is recalculated from the initial time, not continued from the current endpoint.
5. Compare it with named Runs selected in the Chart legend.
6. Choose **Take snapshot** before changing inputs if you want to preserve that result.

A Live session reuses the execution Plan when only input values change. External files are loaded when the session starts and are shared by its recalculations. Random functions use the session seed policy so noise does not obscure the parameter effect. Cancel ends the Live session and any in-flight recalculation.

## Interactive simulation

Interactive answers: “What happens if I intervene at this point in the trajectory?”

1. Open [workforce-inventory.qds](../../examples/workforce-inventory.qds).
2. Start **Interactive simulation**.
3. Select a scalar Stock, Variable, or Flow and edit its current value.
4. Use Forward, Forward to End, and Backward to inspect the resulting branch.
5. Use **Hold** to keep the current value across subsequent steps; **Unhold** restores formula evaluation.
6. Review **Edit history** in Run results and save a Snapshot at the endpoint.

![Interactive trajectory intervention](assets/interactive-en.png)

Backward navigation restores a prior computational state through checkpoints and the intervention log. It is not ordinary document undo. Future branches are handled according to the interactive execution rules; a Snapshot preserves the selected branch and its log. Interactive interventions do not rewrite Model Parameters or the QDS definition.

## Choosing snapshots versus ordinary Runs

Take a Snapshot when the current interactive state itself is the experiment you want to retain. Start an ordinary Run when you want a clean execution from model initial conditions with explicit input overrides. Both produce immutable history; neither silently replaces an earlier Run.

Next: [Runs and results](runs.md).
