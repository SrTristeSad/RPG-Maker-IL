# Art libraries (Alpha)
 
Extract `RPG-Maker-IL-Bibliotecas-de-Arte.zip` before opening the editor. In an open project, choose **Tools > Art Libraries...**, then select either the collection root (nine subfolders) or one library folder with `manifest.json`. Use the library/category selectors and search, choose an image, inspect the preview and destination, and click **Import selected asset**. Import several selected assets, then **Apply imports**. Cancel discards staged changes.

- Tilesets: B–E and A5, depending on the manifest. Replacing an occupied slot asks for confirmation because existing tile IDs and collision properties remain unchanged.
- Character sheets: choose player or existing actor.
- Pictures: adds a new Picture Library ID; iconsets and windowskins can also be activated immediately.
- Static enemies and animations: creates new editable database records. Enemy stats and animation timing are defaults, not a complete encounter.
- Credits: the imported pack's metadata and exact license document bytes are embedded in the project, and can be read via **Project credits** even if the external folder is no longer available. Credits are cumulative (kept after replacing art).

The catalog reads only bounded local manifests and selected PNGs. It does not execute files or download assets. The 9 external libraries aren't bundled with the executable or stored in Git; the project embeds selected resources. JSON stores credits as optional schema-v1 `artCredits` with hexadecimal license bytes. Older projects without this field remain readable. Opening and saving a credited project in an older editor may discard unknown metadata, so use the updated editor.

A project can use the default tileset and up to 16 additional named profiles (each has its own slots). Tile imports target the current map’s profile; see [map-tilesets.md](map-tilesets.md). This does not merge all library pages, convert A1–A4 autotiles, assign passage flags automatically, convert audio, or create custom character-generator parts. All existing project, image, and database budgets remain enforced.

Tests: `asset_library` checks selections, replacement refusal, bounds, credits round-trip, manifest discovery, and invalid paths/files. The Windows desktop build checks Qt compilation; local core header checks do not substitute for a full UI smoke test.
