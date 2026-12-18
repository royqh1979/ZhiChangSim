# Validation, causal analysis, loops, units, and common errors

## Structured validation

`validate_document` supports `static` and `compile`. Static validation does not load external files. Compile validation follows the formal external-Data/compilation path but does not execute SimulationRunner. Errors and compile failure make `valid=false`; warnings remain visible and do not automatically mean invalid.

Issues contain severity (`note`, `warning`, `error`), stable code, message, and optional element/name/span. Preserve these fields in explanations. Help retrieval and successful save do not replace compile validation or a numerical Run.

## Causes, Uses, and Causal Chain

`analyze_causes` returns a formula-dependency tree in `causes` or `uses` direction. `analyze_causal_chain` returns the shortest directed path between source and target nameKeys. Arrays appear at variable granularity, and macro-expanded references are included. Connector appearance alone is not a computational dependency.

Stock traversal uses dynamic structure rather than initial-value dependencies. Flow-to-Stock edges are added so net flows and their upstream drivers appear. A cycle marker stops only that recursive branch; repeated variables on separate paths remain distinct.

## Loop Analysis

`analyze_loops` returns loop paths, per-link and whole-loop polarity, source/scope, and truncation information. Positive link polarity reinforces a change and negative polarity counteracts it; an even number of negative links is reinforcing, an odd number balancing. Unknown/ambiguous polarity is not forced to R or B.

Formula and Sketch/Connector sources answer different questions. In a mixed model, do not merge their topologies. Automatic analysis does not rewrite manual Loop Identifiers.

## Units Check

`check_units` returns dimensional Issues. Units support products, quotients, powers, and recognized SI/derived units. Flow-to-Stock compatibility is checked per time. Units Check does not silently convert values and does not replace structural validation.

## Common failures and repairs

- `unknown_document`: open/create again; do not guess a handle.
- `unknown_element`: list/get current elements; do not reuse an ID after model changes.
- `stale_cursor`: restart pagination or Help pagination from the current topic/version.
- `cascade_required`: inspect actual cascade scope and proceed only when authorized.
- `file_changed` / `file_exists`: compare and obtain/follow explicit overwrite authorization.
- Unknown symbol or wrong argument count: consult current Help, repair the equation, compile again.
- Singular matrix, invalid random table, solver non-convergence, assertion violation: preserve the failing scenario and repair its cause; never substitute zero.

`workforce-inventory.qds` provides real causal chains and feedback loops; `assertion-checking.qds` provides an intentional assertion-failure scenario.
