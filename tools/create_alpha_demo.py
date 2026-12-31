#!/usr/bin/env python3
"""Build the editable alpha example from the user's converted CC0 art libraries.
Requires Pillow only for adapting the original boat sprite to IL's 3x4 grid.
No network access or external downloads.
"""
import argparse
import io
import json
from pathlib import Path
from PIL import Image

parser = argparse.ArgumentParser()
parser.add_argument("art_libraries", type=Path)
parser.add_argument("autotile_libraries", type=Path)
parser.add_argument("output", type=Path)
args = parser.parse_args()
ninja = args.art_libraries / "01-ninja-adventure"
a2 = args.autotile_libraries / "01-ninja-adventure-autotiles"
water = args.autotile_libraries / "01-ninja-adventure-water"
walls = args.autotile_libraries / "05-kenney-rpg-urban-walls"

credits = []
for folder in (ninja, a2, water, walls):
    m = json.loads((folder / "manifest.json").read_text(encoding="utf-8"))
    assert m["license"] == "CC0-1.0"
    docs = [dict(name=p.name, bytes=p.read_bytes().hex()) for p in sorted((folder / "licencas").iterdir()) if p.is_file()]
    assert docs
    credits.append(dict(id=m["library_id"], name=m["name"], author=m["author"],
                        license=m["license"], sourceUrl=m["source_url"],
                        archiveHash=m["original_archive_sha256"], documents=docs))

def png(folder, relative):
    return (folder / relative).read_bytes().hex()

def tiles(name):
    return png(ninja, "IL/tilesets-B-E/" + name + ".png")

def character(name):
    return png(ninja, "IL/personagens/character--" + name + ".png")

# Native boat faces east. Scale down by nearest-neighbor to fit a 48px cell,
# rotate for the other directions, and repeat the pose in three columns.
def boat():
    source = ninja / "originais/Ninja Adventure - Asset Pack/Backgrounds/Vehicles/Boat.png"
    im = Image.open(source).convert("RGBA")
    im = im.crop(im.getbbox())
    im.thumbnail((45, 45), Image.Resampling.NEAREST)
    sheet = Image.new("RGBA", (144, 192))
    for y, angle in enumerate((270, 180, 0, 90)):
        frame = im.rotate(angle, expand=True)
        for x in range(3):
            sheet.paste(frame, (x * 48 + (48-frame.width)//2, y*48 + (48-frame.height)//2))
    buffer = io.BytesIO()
    sheet.save(buffer, format="PNG")
    return buffer.getvalue().hex()

def b(slot, x, y):
    return 1024 + slot*256 + y*16 + x

def a5tile(x,y):
    return 4352+y*8+x

grass = a5tile(0,12)
path = 4098
lake = 4164
bridge = b(3,13,2)

out_sheets = [tiles("tilesethouse--c00-l00"), tiles("tilesetnature--c00-l00"),
              tiles("tilesetelement--c00-l00"), tiles("interior--tilesetinteriorfloor--c00-l00"),
              png(a2,"IL/tilesets-A2/ninja-terrain.png"),
              png(water,"IL/tilesets-A1/ninja-animated-water.png"), "", "",
              png(ninja,"IL/tilesets-A5/tilesetfloor--c00-l00.png")]
# A2/A1 presets plus manual collision rules for placed objects.
out_flags = {grass:512, path:512, lake:1024|15,4165:2048|15,4167:2048|15,4173:2048|15,bridge:512}
def map_grid(w,h,ground):
    return dict(width=w,height=h,layers=[[ground]*(w*h),[0]*(w*h),[0]*(w*h),[0]*(w*h)])
def set_tile(m,x,y,id,layer=0):
    assert 0<=x<m["width"] and 0<=y<m["height"]
    m["layers"][layer][y*m["width"]+x]=id
def rect(m,x,y,w,h,id,layer=0):
    for yy in range(y,y+h):
        for xx in range(x,x+w):
            set_tile(m,xx,yy,id,layer)
def stamp(m,slot,x,y,sx,sy,w,h,flags=15):
    for yy in range(h):
        for xx in range(w):
            id=b(slot,sx+xx,sy+yy)
            set_tile(m,x+xx,y+yy,id,2)
            out_flags[id]=flags
def flowers(m,points):
    for i,(x,y) in enumerate(points):
        id=b(1,i%3,12)
        set_tile(m,x,y,id,2)
        out_flags[id]=512

village = map_grid(24,17,grass)
rect(village,1,8,23,2,path,1)
rect(village,4,5,13,3,path,1)
for x,y,sx in [(2,2,0),(9,2,4),(16,2,8)]:
    stamp(village,0,x,y,sx,1,4,3)
# Forest border and gardens (2x2 original tree images).
for x,y in [(0,0),(6,0),(13,0),(21,0),(0,11),(4,13),(8,13),(16,13),(21,13)]:
    stamp(village,1,x,y,0,1,2,2)
flowers(village,[(1,6),(3,6),(7,6),(8,6),(19,7),(20,7),(20,11),(14,11),(9,11),(2,12)])
stamp(village,2,11,12,0,1,1,1)
stamp(village,2,12,12,1,1,1,1)

forest=map_grid(28,18,grass)
# River spans map vertically: boat at western bank, bridge further south.
rect(forest,11,0,4,18,lake)
for yy,id in [(0,4165),(1,4167),(2,4173)]:
    set_tile(forest,12,yy,id)
rect(forest,0,8,11,1,path,1)
rect(forest,15,8,13,1,path,1)
rect(forest,8,9,1,6,path,1)
rect(forest,17,9,1,6,path,1)
rect(forest,9,14,2,1,path,1)
rect(forest,15,14,2,1,path,1)
rect(forest,11,14,4,1,bridge,2)
for x,y in [(0,0),(3,1),(6,0),(9,1),(0,4),(4,4),(7,5),(16,0),(20,1),(23,0),(26,2),(19,4),(24,4),(2,10),(5,12),(0,15),(9,16),(16,16),(21,12),(25,13),(24,16)]:
    stamp(forest,1,x,y,2,1,2,2)
# Cave facade from original house sheet; portal is immediately south.
stamp(forest,0,23,5,3,9,3,2)
flowers(forest,[(3,7),(4,7),(7,9),(9,10),(18,7),(21,7),(22,9),(25,9),(19,15)])
# Dungeon uses its own profile with A3/A4 walls and stone floor.
dungeon_floor=a5tile(1,13)
dungeon=map_grid(17,13,dungeon_floor)
dungeon_sheets=[tiles("tilesetdungeon--c00-l00"),"",tiles("tilesetelement--c00-l00"),"","","",
                png(walls,"IL/tilesets-A3/urban-a3.png"),png(walls,"IL/tilesets-A4/urban-a4.png"),
                png(ninja,"IL/tilesets-A5/tilesetinteriorfloor--c00-l00.png")]
dungeon_flags={dungeon_floor:512,4225:15,4289:15,4297:15}
rect(dungeon,0,0,17,1,4289)
rect(dungeon,0,1,17,1,4297)
rect(dungeon,0,2,1,11,4225)
rect(dungeon,16,2,1,11,4225)
rect(dungeon,0,12,17,1,4225)
rect(dungeon,4,3,2,3,4225)
rect(dungeon,11,3,2,3,4225)
rect(dungeon,4,8,2,2,4225)
rect(dungeon,11,8,2,2,4225)
for x,y in [(3,3),(13,3),(3,9),(13,9)]:
    set_tile(dungeon,x,y,b(0,3,3),2);dungeon_flags[b(0,3,3)]=15

# All quest logic is authored in ordinary, editable IL events.
def command(kind, text="", index=1, value=0, **extra):
    return dict(kind=kind,text=text,index=index,value=value,**extra)
def say(text,speaker=""):
    return command(0,text,dialogue=dict(speaker=speaker,portrait=0,position=2,background=0,speed=0,color=0))
def page(commands,solid=True,trigger=0,sprite="",switch=0,self_switch=0):
    p=dict(trigger=trigger,solid=solid,switch=switch,variable=0,minimum=0,selfSwitch=self_switch,commands=commands)
    if sprite: p["spritePng"]=sprite
    return p
events=[]
def event(id,mapid,x,y,name,pages):
    events.append(dict(id=id,map=mapid,x=x,y=y,name=name,trigger=0,solid=True,message="",pages=pages))
def portal(id,mapid,x,y,name,target):
    event(id,mapid,x,y,name,[page([command(1,target=target)],False,1)])
guide=character("villager")
event(1,1,5,7,"Guia da vila",[
    page([say("Bem-vindo ao Vale das Águas! O guardião levou o cristal da nascente. Traga-o de volta para mim.","Lia"),
          say("Siga a trilha a leste. Há um barco no rio e uma ponte ao sul. Na caverna, fale com o guardião.","Lia"),
          command(17,index=1,value=2),command(2,index=1,value=1)],sprite=guide),
    page([say("O cristal está na caverna. Use o barco ou a ponte e volte quando o encontrar.","Lia"),
          command(61,gameData=[1,2,0,False],variable=[1,0,1,0,0]),
          command(17,index=2,value=-1),command(16,value=100),command(2,index=3,value=1),
          say("Você devolveu o cristal! A nascente está livre. Receba 100 moedas.","Lia"),
          command(9)],sprite=guide,switch=1),
    page([say("Obrigado por salvar a nascente! A aventura do Alfa está concluída.","Lia")],sprite=guide,switch=3)])
event(2,1,11,7,"Mercador",[page([say("Poções, lâminas e armaduras para sua viagem.","Mercador"),
    command(19,goods=[[0,1,-1],[1,2,-1],[2,1,-1]])],sprite=character("villager2"))])
event(3,1,15,7,"Descanso",[page([say("Descanse antes de partir.","Curandeira"),command(23,index=0)],sprite=character("villager3"))])
portal(4,1,23,8,"Trilha da floresta",[2,1,8])
portal(5,2,0,8,"Voltar à vila",[1,22,8])
event(6,2,9,7,"Placa do rio",[page([say("O barco está à direita, junto da margem. Olhe para ele e pressione Enter. Vire para terra e pressione Enter para desembarcar. A ponte fica ao sul.")],False)])
portal(7,2,24,7,"Entrada da caverna",[3,8,10])
portal(8,3,8,11,"Saída da caverna",[2,24,8])
event(9,3,8,4,"Guardião",[page([say("A nascente só será livre quando você provar sua força.","Guardião"),
    command(15,index=1,value=2,extra=1),command(12,index=2,value=1),
    command(17,index=2,value=1),command(2,index=2,value=1),
    say("Você venceu! Leve o cristal à guia da vila.","Guardião"),
    command(8),say("Volte quando estiver preparado.","Guardião"),command(9)],sprite=character("skeleton")),
    page([say("O cristal já está em suas mãos.")],sprite=character("skeleton"),switch=2)])
# One-time chest: useful starting equipment in a side room.
event(10,3,2,6,"Baú de suprimentos",[page([say("Você encontrou uma poção e uma armadura."),
    command(17,index=1,value=1),command(27,index=1,value=1),command(5,index=1,value=1)],False),
    page([say("O baú está vazio.")],False,self_switch=1)])
set_tile(dungeon,2,6,b(2,0,1),2);dungeon_flags[b(2,0,1)]=512

def item(id,name,desc,price,heal,consumable=True,scope=1):
    return dict(id=id,name=name,description=desc,icon=0,price=price,consumable=consumable,scope=scope,recoverHP=heal,recoverMP=0)
hero=character("ninjablue")
db=dict(actors=[dict(id=1,name="Ari",nickname="",profile="Explorador do Vale das Águas",classId=1,initialLevel=1,maxLevel=10,weaponId=1,characterPng=hero)],
    classes=[dict(id=1,name="Explorador",base=[110,20,15,8,12,8,10,8],growth=[15,3,3,2,2,2,2,1],learnings=[[1,1]])],
    items=[item(1,"Poção","Recupera 50 HP.",15,50),item(2,"Cristal da nascente","Objetivo da missão.",0,0,False,0)],
    skills=[dict(id=1,name="Golpe de água",description="Ataque mágico.",icon=0,mpCost=4,tpCost=0,power=14,scope=0,effect=1)],
    weapons=[dict(id=1,name="Lâmina simples",description="Arma inicial.",icon=0,price=20,bonus=[0,0,3,0,0,0,0,0]),
             dict(id=2,name="Lâmina do rio",description="Aumenta o ataque.",icon=0,price=45,bonus=[0,0,8,0,0,0,0,0])],
    armors=[dict(id=1,name="Colete",description="Aumenta a defesa.",icon=0,price=30,slot=2,bonus=[0,0,0,5,0,1,0,0])],
    enemies=[dict(id=1,name="Guardião",parameters=[90,0,12,8,3,6,5,5],exp=20,gold=25,skills=[],drops=[],
                  battleSpritePng=png(ninja,"IL/inimigos/boss--giantracoon--sprite.png"))],
    troops=[dict(id=1,name="Guardião da nascente",members=[[1,408,275,False]])],
    system=dict(startingGold=40,encountersEnabled=False,showEnemyHP=True,terms=["Nv","HP","MP","TP","Ataque","Defesa","Habilidade","Item","Ouro","Turno","Nada"]))


def profile_flags(f):return sorted([k,v] for k,v in f.items())
root=dict(village,format="rpg-maker-il",version=1,title="Vale das Águas - Alpha",tileSize=48,
    initialMapName="Vila da Nascente",nextMapId=4,
    maps=[dict(forest,id=2,parent=1,name="Floresta do Rio"),dict(dungeon,id=3,parent=2,name="Caverna da Nascente")],
    tilesets=out_sheets[:4],a2Tileset=out_sheets[4],a1Tileset=out_sheets[5],a5Tileset=out_sheets[8],
    tileProperties=profile_flags(out_flags),tilesetProfiles=[dict(id=1,name="Masmorra",sheets=dungeon_sheets,properties=profile_flags(dungeon_flags))],
    mapTilesets=[[3,1]],playerStart=[1,5,8],characterPng=hero,events=events,database=db,startingParty=[1],
    vehicles=[dict(kind=0,map=2,x=11,y=8,png=boat(),motionMs=160)],artCredits=credits)
args.output.parent.mkdir(parents=True,exist_ok=True)
args.output.write_text(json.dumps(root,separators=(",",":"),ensure_ascii=False)+"\n",encoding="utf-8")
print("Created", args.output, args.output.stat().st_size, "bytes")
