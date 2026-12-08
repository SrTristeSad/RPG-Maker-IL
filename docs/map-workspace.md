# First graphical map workspace

The Qt workspace follows the basic MZ layout: tile palette above map list on the left,
map view to the right, tool actions on top. Original placeholder color tiles are
provided under tabs A–E, not real MZ tilesets. B's first tile is transparent (ID 0).
Pencil drag uses Bresenham interpolation and submits one history command at release;
rectangle and flood use the shared map-edit core. Manual layer selection, zoom,
undo/redo and save/load are connected. Nonselected layers are faded in the canvas.
The editor smoke test exercises map edits, undo/redo and persistence via actual actions.

No claim of visual or feature parity yet. Auto layer, real tileset rendering/import,
autotiles, region/shadow pen, ellipse, event mode, multiple maps and eyedropper are
pending. Dirty state is conservative after undo. The Windows GUI is not yet validated.
