# First graphical map workspace

The Qt workspace follows the basic MZ layout: tile palette above map list on the left,
map view to the right, tool actions on top. Original placeholder color tiles are
provided under tabs A–E, not real MZ tilesets. B's first tile is transparent (ID 0).
Pencil drag uses Bresenham interpolation and submits one history command at release;
rectangle, ellipse and flood use the shared map-edit core. Right-click samples the active layer and selects the corresponding palette tile if present; Escape cancels an uncommitted stroke. Manual layer selection, zoom,
undo/redo and save/load are connected. Nonselected layers are faded in the canvas.
The editor smoke test exercises map edits, undo/redo and persistence via actual actions.

No claim of visual or feature parity yet. Auto layer, real tileset rendering/import,
autotiles, region/shadow pen, event mode, multiple maps and multi-tile selection are
pending. Dirty state is conservative after undo. The Windows GUI is not yet validated.
