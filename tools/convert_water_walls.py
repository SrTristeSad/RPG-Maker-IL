#!/usr/bin/env python3
"""Reproducible optional A1/A3/A4 libraries from user-provided CC0 art.
Requires ImageMagick, not a runtime dependency. Never modifies source libraries.
"""
import argparse
import hashlib
import json
import shutil
import subprocess
import tempfile
from pathlib import Path

from convert_ninja_autotiles import image_command, placements

NINJA = Path("Ninja Adventure - Asset Pack/Backgrounds")
WATER = NINJA / "Tilesets/TilesetWater.png"
RIPPLES = [NINJA / "Animated/Water Ripples/SpriteSheet16x16.png",
           NINJA / "Animated/Water Ripples/SpriteSheetPurple.png"]
FALLS = [NINJA / "Animated/Waterfall" / f"{part}Sheet16x16.png" for part in ("Top", "Middle", "Bottom")]
URBAN = Path("Tilemap/tilemap_packed.png")
CONVERT, IDENTIFY = image_command()


def run(*args):
    subprocess.run([*CONVERT, *map(str, args)], check=True)


def dimensions(path):
    return tuple(map(int, subprocess.check_output([*IDENTIFY, "-format", "%w %h", str(path)], text=True).split()))


class Library:
    def __init__(self, original, output, suffix, name):
        self.original = original
        self.output = output
        self.data = json.loads((original / "manifest.json").read_text(encoding="utf-8"))
        if self.data["license"] != "CC0-1.0":
            raise ValueError("Expected CC0 source library with original license documents")
        output.mkdir()
        shutil.copytree(original / "licencas", output / "licencas")
        self.manifest = {key: self.data[key] for key in ("author", "license", "source_url", "original_archive_sha256")}
        self.manifest.update(library_id=self.data["library_id"]+suffix, name=name, assets=[], sources={})

    def source(self, relative):
        file = self.original / "originais" / relative
        copy = self.output / "originais" / relative
        copy.parent.mkdir(parents=True, exist_ok=True)
        if not copy.exists():
            shutil.copy2(file, copy)
        self.manifest["sources"][relative.as_posix()] = hashlib.sha256(copy.read_bytes()).hexdigest()
        return file

    def file(self, relative):
        dest = self.output / relative
        dest.parent.mkdir(parents=True, exist_ok=True)
        return dest

    def asset(self, path, kind, **metadata):
        dest = self.output / path
        w, h = dimensions(dest)
        self.manifest["assets"].append(dict(path=path, type=kind, width=w, height=h,
                                           bytes=dest.stat().st_size, **metadata))

    def finish(self, readme):
        (self.output / "manifest.json").write_text(json.dumps(self.manifest, indent=2, ensure_ascii=False)+"\n", encoding="utf-8")
        (self.output / "README.md").write_text(readme+"\n", encoding="utf-8")


class Sheet:
    def __init__(self, width, height):
        self.width, self.height = width, height
        self.patches = []
        self.sizes = {}

    def crop(self, path, sx, sy, dx, dy, size=8):
        if path not in self.sizes:
            self.sizes[path] = dimensions(path)
        w, h = self.sizes[path]
        if min(sx, sy, dx, dy)<0 or sx+size>w or sy+size>h or dx+size*3>self.width or dy+size*3>self.height:
            raise ValueError(f"Crop outside source or destination: {path}, {(sx,sy,dx,dy,size)}")
        self.patches.append(["(", str(path), "-crop", f"{size}x{size}+{sx}+{sy}", "+repage",
                     "-filter", "point", "-resize", "300%", ")", "-geometry", f"+{dx}+{dy}",
                     "-compose", "Over", "-composite"])

    def write(self, path):
        # Small batches also stay inside Windows' command-line length limit.
        with tempfile.TemporaryDirectory() as scratch:
            previous = None
            for start in range(0,len(self.patches),12):
                batch = self.patches[start:start+12]
                dest = path if start+len(batch)==len(self.patches) else Path(scratch)/f"sheet-{start}.png"
                cmd = [str(previous)] if previous else ["-size",f"{self.width}x{self.height}","xc:none"]
                for patch in batch:
                    cmd.extend(patch)
                run(*cmd,"-strip","PNG32:"+str(dest))
                previous = dest
        if dimensions(path)!=(self.width,self.height):
            raise ValueError("Generated sheet has the wrong dimensions")


def ninja(collection, output, temp):
    base = collection / "01-ninja-adventure"
    lib = Library(base, output / "01-ninja-adventure-water", "-water", "Ninja Adventure - Águas IL")
    water = lib.source(WATER)
    ripples = [lib.source(path) for path in RIPPLES]
    falls = [lib.source(path) for path in FALLS]
    sheet = Sheet(768, 576)
    patterns = []
    # Real three-frame A1 blocks. Use only flat-water pixels for ripple compositing.
    for k, name, ox, oy, bx, by, ripple, color in [
        (0, "lago-areia", 0, 0, 0, 0, 0, "#71DDEE"),
        (4, "lago-grama", 0, 6, 384, 0, 0, "#71DDEE"),
        (6, "lago-roxo", 13, 6, 384, 144, 1, "#BC84B5")]:
        pond = temp / f"pond-{k}.png"
        run(water, "-crop", f"128x80+{ox*16}+{oy*16}", "+repage", pond)
        frames = [0, 1, 2]
        for frame, original in enumerate(frames):
            wave = temp / f"wave-{ripple}-{original}.png"
            run(ripples[ripple], "-crop", f"16x16+{original*16}+0", "+repage", wave)
            animated = temp / f"pond-{k}-{frame}.png"
            # Exact color mask on the source's flat water, preserving the banks.
            run(pond, "(", "-size", "128x80", "tile:"+str(wave), ")",
                "(", pond, "-alpha", "off", "-fuzz", "0", "-fill", "black", "+opaque", color,
                "-fill", "white", "-opaque", color, ")", "-compose", "Over", "-composite", animated)
            for sx, sy, dx, dy, size in placements(0, 0, 0):
                sheet.crop(animated,sx,sy,bx+frame*96+dx,by+dy,size)
        patterns.append(dict(index=k,tile_id=4160+k,name=name,source=WATER.as_posix(),origin_cell=[ox,oy],
                             ripple=RIPPLES[ripple].as_posix(),original_frames=frames,mask_color=color))
    # Original waterfall strips have one-cell width. Preserve that art for all
    # horizontal states, rather than inventing missing broad waterfall edges.
    for k, name, bx, by, path, source, frames in [
        (5, "cachoeira-topo", 672, 0, FALLS[0], falls[0], [0,2,4]),
        (7, "cachoeira-meio", 672, 144, FALLS[1], falls[1], [0,2,4]),
        (13,"cachoeira-base",672,288,FALLS[2],falls[2],[0,1,2])]:
        for frame, original in enumerate(frames):
            for row in range(2):
                for qx in range(4):
                    sheet.crop(source,original*16+(qx%2)*8,row*8,bx+qx*24,by+frame*48+row*24)
        patterns.append(dict(index=k,tile_id=4160+k,name=name,source=path.as_posix(),original_frames=frames,native_width_cells=1))
    rel = "IL/tilesets-A1/ninja-animated-water.png"
    sheet.write(lib.file(rel))
    lib.asset(rel,"tileset",slot="A1",cell_px=48,patterns=patterns,
              collision_presets=[dict(index=p["index"],kind="waterfall" if p["index"] in (5,7,13) else "shallow")
                                 for p in patterns])
    # Also deliver ALL original animation frames as regular database animations.
    for name, source, path in zip(["ondas-azuis","ondas-roxas","cachoeira-topo","cachoeira-meio","cachoeira-base"],ripples+falls,RIPPLES+FALLS):
        width,height=dimensions(source)
        if height!=16 or width%16:
            raise ValueError("Unexpected animation strip")
        rel=f"IL/animations/{name}.png"
        run(source,"-filter","point","-resize","300%","-strip","PNG32:"+str(lib.file(rel)))
        lib.asset(rel,"animation",columns=width//16,rows=1,frames=width//16,fps_suggested=4,source=path.as_posix())
    lib.finish("""# Ninja Adventure — água e cachoeiras
Importe A1 no perfil do mapa. Três lagos animados e três partes de cachoeira.
A1 usa três quadros: lagos 0,1,2,1; cachoeira 0,1,2. Os quadros originais 0/2/4
são usados para topo/meio, e todos os três para a base. As cinco animações
separadas mantêm TODOS os quadros originais. Não há quadros inventados.
A água usa máscara de cor exata: ondas originais apenas na área líquida.
Cachoeiras têm uma célula de largura; lado a lado repetem as bordas originais.
Monte topo, meio e base manualmente. A passagem/colisões são configuradas no editor.
Bordas largas podem preencher células isoladas; use áreas maiores.
Autores, arquivos originais, licença e hashes estão no pacote.""")


def wall(sheet, src, bx, by, ox, oy):
    # Urban wall atlas: lower tall panel has top trim at +24, interior at
    # +32..47 and bottom trim at +56. The 3 columns have real side treatments.
    for bottom in (0,1):
        for right in (0,1):
            for h in (0,1):
                for v in (0,1):
                    qx=(1 if h else 3) if right else (2 if h else 0)
                    qy=(1 if v else 3) if bottom else (2 if v else 0)
                    sx=(ox+(1 if h else 2 if right else 0))*16+right*8
                    sy=oy*16+((40 if v else 56) if bottom else (32 if v else 24))
                    sheet.crop(src,sx,sy,bx+qx*24,by+qy*24)


def urban(collection, output):
    base=collection/"05-kenney-rpg-urban"
    lib=Library(base,output/"05-kenney-rpg-urban-walls","-walls","Kenney RPG Urban - Paredes IL")
    src=lib.source(URBAN)
    a3,a4=Sheet(768,384),Sheet(768,720)
    walls=[("tijolo-vermelho-moldura",17,0),("tijolo-vermelho-simples",20,0),
           ("tijolo-laranja-moldura",17,4),("tijolo-laranja-simples",20,4)]
    roofs=[("superficie-grama",0,0),("superficie-cinza",8,0),
           ("superficie-bege",0,3),("superficie-lajota-cinza",8,3)]
    a3patterns,a4patterns=[],[]
    for index,((name,ox,oy),(roof,rx,ry)) in enumerate(zip(walls,roofs)):
        bx=index*96
        wall(a3,src,bx,0,ox,oy)
        wall(a4,src,bx,144,ox,oy)
        a3patterns.append(dict(index=index,tile_id=4224+index,name=name,source=URBAN.as_posix(),source_cell=[ox,oy]))
        a4patterns.append(dict(index=8+index,tile_id=4288+8+index,name=name,source=URBAN.as_posix(),paired_roof=index))
        # Urban 3x3 exterior and genuine central hole at (rx+6,ry+1),
        # unlike Ninja's hole at y+2. Preserve all four original inner corners.
        for sx,sy,dx,dy,size in placements(rx,ry,0):
            if dx>=48 and dy<48:
                sy-=16
            a4.crop(src,sx,sy,bx+dx,dy,size)
        a4patterns.append(dict(index=index,tile_id=4288+index,name=roof,source=URBAN.as_posix(),source_cell=[rx,ry],paired_wall=8+index))
    for slot,sheet,patterns in [("A3",a3,a3patterns),("A4",a4,a4patterns)]:
        rel=f"IL/tilesets-{slot}/urban-{slot.lower()}.png"
        sheet.write(lib.file(rel))
        lib.asset(rel,"tileset",slot=slot,cell_px=48,patterns=patterns,
                  collision_presets=[dict(index=p["index"],kind="wall") for p in patterns])
    lib.finish("""# Kenney RPG Urban — paredes e superfícies
A3: quatro estilos de parede automática com bordas e tijolos originais.
A4: quatro superfícies de construção, com os quatro mesmos estilos de parede
em uma segunda linha. Use A3 ou A4 conforme a organização do mapa; podem coexistir.
As paredes usam conexões cardinais; as superfícies possuem cantos internos reais.
Não foram geradas janelas, portas ou elementos desconhecidos.
Arte original, licença e hashes preservados. Configure colisões manualmente.""")


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("collection",type=Path)
    parser.add_argument("output",type=Path)
    args=parser.parse_args()
    collection,output=args.collection.resolve(),args.output.resolve()
    if output.exists() or collection in output.parents:
        raise SystemExit("Choose a new output folder outside the source collection")
    output.mkdir(parents=True)
    try:
        with tempfile.TemporaryDirectory() as tmp:
            ninja(collection,output,Path(tmp))
            urban(collection,output)
        print("Created separate Ninja A1/animations and Kenney A3/A4 libraries.")
    except BaseException:
        shutil.rmtree(output)
        raise


if __name__=="__main__":
    main()
