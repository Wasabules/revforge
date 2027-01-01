# Revforge voices on a phone

*[Version française](README.fr.md)*

A small Android app that plays several cars at once, each computed by its own thread, and measures what that costs. In a browser, every voice
goes through a single audio thread; a native program can give each car its own. On your device, the app tells what a voice costs, how many cars
hold, and what threads and detail levels bring.

No permission, no network access, no recorded sound: everything is simulated on the spot, and the bench result only leaves if you share it.

| Folder | |
| --- | --- |
| `engine/` | the audio engine, in portable C++: one voice per car, its lead in a lock-free ring buffer, the mix and its limiter, the bench |
| `cli/` | the same engine and bench from the command line, without a phone or a sound card |
| `app/` | the app: Java without dependencies, AAudio |
| `tests/` | the engine's tests |

## Build

You need the Android SDK (`ANDROID_HOME`, `~/Android/Sdk` by default) with NDK 27.1.12297006, build-tools 36.0.0 and platform android-36, Java 17
or later, CMake, Ninja and Python 3. No Gradle, no download.

```bash
android/build.sh          # android/build/revforge-voices.apk; ABIS="arm64-v8a" for a single architecture
```

The APK is signed with Android's debug key: good for installing it yourself, not for publishing.

## Install

Copy the APK to the phone and open it (Android asks you to allow installs from that source), or, with the phone plugged in:
`adb install -r android/build/revforge-voices.apk`. Android 8.0 or later.

## Use

Pick a car, *Start*, then slide your thumb on the throttle: its height is how far the pedal goes. The other cars drive themselves around you.
The sound stops when you leave the app.

The live measurements:

- **Share of a core**: the processor time a voice takes, over the duration of the sound it renders. At 100 %, a core does nothing else. A lightly
  loaded device slows its cores down, and the share rises accordingly; the bench measures at full speed.
- **Worst block**: the longest computation of a 128-sample block (2.7 ms of sound) over the last second, and the core that did it.
- **Missed blocks**: the times the output asked a voice for sound when it had no lead left. **Output gaps**: those the system counted, mostly when
  a single thread does everything. Both can be heard.
- **Buffer** and **threads ahead**: the output's delay, and what each thread computes in advance. Both start short and grow at each miss; their sum
  is the delay between the pedal and the sound.

The bench (*Measure this device*, under a minute, silent) gives the cost of a voice for four cars, at each detail level, on a fast core, then the
number of cars that hold in real time without a miss, from 1 to 16: with a single thread, then one per car. "On 4 wheels" is a game's voice, with
the vehicle brick and the sounds of its tyres. A hot phone, or one saving power, holds fewer cars.

## Try it without a phone

```bash
cmake -S android -B android/build/host -G Ninja && cmake --build android/build/host
android/build/host/revforge-voices bench
android/build/host/revforge-voices play --car v8_cross_plane --cars 4 --threads off --wav test.wav
android/build/host/revforge-voices-tests
```

`-DREVFORGE_SANITIZE=thread` or `address,undefined` builds everything under the sanitizer. A simulated audio callback (4 ms blocks, two ahead)
stands in for the sound card; on a computer busy with something else, the number of cars a single thread holds varies a lot from run to run.
