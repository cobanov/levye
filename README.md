# Levye

A crowbar you can throw. Levye is a Half-Life 2: Deathmatch mod on Source SDK 2013: throw the crowbar and call it
back, pull yourself to wherever it sticks, hang from walls, and open portals where it lands.
*Levye* is Turkish for crowbar.

![Climbing the tower, a portal through the slit, and clearing the arena](docs/levye.gif)

## Install

1. In Steam, install **Source SDK Base 2013 Multiplayer** (free, under Library → Tools).
2. Download `levye.zip` from the [latest release](https://github.com/cobanov/levye/releases/latest) and extract it
   into `Steam\steamapps\sourcemods\`, so that you get `sourcemods\levye\gameinfo.txt`.
3. Restart Steam. **Levye** shows up in your library.
4. Start it, choose **Create Server**, pick `levye_parkour` and start.

Windows, 64-bit.

## Controls

| Input | When | What it does |
|---|---|---|
| Right click | crowbar in hand | Throw it. It sticks in walls hook first; off a body or a crate it hurts and bounces |
| Right click or R | crowbar out | Call it back. It flies back in an arc and hits anything in the way |
| Left click | crowbar stuck | Pull yourself to it. On a wall or ceiling you hang from it |
| Space | hanging | Tear it out and jump off the way you look |
| Ctrl, right click or R | hanging | Let go and drop, crowbar in hand |
| Middle click | crowbar stuck | Open a portal there. Blue first, then orange; a third replaces the oldest |
| Left click | crowbar in hand | A normal swing |

Walk, jump or fall into a portal and you come out of the other one with your speed turned to match, and you can
see through both. A portal needs a flat world surface; where there is no room you get a spark and the crowbar stays.

The crowbar and the pistol are the only weapons. `levye_pistol_only 0` brings back the stock HL2MP ones.

## Maps

**levye_parkour** teaches the moves, one station at a time over a pit. Each station tells you what to do, and a
fall puts you back at its start.

1. **Gap**: throw onto the far platform and pull across.
2. **Tower**: throw high, pull, hang, jump off, and throw onto the top in mid-air.
3. **Pillars**: five of them, at different heights.
4. **Portal wall**: the crowbar fits through its slit and you do not. Portal through.
5. **Arena**: zombies and manhacks come for you. Clear the room, then the orange pad takes you back to the start.

Crates and explosive barrels along the way are there to throw at.

**dm_lockdown** is the HL2MP map that comes with the SDK.

To switch maps, use **Create Server** again, or type `map levye_parkour` in the console (turn it on under
Options → Keyboard → Advanced).

## Building from source

Windows, Source SDK Base 2013 Multiplayer, Visual Studio 2022 with the C++ workload, and Python 3.13.

```bat
git clone https://github.com/ValveSoftware/source-sdk-2013 sdk
git -C sdk checkout <commit in SDK_COMMIT>
git clone https://github.com/cobanov/levye repo
repo\scripts\build.cmd
repo\scripts\build_map.cmd
repo\scripts\package.cmd
```

[docs/development.md](docs/development.md) covers how the build works, the console variables and the test
commands.

## License

The files under `sdk/` are modified Source SDK 2013 files and come under Valve's
[SOURCE 1 SDK LICENSE](https://github.com/ValveSoftware/source-sdk-2013/blob/master/LICENSE), which allows
non-commercial use.
