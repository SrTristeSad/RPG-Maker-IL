# Autotile foundation
The core computes eight-neighbor connectivity for identical tile IDs on a
single map layer. Diagonal links require both adjacent cardinal links,
producing 47 distinct masks. A floor tile is composed of four 24x24 quarters:
interior, convex, concave, horizontal edge or vertical edge, selected from
a standard six-tile (96x144) block. A2 consists of 8x4 such blocks in a
768x576 PNG; internal IDs 4096–4127 are reserved. Source rectangles are
computed dynamically from the current grid, so neighbor edits can change
the appearance without persisting variant IDs.

The map boundary is provisionally treated as disconnected; exact MZ border
behavior and visual source-coordinate parity still require reference
comparison. This component is not yet wired into the Qt palette or SDL
runtime. A2 import, decoration/field modes, Shift overrides, A1 animations,
A3/A4 walls, A5 and autoshadows are pending.
Tests cover all masks, rectangle bounds for all A2 IDs, concave corners,
different tile types and layer isolation.

Reference: https://rpgmakerofficial.com/product/MZ_help-en/01_11_01.html

## Editor integration
Import A2 (Ground) through Tools > Import Tileset PNG. The A tab shows 32 representative floor tiles and uses the shared quadrant algorithm to compose the map from the current or previewed tile stack. Neighbor masks are recalculated during a stroke and after undo/redo. A2 IDs route to the ground layer in Auto mode. The embedded PNG is stored in the optional a2Tileset field; legacy B–E arrays stay unchanged. The previous statement that A2 was not wired to Qt is superseded. Visual parity, field/decorations, A1/A3/A4/A5, Shift and runtime rendering remain pending.
