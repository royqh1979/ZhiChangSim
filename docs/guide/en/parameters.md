# Parameters and interaction

Changing an input can express two different intentions. You might ask how the entire trajectory would differ if productivity had another value from the beginning. Or you might ask what happens if you intervene now, after the sales shock has occurred and inventory is already falling. Model Parameters and Live simulation address the first question; Interactive simulation addresses the second.

Keeping those questions separate prevents run-before inputs from being confused with runtime current values.

## Model Parameters: declare the inputs used in experiments

A Model Parameter is an input you intend to adjust, record, and analyze repeatedly. ZhiChangSim supports three numeric forms:

- a Variable defined by a numeric Literal, such as `productivity = 1`;
- a numeric Stock initial value, such as initial inventory;
- a constant Flow, such as a fixed heating rate.

An independent Lookup can instead be a categorical parameter whose named alternatives, such as Base and High, represent scenarios. An expression containing references or functions is not a Literal parameter even if its current result is constant. Arrays, Data, and other objects do not become parameters merely because you want to adjust them.

Declare parameters in **Simulation settings → Model Parameters** or the Definition Editor, then review minimum, maximum, and step. The range supplies Slider and Sensitivity bounds. It is not a general clamp on simulation output and does not constrain every other value an equation can produce.

Removing a parameter role can invalidate existing Parameter Panel members and experiment rows. Recheck those configurations after changing a role rather than relying only on whether a Slider still appears.

### Parameter changes versus definition changes

Changing only a parameter value or current Lookup choice leaves the model definition unchanged. Existing Runs remain Current, and the execution Plan can be reused. Each Run stores its own inputs, so experiments under one definition can be compared directly.

Changing structure, an equation, a non-parameter Literal, or a parameter role is a definition change and makes old Runs Outdated. This distinction provides a better basis for comparison than filenames or execution time.

## Parameter Panels: keep frequently used inputs in a View

Create a **Parameter Panel** from the drawing toolbar and select the numeric and Lookup parameters to display in Panel Settings. Numeric rows show name, current value, and a compact Slider; Lookup rows show a ComboBox of alternatives. Placing inputs beside relevant Charts makes an experiment easier to follow.

Element controls and multiple panels observe the same values, so edits stay synchronized. A panel references eligible Model Parameters; it does not turn an ordinary Variable into one. Panels have no scrolling layout, so resize or split a panel when it has too many members.

![Live simulation with parameter controls](assets/live-en.png)

## Live simulation: change an input and recalculate the whole trajectory

Live is useful for exploring the direction, magnitude, nonlinearity, and thresholds of parameter effects. Each recalculation starts from the initial time with the latest inputs; it does not append a new segment to the previous endpoint.

### Explore adjustment mechanisms in Workforce–Inventory

Open [workforce-inventory.qds](../../examples/workforce-inventory.qds) and retain a default Run for comparison.

1. Choose **Simulation → Live simulation**. The model remains locked against structural and equation edits for the session.
2. Change `time to adjust workforce` in the Parameter Panel and observe how response speed and oscillation change for `Inventory` and `Workforce`.
3. Adjust `productivity` or `inventory coverage` to compare faster workforce adjustment with a different productivity assumption or inventory target.
4. Overlay the temporary Live curve with the default named Run. Each new Live result replaces the previous temporary curve; named Runs remain unchanged.
5. When a result is worth keeping, choose **Take snapshot** before changing inputs again. The Snapshot becomes a named Run containing that input and result history.

Live uses a latest-input-wins policy. Rapid adjustments need not produce a result for every intermediate value, but the final calculation uses the latest values. External files are loaded when the session starts and shared by its recalculations. Random functions use the session seed policy so changing noise does not obscure the parameter effect.

**Cancel** ends the Live session and any in-flight calculation. Snapshots remain available, while the temporary Live curve disappears when the session closes. For a smaller exercise covering all three numeric parameter forms, open [teacup.qds](../../examples/teacup.qds) and adjust characteristic time, room temperature, initial temperature, and heating rate.

### Interpret Live results

A Live curve represents complete behavior under one input assumption. The dragging gesture itself is not a period of simulated time. A fixed session seed helps isolate parameter effects in stochastic models, but one Snapshot is not a distribution; use Monte Carlo for probabilistic conclusions.

## Interactive simulation: change current state at a chosen execution point

Interactive simulation supports timed interventions and branching experiments. Starting a session initializes the model without advancing it. You control time through the step toolbar and can go back to try another branch.

### Intervene during the Workforce–Inventory response

1. Open [workforce-inventory.qds](../../examples/workforce-inventory.qds) and choose **Simulation → Interactive simulation**.
2. The canvas displays current values for all dimensionless Stocks, Variables, and Flows. Use **Forward** to advance by actual integration steps or **Forward to End** to execute the remaining steps.
3. At a point of interest, select one scalar and click its current value to enter a finite number. The **Results** tab in Run results provides the same editing channel in tabular form.
4. By default, a manual Variable or Flow value lasts for the current actual step; formula evaluation resumes after the next Forward. A Stock continues integrating from its manually set state without rerunning its initial equation.
5. Use the pin action **Hold** to keep a scalar at its current value across successive steps. **Unhold** restores normal formula rules on the next Forward. You can enter a new value while Held, and subsequent steps use that updated value.
6. Use **Backward** to reconstruct an earlier computational state and try another intervention. This uses checkpoints and the edit log; it is neither document undo nor moving a cursor over an old curve.
7. Review Set, Hold, and Unhold actions in **Edit history**. At the final time, choose **Take snapshot** to preserve the current branch and its log.

![Interactive trajectory intervention](assets/interactive-en.png)

### Branch and Snapshot boundaries

Backward truncates output, intervention-log entries, and checkpoints after the target, creating a new branch on subsequent execution. There is no independent redo timeline for the discarded future. Preserve a branch with a final-time Snapshot before rewinding if you need it later.

Interventions change only session state. They do not write Document definitions, Model Parameters, or QDS. An active session blocks structural/equation editing and cannot run concurrently with Live, an ordinary Run, Sensitivity, or Monte Carlo.

An Interactive Snapshot is an immutable result with an inspectable edit log, not a save file containing resumable internal checkpoints. It supports comparison and analysis, not continued stepping or guaranteed session replay.

## Choose the right approach

| Your question | Approach | How the result is retained |
| --- | --- | --- |
| Execute explicit inputs from the initial conditions | Ordinary Run | A named Run is created |
| Adjust inputs and compare complete trajectories immediately | Live simulation | Take snapshots of interesting results |
| Change a scalar temporarily at a chosen execution point | Interactive simulation | Take a Snapshot at the final time |
| Compare the inputs used by several experiments | Compare Parameters | Uses existing Current Runs |
| Restore an experiment's inputs as current inputs | Apply Model Parameters from Run | Changes current parameters; run explicitly afterward |

For systematic experiments across many inputs or uncertain distributions, continue with [Uncertainty and sensitivity](experiments.md).
