# kiln

A small 3D game engine with its own editor, written in C++20. Build a scene,
write its rules in Lua, press play, and it runs right there in the viewport.

![the kiln editor](docs/editor.webp)

The math, entity component system, physics, renderer, sound mixer and file formats are
written from scratch. SDL3 opens the window, OpenGL 3.3 talks to the GPU,
[Lua](https://www.lua.org) runs the scripts and
[Dear ImGui](https://github.com/ocornut/imgui) draws the editor's panels.

**[Try it in the browser](https://sukanth19.github.io/kiln/)**, with a keyboard and a mouse.

It comes with three sample projects:

| coins | sandbox | marble |
|---|---|---|
| ![coins](docs/coins.webp) | ![sandbox](docs/sandbox.webp) | ![marble](docs/level2.webp) |
| Every rule is a Lua script. Get the coins before the hunter gets you. | No rules, just physics. Fly around and throw balls at things. | Rules in C++. Three levels, collect every gem to open the goal. |

## Features

- **Editor** with a 3D viewport, tools to move, rotate and scale, inspector, undo, files and a console
- **Play in the editor**, with pause and single steps, also with unsaved changes
- **Lua scripts** for game logic, written in the editor, see [docs/scripting.md](docs/scripting.md)
- **Prefabs and groups**: build something once and place many copies, or move things together
- **Projects** made, copied, renamed and deleted in the editor, stored as plain text
- **Particles and glow** for fire, dust and sparks
- **Textures** from PNG files and **sounds** from WAV files
- **ECS** with sparse set storage and generational entity handles
- **Physics** with rolling, tumbling, ramps, friction, bouncing, stacking, triggers and moving platforms
- **Renderer** with sun shadows, up to 8 point lights, instancing, fog, sky and a HUD
- **Fixed 120 Hz simulation** with interpolated rendering, so it behaves the same at any frame rate
- **Scenes** for menus and levels, and levels stored as plain text files
- **Input actions**, so the game asks for "jump" and not for a key
- **Assets** loaded once and shared, with shaders that reload while the game runs
- **Headless mode** that renders frames without a window
- **Pluggable games**: marble is one, and its levels are tested by a bot that plays them

## Build and run

You need CMake 3.20 or newer, Ninja, a C++20 compiler, SDL3 and the OpenGL
headers. CMake downloads Dear ImGui and Lua in fixed versions. It is developed and tested on Arch Linux, where that is:

```sh
sudo pacman -S cmake ninja gcc sdl3 libglvnd
```

Then:

```sh
git clone https://github.com/Sukanth19/kiln.git
cd kiln
cmake -G Ninja -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/kiln
```

### Using the editor

![the project list](docs/projects.webp)

Pick a project or make a new one. The `...` button of a project copies, renames or
deletes it. Deleted projects go to the trash of your desktop, so you can get them back.
The samples cannot be deleted, but you can copy one and change the copy.

Click things to select them, drag the arrows to
move them, change the rest in the inspector and press F5 to play.

Select several things with ctrl and press Ctrl+G to make them a group, which moves,
turns and copies as one. *Make prefab* saves the selection in the project instead: click
it in the files panel to place more copies, and *Edit prefab* changes all of them.

| key | action |
|---|---|
| left click | select, with ctrl to add more |
| double click | pick one thing out of a group |
| right drag | look around, with WASD and QE to fly |
| middle drag, wheel | pan, go closer |
| W, E, R | move, rotate, scale |
| F | focus the selection |
| Ctrl+D, Del | duplicate, delete |
| Ctrl+G, Ctrl+Shift+G | group, ungroup |
| Ctrl+Z, Ctrl+Y | undo, redo |
| Ctrl+S | save |
| F5 | play or stop |
| escape | get the mouse back while playing |

In the marble game WASD rolls, space jumps and the mouse looks around. In the
sandbox WASD flies and space throws a ball. R restarts both.

### Options

```sh
./build/kiln marble                  # open a project in the editor
./build/kiln marble --play           # run it without the editor
./build/kiln marble --play --scene level2 --bot        # watch the bot
./build/kiln sandbox --capture 30 editor.bmp           # render frame 30 without a window
```

## How it works

### Editor, stage and games

```mermaid
flowchart TD
    E[editor] --> S[stage<br>runs a game]
    P[player<br>--play] --> S
    S --> G[game type<br>lua, sandbox, marble]
    G --> L[level<br>entities + physics]
    E -- edits --> F[scene file]
    F --> L
```

The editor never changes live entities. It edits the lines of the scene file in
memory and builds the level from them again after each change. That makes undo
simple, as every step is only a copy of that list, and what you see is always
exactly what gets saved. Comments in the file survive too.

A prefab is a small scene of its own, placed with one line: `prefab 3 0 -2 prefab=lamp
rotation=0,90,0`. Before a level is built, that line is replaced by the entities of the
prefab, moved and turned into place, so games never have to know about prefabs. The
editor remembers which line each entity came from, and selects the whole copy.
A group is only a `group=name` on each member.

A game can be shown in a window or in the editor's viewport without knowing which,
because both hand it a `Stage`.

**Adding a game** means implementing `GameType` from `games/game_type.h` and adding
it to the list in `game_type.cpp`. It lists its entity kinds and their keys, and
the add menu and inspector are built from that list.

### Scripts

![the script editor](docs/script.webp)

Each entity with a script gets its own table of globals that falls back to the shared
ones, so ten coins can run the same file without sharing variables. Projects can come
from anyone, so scripts are kept in a box: no files, no programs, no bytecode, and a
limit on memory and on the number of instructions per call. A mistake stops only the
script that made it and shows up in the console with its line.

Lua is compiled as C++ here. Its errors are then real exceptions, which clean up the C++
functions they pass through.

### The main loop

```mermaid
flowchart LR
    A[read input] --> B[scene update<br>camera, controls]
    B --> C{1/120 s<br>saved up?}
    C -- yes --> D[fixed update<br>rules + physics]
    D --> C
    C -- no --> E[blend the last<br>two steps]
    E --> F[render]
    F --> A
```

Physics gets unstable and unpredictable when the time step changes, so it always
advances by exactly 1/120 s. Each frame runs as many steps as fit in the time
that passed. What is left over says how far to blend between the last two steps,
which keeps motion smooth on any monitor. After a long stall the game slows down
instead of trying to catch up. See `engine/stage.cpp`.

### Entity component system

An entity is only an id. What it *is* depends on its components: the marble is a
`Transform`, `Collider`, `RigidBody`, `MeshRenderer` and `Player`.

Each component type has its own **sparse set**:

```
sparse (by entity index):   [ 2 | - | 0 | - | 1 ]
                              |       |       |
dense  (packed):            [ entity 2 | entity 4 | entity 0 ]
data   (packed):            [   T      |   T      |   T      ]
```

- Components of one type sit next to each other, so looping over them is cache friendly.
- Adding, removing and looking up are O(1). Removing moves the last element into the hole.
- `each<A, B>(fn)` walks the smaller of the pools and skips entities that miss a component.
- An id has an index and a **generation**. Destroying an entity raises the
  generation of its slot, so an old handle is recognised as dead even after the
  slot is reused.

```cpp
Entity ball = registry.create();
registry.add(ball, Transform::at({0, 2, 0}));
registry.add(ball, Collider::sphere(0.5f));
registry.add(ball, RigidBody{});

registry.each<Transform, RigidBody>([](Entity, Transform& t, RigidBody& body) {
    // every entity that has both
});
```

### Physics

Every step in `engine/physics.cpp` does this:

1. **Gravity** is added to the velocity of everything that can move.
2. **Broad phase.** Bodies are sorted by their left edge (sweep and prune), so each
   one is only compared with those that overlap it on the x axis, not with all.
3. **Narrow phase.** Sphere-sphere, sphere-box and box-box tests give a contact
   normal and up to four points. Two turned boxes overlap only if their shadows do on
   all of 15 directions (separating axis theorem). One face is then cut to the outline
   of the other, which gives the corners a box stands on. Triggers, like gems, stop here
   and only report the touch.
4. **Solver.** Ten rounds of impulses push the bodies apart. The *total* impulse of
   each contact is clamped, not each round, and the next step starts from the impulses
   of this one, which is what lets stacks stand still.
   Friction is limited by how hard the surfaces press together (Coulomb).
5. **Positions** are moved, and a part of any overlap that is left gets corrected.

The marble is not faked: friction at the contact point really spins it. A test
checks that a sliding ball ends up rolling with 5/7 of its speed, as it should.

Moving platforms have infinite mass: they carry things along through friction but
nothing can push them.

### Rendering

Game code only sees `engine/renderer.h`, which has no OpenGL in it. All GL calls
are in `engine/renderer_gl.cpp`. A frame has up to seven passes:

1. **Shadow.** The scene's depth as seen from the sun, into a 2048 x 2048 map. The map
   follows the camera in whole texels so shadow edges do not shimmer.
2. **Scene.** Blinn-Phong lighting with soft shadow edges, the 8 nearest point
   lights, fog and tone mapping. Objects with the same mesh and texture are drawn
   with a single instanced call. Boxes repeat their texture in world units, so it does
   not stretch.
3. **Sky.** One triangle behind everything, filling the pixels that are still empty.
4. **Particles.** Soft discs that face the camera, all dust in one call and all sparks in
   another. Sparks shine, dust covers what is behind it.
5. **Lines.** The grid and outlines of the editor.
6. **Glow.** The alpha of every pixel says how much it shines. That part of the picture
   is halved in size again and again and then added back up, which blurs it in many
   widths at once. Nothing else changes, so a scene without glow skips the blur.
7. **HUD.** Coloured rectangles. Text uses a 5x7 pixel font stored in the source.

### The browser version

The same code compiled to WebAssembly with Emscripten. WebGL 2 is close to OpenGL 3.3, so
the shaders are the same files with another first line. The browser calls each frame
itself, and the samples are packed into the page. Add `?project=coins` to the address to
open a project, and `&play` to run it.

```sh
git clone --depth 1 https://github.com/emscripten-core/emsdk.git build-tools/emsdk
build-tools/emsdk/emsdk install 6.0.13
build-tools/emsdk/emsdk activate 6.0.13
source build-tools/emsdk/emsdk_env.sh
emcmake cmake -S . -B build-web -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-web
python3 -m http.server -d build-web/site
```

### Sound

The mixer adds up to 32 sounds together, with volume and pitch for each, and softly
limits the result so that many loud ones do not crackle. The effects in the samples are
synthesised by `tools/make_sounds.py`, and the textures are drawn by
`tools/make_textures.py`.

### Assets

Meshes load once from `.obj` files and are passed around as small handles. Shader
files are checked twice a second: save one in `assets/shaders` while the game runs
and it updates. If it does not compile, the error is logged and the old one stays.

### Levels

A level is a text file with one entity per line:

```
player 0 1 0
platform 0 -0.5 -4   size=8,1,16
gem -2 0.7 -4
platform 0 -0.5 -9.1 size=4,1,4 to=0,-0.5,-19 speed=4 pause=2
goal 0 0.05 -37
```

The editor writes these, but a text editor works as well. Mistakes are reported with
their line number. The whole format is in [projects/README.md](projects/README.md).

### The bot

`games/marble/world.cpp` has all the rules of the marble game and knows nothing about windows or graphics.
So a test can run a full level in a few milliseconds, with a bot that follows the
waypoints in the level file. It plays by the same rules and input as a person. If a
change to the physics or a level makes it impossible to finish, the tests fail. The
bot also plays behind the title screen.

## Project layout

```
engine/            the engine, knows nothing about the games or the editor
  vec_math.h         vectors, quaternions, matrices
  ecs.h              entities and components
  components.h       transform, collider, rigid body, material, light
  physics.*          collision and solver
  level.*            builds entities from a scene, the basic kinds
  scene_file.*       reads and writes scenes
  prefab.*           fills prefabs into scenes
  project.*          project folders
  script.*           runs lua scripts
  particles.*        dust and sparks
  mixer.*  audio.*   adds sounds together, plays them
  stage.*            runs a game with a fixed time step
  renderer.h         what to draw
  renderer_gl.cpp    how opengl draws it
  mesh_data.*  assets.*  input.*  app.*
editor/
  document.*         the edited scene, selection and undo, without ui
  editor.*           projects, saving, playing
  panels.cpp         project list, scene tree, inspector, files, console
  viewport.cpp       camera, picking, arrows
  pictures.*         previews of projects and textures
  player.*           runs a project without the editor
games/             game_type.h, script/, sandbox/ and marble/
projects/          the sample projects, and the ones you make
assets/shaders/
web/shell.html     the page around the browser version
tools/             make the sample textures and sounds
tests/             one program, no framework
```

## Tests

```sh
ctest --test-dir build --output-on-failure
```

They cover the math, ECS, physics, files, scripts, sound, projects, input
and the editor's undo, compare the broad phase
with a brute force check, and let the bot finish all marble levels. For memory errors and
undefined behaviour, make a second build with `-DKILN_SANITIZE=ON`.

## Limits

- One selection at a time in the editor.
- No gamepad support yet.
- Everything is drawn, even off screen.
- Very fast objects can pass through thin ones, as there is no continuous collision.
- Only tested on Linux, and in Chromium for the browser version.
- The browser version keeps nothing: what you make there is gone when the tab closes.

What comes next is in [ROADMAP.md](ROADMAP.md).
