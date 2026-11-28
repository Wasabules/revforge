# Using Revforge in a game

*[Version française](integration.fr.md)*

Revforge simulates a car and the sound of its engine. This page is for those who want to put it in a game: the bricks, the
threads, how to listen, the dry tracks for a spatializer of your own, the car file format, what it costs, and its limits.

The interface is C (`core/include/revforge.h`), stable from one ABI version to the next; it is also a WebAssembly module and
an npm package (`packages/revforge`). The C++ classes behind it (`revforge/car.hpp`, `engine_sound.hpp`, `driving_model.hpp`)
are installed too, without any stability promise.

## The bricks

The plan: in a game, the game's own physics engine keeps the body (a rigid body), and Revforge takes everything that turns and
touches the road. The physics runs in the game thread, the sound alone in the audio thread. Three bricks, usable separately:

| Brick | What it does | Status |
| --- | --- | --- |
| **Sound** | For a game that already has its car physics: rpm, load, throttle, gear, boost, cut → audio. | `revforge_sound` + `revforge_sound_set_input` |
| **Powertrain** | Engine, turbo, clutch, gearbox, differential, coupled to wheels owned by the game. | Stage 2: names reserved in `revforge.h` |
| **Vehicle** | Combined-slip tyres, suspension, steering, brakes. | Stage 3: prefix `revforge_vehicle_` reserved |

Until stage 2, `revforge_car` is the whole car of the Revforge site: engine, turbo, clutch, gearbox, tyres, a straight road,
and its sound. A game can drive it with pedals and read its state; its speed is that of its own straight road.

### The planned coupling contract (stage 2)

At each game step, in the game thread: the game gives the angular speed of each driven wheel (rad/s) and its vertical load
(N); Revforge advances its fixed internal step (1 ms) and returns the drive torque at each hub (N·m), which the game applies to
its wheels. Reserved: `revforge_car_set_wheels`, `revforge_car_wheel_torques`, `REVFORGE_DRIVER_EXTERNAL_WHEELS` (8), and the
fields that will be added at the end of `revforge_car_state`.

## Building and linking

**Native, CMake.** Build and install, then find the package:

```bash
cmake -S . -B build -G Ninja && cmake --build build
cmake --install build --prefix /opt/revforge
cmake -S examples/cpp -B build-example -DCMAKE_PREFIX_PATH=/opt/revforge && cmake --build build-example
./build-example/minimal car.wav hot_hatch_na
```

```cmake
find_package(revforge 0.1 REQUIRED)
target_link_libraries(my_game PRIVATE revforge::revforge)
```

The library is static, C++20, without exceptions in its interface and without dependencies. It is compiled with
`-ffp-contract=off -fno-fast-math` (propagated to its users): the same sound to the bit on every platform.

**WebAssembly, npm.** `packages/revforge/build.sh` (Emscripten) builds `revforge.wasm` into the package; `npm test` runs its
checks under node. The package is prepared, marked `private`, and not published.

```js
import { loadRevforge, createRevforgeNode } from 'revforge';
const revforge = await loadRevforge();                 // revforge.wasm next to index.js
const car = revforge.createCar({ preset: 'hot_hatch_turbo', sampleRate: 48000 });
```

Two examples: `examples/cpp/minimal.cpp` (a car that starts, revs and drives, written to a WAV) and `examples/web`
(`index.html`: a car driven with the keyboard, everything in the AudioWorklet like the site; `decoupled.html`: physics in the
page, sound in the worklet, and a trackside camera). Open them through a local server from the repository root, for example
`python3 -m http.server` then `http://localhost:8000/examples/web/`, after `packages/revforge/build.sh`. Once pushed, the
`Site` workflow publishes them under `example/`.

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
`revforge_car_sound_frame` → `revforge_sound_push_frame` at each step (352 bytes), and `revforge_car_sound_setup` →
`revforge_sound_push_setup` whenever `revforge_car_generation` changes (1.7 KB). In the browser, the npm package does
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
game's), at any time, even during a render: it takes effect at the next one. `revforge_sound_level_dba` and
`revforge_sound_set_volume` work from anywhere. `revforge_sound_render` does not allocate and takes no lock (checked by a test).
The sound of a car (`revforge_car_sound`) lives in its car's thread and refuses `push`.

## Listening

The listening position is in the car's frame: metres, on the ground at the centre of the car; x forward, y left, z up. A
camera of the world gets there by the inverse of the car's pose.

- **Ready-made positions** (`revforge_sound_set_listener`): outside behind, cabin, under the bonnet, front, side, far, at the
  tailpipe. The head glides there, as on the site.
- **A game's camera** (`revforge_sound_set_listener_pose`): position, gaze (`forward`), top of the head (`up`), and `seconds`.
  Given at each frame with the frame's duration, the head goes there in a straight line at constant speed: the relative speed is
  the real one, Doppler included, with no ceiling (`setListenerPosition` glides at 15 m/s at most). A trackside camera hears a
  pass at 200 km/h with its Doppler. A null `forward`: the head looks at the car, as in ready-made positions. The orientation
  places the ears in three dimensions: turning the head swaps them.
- **A camera cut** (`seconds` 0): a 30 ms crossfade between the former listening point and the new one, without a click;
  crossing into the cabin takes the same 30 ms. A cut is never lost, even if another pose follows it before the render.

The level stays physical from end to end: nothing compensates for a position, a body or an exhaust; only the loudness mapping
after the level meter (`revforge_tone_gain`) brings the real level towards the output. The dB(A) read is an estimate. Without
these calls, nothing changes: the default listening is that of the site and the fingerprints are unchanged. Limit: delays
stop growing beyond about 65 m (0.2 s).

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
| `ROAD` | tyres and wind |
| `WHEEL_FRONT_LEFT`, `WHEEL_FRONT_RIGHT`, `WHEEL_REAR_LEFT`, `WHEEL_REAR_RIGHT` | each wheel: squeal, kerbs, gravel, grass, bottoming. Silent until a vehicle model gives its wheels (`EngineSound::setChassis`, carried by `SoundDrive::hasChassis`; see "The sounds of the chassis" in docs/model.md) |

Measured levels at 1 m (RMS over one second, in neutral): idle 0.02 to 0.5 Pa (60 to 87 dB); full load at the limiter 0.8 to
4 Pa (92 to 107 dB) on stock and sporty exhausts, up to 60 Pa (129 dB) on a straight-piped V10, with pop peaks of several
hundred pascals. Recommended gain: a fixed 0.02 (1 Pa → −34 dBFS) before the spatializer's distance attenuation, with a limiter
on the bus; or, to reproduce Revforge's own loudness mapping, multiply the spatialized result by `revforge_tone_gain(level at the
listener in dB(A))` (0.38 at 80 dB, 0.09 at 100 dB). Not in the tracks: the structure-borne path through the engine mounts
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
- Unknown keys are ignored. Integer fields refuse a fraction; numbers are read without locale and rounded once to float.
- Bounds: 1 to 16 cylinders, 0 to 8 gears, strictly positive sizes and mass.
- Errors come back as a code (`REVFORGE_ERROR_JSON_*`), a line, a column and a message in English, for example
  `line 4, column 17: unknown value "steam" for "aspiration" (expected natural, turbo, supercharger)`.

## What it costs

Measured on the development machine (12 cores, shared with other work at the time: best of three runs), 30 s of autopilot
driving (`revforge-render --scenario lap` natively, `tools/bench_library.mjs` for WebAssembly under node), blocks of 128 samples
at 44.1 kHz, physics included, on one core; in brackets, the share of one core that real time takes. WebAssembly costs about a
quarter more than native:

| Car | Native mono | Native stereo | WebAssembly (node) mono | WebAssembly stereo |
| --- | --- | --- | --- | --- |
| `city_14` | 0.99 s | 1.10 s | 1.22 s (4.1 %) | 1.35 s (4.5 %) |
| `v8_cross_plane` | 1.55 s | 1.72 s | 1.92 s (6.4 %) | 2.09 s (7.0 %) |

Memory per car: about 1.3 MB with its sound (the delay lines of the ten sources take 640 KB at 48 kHz; the cabin and exhaust
convolutions most of the rest), about 20 KB without sound (physics only), plus its memo when the engine has expensive tables
(a few to a few tens of kilobytes). The library's WebAssembly module has a fixed memory of 16 MB, without growth: about twelve
cars with sound, or hundreds without (`REVFORGE_LIBRARY_MEMORY_MB` at configure time to change it). Configuring a car (creating
it, changing its engine) costs from under a millisecond to some tens of milliseconds (a calibrated boost control): do it outside
the audio thread when you can.

## Limits

- Stage 2 (external wheels) and stage 3 (vehicle) are not written: until then, the car rolls on its own straight road.
- The decoupled sound is one physics state late, by design; at a 128-sample physics step it is exact.
- The sound-only brick reconstructs the gearbox shafts from rpm, gear and speed: no synchro, no gear impacts beyond the
  selector clicks counted from gear changes.
- A memo belongs to one car and one thread. Copying a `DrivingModel` (C++) shares the original's memo: keep the copy in the
  same thread. A configuration without memo (direct calls of the C++ free functions) recomputes everything at each call: right,
  but slow; link it to a `Memo` (`config.engine.memo.memo = &memo`).
- Creating and configuring allocate; only `revforge_sound_render*` and `revforge_car_process` once configured are real-time.
- The interface uses no exceptions; out of memory aborts in WebAssembly (no exceptions there), and returns NULL (or `REVFORGE_ERROR_MEMORY`) natively.
- The listening delays saturate beyond about 65 m.
- The sound is judged by ear: measurements and tests do not say whether it sounds right.
