# Levye

A Half-Life 2: Deathmatch mod built on Source SDK 2013 around one weapon: a crowbar you can throw. Throw it and
call it back like an axe, pull yourself to wherever it sticks, hang from walls, and open a pair of portals where
it lands. *Levye* is Turkish for crowbar.

## Install

1. In Steam, install **Source SDK Base 2013 Multiplayer** (free, under Library → Tools).
2. Download `levye.zip` from the [latest release](https://github.com/cobanov/levye/releases/latest) and extract it
   into `Steam\steamapps\sourcemods\`, so that you end up with `sourcemods\levye\gameinfo.txt`.
3. Restart Steam. **Levye** shows up in your library.
4. Start it, choose **Create Server**, pick a map (`levye_parkour` to learn the moves) and start.

Windows, 64-bit.

## Controls

| Input | When | What it does |
|---|---|---|
| Left click | crowbar in hand | Normal crowbar swing |
| Right click | crowbar in hand | Throw it. It spins, hurts what it hits and sticks in walls hook first; off a body it bounces to the floor |
| Right click or R | crowbar out | Call it back. It flies back in an arc and hits anything in the way |
| Left click | crowbar stuck | Pull yourself to it. On the floor you run over it and pick it up; on a wall or ceiling you hang from it |
| Space | hanging | Tear it out and jump off the way you look (to climb) |
| Ctrl, right click or R | hanging | Let go and drop, crowbar in hand |
| Middle click | crowbar stuck | Open a portal there; the crowbar comes back. Blue first, then orange; a third replaces the oldest |

Portals:

- Walk, jump or fall into one and you come out of the other, with your speed and view turned to match.
- You see the other side through each one.
- They need a flat world surface. On an edge, a slope, glass, a door, or with something right in front, you get a
  dry click and a spark and the crowbar stays where it is. The portal slides a little around the crowbar to find room.
- Out of a floor portal at low speed you pop up and step aside, so you do not drop straight back in.

Only the crowbar and the pistol exist: you spawn with both, and every other weapon and its ammo is removed from the
map. `levye_pistol_only 0` brings back the stock HL2MP loadout.

## Maps

- **levye_parkour**: a course over a pit, one station per move. Each station tells you what to do as you walk in,
  and a fall puts you back at its start.
  1. Gap: throw onto the far platform and pull across.
  2. Tower: a 768-unit wall. Throw high, pull, hang; Space to jump off, then throw onto the top in mid-air and pull.
  3. Pillars: five narrow pillars at different heights. For one above you, only its side is in view: climb it like the tower.
  4. Portal wall: from the pit to the sky, with a slit the crowbar fits through and you do not. Throw it through,
     middle click; then throw it at this side of the wall, middle click, and walk in.
  5. Arena: three zombies and two manhacks come for you as you step out of the portal. Throw or swing the
     crowbar at them (75 damage a throw, enough for either). Once the room is clear, the orange pad takes you
     back to the start, and the next visit brings a new wave.

  Wooden crates (they break) and explosive barrels stand along the course as things to throw at. They come
  back 20 seconds after they break.
- **dm_lockdown**: the HL2MP map that comes with the SDK.

To switch maps, go back to the main menu and use **Create Server** again, or open the console and type
`map levye_parkour` or `map dm_lockdown`. The console key (`~`) works once **Options → Keyboard → Advanced →
Enable developer console** is on.

## Console variables

Server: `levye_throw_speed`, `levye_throw_gravity`, `levye_throw_damage`, `levye_throw_force`,
`levye_return_damage`, `levye_return_speed`, `levye_return_curve`, `levye_spin`, and for the model's pose
`levye_roll_offset`, `levye_stick_pitch`, `levye_stick_depth`, `levye_rest_pitch`.
Shared with the client: `levye_pull_speed`, `levye_jump_off`.
`levye_fx 0` turns off the trail, glow and light flashes. `levye_pistol_only 0` restores the stock weapons.
`levye_portal_debug 1` prints why a portal could not open; `2` also prints the enter decision every tick
(that runs inside player commands, so use `con_logfile` to catch it).
Client: `levye_portal_view 0` draws portals flat, `levye_portal_light 0` turns off their coloured light.
`levye_hitch_ms 25` prints frames slower than 25 ms and the throw and catch moments.

`cfg/autoexec.cfg` sets `cl_updaterate 66` and `cl_interp_ratio 1` (at the default 20 updates and 100 ms of
interpolation the crowbar showed up late and spun in steps) and binds the middle mouse button to `+attack3`.

## Building from source

Windows, with Source SDK Base 2013 Multiplayer, Visual Studio 2022 (or its Build Tools) with the C++ workload,
and Python 3.13 or later.

```bat
git clone https://github.com/ValveSoftware/source-sdk-2013 sdk
git -C sdk checkout <commit in SDK_COMMIT>
git clone https://github.com/cobanov/levye repo
repo\scripts\build.cmd
repo\scripts\build_map.cmd
repo\scripts\package.cmd
```

- `sdk/` holds only the Source SDK files Levye adds or changes, at their SDK paths. `build.cmd` copies it over
  the SDK checkout (`..\sdk` by default, or `LEVYE_SDK`), generates the solution with VPC and builds Release x64.
  Close the game first, or the DLLs stay locked.
- `maps/levye_parkour.py` writes the map as a VMF (axis-aligned boxes only). `build_map.cmd` runs it and compiles
  with the vbsp, vvis and vrad that come with Source SDK Base. Those tools refuse the mod's Steam search paths,
  so they read `maps/tools/gameinfo.txt` instead, and SDK Base has no tool materials (nodraw, sky, trigger), so
  they are in `sdk/game/mod_hl2mp/materials/tools`.
- Stock HL2MP never fills the AI relationship table and sets no NPC health, so map monsters would stand still
  with 0 health. `hl2mp_gamerules.cpp` makes every hostile HL2 class hate players, and `cfg/skill.cfg` adds the
  zombie, headcrab and manhack values.
- `package.cmd` puts together `dist/levye` and `dist/levye.zip`, the folder that goes into `sourcemods`.

To run a build without installing it: `sdk\game\mod_hl2mp_win64.exe -window -novid +map levye_parkour`.

Test commands (need `sv_cheats 1`; from a server console they act on player 1): `levye_test` throws or calls
back, `levye_pull` pulls to the stuck crowbar, `levye_portal` opens a portal there, `levye_aim <pitch> <yaw>
[x y z]` turns and optionally teleports the player, and `levye_info` prints the player, crowbar and portal state.

## License

The files under `sdk/` are modified Source SDK 2013 files and come under Valve's
[SOURCE 1 SDK LICENSE](https://github.com/ValveSoftware/source-sdk-2013/blob/master/LICENSE), which allows
non-commercial use.
