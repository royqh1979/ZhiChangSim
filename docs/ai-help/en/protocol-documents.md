# Documents, editing, views, and identifiers

Use the MCP tools, not direct ZIP/XML edits. A document handle is an opaque `documentId`; element, View, and Layer IDs are also opaque strings. `nameKey` is the stable Core reference used by formulas and analysis tools, while `displayName` is user-visible text. Never invent or increment an ID.

## Lifecycle

1. `create_document` creates an unsaved in-memory document with a default View/Layer.
2. `open_document` opens a `.qds` inside the authorized workspace.
3. `describe_document` returns settings, Views/Layers, workspace, macros, assertions, and dimensions without the full element list.
4. `list_elements` and `get_element` inspect definitions. A list item is only a summary; read the complete element before replacing it.
5. `validate_document` with `mode: "compile"` checks the actual compilation path. Save and Run are separate operations.
6. `save_document` explicitly writes QDS and returns `dirty=false`. `close_document` rejects unsaved changes unless `discardChanges=true` was explicitly authorized.

The service never saves implicitly. `sourceToken` represents the last opened/saved disk content. `file_changed` and `file_exists` require an explicit overwrite decision; do not bypass workspace or conflict checks.

## Atomic edits

`edit_document` performs exactly one change. `put_element` is complete object replacement, not a merge patch. Omitting a required field is invalid and must not mean "retain the old value." Create without `elementId`; to update, call `get_element`, modify the complete snapshot, and write it back. Do not attach projections to an existing-element replacement to rearrange its views implicitly.

Other changes include `remove_element`, `put_projection`, `remove_projection`, `set_simulation_settings`, `set_monte_carlo_settings`, `set_workspace`, `set_noise_seed`, `define_dimension`, macro changes, and assertion changes. Failed edits leave the Document, dirty state, and revisions unchanged. A no-op returns `changed=false`.

## Views and projections

A model definition is shared across Views. An `ElementViewSnapshot` projection controls position, Layer, route, font, and visibility in one View. Moving or hiding a projection does not change equations. Use `put_projection` and `remove_projection` for layout changes. Removing a projection can require explicit cascade authorization if it would remove the underlying definition.

The first AI protocol does not create/delete Views or Layers. Preserve existing View/Layer/Workspace content not covered by a requested edit. AI history is not an undo/redo session and has no separate revision token. Pagination cursors become stale after edits; list again rather than reusing them.

## Verification

Help success only means text was retrieved. After editing, compile-validate and, when numerical behavior matters, run the model and inspect actual results. Warnings must be explained rather than hidden by deleting a legitimate scenario.
