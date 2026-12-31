# Project format (foundation, version 1)

The `.ilproject` file is a UTF-8 JSON document containing one initial map.
It stores format identifier `rpg-maker-il`, schema version, title, width,
height, tile size (48), and four arrays of unsigned 32-bit tile IDs.
Each layer contains width × height elements in row-major order. Tile zero
is empty. The document currently has an 8 MiB limit and 4096-byte title limit.
Example:

```json
{"format":"rpg-maker-il","version":1,"title":"Demo","width":1,"height":1,"tileSize":48,"layers":[[0],[0],[0],[0]]}
```

The core validates version, dimensions, layer lengths, numeric ranges and
nesting depth before returning a document. Saves first serialize and write
a temporary file in a unique directory on the destination filesystem, then
rename it over the destination. No explicit deletion of the old file is
performed before replacement. This is not a power-loss durability guarantee,
and concurrent project writers are not supported.

This format is provisional and not compatible with RPG Maker MZ project files.
Multiple maps, resources, regions, shadows, events and database records will
be added in later stages. No editor menu is connected to this API yet.
nlohmann-json is used for JSON parsing, through CMake/vcpkg.

Optional `tilesets` contains four hex-encoded PNG byte strings for tabs B–E. Missing field means four empty slots. Core checks PNG signature, IHDR and dimensions, and Qt checks actual decoding. Combined PNG size is limited to 2 MiB. The internal ID layout is described in map-workspace.md.

The optional `a2Tileset` field is a hex-encoded 768 x 576 PNG. It shares the same combined 2 MiB PNG budget. Existing B–E arrays still have four entries; missing A2 means no A2 sheet. Older editors may ignore and drop the A2 field on save; do not use an older editor to resave A2 projects.

Optional `a1Tileset` stores a 768x576 PNG in the same embedded format and combined 2 MiB budget. Existing A2 and B–E fields and IDs are unchanged. Older editors may drop unknown sheet fields when saving; use the current editor for these projects.

Optional `a3Tileset`, `a4Tileset`, and `a5Tileset` fields embed PNG data with dimensions 768x384, 768x720 and 384x768 respectively. All sheets still share the provisional 2 MiB compressed budget. Existing fields and tile IDs are preserved; older editors may discard unknown fields on save.

Optional `regions` and `shadows` are row-major arrays of width*height integer entries. Regions are 0–255 (0 unset). Shadows are 0–15 explicit quarter masks, or 16 for automatic. Missing arrays default to unset regions and automatic shadows; older editors may lose these fields when resaving. The four tile arrays remain unchanged.

Optional `tileProperties` is an array of `[tileId, flags]` pairs. Zero IDs, duplicate IDs, unknown bits and star on ground tiles are rejected. Absent records use default flags; zero flags are omitted. Bits 0–3 block down/left/right/up, bit 4 is above-character, bits 5–8 are ladder/bush/counter/damage, bits 9–11 encode navigation (0 legacy, 1 dry, 2 shallow, 3 deep, 4 waterfall, 5 land without airship landing; 6/7 invalid), and bits 12–14 are terrain tag. Old projects without navigation bits keep their prior directional flags; older editor builds reject new navigation bits. Maximum 8192 overrides. Older editors may discard the optional field.

## Multiple maps
The original top-level map remains ID 1. Optional `initialMapName`, `nextMapId` and `maps` hold the root display name, monotonic ID allocator and additional map records (`id`, `parent`, `name`, `width`, `height`, `layers`, `regions`, `shadows`). Parent 0 means root; missing parents and cycles are rejected. Legacy single-map files default to MAP001 and next ID 2. Limits: 128 maps, 262144 total cells, 24 MiB serialized file. All maps share the current tileset sheets and flags. Older editors may discard extra maps; do not resave with them.

Optional `playerStart` is `[mapId,x,y]` (zero-based coordinates); map existence and bounds are validated. Optional `characterPng` embeds a single-character PNG with 3x4 frames, maximum 768x768 pixels and 2 MiB. Both are absent in old projects. The start is checked for passage when testing the game; a map containing the start cannot be deleted or cropped past it.

Optional `events` records contain id, map, x, y, name, trigger (0 action, 1 touch), solid, message and optional transfer `[mapId,x,y]`. Unique IDs and map cells, valid map references and coordinates, and maximum 4096 events are enforced. Map deletion and cropping are blocked if events or transfer destinations would be invalidated. Duplication currently copies map tiles and metadata, not events. Event changes are staged until OK and saved with the project.

Events optionally contain a nonempty `pages` array. Each page stores trigger, solid, switch (0 disabled), variable (0 disabled), minimum and commands. Each command stores kind (0 text, 1 transfer, 2 switch, 3 set variable, 4 add variable), text, index, value and optional target `[mapId,x,y]`. Limit 16 pages per event, 128 commands per page, 65536 commands per project. Legacy events without pages use their original message and transfer. Map deletion checks incoming page-command transfers. Game state is not saved in project files.

Event trigger 2 is Autorun. Optional page `selfSwitch` is 0 (none) or 1–4 (A–D). Command kinds 5–12 are self switch, IF switch, IF variable >=, ELSE, END, wait milliseconds, choices and IF variable equality. Choice text is newline-separated (2–4 choices); index identifies destination variable. Switch values 0/1, local switch indexes 1–4. IF blocks must have matching END and at most one ELSE. Legacy fields retain their existing numeric values.

Trigger 3 selects Parallel. Optional page fields `route` (up to 128 D/L/R/U characters), `routeInterval` (160–60000 ms, default 350), `repeatRoute` (default true), `skipBlocked` (default false) configure autonomous movement. Parallel commands cannot show text, choices or transfer; old pages default to no route. NPC positions and scheduler state are runtime-only.

Optional `commonEvents` contains records `{id,name,commands}` with command syntax identical to page commands. Kind 13 calls a common event by `index`. IDs 1–999, up to 256 definitions and 128 commands each; missing references, cycles and excessive expansion rejected. Legacy projects default to an empty library.

Command kind 14 is a Lua script stored in `text` (1–8192 bytes). It is forbidden in parallel events, including nested common calls. Older builds cannot load the new command kind.

## RPG database foundation
Optional `database` contains `actors`, `classes`, `items` arrays. Stable numeric IDs 1–999 within each table; existing projects without database load empty tables. Actor fields: id, name, nickname, profile, classId, initialLevel, maxLevel; classes have id, name, base and growth arrays of eight parameters (HP, MP, ATK, DEF, MAT, MDF, AGI, LUK); items have id, name, description, icon, price, consumable, scope (0 none, 1 one ally, 2 all allies), recoverHP and recoverMP. Actor class references must exist. Classes use provisional linear growth with bounded integer values. F9 opens the database dialog; staged edits are committed only on OK. Runtime party, inventory, item use, skill learning, parameter curves and additional tables are not yet integrated.

Database extension: optional `skills`, `weapons`, `armors` arrays default empty. Actors optionally store `weaponId` and four `armorIds` (shield, head, body, accessory), default zero. Equipment bonus arrays hold eight signed integers. Skills store id, name, description, icon, mpCost, tpCost, power, scope (0–4) and effect (0–3). Weapons/armors store id, name, description, icon, price, bonus; armor additionally stores slot (0–3). Actor equipment references are validated.

Event pages optionally contain `movement` (0 custom/fixed, 1 random, 2 approach) and `spritePng` (hex-encoded 3x4 PNG). Combined NPC sprite bytes are limited to 2 MiB. Missing fields retain previous route behavior. Sprite dimensions and route mode are validated.

Database adds optional `enemies`, `troops`, `states` arrays. Enemy fields: id,name,parameters,exp,gold,skills (IDs),drops (triples `[kind,id,denominator]`, 0 item/1 weapon/2 armor). Troop fields: id,name,members (quadruples `[enemyId,x,y,hidden]`, coordinates in 816x624 battle space). State fields: id,name,icon,priority,restriction,minTurns,maxTurns,removeAtBattleEnd,rates (eight percentage rates). All references validated. Old projects load empty new tables.

Optional database `system` has startingGold, encountersEnabled, showEnemyHP and 11 terms (Level, HP, MP, TP, Attack, Guard, Skill, Item, Gold, Round, None). Optional `types` holds elements, weapons and armors arrays of `{id,name}`. Skill elementId and equipment typeId are optional, default 0 for none. References validated. Old projects retain previous runtime defaults.

Optional `database.animations` array records `{id,name,png,columns,rows,frames,fps}` with hex PNG. Dimensions must divide by grid; frames 1–columns*rows; FPS 1–60; combined PNG max 4 MiB. Skills optionally reference `animationId` (0 none). All IDs validated.

Command kind 19 is Shop Processing, `value` 0 buy/sell or 1 buy-only, `goods` array of `[kind,id,price]` triples (0 item/1 weapon/2 armor; -1 database price; 0 free; positive custom price). 1–64 unique goods with validated references. Forbidden in parallel events including indirect common calls.

Party commands 20–27: 20 ChangePartyMember (index actor, value 0 remove/1 add); 21 ChangeHP (index actor or 0 all active, signed delta, optional extra 1 permits knockout); 22 ChangeMP (same target, signed delta); 23 RecoverAll (same target); 24 ChangeState (same target, signed state ID); 25 ChangeEquipment (index active actor, value equipment ID or 0 unequip, extra slot 0–4); 26 ChangeWeapon, 27 ChangeArmor (index record, signed quantity -99..99). `extra` optional default 0. Save files optionally contain `reserves` actor records with the same schema as active `actors`; no duplicate actors across lists. Older saves without reserves remain readable.

Command kinds 53–55 are Loop, Break Loop and Repeat Above, respectively. No extra fields are required. Each page and common event must contain balanced, properly nested IF/ELSE/END and Loop/Repeat Above blocks; Break Loop must have an enclosing loop in the same definition. Existing command IDs are unchanged. Older builds cannot load these new command kinds.

Command kinds 56–58: Exit Event Processing (no parameters), Label (`text` name), Jump to Label (`text` target). Case-sensitive names must be unique within a page or common event, 1–64 UTF-8 bytes, not blank, and contain no ASCII control characters. Jumps must resolve within the same definition. Existing command IDs remain stable.

Command kinds 59 (Control Variables) and 60 (IfCompare) use `index` as first/left variable ID and a required `variable` array `[operation,source,operand,upper,last]`. Operations 0–5 are Set/Add/Subtract/Multiply/Divide/Modulo for 59 and Equal/GreaterEqual/LessEqual/Greater/Less/NotEqual for 60. Source 0 constant, 1 variable ID, 2 inclusive random range (`operand` minimum, `upper` maximum; only kind 59). `last` 0 means single variable; otherwise inclusive range end (kind 59 only, at least index). IDs 1–999, constants +/-999999999. Kind 60 requires a matching END and optional ELSE. Older command IDs are unchanged.

Kinds 61 (IfGameData) and 62 (ReadGameData) require `gameData` array `[kind,id,detail,includeEquipped]`, with kinds 0 gold, 1 item count, 2 weapon count, 3 armor count, 4 party size, 5 actor membership, 6 level, 7 HP, 8 MP, 9 TP, 10 state predicate, 11 weapon predicate, 12 armor predicate, 13 effective parameter (detail 0–7), 14 EXP. IDs refer to database records; gold/party size use zero. Detail is zero except predicates 10–12 (record ID) and parameter 13. `includeEquipped` is a boolean valid only for weapon/armor counts. Kind 61 uses the same `variable` comparison array as 60 with constant/variable operand, `last=0`, and requires END. Kind 62 uses `index` as destination variable ID. Existing IDs unchanged.

