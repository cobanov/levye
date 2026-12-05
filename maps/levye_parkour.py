"""Writes levye_parkour.vmf beside this file: a parkour course for the throwable crowbar and portals.

The course runs along +X over a pit, one station per move:

  S0 start      spawn platform
  S1 gap        640 units of pit to the next platform: throw onto it and pull
  S2 tower      a 768-unit wall: throw high, pull, hang, Space, throw onto the top mid-air, pull
  S3 pillars    five narrow pillars at different heights, a pull each
  S4 portal     a wall from the pit to the sky with a slit the crowbar fits through and you do not:
                throw through it, middle click for a portal on the far wall, then open the other
                portal on this side and walk in
  S5 arena      zombies and manhacks to kill with the crowbar; once the room is clear,
                an orange pad takes you back to the start

Wooden crates (they break) and explosive barrels stand along the way as things to throw at.
Falling into the pit puts you back at the start of the station you fell from.
Units are Hammer units; every brush is an axis-aligned box. Run scripts/build_map.cmd to compile.
"""
import pathlib

OUT = pathlib.Path(__file__).with_name("levye_parkour.vmf")

NODRAW = "TOOLS/TOOLSNODRAW"
SKY = "TOOLS/TOOLSSKYBOX"
TRIGGER = "TOOLS/TOOLSTRIGGER"
NPCCLIP = "TOOLS/TOOLSNPCCLIP"
TOP = "DEV/DEV_MEASUREGENERIC01B"       # walkable tops: grey grid
SIDE = "CONCRETE/CONCRETEWALL004A"
CLIMB = "DEV/DEV_MEASUREWALL01A"        # the tower face, with height marks
PORTAL_WALL = "DEV/DEV_MEASUREWALL01C"  # the wall you portal through
ARENA = "CONCRETE/CONCRETEWALL019A"
PIT = "CONCRETE/CONCRETEFLOOR039A"
PAD = "DEV/DEV_MEASUREGENERIC01"        # orange

# Arena interior; the shell is 64 thick around it and the ceiling is sky.
X0, X1 = -512, 6400
Y0, Y1 = -768, 768
Z0, Z1 = -1024, 2048   # tall canyon walls; a lower, brighter version (1408) looked worse
T = 64

# Portal wall and its slit: 32 tall (crouching needs 36), centred on a standing player's eyes (768 + 64).
WALL_X0, WALL_X1 = 5376, 5440
SLIT_Y0, SLIT_Y1 = -320, -64
SLIT_Z0, SLIT_Z1 = 814, 846

_ids = iter(range(1, 1_000_000))


def nid():
    return next(_ids)


AXES = {
    "top": ("[1 0 0 0] 0.25", "[0 -1 0 0] 0.25"),
    "bottom": ("[1 0 0 0] 0.25", "[0 -1 0 0] 0.25"),
    "west": ("[0 1 0 0] 0.25", "[0 0 -1 0] 0.25"),
    "east": ("[0 1 0 0] 0.25", "[0 0 -1 0] 0.25"),
    "north": ("[1 0 0 0] 0.25", "[0 0 -1 0] 0.25"),
    "south": ("[1 0 0 0] 0.25", "[0 0 -1 0] 0.25"),
}


def planes(x1, y1, z1, x2, y2, z2):
    # Three points per face, ordered so vbsp's normal points out of the box (Hammer's own order).
    return {
        "top": ((x1, y2, z2), (x2, y2, z2), (x2, y1, z2)),
        "bottom": ((x1, y1, z1), (x2, y1, z1), (x2, y2, z1)),
        "west": ((x1, y2, z2), (x1, y1, z2), (x1, y1, z1)),
        "east": ((x2, y2, z1), (x2, y1, z1), (x2, y1, z2)),
        "north": ((x2, y2, z2), (x1, y2, z2), (x1, y2, z1)),
        "south": ((x2, y1, z1), (x1, y1, z1), (x1, y1, z2)),
    }


def solid(x1, y1, x2, y2, z1, z2, mat, lightmap=16):
    """mat: one material for every face, or a dict by face name with "*" as the default."""
    assert x1 < x2 and y1 < y2 and z1 < z2, (x1, y1, x2, y2, z1, z2)
    if isinstance(mat, str):
        mat = {"*": mat}
    out = ["\tsolid", "\t{", f'\t\t"id" "{nid()}"']
    for face, pts in planes(x1, y1, z1, x2, y2, z2).items():
        u, v = AXES[face]
        plane = " ".join("(%d %d %d)" % p for p in pts)
        out += [
            "\t\tside", "\t\t{",
            f'\t\t\t"id" "{nid()}"',
            f'\t\t\t"plane" "{plane}"',
            f'\t\t\t"material" "{mat.get(face, mat["*"])}"',
            f'\t\t\t"uaxis" "{u}"',
            f'\t\t\t"vaxis" "{v}"',
            '\t\t\t"rotation" "0"',
            f'\t\t\t"lightmapscale" "{lightmap}"',
            '\t\t\t"smoothing_groups" "0"',
            "\t\t}",
        ]
    out += ["\t}"]
    return "\n".join(out)


world = []
entities = []


def block(x1, y1, x2, y2, top_z, mat=None, bottom_z=Z0):
    """A platform or pillar standing on the pit floor."""
    m = {"*": SIDE, "top": TOP, "bottom": NODRAW}
    m.update(mat or {})
    world.append(solid(x1, y1, x2, y2, bottom_z, top_z, m))


def entity(classname, kv, solids=(), connections=()):
    out = ["entity", "{", f'\t"id" "{nid()}"', f'\t"classname" "{classname}"']
    out += [f'\t"{k}" "{v}"' for k, v in kv.items()]
    if connections:
        out += ["\tconnections", "\t{"] + [f'\t\t"{o}" "{t}"' for o, t in connections] + ["\t}"]
    out += list(solids)
    out += ["}"]
    entities.append("\n".join(out))


def point(classname, origin, **kv):
    entity(classname, {"origin": "%d %d %d" % origin, **kv})


def trigger(classname, box, kv, connections=()):
    x1, y1, x2, y2, z1, z2 = box
    entity(classname, {"spawnflags": "1", "StartDisabled": "0", **kv},
           [solid(x1, y1, x2, y2, z1, z2, TRIGGER)], connections)


def texts(name, origin, lines, everyone=False, color="255 214 140"):
    """game_text entities name_0, name_1...: one line each, stacked under the crosshair."""
    for i, text in enumerate(lines):
        point("game_text", origin,
              targetname=f"{name}_{i}", message=text, x="-1", y="%.2f" % (0.64 + 0.045 * i),
              effect="0", color=color, color2="240 110 0", fadein="0.3", fadeout="0.8",
              holdtime="7", fxtime="0.25", channel=str(i + 1), spawnflags="1" if everyone else "0")
    return [f"{name}_{i},Display,,0,-1" for i in range(len(lines))]


def hint(name, box, lines):
    """Shows lines of text to whoever walks into box."""
    shows = texts(name, (box[0] + 16, box[1] + 16, box[5] - 16), lines)
    trigger("trigger_multiple", box, {"wait": "2"}, [("OnStartTouch", s) for s in shows])


CRATE = "models/props_junk/wood_crate001a.mdl"
BARREL = "models/props_c17/oildrum001_explosive.mdl"


def prop(model, x, y, floor, yaw=0):
    """A crate to smash or a barrel to blow up with the crowbar; it comes back 20 s after it breaks."""
    point("prop_physics_respawnable", (x, y, floor + 24), model=model, angles=f"0 {yaw} 0",
          RespawnTime="20", skin="0", spawnflags="0", fademindist="-1", fadescale="1",
          physdamagescale="0.1", inertiaScale="1.0", massScale="0", minhealthdmg="0")


# --- Shell: pit floor, four walls, sky ceiling ------------------------------------------------
world.append(solid(X0 - T, Y0 - T, X1 + T, Y1 + T, Z0 - T, Z0, {"*": NODRAW, "top": PIT}, 32))
world.append(solid(X0 - T, Y0 - T, X1 + T, Y1 + T, Z1, Z1 + T, SKY))
world.append(solid(X0 - T, Y0 - T, X0, Y1 + T, Z0, Z1, {"*": NODRAW, "east": ARENA}, 32))
world.append(solid(X1, Y0 - T, X1 + T, Y1 + T, Z0, Z1, {"*": NODRAW, "west": SIDE}, 16))  # exit portal wall
world.append(solid(X0, Y1, X1, Y1 + T, Z0, Z1, {"*": NODRAW, "south": ARENA}, 32))
world.append(solid(X0, Y0 - T, X1, Y0, Z0, Z1, {"*": NODRAW, "north": ARENA}, 32))

# --- Course ---------------------------------------------------------------------------------
block(0, -320, 512, 320, 0)                          # S0 start
block(1152, -320, 1664, 320, 0)                      # S1 across the gap, the tower's yard
block(1664, -320, 2176, 320, 768, {"west": CLIMB})   # S2 tower

PILLARS = [(2560, 0, 768), (3008, 192, 896), (3456, -192, 704), (3904, 128, 832), (4352, 0, 768)]
for cx, cy, top in PILLARS:                          # S3
    block(cx - 96, cy - 96, cx + 96, cy + 96, top)

block(4736, -384, WALL_X0, 384, 768)                 # S4 in front of the portal wall

# The portal wall: full width, pit floor to sky, cut around the slit.
pw = {"*": SIDE, "west": PORTAL_WALL, "east": PORTAL_WALL}
world.append(solid(WALL_X0, Y0, WALL_X1, Y1, Z0, SLIT_Z0, pw, 32))
world.append(solid(WALL_X0, Y0, WALL_X1, Y1, SLIT_Z1, Z1, pw, 32))
world.append(solid(WALL_X0, Y0, WALL_X1, SLIT_Y0, SLIT_Z0, SLIT_Z1, pw))
world.append(solid(WALL_X0, SLIT_Y1, WALL_X1, Y1, SLIT_Z0, SLIT_Z1, pw))
world.append(solid(WALL_X0, SLIT_Y0, WALL_X1, SLIT_Y1, SLIT_Z0, SLIT_Z1, NPCCLIP))  # manhacks stay in the arena

block(WALL_X1, Y0, X1, Y1, 768)                      # S5 finish floor, wall to wall

# Orange pad back to the start, off to the side so the exit portal never drops you on it.
PAD_BOX = (6208, 448, 6336, 576)
world.append(solid(PAD_BOX[0], PAD_BOX[1], PAD_BOX[2], PAD_BOX[3], 768, 772, {"*": PAD, "bottom": NODRAW}))

# --- Spawns, respawn points, pit --------------------------------------------------------------
point("info_player_start", (64, 0, 8), angles="0 0 0")
for x, y in [(96, -96), (96, 96), (224, -160), (224, 160)]:
    point("info_player_deathmatch", (x, y, 8), angles="0 0 0")

DESTS = {
    "dest_s0": (64, 0, 8),
    "dest_s1": (1216, 0, 8),
    "dest_s3": (2112, 0, 776),
    "dest_s4": (4800, 0, 776),
}
for name, origin in DESTS.items():
    point("info_teleport_destination", origin, targetname=name, angles="0 0 0")

PIT_ZONES = [(X0, 1152, "dest_s0"), (1152, 2176, "dest_s1"), (2176, 4736, "dest_s3"), (4736, WALL_X0, "dest_s4")]
for x1, x2, dest in PIT_ZONES:
    trigger("trigger_teleport", (x1, Y0, x2, Y1, Z0, -256), {"target": dest})

trigger("trigger_teleport", (PAD_BOX[0], PAD_BOX[1], PAD_BOX[2], PAD_BOX[3], 772, 868), {"target": "dest_s0"})

# --- Hints ------------------------------------------------------------------------------------
hint("hint_s0", (0, -320, 512, 320, 0, 128),
     ["LEVYE PARKOUR",
      "Right click: throw the crowbar. Left click while it is stuck: pull yourself to it."])
hint("hint_s1", (1152, -320, 1600, 320, 0, 128),
     ["Throw it high on the wall, pull, and hang.",
      "While hanging, Space: jump off. In the air, throw it onto the top and pull."])
hint("hint_s3", (1664, -320, 2176, 320, 768, 896),
     ["Pillars: throw, pull, on to the next."])
hint("hint_s4", (4736, -384, WALL_X0, 384, 768, 896),
     ["You cannot get past this wall. Throw the crowbar through the slit, middle click for a portal.",
      "Then throw it at this wall, middle click for the second portal, and walk in."])

# --- Targets: crates break, barrels explode; none sits where you have to stand or land ----------
prop(CRATE, 448, -256, 0)                            # S0, beside the spawn
prop(CRATE, 448, 256, 0, 20)
prop(CRATE, 1216, -272, 0)                           # S1, the tower's yard
prop(CRATE, 1216, 272, 0, -15)
prop(BARREL, 1600, -272, 0)                          # S1, at the foot of the tower
prop(BARREL, 1600, 272, 0)
prop(CRATE, 2112, -256, 768)                         # S2, on top of the tower
prop(CRATE, 2112, 256, 768, 30)
prop(CRATE, 4800, -330, 768)                         # S4, the back corners
prop(CRATE, 4800, 330, 768, -20)
prop(BARREL, 5760, 0, 768)                           # S5 arena, between you and the monsters
prop(BARREL, 5904, -288, 768)
prop(BARREL, 5904, 288, 768)
prop(CRATE, 6176, 640, 768)
prop(CRATE, 6176, -640, 768, 25)

# --- S5 arena: monsters that come for whoever steps out of the exit portal ----------------------
# Walking in fires arena_relay once: it spawns one monster per maker and switches itself off.
# Each maker counts its monster's death; when all are dead the room is clear and the relay
# switches back on, so the next visit brings a new wave.
MONSTERS = [("npc_zombie", 5600, -480, 776), ("npc_zombie", 5600, 0, 776), ("npc_zombie", 5600, 480, 776),
            ("npc_manhack", 5760, -320, 960), ("npc_manhack", 5760, 320, 960)]
for i, (npc, x, y, z) in enumerate(MONSTERS):
    entity("npc_maker", {"origin": "%d %d %d" % (x, y, z), "targetname": f"arena_maker_{i}",
                         "angles": "0 0 0", "NPCType": npc, "NPCTargetname": f"arena_npc_{i}",
                         "MaxNPCCount": "1", "MaxLiveChildren": "1", "SpawnFrequency": "-1",
                         "StartDisabled": "1", "spawnflags": "48"},       # 16 corpses fade, 32 no limit
           connections=[("OnAllLiveChildrenDead", "arena_count,Add,1,0,-1")])

go = texts("arena_go", (5504, 0, 880),
           ["You made it through. Now clear the room!",
            "Throw or swing the crowbar at the zombies and manhacks. Barrels explode."], everyone=True)
done = texts("arena_done", (5504, 64, 880),
             ["Room clear! Course complete.",
              "The orange pad takes you back to the start."], everyone=True, color="140 255 160")
entity("logic_relay", {"origin": "5504 -64 880", "targetname": "arena_relay", "StartDisabled": "0"},
       connections=[("OnTrigger", f"arena_maker_{i},Spawn,,0,-1") for i in range(len(MONSTERS))]
       + [("OnTrigger", "arena_count,SetValue,0,0,-1"), ("OnTrigger", "arena_relay,Disable,,0,-1")]
       + [("OnTrigger", s) for s in go])
entity("math_counter", {"origin": "5504 -128 880", "targetname": "arena_count", "min": "0",
                        "max": str(len(MONSTERS)), "startvalue": "0"},
       connections=[("OnHitMax", "arena_relay,Enable,,0,-1")] + [("OnHitMax", s) for s in done])
trigger("trigger_multiple", (WALL_X1, Y0, X1, Y1, 768, 896), {"wait": "1"},
        [("OnStartTouch", "arena_relay,Trigger,,0,-1")])

# Walking and flying nodes, so the monsters path around the barrels and each other.
for x in range(WALL_X1 + 64, X1, 128):
    for y in range(Y0 + 64, Y1, 128):
        point("info_node", (x, y, 784))
for x in range(WALL_X1 + 128, X1, 256):
    for y in range(Y0 + 128, Y1, 256):
        point("info_node_air", (x, y, 960), nodeheight="0")

# --- Light ------------------------------------------------------------------------------------
point("light_environment", (0, 0, 1536), angles="0 35 0", pitch="-55",
      _light="255 236 206 420", _ambient="150 172 214 110",
      _lightHDR="-1 -1 -1 1", _ambientHDR="-1 -1 -1 1", _lightscaleHDR="1", SunSpreadAngle="5")
point("shadow_control", (64, 0, 1536), angles="80 35 0", color="96 96 96", distance="75",
      disableallshadows="0")

# --- Write ------------------------------------------------------------------------------------
vmf = "\n".join([
    'versioninfo\n{\n\t"editorversion" "400"\n\t"editorbuild" "8000"\n\t"mapversion" "1"\n'
    '\t"formatversion" "100"\n\t"prefab" "0"\n}',
    "visgroups\n{\n}",
    'viewsettings\n{\n\t"bSnapToGrid" "1"\n\t"bShowGrid" "1"\n\t"bShowLogicalGrid" "0"\n'
    '\t"nGridSpacing" "64"\n\t"bShow3DGrid" "0"\n}',
    "world\n{\n" + f'\t"id" "{nid()}"\n\t"mapversion" "1"\n\t"classname" "worldspawn"\n'
    '\t"skyname" "sky_day01_01"\n\t"maxpropscreenwidth" "-1"\n'
    '\t"detailvbsp" "detail.vbsp"\n\t"detailmaterial" "detail/detailsprites"\n'
    + "\n".join(world) + "\n}",
    *entities,
    'cameras\n{\n\t"activecamera" "-1"\n}',
    'cordon\n{\n\t"mins" "(-1024 -1024 -1024)"\n\t"maxs" "(1024 1024 1024)"\n\t"active" "0"\n}',
]) + "\n"

OUT.write_text(vmf, encoding="utf-8", newline="\r\n")
print(f"{OUT.name}: {len(world)} brushes, {len(entities)} entities")
