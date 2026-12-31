#!/usr/bin/env python3
"""Offline pixel-preserving Ninja Adventure -> IL A2 adaptation.
Requires ImageMagick (magick or convert/identify). No engine/runtime dependency.
Input: the extracted 01-ninja-adventure library, with its original art and licenses.
Output: a separate importable library (never modifies the input)."""
import argparse
import hashlib
import json
import shutil
import subprocess
from pathlib import Path

ROOT = Path("Ninja Adventure - Asset Pack/Backgrounds/Tilesets")
# Each origin is in native 16 px cells. All these patterns have a 3x3 exterior
# and a 2x2 interior hole centered at (origin_x+6, origin_y+2).
FLOORS = [
    ("sand-orange", "TilesetFloor.png", 0, 0),
    ("sand-pink", "TilesetFloor.png", 11, 0),
    ("path-light-grass", "TilesetFloor.png", 0, 7),
    ("path-dark-grass", "TilesetFloor.png", 11, 7),
    ("snow", "TilesetFloor.png", 0, 14),
    ("earth-stone", "TilesetFloor.png", 11, 14),
    ("ice-snow", "TilesetFloor.png", 0, 21),
    ("warm-snow-border", "TilesetFloor.png", 11, 21),
    ("cloud", "TilesetFloorB.png", 0, 0),
    ("pond-sand", "TilesetWater.png", 0, 0),
    ("frozen-pond", "TilesetWater.png", 13, 0),
    ("pond-grass", "TilesetWater.png", 0, 6),
    ("purple-pond", "TilesetWater.png", 13, 6),
]


def placements(ox, oy, index):
    """Each tuple is (source x/y, output x/y, native crop width/height).
    Exact inverse of core/autotile.cpp's floorQuarters selection.
    No rotations, interpolation, or synthetic corner art."""
    bx, by = (index % 8) * 96, (index // 8) * 144
    # Representative tile (unused by the runtime quarter decoder).
    yield (ox + 1) * 16, (oy + 1) * 16, bx, by, 16
    for bottom in (0, 1):
        for right in (0, 1):
            outer_x, outer_y = 3 if right else 0, 5 if bottom else 2
            inner_x, inner_y = 1 if right else 2, 3 if bottom else 4
            side_x, side_y = 2 if right else 0, 2 if bottom else 0
            parts = [
                (1, 1, inner_x, inner_y),             # fully connected
                (1, side_y, inner_x, outer_y),        # horizontal edge
                (side_x, 1, outer_x, inner_y),        # vertical edge
                (side_x, side_y, outer_x, outer_y),   # convex
                (5 if right else 6, 1 if bottom else 2, 2 + right, bottom),
            ]                                         # real concave
            for sx, sy, dx, dy in parts:
                yield (ox + sx)*16 + right*8, (oy + sy)*16 + bottom*8, bx + dx*24, by + dy*24, 8


def image_command():
    magick = shutil.which("magick")
    if magick:
        return [magick], [magick, "identify"]
    convert, identify = shutil.which("convert"), shutil.which("identify")
    if not convert or not identify:
        raise SystemExit("ImageMagick is required.")
    return [convert], [identify]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("library", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    lib, output = args.library.resolve(), args.output.resolve()
    if output.exists() or lib in output.parents:
        raise SystemExit("Choose a new output folder outside the original library.")
    manifest = json.loads((lib / "manifest.json").read_text(encoding="utf-8"))
    if manifest["library_id"] != "01-ninja-adventure" or manifest["license"] != "CC0-1.0":
        raise SystemExit("Expected the organized CC0 Ninja Adventure library.")
    convert, identify = image_command()
    rel = Path("IL/tilesets-A2/ninja-terrain.png")
    output.mkdir(parents=True)
    try:
        (output / rel).parent.mkdir(parents=True)
        shutil.copytree(lib / "licencas", output / "licencas")
        cmd = [*convert, "-size", "768x576", "xc:none"]
        sources = {}
        records = []
        for index, (name, file, ox, oy) in enumerate(FLOORS):
            src = lib / "originais" / ROOT / file
            if file not in sources:
                width, height = map(int, subprocess.check_output(
                    [*identify, "-format", "%w %h", str(src)], text=True).split())
                dest = output / "originais" / ROOT / file
                dest.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(src, dest)
                sources[file] = (width, height, hashlib.sha256(src.read_bytes()).hexdigest())
            width, height, sha = sources[file]
            for sx, sy, dx, dy, size in placements(ox, oy, index):
                if not (0 <= sx <= width-size and 0 <= sy <= height-size):
                    raise ValueError(f"Source crop outside {file}: {sx},{sy},{size}")
                cmd.extend(["(", str(src), "-crop", f"{size}x{size}+{sx}+{sy}",
                            "+repage", "-filter", "point", "-resize", "300%", ")",
                            "-geometry", f"+{dx}+{dy}", "-compose", "Over", "-composite"])
            records.append({"index": index, "tile_id": 4096 + index, "name": name,
                            "source": (ROOT / file).as_posix(),
                            "source_sha256": sha, "origin_cell": [ox, oy]})
        cmd.extend(["-strip", "PNG32:" + str(output / rel)])
        subprocess.run(cmd, check=True)
        assert subprocess.check_output([*identify, "-format", "%w %h", str(output / rel)], text=True) == "768 576"
        # Distinct catalog ID prevents collisions with the base art library.
        result = {key: manifest[key] for key in ("author", "license", "source_url", "original_archive_sha256")}
        result.update(library_id="01-ninja-adventure-autotiles",
                      name="Ninja Adventure - Autotiles IL",
                      assets=[{"path": rel.as_posix(), "type": "tileset", "slot": "A2",
                               "width": 768, "height": 576, "bytes": (output / rel).stat().st_size,
                               "cell_px": 48, "patterns": records,
                               "collision_presets": [{"index": i, "kind": "shallow" if i in (9,11,12) else "ground"}
                                                     for i in range(13) if i != 8]}])
        (output / "manifest.json").write_text(json.dumps(result, indent=2, ensure_ascii=False)+"\n", encoding="utf-8")
        (output / "README.md").write_text(
            "# Ninja Adventure — Autotiles IL\n\n"
            "Biblioteca complementar: importe o PNG A2 no perfil do mapa. "
            "13 terrenos com bordas reais, incluídos quatro tipos de lago/gelo estáticos. "
            "Os 19 blocos restantes estão transparentes; não use esses IDs. Os originais têm variantes manuais de 1 célula; neste formato algumas bordas largas podem ocupar toda a célula isolada. "
            "Colisões/veículos precisam ser configurados no editor. "
            "A arte original e os textos das licenças foram preservados.\n\n"
            "Escala 3x nearest-neighbor; sem rotação, redesenho ou animação inventada. "
            "Os IDs e as origens dos padrões constam do manifest.json.\n",
            encoding="utf-8")
        print(f"Created {output}: {len(records)} A2 patterns.")
    except BaseException:
        shutil.rmtree(output)
        raise


if __name__ == "__main__":
    main()
