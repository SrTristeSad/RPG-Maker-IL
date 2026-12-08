# Map edit operations

MapEdit owns a MapGrid and exposes read-only access. Each call to apply,
rectangle or flood is one undoable operation. A pencil stroke can be submitted
as one batch of TileEdit values. Tile ID zero is an eraser. Edits operate on
explicit zero-based layers; duplicate coordinates use the last value.

Invalid coordinates reject an entire batch before mutation. No-op operations
preserve redo history. A new successful edit invalidates redo. Flood fill is
four-connected, iterative and limited to one layer. Rectangles are inclusive.
The default history limit is 128 commands (configurable from 1 to 1024);
it is a count limit, not a memory budget. A future UI should group drag strokes
and use a byte-budget policy for large edits.

This is the underlying command model, not a graphical map editor. Tileset
selection, automatic layer choice, autotile rules, regions, shadows, ellipse
and persistence are not yet implemented. No MZ asset or source code is used.

TileBrush stores a rectangular 1–16 by 1–16 row-major pattern. Its stamp method clips at right/bottom edges for valid origins, and shape/flood overloads repeat the pattern. The Qt canvas also clips negative stamp origins. Tile zero is an explicit erase. All changes use the existing transactional history.

Automatic layer (-1) edits use the shared automaticPlacement function; each cell is resolved once before the history batch is applied. Mixed manual/auto batches are rejected. The current A placeholder ID range is 1–24; all other nonzero IDs are treated as upper tiles. This provisional classification will be replaced when A1–A5 metadata is implemented.
