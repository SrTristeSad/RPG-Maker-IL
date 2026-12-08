# Shared map grid
The foundation includes a C++17 four-layer tile grid shared by editor and runtime.
Coordinates are zero-based, as are layer indices (0–3). Tile ID 0 is empty.
Dimensions are provisionally limited to 1–256, consistent with the current Project validation.
Tile data is stored in a contiguous vector; invalid coordinates throw std::out_of_range
and invalid dimensions throw std::invalid_argument.
There is no renderer, tileset interpretation, autotile support, region/shadow data,
event data, file persistence or visual map editor in this component.
The map_grid test checks empty initialization, layer independence, neighboring tiles,
erasing, coordinate and dimension validation, and a maximum-sized map.
