# Converted art fixtures

Only the small adapted A1/A2/A3/A4 sheets, five animation strips, manifests and exact
license documents are encoded in converted_art.json for automated PNG decoding,
import, collision presets and project round-trip testing. These are not included in the editor or
runtime installer.

- Ninja Adventure — Pixel-boy and AAA: https://pixel-boy.itch.io/ninja-adventure-asset-pack
- Kenney RPG Urban Kit — Kenney: https://www.kenney.nl/

Both source packs are CC0-1.0. The base64 fixture preserves each original license
document byte-for-byte; the standalone art library includes the original source
PNGs and full manifest with provenance as well. Convert the organized user
libraries with tools/convert_water_walls.py and tools/convert_ninja_autotiles.py to regenerate.
