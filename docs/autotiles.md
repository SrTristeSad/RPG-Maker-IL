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
