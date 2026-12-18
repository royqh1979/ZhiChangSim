# Connectors, loops, charts, and Parameter Panels

## Connector

A Connector documents a causal or information dependency between model elements/Flows. `polarity` records positive, negative, or unannotated direction; `delayMark` records a delay annotation. These annotations do not replace the receiving formula and do not themselves compute an effect.

Graph/equation consistency compares Connector endpoints with actual formula dependencies. A Connector absent from the target formula produces a warning; a formula dependency without a Connector produces a lower-severity note. Connector topology is also used by sketch-only causal-loop analysis, but must not be merged silently with a different formula topology in a mixed model.

## Loop Identifier

A Loop Identifier is a named general/reinforcing/balancing annotation with continuous sequence labels such as L1, R1, and B1. It has direction and optional user text. It is not a numerical solver and does not create formula dependencies. Automatic Loop Analysis reports computed loops separately and does not rewrite manual identifiers.

## Chart

A Chart is a View-private persistent visualization object. `chartData` contains its variable `nameKey` binding, title, size, type, and series style. Graph plots time series; Causes Strip compares a result and its direct causes. Charts do not own Runs or result matrices. A missing historical binding must not silently bind to a new same-named element.

Canvas Charts and the analysis-results dialog use the same immutable Runs but independent display selection. Static AI `render_model_image` renders the model View only: Chart objects appear as static frames without Run curves. It does not export result plots or causal-analysis images.

## Parameter Panel

A Parameter Panel is a View-private collection of numeric and Lookup Model Parameter controls. `parameterPanelData.parameterIds` references actual parameter element IDs. Numeric parameters use compact Sliders and categorical Lookup parameters use ComboBoxes. Multiple panels and element controls observe the same model values.

Removing a parameter role can invalidate a panel member; do not keep a nonexistent ID or assume the panel itself makes a Variable a parameter. Layer locking prevents layout editing; the global model lock still permits parameter input where the application contract allows it.

See `lookup-demand.qds` for a mixed numeric/Lookup panel and `workforce-inventory.qds` for Charts, causal annotations, and multiple Views.
