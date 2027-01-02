# Using Revforge in a game

*[Version française](integration.fr.md)*

Revforge simulates a car and the sound of its engine. This page is for those who want to put it in a game: the bricks, the
threads, the powertrain on a game's wheels, the vehicle brick under a game's body, how to listen, the dry tracks for a spatializer
of your own, the car file format, the test track, the native and WebAssembly parity, what it costs, and its limits.

The interface is C (`core/include/revforge.h`), stable from one ABI version to the next; it is also a WebAssembly module and
an npm package (`packages/revforge`). The C++ classes behind it (`revforge/car.hpp`, `engine_sound.hpp`, `driving_model.hpp`)
are installed too, without any stability promise.

## The bricks

The plan: in a game, the game's own physics engine keeps the body (a rigid body), and Revforge takes everything that turns and
touches the road. The physics runs in the game thread, the sound alone in the audio thread. Three bricks, usable separately:

| Brick | What it does | Interface |
| --- | --- | --- |
| **Sound** | For a game that already has its car physics: rpm, load, throttle, gear, boost, cut → audio. | `revforge_sound` + `revforge_sound_set_input` |
| **Powertrain** | Engine, turbo, clutch, gearbox, differentials, four wheels and their brakes, under a body owned by the game. | `revforge_car_set_wheels`, `revforge_car_step_wheels`, `revforge_car_wheel_torques` |
| **Vehicle** | Everything under the sprung body: the powertrain, combined-slip tyres (TMeasy), suspension, steering, brakes, ABS, traction and stability control, air. Plus a reference chassis that drives on its own. | `revforge_vehicle_*`, `revforge_terrain_*` |

`revforge_car` is also the whole car of the Revforge site: engine, turbo, clutch, gearbox, tyres, a straight road, and its
sound. A game can drive it with pedals and read its state; its speed is then that of its own straight road.

All three run natively and in WebAssembly with the same result to the bit, sound and states (see "Parity" below).

## Building and linking

**Native, CMake.** Build and install, then find the package:

```bash
cmake -S . -B build -G Ninja && cmake --build build
cmake --install build --prefix /opt/revforge
cmake -S examples/cpp -B build-example -DCMAKE_PREFIX_PATH=/opt/revforge && cmake --build build-example
./build-example/minimal car.wav hot_hatch_na
```

```cmake
find_package(revforge 0.2 REQUIRED)
target_link_libraries(my_game PRIVATE revforge::revforge)
```

The library is static, C++20, without exceptions in its interface and without dependencies. It is compiled with
`-ffp-contract=off -fno-fast-math` (propagated to its users): the same sound to the bit on every platform.

**WebAssembly, npm.** `packages/revforge/build.sh` (Emscripten) builds `revforge.wasm` and `revforge-simd.wasm` into the package;
`npm test` runs its checks under node. The package is prepared, marked `private`, and not published.

```js
import { loadRevforge, createRevforgeNode } from 'revforge';
const revforge = await loadRevforge();                 // revforge-simd.wasm or revforge.wasm, next to index.js
const car = revforge.createCar({ preset: 'hot_hatch_turbo', sampleRate: 48000 });
```

Both modules give the same sound, bit for bit. `revforge-simd.wasm` uses WebAssembly's vector instructions (Chrome 91, Firefox 89,
Safari 16.4): a voice costs about a third less there. Without an argument, `loadRevforge`, `wasmBytes` and `createRevforgeNode` take
the one the browser can read; with your own addresses, `supportsSimd()` tells you.

Examples: `examples/cpp/minimal.cpp` (a car that starts, revs and drives, written to a WAV) and `examples/web`
(`index.html`: a car driven with the keyboard, everything in the AudioWorklet like the site; `decoupled.html`: physics in the
page, sound in the worklet, and a trackside camera; `track.html`: the test track of the vehicle brick, below). Open them through a
local server from the repository root, for example `python3 -m http.server` then `http://localhost:8000/examples/web/`, after
`packages/revforge/build.sh` (and `npm ci` in `web/` for the track's three.js). Once pushed, the `Site` workflow publishes them
under `example/`. Their Playwright specifications, muted, run from `web/`:
`REVFORGE_PW_PORT=4175 npx playwright test -c ../examples/web/playwright.config.mjs`.

## Versions

`REVFORGE_VERSION` and `REVFORGE_ABI_VERSION` are in the header; `revforge_version()` and `revforge_abi_version()` say those of
the loaded library. The ABI changes when a signature, a public structure or the byte format changes in a way that a program
built earlier cannot handle. A structure that begins with `size` grows without changing the ABI: the caller sets `size` to its
own `sizeof`, and the library reads and writes only that much. The bytes exchanged in decoupled mode carry a magic number and
the ABI: bytes from another version are refused (`REVFORGE_ERROR_VERSION`).

## Threads

Nothing is global: each handle is independent, two cars with the same inputs sound the same to the bit, whether others exist
or not and whatever the rendering order (`tests/library_test.cpp`). The expensive calculations of a car (cam tables, knock
map, supercharger sizing, two-stroke cycle) are kept in its own memo, never shared.

**One thread.** `revforge_car_process(car, left, right, frames)` advances the physics by the duration of the block, then renders
it. This is what the site does, to the bit; the physics then advances in blocks of the audio callback (128 samples in an
AudioWorklet). All calls of a car from the same thread, or synchronized by the game.

**Two threads (decoupled).** The game thread owns a car without sound (`sample_rate` 0) and advances it at its own rate
(`revforge_car_step(car, dt)`, fixed internal step of 1 ms: the result does not depend on `dt`). The audio thread owns a
`revforge_sound` and renders (`revforge_sound_render`). After each physics step, the game thread passes the state over:

```c
revforge_car_step(car, dt);
revforge_sound_push_car(sound, car);       /* game thread: state, and the configuration if it changed */
...
revforge_sound_render(sound, left, right, frames);   /* audio thread */
```

The passage goes through mailboxes without locks or allocation (`revforge/mailbox.hpp`, a triple buffer: the writer never
waits, the reader takes the latest complete state; intermediate states it did not read in time are dropped). The sound joins
each state in a straight line over the physics time that separates it from the previous one (`SoundDriveFollower`): it is at
most one state late, and never jumps. Discrete events (cut, gear, starter) take effect at the state that carries them;
cumulative ones (gear impacts and selector moves) are counted, so none is lost when states are dropped. When the physics
advances in 128-sample steps, the decoupled sound is that of `revforge_car_process`, to the bit.

When the two sides do not share memory (two WebAssembly modules, two processes), the state goes as bytes:
`revforge_car_sound_frame` → `revforge_sound_push_frame` at each step (712 bytes, the four wheels of the chassis sounds
included), and `revforge_car_sound_setup` → `revforge_sound_push_setup` whenever `revforge_car_generation` changes (2168 bytes).
A vehicle does the same with `revforge_vehicle_sound_frame` and `revforge_vehicle_sound_setup`. In the browser, the npm package does
this with plain messages, without `SharedArrayBuffer`, which GitHub Pages cannot enable (no COOP/COEP headers):

```js
const sound = await createRevforgeNode(context, { mode: 'sound' });   // the worklet: sound only
sound.connect(context.destination);
const car = revforge.createCar({ preset: 'v10_open' });               // the page: physics only
setInterval(() => { car.step(1 / 120); sound.follow(car); }, 1000 / 120);
```

**Sound alone.** For a game with its own physics: `revforge_sound_create(preset, rate)` then, at each game step,
`revforge_sound_set_input` with rpm, throttle, load (share of full-load torque at that rpm), turbo boost (share of the configured
pressure), gear, clutch, speed and tyre slip, and the cut and starter flags. What is not given, the sound derives from the rpm:
the boost makes the turbo whistle and blow-off. The gearbox whine follows its shafts, reconstructed from rpm, gear and road
speed; its torque from the load.

Rules: `revforge_sound_render*` from the audio thread only; everything else on a `revforge_sound` from one other thread (the
game's), at any time, even during a render: it takes effect at the next one. `revforge_sound_level_dba`, `revforge_sound_pops` and
`revforge_sound_set_volume` work from anywhere. `revforge_sound_render` does not allocate and takes no lock (checked by a test).
The sound of a car (`revforge_car_sound`) lives in its car's thread and refuses `push`.

**Flames.** Overrun pops are born in the sound, not in the physics: `revforge_sound_pops` returns how many there have been and the force
of the last one, to be read after a render (`pops` on a voice, `onpop` on a `RevforgeNode`). Without a render there are none; the exhaust
outlets are the sources `REVFORGE_SOURCE_EXHAUST_A` and `_B` (`revforge_sound_source_position`).

## The powertrain on a host's wheels

The game keeps the body and its collisions; Revforge takes the engine, clutch, gearbox, differentials, the four wheels and their
brakes ("The wheels of a host" in docs/model.md has the contract, what is held during sub-steps, and the validation). Once:

```c
revforge_car* car = revforge_car_create("hot_hatch_turbo", 48000, NULL);   /* 0: no sound, for the decoupled mode */
revforge_car_set_wheels(car, REVFORGE_WHEEL_LINK_TYRE);   /* Revforge's tyres; ..._TORQUE: the game's tyres */
revforge_car_crank(car);
```

Then at each game step, **before** the game's own physics step, so that the force arrives in the same step:

```c
revforge_wheels_step in = {.size = sizeof in, .dt = dt, .body_mass_kg = mass, .body_speed_ms = forward_speed,
                           .body_gravity_ms2 = -9.81 * sin_pitch, .throttle = t, .brake = b};
for (int i = 0; i < REVFORGE_WHEELS; i++) {       /* front left, front right, rear left, rear right */
    in.wheels[i].load_n = wheel_load[i];         /* load transfer included: the game knows it */
    in.wheels[i].contact_ms = contact_speed[i];  /* along the wheel, positive forward */
    in.wheels[i].surface_grip = 1.0;             /* share of dry asphalt */
}
revforge_car_step_wheels(car, &in);
revforge_wheel_torques out = {.size = sizeof out};
revforge_car_wheel_torques(car, &out);
apply_force_along_car(out.body_force_n);         /* gravity excluded: the game applies it */
```

| Input (`revforge_wheels_step`) | Unit | Note |
| --- | --- | --- |
| `dt` | s | the game's step, 1/60 to 1/240 s in practice; Revforge sub-steps at 1 ms and keeps the remainder |
| `body_mass_kg`, `body_speed_ms`, `body_gravity_ms2` | kg, m/s, m/s² | the body, of which Revforge integrates a longitudinal copy during its sub-steps (without it, a stiff tyre against a frozen body beats at low speed) |
| `throttle`, `brake`, `handbrake`, `flags` | 0 to 1 | `REVFORGE_CONTROL_IGNITION_OFF`; the lever by `revforge_car_set_selector`, a manual's gears by `revforge_car_shift`, its clutch by `revforge_car_set_controls` |
| per wheel `load_n`, `contact_ms`, `surface_grip` | N, m/s, — | |
| `TORQUE`: `reaction_nm`, `reaction_nm_per_rad`, `reaction_max_nm` | N·m, N·m·s/rad, N·m | the torque the ground opposes to the wheel at the wheel speed returned last step, its slope, its bound μ·N·r |

| Output (`revforge_wheel_torques`) | Unit | Note |
| --- | --- | --- |
| `body_force_n` | N | the mean longitudinal force of the four tyres on the body over the step: apply it |
| `body_speed_ms` | m/s | the copy's speed at the end of the step: the game sees whether it drifted |
| per wheel `force_n`, `omega`, `slip_ratio`, `drive_nm`, `brake_nm` | N, rad/s, —, N·m | for a game that draws or applies per wheel |

`revforge_car_get_state` gives the rest (rpm, gear, boost…), `car_speed_ms` signed (negative in reverse), the `REVFORGE_STATE_WHEELS`
and `REVFORGE_STATE_REVERSING` flags. The sound follows as usual: `revforge_car_render` in the same thread, or
`revforge_sound_push_car` for another one. Another driver (`revforge_car_set_driver`) gives the car back to its own straight road
at the host's speed.

## The vehicle brick

The game keeps the **sprung body**, a rigid body with six degrees of freedom; Revforge takes everything below it: the powertrain
above, and four wheels with their travel, combined-slip TMeasy tyres and their carcass, springs, dampers, anti-roll bars, bump
stops, steering with Ackermann and kinematics & compliance, brakes with ABS, traction and stability control, aerodynamic drag and
lift. "The vehicle dynamics" in docs/model.md says what is modelled, from which sources, and how it was validated.

Frames: the world is the game's, **z up** (convert your axes at the boundary); the body frame is ISO 8855 (x forward, y left,
z up), its origin at the sprung centre of gravity; metres, seconds, newtons, radians. Wheels: front left, front right, rear left,
rear right.

**At mount time.** Create it from a preset or a JSON file, with a body and tyres if you want others (`REVFORGE_BODY_CAR` and
`REVFORGE_TYRE_BODY` keep those of the car), read what your rigid body needs, and place it:

```c
revforge_vehicle* v = revforge_vehicle_create("hot_hatch_turbo", REVFORGE_BODY_CAR, REVFORGE_TYRE_BODY, NULL);
revforge_vehicle_mount m = {.size = sizeof m};
revforge_vehicle_get_mount(v, &m);
body = create_rigid_body(m.sprung_mass_kg, m.inertia);     /* diagonal inertia, body frame: roll, pitch, yaw */
revforge_body_state start = {.position = {0, 0, m.ride_height_m}, .orientation = {1, 0, 0, 0}};
revforge_vehicle_place(v, &start);                         /* springs at equilibrium, wheels rolling at its speed */
```

`m.attachment[i]` (body frame) and `m.suspension_axis` (down) are where each wheel's ray starts and where it goes; `m.ray_length_m`
how far. The mount also gives the axles, tracks, tyre radii, travels, steering, the body's dimensions (to draw it), the driver's
head (`seat`) and `acoustic_offset` (below, for listening).

**At each game step**, before the game's physics step:

```c
revforge_vehicle_input in = {.size = sizeof in, .dt = dt};
in.body = state_of(body);                                  /* position, quaternion w x y z (body to world), velocities (world) */
for (int i = 0; i < REVFORGE_WHEELS; i++) {                /* a ray (or better a sphere cast) along the suspension axis */
    in.ground[i] = raycast(world_of(body, m.attachment[i]), world_dir(body, m.suspension_axis), m.ray_length_m);
}
in.controls.steering_wheel_rad = revforge_vehicle_assist_steering(v, stick_x, dt);  /* stick; keys: _assist_keys; a wheel: the angle */
in.controls.throttle = rt;
in.controls.brake = lt;
revforge_vehicle_step(v, &in);
revforge_vehicle_output out = {.size = sizeof out};
revforge_vehicle_get_output(v, &out);
add_force_at_centre_of_mass(body, out.force);              /* mean over the step, world frame, gravity excluded */
add_torque(body, out.torque);
/* then the game steps its physics, with its own gravity */
```

| Input (`revforge_vehicle_input`) | Note |
| --- | --- |
| `dt` | the game's step; Revforge sub-steps at 1 ms (16 or 17 at 60 Hz), keeps the remainder and stretches the last force over it, so the sum of the returned impulses is that of the sub-steps |
| `body` | the game's body at the start of its step. Revforge integrates a copy of it at 1 ms, re-synchronised at each step: its tyres see the body move. If a wall hits the body, the copy is wrong for one step, then catches up |
| `gravity` | the copy applies it; zero means (0, 0, −9.81). The game applies it alone to its body |
| `ground[i]` | `hit`, the plane under the wheel during the step (`point`, `normal`), its `velocity` (a moving platform), `surface` (`REVFORGE_GROUND_*`: its grip, rolling resistance and relief: the wheel follows a kerb's waves), a grip factor of the game's; `distance_m` is informative |
| `controls` | steering wheel angle (left positive), throttle, brake, handbrake, ignition. The lever and gears by `revforge_vehicle_set_selector`, `revforge_vehicle_shift` (or `revforge_vehicle_select_gear`, an H-pattern lever: straight to that gear), the clutch by `revforge_vehicle_set_clutch` (`revforge_vehicle_set_clutch_foot`: nothing eases it for the driver any more, the engine can stall). A gearbox refuses a gear against the motion above 2.5 km/h; `revforge_vehicle_set_counter_engage` raises that limit, to engage reverse while rolling forward |
| `wind` | optional, world frame |

| Output (`revforge_vehicle_output`) | Note |
| --- | --- |
| `force`, `torque` | to apply at the sprung centre of gravity: tyres, springs, dampers, bars, bump stops, air, the reaction of the engine and wheels |
| `body` | the copy at the end of the step: the game sees whether it diverged. For the reference chassis, the car itself |
| `acceleration` | of the body at the last sub-step (world) |
| `wheels[i]` | the corner's force on the body and its point; the wheel's centre (body frame, travel included), spin angle and speed, steer, camber; κ, α and the slip speeds; load, tyre forces, the **peak forces** the tyre can give at this load on this ground (its friction ellipse), aligning moment, share of grip used; travel, bump-stop force, the relief under it; drive and brake torques, brake pressure, ABS |
| `steering_torque_nm` | what the road sends back to the steering wheel, assistance deducted, steering friction included: force feedback |
| `aids_active`, `yaw_target`, `sideslip` | what ABS (`REVFORGE_AID_ABS`), traction control and stability control are doing, the yaw target and the sideslip angle |
| `steering_wheel_rad`, `time_s` | the angle the step received, the physics time |
| `rider` | the rider of a motorcycle (`revforge_rider_state`); zeros on a car |

`revforge_vehicle_get_car_state` reads the engine and gearbox as for a car. `revforge_vehicle_set_aids` switches ABS, traction
control (by the brakes; the engine's is a setting of the ECU, `tractionControl`) and stability control on or off;
`revforge_vehicle_set_steering_assist(v, 0)` switches the steering aids off for a steering wheel. When on, they turn an input into a
turn: `revforge_vehicle_assist_steering` for a stick (0.3 to 0.4 g at half, the limit at the end), `revforge_vehicle_assist_keys` for keys
(a short press corrects by 0.1 to 0.2 g; held, it turns ever more, up to the limit in 1.5 to 2 s), the steer angle bounded by the slip
angle of the front wheels and the rear caught when it slides (docs/model.md, "The steering aids"). Nothing allocates during a step, and a step returns the same result each
time. `revforge_vehicle_configure` puts another car under the same handle, at rest where the body was.

**A motorcycle, a Formula 1 car.** `REVFORGE_BODY_MOTORCYCLE` and `REVFORGE_BODY_FORMULA` (or the `bike_*` and `formula_*` presets) go
through the same calls. So does `REVFORGE_BODY_SCOOTER` (preset `scooter_50`), a motorcycle to the host in everything below. The Formula 1 car is a car. The motorcycle has a rider, without whom it would fall (docs/model.md, "The
motorcycle on the road"), and five things change for the host:

- `steering_wheel_rad` is then a **lean** (rad, positive to the left), not a steering wheel angle. The two assist functions already
  return it; without them, the game gives the lean it wants, and the rider limits it to what grip allows (`rider.lean_limit`);
- its two wheels are contacts 0 (front left) and 2 (rear left), in the plane of the body. Contacts 1 and 3 follow them, without
  load: neither draw them nor take a sound from them;
- the body really leans: its rigid body must be able to roll by 60° without its collision shape touching the ground, and nothing
  in the game should straighten it up;
- `rider` says where the rider is (upper body, foot on the ground, tucked in), the lean, the pitch and the bar angle: enough to draw
  them. `revforge_vehicle_set_rider_shift` moves their weight, back to wheelie, forward to lift the rear wheel;
- `REVFORGE_RIDER_FALLEN` in `rider.flags`: they fell, and nothing holds it any more. The game lets it slide, then stands it up
  again with `revforge_vehicle_place`. Switching `REVFORGE_AID_STABILITY` off makes it possible to go over backwards at full
  throttle, or over the bars under full braking.

**An integration with a physics engine.** The contract asks three things of the engine: a rigid body whose mass and inertia it
accepts as given (no shape-derived inertia), a force and a torque applied at its centre of mass during the coming step, and a ray
or shape cast against its world. In Unity, for example: in `FixedUpdate`, cast the four rays with `Physics.Raycast`, call
`revforge_vehicle_step` with the `Rigidbody`'s state converted to z up, then `AddForce(force)` and `AddTorque(torque)` in
`ForceMode.Force`; set `Rigidbody.inertiaTensor` and `centerOfMass` from the mount and keep `useGravity`. In Godot,
`_integrate_forces` of a `RigidBody3D` with `PhysicsDirectSpaceState3D.intersect_ray`; in Rapier or cannon-es, the same before
`world.step`. Applied one step late, the forces would arrive with a step of delay. `tools/library_trials.cpp` (`hosted`) is a
complete host in a hundred lines: semi-implicit Euler, the rays on a `revforge_terrain`, the camera that listens to the pass.

**The reference chassis.** Without a physics engine, the copy drives alone: `revforge_vehicle_step_alone(v, dt, &controls, terrain)`,
the ground probed at each millisecond. A terrain is a plane (`revforge_terrain_create_flat`, with a grade) or a height map given by
the caller (`revforge_terrain_create_heights`, bilinear; z = 0 outside it), with up to 32 rectangular patches of other surfaces on
top (`revforge_terrain_add_patch`, the last one wins). `revforge_terrain_probe` casts a ray on it, which a host can use for its
own rays. The validation tests and the test track drive this chassis.

**The sound of a vehicle.** A vehicle has no sound of its own: after each step, `revforge_sound_push_vehicle(sound, v)` from the
same thread passes the state of the engine, the gearbox and the four wheels (rolling, rubbing and squeal of the tyres, kerbs, gravel,
grass, bottoming), and the
configuration when it changed or comes from another vehicle; or the bytes, `revforge_vehicle_sound_frame` and
`revforge_vehicle_sound_setup` (when `revforge_vehicle_generation` changes), for a sound in another module. The listening pose is
in the car's acoustic frame (on the ground, at mid-length): from the body frame, add `m.acoustic_offset`. A world camera:

```c
/* rel = R(q)^-1 · (camera − body position) + acoustic_offset; the same rotation for its gaze and its up */
```

In JavaScript, `RevforgeVehicle` and `Terrain` wrap all this (`revforge.createVehicle`, `createFlatTerrain`, `createHeightTerrain`),
and `RevforgeNode.follow(vehicle)` sends the states to the AudioWorklet, chassis included:

```js
const vehicle = revforge.createVehicle({ preset: 'hot_hatch_turbo', body: 'coupe', tyre: 'sport' });
const terrain = revforge.createFlatTerrain({ surface: 'asphalt' });
terrain.addPatch(50, 80, -3, 3, 'kerb');
const sound = await createRevforgeNode(context, { mode: 'sound' });
let out;
// at each fixed physics step:
// On a keyboard: vehicle.assistKeys(key, 1 / 120), key being −1, 0 or 1.
vehicle.stepAlone(1 / 120, { throttle, brake, steeringWheelRad: vehicle.assistSteering(stick, 1 / 120) }, terrain);
sound.follow(vehicle);
out = vehicle.output(out);        // the same object, refilled
```

## Listening

The listening position is in the car's frame: metres, on the ground at the centre of the car; x forward, y left, z up. A
camera of the world gets there by the inverse of the car's pose.

- **Ready-made positions** (`revforge_sound_set_listener`): outside behind, cabin, under the bonnet, front, side, far, at the
  tailpipe, at the microphone of the noise check (50 cm from it, at 45°). The head glides there, as on the site.
- **A game's camera** (`revforge_sound_set_listener_pose`): position, gaze (`forward`), top of the head (`up`), and `seconds`.
  Given at each frame with the frame's duration, the head goes there in a straight line at constant speed: the relative speed is
  the real one, Doppler included, with no ceiling (`setListenerPosition` glides at 15 m/s at most). A trackside camera hears a
  pass at 200 km/h with its Doppler. A null `forward`: the head looks at the car, as in ready-made positions. The orientation
  places the ears in three dimensions: turning the head swaps them.
- **A player's volumes** (`revforge_sound_set_mix`, `setMix` in the npm package): a gain from 0 to 4 for each family of sounds
  (exhaust, intake, turbo, engine, transmission, tyres and wheels, wind), with a 50 ms fade. At 1, the default, the sound is the
  model's, bit for bit; any other value is a matter of taste, and the dB(A) level follows it.
- **Irregular frames**: a page or a game does not send its poses at perfect intervals, and the audio thread wakes up in bursts (32 ms
  is not rare in a browser): without a date, the ear's speed jumps, and the Doppler pitch trembles. Give each pose its date in `time`:
  the instant of what the frame shows (in seconds, above zero, on a clock that runs at the speed of time). The sound keeps the poses and
  travels along their path on its own clock, as late as their arrivals require (usually 40 to 70 ms), with a continuous speed from one
  pose to the next. Measured in a real game, at 145 km/h: the pitch was off by 45 cents sixteen times per second, and now follows the
  exact pitch within 5 cents. `seconds` then only says whether there is a cut (0). After a gap of more than a quarter of a second, the
  next pose is a cut. Without `time`, the pose takes `seconds`.
- **Perspective** (`revforge_sound_set_perspective`, `setPerspective`), from 0 to 1. The output narrows the gap between an idle and
  full throttle, which a loudspeaker cannot render. At 0, the default, it narrows what the head hears: a camera moving from 6 to
  17 m behind the car loses 7 dB(A) in reality, and 2 at the output. At 1, it narrows what the car makes, 1 m from it: distance,
  side and body are heard in full, several cars keep their levels relative to each other, and lowering a family does not raise the
  others. A game takes 0.7 to 1.
- **Level of detail** (`revforge_sound_set_detail`, `setDetail`), for a device that struggles or a distant car: `full`, the default, the
  model's sound bit for bit; `reduced`, the same causes computed at half the rate, with nothing above about 11 kHz, for about half the
  cost; `distant`, one tyre standing for four on top of that, for a car that is not the one being driven. It can change while driving,
  from any thread: the second computation prepares its exhaust line and cabin in small pieces, catches up with the first one, engines in
  phase, then a 60 ms crossfade swaps them. About 0.7 s in all, during which both run: going down first costs a little more. Asked before the
  first render, it applies at once. Below 32 kHz, no effect.
- **A camera cut** (`seconds` 0): a 30 ms crossfade between the former listening point and the new one, without a click;
  crossing into the cabin takes the same 30 ms. A cut is never lost, even if another pose follows it before the render.

The level stays physical from end to end: nothing compensates for a position, a body or an exhaust; only the loudness mapping
after the level meter (`revforge_tone_gain`) brings the real level towards the output. The dB(A) read is an estimate. Without
these calls, nothing changes: the default listening is that of the site and the fingerprints are unchanged. Limit: the memory of the
sound in flight. A voice (`revforge_sound_create`) hears the full Doppler up to 150 m, then it fades out, to about 225 m; the sound of
a car (`revforge_car_sound`) loses it at once at 110 m.

## A tunnel

`revforge_sound_render` gives what the head hears: in front of the car, the body hides the exhaust from it. The walls of a tunnel do receive it, and send it
back. A reverb fed with the sound already heard would thus lose a bang as soon as the camera is in front. `revforge_sound_render_around` renders the same two
ears, to the bit, and a third channel: what the car sends all around it, all its sources at 1 m, at the gain of the output, without the body's shadow or the
distance, but with the Doppler of this listening point. Feed it to the game's reverb, whose level then depends on the tunnel alone. In a browser:
`createRevforgeNode(context, { mode: 'sound', around: true })`, then `node.node.connect(echo, 1)`. A camera in the cabin hears it through the body: muffling
it is up to the game.

## Dry tracks per source

For a game that spatializes itself (FMOD, Wwise, Unity): `revforge_sound_render_sources` renders the ten sources of the car,
each in pascals at 1 m from it, in the day's air, as the mix receives them, before any path to the ear (directivity, body
masking, air, delay, ground, head, cabin). 1.0 is 1 Pa, i.e. 94 dB SPL. Place each one where
`revforge_sound_source_position` says, and let the spatializer apply distance (reference distance 1 m, inverse distance),
directivity and occlusion.

| Source | Where |
| --- | --- |
| `EXHAUST_A` | the (left) tailpipe |
| `EXHAUST_B` | second tailpipe of a dual system, silent otherwise |
| `INTAKE` | the air intake |
| `BAY` | the block, valvetrain, injection, turbo, through the bonnet |
| `UNDERFLOOR` | the line under the floor, the gearbox |
| `ROAD` | tyres and wind; with a vehicle, the wind alone: its tyres roll at their wheels |
| `WHEEL_FRONT_LEFT`, `WHEEL_FRONT_RIGHT`, `WHEEL_REAR_LEFT`, `WHEEL_REAR_RIGHT` | each wheel: rolling, rubbing and squeal of the tyre, kerbs, gravel, grass, bottoming. Silent until a vehicle model gives its wheels, except the squeal of driven wheels that spin (`wheel_slip_ms`, positive when they turn faster than the road): the vehicle brick (`revforge_sound_push_vehicle`, or its bytes), or `EngineSound::setChassis` in C++ (carried by `SoundDrive::hasChassis`; see "The sounds of the chassis" in docs/model.md) |

Measured levels at 1 m (RMS over one second, in neutral, both tailpipes together): idle 0.02 to 0.4 Pa (58 to 85 dB); full load at
the limiter 0.3 to 6 Pa (84 to 109 dB) on stock and sporty exhausts, 9 to 30 Pa (113 to 124 dB) with open valves or a straight pipe,
with pop peaks of several hundred pascals. Recommended gain: a fixed 0.02 (1 Pa → −34 dBFS) before the spatializer's distance attenuation, with a limiter
on the bus; or, to reproduce Revforge's own loudness mapping, multiply the spatialized result by `revforge_tone_gain(level at the
listener in dB(A))` (0.22 at 80 dB, 0.04 at 100 dB). Not in the tracks: the structure-borne path through the engine mounts
(which only reaches the cabin), the jet wind at the tailpipe, the cabin itself. The level meter does not advance in this mode.

## The car file format

A car is a JSON object, in the format of `presets/presets.json` (an array of such objects): `revforge_car_create_json`,
`revforge_sound_create_json`, `revforge_car_configure_json`. The same fields, enum values and defaults as
`scripts/gen_presets.py`, which turns that file into the compiled table; a test checks that every preset read at run time equals
the compiled one exactly.

```json
{
  "id": "my_turbo", "name": "My turbo", "description": "A tuned hatch.",
  "cylinders": 4, "layout": "inline", "displacementCc": 1984, "boreMm": 83, "redlineRpm": 6800,
  "exhaust": "sport", "aspiration": "turbo", "boostBar": 1.5, "pops": "light",
  "body": "compact", "massKg": 1400, "rimInch": 18, "drive": "all", "placement": "front", "insulation": "standard"
}
```

- Required: `id`, `name`, `description`, and the car (`body`, `massKg`, `rimInch`, `drive`, `placement`, `insulation`).
- Optional, with their defaults: every engine field (`cylinders` 4, `layout` inline, `displacementCc` 2000, `boreMm` 84,
  `redlineRpm` 6800, `exhaust` stock, `aspiration` natural, `boostBar` 1.0, `startTemp` warm…), `electric` (false), and the
  gearbox (`boxKind`, `boxGears`, `boxFamily`, `boxRatios` as `"3.3,1.94,1.31"`, `boxFinal`, `boxTeeth`…), whose zeros leave the
  choice to the builder.
- `tyre` (`touring`, `summer`, `sport`, `semislick`, `drag`): the grip of the tyres. Absent, touring ones for the car alone, those of
  the body style for the vehicle brick.
- `dragArea` and `downforceArea` (m²): what the air holds back and what it presses down. Absent or 0, those of the body style.
- For the vehicle brick only (`revforge_vehicle_create_json`): `abs`, `tcs` (traction control by the brakes), `esp` (booleans;
  absent, on). Neither the compiled presets nor the car and its sound depend on them.
- Unknown keys are ignored. Integer fields refuse a fraction; numbers are read without locale and rounded once to float.
- Bounds: 1 to 16 cylinders, 0 to 8 gears, strictly positive sizes and mass.
- Errors come back as a code (`REVFORGE_ERROR_JSON_*`), a line, a column and a message in English, for example
  `line 4, column 17: unknown value "steam" for "aspiration" (expected natural, turbo, supercharger)`.

## The test track

`examples/web/track.html` is the vehicle brick in a browser, without a game engine: its reference chassis in the library's
WebAssembly, on the track's height map, at a fixed 1/120 s step decoupled from the display by an accumulator (the picture
interpolates the body between two steps), and its sound in an AudioWorklet that follows each state (decoupled mode), the listener
at the camera. The scene is three.js, served from `web/node_modules` locally and copied next to the page on GitHub Pages (MIT
licence, joined): no CDN at run time.

**Opening it locally.** After `packages/revforge/build.sh` and `npm ci` in `web/` (for three.js), from the repository root:
`python3 -m http.server 8000`, then `http://localhost:8000/examples/web/track.html`. The sound starts at the first click or key.

**The track** (`examples/web/track/layout.js`, the single definition for the physics and the drawing): an asphalt pad in the
grass; a skidpad of 45.72 m radius (300 ft diameter) marked by cones; a slalom of ten cones 18 m apart; a braking zone with its
line and markers every 10 m; a surfaces lane with a kerb, gravel, grass, rumble strips, a 9 cm bump on the height map (for
bottoming) and a gravel trap at the end. Each surface is a Revforge `Ground`: the physics takes its grip, rolling resistance and
relief from it, the sound the noise of its tyres, its impacts, stones and grass. The smooth floor of a car park
(`REVFORGE_GROUND_SMOOTH_FLOOR`) grips like asphalt and squeals at much lower speed.

**The car**: a simple body with the dimensions of its body style (`BodySpec`, from the mount); four wheels placed by the brick's
outputs (centre with travel, steer, spin at the true speed; a blur disc takes over from the spokes above a few turns per frame);
the body takes the true pose, roll, dive and squat. A few presets, the body styles and the tyres can be chosen; *Reset* and *Go to*
place it at the start of each zone.

**Controls.** Keyboard: ↑/W throttle, ↓/S brake, ←→/AD steer (they ramp, like pedals), Space handbrake, X forward or reverse
(automatic), Q/E gear down and up (manual), C camera, P physics, R reset. Gamepad (Gamepad API, standard mapping): triggers for
throttle and brake (progressive), left stick to steer, LB/RB to shift, A handbrake, B forward or reverse, Y camera, X physics,
Start reset. Each aid can be switched off: ABS, traction control, stability control, and the steering assist of the gamepad and
keyboard (off: the command goes straight to full lock, as for a steering wheel). Automatic or manual gearbox.

**Cameras**: chase; cabin (the driver's head, tied to the body: it listens through the cabin); trackside, fixed, the nearest post
to the car (to hear a pass, Doppler included); free orbit (drag, wheel). A camera cut is a 30 ms crossfade for the ears.

**"Show the physics"**, drawn over the scene from what the simulation computes, nothing invented: each tyre's friction circle with
its current force (the tyre forces divided by the peaks it can give at its load, on its ground), its share of grip, α and κ; the
load and travel of each wheel (bump stop in amber); the g-g diagram of the body with three seconds of trail; the sideslip, the yaw
rate against the stability control's target; what ABS, traction and stability control are doing; ten seconds of steering wheel,
throttle, brake and gear; speed and rpm. The panel also gives the cost of a frame: physics per 60 Hz frame, rendering, and the
sound's share of real time in the worklet.

Its texts are in English by default, in French on demand (`revforge.lang` in the local storage, as on the site), from a small
dictionary of its own (`track/i18n.js`). `examples/web/tests` holds its Playwright specifications, muted.

## Parity

The vehicle and the host's wheels give the same sound and the same states, to the bit, natively and in WebAssembly:
`tools/check_library.mjs` replays the five scenarios of `tools/library_trials.cpp` (`revforge-trials`, which a test holds) through
the C interface from JavaScript (the reference chassis on a height map with kerb, gravel, grass, rumble strips and a bump, listened
from the cabin and from behind; under a 60 Hz host with a trackside listener; the host's wheels with Revforge's tyres and with the
host's own), and hashes the sound and the output structures step by step. It also runs the command line compiled to WebAssembly
(`revforge-render.wasm`, under node's WASI) on the `golden_vehicle_*` and `golden_host_*` fingerprints: the same hash as `ctest`,
and the same measurements (braking distance, lateral acceleration held, 0 to 100) as natively.

## What it costs

Measured on the development machine (12 cores, shared with other work at the time: best of five runs), 30 s of autopilot
driving (`revforge-render --scenario lap` natively, `tools/bench_library.mjs` for WebAssembly under node), blocks of 128 samples
at 44.1 kHz, physics included, on one core; in brackets, the share of one core that real time takes. WebAssembly costs 10 to
30 % more than native:

| Car | Native mono | Native stereo | WebAssembly (node) mono | WebAssembly stereo |
| --- | --- | --- | --- | --- |
| `city_14` | 1.13 s | 1.53 s | 1.46 s (4.9 %) | 1.65 s (5.5 %) |
| `v8_cross_plane` | 1.91 s | 2.10 s | 2.21 s (7.4 %) | 2.42 s (8.1 %) |

The vehicle brick, measured the same way (`tools/bench_library.mjs`): its reference chassis at 120 Hz costs 0.20 ms of
WebAssembly per 60 Hz frame (`hot_hatch_turbo`, `v8_cross_plane`), and 91 µs natively per 1/60 s step under the test host
("The vehicle dynamics" in docs/model.md); its decoupled sound, the four wheel sources and the chassis sounds included, takes 10.6
to 12.7 % of one core at 48 kHz in stereo (the car's sound alone, 5.5 to 8 %). The test track measures itself in the browser
(Playwright, headless, software rendering): physics 0.3 to 0.5 ms per 60 Hz frame, rendering 2 to 5 ms per frame, and the
worklet's sound 10 % (Firefox) to 26 % (Chromium) of real time, inflated by the software renderer sharing the cores. A vehicle
takes about 54 KB of the module, its sound the 2.4 MB of any voice.

Memory per car: about 1.6 MB with its sound (the delay lines of the ten sources, of the echo and of the all-round output take 768 KB at 48 kHz; the cabin and exhaust
convolutions most of the rest), 2.4 MB for a voice (`revforge_sound_create`), whose lines are twice as long, 1 to 1.4 MB more once a reduced computation has been asked for, about 30 KB without sound (physics only), plus its memo when the engine has expensive tables
(a few to a few tens of kilobytes). The library's WebAssembly module has a fixed memory of 24 MB, without growth: nine voices or a dozen
cars with sound, or hundreds without (`REVFORGE_LIBRARY_MEMORY_MB` at configure time to change it). Configuring a car (creating
it, changing its engine) costs from under a millisecond to some tens of milliseconds (a calibrated boost control): do it outside
the audio thread when you can.

## Limits

- The vehicle brick's tyre has no pressure, temperature or wear; no wet, snow or ice; no enveloping of a short obstacle; the
  ground under a wheel is held flat during the game's step. Its validation table (docs/model.md) shows where it stays from the
  measurements: grip-limited tests 5 to 18 % below.
- A motorcycle falls if pushed far enough: a kerb taken while leaning, full braking on ice. The gains of its rider were searched, not
  measured on anyone.
- A vehicle cannot change car without starting at rest (`revforge_vehicle_configure`); the host's wheels have no ABS.
- The decoupled sound is one physics state late, by design; at a 128-sample physics step it is exact.
- The sound-only brick reconstructs the gearbox shafts from rpm, gear and speed: no synchro, no gear impacts beyond the
  selector clicks counted from gear changes.
- A memo belongs to one car and one thread. Copying a `DrivingModel` (C++) shares the original's memo: keep the copy in the
  same thread. A configuration without memo (direct calls of the C++ free functions) recomputes everything at each call: right,
  but slow; link it to a `Memo` (`config.engine.memo.memo = &memo`).
- Creating and configuring allocate; only `revforge_sound_render*` and `revforge_car_process` once configured are real-time.
- The interface uses no exceptions; out of memory aborts in WebAssembly (no exceptions there), and returns NULL (or `REVFORGE_ERROR_MEMORY`) natively.
- The listening delays saturate: gradually beyond 150 m for a voice, at 110 m for the sound of a car.
- The sound is judged by ear: measurements and tests do not say whether it sounds right.
