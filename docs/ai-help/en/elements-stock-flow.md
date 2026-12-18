# Stocks, Flows, Variables, and Clouds

## Stock

A Stock is an accumulated level. Its `initialEquation` establishes the starting value and its ordinary equation represents accumulation, normally `INTEG(net rate, initial)`. In a graphical Stock–Flow model, connected Flow endpoints determine inflow minus outflow. Prefer a Stock for inventory, population, cash, or another conserved level.

A numeric Stock initial value may be declared a Model Parameter. The Stock initial-value expression is not part of dynamic Causes/Uses traversal; the analysis adds Flow-to-Stock dynamic causal edges instead.

## Flow

A Flow has a rate equation and `flowEndpoints` (`from` and `to`). Endpoint direction determines its contribution to each Stock. A Flow between Stocks transfers material; do not model the same transfer as an independent additive equation on both Stocks. A constant numeric Flow can be a Model Parameter.

Flow units must be compatible with Stock units divided by time. The sign of the current computed rate does not redraw endpoint direction. A negative allowed boundary can display a bidirectional flow annotation, but the endpoints still define the positive direction.

## Variable

A Variable has an ordinary `equation`, optional `dimensions`, and optional `elementEquations`. Use it for algebraic relationships, rates not represented as material Flows, and calls to Lookup/Data/functions. A scalar numeric literal Variable can be a Model Parameter; an expression containing a reference or function is not a literal even if its value is currently constant.

## Cloud

A Cloud is an unlimited material source or sink at a Flow endpoint. It has no equation result series and is not a Stock. Create or reuse a Cloud when material crosses the model boundary. Do not request a Cloud output series.

## Minimal pattern

```text
Stock Inventory = INTEGR(Production - Shipments, 100)
Flow Production = 20
Flow Shipments = 18
```

In the graphical model, connect Production from a Cloud/source to Inventory and Shipments from Inventory to a Cloud/sink. Formula and graphical definitions must remain consistent. Compile validation is the authority for legal endpoint and equation combinations.

See `teacup.qds` for cooling/heating and `workforce-inventory.qds` for coupled Stock/Flow feedback.
