# Development

## Layout

- `sdk/` holds only the Source SDK files Levye adds or changes, at their SDK paths. `scripts/build.cmd` copies it
  over the SDK checkout (`..\sdk` by default, or `LEVYE_SDK`), generates the solution with VPC and builds
  Release x64. Close the game first, or the DLLs stay locked.
- `maps/levye_parkour.py` writes the map as a VMF (axis-aligned boxes only, not kept in git). `scripts/build_map.cmd` runs it and
  compiles with the vbsp, vvis and vrad that come with Source SDK Base. Those tools refuse the mod's Steam search
  paths, so they read `maps/tools/gameinfo.txt` instead, and SDK Base has no tool materials (nodraw, sky,
  trigger, NPC clip), so they are in `sdk/game/mod_hl2mp/materials/tools`.
- `scripts/package.cmd` puts together `dist/levye` and `dist/levye.zip`, the folder that goes into `sourcemods`.

Stock HL2MP never fills the AI relationship table and sets no NPC health, so monsters placed in a map would stand
still with 0 health. `hl2mp_gamerules.cpp` makes every hostile HL2 class hate players, and `cfg/skill.cfg` adds
the zombie, headcrab and manhack values.

To run a build without installing it: `sdk\game\mod_hl2mp_win64.exe -window -novid +map levye_parkour`.

## Console variables

Server: `levye_throw_speed`, `levye_throw_gravity`, `levye_throw_damage`, `levye_throw_force`,
`levye_return_damage`, `levye_return_speed`, `levye_return_curve`, `levye_spin`, and for the model's pose
`levye_roll_offset`, `levye_stick_pitch`, `levye_stick_depth`, `levye_rest_pitch`.
Shared with the client: `levye_pull_speed`, `levye_jump_off`.

- `levye_fx 0` turns off the trail, glow and light flashes.
- `levye_pistol_only 0` restores the stock weapons.
- `levye_portal_debug 1` prints why a portal could not open; `2` also prints the enter decision every tick (that
  runs inside player commands, so use `con_logfile` to catch it).
- Client: `levye_portal_view 0` draws portals flat, `levye_portal_light 0` turns off their coloured light.
- `levye_hitch_ms 25` prints frames slower than 25 ms and the throw and catch moments.

`cfg/autoexec.cfg` sets `cl_updaterate 66` and `cl_interp_ratio 1` (at the default 20 updates and 100 ms of
interpolation the crowbar showed up late and spun in steps) and binds the middle mouse button to `+attack3`.

## Portal rules

- They need a flat world surface. On an edge, a slope, glass, a door, or with something right in front, you get a
  dry click and a spark and the crowbar stays where it is. The portal slides a little around the crowbar to find
  room.
- Out of a floor portal at low speed you pop up and step aside, so you do not drop straight back in.

## Test commands

They need `sv_cheats 1`; from a server console they act on player 1.

- `levye_test` throws the crowbar, or calls it back if it is out.
- `levye_pull` pulls you to the stuck crowbar.
- `levye_portal` opens a portal where it is stuck.
- `levye_aim <pitch> <yaw> [x y z]` turns the player, and teleports them if a position is given.
- `levye_info` prints the player, crowbar and portal state.

## Smoke test

`scripts/smoke_test.py` drives these commands over RCON: on `levye_parkour` it opens a floor portal and a wall
portal, drops the player into the floor one and checks that they come out of the wall one. Run it after
changing the portal or crowbar code:

```bat
sdk\game\mod_hl2mp_win64.exe -window -novid -usercon -ip 127.0.0.1 +rcon_password <password> +map levye_parkour
set LEVYE_RCON_PASSWORD=<password>
python repo\scripts\smoke_test.py
```

It prints `PASS` and exits with 0, or says what went wrong.
