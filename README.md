# kiln

A small 3D game engine with its own editor, written in C++20. Build a scene, press
play, and it runs right there in the viewport.

![the kiln editor](docs/editor.webp)

The math, entity component system, physics, renderer and file formats are written
from scratch. SDL3 opens the window, OpenGL 3.3 talks to the GPU and
[Dear ImGui](https://github.com/ocornut/imgui) draws the editor's panels.

It comes with two sample projects:

| sandbox | marble |
|---|---|
| ![sandbox](docs/sandbox.webp) | ![marble](docs/level2.webp) |
| No rules, just physics. Fly around and throw balls at things. | A small game with three levels. Collect every gem to open the goal. |

## Features

- **Editor** with a 3D viewport, move and scale arrows, inspector, undo, files and a console
- **Play in the editor**, with pause and single steps, also with unsaved changes
- **Projects** made in the editor and stored as plain text
- **ECS** with sparse set storage and generational entity handles
- **Physics** with rolling, friction, bouncing, stacking, triggers and moving platforms
- **Renderer** with sun shadows, up to 8 point lights, instancing, fog, sky and a HUD
- **Fixed 120 Hz simulation** with interpolated rendering, so it behaves the same at any frame rate
- **Scenes** for menus and levels, and levels stored as plain text files
- **Input actions**, so the game asks for "jump" and not for a key
- **Assets** loaded once and shared, with shaders that reload while the game runs
- **Headless mode** that renders frames without a window
- **Pluggable games**: marble is one, and its levels are tested by a bot that plays them

## Build and run

You need CMake 3.20 or newer, Ninja, a C++20 compiler, SDL3 and the OpenGL
headers. CMake downloads Dear ImGui, pinned to one commit. It is developed and tested on Arch Linux, where that is:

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

Pick a project or make a new one. Click things to select them, drag the arrows to
move them, change the rest in the inspector and press F5 to play.

| key | action |
|---|---|
| left click | select |
| right drag | look around, with WASD and QE to fly |
| middle drag, wheel | pan, go closer |
| W, E | move tool, scale tool |
| F | focus the selection |
| Ctrl+D, Del | duplicate, delete |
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
    S --> G[game type<br>sandbox, marble, ...]
    G --> L[level<br>entities + physics]
    E -- edits --> F[scene file]
    F --> L
```

The editor never changes live entities. It edits the lines of the scene file in
memory and builds the level from them again after each change. That makes undo
simple, as every step is only a copy of that list, and what you see is always
exactly what gets saved. Comments in the file survive too.

A game can be shown in a window or in the editor's viewport without knowing which,
because both hand it a `Stage`.

**Adding a game** means implementing `GameType` from `games/game_type.h` and adding
it to the list in `game_type.cpp`. It lists its entity kinds and their keys, and
the add menu and inspector are built from that list.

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
   normal and a depth. Triggers, like gems, stop here and only report the touch.
4. **Solver.** Ten rounds of impulses push the bodies apart. The *total* impulse of
   each contact is clamped, not each round, which is what lets stacks settle.
   Friction is limited by how hard the surfaces press together (Coulomb).
5. **Positions** are moved, and a part of any overlap that is left gets corrected.

The marble is not faked: friction at the contact point really spins it. A test
checks that a sliding ball ends up rolling with 5/7 of its speed, as it should.

Moving platforms have infinite mass: they carry things along through friction but
nothing can push them.

### Rendering

Game code only sees `engine/renderer.h`, which has no OpenGL in it. All GL calls
are in `engine/renderer_gl.cpp`. A frame has up to five passes:

1. **Shadow.** The scene's depth as seen from the sun, into a 2048 x 2048 map. The map
   follows the camera in whole texels so shadow edges do not shimmer.
2. **Scene.** Blinn-Phong lighting with soft shadow edges, the 8 nearest point
   lights, fog and tone mapping. Objects with the same mesh are drawn with a single
   instanced call.
3. **Sky.** One triangle behind everything, filling the pixels that are still empty.
4. **Lines.** The grid and outlines of the editor.
5. **HUD.** Coloured rectangles. Text uses a 5x7 pixel font stored in the source.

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
  math.h             vectors, quaternions, matrices
  ecs.h              entities and components
  components.h       transform, collider, rigid body, material, light
  physics.*          collision and solver
  level.*            builds entities from a scene, the basic kinds
  scene_file.*       reads and writes scenes
  project.*          project folders
  stage.*            runs a game with a fixed time step
  renderer.h         what to draw
  renderer_gl.cpp    how opengl draws it
  mesh_data.*  assets.*  input.*  app.*
editor/
  document.*         the edited scene, selection and undo, without ui
  editor.*           projects, saving, playing
  panels.cpp         project list, scene tree, inspector, files, console
  viewport.cpp       camera, picking, arrows
  player.*           runs a project without the editor
games/             game_type.h, sandbox/ and marble/
projects/          the sample projects, and the ones you make
assets/shaders/
tests/             one program, no framework
```

## Tests

```sh
ctest --test-dir build --output-on-failure
```

They cover the math, ECS, physics, files, projects, input and the editor's undo, compare the broad phase
with a brute force check, and let the bot finish all marble levels. For memory errors and
undefined behaviour, make a second build with `-DKILN_SANITIZE=ON`.

## Limits and ideas

- Game logic is C++. Scripting in the editor would be the next big step.
- One selection at a time, and no parenting or prefabs.
- Boxes never rotate, only spheres do. Full rotation needs box-box contact manifolds.
- No textures, sound or gamepad support yet.
- Everything is drawn, even off screen. Frustum culling would fix that.
- Very fast objects can pass through thin ones, as there is no continuous collision.
- Only tested on Linux.
