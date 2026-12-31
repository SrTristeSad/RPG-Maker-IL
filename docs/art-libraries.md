# Art libraries (Alpha)
 
Extract `RPG-Maker-IL-Bibliotecas-de-Arte.zip` before opening the editor. In an open project, choose **Tools > Art Libraries...**, then select either the collection root (nine subfolders) or one library folder with `manifest.json`. Use the library/category selectors and search, choose an image, inspect the preview and destination, and click **Import selected asset**. Import several selected assets, then **Apply imports**. Cancel discards staged changes.

- Tilesets: B–E and A1–A5, depending on the manifest. Replacing an occupied slot asks for confirmation because existing tile IDs and collision properties remain unchanged.
- Character sheets: choose player or existing actor.
- Pictures: adds a new Picture Library ID; iconsets and windowskins can also be activated immediately.
- Static enemies and animations: creates new editable database records. Enemy stats and animation timing are defaults, not a complete encounter.
- Credits: the imported pack's metadata and exact license document bytes are embedded in the project, and can be read via **Project credits** even if the external folder is no longer available. Credits are cumulative (kept after replacing art).

The catalog reads only bounded local manifests and selected PNGs. It does not execute files or download assets. The 9 external libraries aren't bundled with the executable or stored in Git; the project embeds selected resources. JSON stores credits as optional schema-v1 `artCredits` with hexadecimal license bytes. Older projects without this field remain readable. Opening and saving a credited project in an older editor may discard unknown metadata, so use the updated editor.

A project can use the default tileset and up to 16 additional named profiles (each has its own slots). Tile imports target the current map’s profile; see [map-tilesets.md](map-tilesets.md). This does not merge all library pages, automatically infer autotile patterns in arbitrary artwork, assign passage flags automatically, convert audio, or create custom character-generator parts. All existing project, image, and database budgets remain enforced.

Tests: `asset_library` checks selections, replacement refusal, bounds, credits round-trip, manifest discovery, and invalid paths/files. The Windows desktop build checks Qt compilation; local core header checks do not substitute for a full UI smoke test.

## Optional Ninja Adventure autotile extension

The separate `RPG-Maker-IL-Autotiles.zip` contains an importable A2 PNG with 13 hand-mapped floor, cloud and static pond/ice patterns. Extract it and open its collection in Art Libraries, or import its A2 PNG manually (manual import will not embed the library credits). The original three atlases, the author's license documents, and a pattern-to-source manifest are included. A1–A4 destinations enforce the same dimensions as direct PNG imports.

To reproduce the adaptation, run `python tools/convert_ninja_autotiles.py path/to/01-ninja-adventure new-output-folder` with ImageMagick installed. The recipe copies actual source quarters at 3x nearest-neighbor, including concave pieces; no generated animation or inferred missing art. Unused slots are transparent; collision/passability remain explicit. Original hand-authored isolated/narrow variants are not all representable by the shared quarter decoder; wide banks may fill single-cell ponds. Use larger areas or the original static B–E variants for those cases. Other source packs need verified layout recipes, and water animation and walls require separate art mapping. Python/ImageMagick are offline tooling only, not editor dependencies.

## Animated water and building extension

Extract the separate water/walls collection. The Ninja library has an A1 sheet with three animated ponds and three waterfall parts; also five conventional animations keeping every original frame (4/4/5/5/3). The existing A1 format uses three frames: water 0,1,2,1; waterfall top/middle select original 0,2,4, bottom uses all three. The ripples use the real source pixels through an exact-color mask; broad waterfall side art is not present, so side-by-side falls repeat the original one-cell strip. Kenney RPG Urban provides four A3 wall patterns and A4 with four upper surfaces plus four corresponding walls. Collision/passage flags are still manual. The editor now omits fully transparent A1–A5 blocks, even when other blocks in that sheet are occupied; stored tile IDs are not renumbered. Real converted PNG fixtures and byte-preserving credits are exercised by the desktop test.

Reproduce using `python tools/convert_water_walls.py path/to/extracted/base-collection new-output-folder` with ImageMagick. The code uses small composite batches for Windows command-line limits. Source artwork and license documents remain in separate original libraries; the small test fixture is not installed with the application.

## Configured collision presets
The updated A1–A4 collection includes optional `collision_presets` arrays in each tileset manifest: entries have a unique zero-based `index` (same fixed slot index as the tile ID) and `kind` (ground, wall, shallow, deep, waterfall, no_landing). Import via the recommended settings checkbox. It defaults to checked only for an empty slot with no existing override; replacing configured settings requires explicit confirmation. Only the current tileset profile is changed. Presets preserve terrain tags and other attributes, but set directional passage, navigation and clear star. The initial recipe assumes ponds are shallow, ice and normal A2 terrains walkable, A3/A4 construction surfaces blocked, and leaves cloud undefined. These are editable game design defaults, not properties of the source artwork. Older libraries lacking the field remain supported.
