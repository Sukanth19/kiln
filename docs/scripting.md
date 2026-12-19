# scripting

Projects of the type `lua` get their rules from Lua 5.4 scripts. Give an entity a
`script` in the inspector, click the script to edit it and press F5. The game uses
the text as it is in the editor, saved or not. `projects/coins` is a small complete
game to learn from.

## functions you can define

| function | when it is called |
|---|---|
| `start()` | once, before the first update |
| `update(dt)` | 120 times per second, before physics |
| `touch(other, speed)` | when something starts touching the entity |
| `draw()` | once per frame, to show text |

Every entity runs its own copy of the script, so its variables are private. The table
`game` is shared between all scripts of the scene. `self` is the entity.

## entities

| | |
|---|---|
| `self.x` `self.y` `self.z` | position |
| `self.vx` `self.vy` `self.vz` | velocity, can be set on things with mass |
| `self.glow` | light of its own |
| `self.rate` | of an emitter, 0 turns it off |
| `self.name` `self.kind` | read only |
| `self.grounded` | stands on something |
| `self.alive` | false once it is destroyed |
| `self:color(r, g, b)` | 0 to 1 |
| `self:push(x, y, z)` | an impulse: heavy things react less |
| `self:teleport(x, y, z)` | moves it there and stops it |
| `self:turn(x, y, z)` | faces this way, in degrees like `rotation` in a scene |
| `self:spin(x, y, z)` | keeps turning, in degrees per second. Needs mass or a `to` |
| `self:destroy()` | |

## everything else

| | |
|---|---|
| `find(name)` | an entity, or nil |
| `find_all(name)` | a list |
| `spawn(kind, x, y, z, {key = value})` | same kinds and keys as in a scene, `{1, 2, 3}` for vectors |
| `spawn("prefab", x, y, z, {prefab = "name"})` | a copy of a prefab. Returns its first entity |
| `burst(x, y, z, {key = value})` | a puff of particles. Keys: `count` `color` `speed` `size` `life` `gravity`, `direction` with `spread` from 0 to 1, and `glow=true` for sparks |
| `distance(a, b)` | between two entities |
| `key(name)` | is it held: `"w"`, `"space"`, `"left"` |
| `pressed(name)` | went down just now |
| `mouse()` | how far it moved: `dx, dy` |
| `camera(x, y, z, tx, ty, tz)` | where it is and what it looks at |
| `text(x, y, size, string, r, g, b)` | only in `draw`. 0 is left or top, 1 is right or bottom |
| `sound(name, volume, pitch)` | a wav from the sounds folder, both are 1 if left out |
| `scene(name)` `restart()` | go to another scene, or start this one again |
| `time()` | seconds since the scene started |
| `print(...)` | to the console |

`math`, `string`, `table` and `utf8` are available.

## when something goes wrong

The console shows the file and line, and only that script stops. A script that runs
for too long is stopped as well, so an endless loop does not freeze the editor.
Scripts cannot open files or start programs.
