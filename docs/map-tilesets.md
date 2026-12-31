# Map tileset profiles

Each map can independently select a named tileset profile; several maps can share a profile. The original project's global sheets and tile properties are the **Default** profile (ID 0), so old projects without profile metadata open unchanged.

## Editor workflow

1. Select a map in the map tree.
2. Open **Tools > Tileset Profiles...**.
3. Create an empty profile or duplicate an existing one (copies its sheets and tile properties). Select it and click **Assign selected profile to current map**, then **Apply changes**.
4. Import tilesheets using **Tools > Import Tileset PNG...** or **Art Libraries...**. These target the selected map's profile, not the default unless assigned. **Tileset Properties...** and the database's tileset-properties dialog edit that profile's collisions/attributes.
5. Select another map. The palette and displayed map switch to its profile.

The editor can rename custom profiles and remove unused ones. The default cannot be deleted or renamed. A used profile must be reassigned before deletion. New and duplicated maps inherit the selected map's profile; deleting a map removes its assignment. Profiles may be shared, so editing a profile affects all maps using it. Changing a map's profile keeps tile IDs, but may change artwork and collisions; the editor asks before reassignment or replacement.

## Runtime and persistence

The runtime loads only the current profile's textures, swapping and freeing the prior textures on map transfer, save load and new game. Movement, forced routes, NPCs, vehicles, spawn validation and save validation use the correct map's tile properties. If the next texture decode fails, old textures remain intact until the error is handled. Default data is still stored in the original schema fields. Optional `tilesetProfiles` contains ID, name, nine PNG sheets as hex and tile-property pairs; `mapTilesets` contains non-default pairs [map ID, profile ID] only. Both are validated on load and save; unknown map/profile IDs, duplicates and excessive budgets are rejected.

Limits: 16 additional profiles, up to 2 MiB PNG per profile, up to 8 MiB total tileset PNG for a project, and the existing 24 MiB serialized project limit. Earlier editors without profile support can lose optional metadata on resave; keep a backup and open with the current version. Only one profile is active at a time per map, not a merged atlas. A1–A4 source conversion and automatic collision assignment remain separate tasks.

Tests cover independent collision flags, shared profiles, non-default library import, round-trip, limits and invalid references, and save-game validation. Windows smoke tests exercise switching maps/profiles and resetting the runtime.
