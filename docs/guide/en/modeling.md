# Modeling and diagrams

## From behavior to structure

Start with the behavior you need to explain, then identify accumulated levels, rates that change them, and information dependencies. A Stock is appropriate when the present value carries history forward: inventory, workforce, cash, temperature, or another accumulated level. A Flow changes a Stock according to endpoint direction. A Variable computes information or an algebraic relationship.

In [workforce-inventory.qds](../../examples/workforce-inventory.qds), sales rise at month 20. Inventory cannot instantly recover because production depends on workforce and hiring takes time. The interesting result is the adjustment path, not just the final equilibrium.

## Create the model

1. Use the Stock tool to create the accumulated level.
2. Drag a Flow from a Stock or Cloud to another Stock or Cloud. Releasing over blank space can create the required Cloud endpoint according to the tool rules.
3. Create Variables for business inputs and intermediate relationships.
4. Double-click a semantic element to edit its name, equation, initial equation, unit, and comment.
5. Use **Model → Check Model** before interpreting a Run.

A minimal accumulation is:

```text
Inventory = INTEGR(Production - Shipments, 100)
Production = 20
Shipments = 18
```

In the diagram, Production flows into Inventory and Shipments flows out. Do not implement the same material transfer twice through both endpoint semantics and unrelated manual Stock updates.

## Names, formulas, and units

Use names that describe the business meaning. `displayName` is shown on the canvas; Core maintains a stable `nameKey` and updates references during rename. Names with spaces or punctuation can require quoted references. Formula diagnostics use character positions, not UTF-8 byte offsets.

Units document dimensional assumptions. A workforce hiring rate can be `Person/Month` while workforce is `Person`. Units Check identifies inconsistencies but never silently multiplies by a conversion factor.

## Connectors and loop annotations

Use a Connector to document that one element informs another. Set positive or negative polarity when the intended causal influence is known, and add a delay mark when useful. The receiving equation remains the computational authority:

- a Connector that is not used by the target formula produces a warning;
- a formula dependency with no corresponding Connector produces a note.

Create manual L/R/B Loop Identifiers to label important feedback in a presentation. Their sequence numbers remain continuous after edits. These labels are separate from automatic Loop Analysis.

## Views and Layers

A View stores projections of shared definitions plus View-private objects such as Charts and Parameter Panels. Use another View for a management summary or analysis layout without copying equations. Layers control visibility and editing within the active View.

**Add to View** adds the explicit selection under the current projection rules; it does not silently expand every nearby Connector. Flow display requires visible Stock endpoints, with documented Cloud exceptions. **Remove from View** removes a projection; **Delete from Model** removes the underlying definition and its dependent structure. Read confirmation dialogs carefully before using the latter.

## Model panel workflow

The Model panel lists non-empty categories. Use its **New** submenu for supported semantic definitions, double-click to locate/edit, and drag eligible elements into the current View. If an element already has a projection there, dragging does not duplicate it. Hidden Layers and missing Flow endpoints follow the same projection rules as the corresponding context-menu commands.

## Practical checks

- Does every Stock have a meaningful initial value and unit?
- Does each Flow direction match the intended positive material movement?
- Are graph/equation warnings understood rather than merely dismissed?
- Does a second View preserve the same numerical model?
- Can you explain the expected behavior before running, so an unexpected result becomes a useful diagnostic?

Next: [Parameters and interaction](parameters.md) and [Causal and model analysis](causal-analysis.md).
