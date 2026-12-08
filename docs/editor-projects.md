# Editor project lifecycle

The foundation editor now connects File menu actions to the shared ProjectDocument
API. New Project creates a default 17 x 13 map in memory. Open Project loads
a validated .ilproject. Save and Save As persist the active project. Close
Project and Exit prompt before discarding unsaved changes. A cancelled or failed
save stops the pending close/open/new operation. Failed loads do not replace
the active document. Windows paths use wide strings.

The editor smoke test creates a temporary project, writes a tile and saves,
reopens it, checks the tile and verifies that a failed open preserves the
active document. This is not a graphical interaction test. The current editor
still uses a status panel instead of the MZ map workspace. Project creation
does not yet create an MZ-style directory tree; one .ilproject file holds one
map. F12 still starts only the independent blank runtime, not the current map.

Pending: actual map canvas, multi-map projects, undo integration, visual
comparison with MZ, backups, and clean Windows machine validation.
