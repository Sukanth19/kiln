# kiln

A small 3D game engine written from scratch in C++20, with a playable marble
game built on top of it. SDL3 opens the window and OpenGL 3.3 talks to the GPU.
Everything else is in this repo: the math, entity component system, physics,
renderer, level format and even the font.

![level 2, rolling towards a moving platform](docs/level2.webp)

| | |
|---|---|
| ![title screen](docs/title.webp) | ![level 1](docs/level1.webp) |
| ![level 3](docs/level3.webp) | **The game:** roll the marble, collect every gem to open the goal, ride the ferries, knock over the crates and stay away from anything red. |

## Features

- **ECS** with sparse set storage and generational entity handles
- **Physics** with rolling, friction, bouncing, stacking, triggers and moving platforms
- **Renderer** with sun shadows, up to 8 point lights, instancing, fog, sky and a HUD
- **Fixed 120 Hz simulation** with interpolated rendering, so it behaves the same at any frame rate
- **Scenes** for menus and levels, and levels stored as plain text files
- **Input actions**, so the game asks for "jump" and not for a key
- **Assets** loaded once and shared, with shaders that reload while the game runs
- **Headless mode** that renders frames without a window
- **A bot** that plays every level as part of the tests

## Build and run

You need CMake 3.20 or newer, Ninja, a C++20 compiler, SDL3 and the OpenGL
headers. It is developed and tested on Arch Linux, where that is:

```sh
sudo pacman -S cmake ninja gcc sdl3 libglvnd
```

Then:

```sh
git clone https://github.com/Sukanth19/kiln.git
cd kiln
cmake -G Ninja -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/marble
```

### Controls

| key | action |
|---|---|
| W A S D | roll |
| space | jump |
| mouse, arrow keys, Q and E | look around |
| R | restart, also reloads the level file |
| F3 | stats |
| escape | back to the title, or quit from there |

### Options

```sh
./build/marble --level 2             # skip the title
./build/marble --level 2 --bot       # watch the bot play
./build/marble --assets my_assets    # use another asset folder
./build/marble --level 1 --bot --capture 130 shot.bmp   # render frame 130 without a window
```

## How it works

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
instead of trying to catch up. See `engine/app.cpp`.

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
are in `engine/renderer_gl.cpp`. A frame has four passes:

1. **Shadow.** The scene's depth as seen from the sun, into a 2048 x 2048 map. The map
   follows the camera in whole texels so shadow edges do not shimmer.
2. **Scene.** Blinn-Phong lighting with soft shadow edges, the 8 nearest point
   lights, fog and tone mapping. Objects with the same mesh are drawn with a single
   instanced call.
3. **Sky.** One triangle behind everything, filling the pixels that are still empty.
4. **HUD.** Coloured rectangles. Text uses a 5x7 pixel font stored in the source.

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

Edit one and press R in the game to see it. Mistakes are reported with their line
number. The whole format is in [assets/levels/README.md](assets/levels/README.md).

### The bot

`game/world.cpp` has all the rules and knows nothing about windows or graphics.
So a test can run a full level in a few milliseconds, with a bot that follows the
waypoints in the level file. It plays by the same rules and input as a person. If a
change to the physics or a level makes it impossible to finish, the tests fail. The
bot also plays behind the title screen.

## Project layout

```
engine/            the engine, knows nothing about marbles
  math.h             vectors, quaternions, matrices
  ecs.h              entities and components
  components.h       transform, collider, rigid body, material, light
  physics.*          collision and solver
  renderer.h         what to draw
  renderer_gl.cpp    how opengl draws it
  mesh_data.*        cube, sphere and the obj parser
  scene_file.*       level file parser
  assets.*  input.*  app.*
game/              the marble game
  world.*            components, rules and spawning
  bot.*              plays the levels
  play_scene.*       camera, controls, hud, title
assets/            shaders, meshes, levels
tests/             one program, no framework
```

It builds as layers: `kiln_core` (no window needed), `kiln` (adds SDL and OpenGL),
`marble_rules` (the game without graphics) and `marble`.

## Tests

```sh
ctest --test-dir build --output-on-failure
```

They cover the math, ECS, physics, file parsers and input, compare the broad phase
with a brute force check, and let the bot finish all levels. For memory errors and
undefined behaviour, make a second build with `-DKILN_SANITIZE=ON`.

## Limits and ideas

- Boxes never rotate, only spheres do. Full rotation needs box-box contact manifolds.
- No textures, sound or gamepad support yet.
- Everything is drawn, even off screen. Frustum culling would fix that.
- Very fast objects can pass through thin ones, as there is no continuous collision.
- Only tested on Linux.
