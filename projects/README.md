# projects and scene files

A project is a folder in here:

```
my-game/
  project.kiln     name, game and start scene, sample = yes protects it from deleting
  scenes/*.scene   sorted by name, which is also the order of the levels
  prefabs/*.scene  things to place in scenes, see below
  meshes/*.obj
  textures/*.png
  sounds/*.wav
  scripts/*.lua    for the game type lua
```

`game` picks the rules: `lua`, `sandbox` or `marble`. How scripts work is in
[docs/scripting.md](../docs/scripting.md).

The editor writes all of this for you, but it is plain text, so a normal text
editor or git works too. A scene has one entity per line:
`kind x y z key=value ...`. `#` starts a comment, `-z` is forward and positions
are centres.

## kinds that work everywhere

| kind | keys |
|---|---|
| `box` | `size=x,y,z` `rotation=x,y,z`, the look, body and moving keys |
| `sphere` | `radius`, the look and body keys |
| `mesh` | `mesh=name` `size=x,y,z` `rotation=x,y,z`, the look keys. No collision |
| `light` | `color=r,g,b` `strength` `radius` |
| `emitter` | `rate` `rotation=x,y,z` `color=r,g,b` `glow=1` `spread` `speed` `size` `life` `gravity`: a stream of particles, upwards unless it is turned |
| `camera` | `look=x,y,z`, where the view starts |
| `empty` | nothing to see, a place for a script |
| `prefab` | `prefab=name` `rotation=x,y,z`: a copy of `prefabs/name.scene` |

- look: `color=r,g,b` `texture=name` `roughness` `glow`. Boxes also take `tile`, the
  units until the texture repeats
- rotation: degrees. Applied around z first, then x, then y, so y is the heading
- body: `mass` (0 never moves) `friction` `bounce` `upright=1` (never rolls or tips
  over) `trigger=1` (lets things through)
- in lua projects every kind takes `name` and `script`
- moving: `to=x,y,z` is the other end, `speed` in units per second, `pause` is the
  rest at each end in seconds

## prefabs and groups

A prefab is written like a scene, around the point 0 0 0. Each `prefab` line puts a copy
of it somewhere, so changing the file changes every copy. Prefabs can contain others, but
not themselves. A `name` on the line goes to the first entity of the copy.

Every kind takes `group=name`. The editor selects, moves and turns everything with the
same name together. Nothing changes while playing: things in a group do not follow
each other.

## extra kinds in marble projects

| kind | keys |
|---|---|
| `player` | exactly one |
| `goal` | exactly one, opens once every gem is collected |
| `gem` | |
| `platform` | `size=x,y,z` `rotation=x,y,z` `color=r,g,b`, plus the moving keys |
| `crate` | `size=x,y,z` `rotation=x,y,z` `mass` |
| `hazard` | `size=x,y,z` `rotation=x,y,z`, plus the moving keys |
| `waypoint` | a step for the bot: `jump=1`, `board=1` or `ride=1` |

`board` waits until the moving platform rests at the waypoint, then rolls on.
`ride` stays on it until it gets to the waypoint. Both use the centre of the
platform at that end as their position.
