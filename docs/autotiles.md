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

## A1 animation integration
A1 is imported as a separate 768x576 PNG, using IDs 4160–4175. A tab combines A1 (two rows) and A2 (four rows) when both are loaded. Floor animation uses frame order 0,1,2,1 and waterfall strips use 0,1,2 vertically, on a provisional 250 ms editor timer. Static water decorations do not animate; deep sea and decorations receive an animated sea underlay. Auto layer treats A1 as ground. Identical-ID floor masks and horizontal waterfall connectivity are implemented; exact special cross-kind shore rules, vehicle passage, animation timing parity, and visual verification remain pending. Runtime rendering is still pending. Reference: https://rpgmakerofficial.com/product/MZ_help-en/01_11_01.html

## A3–A5
A3 accepts 768x384 PNG and provides 32 cardinal-connected building tiles. A4 accepts 768x720 PNG and provides 48 tiles in alternating floor-style and wall-style rows. A5 accepts 384x768 PNG with 128 regular tiles. All appear in the A palette, in category order, and route to ground in Auto mode. Existing ID ranges and project fields are preserved. The wall algorithm uses four cardinal neighbors, ignoring diagonals. Tests exercise all source rectangle bounds and representative edge coordinates. Automatic shadows, exact reference-image parity, A2 decorations, passage flags, and runtime rendering remain pending. See official asset standards: https://rpgmakerofficial.com/product/MZ_help-en/01_11_01.html
