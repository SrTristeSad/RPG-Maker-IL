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

Regular PNG tilesets can now be imported in Tools > Import Tileset PNG (B–E). Each image uses 48px cells and dimensions up to 768x768. Combined compressed PNG size limit: 2 MiB. Images are embedded in the project as hex strings; old files without the optional field remain readable. Imported IDs occupy 1024–2047 with a fixed 16-column stride per slot. These are internal IDs, not MZ-compatible IDs. Replacing a sheet changes its existing tile appearances. A tab remains placeholder-only; autotiles and runtime texture rendering remain pending.

Rectangular palette selections now preserve PNG source coordinates using a fixed cell table. A pencil stroke stamps the selected block on a lattice anchored at the initial click; the preview and final batch share the same cell values. Stamps are clipped at map edges. Rectangle, ellipse and flood repeat the pattern; flood is anchored at the clicked cell. One stroke is one undo operation. Right-click still picks a single tile from the active layer. Eraser is separate from PNG data. Multi-layer copy/paste and MZ autotile semantics are pending.

Auto mode is now the default. Ordinary placeholder A tiles target ground and clear lower decoration; regular B–E tiles occupy two upper slots, and a third distinct tile displaces the oldest. Eraser clears both upper slots in Auto, while manual mode erases only the selected layer. All four layers are visible at full opacity in Auto. Eyedropper samples the topmost nonzero tile in Auto (not the full MZ multi-layer range copy). Fill uses the lower tile for ground brushes and the visible upper tile for upper brushes. A2 decoration/field mode, autotiles, priority and exact MZ compatibility remain pending. Reference: https://rpgmakerofficial.com/product/MZ_help-en/01_07_01.html

A2 (Ground) PNG import is now available. When loaded, A tab displays 32 floor autotiles instead of placeholder colors. A2 uses dynamic neighbor connectivity in the canvas, including uncommitted stroke previews; the saved project stores base IDs rather than shape variants.

Region tab R contains IDs 0–255; 0 clears a region. Region drawing uses pencil, rectangle, ellipse and fill without touching tiles. Right-click samples the region. Shadow Pen toggles one quarter on click and right-click restores automatic mode on the cell. Shadows render between lower and upper layers. Automatic shadows are currently a heuristic for A3/A4 vertical pairs casting onto A2/A5 ground on their right; exact A2 block exceptions, manual drag and Shift rectangle shadow editing remain pending. Reference: https://rpgmakerofficial.com/product/MZ_help-en/01_07_01.html and 01_07_03.html.

Tools > Tileset Properties opens a per-tile editor for the current palette, with directional passability, star priority, ladder, bush, counter, damage floor and terrain tag 0–7. OK saves the staged changes in project memory, Cancel discards them; normal project save persists them. These are shared tileset properties, not per-cell properties. Map drawing history is separate. The core resolves passage from top to bottom, skipping empty/star tiles, and checks both ends of a step. Actual character movement, rendering above characters, bush transparency, damage, counter event triggering, vehicle flags and full MZ database layout are not yet integrated into the runtime. Defaults are permissive for nonempty tiles until explicitly configured; completely empty cells cannot be entered. Reference: https://rpgmakerofficial.com/product/MZ_help-en/01_08_10.html

Map menu supports New Map, Map Properties, Duplicate Map and Delete Map. Parent links organize the tree; clicking a map switches its independent drawing history. Resize preserves overlap in all six channels and resets only that map's drawing history; shrink prompts confirmation. Deletion is limited to noninitial leaves and confirmed, with no structural undo. Duplicate copies all six channels but no child maps. IDs are monotonic, not reused. Shared tilesets remain project-wide. Events, transfer commands and map-specific tilesets remain pending.


## Navigation and collision visualization
Tileset Properties has a separate Navigation surface selector (legacy tags, dry, shallow, deep, waterfall, no airship landing). Explicit waters are impassable on foot. Navigation follows the same top non-star layer as walking, so a bridge or wall overrides underlying water and star decorations are ignored. The View > Collision and navigation overlay shows committed map data: green walkable, red blocked, cyan B+S boat and ship, blue S ship only, purple X waterfall, A- no landing, gray empty. Red edges indicate blocked foot steps in both directions. During a drawing preview the overlay still shows committed cells, and the overlay does not include dynamic event collisions.
