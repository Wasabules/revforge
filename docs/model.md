> This is the English version of [`docs/modele.md`](modele.md), which is the reference if they differ.

# The model and its calibration

> **Dated figures.** Each section gives its figures as measured when it was written. Since then, the finishing work changed three defaults: the thermal network acts on a warm engine, the air-to-air intercooler is an ε-NTU core, and the tyre has a grip peak. The 0-100 km/h times of the sections before "The tyre, slip control and the start" assume the old tyre, without a peak; those of the current code are in that section's table, and the meetings between settings, re-measured after the finishing work was merged, in "When settings meet (2)". Since then again, this tyre's coefficients are those of a single published fit (TNO): the table, the tyre section, the meetings where the wheels spin and "The wheels of a host" are re-measured with them. Lastly, the sound: the exhaust pulse is now computed, from the cylinder to the line ("The exhaust pulse", "The manifold"), and the stock line, the outlets and the output level were redone with it. The levels and spectra of the sections that do not mention this computation predate it; those of "The exhaust", "The cabin", the anti-lag and the two-stroke are re-measured.

## Why simulate the gas path

A real engine is not periodic at all: each firing differs from the one before, and the exhaust is
turbulent. Two simpler models were tried and rejected by ear:

- impulses in a resonant tube: "a fart in a can" (« un pet dans une canette »);
- a sum of pure spectral lines, locked to the rotation: "a mosquito" (« un moustique »), too clean.

A third defect appeared while listening to a big V8: "a zipper being pulled up" (« une fermeture éclair qu'on monte »).
On the spectrogram, this was a fan of parallel lines, as strong at 3 kHz as at 300 Hz, and a timbre that rose with
the rpm. The real engines that were measured show something else: a few low lines, energy grouped in fixed bumps
below 600 Hz, and lines that fade gradually toward the highs. The chain described here follows from that observation, refined further down.

## What makes the car move

Nothing is entered by hand: everything starts from displacement, maximum rpm and aspiration.

1. **Torque.** A brake mean effective pressure (from 10.5 to 14.5 bar for a naturally aspirated gasoline engine,
   depending on maximum rpm), a breathing curve across the rpm range, a loss when piston speed exceeds 24 m/s, and the
   effect of the exhaust: a free-flowing line gains at the top and loses at the bottom.
2. **Turbo.** Its pressure is adjustable, above atmospheric pressure: 0.5 to 1.5 bar on the road, up to 2 bar on a
   production sports car, 3 bar and more in racing. Each bar adds 90% of a fill. The engine computer then holds torque
   constant: the plateau of turbo engines. The model ignores breakage and knock: nothing forbids 3.5 bar on a road
   engine. The time this pressure takes to arrive is computed: see "The turbo".
3. **Engine.** Inertia according to displacement, friction, pumping against a closed throttle (engine braking), a
   manifold that takes time to fill, idle control, starter.
   **Rev limiter:** combustion stops at maximum rpm and only resumes 4% lower, after at least 30 ms. The throttle stays
   open, so the engine only comes down on its friction: it bounces 7 to 15 times per second depending on the engine.
4. **Transmission.** A clutch that slips or grips depending on the torque transmitted, an input shaft and its inertias,
   driveshafts that twist, and a gearbox that is a separate part: see "The gearbox".
5. **Car.** Mass, air and rolling resistance, load transfer, and tires whose grip limits torque: an overpowered
   front-wheel-drive car spins its wheels.

The 0 to 100 shown is measured by driving this model: it is a tester's best start, who modulates the pedal himself
when the wheels spin ("The tyre, slip control and the start"). These figures are still those of a model:
the tests compare peak power to real engines, to within 30%.

## The turbo

`TurboCharger` (`core/src/turbo.cpp`) advances at each 1 ms step of `DrivingModel`. It holds no "lag" time constant: lag is what it takes the shaft to store its energy.

```
J·ω·dω/dt = P_turbine − P_compressor − P_bearings
```

- **Sizing.** The engine picks its turbo: the flow at the rated point (88% of redline, at the requested pressure) and the tip speed that pressure demands give the wheel diameter. The size setting multiplies that diameter by 0.85 or 1.2: turbine area follows D², inertia D⁵. More pressure asks for a bigger wheel.
- **Turbine.** Its inlet pressure follows Stodola's ellipse law, solved directly: `p3² = p4² + ṁ²·T3/K²`, where K also counts the wastegate when open. Power is the expansion of that gas, with an efficiency set by the blade speed ratio U/c (peak at 0.65). `T3` comes from the fuel burnt, slowed by the manifold walls (0.35 s rising, assumed). Gas leaves at its mean flow, but pulses add to the expansion a pressure difference that falls with revs (0.25 bar at a standstill, assumed): without it, the shaft would not turn at idle, and low revs would lack energy.
- **Compressor.** Head depends on reduced flow, after Moore and Greitzer: peak at the surge limit, positive slope on the left, a drop towards choke on the right. The air column in the duct has inertia, and the 2.5 to 14 L between compressor and throttle has to fill. Air leaves hot (`T2`, from efficiency), passes the intercooler (effectiveness 0.86 at low flow, 0.72 at rated, with thermal mass) and loses 0.12 bar there at the rated point.
- **Valves.** The wastegate, spring and diaphragm, opens around the requested pressure, with the engine computer's anticipation, and also opens if the wheels exceed the speed they can take. A blow-off valve opens under manifold vacuum when there is pressure to release, and stays open as long as air passes. Without it (flutter setting), the air comes back through the compressor: flow reverses, pressure falls, the compressor recovers, and it starts again. Surge is not scripted: it comes from the positive slope of the speed line, loaded by that volume and that air column.
- **The spec's curve** is the equilibrium of this same balance (`turboSteady`, two bisections): what you get holding the revs. A test checks the simulation reaches it. `measurePerformance` drives the real model: it includes the lag.
- **Back pressure** costs torque: whatever exceeds what a well-matched turbo would cost at the same flow. The reference torques come from real engines, which already count it: the medium turbo loses very little, a small one chokes up high, a large one relieves.

### Against published figures

| | Model | Reference |
|---|---|---|
| Shaft inertia, 2.0 L | 2.8·10⁻⁵ kg·m² (medium size) | 1.844·10⁻⁵ (rotor) + 8.786·10⁻⁶ (wheel) kg·m²: Chung and Lee, 2016, on a 2.0 L petrol (read) |
| Build-up at 2000 rpm, 2.0 L | 2.6 s held at speed, 2.3 s in 4th from 1800 rpm (revs rise) | 2785 ms on a load step at 2000 rpm: Energies 2013, 6(3), 1746 (seen quoted, could not read the article) |
| Inertia and lag | ×2 inertia, lag × about 1.6 (at 3000 rpm) | -50% inertia, -25% lag: Guarda et al., 2020 (seen quoted); TiAl, up to -13% on build-up: Park et al., 2022 (seen quoted) |
| Shaft speed | 150,000 to 175,000 rpm (medium 2.0 L), up to 290,000 (34 mm wheels) | 185,000 rpm at most on a GTX2860R Gen II: Garrett (seen on the catalogue). Within the 100,000 to 250,000 of most car turbos |
| Surge without a valve | 7 to 9 Hz on the 2.0 L with a 6.5 L volume | 5.1 and 9.6 Hz in mild surge on two compressors: Imperial College thesis, 2020 (seen quoted). Frequency depends on the plumbing |
| Compressor outlet at 2.3 bar | 140 °C | Known order of magnitude (no reference) |
| Intercooler loss | 0.12 bar at rated | Known order of magnitude (no reference), set here: not a result |

**What is assumed:** the wheel diameter of the engine Chung and Lee measured (they do not give it; we take what this calculation gives a 2.0 L at 1.3 bar); the share of gas through the turbine at rated (half, 70% on a diesel); the shape of the speed line; peak efficiencies (0.74 and 0.68); the slowness of the manifold walls; bearing friction (800 W for a 49 mm wheel at rated); the wheels' speed limit (520 m/s).

**What is not modelled:** the detail of pulses in the turbine (only their mean energy counts), variable geometry (a diesel would gain much: this one behaves like a fixed turbo), sequential twin turbos. The large turbo surges slightly at very low revs under full load: a real fault of an oversized turbo, but its level has not been compared with a measurement. On a V, the sound model and the gas see one equivalent turbo, even though the views draw two.

### Lag, engine by engine

Time to reach 90% of the established pressure, held at speed, from gentle driving:

| Engine | Size | 2000 rpm | 2500 | 3000 | 4000 | 0-100 km/h | Top speed | Peak torque | Power |
|---|---|---|---|---|---|---|---|---|---|
| 2.0 at 1.3 bar | small | 1.0 s | 0.7 s | 0.6 s | 0.4 s | 6.4 s | 254 | 350 Nm | 182 kW |
| 2.0 at 1.3 bar | medium | 2.6 s | 1.2 s | 0.9 s | 0.6 s | 6.9 s | 260 | 357 Nm | 194 kW |
| 2.0 at 1.3 bar | large | no boost | 0.3 of the boost | 2.0 s | 1.1 s | 7.3 s | 262 | 362 Nm | 201 kW |

`hot_hatch_turbo` used to reach 90% in 2.0 s at 2500 rpm and 1.6 s at 3800 rpm, with pressure already there at part load; it now takes 1.2 s and 0.6 s starting from almost nothing. Its 0-100 moves from 6.84 to 6.89 s, peak power from 198 to 194 kW.

**A twin-scroll turbine** (`twinScroll`, `--twin-scroll`) spins the shaft up earlier. Each pulse only has half the throat, and meets no other before the wheel: the gas computed for the sound
gets 25 to 45% more work out of it at 1500 rpm, 15 to 30% at 2500, nothing more at redline. The turbine's power therefore gains up to 35% (`kDividedGain`), in proportion to the pulses, which fade
as rpm rises. Pulling from 2000 rpm, the hot hatch turbo reaches 25, 50, 70 and 90% of its boost 54, 92, 118 and 139 rpm earlier, the five-cylinder 50, 70 and 90% 76, 126 and 157 rpm earlier.
Published tests disagree: about 380 rpm on a tuners' forum, next to nothing on other dynos, where the housing changes size too.

### The air path on screen

In the gas (`fluidGas.ts`), a naturally aspirated engine keeps its simple duct. On a turbo, the intake is a real chain of computed sections: airbox (large section, where the filter brakes), inlet duct, compressor, hot pipe, intercooler (a large volume that brakes and cools, about 6 L with the pipes on a 2 L, as in C++), cold pipe, blow-off, throttle, plenum. The gas does not compute its own turbo: it receives the pressure ratio, the compressor outlet and the valve openings from C++, and its turbine has the same size law. Its pressure before the turbine stays within 15% of C++ at the rated point. In the animations' slow motion, the gas gets twelve times less physical time: the volume then takes twelve times longer to fill on screen.

The views (`turboChain.ts` for the engine, 2D and 3D; `ExhaustView` and `CarStage` for the rest) draw the same chain, only on a turbo: two wheels on a shaft, their housings, the airbox and its air-mass sensor, pipes tinted by temperature, the intercooler at the front, blow-off and wastegate moving with telemetry. On a V or boxer, one turbo per bank, like the collector, and one intercooler. The shaft turns on screen in proportion to its real speed and to `motion.slow`, with a further fixed slow-down of 60: at 150,000 rpm, even twelve times slower it makes 200 turns per second. Too fast for the eye, its blades give way to a blurred disc.

### Turbo sound

The whistle is at shaft speed: its second order dominates, with a little of the first (imbalance). Pitch and level therefore follow the real shaft, its rise after a stab, its slow fall without a valve. Under `setTurbo`, blow-off and flutter no longer have an envelope: their level follows the jet's strength, flow times the square root of pressure (the valve stays broadband noise, around 1.8 to 3.8 kHz), or the return through the compressor wheel (surge, below). Their draws come from a separate generator: they shift no other sound. Without `setTurbo`, an `EngineSound` driven from outside keeps the older behaviour, deduced from pressure.

The level of the blow-off and of the flutter follows the size of the turbo (`releaseLoudness`): a jet's power goes as ṁ·Δp and its amplitude as the square root, relative to a 2.0 L at 1.3 bar. A 3.5 bar turbo on a 2,000 hp engine is thus 9 to 14 dB louder, that of a 1.2 L slightly quieter. Before, they all blew alike, and the surge of a large turbo was lost behind its engine.

**Surge, or flutter** (`SurgeSound`). The rhythm comes from the calculation: on `iron_six_warhorse` with its air-to-air intercooler, from 16 returns of air per second right after lift-off down to 8 at the lowest, 14 to 18 with anti-lag, against 12 to 20 on eleven real surges (game sounds, measured, never copied). The timbre is fitted to them. A first version, a band of noise around 700 Hz behind the air filter, had the rhythm and the level, and sounded wrong: no treble, 8 ms edges, a fixed note. It now has:

- a rounded swell at each return (6 dB in about twenty milliseconds), and a wheel that stays stalled between two;
- a hiss from 1.5 to 9 kHz, whose treble dies between the pulses more than the lows, and a body around 620 Hz;
- the note of rotating stall, at half the shaft speed (studies give 0.5 to 0.9), higher at the start of each pulse, falling from pulse to pulse with the shaft: from 1070 to 610 Hz;
- the level of a near-sonic jet, 1e-4 of what it dissipates (order of magnitude of IEC 60534-8-3, from memory): 3 Pa at 1 m on a 2.0 L at 1.3 bar, open mouth. A closed airbox keeps back 10 dB and the treble (assumed).

The returning air also loads the shaft: the wheel churns it whichever way it goes, P = σ·|ṁ|·U² (Gravdahl and Egeland, 1999). Before, a turbo without a valve kept its momentum throughout the surge.

The dominant order and the split between orders remain choices, and only listening will settle them.

### A wastegate dumped to the open air

On a tuned car, the gas that bypasses the turbine does not come back into the line: it leaves through its own bit of pipe (`openWastegate`, `--open-wastegate`, `OpenGate`). It starts from the manifold, ahead of
the wheel, with the pulses whole, and nothing holds it back. The pipe is 45 cm long, from 38 mm (the smallest external gate on sale) to 76 mm, sized for what it dumps at rated speed. It resonates between the
valve and the mouth, the mouth radiates the derivative of its flow, and the jet blows, as U⁸ (Lighthill), hence in puffs. With the valve closed, nothing runs and nothing is drawn.

During a full-load launch, behind the car, it adds 5 dB(A) to the hot hatch turbo (85.1 to 90.5), whose line is quiet, and 1 dB(A) to the 2,000 hp engine (110.3 to 111.6). The share of gas going through it comes
from the turbo's boost control. The share at rated speed (35%), the target speed (0.6 times that of sound) and the pipe's length are assumed. No effect with variable geometry, which has no valve.

## The turbo's pipe

`turboPipeMm` is the length of pipe between the cylinders and the turbine, from 150 to 3000 mm (`core/src/turbo_pipe.cpp`). 400 mm is the calibration's reference: at that value, nothing below runs, and no hash moves. Only the difference from that reference exists, and no lag constant is written: lag remains what the shaft needs to store its energy, with less energy available.

- **The wall.** The gas passes over the added surface, `π·d·ΔL`, against a wall that has mass. Inside exchange from Dittus-Boelter (`Nu = 0.023·Re^0.8·Pr^0.4`, raised by 1.5 because the flow pulses), depending on flow; outside, 50 W/(m²·K) for convection under the car and radiation; 1.5 mm steel, about 40 s to heat. Cold or at low flow, the gas leaves a lot of heat there, so enthalpy at the turbine. This is the dominant cause.
- **The volume.** The pipe's section over the added length fills up: pressure before the turbine joins the ellipse's value with `τ = V·(dp/dṁ)/(γ·R·T)`, and what leaves through the turbine isn't yet what enters. A few tens of milliseconds: 37 ms for 63 % of the rise with 3 m.
- **The travel.** The mass of gas in the pipe, renewed by the flow: 125 ms at 20 g/s, 12 ms at 200 g/s. The pipe is mixed, not a piston: this is its mean time, not a pure delay.
- **The pulses.** The pipe's volume filters the firing rate to first order, with this same `τ`. The pressure excursion the pulses bring is multiplied by the ratio of this filter to that of a 400 mm pipe: above 1 on a short pipe, far below on a long one. It matters mostly at low revs.
- **Friction.** `f·(ΔL/d)·½ρv²` adds to what the cylinders push against, not to the turbine's pressure: a few Nm at the top.
- **The air's return.** Remote, the compressor goes with the turbine: `chargeVolumeM3`, the duct's air column and its loss grow by ΔL at the duct's section. Surge slows from 8.7 to 3.3 Hz at 3 m: that is what flutter follows by ear.
- **Shorter than 400 mm.** A volume that isn't counted can't be removed: what remains is the heat the removed pipe would have taken (hotter gas, inverting the wall's law), better kept pulses, and less heat to take before the turbine (a 3 kg manifold stays, assumed). The air's return doesn't change: the intercooler stays at the front.

### What it gives

`hot_hatch_turbo`, 2.0 L at 1.3 bar. `--scenario turbo`: time to 50 and 90 % of the requested pressure. "Cold": as the scenario plays it, the pipe has only run for a few seconds. "Warm": after two more minutes at part load.

| Pipe | Scenario, cold | Scenario, warm | Gas at 90 %, cold | 2500 rpm held, 90 % | 3500 rpm, 90 % | Settled gas, 2500 / 5500 rpm | Torque at 2500 / 5000 | Power | 0-100 km/h | WLTC | 90 km/h |
|---|---|---|---|---|---|---|---|---|---|---|---|
| 150 mm | 1.39 / 1.91 s | 1.43 / 1.96 s | 770 °C | 1.06 s | 0.66 s | 794 / 888 °C | 351.1 / 349.0 Nm | 194.6 kW | 6.75 s | 8.89 L/100 | 7.26 L/100 |
| 400 mm | 1.76 / 2.33 s | 1.70 / 2.28 s | 754 °C | 1.21 s | 0.71 s | 782 / 882 °C | 350.2 / 348.4 Nm | 194.4 kW | 6.86 s | 8.90 L/100 | 7.26 L/100 |
| 1000 mm | 2.55 / 3.34 s | 2.39 / 3.16 s | 647 °C | 1.57 s | 0.79 s | 756 / 866 °C | 349.5 / 347.7 Nm | 194.0 kW | 7.14 s | 8.92 L/100 | 7.26 L/100 |
| 2000 mm | 4.19 / 5.31 s | 3.74 / 4.81 s | 519 °C | 2.54 s | 0.99 s | 714 / 841 °C | 348.9 / 346.7 Nm | 193.4 kW | 7.61 s | 8.93 L/100 | 7.20 L/100 |
| 3000 mm | 6.06 / 7.47 s | 5.32 / 6.66 s | 431 °C | 7.97 s | 1.26 s | 675 / 817 °C | 348.4 / 345.8 Nm | 192.7 kW | 8.06 s | 8.95 L/100 | 7.20 L/100 |

Time in the scenario grows more than lag alone: in fourth gear, until pressure arrives, revs climb slowly, and gas stays scarce. At 2500 rpm, a 3 m pipe nears the energy limit: the 90 % arrives at a crawl, as the wall warms. Consumption hardly moves. At 90 km/h, it falls by 0.8 % in one step between 1 and 2 m: the cause hasn't been isolated, and it isn't a gain to rely on.

What each cause weighs at 3 m, removing it alone (`--no-skip -tc="le tube : poids*"`):

| Removed | 3500 rpm held | Scenario, warm |
|---|---|---|
| Nothing | 1.26 s | 6.66 s |
| Exchange with the wall | 0.87 s | 2.99 s |
| Wall mass (÷ 100: already hot) | 1.13 s | 4.20 s |
| Pulse filter | 1.19 s | 5.84 s |
| Volume | 1.14 s | 6.50 s |
| Cold air return | 1.14 s | 6.46 s |
| Travel time | 1.24 s | 6.65 s |
| Friction | 1.26 s | 6.70 s |

### Against real installations

| | Model | Reference |
|---|---|---|
| Full boost on a V8 | 500 rpm later with 2.6 m more (4.8 L, 0.48 bar, large turbo) | About 500 rpm later with 3.66 m more, 4.8 L, twin 61 mm GT35, 0.48 bar, on the dyno: R. Holdener, EngineLabs (article read; a test with no scientific publication or error bar) |
| Peak power | -0.4 % on this V8; -0.9 % at 3 m on the 2.0 L | 613 → 609 hp: same test |
| Air return alone | 0.2 s of 6.7 s in the scenario, 0.1 s at 3500 rpm | 2.44 m more on the discharge: almost nothing at 0.48 bar, a visible delay at 0.9 bar: same test |
| Cooler gas at the turbine | -107 °C settled at 2500 rpm, -65 °C at 5500; -296 °C in the "warm" run, wall still tepid | "260 °C less": Turbodynamics, a workshop's estimate, with no measuring conditions (read) |
| Volume before the turbine and response | Lag grows, mainly through the pulses | SAE 920361 and 2004-01-0926: dead volume before the turbine degrades the transient (abstracts read, on diesels) |
| Integrated manifold | -18 % on the time to 90 %, +16 °C | The direction is known; no comparable figure found |

**What is assumed:** the pipe's diameter (50 mm on 2 L, the same as the on-screen gas), the 1.5 mm wall, the outside coefficient, the 1.5 increase in exchange (Caton and Heywood, 1981, *Int. J. Heat Mass Transfer*, measure it much closer to the valves: from memory, not reread), the friction of 0.02, the 3 kg manifold, and the first-order filter for pulses. None was tuned on lag or on the test above: agreement to within 500 rpm comes from a single test, on an approximated engine, and proves nothing else. The bulk of the effect rests on the wall: it is also the least measured part. The turbo isn't resized: a real remote installation would often use a smaller turbine.

**What isn't modelled:** waves in the pipe for the shaft's balance (only their mean energy counts, as on the rest of the turbine), the line that would shorten by as much behind the turbine, oil and its return on a remote turbo, cold air under the car that could replace the intercooler, underbonnet heat around a turbo bolted to the head.

### On screen

In the gas, a remote pipe has its own cells and one more volume before the turbine: pulses and heat are lost there by the same computation as everywhere else, and the `hot` part of `TURBO_INTAKE` grows by the same length as in C++. Shorter, what is missing comes off the junction's volume. The gas remains a display computation, with nothing going back to the sound.

`turboChain.ts` places the turbo at true scale: it moves back along the engine until the air box has passed the flywheel, then drops below the intercooler's level, then all the rest goes rearward; a test checks that parts cross neither the flywheel nor the block's envelope. The 3D view keeps that scale, and its frame follows: at 3 m, the engine is small there, and is looked at by zooming. The side section folds the pipe beyond 2.5 bores, with a break mark and its length written, so the cylinders stay readable. On the car (`CarStage`), the turbo moves rearward by the true length, without leaving the body, and once well remote the filter follows.

### The sound

It changes through what already drove it, without one more line in `EngineSound`: the whistle follows the shaft, its pitch and level rise later; pressure delays `boost`, hence the turbine's muffling; flutter follows surge, slower. Measured on `--scenario turbo`, from 400 to 3000 mm: the 4 and 8 kHz bands lose 2 dB, the rest 1 dB at most (`tools/analyze_sound.py`), and the scenario shifts in time. Nothing was added for the pulsation: the pulse filter holds below a few tens of hertz, where the pipe is shorter than the wave; above that, it is a waveguide that passes almost everything, and its reflections off the turbine would need a model of that reflection and a recording we don't have. The whistle's position doesn't change either: it stays in the intake source, even on a turbo remote at the rear. Listening is still to be done.

## Anti-lag

Off the throttle, an ordinary turbo loses its gas: the fuel is cut, the valve vents the pressure, the shaft falls. Anti-lag (`core/src/anti_lag.cpp`, the `--antilag` setting) keeps sending energy to the turbine. No system has a time constant or a pressure target: each changes what reaches the turbine, and the power balance of `TurboCharger` does the rest.

It works when the pedal is lifted (under 3%) and the engine is above 27% of its maximum speed, outside the limiter and shift cuts, and as long as the pressure stays below the point where the turbine valve (wastegate) opens: whatever more it brought would leave through it. The ECU suspends it there, and resumes it at the bottom of that valve's band, from 0.976 to 0.88 of the target pressure (the constants of its law, `turbo.cpp`): the boost limit of rally ECUs. At a lift, the pressure left by full throttle therefore makes it wait for it to come down, blow-off valve open: 0.05 s more on the 2.0 L. While it works, the ECU holds the blow-off valve shut, as real builds do: otherwise the pressure would leave that way. Air pushing against a nearly closed throttle comes back through the wheel: the surge already computed, around 17 Hz here, becomes the audible "chatter", valve fitted or not.

- **Ignition retard.** Throttle at 30%, spark 55° after best torque, so 35° after top dead centre. Torque follows a parabola, `1 − (Δ/68°)²`, 0.35 here: the shape of ECU "torque ratio" tables. The work the piston does not receive goes into the gas, less 20% into the walls: `T3` climbs towards 1090 °C. Lambda 0.9: this surplus does not burn, for lack of oxygen, and it counts.
- **Air injection.** A valve, 17 mm on a 2 L, links the cold pipe to the manifold. Its flow is an orifice law between the charge pressure and the pressure before the turbine, solved by bisection at each step (explicitly, it would chatter); a check valve stops it if the manifold pushes harder. The ECU adds the matching fuel, up to λ 0.65 in the cylinder, and 70% of this surplus burns in the manifold, if it is hot enough. The heat arrives without going through the cycle. On the 2.0 L at 4400 rpm, compressor, flame and turbine sustain one another like a gas turbine: without the boost limit, pressure held at 0.99, turbine valve open, without any value asking for it, and the engine no longer braked (−1.5 Nm pedal lifted). The ε-NTU air-to-air core is enough for that: at a third of its rated flow, it returns the charge at 306 K, against 318 with the former law, and these 3.7% of density make the cylinder, at 25% opening and 40° of retard, return as much as its friction and pumping. With the limit, interrupted at the lift, the loop restarts on a cooled manifold: the pressure falls to 0.31 after 3 s, and the engine brakes (−19 Nm). Throttle at 25%, 40° of retard: less open (15%), it lacks the air to carry the surplus, and the system stays much weaker.
- **Cylinder cut.** Two firings out of five, in firing order (F C C F C): the pattern thus moves from one cylinder to the next on 4 or 6 cylinders. Throttle at 35%. The mixture of the cut cylinders passes through unburnt, and 45% ignites in the manifold if the gas there exceeds 800 K (all of it at 1100 K): cold, it does not light, and the manifold cools further, as seen around 1900 rpm (260 °C), where the system no longer does anything.

Nothing regulates the torque that remains. Pedal lifted, the engine brakes far less: without the boost limit, air injection even gave 9 Nm more than its losses on the 5-cylinder in fourth; with it, the engine brakes by 19 Nm. In neutral, every petrol turbo tried finds idle again (tested).

**In neutral, it stops after a second** (`kAntiLagNeutralS`, assumed: these controllers have a settable time limit), until the next blip: there is no pick-up to prepare, and no car to slow the engine. Without this limit, a 3.1-litre at 3.5 bar (`iron_six_warhorse`) stayed above 5500 rpm with the pedal released, since what burned gave back as much as friction took. In gear, nothing changes.

**The diesel is left out, by choice.** No throttle to crack, no spark to retard, no prepared mixture to pass through unburnt. A post-injection into oxygen-rich gas exists to regenerate a filter, at 600 °C: no figure was found to make an anti-lag of it. The site hides the choice, and everything stays identical to the bit (tested).

### The four choices, measured

`hot_hatch_turbo` (2.0 L, 1.3 bar) on `--scenario turbo --seconds 32`, read with `--trace`, except the catch after a 3 s lift (`anti_lag_test`), the WLTC (`--scenario wltc --fuel 1`) and the spec sheet's 0-100. The mean runs from 0.3 to 3 s after the last lift. Measured again since the air coming back through the compressor brakes the wheel (`reverseFlowPower`, "The turbo"): the shaft falls a little faster.

| | Off | Retard | Air | Cut |
|---|---|---|---|---|
| Shaft, 1 s after the lift (rpm) | 51,000 | 100,000 | 125,000 | 103,000 |
| Shaft, 3 s after | 21,000 | 96,000 | 100,000 | 100,000 |
| Pressure at 3 s (share of 1.3 bar) | 0.01 | 0.33 | 0.31 | 0.30 |
| 90% of the pressure, after a 0.43 s lift | 0.40 s | 0.26 s | 0.22 s | 0.26 s |
| 90% of the pressure, stab from 1800 rpm | 2.21 s | 1.64 s | 1.93 s | 2.03 s |
| 90% of the pressure, after a 3 s lift (test, in fourth) | 0.97 s | 0.53 s | 0.51 s | 0.54 s |
| Peak `T3` | 834 °C | 1076 °C | 1094 °C | 922 °C |
| Crankshaft torque, pedal lifted | −80 Nm | −38 Nm | −19 Nm | −25 Nm |
| Torque taken from this air charge | 0 | 52 Nm | 26 Nm | 57 Nm |
| Air sent to the manifold | 0 | 0 | 15 g/s | 0 |
| Fuel, pedal lifted | 0 | 1.97 g/s | 2.43 g/s | 2.17 g/s |
| Fuel over the 32 s | 0.136 L | 0.162 L | 0.166 L | 0.164 L |
| WLTC, L/100 km and g CO₂/km | 8.90 and 210 | 9.48 and 224 | 9.39 and 222 | 9.55 and 225 |
| 0-100 km/h | 6.58 s | 6.39 s | 6.36 s | 6.38 s |

The differences have their cause. Retard heats without depending on the manifold temperature, but at a low flow. Air injection alone raises the flow through the turbine, hence the fastest shaft after a second, and it is the dearest in fuel. The cut burns less well what it sends. After a 0.43 s lift, all three catch almost together: the pressure left by full throttle first exceeds the limit, and none works until it comes down (without the limit, the cut caught in 0.18 s, on a still-hot manifold, retard and air injection in 0.21 s). Lower in the revs the cut goes out, and air injection is cooled by fresh air: around 1800 rpm, only retard clearly wins.

### Consumption

The brake torque given to `ConsumptionMeter` follows the admitted air, not the torque delivered: a retarded or cut cylinder thus already pays for all its fuel. To this are added `extraFuelGps`, the surplus of retard and air injection, and `extraAirGps`, the air of the valve. CO₂ follows the fuel and lambda both. None of this goes back to the physics.

### The sound

Everything goes through `setTurbo` (`TurboDrive::antiLag`), with its own generator. Without anti-lag, none of this code runs: no fingerprint moves.

- The fuel is not cut: no `overrun`, no pressure drop of a lift. The pressure when the valve opens is multiplied by the extra heat retard leaves (`evoRatio`).
- The cut acts on the firing forces: a cut cylinder has only its air, compressed then expanded, to give back when the valve opens, and strikes the block at a quarter (the pistons, the valvetrain). At a frozen speed and load, the firing line does not move, and those of the pattern, between its own (72 and 96 Hz at 3600 rpm), gain 21 dB: the sound is chopped by the cause, not by an envelope.
- Without its bangs, none of the three systems is louder at the outlet than the same lift without anti-lag (85 to 86 dB(A) at 1 m): a cylinder opening under vacuum draws gas back from the line, and that reversed pulse is just as audible. The bangs make the racket: 95 dB(A) with them, on the cut.
- The bangs leave by the same path as `pops`. One chance per valve opening, depending on whether the manifold can ignite what arrives: over the 3 s after the lift, 9 per second on the cut, 5 on retard and 2 on air injection. Their amplitude follows the square root of the energy per opening, against an ordinary 90 J bang: about 360 J for a cut cylinder.
- The flame is a low noise, around 380 Hz, at the square root of the heat released, which crosses the line like the rest. Pedal lifted, the 8-16 kHz band stays 5 to 6 dB below that of the same turbo at full throttle with retard and air injection; with the cut, its cracks take it 5 dB above.
- The outlet jet follows the real flow, at the computed temperature.

**Listening still to do.** The cracks have the colour and duration of real pops ("Lifting off"); the chances, the heat shares and the flame level are assumed, and only listening will decide.

### What is assumed, and what is missing

Sources, seen through a search and not read in full: [Antilag system, Wikipedia](https://en.wikipedia.org/wiki/Antilag_system), [Car Throttle](https://www.carthrottle.com/news/anti-lag-blogpost) and [TorqueCars](https://www.torquecars.com/tuning/anti-lag-systems.php) for the principles and orders of magnitude (spark 30 to 45° after top dead centre, over 1000 °C), enthusiast sources none of whose figures has been confirmed by a published measurement. **Assumed:** the torque parabola (the shape is known, its zero at 68° is an order of magnitude), the throttle openings, the 20% to the walls, the shares that burn in the manifold (45 and 70%), the 800 to 1100 K of ignition, the valve section, the 27% threshold.

**Not modelled:**
- **Wear and breakage.** Nothing computes them, so nothing breaks: a real system quickly wears the manifold, turbine and valves, and real ECUs limit duration and temperature. Here that time has no limit, and `T3` can stay above 1000 °C. The site's help says so.
- **Torque firing by firing.** `DrivingModel` keeps a mean torque; only the sound and the acyclism passed to the gearbox see the pattern, and their counters are not in phase.
- **The car and engine views.** Only the gas view draws the air valve and fires the spark late (`fluidGas.ts`); `CarStage` and `EngineView` do not show it.

## The supercharger

`Supercharger` (`core/src/supercharger.cpp`) advances at each 1 ms step of `DrivingModel`. Its shaft is tied to the crank by a belt: its speed is a fixed ratio of engine speed, with no turbine and no inertia to spin up. The only response time is that of the volume between the compressor and the throttle (1 L + 0.8 times the displacement): 80 % of the pressure in 0.28 s at 2500 rpm on a 2.0 L, against 1.2 s for the medium turbo at the same speed.

```
dp/dt = (R·T/V)·(ṁ_compressor − ṁ_engine − ṁ_bypass)
```

- **Positive displacement (Roots, twin-screw).** `ṁ = ρ·(V_r·N − A_leak·√(2Δp/ρ))`: the swept volume, minus leaks that follow the pressure difference rather than the speed. Hence pressure from low revs, falling short only at the very bottom. The pulley ratio comes from the maximum shaft speed (16,000 rpm for a Roots, 20,000 for a screw, manufacturers' orders of magnitude); the swept volume from the requested pressure at 40 % of the redline. This gives 0.95 L per turn on a 2.0 L at 1 bar, the size of an Eaton M45 to M62. The leak area (`kRootsLeak`, `kScrewLeak`) is assumed: it gives 85 % volumetric efficiency at 8000 rpm and 0.5 bar on 1.5 L.
- **The work.** A Roots does not compress inside itself: the pocket opens on the outlet, and the whole swept volume pays `Δp`. A screw first closes its volume (ratio 1.3, assumed) and finishes at the opening: `w = γ/(γ−1)·p₁·(v^(γ−1)−1) + (p₂ − p₁·v^γ)/v`. With `v = 1`, this is the Roots. The same sum explains two known facts: the Roots runs hotter (all this work ends up in the outgoing air, 144 °C at 2720 rpm and 1 bar, against 104 °C for the screw), and the screw costs a little more with the bypass open, since it compresses anyway.
- **Centrifugal.** A wheel like a turbo's, but driven: head `ψ·U²`, so a pressure that grows with the square of speed. The rated point is at 88 % of the redline. With a reduced flow of 1.5, the calculation gives 101 mm and 67,000 rpm on a 6.2 L at 0.8 bar, 60 mm and 120,000 rpm on a 2.0 L at 1 bar: the range of ProCharger and Rotrex. Tip speed is capped at 520 m/s: on a small engine, 3.5 bar is out of reach. Efficiency is 72 %, with no surge modelled: the bypass valve is meant to avoid it. Past the rated point it dumps at full pressure what the wheel keeps raising, hence a kink in the torque curve: a real kit without relief would let the pressure rise instead, but here `boostBar` is held.
- **The bypass valve.** Manifold vacuum opens it (wide open at 70 % fill, closed at 95 %, in 40 ms): pedal released, the flow returns to the inlet across a few kPa. At full throttle it also holds the requested pressure by returning the surplus: that is `spillShare`. What is returned has still been compressed: at 6500 rpm, a 1 bar Roots returns 33 % of its flow and takes 29 kW from the crank.
- **Torque.** `fullLoadTorqueNm` is what the pistons give: the atmospheric torque (compression lowered by 5 %, like a turbo) times `p/T` of the air after the intercooler (effectiveness 0.86 at low flow, 0.72 at rated, 0.05 bar lost). A Roots' hotter air weighs less: at equal pressure it gives less gross torque than a screw. The drive is taken off separately, like pumping, and adds to engine braking: this power does not come from the exhaust. It is also `driveNm` that makes raising a Roots above 2 bar cost more than it brings: 3.5 bar gives less net torque than 1 bar. This is not a flaw of the calculation: it is why nobody boosts that way at high pressure. Knock is not modelled, and no engine would survive 3.5 bar of that air.
- **What compares to `Aspiration::Turbo`, decided one by one.** Like a turbo: the torque peak a little earlier (`peakAt`, milder cams), the starter's 9.5 compression, the fuel model's indicated efficiency and full-load enrichment, Anderton's formula for a boosted diesel, exhaust flow under pressure. Without a turbine, unlike it: `popForce` is not damped, pulses are not smoothed (`active.turbo` in `gasPathSample`), nothing is taken from the exhaust, no extra oil for shaft bearings (rotors have their own oil, outside this figure). The release setting has no meaning: there is no valve to atmosphere, and the setting disappears from the panel.
- **Consumption** reads the torque: `burnt_.frictionNm` counts the drive, because the pistons pay for it. With the bypass open it stays small: see the table.

| 2.0 L, 4 cylinders, 6800 rpm, 1 bar | Peak torque | Power | 0-100 km/h | Top speed | 90 km/h | WLTC |
|---|---|---|---|---|---|---|
| Naturally aspirated | 174 Nm at 4100 | 97 kW | 10.2 s | 209 km/h | 6.8 L/100 km | 8.9 L/100 km |
| Medium turbo | 311 Nm at 3750 | 170 kW | 7.8 s | 254 km/h | 6.4 L/100 km | 8.9 L/100 km |
| Roots | 260 Nm at 3750 | 138 kW | 8.5 s | 237 km/h | 6.6 L/100 km | 9.2 L/100 km |
| Twin-screw | 280 Nm at 3750 | 150 kW | 8.2 s | 244 km/h | 6.6 L/100 km | 9.3 L/100 km |
| Centrifugal | 235 Nm at 5950 | 146 kW | 9.8 s | 242 km/h | 6.4 L/100 km | 9.2 L/100 km |

Consumption figures remain `ConsumptionMeter` estimates (see "Consumption"). A different gearbox, longer when there is more power, plays as large a part as the compressor.

### The supercharger's sound

The sound comes from `SuperchargerSound` (`core/src/supercharger_sound.cpp`), with its own generator: no engine draw is shifted, and without a supercharger none of it runs.

- **Positive displacement.** When a pocket opens on the outlet, compressed air rushes in: a flow pulsation at (pockets per turn) × (turns per second). Three lobes on two rotors make six pockets per turn of a Roots (1412 Hz at 6000 rpm on the 2.0 L). Three lobes on the male rotor make three pockets per turn of a screw. The shaft's phase follows the crank's, cyclic irregularity included. The level is a monopole `ρ/(4π)·2πf·Q`, with `Q = V_pocket·share·f`, where `share` is what the pocket has to catch up: `Δp/p₂` on a Roots, the gap to its inner pressure on a screw, plus a remainder (0.2, assumed). Hence a level in `f²·Δp`: almost nothing with the bypass open or at idle, and a whine that climbs fast at full throttle. The transmission through the casing and duct (36 dB, 31 for a screw) is assumed, with no measurement behind it.
- **Timbre.** Four harmonics, a narrow noise around the line, slight phase jitter, neighbouring rotor-order lines and variation from one firing to the next: these keep it from being a siren. The casing modes are fixed (1.7 kHz): the lines move past them.
- **Centrifugal.** A shaft order 2, in a narrow noise, like the turbo, and the passing of six blades, which fades between 4 and 12 kHz: without this, on a 2.0 L, the line sat at 12 kHz in front of everything. Level in `U³` with flow, 0.35 Pa at 1 m at rated (assumed).
- **Its place.** A positive-displacement casing radiates under the hood (`Source::Bay`). A centrifugal wheel and the inlet rush (0.5 Pa at rated flow, in flow squared, below 3 kHz) come out through the intake duct (`Source::Intake`). The whine has no fixed level, so it does not move ahead at idle: at 800 rpm, bypass open, neither the 500-2000 Hz band nor the 8-16 kHz band moves by more than 1.5 dB (counter-tested).

Measured on `--scenario launch`, from the front, at full throttle: the line shows on the spectrogram from 500 to 1500 Hz without changing the band balance (500-2000 Hz: −31.7 dB against −31.3 dB without a supercharger; 8-16 kHz: −55.7 dB against −54.2 dB). From behind, the exhaust masks it, as on a real car. **No listening has been done**: level and timbre remain to be judged.

## What is simulated in the sound

A first version, which destroyed every spectral line above 850 Hz to avoid the zipper, had gone too far: measured on
real engines, the lines stay sharp up to 2 or 3 kHz, and a test was locking in this defect. Inspired by the code of
engine-sim and the Sound Design Toolkit, the current chain sends all of the gas through the exhaust line.

1. **Cylinders.** Each one opens on the pressure its combustion left in it, different on every cycle and tied to the real fill, and empties through
   its port into one tube of the manifold. This calculation is what makes the sound: see "The exhaust pulse". Combustion varies more at low rpm.
2. **Crankshaft.** It speeds up on each firing and slows down on each compression, especially at idle.
3. **Manifold.** One tube per cylinder, which the wave travels down and back up, with a length set by the layout or by the chosen manifold. A
   cross-plane V8 fires at equal intervals, but does not alternate between banks: two consecutive puffs in one bank get in each other's way there,
   hence the "burble" (« glouglou »). See "The manifold".
4. **Turbine.** A small volume that the tubes fill and that it empties: it takes part of the strength and heat of the puffs, without smearing them.
5. **Turbulence.** A jitter of the path (40 µs rms from 60 m/s in the pipe, below 1.5 kHz, almost nothing at idle) gradually undoes the spectral
   lines toward the highs, with no cutoff. Two flow noises are added, each with its own cause: the jet at the valve seats and the turbulence of the
   pipe. See "Flow noise" in "The exhaust pulse", and "Hiss at high speed". The muffler noise has a colour that follows the speed of the gas
   (Strouhal): 1.5 kHz from 8 m/s in the outlet, then in proportion, around 400 Hz at idle (reference fitted to 19 real idles).
6. **The line.** A 4096-point impulse response, computed by transfer matrices from the geometry: pipes, catalytic
   converter, resonator, packed muffler, outlet to open air. It follows the displacement and the length of the car, and
   all of the gas goes through it, spectral lines and hiss alike; only the mouth noise and the rumble bypass it. Before it, the wave steepens in
   the bare pipes ("In the line", below). The radiated pressure follows the derivative of the flow.
   The calculation is checked against the analytical formula for an expansion chamber. Partitioned convolution. Above
   700 Hz, the back-and-forth reflections gradually blur, and only the direct path stays sharp: flow and temperature
   shift the resonances from one moment to the next. Without this, 35 cm sections form a comb of fixed bumps every
   680 Hz, heard as "a can sound" (« un son de canette »), which real engines do not have. See "The exhaust".
7. **The rest.** Intake, rhythmless rumble, mechanical hiss, diesel knock (broad, around 1 kHz, over 12 ms), wind, tires (which lose their highs above 2.2 kHz: otherwise they covered everything like rain once the car moved), rubbing and squeal of the driven tyres that spin. The block follows the firings more than it provides a continuous background, and loses its highs above
   4.5 kHz: when it was more continuous and broader, it sounded like white noise under the hood, 4 to 8 dB above real
   engine bays. A valve is only heard when it drops back onto its seat, and faintly outside the hood. Louder and on every
   valve movement, these fixed-level bursts came in front of the exhaust at low rpm, and sounded like "something metallic
   slapping against the ground" (« un truc métallique qui claque contre le sol »). The mechanical hiss and the intake lose
   their highs above 3 kHz at low load: full-band and at an almost fixed level, they stayed behind the engine like white
   noise, 10 to 18 dB above real idles between 8 and 16 kHz. They keep them under the hood.
8. **Listening and level.** All these sources are in pascals, at 1 m from them, and placed on the car. See "Where you
   listen from", "The cabin" and "From real level to output". A limiter acts on the gain, without distorting the signal.

Accepted limit: the response is computed when the engine is changed, and does not follow a displacement slider until
parts are changed. Nor does it follow gas temperature.

Fuel is only cut off the throttle (throttle under 3%, or load under 15% when its position is unknown), above 1.35 times idle: a low-load cruise still burns its fuel. With a higher
threshold, it lost 72% of its pressure, and the sound jumped by 8 dB at constant rpm.

If it is not given the fill, the sound deduces it from the rise in rpm: it can therefore work from rpm alone, for
example read from a CAN bus.

## The exhaust pulse

The sound of an exhaust is born here: what leaves a chamber when it opens, and what its path makes of it on the way to the line (`ExhaustGas`,
`core/src/exhaust_gas.*`). Before, every firing replayed a shape written in advance, stretched by rpm and load. On a big turbo, all that came out was a
thick hiss, "an unpleasant roar" (« un mauvais rugissement »). The puff is now a calculation, **the same one for every combustion engine**: the valves
of a four-stroke, the port that a rotor uncovers, that of a two-stroke. Only the area of the opening, the law by which it opens and the stroke that
empties the chamber change.

**What is trapped.** At full load, the exhaust opens on 5.3 bar (a cylinder 90% full, gas still at 1,440 K); at one fifth of the load, on 1.4 bar, almost
in balance. That is what separates an engine that runs from an engine that pulls. With no load, pumping and a slow combustion still have to be paid
for: at idle, a tenth of the torque costs 16 to 20% of the fuel (`ConsumptionModel`), and that fuel is what fills the chamber with hot gas. A diesel,
which has no throttle, keeps all of its air at any load.

**The opening and its tube, in series.** The flow follows Saint-Venant, with a sonic throat, and the tube opposes its impedance (ρc/S): both are solved
together, and nothing oscillates. The opening of a valve is the curtain it uncovers, then its throat, with the flow given by `valveTrainOf`; it opens at
the speed of its cam. The gas inside it has a mass, over 8 mm (assumed): when the pressures cross, the flow takes a tenth of a millisecond to turn
around. Without it, the flow reversed with a snap, up to 10 dB too much at 4 kHz at idle.

**The manifold tube.** Half the bore (42 mm on a two-litre), with gas at 1,000 K. A wave this strong does not keep its shape: its crest travels faster
than its foot, and the front steepens. At the junction it meets those of the other cylinders, and what the junction sends back climbs up to the valve:
85% of a round trip in a turbo manifold; where the tubes of a naturally aspirated engine merge, since they are not all the same length, the lows
(below 150 Hz) come back the same way, the rest for one fifth.

**The turbine.** Its volute only counts for 5% of the displacement that empties into it: the puffs reach the wheel whole. A large volume smeared them, and
only hiss came out of the turbine; that was the cause of the roar. Its throat is 1.75 times the one that would make the pressures before and after the
engine equal, and its wastegate enlarges it as it opens. The gas cools as it expands (12% at a pressure ratio of 2, at 70% efficiency), and a mass over
1.5 cm prevents it from turning around at once: without it, off the throttle, 10 dB too much around 4 kHz against eight real turbo overruns. A twin-scroll
turbine (`twinScroll`) has two volutes, each fed by every other cylinder of the firing order: two consecutive puffs never land in the same one.

**In the line.** The wave keeps steepening along the longest bare pipe, until it catches up with what precedes it. A shock is born there, and it swallows
the crest that pushes it: a puff keeps its gas, but wears down, all the more so when it is strong (`WaveFront`, the exact solution of the Burgers
equation). This is the rasp of an open line, and what stops it from growing without end.

**Flow noise** has two causes, each with its own colour. The jet at the seat of each valve, for the time of a discharge: thin and fast, above 3 kHz, it
makes the highs of an idle. Its eddies live for as long as the gas takes to cover two pipe diameters: one burst per firing at full speed, a swell at
idle. And the turbulence of the pipe, in U³ (60 dB per decade; 57 measured on a muffler, Selamet): nothing at low rpm, and most of what is heard above
2 kHz when a big turbo blows at full power.

**Off the throttle**, the injection is cut, and a cylinder is no more than a pump. The air leaves it cold, but into tubes that full load has left around
900 K: it takes back 45% of the heat of a full-load gas there. In cold tubes, a denser gas carried waves strong enough to steepen into shocks, and an
overrun was 4 to 5 dB too bright at high rpm. A remainder of fuel still burns one cycle in twelve; when tuned to crackle, three to six in ten.

**The calculation, against itself.** A strong wave follows the published laws (Fubini before the shock, Fay and Blackstock after it). From 48 to
192 kHz, the octaves from 125 Hz to 1 kHz change by less than 0.4 dB, and the 4 kHz one by 1.4 at most. This check is what exposed a defect of the
turbine: the momentum of its gas was read back after the gas had cooled, and so braked a constant flow; outside, at full power, turbos lost 1 to
2.4 dB(A) to it (`tests/exhaust_gas_test.cpp`).

**Against real engines.** Nineteen well-known engines, from a four-cylinder to a W16, recorded at the exhaust. The simulator follows the same rise in rpm,
with the dimensions of each engine and only its public settings: line, gas path, manifold, crankshaft, turbine. A-weighted octaves, relative to the
total, median of the engines:

| | 63 Hz | 125 | 250 | 500 | 1 kHz | 2 kHz | 4 kHz | 8 kHz |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Rise in rpm, real (19) | −15.9 | −4.9 | −0.4 | −2.3 | −5.9 | −12.0 | −19.6 | −26.2 |
| simulated | −20.6 | −3.1 | 1.3 | −5.0 | −8.9 | −11.7 | −19.8 | −32.5 |
| Idle, real (19) | −12.7 | −3.9 | −8.8 | −12.1 | −12.7 | −18.7 | −26.5 | −33.1 |
| simulated | −14.5 | −4.3 | −4.4 | −10.1 | −14.5 | −20.5 | −23.6 | −29.7 |
| Off the throttle, real (15) | −10.1 | 1.8 | 1.4 | −2.5 | −9.4 | −16.5 | −25.4 | −34.8 |
| simulated | −15.1 | 2.2 | 2.6 | −4.9 | −10.1 | −15.3 | −24.7 | −34.9 |

These recordings come from games: their level is not calibrated, and a studio may have retouched them. They give the colour and the spectral lines, not
the strength; that comes from the Dutch register ("The exhaust"). Every figure given above as assumed, and those of the jitter, the flow noises and the
turbine, were set on the whole set, never on one engine. **Listening decides.**

**What is still missing.** The 8 kHz octave of a rise and the lows of an overrun (63 Hz), 4 to 7 dB too weak. Idles, slightly too bright. One tube per cylinder down to a
single junction: neither a 4-2-1 manifold, nor one crossed between two banks.

## The manifold

`headers` (`--headers`, "Manifold" in the exhaust panel) chooses the length of each cylinder's path, and so the moment when its puff reaches the line. Two
puffs that do not have the same path no longer arrive at equal intervals: orders appear below the firing rate, and they are a good part of what tells two
engines of the same layout apart. Neither the torque nor the spec sheet depends on it.

| Value | Lengths | What is heard |
|---|---|---|
| `stock` | almost equal on an inline engine; by bank on a V; one to two on a flat engine | the signature of the layout: the beat of a flat four |
| `equal` | 62 cm for all | the firing order alone, clean and regular |
| `long` | 85 cm for all | the same, with the echo of the junction lower |
| `cast` | a cast log along the head, outlet at the end: one more bore pitch per cylinder | grain, all the more so when the bank is long |
| `cast_center` | the same, outlet in the middle | gaps half as large |

The bore pitch is 1.1 bores (1.08 to 1.15 on common engines), 0.8 when two rows overlap (65 mm for 81 on the Volkswagen VR6). A cast log keeps the mean
length of its bank: it only adds gaps. An inline six with two turbos has one per turbine. The setting has no effect on a rotary, nor on a two-stroke, where
each chamber has its tuned pipe.

## The exhaust

Previously, the line's response was normalized, then an automatic level equalized the engines: a straight-through line
came out 2.4 dB(A) *quieter* than a stock line, even though the geometry alone already gave 14 to 51 dB of insertion
loss. The physics was there, and the normalization threw it away. The response now stays absolute.

**Eight lines, from their geometry** (`ExhaustLine`, copied for drawing into `EXHAUST_LINES`): stock (catalytic converter,
Helmholtz resonator tuned to the drone, two-chamber muffler), sport (freer converter, straight packed muffler), straight-through, no muffler,
no resonator, comfort (several volumes), open valves and short exit. The transfer matrices do everything: no gain is entered per line. The mouth
follows Levine and Schwinger, through the approximation of Silva et al. (2009) for |R| and the end correction. The source
impedance is 2 Zc: neither rigid (resonances too pronounced) nor anechoic.

| Sport 4-cyl., stationary, 0.5 m | Difference from stock | Target (registers, Japan) |
|---|---:|---:|
| Comfort | −6.4 dB | no target |
| No resonator | +3.9 dB | +1.5 (0 to +3), weak |
| Sport | +4.5 dB | +7 (+3 to +11) |
| No muffler | +8.3 dB | +11 (+9 to +14) |
| Open valves | +14.7 dB | no target |
| Straight-through | +16.7 dB | +15 (+10 to +25), weak |

**The level, against a public register.** In the Netherlands, every registered car has its stationary noise on record, with the microphone 50 cm from the
outlet and at 45° (ISO 5130), at the test rpm ([RDW](https://opendata.rdw.nl/)). Seventy tests of well-known cars were simulated with their dimensions:
those with a stock line are −2.3 dB from the register on average, standard deviation 4.6, and a single car can be 11 dB away. By family: −1.8 for
four-cylinders under 1.5 L, +2.2 above 1.7 L, −4.3 for sixes, −2.5 for V8s and V10s, −1.7 for turbos, and −8.1 for the 911s, the family furthest off. The
area of the stock muffler's chambers holds this average; no car has its own correction. The "at the microphone" listening position (`--listener mic`) is
at this place.

**Open valves** (`valved`): a metal converter, a large pipe, and a muffler that the gas crosses through a perforated tube, with no detour. The lows only see
a pipe there; the highs escape through the holes into the empty can and bounce around in it. This is the line of modern sports cars under load: it is
within 5 dB of the register on the Ferrari 488, the Chiron, the Lamborghini V10s and the Audi R8 V10, 6 dB too weak on the 458, and 9 dB too loud on the
Audi R8 V8 and the Corvette Z06. **Short exit** (`short`): one metre of bare pipe, from the manifold or the turbine to open air.

**What each part takes**, derived from its cause and not from an entered loss:

- **The catalytic converter**: a honeycomb of one-millimetre channels, where sound wears down by viscosity and conduction, in √f. In proportion to f, as
  before, it removed 23 dB at 10 kHz instead of 10.
- **A lined chamber** takes more as the frequency rises, up to 3 kHz: beyond that, it cannot take more than what touches it.
- **A perforated tube in wool** lets the lows through, and the highs along its axis: once the wave is shorter than two diameters, it goes straight
  through without touching the wool. The loss peaks around f·D/c = 0.45, then falls roughly as f^−1.6.
- **For the highs, a chamber is a room.** Above its first cross mode (1.841·c/πD), sound bounces in every direction and only leaves by its openings: the
  chamber spreads the highs in time, without touching their spectrum. A randomly drawn tail kept fixed spectral bands with a 4.5 dB standard deviation around
  4 kHz, when nineteen real rises have 0.8: it was a metal that did not move as the rpm rose.
- **The resonator** follows the area of the pipe: the same volume for all stifled small cars by 3 to 5 dB.

**The size of the muffler** (`mufflerPercent`, `--muffler-size`, from 30 to 200% of the volume of the line's own): wider chambers, a longer packing. The
resonator, in the middle, does not change. At full load, at the microphone 50 cm away:

| | 30% | 50% | 200% | What moves |
|---|---:|---:|---:|---|
| Stock | +4 to +7 dB(A) | +2 to +5 | −2 to −6 | the mids, from 500 Hz to 2 kHz (±10 dB) |
| Comfort | +5 to +13 | +2 to +9 | −6 to −12 | the same, and the 250 Hz octave |
| Sport | +3 to +5 | +2 to +3 | −4 to −5 | the lows, and the highs above 2 kHz (−5 to −8 dB at 200%) |
| Open valves | under 1 | under 1 | −1 | almost nothing: the gas goes straight through |

One line does not suit every car: out of seventeen recorded engines, five sound closer with a muffler larger than that of their line (1.4 to 2 times). At
100%, the sound is that of the line alone, bit for bit. On a two-stroke, the line is part of the tuning, and so of the torque.

A flow loss in the baffles was tried, then removed: it brought the stock lines closer, and left only 2 dB between stock and sport.

**One or two outlets.** On a V or flat engine with at least 4 cylinders, unless a single outlet is chosen, two lines are genuinely simulated, each bank in
its own, at half the displacement and cross-section. The H-pipe mixes the two banks before the outlets, the X-pipe even
more. A line that passes every transmission-loss test can still sound like a can: the comb test covers all the lines.

**What pops and the jet owe to the line.** A pop comes out through the line: held back as much as its mids. The mean flow
gives the gas speed at the outlet, and therefore the mouth noise (57 dB per decade of rpm, Selamet) and, very close up, the
wind of the jet: ½ρU² on the axis, with U ∝ 6D/z, over a cone of 5.4° at half speed, where the ear receives wind and puffs.

**Known limit.** The reflection of the ground toward the microphone is that of a point source: its notches are slightly too marked around 8 kHz.

A test is not enough to judge these lines: at the same load and in the same place, no recording comparing several exhausts on the same car, with the same microphone, has been found. The differences come from Japanese manufacturer measurements and from
registers; the timbres remain to be listened to.

## Where you listen from

Ten sources are placed on the car (`Source`, `carAcousticsOf`): outlets A and B, intake, engine bay, underfloor, road, and the
four wheels, silent without the chassis sounds ("The sounds of the chassis") as long as nothing spins. The
starter is in the bay, the turbo at the intake, the gearbox under the floor, in the middle (at the rear for a rear engine).
No gain is entered per position: everything follows from this layout and from `SoundField`, in this order:

1. **Directivity** of the mouth, according to the angle and ka (Levine and Schwinger, through one pole and one zero per
   angle), plus the effect of the flow (1 + M cos θ, Masovic), around the outlet's axis (`outletAxis`): rearward, or towards the
   side for a short exit with the engine in front. Beyond ka ≈ 5, the jet diffuses: the on-axis gain levels off.
2. **The hot jet.** Hot gas carries sound faster than air and bends it out of its axis: a "cone of silence" opens behind an outlet
   (`jetShadowDb`, `SoundField::setJet`). The law is that of Masovic et al. (DAGA 2017), measured on a pipe at 300 °C and Mach 0.25;
   it gives back what Gorazd et al. (2012) read on the axis of a cold pipe at Mach 0.036, 10 dB less at ka = 6 and beyond. With a
   50 mm pipe and gas at 500 K: on axis, −6 dB at 1 kHz and −8 at 2 kHz, never more than −10; at 26°, −1 dB at 2 kHz; at 45°, nothing.
   Below 2 m/s, the hot gas rises instead of forming a jet (assumed). The reverberation of the place loses nothing to it.
3. **The body**: the shortest path around it, over the roof or along the sides, and Maekawa attenuation, softened to
   10·log(1 + 20 N). When the head crosses its edge, the shadow comes or fades in 15 ms.
4. **The air**: ISO 9613-1, at 20 °C and 50%. Nothing up close, 6 dB at 8 kHz at 50 m.
5. **Delay and 1/r.** One delay line per source and per ear: the Doppler effect and late arrival come on their own. The
   pressure of a monopole follows 1/r at any distance, with no near-field term (Rienstra and Hirschberg, §6.2). What bounds
   the level up close is the extent of the source: 0.35 times the radius for an outlet, measured from its acoustic center,
   0.61 radius past the mouth.
6. **The ground**: the image of the source, reflected off asphalt (Delany and Bazley). Below 250 Hz, it stays in phase;
   higher up, only a part (25%) stays coherent, because real recordings do not dig a comb deeper than 3 dB.
7. **The place**: a little reverberation, so as not to listen in a vacuum. At the site's positions, its level does not depend on distance. For a
   game's camera (`setPose`), which goes further and at the car's speed, it leaves from the car: its delay, its distance and its Doppler, 10 dB below
   it at 6 m and 6.5 dB far away (assumed). Without that, it covered the car from 18 m on, at the engine's own pitch: a pass-by had no Doppler left.
   A game dates its places (`ListenerPose::time`): `ListenerPath` keeps their path and travels along it on the sound's clock, with Hermite
   cubics, just late enough to have the next place. Without a date, a long frame or an audio thread woken every 32 ms made the ear's speed
   jump, and the pitch trembled by 45 cents at 145 km/h, by a semitone and more at 500.
8. **The head**: stereo using Brown and Duda. A path around a sphere of 8.75 cm to each ear (hence the time difference), and
   a shadow shelf α(θ) (hence the level difference). No HRTF: the cost of one convolution per source and per ear, plus
   measured data to ship, for a gain in elevation and front-back perception, 3 to 10 dB on the shadow behind the head.
   Without it, front-back localization is weak: headphones do not tell you whether the car is in front or behind.

The head **glides** to its place (`setTarget`, 6 m/s for a ready-made position), without a click. `render` stays mono, at the
center of the head: this is the path used by the tests and the fingerprints; `renderStereo` gives both ears, and the site
uses it.

**The hood.** When closed, the bay radiates through its front opening and from below (the highs stay inside, −10 dB above
3 kHz). When you approach the block (`bayOpen`), the source glides toward it and opens up.

Measured differences, idle and full throttle (dB per octave, see `tests/acoustics_test.cpp` for what is locked in). The
references come from real recordings, same cars, same microphones: BBC, La Sonothèque, Mercedes 190E, Saturn ION, Volvo S60. Only numbers are taken from them: none of these recordings is in this repository.

| | 125 | 250 | 500 | 1 k | 2 k | 4 k | 8 k |
|---|---:|---:|---:|---:|---:|---:|---:|
| Cabin − outside, idle, real (BBC, n=14) | 0 | −3 | −4 | −8 | −11 | ≤−14 | ≤−10 |
| City car, simulated | +5 | −5 | −2 | −10 | −14 | −16 | −17 |
| V8, simulated | +3 | −3 | −1 | −8 | −14 | −15 | −15 |

Known to be out of range: under the hood, from 1 to 8 kHz, still 4 to 6 dB above the reference envelope, and the lows are
missing there (A−Z of −0.2 versus −3.5); sport 4-cylinder, at idle: 6 dB too much at 125 Hz, 6 dB too little at 500 Hz. The
perceptual comparator (`tools/perceptual_compare.py`) says so too.

**What the car sends all around it** (`SoundField::around`, for a game) is the sum of its sources at 1 m, without the body or the distance. Averaged
over all directions, the mouth of a pipe gives back within 1 dB what it receives (the Levine and Schwinger poles and zeros, weighted by solid angle): no
directivity is left in it, only what the jet scatters beyond ka ≈ 5, and the closed bonnet. This sum keeps the delay of the path, hence the Doppler. It is
what the walls of a tunnel receive: six metres in front of a V8 at full load, the head hears 16 dB less than six metres behind, the walls receive the
same.

## The cabin

Three groups of sources (exhaust, engine, road and underfloor) each go through a 1024-point minimum-phase filter at 48 kHz (21 ms,
and as many milliseconds at a higher sample rate: at 192 kHz, 1024 points only made 5 ms, and lost everything below 200 Hz), computed by
cepstrum when a car is applied, then convolved. This filter comes from an energy balance over ten walls (floor, roof, two doors,
two windows, firewall, rear wall, windshield, rear window), each with its own mass law, its coincidence frequency for glass, and its leaking
share (`cabinTransfer`). Up close, each source couples more strongly to the wall it faces. The engine mounts let the low
orders in directly, without going through the air (`structureGain`). The cabin adds its modes and its short reverberation.

| Insulation | Sheet steel | Glass | Firewall | Leaks | City car, idle | City car, full throttle |
|---|---:|---:|---:|---:|---:|---:|
| Race | 4 kg/m² | 4.8 | 6.5 | 0.3% | 54.1 | 89.3 |
| Sport | 5.5 | 8 | 9 | 0.08% | 41.2 | 78.9 |
| Standard | 7 | 10 | 12 | 0.025% | 36.5 | 74.4 |
| Comfort | 10 | 13 | 17 | 0.008% | 33.2 | 71.0 |
| Luxury | 15 | 20 | 26 | 0.002% | 29.6 | 66.7 |

Open windows turn the driver's window into a hole (30% leak) and raise road noise, through the wheel arches: +4 to
+11 dB(A) when driving, depending on the car, real +5 on the road. At idle, on the naturally aspirated 2.0 with a sport line, only
+1 dB(A) (46.9 → 47.9): it is made of lows, which already cross the body, and the window only lets more of its highs in (+8 dB at
500 Hz, +14 at 1 kHz, +17 at 2 kHz). The city car gains 4 dB there. That level beats by ±2 dB with the idle, which
breathes over about 2.5 s.

**The sample rate.** The site computes the sound at 48 kHz whatever the sound card (`SIMULATION_RATE`, engine.ts): the simulator is not
invariant to it. Its filtered noises keep their per-sample variance, and lose 6 dB of density when the rate quadruples; at 192 kHz (the
one headless Chromium picks), idle in the cabin went from 43.7 to 46.5 dB(A), open windows only gained +0.7 dB, and the windows test
failed one time in two. The CLI still renders at `--rate`, 44.1 kHz by default.

**The level of detail** (`EngineSound::setDetail`). A phone cannot compute four cars in full. The reduced computation is the same model, at half the rate: the same
gas, the same line, the same parts, then an upsampling by two (`dsp::HalfBandUp`, 47 taps, flat up to 10 kHz, 59 dB down at 14 kHz). Nothing in it is
copied or recorded. Three things do not carry over as they are from one rate to the other. A noise drawn at each sample has twice the density when there are half as many
of them: `dsp::noiseShare` gives it back. The partitions of the convolutions delay their source by a duration that depends on the rate: `dsp::sameTime` keeps the same durations,
otherwise exhaust and intake would no longer mix the same way. The line's response starts at the same instant in both computations (`ExhaustLine::startWith`).

From one to the other, the new computation takes over the state of the first (`State::follow`), its crankshaft is held in phase (`leader`), it runs for 0.45 s unheard, then a
60 ms crossfade. What an engine has that is long to compute, its line and its cabin, is prepared in pieces (`prepare`) while the former sound is still playing, including when the car
changes: 9 to 12 ms in a single block would have made a gap. At the `distant` level, the four wheels are a single source and one tyre rolls with the power of all four; the two exhaust
outlets stay apart, because they blow in turn and would cancel at a single point (−6.6 dB on a W16).

Against the full computation, each octave up to 4 kHz stays within 1 dB, the one at 8 kHz loses 2 to 6 dB, and the treble stops at about 11 kHz (`tests/detail_test.cpp`).
Known gaps: the block of `bike_four` at very high rpm (+6.5 dB around 250 Hz, probably the instant of the impacts rounded to a sample, twice as long), that of
`bike_supercharged` (+3.4 dB), the intake and underfloor of `iron_six_warhorse` at 4 kHz (+2.8 and −3.7 dB), the exhaust of `three_cyl_turbo` at 4 kHz (+1.6 dB).

**Engine placement** (`placement`) changes the position of the block and the intake, that of the seat and the firewall, the
length of the line (about 0.4 times for mid-engine, 0.25 times for rear-engine), and the share of mass on the front: these
effects are linked. In the cabin, the block and the intake gain 3 to 5 dB behind the seats. **At full throttle, the
outlet stays dominant and masks this difference.** City car, stock line: front 74.4, mid 70.7, rear 74.5 dB(A); comfort line: 67.0,
66.0 and 68.5.

Missing: ventilation. Real idles of city cars and sedans are 3 to 6 dB louder than the model, and a fan at idle can add
15 dB(A) on a Volvo 240.

## Hiss at high speed

Flat out, a continuous hiss covered the engine, "a white noise that is almost omnipresent" (« un bruit blanc quasiment omniprésent »). Each noise source was muted on
its own, and the rest compared with real recordings: seven cabins at 90-130 km/h, windows closed, and sixteen stretches of engines at full throttle (exhaust
microphones, passes, under the hood, on board). Four causes, none of them in the limiter or in aliasing:

| Cause | Before | Now |
|---|---|---|
| **The wind** | a broad noise centred on 1500 Hz | centred on 500 Hz (assumed, set against the cabins below), same 60·lg(v) law |
| **The body's leaks** | the same loss at every frequency: above 1 kHz, everything came through them | 12 dB per octave of loss above 2 kHz (assumed): a seal opens behind trim |
| **The exhaust's flow noise** at full load | a noise in proportion to the flow, in front of the lines above 1 kHz | two flow noises, each with its own cause: the jet of the valves and the turbulence of the pipe ("The exhaust pulse") |
| **The gas jitter** | drawn at every sample, up to 10 kHz: it turned the lines into white noise up to the top of the spectrum | below 1.5 kHz, and following the speed of the gas: it undoes the lines around themselves |

**The cabin at 130 km/h**, city car, A-weighted octaves against the total:

| | 500 Hz | 1 kHz | 2 kHz | 4 kHz | Total |
|---|---:|---:|---:|---:|---:|
| Seven real cabins (median) | −5.6 | −7.1 | −14.6 | −24.1 | |
| Before | −6.0 | −6.3 | −9.4 | −18.9 | 68.2 dB(A) |
| Now | −5.4 | −8.0 | −13.8 | −26.3 | 68.8 dB(A) |

**Flat out**, one index: the noise between the lines, from 1 to 11 kHz, against the whole sound (dB(A); the lower, the less it hisses).

| Full throttle (V8 at 220 km/h, V12 at 340, hot hatch at 187) | Before | Now | Real recordings |
|---|---:|---:|---|
| V8, behind the car | −3.4 | −5.0 | outside: −2.2 to −17.3, median −6.6 |
| V12, behind the car | −3.7 | −4.9 | |
| V8, cabin | −9.3 | −15.1 | on board: −19.5 and −20.5 (two recordings only) |
| V12, cabin | −5.7 | −11.4 | |
| Hot hatch, cabin | −13.4 | −12.1 | |

In the hot hatch, what hisses is the wind and the tires: its sport line, brought back to the level of the register, covers them less. Without them ("Wind
noise" and "Tyre roll" in the listening panel, `--wind-noise 0 --tyre-noise 0`), the index is −18.0; −18.5 in the V8, and −13.8 in the V12, whose lines go
higher.

Outside, what remains at that speed is mostly physical: at 220 km/h, the tires (CNOSSOS, extended beyond its 130 km/h) and the air together make almost as much noise as
the engine of a car with a stock line. The recordings are not calibrated, their own background noise counts in the index, and their rpm is unknown: they
give a range, not a target. **Listening remains to be done.**

## From real level to output

The sound level meter (`LevelMeter`) reads the pressure before the volume: A-weighting filter from the IEC 61672 standard
(class 1 at common sample rates, the highest pole corrected for the warping of the bilinear transform), "fast" time constant
of 125 ms. This is the figure displayed: **an estimate**, which no microphone has checked.

An ear at 118 dB(A) and a speaker at 70 dB cannot have anything in common: `toneGain` narrows the real level, piecewise and
without ever reversing the order, toward an output level: 40 dB(A) to −31 dB, 60 to −24.5, 80 to −19, 100 to −14.5, 120 to −11.
What is set at the output is a loudness, not a dB(A) figure: everything counts from 40 Hz up (ITU-R BS.1770, without its treble
shelf). Set in dB(A), which overlooks the bass, a car on a light throttle, all bass, came out as loud as at full throttle. The
gain settles in 0.25 s when the sound rises, 0.04 s when the head moves, and only comes back up in 2 s: on lift-off, the sound
drops by its whole difference, and the pops stand out of it. A bang
is not an engine picking up: while it sounds, the gain only settles in 4 s. It used to take it for a blip, and the engine came out 6 dB lower for two
seconds. The volume stays separate. An RMS ceiling at 0.25, then the
limiter, preserve the waveform: at full throttle, its average gain is 0.9999 (a test holds it).

**Laws**: load only acts on the exhaust, as on real recordings (Saturn: +15 to +22 dB above 500 Hz at the exhaust microphone,
nothing at the engine microphone).

| Law | Target | Measured |
|---|---:|---:|
| Block, dB(A) at 1 m, full load | Anderton, 50 log N + 60 log B − 203 (petrol; diesels have their own formulas) | ±2 dB from 3750 rpm up, as much as −5 at 2000 |
| Exhaust at no load | 10 dB per doubling of rpm (7 to 14) | 12.1 |
| Full load − no load | +12 (+10 to +15) | +14.4 |
| Idle − stationary test | −25 (±6) | −25.8 |
| Road at 7.5 m, 130 km/h | CNOSSOS: 72 + 34 lg (v/70) | 80.7 versus 81.1 |

The rise with rpm comes straight out of the computed pulse and wave fronts: no slope is added. `exhaustLaw` only keeps two fixed factors: 0.9 for the gas, which contracts as it cools in the line, and 0.5 on a diesel, for its filter and its turbine (registers put it 4 dB below a petrol engine of the same size).

| Preset | Stationary test (R51.03, 0.5 m) | Target | Cabin, idle | Target | Cabin, full throttle | Target |
|---|---:|---:|---:|---:|---:|---:|
| City car 1.4 | 76 | 78 ±4 | 36.5 | 40-46 | 74.5 | 72-76 |
| Sport 4-cyl. | 88.5 | 86 ±4 | 46 | 45-56 | 74 | 82-98 |
| GTI turbo | 89.5 | 88 ±6 | 51 | 41-52 | 78.5 | 78-85 |
| Diesel | 76.5 | 74 ±4 | 41.5 | 43-50 | 70 | 68-75 |
| Inline 6 | 84 | 87-93 ±3 | 54 | 45-56 | 83.5 | 82-98 |
| V8, open valves; sport line | 99.5; 89.5 | 93 ±4 | 55; 51.5 | 45-56 | 92; 77 | 82-98 |
| Flat 6, open valves; sport line | 98.5; 90.5 | 96 ±3 | 51.5; 48 | 45-56 | 93; 84.5 | 82-98 |
| V12, open valves; sport line | 104; 91.5 | 108 ±4 | 56; 53.5 | 52-72 | 87.5; 83.5 | 88-98 |
| V10, straight-through line, race | 106.5 | 112 ±6 | 67 | 56-61 | 107.5 | 98-108 |

A real car with exhaust valves is type-approved with them closed: the register compares with the second value. Still below their
target are the city car's idle in the cabin (3.5 dB), the sport 4-cylinder at full throttle (8 dB) and the V12 with its valves
closed in the stationary test (12 dB); above it, the V10's idle (6 dB). At a track car's test point, three quarters of the
maximum speed, the V10 gives 113.6 dB(A).

These targets come from the Dutch RDW database (registration documents, values U.1 and U.3) and from *auto motor und sport*.
They say that a level is plausible, not that a sound is right.

**These figures do not say whether these positions and lines sound right: the ear decides.**

## Starting

Five attempts were rejected by ear: a whistle and hiss, "a vacuum cleaner" (« un aspirateur »); pure sine waves, "an alien
spaceship" (« un vaisseau extraterrestre »); random impacts on soft resonances, "pebbles in a plastic box" (« des cailloux dans
une boîte en plastique »); friction on very narrow resonances, "a latex balloon" (« un ballon en latex »); a loud note gliding at
constant volume, "a DJ drifting a CD" (« un DJ qui fait drifter un CD »). All of them had the right rhythm and the right average
spectrum: these measurements are not enough.

The model is now fitted to nine real starts: a Mazda MX-5, a Shelby GT500 and seven close-miked recordings from
[La Sonothèque](https://lasonotheque.org/search?q=demarrage) (including Peugeot 106 and 107, Citroën Saxo, Ford Courrier, Kia
Carnival and Iveco Daily). Sounds generated by ElevenLabs served as additional references, notably for the
V8: they guide by ear, without being worth a measurement. None of this is in this repository, and the site's sound remains
entirely simulated. `tools/analyze_starter.py` repeats part of these measurements (mesh line, rhythm, contrast) on your own recordings.

What these recordings taught:

- **It is mostly shaped noise, not spectral lines.** Above 800 Hz, the lines of the nine references cannot be distinguished from
  a random-phase control. Whitened, the residual is Gaussian: neither impulse trains nor comb, and a single peak, near the gear
  mesh frequency, below 800 Hz.
- **A fixed fine structure.** Bumps 40 to 100 Hz wide and 2 to 5 dB high, which do not move during cranking (correlation of 0.5
  to 0.97 between two halves of a recording, on seven references out of nine). Part of it may come from the room where the
  recording was made.
- **The attack.** A precursor at -22 to -35 dB, 8 to 20 ms of rise, a peak 10 to 15 dB above cranking (15 to 25 dB in the highs),
  fallen back within 30 to 60 ms, with several peaks. On a diesel, the peak is only 4 to 7 dB up.
- **Two distinct sources.** Between two compressions of a diesel, the mids drop by 12 to 19 dB, and the highs by only 3 to 7 dB:
  tooth contact follows torque, the brushes follow current.

Two hypotheses from the literature were not retained, for lack of finding them in these recordings: the two-inertia freewheel,
and a resonance that is more damped under torque.

What is simulated (`StarterSound`):

- **The starter depends on the engine.** Gear-reduction (small fast motor, planetary gearset, angled teeth) or direct-drive (big
  slow motor, straight-cut teeth, rougher); power, ring gear and pinion follow displacement.
- **The crankshaft.** A DC motor against compressions computed from the geometry, with gases that lose heat and unequal cylinders:
  the rpm and its swing emerge from this balance, and the model passes to the sound the torque that actually goes through the
  teeth. When this torque reaches zero, the teeth separate, then make contact again.
- **Contact noise and brushes.** The first follows torque, with a knee at 2 kHz; the second follow current. A weak, intermittent
  gear mesh line barely emerges from the noise.
- **The structure.** Everything goes through a dense response, specific to each engine and convolved: it gives the fixed bumps
  and the impression of a housing.
- **The sequence.** Several impacts: relay, plunger, pinion, contact resuming. Then the engine catches, the pinion withdraws, and
  the starter winds down discreetly.
- **The engine catches.** The engine computer enriches the mixture: the engine starts even from very low, climbs to 1.45 times its
  idle, which comes back down in about a second.

The fit is automatic (bounded CMA-ES on nine starts, checked on five others), touched up by hand on the attack, the V8 and the
diesel. Known limits: the V8 is missing lows below 400 Hz, probably the air pumped into the exhaust, and the moving arcs of one of
the recordings near 2.6 kHz are not reproduced. The V8 rests on very few recordings, and the 2 L diesel on 3 L recordings. Since
the sound is mostly noise, its main risk remains "the vacuum cleaner", which only the ear can rule out.

## The stroke

The stroke is not a stored setting: `V = π/4 × bore² × stroke × cylinders` derives it from the displacement and the bore, which remain what the share link keeps. The slider is another way of writing the displacement, as on a real engine: a longer crankshaft on the same bore, a stroker. When it moves, the bore stays and the displacement adjusts, rounded to a whole number; when the displacement, the bore or the number of cylinders moves, it follows. `web/src/lib/stroke.ts` does the sum, and so does the CLI's `--stroke` (`displacementForStroke`).

**Limits.** From 40 mm (a 2.4 L Formula 1 V8, 98 mm bore, so 39.8 mm) to 130 mm (Bugatti Royale, 125 × 130), narrowed so that the displacement stays between 600 and 7000 cc. The 0.5 mm step keeps the round trip exact: on the smallest cylinder, rounding the displacement moves the stroke by less than 0.09 mm, less than half a step. Going back to the starting notch restores the starting displacement, including a preset's. Beyond those limits, a preset, a link or the other two sliders are still allowed: the text gives the real stroke, the slider rests at its end, and nothing is rewritten until you touch it. The views draw to scale everything the slider can reach, from 0.36 to 2.2 bores.

**What the stroke really changes.**

- *Torque*, only through mean piston speed: above 24 m/s, `breathing` loses `0.012 × excess²`, without going below 0.55. It is a good indicator: flow through the valves, whose area follows the bore, reads on piston speed (Taylor's Mach index). A 39.8 mm Formula 1 V8 at 18,000 rpm does 23.9 m/s. Below this limit, at equal displacement, the curve does not move.
- *The sound*, by two paths that move together at constant displacement, separated by removing each in turn. The valves and the header follow the bore: for the same volume, a long stroke empties its cylinder through a smaller hole, and the pulse lasts longer. The difference stays small and changes sign with the drive: behind the car, −0.4 dB from 69 to 110 mm over a full-throttle launch, +1.3 dB at 5000 rpm held at full load; at the end of the pipe, the treble does not move (8-16 kHz against 500-2000 Hz, within 0.3 dB). The bore sets the block noise (Anderton's law, `60 log10 bore`): in the engine bay, 108.6 dB(A) at 96 mm bore, 102.9 at 76. The mean flow and the line follow the displacement.
- *The drawing and the gas*: the crank, the rod (1.6 strokes), the block height, the volume of each cylinder and the piston area.
- *The displacement*, if the bore stays: everything that follows from it.

**At 2 L and 4 cylinders, 6800 rpm** (compact body, sport line):

| | Oversquare, 96 × 69.1 | Square, 86 × 86.1 | Long stroke, 76 × 110.2 |
|---|---|---|---|
| Peak torque | 173.6 Nm at 4100 rpm | same | same |
| Peak power | 132 hp at 6250 rpm | same | same |
| Piston speed at redline | 15.7 m/s | 19.5 m/s | 25.0 m/s |
| WLTC | 8.85 L/100 km | same | same |
| 90 km/h | 6.70 L/100 km | same | same |
| LAeq, full throttle | 90.9 dB(A) | 90.0 dB(A) | 89.0 dB(A) |
| 8-16 kHz band, full throttle | 17.1 dB | 17.9 dB | 19.0 dB |
| LAeq, engine bay | 108.0 dB(A) | 105.2 dB(A) | 102.2 dB(A) |

At 8500 rpm, the long stroke reaches 31.2 m/s: 182 hp at 6750 rpm instead of 191 hp at 7800.

**What the stroke does not change, and why.** Three real effects are missing, and adding them would move every fingerprint, since every engine has a stroke: friction (`frictionTorqueNm` follows engine speed, not piston speed), inertia (`engineInertia` follows displacement, not crank radius or piston mass) and the speed of peak torque (a fixed share of redline). Consumption at equal displacement therefore does not depend on the stroke. Adding friction alone to consumption would be no more correct: a long stroke rubs more but loses less heat through its walls and burns faster (Filipi and Assanis, *International Journal of Engine Research* 1(2), 2000, read only through second-hand summaries). The model has neither, and showing only one would give the wrong direction: that balance remains to be done. The 0.55 floor remains a modelling choice: above 30 m/s, no real engine gives a reference.

## The gearbox

A part you choose and tune (`GearboxConfig`), independent of the engine: the same one can be fitted to two engines, including an
ill-suited gearbox. A zero value lets the manufacturer decide: the final drive and the torque rating then adapt to the car and the
engine, which is what the presets do. Choose a final drive and a torque rating, and nothing depends on the engine any more.

**Teeth, not ratios.** Each pair has whole numbers of teeth, coprime if possible, at a roughly constant center distance. Ratios,
speeds and gear mesh frequencies follow from them. The center distance follows the torque rating (70 mm for 300 Nm, scaling with the
cube root), and the module sets the number of teeth. A module too small for the torque requested lowers what the gearbox accepts:
the first-gear pinion tooth breaks first (Lewis). A front-wheel-drive final drive is a helical pair; in rear-wheel or all-wheel
drive, the gearbox is longitudinal (one constant-mesh pair, a direct drive if a ratio falls at 1) and the final drive is a bevel gear
set.

**An ill-suited gearbox:** too short, the rev limiter arrives before top speed; too tall, the car drags and stalls in manual. Beyond
what it accepts, it wears according to Miner's rule, with the sixth power of torque: 30 s just above its limit, about half a second at twice its limit. Then a tooth gives way.

**The types.** Synchros: the cone brings the shafts to the same speed, T = µFR/sin α (Socin and Walters), in a time J·Δω/T. So it
takes longer across a large gap. Dog gearboxes: no cone, the dogs drop in as long as the speed difference allows, and the impact is
worth ½J·Δω². Sequential: barrel, under 100 ms, ignition cut on upshifts, and on downshifts while the dogs come out, pedal to the floor; the clutch stays closed and slips under
the impact. Dual-clutch: the next gear is already engaged, torque passes from one disc to the other with no gap. Automatic: torque
converter, which multiplies by two at launch, then locks up. CVT: two pulleys and a steel belt, with no gears ("The CVT"). Electric: a two-stage reducer.

**A shift has stages:** declutching, leaving the gear (impossible under load, the teeth are pressed together), travel, synchronization,
engagement, re-engaging the clutch. With assist, the lever works the clutch. With the pedal, shifting without declutching grinds on a
downshift, because the cone does not brake a whole engine; on an upshift, you just wait for the rpm to fall, like a double-declutch. A
blip of throttle in neutral, with the clutch engaged, brings the input shaft back up: that is the double-declutch.

**No more timer in place of this part.** The input shaft is a real inertia: disc, shaft, gears. In neutral, it turns with the engine if
the clutch is closed, which is the case with the pedal up. The driveshafts twist (6000 Nm/rad): the natural mode goes from 2 to 3 Hz in
first gear to about ten hertz in the top gears, and gives the jerks when you get back on the throttle. Efficiency comes from the stages
(helical 98.5%, straight-cut 99%, bevel 95.5%) and from a speed-dependent drag.

### Its noise

Nothing is played back: everything is a force on the bearings, going through a single fixed response, that of the casing. More than 99%
of this noise travels through the structure (Rust, Brandl and Thien, 1992), and the spectral lines sweep past its resonances. The sound
never reads the engine rpm to make the teeth whine: only the shaft speeds and the torque. It has its own random generator, and without
`setGearbox` it stays silent and costs nothing.

- **The whine** is the transmission error of the loaded pairs, tooth by tooth. The depth of each harmonic comes from the contact ratios:
  2 Sinc(k εα) Sinc(k εβ) (Velex, 2012), plus a remainder due to defects, because a whole-number contact ratio erases nothing on real
  teeth. With torque, it passes through a minimum where the profile is modified, as on the NASA test rig (TM-105331), and it depends on
  the flank: the coast flank is less carefully finished. Off load, it dies out. On a road gearbox, the lines stay discreet; with
  straight-cut gears, they are clearly heard: 16 dB of difference on average at steady rpm, from 7 to 22 dB depending on load. NASA
  measures 7 to 17 dB, 22 at best (TM-106511).
- **It is not a sine wave.** Measured on real reverse gears (Peugeot 106, Saxo, Golf), straight-cut even on a road car: a line beats by 2.6
  to 4.5 dB from one 46 ms window to the next, and sometimes vanishes for a whole second; as much energy in a ±100 Hz skirt as in its peak;
  the harmonics drop by about 3 dB each. Hence a once-per-revolution runout and a per-tooth defect, which come back every pinion × wheel
  teeth, a skirt and a swing on each harmonic, and a speed never held better than a few centimeters per second.
- **The rattle** is not triggered: the idler gears are simulated within their backlash, shaken by the cyclic irregularity of the input
  shaft. It arises above Rust's threshold, J·α > drag, and goes quiet as soon as you declutch, because nothing is shaking the input shaft
  any more. A V12 runs too smoothly for this, a diesel with a single-mass flywheel rattles, a dual-mass flywheel removes it, and so does a
  torque converter. The impacts fall in phase with the firings.
- **Shifts:** the cone rubbing, the sliding sleeve (two impacts, the double bump), the engagement impact, the backlash take-up when torque
  changes direction, much stronger on wide dog teeth. When the sleeve is forced, a tooth strikes on each pass, irregularly, at the frequency
  of the speed difference, and the lever bounces near 120 Hz: measured on a real grind, like the casing bumps near 700 Hz, 2.1, 4 and 6 kHz.
- **Reverse** is straight-cut with no profile modification in the simulator, as on many cars: its defects dominate even at low load, which makes it the loudest
  gearbox noise on a road car.
- **The rest:** the oil and the bearings, the slipping clutch, the release bearing with the pedal down.

Accepted limits. The real module and helix angle of production gearboxes cannot be found: they are assumed. No isolated recording of rattle at
idle has been found: its shape comes from the literature (one burst per firing, above 1 kHz), and from an idle of a rally car whose highs beat
at the firing rate. The sound does not follow oil temperature or wear, and automatic gearboxes have no planetary gearset: their lines are those
of a parallel-shaft gearbox. **The measurements say that the structure is that of real gearbox noise, not that it sounds right: the ear decides,
**

### The CVT

Two pulleys whose sheaves move apart, and between them a steel belt that pushes: a few hundred elements threaded on two sets of rings. One
pulley opens and the belt sinks into it, the other closes and the belt climbs: the ratio slides from 2.65 to 0.38 without ever cutting the torque. Ahead of
it, the automatic's torque converter; behind it, a reduction pair and the final drive (`GearboxKind::Cvt`, `cvt.hpp`).

**Geometry decides.** The belt length is fixed: at ratio i, its two radii follow from it (`cvtRadii`), and with them the belt speed, the position of
the sheaves and the torque rating. The primary pulley is at its smallest at the lowest ratio: that is where, at launch, it passes the least torque. The
reference box is a Jatco CVT8; another size follows from the torque rating (lengths scale with its cube root, like the other gearboxes).

**Its losses are measured.** The EPA bench data (2019, tested by FEV) give this box's efficiency, pressure and pump, at 85 °C. The clamping
pressure follows T/R above a floor (`cvtClampBar`, 1 bar of standard deviation over 294 points); the pump costs according to pressure and rpm; the rings and
the elements, which do not run at the same speed on two different radii, rub, and more so the harder they are clamped. Together they match the lost
torque to within 1.3 Nm (standard deviation) on the points kept by the test. That is what sets it apart from a geared box: at ratio 0.4 and 2000 rpm, the measured
box already takes 10 Nm to pass 25 (60% efficiency), and less than twice that to pass 150 (88%).

**The control unit** looks, for the power the pedal asks for, for the rpm that burns the least (`cvtLineOf`, derived from the same balance as the fuel
meter, with no per-car table), with a floor near 1150 rpm (EPA). Hence the rubber-band effect: flat out, the engine climbs to its power peak and stays there
while the car accelerates; at steady speed, it barely turns, throttle wide open. The throttle is electronic: the pedal asks for a share of what the
car can give at that speed, not for an opening. Normal keeps 20% in reserve, Eco none. In **Sport**, **Track**, with the **paddles** and in manual, it
imitates gears (seven, adjustable from 2 to 10), which the variator reaches without cutting the torque.

**The ratio does not change instantly.** The pump has to fill the pulley that closes, and the belt only changes radius while turning: a tip-in
first raises the rpm, then pushes, and the control unit limits what the engine's inertia takes back from the wheels. An emergency stop leaves no time to come
back to the lowest ratio.

**Its limits.** Beyond the torque rating, the belt slips on the primary pulley, heats up, scuffs, then breaks. The stock box is sized for its engine and
never slips; a box chosen too weak does.

**Its noise** (`VariatorSound`): each element settles as it enters a pulley, then leaves. The line sits at the belt speed divided by the thickness of one
element: 2.7 kHz at 4 m/s, with the 1.5 mm of a recent belt. The first ones, at 2.2 mm, rang at 2.27 kHz at 5 m/s (SAE 2004-40-0032), which is
what the same division gives. It slides with speed, with no shift step. Added to it are the pump ripple, the rubbing noise of a slipping belt, and the
gears of the reduction pair and the final drive.

Measured with `--scenario wltc --fuel 1` and `--scenario cruise --kmh 100` (`--gearbox cvt`, `converter`, `synchro`):

| Engine | Gearbox | WLTC (L/100 km) | Steady 100 km/h (L/100 km) | Rpm at 100 km/h | 0 to 100 km/h |
|---|---|---|---|---|---|
| `city_14` | CVT | 5.55 | 4.61 | 1935 | 12.0 s |
| | automatic | 6.71 | 6.33 | 3310 | 13.4 s |
| | synchromesh | 6.76 | 6.12 | 3258 | 13.5 s |
| `hot_hatch_na` | CVT | 6.47 | 5.29 | 1614 | 7.7 s |
| | automatic | 8.84 | 7.67 | 3062 | 8.7 s |
| | synchromesh | 9.06 | 7.43 | 3013 | 9.0 s |
| `inline_six` | CVT | 8.69 | 6.34 | 1428 | 6.1 s |
| | automatic | 12.33 | 9.33 | 2674 | 6.9 s |
| | synchromesh | 13.07 | 9.04 | 2628 | 6.9 s |

**Read this with care**: a good part of this gap comes from the other gearboxes, which the simulator gears short (their top gear lands near top speed), and
not from the CVT alone. A recent eight- or nine-speed automatic has a spread close to its own, and the gap would be much smaller there.

**Assumed, for lack of a source**: the center distance (171 mm) and the smallest radius (32.5 mm), the piston areas, the share of the pump flow that moves the
pulleys, the shares of inertia the control unit allows itself, the energy that destroys a belt, the inertia of the input pulley, and, in the sound, the share
of the step that remains at the passing frequency, the defects of the elements, the pump ripple and the roughness of slipping. The losses are those of a warm
box: they do not follow the oil temperature. **No isolated recording was used: the ear decides.**

Sources: [EPA, "2013 Nissan Jatco CVT8 Transmission - Test Data Package"](https://19january2021snapshot.epa.gov/sites/static/files/2019-07/2013-nissan-jatco-cvt8-transmission-test-data-package-dated-07-15-19.zip);
[SAE 2016-01-1141](https://19january2021snapshot.epa.gov/sites/static/files/2016-10/documents/2016-01-1141-model-mid-size-car-w-cvt-using-alpha.pdf) (the rpm floor);
[Honda R&D 31-2](https://global.honda/en/technical-review/PDF/031-2/31-2_74e.pdf) (the 11° angle);
[SAE 2004-40-0032](https://saemobilus.sae.org/content/2004-40-0032) (the passing frequency).

### The roller variator

A scooter's gearbox (`GearboxKind::Rollers`, `roller_variator.hpp`, `driving_rollers.cpp`): a rubber belt between two pulleys, with no control unit, no pump
and no torque converter. Nobody commands the ratio: it comes out of a balance.

**Two thrusts against each other.** In the driving pulley, six rollers flung outwards by the rotation climb a ramp and squeeze the sheaves: the faster the
engine turns, the higher the belt climbs. At the back, a spring and a torque cam squeeze the other pulley and bring it down again. The engine speed where the two
balance is the one the engine holds, at any road speed: lighter rollers make it turn faster, and so does a stiffer spring. Uphill, the torque pushes on the
cam, and the gearbox shifts down by itself.

**The belt.** Its length is fixed: its two radii and the travel of the sheaves follow from it at ratio i (`rollerRadii`, `rollerTravelAt`). Its pull follows
Euler along the arc that slips (`rollerBelt`). It loses what it spends wedging into the grooves and coming out of them: a single coefficient (0.122) gives back
the 500, 750 and 1000 W measured at 3150, 4560 and 6000 rpm by Łatas and Kot. It slips by 8 % in the shortest ratio and 2 % in the longest, at full load
(Honda): one law gives both.

**The centrifugal clutch** is at the back, on the driven pulley. Its shoes rub inside a drum above some engine speed (`rollerClutchNm`): the engine therefore
idles without moving off, and without a pedal. Below that speed, wheels and engine are apart: a scooter has no engine braking down to a stop.
The belt itself always turns: the idle control counts what it takes, like an idle screw set with the belt in place.

**Sizing** (`designRollers`) starts from the engine: the belt grows with the torque, the spring and the cam with it, and the mass of the rollers is the one that
holds the speed of peak power. Four settings depart from it: the mass of one roller, the clutch-in speed, the stiffness of the spring, and the two extreme
ratios. An overloaded belt slips, heats up, then breaks, like the CVT's.

On `scooter_50` (`--scenario launch --seconds 40 --trace`), engine speed at each road speed, from a standstill at full throttle:

| Mass of one roller | 20 km/h | 30 km/h | 40 km/h | 50 km/h | 40 km/h reached at (initial idle included) |
|---|---:|---:|---:|---:|---:|
| 4.5 g | 7938 | 7850 | 7752 | 7716 | 10.3 s |
| 6.3 g (stock) | 7168 | 6966 | 6859 | 6806 | 9.4 s |
| 8 g | 6422 | 6130 | 6018 | 6394 | 10.4 s |

Too light or too heavy, the rollers cost one second: the engine is no longer at its best speed. At 8 g, the gearbox is at the end of its travel before
50 km/h, and engine speed climbs again with road speed. The computed 6.3 g falls within what is sold for a 50 (4 to 8 g), and the clutch-in at 3190 rpm within
that of a Yamaha Vino 125 (3200 ± 300).

**Its noise** (`VariatorSound`, the CVT's, with rubber): the cogs entering the pulleys, moulded and hence regular, damped ten times more than steel, and the rubbing
of a slipping belt. **No isolated measurement was found: the ear decides.**

**Assumed, for lack of a source**: the ramp of the rollers and their travel (27 to 39.5 mm from the axis), the angle of the cam (it gives half of the thrust in the
shortest ratio), the stiffness of the spring, the pitch of the cogs (9 mm), the friction of rubber (0.26), the share of bending that is lost, the inertias of the driven
pulley and of the drum, the speed at which the clutch passes full torque, the speed of the sheaves, the energy that destroys a belt, and the whole level of the noise.
The belt does not wear, and its friction does not follow its temperature.

Sources: [Łatas and Kot, 2023](https://journals.pan.pl/Content/127898/PDF/BPASTS_2023_71_5_3457.pdf) (a 17.5 × 765 mm belt, 0.13 kg/m, its losses);
[Honda R&D 17-1](https://global.honda/en/technical-review/PDF/017-1/017-1_73e.pdf) (the angle, the slip);
[Yamaha Technical Review 28](https://global.yamaha-motor.com/jp/design_technology/technical/pdf/chapters/YMC-TR28_Product_01.pdf) (the ratios, 2.493 to 0.789);
[the rollers of a 50](https://scooterfocus.bobatkins.com/scooter_variator_tuning_roller_weight.html).

## The automatic's shift modes

Five modes (`ShiftMode`, `core/src/shift_logic.cpp`). No rpm is written per car: every point comes from `ShiftMap`, computed whenever the engine or the car changes from the torque curve, peak torque and power, and the gear steps. **Normal stays the original logic on a flat road, but for one rule**: no mode shifts up while the driven wheels spin past the tyre's peak ("The tyre, slip control and the start").

| | Upshift point, light foot | Full throttle | Downshifting | Other |
|---|---|---|---|---|
| **Eco** | just enough to land above its floor | between peak torque and peak power (35%) | kickdown at 96% pedal; on the brakes, below 30% of max rpm | also upshifts on lift-off; lock-up from 84% speed ratio |
| **Normal** | `max(2.6 × idle, 0.38 × max)` | 96.5% of max | kickdown at 85% below 42% of max | original |
| **Sport** | above the floor (55% of the peak-torque rpm), times the gear step | where the wheel forces cross, between 97.9 and 98.5% of max | kickdown at 65%; on the brakes as soon as the engine stays below 75%; throttle blip | no upshift in a corner; remembers the foot for 4 s |
| **Track** | at most 92% of its full-throttle point | 99.5% of max, practically the limiter | kickdown at 45%; on the brakes below 88% | no upshift in a corner; remembers the foot for 10 s; shorter shifts; lock-up at full load |
| **Paddles** | never by itself | at the limiter (99.8%), to protect the engine | below its floor, so as not to stall | the driver decides; `requestShift` refuses what would over-rev; the autopilot does not use them and drives in Normal |

At the same pedal, Eco < Normal < Sport ≤ Track at every demand and in every gear (`upshiftPoint`, checked on all presets). **Demand** is the pedal position; Sport and Track add its rate (a pedal going down fast counts ahead) and its memory (lifting for a moment does not bring back gentle shifting). Braking and cornering raise it: the gear stays for the exit.

**The crossing** is the rpm where the next gear pulls as hard at the wheels as this one, computed on the curve. Sport uses it while it stays below the limiter, but on these curves it only falls below maximum rpm in the V10's top gears: nearly everywhere, pulling to the end is what pushes hardest. So Sport shifts beyond peak power, not at it. And Normal already goes to 96.5% at full throttle: the modes differ most at half pedal, not on the floor, where Normal, Sport and Track are a hundred rpm or so apart. Measured, rpm when the 1st-to-2nd shift starts, from rest:

| Engine | Pedal | Eco | Normal | Sport | Track |
|---|---|---|---|---|---|
| City 1.4 | 60% | 2890 | 3664 | 5393 | 6059 |
| | 100% | 4401 | 5985 | 6109 | 6171 |
| Six (8000 rpm) | 60% | 3495 | 4728 | 6846 | 7832 |
| | 100% | 5817 | 7725 | 7883 | 7964 |
| Diesel four (4500 rpm) | 60% | 2451 | 2987 | 3898 | 4401 |
| | 100% | 3165 | 4345 | 4435 | 4480 |

**To avoid hunting:** it only upshifts if the engine lands above the floor (2% margin), and if the next gear pulls, 10% below the landing rpm, a share of the road resistance chosen so as not to fall back under the kickdown threshold (1.25 to 2.6 times). It only downshifts to accelerate if the engine stays below 88% of the lower gear's upshift point and if the wheels gain from it, given what the tyres can transmit: one gear less on spinning wheels brings nothing. Right after a shift, it only goes back if the car has really stopped pulling. And if the road changes under the gear (a climb, a trailer) so that it no longer holds the reserve it needed to be chosen, the foot asks for more than that reserve leaves (above 1/reserve) and the car no longer gains (under 0.3 m/s²), it takes the lower gear back, if it pulls more and would not upshift at once: below the kickdown threshold, nothing else did it. A weak car thus stayed in 4th at 1500 rpm on a 3 % climb, gaining 0.25 km/h per second, when 3rd pulled 1.8 times more at the wheels; the eight journey fingerprints (inline six, from Eco to Track mode) did not move. All this applies to the modes other than Normal, and to Normal as soon as the road is not flat (slope, trailer): on the flat, its original logic has none of these guards, and can still hesitate for a moment between 1st and 2nd at a very light pedal.

**At the end of the range, no waiting.** Between two shifts, the logic leaves a delay (`gapSec`, 2.5 s in Normal), which is only there to avoid hunting. A thousand-horsepower car runs through a gear faster than that: it sat on the limiter for the rest of the time. In Normal mode, pedal to the floor and engine past its full-throttle upshift point, the gear now goes up as soon as 0.4 s after the last one (`upshiftDue`), on a host's wheels too. The other modes already did so at the limiter.

**Shift duration** stays the gearbox's own, with one deliberate exception: Sport (0.85) and Track (0.7) shorten the piloted clutch and the handover, and cut more torque during an upshift on a dual-clutch or torque-converter box. That is what real controllers do: more hydraulic pressure, a firmer clutch, at the cost of a harder shift. A sequential gains nothing: its barrel has its own duration. A manual gearbox is never touched.

**Torque-converter lock-up** depends on the mode: from an 84% turbine/pump speed ratio in Eco (90% elsewhere), and up to full load in Sport and Track, from first gear in Track.

**Consequences:** with grip held (sport slip control), 0-100 is always at least as good in Sport as in Eco (checked on every preset and gearbox). Without slip control too, now that the gearbox no longer shifts up while the wheels spin (checked likewise): before, Eco won in seven cases out of a hundred and fifteen, by up to 0.89 s (`v8_supercharged`, torque converter), because shifting up earlier took off the wheels a torque they were not passing; on a city journey, Eco uses less fuel than Sport (`consumption()`).

## The autopilot's journeys

`step` follows a journey (`DriveScenario`, `core/src/driver_scenarios.cpp`): a list of data, with no logic. A leg gives its start, its target speed, the most pedal, the slope, the corner radius and what to call it. The journey also has a driving style (pedal rates, gain, braking margin and force, anticipation, accepted lateral acceleration) and may pull a trailer. `City`, the first, is the original loop, values unchanged: its fingerprints did not move.

| Journey | What you hear |
|---|---|
| `city` | city, traffic light, expressway, overtaking: the original loop |
| `stop_go` | a jam: first and second, very little throttle, never above 40 km/h |
| `country` | straights at 90, bends of 45 to 150 m, small hills |
| `motorway` | slip road at full throttle, cruise at 130, overtake with a kickdown, an incline, the exit |
| `mountain` | 8 to 10% going up, 18 m hairpins, then the way down |
| `drag` | 16 s at full load from rest, hard braking, a slow roll back |
| `track` | full load, heavy braking, corners at 0.95 g; does not go through a standstill on every lap |
| `hill_start` | stopped on 12 then 16%, pulling away |
| `towing` | 1500 kg more to pull, a 5% climb, the descent |

**What the car feels:**

- **The slope** adds `m g sin θ` to the resistance, and loads the rear like an acceleration: a rear-drive car spins less there than a front-drive one. It changes progressively, at 2% per second.
- **The corner** limits speed to `√(a R)`, with the driver's lateral acceleration `a`, and costs 5% of the lateral force (tyre slip). It also makes the sporty modes hold their gear.
- **The trailer** adds its mass to accelerate and to brake (it has its own brakes), its tyres and its air.

**The driver** keeps the original calculation (pedal to hold the speed, plus the error to the target), and on the new journeys adds anticipation: the speed not to exceed now in order to reach the next leg's, at the intended deceleration. That is what makes it brake before the corner. `underpowered()` says when, foot to the floor, the car does not reach the target; the site shows it. It also says so when the driver, in a hurry (a leg where the pedal goes to at least 0.7), is at the pedal ceiling and at this rate the car will not reach the leg's speed before it ends: it still accelerates, but lacks the strength. This signal changes nothing in the physics.

**Changing journey while driving** keeps the speed: the new journey is joined at its first leg that moves, and the slope arrives progressively.

**What the model cannot do:** the car does not roll back (speed stays positive), so a hill start assumes hill hold. Grip only depends on the chosen compound: no tyre width, no downforce, no lateral load transfer. A corner is therefore no faster on a wider car. Line and position on the road do not exist: a leg lasts a time, not a distance, and a weak car simply does not reach its speed before the leg ends. The modes rest on steady-state curves: turbo lag does not enter the computation of the points.

## Stalling

With a manual gearbox, nothing protects the engine. Below idle, combustion becomes unstable and torque collapses. Too low in gear, each firing
gives a jolt: the car judders. Below 68% of idle, if the clutch connects the engine to the wheels, it stalls: no more combustion, and the starter
has to be run again. Pressing the clutch avoids it. The only exception, to make it possible to pull away on the keyboard: in first gear, the clutch
stays assisted until it has gripped. The controlled clutch of an automatic gearbox opens in time.

**With real pedals** (`setClutchFoot`, `revforge_vehicle_set_clutch_foot`), that help goes away: the pedal alone closes the clutch, pulling away included.
The disc bites from a quarter to 85% of the released travel, as the square of what is left, and the plate follows a foot that lets go of everything in 60 ms (assumed).
Dropped at once without throttle, every engine stalls; a city car pulls away when eased out over a second and a half at half throttle; a Formula 1 car, idling at 3,800 rpm
with a tall first gear, still stalls in two and a half seconds and needs five of slip. Shifting without the clutch grinds, unless the revs happen to match. A sequential gearbox only
needs the pedal to pull away, its control unit cutting the ignition on the move; a gearbox without a pedal is unchanged. The lever of an H pattern (`requestGear`) goes straight to
the gear asked for, with the other's refusals: no over-revving, no reverse while rolling. Tests: `tests/levier_test.cpp`.

## The rev limiter

A test protects it: without the cut, the sound only varies by 4 to 6 dB and resembles a held note.

- **Clean cut:** the pressure falls by 95% at the next firing, with no smoothing, and whatever follows the flow falls with it: pumping, hiss,
  intake, rumble. The sound stutters with 15 to 20 dB of contrast.
- **Never two identical bounces:** the engine computer resumes to within one firing.
- **No turbo dump:** the throttle stays open, so there is no vacuum to open the valve. A test checks this on the model.
- **Pops:** fuel still arrives during the cut, and can ignite when it resumes.

## Lifting off

- **Fuel cut:** exhaust pressure drops, the engine is now just a pump.
- **Pops:** unburned fuel ignites in the pipe, especially just after lifting off, never at idle, under load or on a diesel. It is a wave that makes
  the pipe resonate according to its length and the displacement. Strength, brightness, duration and frequency depend on the exhaust. A first attempt
  using white-noise cracks sounded like "a pebble on the underbody" (« un caillou sur le fond de caisse »).
- **Their strength** follows the square root of their energy: an ordinary pocket, 90 J; or, set to "strong", the whole charge of a cylinder let through,
  1.2 kJ in half a litre, and more if the compressor is still blowing.
- **Louder at high revs:** a flame in a pipe is turbulent, and travels as the gas's agitation to the power 0.7. The
  outlet radiates the variation of the flow it pushes: it counts twice, hence piston speed to the power 1.4, from
  9 m/s. At equal strength, a bang stood 15 to 20 dB above the engine at mid revs and drowned in it near the limiter;
  eighteen real overruns are at 10 to 20 dB between 1 and 8 kHz. A strong bang now stands 8 dB (flat-six) to 19 (V10)
  above it, at 85 % of the maximum engine speed.
- **In volleys:** nearly one time in two, the still-hot pipe lights the next charge, two to four cracks 42 to 64 ms apart.
- **Their colour** is that of thirty-four recorded pops: the octaves from 500 Hz to 2 kHz 5 to 8 dB below the total, still −13 dB at 4 kHz and −17 at 8 kHz,
  in dB(A), all fading together in 30 to 40 ms. A sharp, broad crack, not a rumble.
- **Turbo:** the blow-off valve opens under manifold vacuum and empties the duct; without it, air comes back through the compressor in bursts (flutter). The shaft keeps its momentum: its whistle falls slowly, faster when the valve still lets it pump air. See "The turbo".

## Consumption

Fuel, oil and energy are a **reading** of what the engine does: they are integrated at every 1 ms step of `DrivingModel`
(`core/src/consumption.cpp`), and nothing flows back into the physics. Mass does not fall as fuel burns, and the sound does not change: the golden hashes are the same with and
without the meter, checked by removing it on a private copy.

### The method: an energy balance

```
fuel power = (brake torque + friction + pumping past the throttle) × ω × enrichment / indicated efficiency
```

- **Brake torque and friction:** those of the model, at each step.
- **Pumping:** it comes from a pressure difference, so never more than one atmosphere across a closed throttle, that is at most 1 bar of mean
  pressure. It depends on manifold pressure, itself set by the work asked for: a straight line, solved directly. Above full atmospheric load there is no throttle. A diesel has none.
- **Indicated efficiency:** 0.405 for naturally aspirated petrol, 0.375 for turbo (lower compression), 0.46 for diesel. It loses up to 8% below 2000 rpm (the gas gives heat to the walls)
  and up to 22% at low fill (10% on diesel). A cam that is not the
  stock one multiplies it by the work it draws from each gram of air ("The cam").
- **Enrichment:** from 85% of full load, down to λ = 0.88 naturally aspirated and 0.82 turbo, the more so at high power. Diesel stays lean.
- **Fuel:** petrol 0.745 kg/L, 42.9 MJ/kg, 3.17 g of CO₂ per gram; diesel 0.832 kg/L, 43.1 MJ/kg, 3.15 g/g. Common values, quoted from memory and not re-read in the JEC report
  I was looking for; only the diesel row of an Irish EPA table was seen (43.31 GJ/t, 73.3 t CO₂/TJ). Check: Ford states 268 g/km for 11.8 L/100 km, or 2.27 kg/L, against 2.36 kg/L here.

Without any tuning, this produces: zero on the limiter, engine off, stalled, or foot off in gear (torque as negative as a motored engine's), a non-zero idle, a full load dearer than the
best point, a low load dearer still, a big engine using more at the same speed, a short gear using more, and a slipping clutch or tyres burning for nothing. **The cold engine is in "Engine temperatures":** the
figures below are warm.

### Why not air flow, and what it confirms

The second method starts from displacement, rpm and fill. It serves as a check (`lambdaAverage`, shown by `--fuel 1`). Since the model's torque is proportional to fill, it amounts to dividing `fill × full load` by an efficiency.

It was not chosen because that fill carries a **pumping term of 3.2 bar** (`pumpingTorqueNm`): more than a pressure difference can give, because it also sets the engine braking. At low load the model therefore opens the throttle
wider than a real engine. If both methods agreed, λ would be 1 on petrol. Measured:

| | Idle | 90 km/h | 120 km/h | WLTC |
|---|---|---|---|---|
| City car 1.4 | 0.51 | 1.16 | 1.12 | 1.13 |
| 2.0 naturally aspirated | 0.43 | 1.01 | 0.96 | 1.01 |
| 2.0 turbo | 0.45 | 1.05 | 1.03 | 1.03 |
| V8 5.0 | 0.48 | 1.22 | 1.15 | 1.13 |
| Diesel van | 8.0 | 3.0 | 2.9 | 3.4 |

On the move, the two methods agree within 25%. Air flow would give more fuel, further from published figures: 7.9 L/100 km on WLTC for the city car, instead of 7.0. At idle the comparison is worthless: the model's fill only balances friction there, without pumping.

### Oil

It passes the rings and valve guides, and evaporates from the liner. The model is an **order of magnitude, within a factor of three**: `(0.6 × litres × krpm + 0.1 × kW)` g/h, times 1.3 with a turbo and 1.2 on diesel, while the engine turns, even without combustion.
Those two factors are assumed: the source says "more", with no figure. Age, oil level, pressure and temperature are not simulated.

Sources disagree with each other. The Kolbenschmidt/MS Motorservice booklet (read) says all of: 0.5 to 1 g/kWh on a test rig for good sealing, under 0.05% of fuel on a modern engine (40 mL/1000 km at 8 L/100 km), and a 0.5% limit (0.4 L/1000 km).
Yet 0.05% of fuel is about 0.13 g/kWh. The 0.1 to 0.5 g/kWh range in the original request was not found in a source I read; GM allows 1 quart per 2000 miles (seen quoted). The model sits between them: see the table.

### Electric

Power at the battery: motor power divided by an assumed efficiency of 0.90, and multiplied by it when recovering. No fuel, oil or CO₂. No charging losses, heating or auxiliaries.

### Against published figures

Nothing is tuned preset by preset: only three efficiencies and two oil coefficients are global choices.
Measured with `revforge-render --out none --preset X --scenario idle|cruise|wltc [--kmh N] --fuel 1`, hot, no start-stop, flat road, with the model's automatic gearbox. The WLTC is the real class 3b trace. Figures measured with the new turbo model, still being tuned: turbo presets may move by 1 to 2%.

| Measure | Preset | Target | Source | Model | Gap |
|---|---|---|---|---|---|
| Best g/kWh, petrol | `city_14` | 225 to 250 | Wikipedia: 1NZ-FXE, Saturn (citing Muta et al.) | 245 | in range |
| Best g/kWh, turbo | `hot_hatch_turbo` | 245 | Wikipedia: Ford EcoBoost | 240 | −2% |
| Best g/kWh, diesel | `diesel_four` | 197 to 205 | Wikipedia: 1.9 TDI, N47 | 196 | just below range |
| At peak power, petrol | `city_14` | no source read | | 304 | |
| Idle, 2.0 L petrol | `four_cyl_sport` | 0.61 L/h | DOE, Fact #861 (seen quoted) | 0.77 | +26% |
| Idle, V8 | `v8_cross_plane`, 5.0 L | 1.48 L/h for a 4.6 L | DOE (seen quoted) | 1.83 | +24%, +14% scaled to displacement |
| Idle, 2.0 L diesel | `diesel_four` | 0.64 L/h | DOE (seen quoted) | 0.46 | −28% |
| 77 km/h, 1.4 TSI | close settings, 1270 kg | 4.5 L/100 | km77, Golf VI 1.4 TSI DSG (read) | 5.1 | +12% |
| 98 km/h, 1.4 TSI | same settings | 5.6 L/100 | km77 (read) | 6.2 | +10% |
| 120 km/h, city car | `city_14` | 6.0 to 6.4 | km77, i10 1.2 84 hp (seen quoted) | 7.35 | +15 to +23% |
| 120 km/h, GTI | `hot_hatch_turbo` | 7.1 | km77, Golf GTI 220 hp, hilly route (read) | 8.31 | +17% |
| 120 km/h, diesel | close settings, 1400 kg | 5.9 | km77, Golf GTD, same route (read) | 7.3 | +24% |
| WLTC, city car | `city_14` | 5.3 to 5.5 | Sandero 1.0, i10 1.2 (listings, seen quoted) | 6.76 | +23 to +28% |
| WLTC, GTI | `hot_hatch_turbo` | 7.1 to 7.3 | Volkswagen (seen quoted) | 8.90 | +22 to +25% |
| WLTC, V8 | `v8_cross_plane` | 11.8 to 12.1 | Ford, Mustang EU sheet 2022 (seen quoted) | 13.9 | +15 to +18% |
| WLTC, diesel | `diesel_four` | 6.9 to 8.3 | T6.1 2.0 TDI, auto-data (seen quoted) | 7.58 | in range, the driver restarted the engine once |
| WLTC, electric | `electric`, 1800 kg | 13.0 to 14.4 kWh | Model 3, Tesla and FIA (seen quoted, at the plug) | 17.5 kWh, at the battery | +22 to +35% |
| Oil, share of fuel, WLTC | `city_14` | under 0.05%, limit 0.5% | MS Motorservice (read) | 0.10% | twice "usual" |
| Oil, mL/1000 km, WLTC | `city_14` | 40 to 400 | MS Motorservice (read) | 62 | in range |
| Oil, g/kWh, motorway | `city_14` | 0.13 to 1 | MS Motorservice (read, and derived) | 0.23 | in range |

"Read": the page itself. "Seen quoted": a search excerpt or a repeat, without the original document. 90 km/h and 130 km/h have no source read:
the model gives 5.8 and 8.3 L/100 km on the city car, 7.5 and 9.3 on the GTI, 10.9 and 11.9 on the V8, 6.4 and 10.3 on the diesel van.

### What misses

**The model reads high on the road:** about 15 to 25% at steady speed and on WLTC, except the diesel van. The 77 km/h, 98 km/h and custom diesel rows date from before the rolling resistance correction, which lowers them a little; they were not remeasured. Official figures include a cold start (which costs) and often start-stop (which saves), both absent here: they pull in opposite directions. The cold start, measured since with `--start cold`, costs 1 to 3% over the cycle here (see "Engine temperatures"); start-stop is not measured. On the city car's WLTC, the 29% gap splits into:

- a little energy to supply, despite rolling resistance now at 0.0095: the preset weighs 1100 kg and loses 7% in the gearbox, plus its drag;
- about 8% of efficiency: 361 g/kWh over the cycle, against an estimated 335.

The model's automatic gearbox matters little: a driver following longer gears, as the regulation does, only gains 3 to 8%.

**Electric still reads high:** CdA of 0.70 against 0.47 on a Model 3, and a figure at the battery compared with official figures at the plug, which include charging losses and so flatter this comparison. The rolling and motor drag corrections took it from 22.2 to 17.5 kWh/100 km.

**Diesel idle reads low, petrol idles read high,** and all three turn at 850 rpm, higher than some real engines. No alternator or accessory is simulated.

**With the automatic gearbox, the engine can still die** on `diesel_four`, once during the WLTC, rolling at low speed in first with the clutch open: its idle control does not catch it. It now declares a stall, so the site offers a restart, but the cause remains.

**Turbo and gearbox settings count:** these figures follow the model's real torque and pressure, and will move if those parts change.

## The 80s body

`Body::Retro` is a sharp-edged three-box coupe. It adds no computation: `BodySpec` gives its figures and the rest follows: drag, top speed, final drive, source placement, line length, driver's head. The other bodies do not move.

| Quantity | Chosen | Where it comes from |
|---|---:|---|
| Cd | 0.40 | Wikipedia's list (read): Capri III 0.374, 280ZX 0.38, Mark VII 0.38, Cougar 1983 0.40, XJS 0.40, 1982 Volvo 740 0.41; but Sierra 0.34 and E30 M3 0.33: not everyone was there. Picked inside the requested range, at the top of a wider real one |
| Frontal area | 1.85 m² | **Assumed.** No published value read. The 0.84 × width × height rule (seen quoted, without the original page) would give 1.88 m². Check: the Volvo 740 Turbo's CdA of 0.808 m², read, with Cd 0.41, implies 1.97 m² for a bigger car |
| CdA | 0.74 m² | The only figure the physics reads: Cd and area are not separate there |
| Dimensions | 4.25 × 1.65 × 1.36 m, 2.50 m wheelbase | E30 325i coupe (Auto-Data, read): 4.325 × 1.645 × 1.38 m, 2.57 m. Capri 2.8i (seen quoted): 4.35 × 1.70 × 1.30 m, 2.565 m. Shorter than both: a **choice** of a short wheelbase |
| Mass | 1100 kg when choosing the body, 1150 kg in the preset | E30 325i: 1145 kg (Auto-Data, read), 1180 kg (seen quoted). Capri 2.8i: 1170 kg (seen quoted) |
| Rims | 14 inches | 5.5J × 14 with 195/60 R14 on the 325i (read). The radius stays the shared formula: 273 mm, for about 295 mm in reality |
| Gearbox | 5 speeds | Common at the time, with no source read to pin it down: the Capri came with 4 and 5 speeds (seen quoted) |
| Centre of gravity, front share, shift time | 0.52 m, 53 %, 0.36 s | **Assumed**, between the coupe and the city car |
| Line | 0.98 times a compact's | Follows length, like the other bodies |
| Insulation | Sporty when choosing the body | **Assumed:** little trim, thin glass. No period cabin measurement read. The site sets it when you choose the body and takes it back when you leave, unless you changed it by hand. On the command line, `--body retro` does not change it: give `--insulation light` |

The `retro_coupe` preset is a 2.5 L inline six, 84 mm bore, 6400 rpm, single cam. Nothing in it is tuned to match a published figure, and the model gives less power than the reference: 137 hp and 208 Nm, for 171 hp and 222 Nm (Auto-Data, read). These figures count the single cam: see "The single cam".

| | Coupe, preset | Compact, same engine, compact settings | Compact, same engine, same mass and rims |
|---|---:|---:|---:|
| Cd, area | 0.40, 1.85 m² | not entered | not entered |
| CdA | 0.74 m² | 0.70 m² | 0.70 m² |
| Mass, rims, drive | 1150 kg, 14", rear | 1350 kg, 18", front | 1150 kg, 14", rear |
| Gears | 5 | 6 | 6 |
| Top speed | 207 km/h | 212 km/h | 210.5 km/h |
| 0 to 100 km/h | 8.75 s | 9.71 s | 8.58 s |
| WLTC | 9.65 L/100 km | 9.67 L/100 km | 9.56 L/100 km |
| 120 km/h | 9.51 L/100 km | 9.13 L/100 km | 9.21 L/100 km |
| Cabin, idle, full throttle | 47.0, 80.5 dB(A) | 42.7, 75.2 dB(A) | with the same insulation: 47.5, 79.9 dB(A) |
| Outside, at 5 m, full throttle | 77.8 dB(A) | 77.1 dB(A) | 77.1 dB(A) |

Measured with `measurePerformance`, `--fuel 1` and `soundSheet`. Levels remain estimates.

Against published figures: 8.3 s and 217 km/h with a manual (E30 325i, seen quoted, Cd given as 0.38), 10 s and 206 km/h with a 4-speed automatic (Auto-Data, read, Cd given as 0.35); 8 s and 210 km/h for the Capri 2.8i (seen quoted). Consumption: 12.7 L/100 km urban and 6.8 extra-urban for that automatic, under a period standard that is not WLTC.

**What the body changes little:** the compact's CdA of 0.70 m² is already high for a recent car, and a small frontal area makes up for a poor Cd. The drag gap is therefore only 6 %. That is worth 3.5 km/h at the top and 3.3 % at 120 km/h; in WLTC, at low speed, the gap blends with that of the gearing. In the cabin, nearly all the gap comes from insulation: with equal insulation, the two bodies are within 1 dB.

**What is missing:** rolling resistance (0.0095) and grip are those of recent tyres, for every car. The engine has no carburettor or period ignition: it is the same torque model, and its consumption keeps the gap of the "Against published figures" table.

## The nineties sedan

`Body::Sedan` is a mass-market family hatchback, front-wheel drive, its engine across the car ahead of the axle. Like the previous one, it adds no calculation: `BodySpec` and `chassisChoiceOf` give its figures.

| Quantity | Chosen | Where it comes from |
|---|---:|---|
| Cd, area, CdA | 0.30, 2.03 m², 0.61 m² | Published Cd; the area is **assumed**, 0.84 × width × height |
| Dimensions | 4.44 × 1.755 × 1.38 m, 2.74 m wheelbase, 1.485 m track | Published dimensions of a car of this class |
| Mass, rims | 1300 kg, 15 inches | Published |
| Weight on the front, centre of gravity | 61 %, 0.54 m | **Assumed** |
| Suspension | 1.05 Hz front, 1.15 Hz rear, 5.8 °/g of roll | **Assumed**, set for comfort: steel springs, not a hydraulic suspension |

The `sedan_16v` preset is a 2.0 l sixteen-valve, 86 mm bore, 10.4:1, 6300 rpm. Nothing in it is tuned to match a published figure: the model gives 165 N·m and 85 kW against 97 to 99 kW published, and 11.05 s from 0 to 100 km/h against 10 to 11.4 s.

## The air filter

Four filters (`AirFilter`, `core/src/air_filter.cpp`): stock paper in its airbox, a sport panel in the same box, an open cone, velocity stacks. Paper is the reference: the torques are calibrated on it, and with it none of these calculations runs. Everything else is written relative to it. The setting does nothing on an electric motor, which has no filter.

**Pressure drop** follows `ΔP = k·ṁ²`. At the design point, 0.11 kg/s, that is 2 L at 6000 rpm:

| | Drop | Where the figure comes from |
|---|---|---|
| Paper and box | 3 kPa | Set from the best filter fitted in a stock airbox: 2.56 kPa at 6 m³/min (fastcar.co.uk, a magazine flow bench, read in summary). Already the turbo's `kRatedFilterPa` |
| Panel | 2.55 kPa | Same box, freer element. A stock box with no element at all still loses 1.25 kPa (5 inH₂O: Bob Is The Oil Guy, an amateur test, read in summary): removing paper does not remove the box |
| Cone | 1.21 kPa | The most restrictive cone on the same fastcar.co.uk bench, at 6 m³/min |
| Stacks | 0.2 kPa | Assumed: a rounded mouth and hardly any mesh |

`k` depends on the engine. A box grows like a box, its area as V^(2/3): a 5 L does not get a box 2.5 times larger than a 2 L, and it loses more in it. A manufacturer still stays under 5 kPa on a clean filter, since the usual limit for a loaded filter is 20 to 25 inH₂O, 5 to 6 kPa (order of magnitude read in a filtration patent). On a turbo, `k` is the existing one, 3 kPa at rated flow, multiplied by the ratio from this table.

**Temperature.** With no box, the filter breathes underbonnet air. Its rise follows a balance: what is rejected follows power, so engine speed, and what ventilates follows car speed, with a fan share (`kFanShare`, 35%, assumed). At full load, with engine speed `r` relative to the rated point, `ΔT = ΔT₀ · r / (0.35 + 0.65·r)`. `ΔT₀` is 12 K with a front engine, 16 K at the rear and 20 K in the middle, where the exhaust is enclosed with the engine: **these values are assumed**. No controlled bonnet-closed test was found; accounts range from 10 to 30 K, and a bonnet-open dyno sees almost nothing, which is why a cone "gains" on the dyno and loses on the road. The temperature depends on neither load nor actual road speed: it is the full-load figure, the one the spec sheet also sees, with no thermal inertia. Heat soak at a standstill is not simulated, nor is clogging. A motorcycle, a scooter and a single-seater have no bonnet: their filter breathes the outside air, whichever it is (`openAir`).

**Torque.** On a naturally aspirated engine, the air mass follows the pressure and density behind the filter, and acts only on the work of the gases: `T = (T_ref + T_friction)·r_fill − T_friction`, minus the change in pumping (`ΔP·V/4π`). On a turbo, the wastegate holds the pressure: the drop takes no torque on the plateau, it changes the shaft. Air enters the compressor at `inletPa` and at its temperature, which changes the reduced flow, the head and the compressor outlet (`TurboSpec::inletFilter`). Only the charge temperature touches torque, softened by the intercooler (`turboChargeDensityShare`). The turbo stays sized on the stock paper, and so does the gearbox: changing filter does not change the ratios (`gearingOf`).

**Stacks.** Their length is chosen: tuned to 72% of redline, it comes to 28 cm on a 2 L at 6800 rpm, a quarter wave of `f = c/(4(L + 0.61a))`, 294 Hz. The wave returning in the tube changes what the valve finds as it closes (inertial tuning: Heywood, *Internal Combustion Engine Fundamentals*, § 7.6, cited from memory and not re-read). The model takes `−A·cos(2π·f·25/N)` from this, damped with the number of round trips (`A` = 3%, `Q` = 6, **assumed**). The torque peak therefore moves towards the tuned speed, with a dip above it. Beyond about 14,700 rpm this length would fall below the 12 cm between the valve and the mouth: the tube is then tuned to the first half-period of the wave instead of the third (30 cm on a V10 at 19,000 rpm), and the wave, after fewer round trips, is stronger there. Cut too short, as before, it drew air at the wrong time. A turbo's stack is a single mouth on the compressor inlet: no tuning, and no plenum removed.

**Sound.** This is the strongest effect. `IntakePath` (`core/src/intake_path.cpp`) computes both paths from valve to open air by transfer matrices: duct, box, element, snorkel, mouth for paper; short duct, element and cone for the cone; one tube per cylinder for stacks. Since the paper's level is calibrated, only their **ratio** is applied, at minimum phase, to everything leaving the intake (mouth noise, orders, turbo whistle and blow-off). There is no new noise and no new random draw. The box leaks through its walls (mass law, 2.5 kg/m²): that is what bounds the gain from removing it, and no level is typed in per filter. Above 3 kHz the ratio falls back: there the box was hiding a part of the source the model never described, and without this the stacks made white noise right by the block (8-16 kHz only 3 dB under 0.5-2 kHz at idle, 21 dB once fixed, against 14 dB with paper). Those 3 kHz are a choice, close to `kNoiseTopHz`.

Computed gain for a 2 L: the panel stays at 2 dB or less. The cone and stacks lose 1 to 7 dB below 100 Hz, where the box resonates on its snorkel, then gain 10 to 25 dB between 200 Hz and 2 kHz. With no box, the intake opens into the engine bay: it leaves with it (`Source::Bay`, bonnet closed), no longer through an inlet behind the grille. These levels are compared with no recording: **only listening will settle them**.

**The figures.** Computed by this model, front-wheel-drive compact car of 1300 kg (rear-wheel-drive coupe of 1650 kg for the V8), 6800 rpm redline. The level is an estimated LAeq during an 8 s full-load launch, never a measurement.

| Engine | Filter | Peak torque (Nm) | Peak power (kW) | Air at peak power (°C) | Drop at peak power (kPa) | 0-100 km/h (s) | WLTC (L/100 km) | Cabin, launch (dB(A)) | In front, launch (dB(A)) |
|---|---|---|---|---|---|---|---|---|---|
| 2.0 L NA | Paper | 174 | 96.8 | 20 | 2.1 | 9.82 | 8.80 | 74.5 | 88.1 |
|  | Panel | 174 | 97.2 | 20 | 1.8 | 9.82 | 8.80 | 73.7 | 88.1 |
|  | Cone | 168 | 93.2 | 32 | 0.8 | 10.05 | 8.77 | 79.2 | 88.5 |
|  | Stacks | 172 | 93.5 | 32 | 0.1 | 9.98 | 8.77 | 82.6 | 89.1 |
| 5.0 L V8 | Paper | 434 | 242.1 | 20 | 3.8 | 6.53 | 15.49 | 74.8 | 89.6 |
|  | Panel | 436 | 244.1 | 20 | 3.2 | 6.52 | 15.50 | 74.5 | 89.5 |
|  | Cone | 423 | 236.6 | 32 | 1.4 | 6.59 | 15.44 | 77.9 | 89.2 |
|  | Stacks | 438 | 238.8 | 32 | 0.2 | 6.55 | 15.43 | 81.2 | 90.2 |
| 2.0 L turbo, 1.3 bar | Paper | 358 | 193.5 | 20 | 2.9 | 8.29 | 8.69 | 74.8 | 89.5 |
|  | Panel | 358 | 193.6 | 20 | 2.5 | 8.30 | 8.69 | 75.0 | 89.5 |
|  | Cone | 354 | 190.1 | 32 | 1.1 | 8.28 | 8.69 | 79.3 | 89.7 |
|  | Stacks | 355 | 190.3 | 32 | 0.2 | 8.30 | 8.69 | 81.6 | 90.8 |

On the turbo, at 6000 rpm: shaft at 176,600 rpm with paper, 176,400 with the panel, 179,500 with the cone. The time to reach 90% of the pressure at 2500 rpm goes from 1.38 s to 1.42 s with the cone: the hot air costs more than the lower drop brings. Yet this turbo's 0-100 loses nothing, with less torque: this 350 Nm front-driver spins its wheels, and with all-wheel drive the same cone loses 0.09 s (6.13 to 6.22 s). WLTC consumption barely moves, as expected: at part load the throttle does the restricting, not the filter.

At a held speed, the difference in the cabin depends heavily on engine speed, since body modes can cover everything: at full load on the 2 L, the cone goes from −4 dB at 5000 rpm to +7 dB at 6500, the stacks from 0 to +10 dB. At 30% load the cone's stays under 2 dB; behind the car the exhaust stays in charge, within 1 dB. At idle the level moves by no more than 1 dB in the cabin, and 3 to 9 dB with the head above the engine: low-speed balance holds, and a quiet exhaust is not covered by a fixed background.

**The gas on screen** (`AIR_FILTER_GAS`, `fluidGas.ts`): friction follows the same ratio, the inlet section shrinks without a box, and the air enters hotter. The volume between compressor and throttle does not change. **The views** draw the box, a panel's frame, the cone, or one stack per cylinder with no plenum or central throttle. The vacuum gauge shows the intake air, only with a cone or stacks: it is `intakeAirK`, what the torque sees.

**Not modelled:** filtration and the wear it spares (stacks stop nothing), clogging, the knock that hot air encourages, a stack airbox fed with fresh air, and an engine computer compensating for density on a turbo.

## The single cam

The original model is a twin cam: `Camshaft::Dohc` goes through none of the calculations in this section, and no fingerprint moved. `Camshaft::Sohc` compares it with one overhead camshaft per bank, two valves per cylinder and rocker arms (`core/src/valvetrain.cpp`, copied for the drawing and the gas in `web/src/lib/valves.ts`).

**The section, from what fits in the bore.** Two valves side by side: d = (bore − 2 × 2.5 mm of edge − 5 mm of bridge) / 1.83, the exhaust being 83% of the intake. Four valves, each in its quarter, the intakes 100° apart and the exhausts 80°, with a 4 mm bridge. These margins are assumed, but they find real engines within 6%: 41.5 mm at 86 mm of bore (C20NE, 41.8, from memory), 36.1 and 32.2 mm at 93.4 (S38, 37 and 32, read). Lift follows the bore (0.12 times). The mean effective section puts the curtain at mean lift in series with the seat throat, with Cd = 0.7; referred to the head it gives 0.35, within Taylor's coefficient of 0.3 to 0.4. At 86 mm: 473 mm² of intake against 676, 363 of exhaust against 566. Two large valves leave 30% less section than four small ones, and that ratio barely moves with the bore: **piston speed, and so the stroke, decides** when it starts to matter.

**Filling falls off with gas speed.** Taylor's Mach index (SAE 520259, seen cited) Z = Ap·Sp / (Aeff·a) is 0.53 on a 2 L 8-valve at 5200 rpm, and 0.43 on a 16-valve at 6000 rpm: real engines are sized at about 0.55 or less at peak power. `tools/valve_filling.py` integrates the quasi-steady filling of a cylinder, with no resonance: fill(Z) = (1 + (Z/0.8)⁴)^(−1/4), within 1.8% from Z = 0.2 to 2. Its choked limit, 0.76/Z, agrees with the 0.75/Z of engine courses (seen cited). `breathing` multiplies its shape by the ratio of the two fillings, which touches nothing of the twin cam.

**The exhaust costs at the top.** The same script empties a cylinder opened on 5 bar and 1250 K: too early, you lose expansion; too late, the piston pushes. The lost work goes through a dip, then climbs fast: 0.3 bar at Z = 0.35, 1.2 bar at Z = 0.5 (`kExhaustLossTable`). Referred to 12 bar of indicated mean pressure (assumed), it enters `breathing`.

**Torque comes earlier.** Intake tuning follows the root of section over length and volume (Engelman, from memory): the peak comes down by √(section) = 0.84. Low down, the single cam is therefore ahead, as real engine pairs also say. This shift assumes ports sized to the valves.

**Friction and inertia, modest.** Total spring force stays the same, two valves twice as heavy having a spring twice as strong, but the rocker loads the cam by its ratio and adds its shaft: 50% more on the cam-follower contact, about 0.03 bar at 90 mm of stroke (Patton, Nitschke and Heywood, 1989, from memory: their paper could not be re-read). The bearings of one less camshaft weigh under 0.01 bar (Petroff), neglected. One less camshaft and wheel per bank, at half speed: −0.1% of inertia.

| Engine | Cam | Peak torque | Peak power | 0 to 100 km/h | WLTC |
|---|---|---|---|---|---|
| 2 L, 86 × 86, 6500 rpm, 1200 kg compact | twin | 168.5 Nm at 3900 | 122 hp at 5950 | 9.95 s | 8.40 L/100 |
| | single | 166.9 Nm at 3050 | 108 hp at 5700 | 10.38 s | 8.48 L/100 |
| `hot_hatch_na` | twin | 194.1 Nm at 4500 | 160 hp at 6750 | 8.72 s | 9.07 L/100 |
| | single | 188.8 Nm at 3400 | 131 hp at 6100 | 9.42 s | 9.07 L/100 |
| `inline_six`, high revs (8000) | twin | 335.3 Nm at 4950 | 303 hp at 7400 | 6.48 s | 13.08 L/100 |
| | single | 325.0 Nm at 3650 | 243 hp at 6600 | 6.47 s | 13.24 L/100 |
| `v8_cross_plane` | twin | 428.9 Nm at 3700 | 291 hp at 5550 | 6.95 s | 13.90 L/100 |
| | single | 424.0 Nm at 3000 | 264 hp at 5400 | 6.78 s | 14.13 L/100 |

The 0 to 100 km/h does not always follow power: `gearingOf` shortens the final drive when top speed falls, and the V8 gains 0.17 s that way. A real car in two versions would often keep its final drive.

Against real engines in two versions, at equal displacement:

| | 8 or 12 valves | 16 or 24 valves | Gap |
|---|---|---|---|
| Opel 2.0 L, 86 × 86 (read, revs from a forum) | 115 hp at 5200, 170 Nm at 2600 | 150 hp at 6000, 196 Nm at 4500 | −23%, −13%, peak ×0.58 |
| Mercedes 2.3 L (read, sources disagree on the 8-valve) | 136 hp at 5200, 200 Nm at 3500 | 185 hp at 6200, 235 Nm at 4500 | −26%, −15%, peak ×0.78 |
| BMW 3.4 L and 3.5 L (M30 read, M88 from memory) | 218 hp at 5800, 310 Nm at 4200 | 286 hp at 6500, 340 Nm at 4500 | −24%, −9%, peak ×0.93 |

The model gives −9 to −20% of power, −1 to −3% of torque, and a peak at ×0.74 to ×0.81. **The direction and the high-rev case are right; the gap on a modest-revving 2 L and on peak torque stays smaller than in reality.** These real pairs differ by more than their valves: the 16-valve also has sharper cams, more compression and a higher limiter, which this setting does not touch. No constant was adjusted to match this table.

**The sound.** The cylinder empties through the section of a single valve ("The exhaust pulse"): the pulse rises more slowly and lasts longer. Lost filling towards the limiter adds to this. Measured at held revs, outside, `hot_hatch_na`: −0.6 dB(A) at idle, then at full load −2.5 at 4000 rpm and −3.0 at 6000; `v8_cross_plane`: −0.9, −2.1, −1.5. Replayed this way, real two-valve engines have the colour of their recordings within 3 dB, like the four-valve ones.

The valvetrain changes voice, and each part is a marked choice. Under a larger head, the seat resonates lower (stiffness in d, mass in d³): 2.85 kHz instead of 3.6. Each closing strikes only one head; the total mass being nearly equal, the impact energy stays the same. Mechanical hiss loses 0.7 dB, the valvetrain being 30% of it (assumed) with half as many cams. Above all, the rocker takes up its lash at each opening: a tick around 2.4 kHz (assumed), with its own generator, living in the idle floor and following cam speed, far more slowly than the block. Its strength (`kRockerShare`) is not derived: it is chosen to stand out under the bonnet at idle without coming out of the car. Relief from 1.8 to 3.2 kHz, in 1 ms windows: under the bonnet, from 9.6 to 11.0 dB at 800 rpm, from 9.8 to 10.3 at 1500, from 5.9 to 6.1 at 6000; outside at 800 rpm, from 7.1 to 7.4. **Mechanical noise therefore does not pass in front of the exhaust**, and the 8-16 kHz over 500-2000 Hz ratio at idle outside only moves by 0.4 dB (−27.7 to −27.3). Hydraulic lash adjusters would remove this tick; the model assumes mechanical lash.

**What is not modelled.** The chamber itself: off-centre plug, slightly slower combustion, less advance. Consumption therefore knows nothing of it, and moves only through friction, gearing and load: 0 to +1.7% over the WLTC. Residual gas, more plentiful when the cylinder empties badly at very high revs, does not reduce the next filling. Air noise in the valve stays that of the twin cam. Timing stays the same, and the chain makes no noise of its own, on either.

**The view.** `engineLayout` deduces everything from the valve stem: the rocker is perpendicular to the stem at mid-lift, its pad perpendicular to the cam radius at mid-lift, and the angle is solved exactly at each frame (`rockerAngle`), as it reaches some twenty degrees. The lobe is the lift divided by the rocker ratio (1.4). The camshaft in the middle of the head takes the spark plug's place: it passes beside it, leaning 30° towards the exhaust. The chain goes round only the crankshaft and one wheel. The gas on screen receives the same section ratios, with no allocation and no change to `EVO`, `EVC`, `IVO`, `IVC`.

## The carburetor

`FuelSystem`: `Injection` (the reference, unchanged to the bit), `Carburetor` (one throat and a shared manifold) or `MultiCarb` (one body per cylinder). `core/src/carburetor.cpp`. No effect on a diesel or on an electric motor.

**The venturi.** The throat is sized at peak power: `d = k √(V × N)`, in mm, litres and thousands of rpm. One body per cylinder follows the Weber rule (k = 20, on the volume of one cylinder). A shared throat is k = 10 on the whole displacement, which gives 32 mm on the 2 L at 5500 rpm of a BMW 2002 (Solex 40 PDSI). The loss then follows from the flow: `Δp = (K₁ + K₂ (d/D)⁴) × ½ρv² × F × (1 + M²/4)`, where `F = <v³>/<v>³` is computed by adding the pulses that go through that throat (about 10 for a single cylinder, 1.1 for four). K₁ = 0.9 is assumed, between what Holley's flow ratings give at 1.5 inHg on a four-barrel and at 3 inHg on a two-barrel. The result, 7 kPa at peak power on a 2 L single carburetor and 3 kPa with one body per cylinder, lands in that order of magnitude. This loss takes charge away without taking friction away, and adds to pumping: `breathing` accounts for it at the brake. Nothing is added at low revs: a long manifold helps hold the flow, but I have no figure that justifies a gain over the reference injection, which has tuned runners too.

**The mixture.** The jet targets the leanest cylinder, so the mean gets richer the more unequal the distribution: ± 7% on a shared manifold, ± 3% with one body per cylinder (± 5 to 10% in Heywood, 3% assumed). At part load, λ = 1 − spread; at full load, λ = 0.88 × (1 − spread), 0.82 on a turbo; on the idle circuit, λ = 0.9. The power valve follows vacuum and knows nothing of power, unlike an ECU. On overrun, the idle circuit keeps flowing through its fixed jet: as much as at idle, at any revs. At the limiter, the spark is cut but the carburetor carries on. None of this feeds back into torque in steady state: consumption reads. The accelerator pump, however, counts on top.

**The film.** This is Aquino's x-τ model (1981), integrated at each `DrivingModel` step, in physical time. The fuel column delays the flow by `2L/v`, with v drawn from the throat vacuum by Bernoulli (L = 5 cm assumed): that is the slowness at low revs. A share `x = (1 − e^(−L/0.5)) × 40/(40 + v) × (0.4 + 0.6 × fill)` settles, according to the path travelled, and less at high air speed, where droplets are fine (Nukiyama and Tanasawa). It leaves with `τ = 0.35 s × (50/v)^0.75 × fill`. These values fall within the published hot ranges (x from 0.2 to 0.6, τ from 0.1 to 1 s; Hires and Overington, 1981) without being fitted point by point. What stays airborne waits in the manifold, and only reaches the cylinders with the air that leaves it. The pump gives 0.4 cm³ per litre over one stroke, in 0.25 s, mostly onto the walls, and only if the foot moves quickly: a slow stroke returns to the bowl. Torque is multiplied by `f(actual richness)/f(settled richness)`: flat around 1.15, falling on the lean side, with misfires below λ = 1.6 (after Heywood's curves, chapter 5, read by hand).

**In the sound.** For the hiss, confined turbulence: `W = K ρ A v⁶ / c³` at the throat, an acoustic efficiency of `2K M³` (K = 10⁻³ assumed, after Nelson and Morfey, 1981). Pressure therefore follows v³: almost nothing at low revs, which respects "whatever does not come from the exhaust keeps its place at low revs". Its band follows Strouhal, 0.5 v/d, and its highs follow load like intake noise. With one body per cylinder, each throat follows its own pulse, and the powers add. The airbox keeps 12 dB of this hiss on a single carburetor, 3 dB with small flat filters (assumed). Also with one body per cylinder, the straight runner resonates as a quarter wave, and the induction noise loses its box: 6 dB more, at the bottom of what an airbox removes (10 to 20 dB, assumed). On a shared manifold, cylinders differ according to `f`: ± 3.5% every other firing, following from the spread, and nothing with one body per cylinder. On overrun, the idle mixture still burns about one cycle in two (assumed): pressure at opening falls less, and pops remain possible even without asking for them, all the more with a free exhaust. The tip-in dip can be heard, because `load()` passes it to the sound. Measured on rendered files at 1500 rpm and full load: 8-16 kHz against 500-2000 Hz moves by less than 0.1 dB behind the car.

**Forced induction.** Blow-through, like the Renault 5 Alpine Turbo: the carburetor sits after the compressor, in a pressurised box. Volume flow does not change and ρ follows pressure: the loss stays the same share of the pressure, and the same factor applies to `breathing`. The film follows density at the throat. Not simulated: the fuel pressure to follow, heating in the compressor, a draw-through setup (a Roots with carburetors on top, which would see the loss in its pressure ratio and a wet mixture). `Aspiration::Supercharger` goes through the same `breathing`, so under the same assumption.

**Figures.** `revforge-render --out none --carb … --scenario tipin --rpm 1500`, `--scenario wltc --fuel 1`. A 1200 kg compact, 2 L naturally aspirated, and a 1600 kg coupe, 5 L V8. Dip: largest torque drop due to the mixture, within the first second. Intake: LAeq in front of the car at full throttle, a single indicative figure, never a measurement.

| | Torque | Power | 0-100 | WLTC | CO₂ | First-second torque at 1500 rpm | Dip at 1500 / 4000 | LAeq in front |
|---|---|---|---|---|---|---|---|---|
| 4 cyl., injection | 173.4 Nm | 96.8 kW | 9.73 s | 8.62 L | 203 g | 130.8 Nm | 0 / 0% | 88.1 dB(A) |
| 4 cyl., carburetor | 167.2 Nm | 89.2 kW | 9.98 s | 10.03 L | 237 g | 120.7 Nm | 23.0 / 11.5% | 88.0 dB(A) |
| 4 cyl., multiple | 170.5 Nm | 93.4 kW | 9.97 s | 9.62 L | 227 g | 120.9 Nm | 15.2 / 12.7% | 89.2 dB(A) |
| V8, injection | 401.3 Nm | 197.5 kW | 7.07 s | 13.73 L | 324 g | 287.7 Nm | 0 / 0% | 87.4 dB(A) |
| V8, carburetor | 387.0 Nm | 182.5 kW | 7.30 s | 16.02 L | 378 g | 274.0 Nm | 11.8 / 1.2% | 87.5 dB(A) |
| V8, multiple | 394.4 Nm | 190.7 kW | 7.27 s | 15.47 L | 365 g | 275.2 Nm | 9.2 / 1.9% | 91.1 dB(A) |

Expected power gap: the BMW 2002 with one carburetor, two, and injection are rated about 100, 120 and 130 PS, with compression and cams that also differ. Here the gap comes from the fuel system alone, and so stays smaller. Between a carburetor and closed-loop injection, consumption historically differed by 10 to 20% depending on the era and the tune: an order of magnitude, not a target.

**Simplifications and limits.** The choke and the fast-idle cam are in "Engine temperatures"; the film stays that of a warm engine. No progressive two-barrel, altitude correction, float level, icing, or cornering effect on the bowl. Air cooling by evaporation and manifold heating are assumed to cancel, without computing them. Passing lean and rich phases change combustion efficiency only through `f`. Air in a per-cylinder body does not pulse in the film: only its vacuum does. The gas on screen has only one duct: several bodies are one throat there, which keeps the ratio of each to its runner. It loses only its section changes, without the C++ loss coefficient: 2.4 kPa in the plenum at 6000 rpm on a 2 L single carburetor, 0.3 kPa with one body per cylinder, against 7 and 3 kPa at peak power in the torque. Sources are quoted from memory: Heywood (*Internal Combustion Engine Fundamentals*, 1988, chapters 5 and 7), Aquino (SAE 810494), Hires and Overington (SAE 810495), Nelson and Morfey (*J. Sound Vib.*, 1981), Nukiyama and Tanasawa (1939), Passini's Weber tuning manual for the 20 √(V N) rule, Holley's data sheets. Check them before quoting them elsewhere. Listening remains to be done.

**Where it meets other settings.** The air filter (`withAirFilter`) and the venturi are in series: their pressures add to first order, because their factors multiply and stay small. The venturi hiss goes straight to `Source::Intake`: it does not pass through the filter's response, and so does not follow its placement. With a "stacks" filter and one body per cylinder, the box would be removed twice: 6 dB here, and what the filter already removes. A filter that makes no sense on one body per cylinder is not forbidden.

## The rotary engine

`Layout::Rotary`, a Wankel engine. `cylinders` counts rotors there, `displacementCc` the usual figure: one chamber per rotor, 654 cc on the reference engine. `isRotary(config)` exists in C++ (`engine_config.hpp`) and on the site (`rotary.ts`, re-exported by `config.ts`): settings that make no sense here read it.

**Geometry.** Generating radius R, eccentricity e, width b, with V = 3√3·R·e·b per chamber. R 105, e 15, b 80 mm give 654.7 cc. `rotaryGeometry` derives them from the displacement at the same proportions: no bore, no stroke. The housing is the path of a rotor tip, H(u) = R·(sin u, cos u) − e·(sin 3u, cos 3u). A 30-tooth ring gear, pitch radius 3e, rolls on a fixed 20-tooth gear, pitch radius 2e: the rotor turns at a third of the shaft. `rotatif.spec.ts` checks on the drawing that the volume measured between flank and housing gives the displacement, and follows V₀ + V/2·(1 − cos(2A/3)).

**Cycle: the one thing that changes the sums.** Each chamber does its four strokes in three shaft turns, and each rotor has three chambers: one firing per rotor per shaft turn, where a cylinder gives one for two turns. A single quantity carries this, `sweptCcPerTwoTurns`: the volume swept in two turns is twice the displacement. Torque (`bmepToNm`, so p·V/2π), air flow, turbo (`displacementM3`), pumping, throttle and consumption follow with no other coefficient. A 1.3 L twin-rotor therefore breathes like a 2.6 L four-stroke.

**Efficiency: the cause, not a target.** `rotaryEfficiencyShare` multiplies three effects. The compression ratio, 9.4 (8.5 turbocharged), through the ideal cycle. The long chamber: `rotaryWallRatio` compares its surface at top dead centre, a long blade, with a square cylinder of the same volume, and finds about 1.8. At 12.5% of efficiency per unit, an order of magnitude from the 10 to 15% of fuel energy that goes to the walls (Heywood), this removes 10%. Tip leakage, 5%, is assumed. That gives 0.83, applied to the mean pressure and to the efficiency of `ConsumptionModel`. Friction, referred to swept volume, is 75% of a piston engine's, with no valvetrain or rods: assumed.

**Oil.** A rotary burns it on purpose, metered to lubricate its seals: about 8 g/h per litre and per 1000 rpm, on the order of 25 mL/h at 2000 rpm. The figure comes from memory of a 13B metering pump, **not found again on a manufacturer's sheet**; like all oil here, it holds within a factor of three. Neither wear nor apex seals are simulated: they exist only through this leakage and this oil.

**Starting.** Three chambers per rotor over a three-turn cycle, at 2/3 of the lever arm (`rotaryCompressionLoadNm`). Gas leaks past the tips at low speed: n = 0.96 gives 8.6 bar at top dead centre, close to the workshop value of the 13B-MSP ([830 kPa at 250 rpm, Mazda table](https://www.foxed.ca/rx7manual/2003mazdarx8/esicont/en/srvc/html/BHE010002000T04.html)), against 13 to 14 on a piston engine. The table gives this at a ratio of 10.0; it is applied at 9.4, the difference neglected. Starter and flywheel are sized on swept volume: the former compresses as much per turn as a 2.6 L, the latter takes the same firings.

**Sound.** `firing` remains a two-turn cycle: two firings per rotor, 360°/rotors of shaft apart. The profile's `cylinders` and `firingCount` are thus twice the rotors, and `boreM`, `strokeM` give a square cylinder of one chamber's volume: everything that follows flow, exhaust line included, comes out right. What comes next is specific to the rotary:

- Ports (`kPortEvo`…): opening at 195° of shaft after top dead centre, closing at 588°, intake from 572° to 850°, over the 1080° cycle. **This timing is that of a peripheral-port 13B, from memory, and was not cross-checked against a manufacturer's manual**; a side-exhaust Renesis differs noticeably.
- Only one port width makes this timing possible: the leading tip opens it, the trailing tip closes it 120° of rotor later, so (588 − 195 − 360)/3 = 11° of rotor, 33° of shaft. The seal uncovers it over these 33°, gently then fully: its corners are rounded, and it is one and a half times as wide as it is high (assumed).
- The blowdown comes from the same calculation as a cylinder's ("The exhaust pulse", `ExhaustGas`): the chamber follows a pure sine over 540° of shaft per double stroke, and empties through a port of 14 cm² on the reference (assumed, within 30%). Gas is released at 15% more pressure, from a shorter expansion.
- The rotor pushes out the same volume over 393° instead of 240°: a more continuous flow.
- No valvetrain noise: no valve lands. Block at −5 dB (40 bar peak pressure rather than 70, **order of magnitude, not cross-checked**), idle floor at −3 dB, less shaft ripple (assumed).
- **One memory per chamber, not per firing.** Residual gas passes from one cycle to the next in the same chamber, so every three turns, where a cylinder meets it again every two. This is where the third orders come from, and why the half orders fade, with no gain added to get them. A fixed difference between a rotor's three faces was tried, then removed: it changed nothing measurable, and the figure would have been invented.

Orders measured at 4000 rpm, stock line, held speed (`tools/analyze_orders.py`, in dB below the strongest order): both engines share orders 2 and 4, those of the firing rate, but not the sub-orders.

| Order | 1 | 5/3 | 2 | 5/2 | 3 | 4 | 6 | mean halves | mean thirds |
|---|---|---|---|---|---|---|---|---|---|
| Twin-rotor 1.3 L | −29.4 | −31.4 | 0 | −35.5 | −16.9 | −23.2 | −17.3 | −41.9 | −36.3 |
| 4-cylinder 2.15 L | −28.7 | −43.7 | 0 | −35.1 | −18.4 | −11.4 | −28.6 | −40.7 | −48.3 |

A 360° twin, measured the same way, has its strongest order at 1. `tests/rotary_test.cpp` protects thirds and halves.

**Against a 4-cylinder of the same power** (same 1300 kg coupé, 9000 rpm, stock line):

| | Twin-rotor 1.3 L | 4-cylinder 2.15 L |
|---|---|---|
| Torque | 227 Nm at 5400 rpm | 225 Nm at 5400 rpm |
| Power | 167 kW at 8250 rpm | 166 kW at 8150 rpm |
| 0-100 km/h | 7.1 s | 7.2 s |
| WLTC | 13.35 L/100 km | 10.94 L/100 km |
| Best point of the map | 287 g/kWh | 241 g/kWh |
| Oil, WLTC | 707 mL/1000 km | 103 mL/1000 km |

The match in torque and power is a choice of the 4-cylinder's displacement, for the comparison. The twin-rotor itself was not tuned: its 167 kW and 227 Nm are at −2% and +8% of the 170 kW and 211 Nm of the 13B-MSP of the same displacement (figures from memory), a gap left as it is. On a sport line it reaches 181 kW and 242 Nm.

**What stays simplified.** No wear, no seals, no low-speed "ring-a-ding", no variable ports: an intake with a single timing. The turbo's exhaust temperature follows the piston law, although a rotary runs hotter. In `EngineView`, what connects to its ports (turbo, supercharger, carburetors, filter) is an outline, without animated wheels: the full chain stays on the gas view and on the car. The gas on screen (`GasNetwork`) truly computes three chambers per rotor, over 1080°, with one runner per rotor: their volume is written like a piston with an infinite rod, in cycle degrees.

## When settings meet

Each setting has its section. Here, only what exists when they are combined, with its measurements. The tests are in `tests/jonctions_test.cpp` and `web/tests/jonctions.spec.ts`.

**Filter and supercharger.** Air goes through the filter before the supercharger: `airInletBehind` gives its inlet pressure and temperature, `filterDrop` follows the filter, and the supercharger stays the one sized on stock paper. The lost density comes from the supercharger's own computation, through the charge cooler's outlet temperature (`coolK`), which already enters `superchargerAirShare`. `turboChargeDensityShare` is therefore not applied on top: it would count the same heat twice. It serves as a cross-check, within 1 % in the test. The gas on screen already read `AIR_FILTER_GAS` through `CHARGER_INTAKE`.

| 6.2 L V8, Roots, 0.7 bar | Paper | Panel | Cone | Stacks |
|---|---:|---:|---:|---:|
| Drop at 88 % of redline | 2.89 kPa | 2.46 kPa | 1.14 kPa | 0.19 kPa |
| Inlet air | 20 °C | 20 °C | 32 °C | 32 °C |
| After the cooler | 40.1 °C | 39.9 °C | 43.3 °C | 42.9 °C |
| Drive | 76.2 Nm | 75.8 Nm | 74.5 Nm | 73.7 Nm |
| Power | 393.6 kW | 394.1 kW | 390.1 kW | 391.2 kW |

On a supercharger, a cone thus loses 1 %: it breathes better, but hotter air, which is then compressed. Stacks tune nothing here: the wave of `stackRamGain` doesn't reach the valve through the supercharger.

**Carburetor and filter.** The factors in `breathing` multiply: they are two losses in series. In the sound, the airbox is removed only once: that of one carb per cylinder (`kCarbOpenInlet`) gives way to the computed response of a cone or stacks, which already contains it. Stacks and multiple carbs at 3000 rpm, in front of the car, from 100 to 800 Hz: +4.3 dB against injection before this fix, +1.0 dB after. On stock paper, nothing changes, to the bit.

The throat's hiss depends on the layout, and where the throat sits decides. A single throat is behind the filter: its hiss climbs the same path as the induction, so through the filter's response, and comes out where that does. Each body of a carb per cylinder has its own mouth: its hiss has only air ahead of it, and there is no response to cross, only the place where those mouths open. Stock paper remains the calibrated path.

**Carburetor and boost.** `Supercharger` and `TurboCharger` receive `breathing`, throat loss included: torque counts it once. Share of torque kept on the V8 at 5000 rpm, single throat: 0.926 naturally aspirated, 0.926 with a turbo, 0.920 with a supercharger, whose drive does not fall with it. Counted twice, it would be 0.857. Lower down, the turbo hides it under its ECU plateau. The supercharger gets the throat density and full-load mixture of the turbo, which it lacked.

**Carburetor and anti-lag.** A carburetor doesn't meter on demand: retard and air injection can no longer ask for extra fuel, and the only surplus is the mixture it already delivers (`carbRichness`), already counted by `fuelGps`. On 2 L at 1.3 bar, pedal lifted, surplus of 0.20 g/s with injection and 0.13 g/s with a carb on retard, 1.05 and 0.12 g/s on air injection: the latter has almost nothing left to burn in the manifold, which is the cause and not a penalty. The cut asks for none. Anti-lag requires `!cut_`, and having no fuel cut changes nothing there: the idle circuit stays a floor, which doesn't add. In the sound, the opening pressure of the mixture still burning is written before `evoRatio`. The gap is only 0.3 dB: no test can hold it.

**Anti-lag and pipe.** Anti-lag heat enters `stepHeat` like any other. What arrives unburnt ignites at the collector, not at the turbine: `collectorK`. On 2 L at 1.3 bar, 3 s pedal lifted in fourth:

| Pipe | Off | Retard | Air | Cut |
|---|---:|---:|---:|---:|
| 400 mm, shaft at 3 s | 21,700 rpm | 93,700 | 104,200 | 95,800 |
| 400 mm, catch | 0.97 s | 0.53 s | 0.51 s | 0.54 s |
| 3000 mm, shaft at 3 s | 21,900 rpm | 57,700 | 76,400 | 59,800 |
| 3000 mm, catch | 2.18 s | 1.41 s | 1.26 s | 1.50 s |
| Peak T3, 400 then 3000 mm | 813, 435 °C | 1072, 455 °C | 1030, 485 °C | 927, 442 °C |

Still useful, less so on a long pipe: the wall takes its share. Air injection at 400 mm starts to surge after a second in this fourth-gear run: the shaft falls from 149,000 to 104,000 rpm. That was already so before merging the branches.

In passing, the short pipe inverted the wall law up to 2051 °C with no flow, pedal lifted: the inversion stops at the flow of a sustained idle, 20 g/s on 2 L.

**Rotary.** `valvetrain()` and `effectiveBoreMm()` state what it lacks: camshaft and bore have no effect there, to the bit in the sound. `strokeMm()` gives the square cylinder of its chamber, and `--stroke` is ignored with a warning. Supercharger, carburetor and pipe go through `sweptCcPerTwoTurns`: the supercharger of a 1.3 L twin-rotor moves as much as that of a 2.6 L piston, within 10 %. A carb body sees two pulses per cycle. Any boost takes the turbo's compression ratio.

The F C C F C cut pattern keeps its meaning on two rotors, and stays as it is. Five is odd: it moves from one rotor to the other, as from one cylinder to the next on a 4 or a 6, and each rotor fires 8 events out of 20. At 3600 rpm, the pattern's lines gain 11 dB over a smooth engine. Nobody has listened, and no real build was consulted: this is a deduction, not a measurement.

**Views.** The chosen filter shows on a supercharger as on a turbo. A blown carburetor has no second filter. The rotary shows in outline what connects to its ports, without animated wheels.

## Calibration

The tuning is compared to ten car recordings from Wikimedia Commons ("engine and exhaust sound" series, CC BY 3.0: Shelby Cobra, Mustang GT, Shelby GT500,
Lexus RC F, Honda S2000, Mazda MX-5, Porsche 911 GT3 RS, Ferrari F12, Audi S1, Alfa Romeo GTV6). They were used for measurement only and are not in this
repository. `tools/analyze_sound.py` reproduces these measurements and plots the spectrograms.

Averages over the loudest windows, in dB per octave. The simulation is measured on six presets, with the `lap` scenario:

| | 63 Hz | 125 | 250 | 500 | 1 k | 2 k | 4 k | 8 k |
|---|---|---|---|---|---|---|---|---|
| Real | −11 | −9 | −11 | −14 | −19 | −24 | −30 | −42 |
| Previous version | −13 | −5 | −10 | −14 | −18 | −22 | −27 | −32 |
| Simulation, before the acoustics rework | −10 | −4 | −9 | −15 | −23 | −28 | −31 | −37 |

These averages change little from one version to the next, even though the sound has changed a lot: the old version already had the right average spectrum,
and yet sounded like a zipper. The defect is temporal, and shows up on a spectrogram of a run-up. A test protects against it (« les raies s'effacent progressivement vers les aigus, sans disparaître »).

These measurements say whether the sound is plausible, not whether it is pleasing: only listening decides. In this table, only 8 kHz stays above the real level: a darker sound had been judged muffled. Known limits: the lows stay louder than real around 125 Hz, and the gusts are less marked than on the rawest recordings,
such as the Cobra.

## Reproducibility

The render is bit-identical between native and WebAssembly: calculations in `double` rounded to `float`, frozen order of random draws, no floating-point
contraction, fixed-step physics. Parity with the original Kotlin version (CANCitroen) was abandoned during this rework. `tools/compare_wav.py` compares two renders.

## The architectures: VR, W, V14 and V16

An engine is described by its firing order and by the place of each number: its cylinder head, its row in that head, its rank along the crankshaft. Everything else follows (`core/src/architecture.cpp`, copied in `web/src/lib/architecture.ts`): when each cylinder fires, which exhaust line it blows into, the angle of each crankpin. The earlier engines (inline, V, cross-plane V8, boxer) have their row there, a copy of `FIRING_ORDERS` and of the former `placementOf`, but their sound does not go through it: it stays bit-exact. Only VR, W and engines above twelve cylinders use it (`ownArchitecture`).

### The model

- **Firings.** With even intervals, rank s fires at 720·s/N degrees. On crankpins shared at a V angle that does not divide the cycle (the V14), the left bank fires every 720/(N/2) degrees and the right cylinder on the same pin fires the V angle later: the intervals follow, uneven.
- **Cylinder offset.** On a VR and a W, each row's bore axis passes e = 12.5 mm from the crankshaft, towards the outside of its head (VW, SSP 248). Top dead centre comes when crankpin, gudgeon pin and crankshaft line up, at asin(e/(l+r)) from the row axis: the piston travel is r·cos a + √(l² − (r·sin a − e)²). A cylinder's crankpin therefore sits at φ = β + asin(e/(l+r)) − θ, θ being its firing angle.
- **Crankpins.** On a VR6, the pairs an inline six shares (1/6, 2/5, 3/4) are split by 15° + 2·asin(12.5/(164 + 45.15)) = 21.85°; SSP 248 draws 21.833°. On a W, the two cylinders of one throw are split by the head angle minus their firing gap: +12° on the W12 (72 − 60), −18° on the W8 (72 − 90), the SSP 248 "splitpins". The W16 and the V16 come out on shared pins (90 − 90, 45 − 45). The drawing uses a rod of 1.6 strokes: 22.6° on the drawn VR6.
- **Sound.** `applyArchitecture` (`engine_config.cpp`) gives each firing its instant (uneven on the V14), the head it blows into (`bank`, hence line A or B when there are two) and the length of its runner: 0.62 m on a single head, 0.55 and 0.72 on two, as inline and V. The row far from the exhaust also crosses the head by the gap between both rows at the deck, 2·(H·sin(α/2) + e·cos(α/2)) with H = 2.1·stroke + 0.36·bore: 57 mm more on the VR6. No gain is tuned for the unevenness: it comes from the firing order and the split between lines. A VR has one head, hence one line, whatever outlets are chosen.
- **An inline engine with two turbos.** Parallel or sequential, it has two groups of cylinders, each with its own turbine, and the rear one joins the common pipe 6 cm further (`kRearGroupHeaderM`, assumed). On a straight-six (1-5-3-6-2-4), firing alternates between the groups: that gap gives orders 1.5 and 4.5, which a single manifold lacks. Order 4.5 falls 9 to 17 dB below the strongest, against 8 to 16 on the recording of a stock sequential 3.0; two others, tuned, have less. Only `iron_six_biturbo` is concerned.
- **Starter.** `compressionLoadNm` puts the compressions at the real firing angles.
- **Views and gas.** The drawing takes placement, angles and crankpins from the architecture; a VR has one throw per cylinder, staggered (seven main bearings for six), a W two rods per throw. The gas links each runner to its own head's collector, and pulses leave at their angle. On the V10, the V12 and the flat-plane V8, which so far blew by the parity of the number (a V12's odd cylinders fired six times in a row into the same collector), each cylinder now blows into the head it is drawn in.

**Shared crankpins** (`sharedPins`, `--shared-pins`). A 90° V only fires evenly if its cylinder count suits it: a V8 does, a V2, a V6 or a V10 does not, unless its pins are split. When the two facing cylinders share
theirs, the right bank fires 90° after the left: 90 and 150° on a V6, 90 and 54° on a V10, 270 and 450° on a V2. The rhythm limps, and whole and half orders appear below the firing note. No effect elsewhere; these three
engines then go through `architectureOf` for their sound.

### The engines, and their sources

| Engine | Angles | Order | Intervals | Per head | Source |
|---|---|---|---|---|---|
| VR5 | rows 15°, e 12.5 mm | 1-2-4-5-3 | 144° | one head | Wikipedia (VR5), Motor1 |
| VR6 | rows 15°, e 12.5 mm | 1-5-3-6-2-4 | 120° | one head | Wikipedia (VR6), SSP 248 |
| W8 | heads 72°, rows 15° | 1-5-4-8-6-3-7-2 | 90° | 180, 270, 180, 90° | SSP 248 |
| W12 | heads 72°, rows 15° | 1-12-5-8-3-10-6-7-2-11-4-9 | 60° | 120° | SSP 248 |
| W16 | heads 90°, rows 15° | 1-14-9-4-7-12-15-6-13-8-3-16-11-2-5-10 | 45° | 135, 45, 135, 90, 45, 135, 45, 90° | Bugatti ("asymmetric firing order", 45°); the order from a 2006 press release quoted by a wiki |
| V14 | 45° | 1-8-2-9-4-11-6-13-7-14-5-12-3-10 | 45 and 57.86° | 102.86° | computed, below |
| V16 | 45° | 1-9-6-14-2-10-5-13-8-16-3-11-7-15-4-12 | 45° | 90° | Cadillac 452: two straight-eights at 45° on one crankshaft |

What is assumed:
- the numbers alternate from one row to the other along the crankshaft (zigzag), and a W's go from the left head to the right, as SSP 248 does for the W12; no source says so for the VR6 or the W16. With this numbering, the two cylinders of each W16 throw fire 90° apart, the head angle: shared crankpins, which makes it plausible;
- the V16: Cadillac's order was not found. Each bank takes a straight-eight's (1-6-2-5-8-3-7-4), the right bank 45° after the left. The Cizeta V16T, two 90° flat-plane V8s in one block, would make each head blow in pairs; it is not modelled;
- the V14: no production car ever had one. The only V14 found is a marine or power-plant diesel (MAN 14V32/44CR, 45° V crankcase, second-hand source), whose order is not published. Seven crankpins are taken as a star, 720/7 degrees of firing apart, and the left bank's order is the one that best cancels the rocking couples Σ xᵢ·exp(j·k·φᵢ) for k = 1 and 2 (xᵢ the pin's place, φᵢ its angle), out of the 720 possible orders: 1-2-4-6-7-5-3, M₁ = 0.27 and M₂ = 1.01 (in r·m·pitch), against 4.48 and 3.59 for 1-2-3-4-5-6-7.

### What we measure

Shaft orders at a held speed (`tools/analyze_orders.py`, dB below the strongest, same displacement, two lines except the VR6):

| | Dominant order | Half orders |
|---|---|---|
| VR6, 4000 rpm | 3 (0) | 5/2 at −25, 7/2 at −27, 11/2 at −28 |
| Inline six, same dimensions | 3 (0) | 5/2 at −33, 7/2 at −38, 11/2 at −37 |
| W16, 3000 rpm | 5/2 (0), 8 at −3.6 | average −13.6 |
| V16 | 4 (0), 8 at −4.8 | average −25.5 |
| W8 | 4 (0) | average −24.9 |
| Flat-plane V8 | 4 (0) | average −32.8 |
| W12 | 3 (−1.8) | average −26.3 |
| V12 | 3 (−2.0) | average −32.2 |
| V14 at 45° | 7 (0) | average −28.4 |

- The VR6 keeps a six's order 3, but its rows fire three by three (1, 5, 3 then 6, 2, 4) and the far row has the longer runner: its half orders rise 8 to 11 dB over the inline six.
- The W16 and the W8 let each head be heard at its uneven rhythm: half orders 8 to 12 dB stronger than a V of the same count. Bugatti describes an engine "balanced and comfortable in the lower load range" that "increasingly becomes a growling beast"; no published analysis in shaft orders was found to confirm it.
- The W12 sounds like a V12: the same rhythm per head.
- On the V14, a test (`architecture_test.cpp`) isolates the instants: with equal strengths and runners, order 3.5 is 9.7 dB stronger than with even intervals.

The presets, against published figures; nothing is tuned to match:

| | Simulated torque | Published | Simulated power | Published | Simulated 0-100 | Published |
|---|---|---|---|---|---|---|
| VR6 2.8 (Golf III) | 233 Nm at 3050 | 235 Nm at 4200 | 110 kW at 5650 | 128 kW at 5800 | 9.1 s | 7.8 s |
| Twin-turbo W12 (Continental GT 2003) | 778 Nm | 650 Nm from 1600 to 6100 | 406 kW at 5950 | 412 kW at 6100 | 5.4 s | 4.8 s |
| W16 (Veyron 16.4) | 1306 Nm | 1250 Nm | 671 kW at 5850 | 736 kW at 6000 | 3.6 s | 2.5 s |
| V16 (Cadillac 452, 1930) | 456 Nm at 1950 | 367 to 432 Nm | 138 kW at 3600 | 123 to 138 kW | 12.4 s | — |

- The VR6 breathes less well than the real one, with its two valves per cylinder (`camshaft: sohc`, the 12-valve).
- The W12 and the W16 have two turbos in parallel, one per head (twin turbo); the Veyron has four, two per head, which the model merges into two. Torque and power are equilibria, the same as with one turbo; the 0-100 km/h gains 0.2 s (3.8 s with a single turbo on the W16).
- The Cadillac's compression was 5.35 (Old Cars Weekly). The ratio range therefore goes down to 4:1 (integration), and the preset takes that ratio: at 10.5, the base's, it made 578 Nm and 179 kW, those of a modern engine of the same displacement. Torque stays 6 % above the top of the published range.
- Preset sources: auto-motor-und-sport and auto-data for the Golf VR6 (ratios 3.30, 1.94, 1.31, 1.03, 0.84, final 3.68, 1285 kg); supercars.net (ZF 6HP26 from 4.17 to 0.69, final 3.52, 2385 kg) and australiancar.reviews (0.7 bar) for the Continental GT; Bugatti, auto-motor-und-sport (Super Sport ratios) and conceptcarz (about 18 psi) for the Veyron; its published final drive (3.64) would give 306 km/h at the limiter in seventh, far from 407 km/h, so the gearbox computes it; Wikipedia and Old Cars Weekly for the Cadillac (3 × 4 in, final 4.39, 2400 to 3000 kg).
- The redlines of the VR6 (6500), the W12 (6500), the W16 (6400) and the Cadillac (4000, peak power being at 3400) are assumed. At 3800, the automatic shift modes of `shift_modes_test.cpp` lost their hysteresis on this three-speed box.

### Sixteen cylinders

`kMaxCylinders` goes from 12 to 16; rotors stay capped at six (`kMaxRotors`). The WASM reaches 1,255,492 bytes instead of 1,249,204, 6 kB more out of a fixed 4 MB. Rendering sixteen cylinders does not allocate (test) and computes 4.1 s of sound in 0.4 to 0.7 s natively. The on-screen gas takes 3.9 ms per frame on the W16, 3.7 on the V16, 3.4 on a V12, measured under the load of other builds; on a saturated machine, 6.8, 8.3 and 4.3 ms: beyond its budget, the gas lowers its own quality. The site's displacement goes up to 8 L: the W16 is 7993 cc.

### Limits

- A VR or W head is drawn wide, over both its rows, but the valves follow each cylinder's axis and the camshafts the head's: without the finger followers that connect them, the drawing is approximate. The flat head deck and the angled piston crowns are not drawn.
- Friction does not depend on the architecture: a VR6's seven main bearings cost the same as a V6's four.
- One line per head: a Veyron's four turbos, two per head, each on four cylinders, are not modelled.
- Listening is still to be done, especially the W16 and the VR6 against real recordings.

## Adjustable drag and downforce

`CarConfig::dragArea` (drag coefficient times frontal area, m²) and `downforceArea` (downforce, m²) replace those of the body; 0, the default, keeps them, and nothing changes to the last bit. Both driving models read them through `dragAreaOf` and `downforceAreaOf`. The vehicle brick shares the downforce between the axles like the wings of the body if it has any, otherwise like its weight. Keys `dragArea` and `downforceArea` of a preset, `--drag-area` and `--downforce-area` on the command line, two settings in the site's car panel.

The `sedan_record` preset uses them: the nineties sedan rebuilt for a straight line. **Everything in it is a plausible choice**; no real car gave its figures: a 7.0 l twin-turbo V8 on E85, 2.4 bar, 2271 N·m at 4350 rpm and 1656 kW at 7400, a six-speed sequential, four-wheel drive, 1500 kg, `dragArea` 0.46 m² (a Cd of 0.24 over 1.9 m²), `downforceArea` 0.30 m². Measured on the vehicle brick, on the flat, flat out from a standstill:

| What changes | 400 km/h | 500 km/h | After 70 s |
|---|---|---|---|
| the preset | 14.3 s, 795 m | 26.9 s, 2431 m | 520 km/h |
| `dragArea` 0.43 | 14.2 s, 785 m | 25.5 s, 2246 m | 525 km/h |
| 1650 kg | 15.3 s, 863 m | 30.6 s, 2849 m | 515 km/h |
| rear-wheel drive | 19.9 s, 1114 m | 32.8 s, 2771 m | 516 km/h |

It stops from its top speed in 10.1 s and 691 m. With the drag and the lack of downforce of the stock sedan, the same engine does not pass 500 km/h in 30 s (`tests/aero_test.cpp`). On summer E85, it starts at 15 °C and not at −20 °C.

**Limits.** Lift depends neither on pitch nor on ride height; tyres have no speed limit and no heating: no road tyre is made for 500 km/h. The sound of this engine has not been judged by ear.

## Ambient air

Two settings, the air temperature (`ambientC`, −30 to 50 °C) and the altitude (`altitudeM`, 0 to 4500 m), give the day's air:
`ambientAirOf` (`core/include/revforge/atmosphere.hpp`), copied for the on-screen gas by `web/src/lib/atmosphere.ts`.

### The calculation

- Pressure of the standard atmosphere (ISA, ICAO), in the troposphere: p = 101,325·(1 − 2.25577·10⁻⁵·h)^5.25588. 89,875 Pa at
  1000 m, 79,495 at 2000 m, 70,109 at 3000 m, 57,728 at 4500 m, within 1 Pa of the published table. The temperature does not
  follow the 6.5 K/km lapse: the day's temperature is set separately.
- Temperature in the model's kelvin: T = 293 + (θ − 20). Every engine calculation assumed 293 K at 20 °C; the 0.15 K gap with
  293.15 changes density by 0.05%.
- Ideal gas, ρ = p/(R·T) with R = 287; speed of sound c = 343·√(T/293), so 312 m/s at −30 °C and 360 at 50 °C (331.3 and
  343.2 published at 0 and 20 °C).
- ISO 9613-1 absorption (`airAbsorptionDbPerM`, already there) at the day's temperature and pressure, and at a reference
  relative humidity of **50%**, that of pass-by measurements: humidity is not a setting. The test also checks it against
  table 2 of ISO 9613-2 at 15 °C (20, 50 and 80%) and at 30 °C.

**In the reference air, 20 °C and 0 m, nothing changes, bit for bit.** Each use receives its former constant, not a ratio that
would round differently: p is exactly 101,325 (1^5.25588 = 1 in `portable::pow`), T exactly 293, and δ = p/p₀, θ = T/T₀,
σ = δ/θ and √θ are exactly 1. The constants that differed keep their own values: 1.2 kg/m³ for drag, 1.204 for sound, 343 and
340 m/s. Away from the reference, each becomes constant × σ (or × √θ, × δ): the physical calculation, which gives the constant
back at 20 °C and 0 m. The four `altitude_*` and `ambient_*` fingerprints protect the rest.

### What is sized once and for all

The turbo, the supercharger, the gearbox and its final drive, the clutch capacity, the torque converter and the shift map are
parts and a calibration: they are computed on the same build brought back to the reference air (`withReferenceAir`). Driving
up to 3000 m changes neither the wheel diameter, nor the shaft inertia, nor the ratios.

### Filling

Indicated torque follows the trapped air; friction stays (T_brake = (T + f)·s − f). The trapped air is heated by the port and
chamber walls before the intake closes:

  T_trapped = T_air + ε·(T_wall − T_air), s = (p / p_ref)·T_trapped(T_ref)/T_trapped(T_air)

with the walls at the warm engine's coolant, 90 °C (`kWarmWallK`, to be read from the "thermal" topic). Warmer air takes less
from the walls: that is why filling follows T^−0.5 rather than T^−1, as tests measure (Taylor) and as SAE J1349 corrects.
ε = 0.45 is chosen so that the local exponent is 0.5 at 20 °C; the air gains 31 K, the order of the charge heating by walls
and residual gas (assumed). An under-bonnet filter adds its own heating to any day's air.

- **Turbo** (`turboAmbientChargeShare`): the spring wastegate holds a **gauge** pressure, since the other side of its
  diaphragm sees the atmosphere. At altitude, the charge is therefore the atmosphere plus that pressure; the pressure ratio
  rises, the air leaves the compressor hotter, and the intercooler brings it back towards the day's air.
- **Supercharger** (`superchargerAmbientChargeShare`): it displaces a volume; at altitude, the same speed moves less mass, so
  less gauge pressure, and the trapped air is computed the same way.
- **Carburettor**: its jets, chosen in the reference air, flow as √(ρ_fuel·Δp) and the air as √(ρ_air·Δp): the mixture
  richens as 1/√σ, ×1.20 at 3000 m. Torque also loses what this over-rich mixture costs (`torqueOfRichness`), and fuel
  consumption pays for it. Its pressure drop counts as a share of the day's atmosphere.
- **Diesel**: treated like the rest, torque in proportion to the air (smoke limit). A mechanical pump without an altitude
  compensator would smoke rather than lose that torque: not modelled.

Against SAE J1349 (2004, spark ignition: CF = 1.18·(99/p)·√((T+273)/298) − 0.18), peak torque relative to 20 °C and 0 m:

| | 1000 m | 2000 m | 3000 m | −30 °C | 0 °C | 35 °C | 50 °C |
|---|---|---|---|---|---|---|---|
| SAE J1349 | 0.869 | 0.754 | 0.654 | 1.119 | 1.043 | 0.971 | 0.944 |
| 2.0 naturally aspirated (`hot_hatch_na`) | 0.868 | 0.749 | 0.642 | 1.108 | 1.041 | 0.971 | 0.943 |
| its power | 0.854 | 0.724 | 0.607 | 1.120 | 1.045 | 0.968 | 0.938 |
| 2.0 turbo (`hot_hatch_turbo`) | 0.943 | 0.891 | 0.843 | 1.106 | 1.040 | 0.972 | 0.945 |
| supercharged V8 (`v8_supercharged`) | 0.903 | 0.793 | 0.692 | 1.110 | 1.042 | 0.970 | 0.942 |

The naturally aspirated engine matches J1349 at 1000 and 2000 m; at 3000 m, outside the standard's range (about 90 to
105 kPa), friction weighs more than its fixed 15%, especially at high revs, so power drops more than torque. The turbo loses
half as much: the gauge pressure comes back.

### The turbo at altitude

At 4000 rpm, full load, 2.0 turbo at 1.3 bar: pressure ratio 2.33 at sea level, 2.49 at 1000 m, 2.69 at 2000 m, 2.91 at
3000 m; the shaft goes from 160,700 to 168,500, 177,100 then 186,400 rpm. At 5500 rpm and 3000 m, the wheel is at 99.8% of its
speed limit (`tipLimit`); at 4500 m, the ECU opens the wastegate to protect it, and the requested pressure is no longer held
(82%). At 3000 m, the diesel's peak power moves back from 4150 to 3900 rpm (83.0 kW instead of 113.5); it moved back to 2800 rpm
while the equilibrium kept the wastegate shut at the wheels' limit (see "At altitude, the spec sheet").

Lag, engine speed held, from 20% to 100% fill, up to 90% of the requested pressure: 1.21 s at sea level, 1.41 s at 1000 m,
1.66 s at 2000 m, 1.96 s at 3000 m (at 2500 rpm); 0.59, 0.67, 0.77 and 0.89 s at 4000 rpm. In fourth from 1800 rpm
(`--scenario turbo`): 2.21, 2.62, 3.12 and 3.72 s. The shaft must spin higher, and the engine sends it less gas.

Electronic control aiming at the same **absolute** pressure as at sea level ("boost" topic, which reads
`TurboSpec::ambientPa`) would ask even more: ratio 3.38 at 3000 m and 4000 rpm, the wheel at its limit from 2000 m at the top of
the rev range and from 3000 m at 4000 rpm, and 2.17 s of lag instead of 1.96 at 2500 rpm. These figures are computed by
replacing `targetBar` with the absolute pressure minus the day's atmosphere: the spec sheet now does it (`fullLoadTurboSteady`).

### Road and consumption

Drag follows σ, a trailer's too: at 130 km/h, 715 N at sea level, 597 N at 2000 m, 547 N at 3000 m. Pumping behind a closed
throttle and engine braking follow δ: the manifold empties under the day's atmosphere. The starter cranks more easily: each
compression starts from a lower atmosphere (trough from 175 to 195 rpm on the diesel at 3000 m).

| | 0-100 km/h | Top speed | WLTC | 90 km/h |
|---|---|---|---|---|
| 2.0 NA, 0 / 1000 / 2000 / 3000 m | 8.72 / 9.62 / 10.35 / 11.87 s | 224.5 / 220.5 / 216.5 / 212.0 km/h | | |
| 2.0 turbo, 0 / 1000 / 2000 / 3000 m | 6.86 / 7.38 / 7.96 / 8.65 s | 260.5 / 264.5 / 268.5 / 260.0 km/h | | |
| City car 1.4, 0 m / 2000 m | | | 6.76 / 6.13 L/100 km | 5.57 / 4.84 L/100 km |
| City car 1.4, −10 °C / 40 °C | | | 6.98 / 6.63 L/100 km | 5.84 / 5.42 L/100 km |
| Electric at 130 km/h, 0 m / 2000 m / −10 °C / 40 °C | | 208 km/h everywhere (motor speed) | | 26.0 / 22.1 / 28.1 / 24.9 kWh/100 km |

The turbo is faster at the top at 2000 m than at sea level: it loses 13% of its power, the air 22% of its drag. In deep cold,
the naturally aspirated engine gains 12% power but loses top speed: drag has gained 21%. The cold start of the engine itself
("thermal" topic) is not counted here: at −10 °C, only the air and drag change.

### Sound

- **Propagation**: the speed of sound sets the delays to the ear, the tailpipe mouth (ka), diffraction around the body, the
  jet effect, the cabin modes and the intake response. At 30 m, sound arrives 1.098 times later at −30 °C.
- **Absorption**: the day's ISO 9613-1. At 8 kHz: 10.5 dB/100 m at 20 °C, 14.8 at 0 °C, 1.2 at −30 °C (very cold air holds
  little water), 7.4 at 50 °C.
- **Radiation**: a flow radiates as ρ·Q̇/4πr, a wall as ρc·v. At equal temperature both are σ; from one temperature of the
  setting to another, they differ by √θ only, 0.4 dB at most. All sources at 1 m are therefore multiplied by σ, once, before
  the field and the cabin; the engine mounts, which do not go through the air, are not. At 3000 m the estimated level drops by
  3.2 dB (66.4 → 63.2 dB(A) at the test speed); `toneGain` gives part of it back at the output.
- **Tuning**: velocity stacks, cut in the reference air, resonate higher in warm air; their filling gain shifts with it. The
  Mach index of single-cam valves uses the day's speed of sound.
- **What does not change**: the exhaust line (`ExhaustLine`) keeps its hot gas (500 m/s, 0.6 kg/m³): its temperature comes from
  combustion, not from the day's air.

Listening is still to be done: a render at 3000 m should sound like the same engine, a little softer and slower to pick up
revs, not like another engine.

### On-screen gas

`GasNetwork` opens onto the day's air (`pAtm`, `tAmb`): the line ends at that pressure, the intake swallows that air, the turbo
wastegate holds its pressure above it, and the plume rises with the difference to its temperature. The boost gauges
(`rf_turbo_*`) read above the day's atmosphere, like a real gauge. The car panel shows the resulting pressure, density and
speed of sound.

### Limits and assumed values

- ε = 0.45 (wall heating) is fitted to J1349's exponent at 20 °C, not measured on this engine.
- Humidity stays at 50%: it changes neither density (dry air) nor filling, only absorption.
- A filter's loss follows ṁ² without density: at altitude it drops as σ² instead of σ.
- A turbo-blown carburettor takes the day's σ, without the charge pressure.
- The assumed levels of supercharger whine and aerodynamic noise follow σ like the rest, without measurement.
- Neither engine cooling, knock nor the ECU read the day's air yet: "thermal", "combustion", "ECU", "boost" topics. They
  find `ambientAirOf`, `trappedAirK` and `TurboSpec::ambientPa` here.

## Engine temperatures

Engine temperatures come from a network of four heat capacities (`ThermalNetwork`, `core/src/thermal.cpp`), integrated by `DrivingModel` every 10 ms: the metal (head, liners, upper block), the coolant on the engine side, the coolant in the radiator, and the oil with what it wets (crankshaft, rods, sump, lower block). An oil-to-coolant heat exchanger links the oil to the coolant (finishing work).

```
C_m dT_m/dt = Q_walls + (1 − a)·P_f − G_mc·(T_m − T_c) − G_mo·(T_m − T_o) − G_ma·(T_m − T_air)
C_c dT_c/dt = G_mc·(T_m − T_c) − ṁc·(T_c − T_r) + Q_oc
C_r dT_r/dt = ṁc·(T_c − T_r) − Q_radiator
C_o dT_o/dt = a·P_f + G_mo·(T_m − T_o) − G_oa·(T_o − T_air) − Q_oc
```

- **Heat to the walls.** Q_walls = s·P_fuel, with s = 0.28·(φ/0.25)^−0.25·(T_g − T_m)/(T_g − 100 °C), where φ is the fuel flow relative to that at peak power. The scaling law is Taylor and Toong's (Nu ∝ Re^0.75, so Q ∝ ṁ^0.75); the level is set on Heywood's energy balance (*Internal Combustion Engine Fundamentals*, 17 to 26% to the coolant at full load on a petrol engine, from memory). s is 0.20 at full load and up to 0.5 at idle; a cold wall takes a little more (mean gas at 1100 °C, assumed). The fuel energy comes from the same pure function as the meter (`ConsumptionModel::fuelGps`), not from the meter; cold enrichment, which does not burn, heats nothing.
- **Friction.** P_f = friction torque × ω: a = 45% goes to the oil (bearings, valvetrain, pump, roughly the share of those terms in Patton et al.), the rest to the liners.
- **Wax thermostat.** It starts opening at 87 °C (one of the three usual values: 82, 87, 92 °C) and needs 8 K to open fully, like the Land Rover Freelander 2's (83 to 91 °C, workshop manual, seen quoted). The play in the wax closes it 2 K lower: this is the hysteresis (assumed). Its bleed hole passes 0.5% of the flow (assumed). The pump delivers 0.25 L/s per litre of displacement and per 1000 rpm (assumed: about 2 L/s at 6000 rpm on a 1.4 L).
- **Radiator.** ε-NTU, cross-flow, both fluids unmixed: ε = 1 − exp(NTU^0.22/C_r·(exp(−C_r·NTU^0.78) − 1)). Air crosses the core at 30% of the car's speed, plus 3 m/s from the fan and 0.3 m/s of natural draft (assumed); UA ∝ ṁ_air^0.6 (louvred fins). It is sized the way an engine designer would for its hardest case, assumed here: 60% of the maximum fuel energy at 50 km/h, 40 °C outside, coolant at 110 °C inlet, ε = 0.6. The fan follows a thermoswitch at the bottom of the radiator: on at 95 °C, off at 84 °C (VW T3, single stage, Mecatechnic catalogue).
- **Masses.** Assumed, per litre of displacement: 30 kg of metal at 600 J/(kg·K) on the coolant side, 15 kg at 500 J/(kg·K) on the oil side; 1.2 L + 1 L/L of coolant in the engine, 1 L + 0.6 L/L in the radiator (glycol mix, 3.64 kJ/(L·K)); 2.5 L + 0.8 L/L of oil. The coolant stops at 129 °C: it boils under the cap, and the network no longer follows.
- **Oil-to-coolant heat exchanger** (finishing work). A plate exchanger on the small coolant circuit, flowing with the thermostat shut, as on most production engines since the 1990s: Q_oc = ε·C_min·(T_o − T_c), counter-flow, ε = (1 − e^(−NTU·(1 − C_r)))/(1 − C_r·e^(−NTU·(1 − C_r))). On the oil side, the positive-displacement pump: 0.12 L/s per litre of displacement and per 1000 rpm, up to its relief valve around 3000 rpm (1.7 kJ/(L·K)); on the coolant side, 15% of the water pump's flow; UA = 150 W/K per litre, held constant since the oil stays laminar between the plates. All assumed, of the order of a 6 to 12 plate exchanger (2 to 4 kW for a 20 to 30 K difference). Without it, the oil ended the WLTC between 111 and 126 °C and held 130 °C at 130 km/h on the city car, where a sump measures 90 to 110 °C on the road. With it, see the table below. After a cold start the coolant, which warms faster, heats the oil through it: the city car reaches 80 °C oil in 354 s on the WLTC, against 371 s.

### Oil and friction

**Viscosity, Vogel's law.** μ = a·exp(b/(T + c)), a = 3.477·10⁻⁵ Pa·s, b = 1345.6 K, c = 144.9 °C, fitted exactly on three points of the data sheet of a synthetic 5W-30 (Motorcraft, "Product typicals", read): 60 mm²/s at 40 °C, 10.5 mm²/s at 100 °C, 4250 mPa·s at −30 °C (cold cranking viscosity), density 0.853 and expansion of 6.5·10⁻⁴/K. At 20 °C it is 14 times thicker than at 100 °C; an Italian review quoted says "up to 15 times".

**Hydrodynamic friction.** That of the Patton, Nitschke and Heywood model (SAE 890836): bearings 3.03·10⁻⁴·N·D³·L·n_b/(B²·S·n_c) and skirts 294·v̄_p/B, in kPa, mm, rpm and m/s, with bearings of 0.67 × 0.25 bore (mains) and 0.56 × 0.22 bore (rods). These coefficients are those reproduced by the work that builds on it, not re-read in the paper. Check: Petroff (torque = π·μ·ω·D³·L/(4c), radial clearance of 1‰ of the radius, oil at 100 °C) gives 5.7 kPa for the city car's bearings at 2000 rpm, the formula 5.9 kPa. They are proportional to engine speed. A two-stroke only has the skirts: its crankshaft turns on rolling bearings.

**Scaling.** As in Sandoval and Heywood (SAE 2003-01-0725), the hydrodynamic terms follow the viscosity: here (μ/μ₁₀₀)^0.5. The exponent is quoted from memory; their abstract says cold oil gives "about twice" the friction of a warm engine. Here: 1.57 times at 20 °C and 2000 rpm, 2.15 times at 0 °C (`frictionFactor`). Finishing work: above 100 °C the same ratio removes friction, 10% of the hydrodynamic part at 110 °C, 26% at 130 °C (`coldViscosityExcess`, negative). The slide towards the mixed regime (Stribeck), which would give some back on very thin oil, is not modelled.

### What the gap to the reference changes

Finishing work: the network always acts, after a warm start (`startTemp: warm`: coolant at 90 °C, oil at 100 °C, metal at 95 °C) or a cold one (`--start cold`: everything at the ambient air). Each effect goes through the gap between the coolant or the oil and the warm reference, `kWarmCoolantC` and `kWarmOilC`, and is exactly zero when it is reached:

- **Friction.** The oil adds its hydrodynamic friction to the torque, or removes some above 100 °C, cranking and stalled included: cold, the starter turns more slowly and the engine stalls more easily. Combustion itself stays that of the warm engine.
- **Idle target.** The Saab 9-5's ECU (Trionic, online workshop manual, read) targets 1200 rpm at −30 °C coolant and 825 rpm once warm: +45% at −30 °C, in a straight line up to 70 °C (end assumed), so +23% at 20 °C. A carburettor does the same with its fast-idle cam.
- **Enrichment.** The fuel that stays liquid on cold walls and leaves unburnt. Assumed: λ ≈ 0.87 at 20 °C coolant with an ECU, 0.77 with a choke, which has no sensor, in a straight line up to 70 °C. It is paid for in consumption, with no torque or heat. Nothing on a diesel, which has neither throttle nor choke.
- **Fuel film.** Port injection and the carburettor read the network's coolant (`portFilmParameters`, `coldFilmShare`): cold, the film grows and leans the tip-in; the ECU only compensates the film of an engine at 90 °C.
- **Trapped air.** The wall that heats the charge is the intake port, in the head, cooled by the coolant: `T_trapped = T_air + 0.45·(T_wall − T_air)`, `T_wall = 363 K + (T_coolant − 90 °C)` (`trappedAirK`, ambient air). The integration read the network's metal, 5 to 15 K hotter than the coolant under load: warm, it would have taken 1 to 2% of torque at the reference itself.
- **Knock.** The map is tabulated at 90 °C and at 20 °C coolant, and the driving model reads the network's coolant in it ("Combustion").
- **Fast idle.** Until the coolant reaches 70 °C, the idle valve has the authority it has while catching (0.8 of the filling), then 0.45, as warm: the ECU reads the coolant.

**After a warm start.** The engine settles near the reference: coolant around 86 to 90 °C (the thermostat), oil around 95 to 102 °C (the exchanger). Fuel use stays within 0.5% of what it was when the network only drove the gauges (`--fuel 1`, integration then finishing work; on the two boosted engines the ε-NTU intercooler is included):

| Preset | WLTC | 90 km/h | 130 km/h | Oil, end of the WLTC | Oil at 90 and 130 km/h |
|---|---|---|---|---|---|
| `city_14` | +0.15% | +0.12% | −0.54% | 116.8 → 100.7 °C | 111.0 → 98.2; 129.9 → 108.8 °C |
| `hot_hatch_turbo` | +0.09% | +0.09% | −0.15% | 113.8 → 97.9 °C | 115.4 → 98.8; 125.4 → 104.2 °C |
| `v8_cross_plane` | +0.33% | +0.34% | +0.10% | 110.9 → 95.2 °C | 112.7 → 95.4; 118.9 → 98.2 °C |
| `diesel_four` | +0.14% | +0.26% | −0.15% | 115.5 → 98.8 °C | 109.8 → 96.4; 127.8 → 105.4 °C |
| `carb_twin_cam` | +0.20% | | | 116.0 → 99.7 °C | |
| `v16_cadillac` | +0.12% | | | 125.8 → 100.7 °C | |

At 130 km/h the city car burns 0.54% less: its oil, at 109 °C, brakes less. A test compares ten minutes of town driving with the same engine held at the reference (`holdThermalReference`): +0.01%. Idling at 45 °C, the coolant holds around 96 to 98 °C with the fan running one to one and a half minutes per half hour, and the oil stays around 100 °C: nothing overheats while the fan works. The spec sheet (0–100 km/h, top speed) is measured warm, even after a cold start.

**The sound.** Nothing was added to the sound: it follows the real engine speed and load. After a warm start the torque only changes by a few tenths of a percent: the level of the renders moves by 0.5 dB at most, but the engine speed shifts a little and the waveform drifts out of phase (60 fingerprints change, explained in `CMakeLists.txt`). The idle starts higher and comes down as the coolant warms, in about ten minutes at idle at 20 °C, in four and a half minutes on the WLTC. At −10 °C the V8's idle breathes more: its level varies by 2.4 dB (standard deviation, 50 ms windows) against 1.3 dB warm, since the idle control opens further to hold nearly twice the friction. Listening remains to be done.

**On the electric car, none of this applies**: no network, no gauge, and the functions return the ambient air or zero.

### Against published figures

Measured with `revforge-render --out none --preset X --scenario wltc|idle --start cold|warm --fuel 1` (and `--seconds 589` for the first phase), at 20 °C.

| Preset | Low phase, warm → cold (L/100 km) | Full WLTC, warm → cold | Coolant at 70 °C | Thermostat open | Oil at 80 °C | 15 min idle, warm → cold (L/h) | Coolant at 70 °C at idle |
|---|---|---|---|---|---|---|---|
| `city_14` | 8.72 → 9.75 (+12%) | 6.77 → 6.90 (+3 g/km) | 270 s | 385 s | 354 s | 0.56 → 0.67 (+20%) | 651 s |
| `hot_hatch_turbo` | 12.84 → 14.23 (+11%) | 8.91 → 9.10 (+5 g/km) | 225 s | 301 s | 297 s | 0.84 → 1.00 (+19%) | 604 s |
| `v8_cross_plane` | 24.08 → 26.97 (+12%) | 13.95 → 14.33 (+10 g/km) | 290 s | 411 s | 370 s | 1.88 → 2.22 (+18%) | 631 s |
| `diesel_four` | 8.61 → 9.20 (+7%) | 7.59 → 7.67 (+2 g/km) | 292 s | 430 s | 376 s | 0.47 → 0.56 (+19%) | 733 s |
| `carb_twin_cam` | 13.57 → 15.19 (+12%) | 8.96 → 9.17 (+5 g/km) | 246 s | 346 s | 324 s | 0.87 → 1.06 (+21%) | 594 s |

On `diesel_four`, the driver restarts the engine once during the WLTC, warm and cold alike (see "Consumption"). At −20 °C, the city car idling takes 17 minutes to reach 70 °C coolant, and burns 48% more than warm.

| Measure | Model | Published | Source |
|---|---|---|---|
| Idle target, coolant at −30 °C | 1.45 times the warm idle | 1200 rpm for 825 | Saab 9-5, Trionic (read): the model is set on it |
| Idle at 20 °C, `city_14` | 985 rpm for 815 warm (1.21), 1105 just after starting | 1100 for 950 at 20 °C (1.16) in a tuning example; "1200 to 1800" at start-up | HP Academy, engineerfix.com (seen quoted) |
| Fast idle duration, in neutral at 20 °C | 9.5 to 12 min, until the coolant reaches 70 °C | "a minute or two" for the peak; catalyst heating for up to 5000 ignitions, about 2 min | engineerfix.com (seen quoted), Saab WIS (read) |
| Coolant at 70 °C, cold WLTC | 3.8 to 4.9 min | the cold period of real-driving tests (RDE) ends at 70 °C coolant, and lasts 5 min at most | Regulation (EU) 2017/1151 (seen quoted) |
| Oil behind coolant | 4 to 5 K behind the coolant during the WLTC warm-up (the exchanger pulls it), then above | "about 10 °C behind" on a heavy-duty diesel | *Applied Sciences* 2020 (MDPI, seen quoted) |
| Penalty, first phase | +7% (diesel) to +12% (V8, carburettors) over 589 s | +20% in the cold FTP phase (505 s) against the hot one, at 24 °C; +40 to +80% at −6.7 °C | Taylor and Stewart, SAE 2001-01-0221 (abstract read) |
| Penalty, full WLTC | +2 to +10 g/km of CO₂ (+1 to +3%) | +6.1 g/km on average over 20 cars | Tsokolis et al., *Applied Energy* 2016, JRC102610 (abstract read) |
| Cold friction | ×1.57 at 20 °C, ×2.15 at 0 °C, at 2000 rpm | "about twice" | Sandoval and Heywood, SAE 2003-01-0725 (abstract seen quoted) |

"Read": the page or document itself. "Seen quoted": a search excerpt or a reprint. The model's fast idle lasts longer than the peak drivers describe, which is catalyst heating: the model does not simulate it, and keeps the ECU's coolant-based idle, which comes down with it.

### What is missing

- **The cold-start penalty reads about half the published figures.** The model counts only the engine: no gearbox and axle oil, no cold tyres, no catalyst heating (spark retarded to about 10° after top dead centre at Saab, for up to 5000 ignitions), no poorer combustion on cold walls (of the order of 1 to 2%), no cabin heater. Nothing was tuned to close this gap.
- **Assumed**: the end of fast idle and enrichment at 70 °C, the enrichment itself, the masses, the conductances, the radiator's design case, the air speeds, the share of friction going to the oil, the mean gas temperature.
- **Every engine has the oil-to-coolant exchanger**, the 1930 Cadillac included, which had none: its oil, in a large air-cooled sump, would run hotter than the network shows.
- **Knock when overheating.** A stock engine's knock map is not computed: above 94 to 100 °C coolant depending on the engine, at full load, it would start knocking on a few cycles, and a real ECU would retard the spark. The network only gets there idling in great heat (97 °C) or with a failed fan.
- **Overheating**: with a working fan, idling at 45 °C does not overheat (the coolant holds around 97 °C); neither the air-conditioning condenser nor hot air recirculating under the bonnet is simulated. With a failed fan the coolant exceeds 115 °C (test). Beyond 129 °C the coolant boils: no coolant loss, no ECU protection.
- The rotary has only its bearings in the hydrodynamic friction (no skirts), with the same quarter less as its friction (assumed). The on-screen gas and the page's heat (`Motion.heat`) do not read this network, and the steam of a cold exhaust is not drawn.

### What other subjects read and are given

Read: the ambient temperature (`EngineConfig::ambientC`, 20 °C by default). Exposed, as pure functions: `oilViscosityPaS`, `hydrodynamicNmPerRpm`, `coldFrictionNm`, `frictionFactor`, `coldIdleRise`, `coldEnrichment`, `wallHeatShare`; and in `DrivingModel::thermal()`: `coolantC`, `oilC`, `metalC`, with `coldIdleRpm`, `coldEnrichment`, `coldFrictionNm` for what acts. Also exposed: `counterFlowEffectiveness`, `ThermalNetwork::oilCoolerW`. An effect plugged into these temperatures goes, as here, through a gap to the warm reference (`kWarmCoolantC`, `kWarmOilC`), exactly zero when it is reached: the network always acts (`thermalCoupled()`), except during a test that holds it at the reference (`holdThermalReference`).

## Combustion

Three settings in the engine panel, "Combustion" section: the **compression ratio** (0 = the stock one), the **fuel grade** (RON 95,
RON 98, race fuel 102, E85, methanol), and what follows from them, **knock**. The code is in `core/src/combustion.cpp` (pure functions
and `KnockMap`), `DrivingModel::stepKnock` (the sensor) and `core/src/knock_sound.cpp` (the sound). At the defaults none of it runs:
`combustionStock` returns true, `fullLoadTorqueNm` keeps its original path, no knock map is built, the sound draws nothing more, and the
29 fingerprints stay bit-identical.

### The compression ratio

Today's engine assumes 10.5:1 naturally aspirated, 9.5:1 boosted, 18:1 diesel, 9.4 or 8.5:1 on a rotary (`stockCompressionRatio`, the
starter's values). The setting is bounded to what exists (`compressionRatioOf`): a diesel goes no lower than 14:1, the lowest
production diesel (Mazda Skyactiv-D), and a rotary no higher than 11.9:1, the highest production rotary (Mazda 8C, 2023), as the rotor
runs out of pocket (assumed); petrol goes from 4 to 24, for pre-war engines (Ford Model A, 4.2:1; Cadillac V16, 5.35:1). A two-stroke
starts from its geometric ratio, 7.5:1.

Indicated efficiency follows the fuel-air cycle, then what the walls take:

```
η(r) = η_fa(r) · (1 − k · (2 (r − 1) · B/S + 4))
η_fa = 1 − r^(1−γ)                                   Otto, γ = 1.3 (Heywood, ch. 5)
η_fa = 1 − r^(1−γ) · (β^γ − 1) / (γ (β − 1))         Diesel, cutoff ratio β = 2 (assumed)
```

The second factor is the chamber surface at top dead centre, scaled by the bore: it grows with the ratio, and the heat lost grows with
it. k = 0.00533 puts the optimum at 17:1 on a square engine, as Caris and Nelson measured (1959, cited by Heywood). From 10.5 to 12.5:1
efficiency gains 2.5%; an 18:1 diesel is already close to its optimum, and 16:1 costs it only 0.75%, which is what recent diesels lowered
to 15.5 or 16:1 show. Those tests were run at 2,000 rpm, on an 86 mm engine: above a redline of 9,500 rpm a cycle lasts five to ten
times less, and what it leaves to the walls follows Woschni's law, hence B^−1.2·C^0.8·N^−0.2 at equal shape and pressure
(`raceWallShare`, brought in progressively from 9,500 to 12,000). On a rotary the same calculation goes through its elongated chamber (`rotaryCycleEfficiency`, see "The rotary
engine").

This ratio `η(r)/η(r₀)` scales the gas work, not friction, in `fullLoadTorqueNm`; consumption scales its efficiency by the same ratio, so
fuel per kilogram of air does not change. The ratio also changes the starter (`compressionLoadNm` reads the real ratio) and the expansion
at exhaust opening: the Otto pressure `p₄/p₁ = 1 + q/(c_v·T₁·r^(γ−1))` falls as the ratio rises, and the strength of the sound's pulses
follows (`releasePressureShare`). The gearbox stays the stock engine's, as with the air filter: its final drive does not move.

### Fuels

| | LHV (MJ/kg) | Stoichiometric AFR | kg/L | RON / MON | Vaporisation (kJ/kg) | Energy per kg of air |
|---|---|---|---|---|---|---|
| RON 95 (reference) | 42.9 | 14.7 | 0.745 | 95 / 85 | 350 | 2.92 MJ |
| RON 98 | same | same | same | 98 / 88 | same | same |
| Race fuel 102 | same | same | same | 102 / 90 | same | same |
| E85 | 29.3 | 9.75 | 0.782 | 107 / 89 | 831 | 3.01 MJ (+3.0%) |
| Methanol | 19.9 | 6.47 | 0.792 | 109 / 89 | 1168 | 3.08 MJ (+5.4%) |
| Diesel | 43.1 | 14.5 | 0.832 | — | 250 | — |

Petrol keeps exactly the figures of the original consumption model. RON 98 and 102 differ only by octane (EN 228 for 98; common values,
assumed, for 102). E85 is not typed in: it is computed from 85% ethanol by volume and 15% hydrocarbons (Heywood, appendix D; NIST for the
heats of vaporisation at 25 °C), except its octane numbers, which are measured and do not blend linearly (common values, within a few
points). Molar masses and boiling points give the vapour pressure by Clausius-Clapeyron.

Vaporisation cools the charge: `evaporationCoolingK` takes the latent heat of the share of fuel that evaporates at the expense of the air,
until its vapour saturates at the temperature reached. With port injection and carburettors, that share is 0.15 (assumed: most of it
evaporates on the hot valve and port): 3.6 K for petrol, 12.7 K for E85. Fully evaporated into air at 320 K, E85 would saturate at 40 K
and methanol at 49 K, well before the 84 and 182 K their latent heat would allow. The colder charge is denser, but its vapour displaces
a little air: `fuelTorqueShare` multiplies the energy per kilogram of air by this density, against the reference petrol, in
`fullLoadTorqueNm`. Fuel use in litres follows each fuel's density and LHV.

None of this applies to a diesel: no octane number (it ignites by compression, so the choice is hidden in the panel), no spark knock,
no evaporative cooling (diesel is injected near top dead centre, after intake closing). Its ratio does count: efficiency, starter, and
clatter. The clatter follows the share of fuel that burns at once, hence the ignition delay of Hardenberg and Hase (1979), computed at top
dead centre of a polytropic compression (n = 1.35) from 330 K and 1 atm: at 15:1 the delay is 26% longer, at 22:1 11% shorter
(`dieselKnockScale`). The pressure rise, hence the clatter (`kDieselKnock`) and the combustion noise of the block (Anderton's law), follows
in proportion: +2 dB at 15:1, −1 dB at 22:1.

### Knock

**The chamber.** `endGasCycle` steps a single-zone combustion degree by degree, from intake closing (50° after bottom dead centre, the
sound's stock timing) to exhaust opening: a connecting rod 3.2 times the crank radius, γ = 1.3, Wiebe combustion (a = 5, m = 2) over 45°
after a 0.35 ms flame kernel, 95% of the air's energy released, and the walls taking their share step by step (see "Best torque", below). The charge arrives from the
manifold, warmed by the walls (20% of the gap to the coolant plus 40 K, less when it is dense: h ∝ (ρv)^0.8), cooled by vaporisation,
and mixed with 4% residual gas at 1000 K. Its mass is what the torque model's filling gives (0.92 × breathing), at the temperature it
really has. At 3000 rpm and full load, this cycle gives a 60 bar peak and 12 bar of indicated mean pressure on a 10.5:1 naturally
aspirated engine: the order of magnitude of real ones.

**The end gas.** Fresh gas is compressed by the piston, then by combustion, at γ = 1.30 (wall losses included):
`T_u = T_IVC · (p/p_IVC)^((γ−1)/γ)`. Its auto-ignition delay is Douaud and Eyzat's (1978):

```
τ = 17.68 · (ON/100)^3.402 · p^−1.7 · exp(3800/T)     ms, p in atm, T in K, ON the research octane number
I = ∫ dt / τ                                          Livengood and Wu, up to 90% burnt
```

The mean cycle knocks if the integral reaches 1 before the flame has burnt 90% of the mixture.

**The map.** The calculation is too slow for every 1 ms step: `KnockMap` does it once per setting, on 10 speeds and 15 advances, and keeps
it (`knockMapOf`, four engines at a time, no allocation). Pressure is not tabulated: at equal temperature, the whole pressure trace is
proportional to the intake-closing pressure, and the integral follows its 1.7th power. At a charge pressure `k` times full load, the
limit is the advance where the integral equals `k^−1.7`. Best torque (MBT) is the top of the cycle's work, below.

**Best torque, and what a deviation costs.** The cycle loses its heat to the walls step by step, from the spark to exhaust opening,
through Woschni's correlation (1967; Heywood, eq. 12.19):

```
h = 3.26 · B^−0.2 · p^0.8 · T^−0.55 · w^0.8          W/m²K, B in m, p in kPa, T in K
w = 2.28 · v_p + 3.24·10⁻³ · (V_d·T₁ / (p₁·V₁)) · (p − p_motored)
dQ_walls = h · A · (T − T_wall) · dt,  A = πB²/2 + πB·x,  T_wall = T_coolant + 60 K (assumed)
```

Combustion releases 95% of the air's energy (Heywood, ch. 4: 95 to 98% combustion efficiency, less the unburnt fuel of the crevices;
assumed), instead of the former net 80%, which lumped walls and unburnt fuel into one figure. Compression stays adiabatic (the charge is
first colder than the walls, then hotter: a small balance, the same at every advance). A rotary takes its chamber's square cylinder, for
want of a better wall area. The map's **best torque** is the top of this cycle's work (`KnockMap::rowBest`, the parabola of `rowWork`
through the three highest points); the stock map starts from the stock engine's. That top falls by itself where Heywood puts it (half the
mixture burnt 8 to 10° after top dead centre): 11 to 12° at 1500 rpm, 7 to 8° at 3000, 5° at 6000, later at low speed, where the walls
have time to take their heat. Without the walls, it fell at top dead centre, 9° earlier than the former criterion.

| Retard from best torque | 5° | 10° | 20° | 25° |
|---|---|---|---|---|
| The cycle (NA and turbo engines at 9.5-10.5:1, 1500 to 6000 rpm) | 0.75 to 0.97% | 2.9 to 3.6% | 10.3 to 12.2% | 15.2 to 17.6% |
| Ayala, Gerty and Heywood (SAE 2006-01-0229), in combustion retard | 0.9% | 3.4% | 11.2% | 15.9% |
| CRC CM-137-11-1b (eq. 2, the same measurements against the spark) | 1.3% | 5.1% | 20.5% | |

The cycle burns over a fixed duration: its spark and its combustion move together, and it matches Ayala's correlation (on combustion
phasing, all loads, speeds and mixtures) within one point up to 15°, two at 25°. Against the spark, the same measurements cost a little
more (CRC): a late spark also burns more slowly, in an expanding charge, which the model does not do. The ECU uses that correlation,
`1 − 0.168·(√(1 + 0.004443·Δ²) − 1)`, where it has no map (see "The engine management"); a test holds it to the cycle. The Cadillac at
5.35:1 is less sensitive (its expansion depends less on when the gas burns), and so is the rotary in shaft degrees: neither is within the
range of the measurements (9.8 to 13.4:1). These wall losses also bring the knock limit 3 to 5° closer: combustion releases more heat while
the fresh gas waits.

**No two cycles alike.** Combustion phasing varies from cycle to cycle (assumed: 1.5° standard deviation, a bell bounded at three standard
deviations, the sum of three uniform draws). The **knock limit** is the advance at which one cycle in fifty knocks, two standard
deviations below the mean cycle's.

**The stock map** is set as a calibrator would: best torque, except where it would knock, where it stays 2° under the stock engine's
limit, on RON 95, in reference air. Even its fastest cycle then stays below the mean cycle's limit: **no preset knocks at its own
settings**, and the presets' calibrated torque is that map's. It stays the same when the ratio or the fuel changes: it is the ECU's map,
not a retuned engine's.

| Preset | Ratio | Smallest margin | at | Largest retard from MBT | at | MBT reached from |
|---|---|---|---|---|---|---|
| `city_14` | 10.5 | 2.0° | 1000 rpm | 4.7° | 1000 rpm | 3000 rpm |
| `four_cyl_sport` | 10.5 | 2.0° | 1000 | 6.5° | 1000 | 3500 |
| `three_cyl_turbo` | 9.5 | 2.0° | 1000 | 25.2° | 2000 | never |
| `hot_hatch_turbo` | 9.5 | 2.0° | 1000 | 26.3° | 2250 | never |
| `hot_hatch_na` | 10.5 | 2.0° | 1000 | 6.8° | 1000 | 3500 |
| `five_cyl_turbo` | 9.5 | 2.0° | 1000 | 28.5° | 2250 | never |
| `inline_six` | 10.5 | 2.0° | 1000 | 6.6° | 1000 | 3500 |
| `v6_gt` | 10.5 | 2.0° | 1000 | 7.0° | 1000 | 3500 |
| `flat_six` | 10.5 | 2.0° | 750 | 6.7° | 750 | 3250 |
| `boxer_four_turbo` | 9.5 | 2.0° | 750 | 24.5° | 2250 | never |
| `v8_cross_plane` | 10.5 | 2.0° | 750 | 8.4° | 750 | 3750 |
| `v10_open` | 10.5 | 2.0° | 1000 | 4.5° | 1000 | 2750 |
| `v12` | 10.5 | 2.0° | 1000 | 4.4° | 1000 | 3000 |
| `retro_coupe` | 10.5 | 2.0° | 1000 | 5.7° | 1000 | 3000 |
| `v8_supercharged` | 9.5 | 2.0° | 750 | 17.6° | 1500 | 6000 |
| `carb_twin_cam` | 10.5 | 2.0° | 1000 | 5.5° | 1000 | 3000 |
| `twin_rotor_13` | 9.4 | 2.0° | 750 | 9.6° (shaft) | 750 | 2750 |
| `vr6_golf` | 10.5 | 2.0° | 1000 | 6.7° | 1000 | 3000 |
| `w12_continental` | 9.5 | 2.0° | 1000 | 15.8° | 2250 | 5750 |
| `w16_hypercar` | 9.5 | 2.0° | 1000 | 23.3° | 2250 | never |
| `diesel_four`, `electric` | | no spark | | | | |

Steady full load, from 1000 rpm to the redline, by `revforge-render --out none --preset X --scenario steady --seconds 1 --knock 1`, which
prints the map speed by speed; the test "aucun préréglage ne cliquette à ses réglages" checks it every 50 rpm from idle. The naturally
aspirated engines are knock-limited below 2750 to 3750 rpm, as real 10.5:1 engines are on RON 95; the 9.5:1 turbos at 1.2 to 1.5 bar are
limited all the way up, with half the mixture burnt around 33° after top dead centre at 2250 rpm on the GTI, the order of magnitude of
boosted engines at 20 bar mean pressure (from memory: 25 to 35°, no source re-read).

What the model gives at 1500 rpm full load on the city car: −3.4° per point of compression, +0.65° per octane number, −0.71° for 10 °C
more air. That is about 5 octane numbers per point of compression, where the engine builders' rule says 3 to 5, and the CRC
(CM-137-11-1b) 4 to 5: before the step-by-step wall losses, the model said 6.

**The sensor.** Each detected knock takes 1.5° from its cylinder, the advance returns at 1° per second once it is quiet, never more than
20° taken (assumed, orders of magnitude of production ECUs). On average: `dρ/dt = 1.5° × share of knocking cycles × combustions per second
per cylinder − 1°/s`. It settles around 2% of knocking cycles, at the limit. **A carburettor has no sensor**: it knocks. Gas work follows
the applied advance against the stock map's, through the same cycle (`KnockMap::torqueShare`), on the torque produced at each step; the
spec sheet takes the steady state. Fuel follows the air: retarding wastes fuel, it does not save it.

**What it gives**, with `revforge-render --out none --preset X [setting] --scenario wltc --fuel 1`:

| Setting | Peak torque | Peak power | 0-100 km/h | WLTC | Best point |
|---|---|---|---|---|---|
| `city_14` | 111.4 Nm | 56.6 kW | 13.34 s | 6.76 L/100 | 245 g/kWh |
| at 12.5:1 | 114.6 (+2.9%) | 58.5 (+3.4%) | 12.96 s | 6.61 (−2.2%) | 238 |
| on E85 | 119.0 (+6.8%) | 60.9 (+7.6%) | 12.47 s | 9.48 (+40%) | 356 |
| on methanol | 128.1 (+15%) | 66.0 (+17%) | 11.68 s | 13.88 (+105%) | 522 |
| `hot_hatch_turbo` | 357.0 Nm | 194.4 kW | 6.86 s | 8.90 L/100 | 240 g/kWh |
| on race fuel 102 | same | same | same | same | same |
| on E85 | 380.1 (+6.5%) | 208.1 (+7.0%) | 6.50 s | 12.49 (+40%) | 350 |
| at 10.5:1 | 355.2 (−0.5%) | 193.9 (−0.3%) | 6.85 s | 8.76 (−1.6%) | 235 |
| `carb_twin_cam` | 171.5 Nm | 89.5 kW | 8.65 s | 8.94 L/100 | 253 g/kWh |
| at 12:1 (knocks, no sensor) | 175.6 (+2.4%) | 91.8 (+2.6%) | 8.51 s | 8.78 (−1.8%) | 247 |
| `diesel_four` | 315.1 Nm | 113.5 kW | 12.94 s | 7.58 L/100 | 196 g/kWh |
| at 16:1 | 312.5 (−0.8%) | 112.5 | 13.02 s | 7.63 (+0.7%) | 198 |
| at 22:1 | 314.6 | 113.3 | 12.95 s | 7.59 | 196 |
| `twin_rotor_13` | 226.7 Nm | 167.3 kW | 7.13 s | 13.35 L/100 | 287 g/kWh |
| at 11:1 | 237.9 (+4.9%) | 176.7 (+5.6%) | 6.92 s | 12.88 (−3.5%) | 274 |

A higher ratio pays down low, where the sensor takes advance away (up to 7.4° on the city car at 13:1, flat out in fourth from 1800 rpm),
and gains up high. A better octane changes nothing while the map stays stock: it buys margin, which the ECU's advance offset can take.
E85 and methanol gain by their energy per kilogram of air and their colder charge, and cost 40% and 105% more litres, the ratio of their
energy per litre. These gains at equal advance are a little above what is usually read for E85 (3 to 5%, no source re-read): the share
evaporated into the air is assumed.

**The engine's coolant** (finishing work). At intake closing the charge takes heat from the port and the liner, at the coolant plus 40 K (`kWallOverCoolantK`). The map is tabulated at 90 °C and at 20 °C coolant (`KnockMap::at(rpm, charge, coolant)`), and the driving model reads the thermal network's coolant in it: the logarithm of the Livengood-Wu integral follows 1/T of the fresh gas, so the coolant almost linearly, and the linear reading stays within a tenth of a degree of the direct calculation at 55 °C. The stock map, set warm, does not move: a cold engine gains margin, an overheated one loses some. On the city car at 1500 rpm, full load, the limit is 29.5° at −20 °C coolant, 20.6° at 20 °C, 16.4° at 90 °C and 14.5° at 129 °C, for a stock map at 14.4°: about 0.5° per 10 K around 90 °C. The 1.4 at 13:1, flat out in fourth right after a cold start (coolant around 25 °C), has its sensor take 4.7° at most, against 7.1° warm. A stock engine has no computed map: above 94 °C (twin rotor) to 100 °C coolant depending on the engine, at full load, it would knock on a few cycles (known limit, "Engine temperatures").

### The sound of knock

When the end gas ignites by itself, pressure jumps and the chamber rings on its acoustic modes (Draper, 1938):

```
f_mn = α_mn · c / (π · bore)          α = 1.841 (1st circumferential), 3.054 (2nd), 3.832 (1st radial)
c = √(γ R T)                          burnt gas: γ = 1.25, R = 289.7 J/(kg·K), T from the cycle at 90% burnt (≈ 2580 K)
```

That is 6.59 kHz for an 86 mm bore, 6.75 kHz for 84 mm, 7.55 kHz for 75 mm. Against published measurements:

- the tuners' rule, 1800/(π × bore in mm) kHz, gives 6.66 kHz for 86 mm, within 1% of the model (HP Academy forums, seen quoted);
- Mittal (SAE 2018-01-1666) finds the first circumferential mode near 6 kHz on a current engine, Eng (SAE 2002-01-2859) between 5 and
  6 kHz (abstracts read);
- a 126 mm bore gas engine (Physics, 2021, excerpt seen quoted) shows bands at 4.3-5.4, 6.4-7.7, 8.9-9.6, 10.3-11.4 and 12.2-13.1 kHz:
  the model puts its first five modes at 4.50, 7.46, 9.36, 10.26 and 12.99 kHz, one in each (a test checks it).

On a rotary the chamber is a slab between two apexes: its first mode runs lengthwise, `c/(2L)`, L the chord (√3 times the generating
radius), 2.7 kHz on the 1.3 L twin-rotor; then across, then the second lengthwise.

Each combustion draws, from its own generator (`KnockSound`), its phasing within the cycle-to-cycle spread; if it passes the limit, the
chamber rings 15° after top dead centre. The oscillation's peak (MAPO) is 0.3 bar at the limit and grows by a factor e every 3° beyond,
10 bar at most (assumed; it is the shape tests show). It dies out in 1 ms (assumed), on three modes weighted 0.6, 0.25 and 0.15, and its
pitch falls while it rings: the gas expands, `f ∝ V^−(γ−1)/2`. The block radiates it into the engine bay (`Source::Bay`), with 100 dB of
attenuation from chamber to 1 m (order of magnitude of Priede's structural attenuation curves, assumed): 1 bar of oscillation gives 1 Pa
at 1 m, 94 dB. It does not go through the body, which does not radiate such highs.

Under the bonnet, the carburettors at 12:1 in fourth, flat out from 1900 rpm, knock 249 times in 16 s, two thirds of the combustions near
2000 rpm; the 5.5 to 8 kHz band rises 10 dB above the stock engine, then falls back around 3400 rpm, where it stops. A spectrogram in
3 ms windows shows short strokes at 6.7, 11 and 14 kHz, leaning downwards. **Listening is still to be done**:

```
./build/revforge-render --out knock.wav --preset carb_twin_cam --compression 12 --scenario turbo --seconds 20 --listener bay
./build/revforge-render --out stock.wav --preset carb_twin_cam --scenario turbo --seconds 20 --listener bay
./build/revforge-render --out sensor.wav --preset city_14 --compression 13 --scenario turbo --seconds 20 --listener cabin
./build/revforge-render --out diesel15.wav --preset diesel_four --compression 15 --scenario idle --seconds 10 --listener bay
```

### What it reads, and what it exposes

Read, at its reference value until the other topics are wired (`KnockMap::Inputs`): ambient air (293.15 K, 101,325 Pa), coolant
(363.15 K), intake closing (50° after bottom dead centre) and residual gas (4%), charge cooling by direct injection or water (0), the
advance map offset (0). The charge pressure and temperature of a boosted engine are the current model's at equilibrium
(`TurboSteady::coolerOutK`, added, and `chargePa`; `SuperchargerSteady`). Full-load mixture is the consumption model's (0.88 naturally
aspirated, 0.82 boosted).

Exposed: `fuelProperties`, `energyPerAirJPerKg`, `evaporationCoolingK` (with saturation), `compressionRatioOf`, `indicatedEfficiency`,
`compressionEfficiencyShare`, `fuelTorqueShare`, `douaudEyzatDelayS`, `endGasCycle`, `KnockPoint::mbtDeg`, `knockingShare`, `draperHz`,
`dieselIgnitionDelayDeg`; `KnockMap::at` gives, for a speed and a charge pressure, best torque, the **stock map** (`stockDeg`, to use as
the reference requested advance) and the knock limit; `DrivingModel` gives the applied advance, the limit, the advance taken away and the
share of knocking cycles (`rf_spark_advance`, `rf_knock_limit`, `rf_knock_retard`, `rf_knock_share`). The map is only built when combustion
is no longer stock (`knockMapOf`): once wired, air, coolant, cam or requested advance will need to trigger it too.

### What is assumed, and what is missing

- The single-zone cycle, its constants (heat to the gas, flame kernel, Wiebe duration, wall heating, residual gas) and the cycle-to-cycle
  spread are assumed, set to give pressures and advances of the order of real ones. Douaud and Eyzat fitted their law on reference fuels
  (isooctane and heptane): the research octane number stands in for the index, without the sensitivity (RON − MON) that favours alcohols
  on boosted engines, and the law is extrapolated above 100.
- Knock only costs torque through the advance taken away: no extra heat to the walls, no piston wear, no failure.
- The advance the sensor takes away neither heats the exhaust nor spools the turbo, as a real one would: the ECU topic will give exhaust
  temperature against advance.
- E85 and methanol burn no faster than petrol in the model, and their own efficiency is no better.
- The share of fuel evaporated into the air (0.15), the structural attenuation (100 dB), the oscillation's peak and duration are assumed:
  listening will decide.
- The gas view follows the compression ratio (its clearance volume), not the fuel nor knock; the 2D and 3D views do not change.
- A diesel does not refuse to start cold at too low a ratio: the setting stops at 14:1.

## The engine management

The engine management (`core/src/ecu.cpp`, `ecu.hpp`) has two parts. Its **map**, spark advance and mixture, is a set of pure functions read by the torque, the fuel figures, the turbine and the sound. What it **does at each step** of `DrivingModel`, the rev limiter, the launch control, the flat shift and the slip control, comes out through `EcuAction`, and reaches the sound through `EcuDrive`, with its own random generator. At the defaults none of this runs: the fingerprints and `check_wasm` are unchanged, and a test checks that a whole lap without any setting never sees the engine management act.

### The spark map

Torque against spark timing comes from a single model: the knock map's cycle, with its step-by-step wall losses (see "Best torque, and
what a deviation costs", in "Combustion"). It puts best torque (MBT) at the top of its work, half the burn 5 to 12° after top dead centre,
and costs 0.8 to 1.0% at 5°, 2.9 to 3.6% at 10°, 10 to 12% at 20°. Where the engine management has no map built (the launch control,
slip control and rev limiter steps, the fuel model's efficiency, the gas heat), `sparkTorqueShare` takes the published correlation that
this cycle matches, Ayala, Gerty and Heywood's (SAE 2006-01-0229): `T/T_MBT = 1 − 0.168·(√(1 + 0.004443·Δ²) − 1)`, Δ the offset from best
torque in crank degrees: 0.9% at 5°, 3.4% at 10°, 11% at 20°, quadratic near MBT and almost straight beyond. A test holds them to each
other (one point up to 15°, two at 25°). Before, a parabola `1 − (Δ/68°)²` (2.2% at 10°) gave the cost, and the cycle put its top 9°
earlier than the ECU's criterion: +6° gained 1.6%. At the defaults the requested advance stays the stock map, and nothing is computed. The
anti-lag keeps its parabola for its 40 and 55° of retard, beyond the measurements (25 to 30°) and beyond what the cycle can do (such a late
burn burns poorly, which it does not count).

On a four-stroke spark engine, the requested advance is the knock map's stock map, plus the offset. On a two-stroke or a diesel, which
have none, the spec sheet takes `demandedAdvanceDeg`, which starts from `ecuMbtAdvanceDeg`: the spark that puts half the burn about 8° after top dead centre. From spark to that half, 34° at 3000 rpm full throttle, × (N/3000)^0.25 (turbulence follows the piston: the duration in degrees grows little), × (1 + 0.6 (1 − fill)) at light load. That gives 26° at 3000 rpm full throttle, 32° at 6000, 31° at half load at 1500; published maps of naturally aspirated engines give 25 to 35° at full load. An assumed order of magnitude: only a two-stroke's or a diesel's spec sheet reads it.

The work the piston does not get goes into the gas, minus 20 % into the walls: `ΔQ_gas = η_i (1 − T/T_MBT) × 0.8` of the fuel energy, η_i = 0.405 (0.375 boosted), the efficiency of `ConsumptionModel`. On the advanced side that work goes into the walls, not the gas. **Limit:** near MBT the rise in exhaust temperature is probably underestimated, since the lower wall losses with retard are not counted (Heywood, ch. 12): +27 K for 10° of retard at full load, where a few tens are often quoted.

### The mixture

`--lambda` sets the full-load mixture, from 0.70 to what the ignition can light ("Lean burn and the prechamber"); 0 keeps the stock one, 0.88 (0.82 boosted), that of `ConsumptionModel`. Torque per kilogram of air follows the curve the carburettor already reads (`torqueOfRichness`, after Heywood, ch. 5): a flat top around λ 0.87, then −6.3 % at λ 1, −12.7 % at λ 1.1 and −3.4 % at λ 0.70 against λ 0.88. The mixture only leaves closed loop (λ 1) above 85 % fill, the fuel model's ramp: part-load torque does not change. A carburettor meters through its jets, a diesel always burns with excess air: the setting does nothing to them, and the site hides it.

Gas heating follows the adiabatic flame temperature of a hydrocarbon in air at 298 K (usual tables, order of magnitude): a peak around φ = 1.05, −2 % at λ 0.88, −6 % at 0.82, −14 % at 0.70. **Limit:** on a real engine, enrichment cools the exhaust more, partly because it allows more advance without knock: that part will belong to knock.

### What the map changes

Full-load torque (`fullLoadTorqueNm`, hence the curves, the spec sheet and the driving) is scaled outside friction: `(T + T_f) × share − T_f`. The fuel follows the air: for the same air, a shifted spark gets less from each gram, and the mixture sets the fuel needed per gram of air. On a four-stroke spark engine the offset goes through the knock map, after the air: the torque the driving model gives the fuel model already follows that air, and the efficiency of `ConsumptionModel` no longer counts it a second time (it did since the integration: 9.80 L/100 instead of 9.46 at −10°); the spec sheet finds the air back through the map's share. The turbine gets hotter or cooler gas (`TurboSpec::ecu`, the turbo staying the stock one), and the sound opens the valve on that much more pressure (`evoRatio`, the anti-lag's balance).

Measured on `hot_hatch_na` (2.0 L, 7300 rpm); fuel on a warm WLTC:

| | Stock | Advance −10° | −5° | +5° | λ 1.0 | λ 0.80 | λ 0.75 | λ 1.1 |
|---|---|---|---|---|---|---|---|---|
| Peak torque (Nm) | 194.1 | 187.1 | 192.3 | 192.3 | 179.7 | 194.0 | 191.3 | 165.5 |
| Peak power (kW) | 117.8 | 113.3 | 116.6 | 116.6 | 108.2 | 117.7 | 115.9 | 98.6 |
| g/kWh at peak power | 304 | 316 | 307 | 307 | 291 | 334 | 362 | 290 |
| Gas at the cylinder outlet, peak power | 863 °C | +27 K | +7 K | 0 | +20 K | −41 K | −69 K | −18 K |
| WLTC (L/100 km) | 9.07 | 9.46 | 9.17 | 9.18 | 9.05 | 9.07 | 9.07 | 9.03 |
| 0-100 km/h (s) | 8.72 | 8.90 | 8.78 | 8.76 | 9.14 | 8.72 | 8.80 | 9.60 |

On `hot_hatch_turbo`: λ 1 removes 6.9 % of torque (0-100 in 7.15 s instead of 6.86), 10° of retard 13% of peak torque (309 Nm instead of 357: its stock map, held back by knock, is already 26° from best torque, and the cost grows with the offset), and 5.4% fuel on the WLTC (9.38 L/100 km instead of 8.90).

λ 0.80 barely changes the torque, but costs 10 % more fuel at peak power; λ 1 saves 4 %, for 8 % less power. The WLTC rarely reaches full load: the mixture barely changes it there, the advance does.

### The rev limiter

- **Stock (`stock`), the behaviour from before this engine management, unchanged.** At the redline, combustion is cut, fuel and spark (a carburettor keeps metering), for at least 30 ms, and only comes back 2.6 to 5.4 % lower: 4 % × (0.65 + 0.7 u), u drawn from a congruential generator at each restart, so that no two bounces are alike. The throttle stays open: little pumping, no turbo dump. In the sound, the pulse pressure drops by 95 %, and everything that follows the flow drops with it (see "The rev limiter" above).
- **Soft (`soft`).** Over the last 3 % below the redline, the spark retards up to 15° (5 % torque); beyond, a growing share of the cylinders is cut, all of them at +2 %: an injection cut, firing by firing, in firing order (in the sound, an accumulator that skips the asked share). On a 2.0 L in neutral, flat out, it holds at +1.4 % without a single hard cut, with 40 % of the firings.
- **Ignition cut (`ignition_cut`).** The same bounce as stock, but only the spark is cut: the fuel is still injected. The cut cylinder's mixture reaches the manifold, where 45 % of it burns if the gas there is above 800 K, all of it at 1100 K: the anti-lag's cylinder-cut figures. On a turbo, that heat goes to the turbine; on a naturally aspirated engine, the gas at the cylinder outlet, tracked with the same wall inertia as the turbine's (0.35 s to heat, 0.9 s to cool), decides whether it ignites. In the sound, each opening of a cut cylinder has 45 % × ignition chance to bang, at the amplitude √(E/90 J) of an ordinary pop, E the energy that burns: about 760 J per cylinder on a 2.0 L at 7200 rpm, twice that of a cylinder cut by the anti-lag. Three blips to the limiter on a 2.0 L: 23 bangs against none, and 47 mL of fuel against 25 in 14 s. **Not done:** the on-screen gas shows this cut like the stock one, pulses that have not burnt, without the manifold flame.

A diesel has no spark: its ignition cut goes back to the stock fuel cut, and the soft limiter only cuts injection. The limiter speed goes through `limiterRpmFor`: the redline, or 2 % below valve float if it comes first (the "pushrods" topic, 0 until wired).

### The launch control

It arms flat out (90 %), car stopped, engine decoupled: clutch pedal down, or an automated gearbox that keeps the clutch open while the foot stays on the brake. It holds the chosen speed with the ignition cut (same bounce), with 25° of retard (assumed: the order of magnitude of tuned engine managements). The retard and the mixture burning in the manifold heat the turbine: at a standstill, boost builds. It lets go as soon as the car rolls (1 m/s) or the clutch has caught the engine: the clutch then closes from that speed, on all the torque. The spec sheet's 0-100 uses it: three seconds of brake and full throttle, timed from the brake release. `--scenario launch_control` makes the same start and prints its figures.

| Spec-sheet 0-100 km/h, timed from the brake release | Without | Launch control |
|---|---|---|
| `hot_hatch_turbo` (2.0 L turbo, all-wheel drive), at 4500 rpm | 6.86 s (today's tyre: 6.57) | 6.13 s (6.15; 6.21 with sport slip control) |
| 7.0 L naturally aspirated V8, rear drive, 1700 kg, at 3500 rpm | 6.18 s (today's tyre, foot to the floor: 6.95; 6.49 with sport slip control) | 6.03 s (6.74; 6.32) |

At a standstill, `hot_hatch_turbo` at 4500 rpm: 4406 rpm and 1.03 of the target boost at the brake release, the gas before the turbine up to 1129 °C (899 without launch control), 27 bangs in three seconds.

On the site, one button (or the L key) runs the whole sequence: held, it brakes the car to a standstill, takes first and puts the pedal to the floor against the brake; released, the car goes, flat out until the driver touches a pedal. An engine without launch control is given one, at 60 % of its maximum speed and at most 4000 rpm (`launchRpmFor`).

**Limit:** without launch control, the automated gearbox already lets the clutch slip against the brakes (at 2350 rpm on `hot_hatch_turbo`), which also spools the turbo: that forced start, unrealistic for a dry clutch, even gives 5.94 s from the release, against 6.10 with launch control. It is the behaviour from before, kept. Likewise, with the brake held, the driven wheels spin (the brake acts on the body): slip control cuts the engine there.

### The flat shift

On upshifts, foot above 80 %, on a synchro or dog box driven by the robot: the foot is no longer lifted. The engine management cuts the spark, the fuel still flowing, while the engine is above the next gear's speed: it holds it there during the shift. Throttle open, no vacuum: the blow-off valve stays shut, and the mixture burning in the manifold keeps the turbine spinning. On a sequential box, the stock cut also lets the fuel through. A dual-clutch or a torque converter already shift under load: nothing changes there. On `hot_hatch_turbo`, flat out: the lowest boost during the shifts stays at 0.99 to 1.02 of the target instead of dropping to 0.16 to 0.23; 150 km/h in 13.3 s instead of 13.8; 0-100 in 6.54 s instead of 6.86; one to four bangs per shift.

### The slip control

A proportional-integral control of the driven-wheel slip that `DrivingModel` already computes (m/s), towards the share of torque to remove: `u = kp e + ∫ ki e dt`, its gains placed on the driveline of the engaged gear ("The tyre, slip control and the start", below; before the finishing work, 0.1 and 1.0 tuned by trial). The integral does not grow in the direction where the command saturates (anti-windup): without that, once the wheels gripped again, it held the engine cut down to 550 rpm. Retard first, up to 25° (15.9 % torque, Ayala's correlation), then cut cylinders, at the injectors. On an electric car, the motor torque directly. It only acts with the wheels held by the engine, or at the start, when the robot only closes the clutch up to the announced torque: a slipping clutch only transmits its capacity, and cutting the spark would otherwise only stall the engine.

**The target, and what the tyre makes of it.** Since the finishing work, the tyre has a grip peak (Pacejka, at 12 % slip): the target is a slip ratio κ, the peak in sport, 90 % of the peak in full, and the gains are placed on the driveline of the engaged gear. See "The tyre, slip control and the start", below, which replaces what follows. The mean slip, once the clutch is closed, holds these targets within 25 % (tested).

| Spec-sheet 0-100 km/h | Off | Sport | Full |
|---|---|---|---|
| 7.0 L V8, rear drive, former tyre without a peak | 6.18 s | 6.20 s | 6.86 s |
| The same, foot to the floor, today's tyre | 6.95 s | 6.49 s | 6.61 s |
| `hot_hatch_turbo`, all-wheel drive | 6.57 s | 6.57 s | 6.57 s |

The integration's trial peaked tyre (`sin(1.4 atan(0.92 s))`, s in m/s) gave 6.38, 5.86 and 6.10 s. The all-wheel-drive 2.0 L turbo never slips up to its targets in an ordinary start.

### The sound, and what is left to listen to

Everything goes through `setEcu`: the pressure at the opening of the fired cylinders (retard, mixture), the skipped firings of the partial cut, and the bangs of a cylinder whose spark only is cut, through the `pops` path. Measured on blips (2.0 L): at the limiter, the 30-120 Hz band gains 2.6 dB with the ignition cut; the soft limiter erases the bounce's stripes on the spectrogram. At launch control, the bursts of cut show as a row of vertical bands, at a standstill. **Nothing has been listened to:** the chance to bang, the energy that burns and the 90 J reference come from the anti-lag, and only listening will tell whether these bangs sound like a real ignition cut. Commands: `revforge-render --out x.wav --cylinders 4 --cc 2000 --bore 86 --redline 7200 --exhaust sport --limiter ignition_cut --scenario blips`, `--preset hot_hatch_turbo --launch 4500 --scenario launch_control`, `--preset hot_hatch_turbo --flat-shift 1 --scenario launch --seconds 16`.

### What it reads, and what it exposes

| Quantity | Function | Value until wired |
|---|---|---|
| Read: advance removed by knock (combustion) | parameter `knockRetardDeg` | 0 |
| Read: valve float speed (pushrods) | `limiterRpmFor(redline, valveFloatRpm)` | 0: the redline |
| Read: coolant temperature (thermal) | `warmupRichness(coolantC)`, `demandedLambda(…, coolantC)` | 90 °C: no enrichment |
| Read: ambient air (atmosphere) | gas at the cylinder outlet, `kPortIntakeK` | 293 K |
| Exposed: requested advance (° BTDC) | `demandedAdvanceDeg(e, rpm, load, knock)`, `ecuMbtAdvanceDeg` | |
| Exposed: requested mixture | `demandedLambda(e, load, coolantC)`, `fullLoadLambdaOf` | |
| Exposed: torque and heat by advance and λ | `sparkTorqueShare`, `sparkExhaustGain`, `lambdaTorqueShare`, `lambdaHeatShare`, `ecuFullLoadShare` | |
| Exposed: what it does at each step | `DrivingModel::ecuAction()`, `ecuAdvanceDeg()`, `ecuLambda()` | |

Telemetry: `rf_ecu_advance`, `rf_ecu_lambda`, `rf_ecu_fired`, `rf_ecu_limiter`, `rf_ecu_launch`, `rf_ecu_flat`, `rf_ecu_traction` (warning lights and the readings table); spec sheet: `rf_ecu_full_share`, `rf_ecu_spark_deg`, `rf_ecu_exhaust_c`. `--trace` writes them as columns.

## Lean burn and the prechamber

Four settings (`core/src/lean_burn.cpp`, `lean_burn.hpp`), for any spark-ignition engine metered by a control unit: the prechamber (`prechamber`, `--prechamber none|passive|active`), the part-load λ (`leanLambda`, `--lean`), the fuel flow allowed (`fuelFlowKgH`, `--fuel-flow`, in kg/h) and the engine speed from which all of it is allowed (`fuelFlowRpm`, `--fuel-flow-rpm`). `fullLoadLambda` can now go beyond 1. By default nothing runs. A diesel, a carburettor and a two-stroke have neither lean burn nor a prechamber, and a rotary has no prechamber.

**What a lean mixture gains.** Diluted in more air, the gases burn cooler: they dissociate less and expand better. The efficiency comes from an isooctane fuel-air cycle computed at chemical equilibrium (`tools/lean_fits.py`, with Cantera): +6.6% at λ 1.4, +11.2% at λ 2, +12.8% at λ 2.3, at 12:1; a little more if the engine compresses less. But the same air carries less fuel, and the torque per gram of air falls as η/λ: −24% at λ 1.4. At part load the control unit therefore opens the throttle further to give the same torque (`airAtLoad`), and the engine pumps less. When air runs short, the mixture tightens, without a step, up to the full-load mixture (`MixtureMap::richness`).

**How far it goes.** The flame has to catch: λ 1.4 with a plug, 1.5 with a passive prechamber, 2.3 with a prechamber that has its own injector (`leanLimitLambda`). The last two figures come from *Energies* 16(3):1236, read; the plug's is set close to them.

**The burn duration** (`leanBurnDeg`) goes from 45 to 65° with a plug, and from 32 to 45° with a prechamber, whose jets light the whole chamber at once. **These four figures are assumed**: no published table was found. The work this costs or returns (`burnWorkShare`) is fitted on the cycle of the knock map, which receives the same duration and the same λ: a shorter burn leaves the end gas less time.

**The limited flow.** `fuelFlowLimitGps` follows the Formula 1 rule (2022 technical regulations, article 5.2.4, read): 100 kg/h above 10,500 rpm, 0.009·N + 5.5 below. For another flow the rule keeps its proportions. `FuelFlowCap` looks for the work that just fills this flow, speed by speed; the data sheet stops there, and on the road the throttle closes by as much (`flowShare_`). The consumption meter, which knows nothing of this limit, never reads more than 99.5 kg/h flat out, gear changes included.

Measured on `hot_hatch_na` (2.0 L), WLTC consumption, warm:

| | Torque | Power | WLTC | Mean λ |
|---|---|---|---|---|
| Stock | 194.1 Nm | 117.8 kW | 9.06 L/100 km | 1.01 |
| Lean burn with a plug, λ 1.4 | 194.1 | 117.8 | 8.20 (−9%) | 1.39 |
| Passive prechamber, no lean burn | 196.2 | 119.2 | 8.98 (−1%) | 1.02 |
| Passive prechamber, λ 1.5 | 196.2 | 119.2 | 7.91 (−13%) | 1.48 |
| Fuelled prechamber, λ 2.2 | 196.2 | 119.2 | 7.12 (−21%) | 1.98 |
| Fuelled prechamber, λ 2.2, 13:1 | 203.8 | 124.3 | 6.95 (−23%) | 2.00 |

**The knock sensor.** A direct-injection engine now has its own: only port injection had one, which was an oversight. A carburettor still has none.

**What is missing.** Nitrogen oxides, which λ 1.4 does not avoid and which rule this setting out with a three-way catalyst. The irregularity from one cycle to the next near the limit, in torque as in sound. The fuel taken by the prechamber's injector, and the heat its walls lose. Cold enrichment does not change: a lean engine starts and warms up like any other. In the sound, lean burn only acts through load and the pressure at exhaust opening.

## Fuel injection

`FuelSystem::Direct` (petrol direct injection), `DieselInjection` (mechanical pump, the reference, or common rail), `egr` and `particulateFilter`. `core/src/injection.cpp`, `core/src/particulate_filter.cpp`, `core/src/injector_sound.cpp`. At the defaults (port injection, mechanical pump, no recirculation, no filter), none of what follows runs: the 29 original fingerprints do not move. Everything is written as pure functions that take the coolant temperature, the fuel and the charge air as parameters, at their reference values until their own agents are wired in.

**Charge cooling.** Vaporising the fuel takes its latent heat: `ΔT = (m_f/m_a)·L_v / (c_p,air + (m_f/m_a)·c_p,vap)`, with `m_f/m_a = 1/(AFR·λ)`. For RON 95 petrol (L_v = 305 kJ/kg, Heywood, appendix D), 18.5 K at λ = 1, 20.8 K at λ = 0.88. The question is who pays for it. Port injection aims at the closed valve: most of the heat comes from the valve and the port (Anderson et al., SAE 962018), 20 % from the air (assumed). Direct injection sprays into the cylinder air: 70 % (assumed, about 30 % of the spray reaches the piston and the liner, Zhao, Lai and Harrington, 1999). The d² law says whether the droplets have time: Sauter diameter 13 µm at 200 bar (as p^−0.25), K = 5·10⁻⁸ m²/s, 170° between start of injection and intake closing. At any car engine speed, everything evaporates before the valve closes. Hence, at full load, 14.5 K less at intake closing (4.2 K with port injection), and 29 K at top dead centre for an effective compression of 9 (`chargeCooling`, for knock). Filling gains `T/(T − ΔT) − 1` on a charge at 323 K, i.e. 3.3 %: Anderson et al. measure 2 to 3 % against a production port-injected engine, Wyszynski et al. (SAE 2002-01-0839) 9 % on a single-cylinder engine. `fullLoadTorqueNm` applies it to the gas work, not to friction.

**The high-pressure pump.** A cam-driven piston pump: `T = Q_fuel·p_rail/(η·ω)`, η = 0.8 (assumed). The rail goes from 40 bar at idle to 200 bar at full load (a Bosch HDEV5 generation). 0.38 Nm at 4000 rpm on a 2 L: combustion pays it like friction, and the spec curve subtracts it.

**The tick.** Each injector strikes twice per injection: the armature on its stop when opening (60 % of the force, assumed), the needle on its seat when closing, pushed by its spring and the rail, with an amplitude in √(p/200 bar). Injection starts 60° after intake top dead centre; it lasts `m/(ρ·Cd·A·√(2Δp/ρ))`, with an injector of 15 cm³/s at 100 bar for a 500 cm³ cylinder: 0.4 ms at idle, 2.5 ms at full load and maximum revs. The pump clicks at each stroke of its cam (as many lobes as cylinders up to four, three on a six, four beyond), timed to finish 30° before injection. Impacts of 0.1 ms (noise, never twice the same) on two modes of the head, 6.3 and 9.8 kHz, and a 0.3 ms half-sine on two modes of the rail, 1.6 and 3.4 kHz: without this softer contact, the pump spilled into the injector band. The bands come from SAE 2011-01-0930: countermeasures on a direct-injection engine removed 3 dB above 5 kHz (suspended injectors) and 5.8 to 7.5 dB(A) around 1.6 kHz (pump). The levels are calibrated on that, against the block floor at idle, in the engine bay: +5.8 to +7.0 dB in the 1.6 kHz third-octave, +2.5 to +3.6 dB above 5 kHz, on three presets. It is an engine-bay source (`stem(Source::Bay)`), with its own generator, cut with the fuel on overrun and at the limiter. It keeps its place: behind the car, under 0.1 dB anywhere; at 3000 rpm in the bay, under 1.4 dB; the 8-16 kHz over 500-2000 Hz ratio moves by −0.9 to +1.5 dB at idle in the bay. LAeq in the bay at idle, `hot_hatch_na`: 64.2 dB(A) with port injection, 67.1 with direct.

**The port-injection film.** Aquino's x-τ model (SAE 810494), shared with the carburettor (`WallFilm`). The deposited share `X = 0.55·(1 − E(T_eq))`: 55 % of the spray hits the valve and the port (assumed), minus what flashes off the wall. `E` is the distillation curve of an EN 228 petrol (E70 33 %, E100 56 %, E150 88 %, mid summer grades), read at the temperature the wall would need at atmospheric pressure for the same evaporation: `1/T_eq = 1/T_wall + ln(p/p₀)/B`, B = L_v·M/R = 3668 K (Clausius-Clapeyron, M = 0.1 kg/mol). The wall is at coolant plus 15 K (assumed). The film leaves by evaporating, `τ_ev = 0.25 s·exp(B(1/T − 1/T_ref))·p/p₀`, or dragged by the air, `τ_air = 2 s·(50/v)^0.75`: `1/τ = 1/τ_ev + 1/τ_air`. Warm at full load, X = 0.22 and τ = 0.23 s; at 20 °C, X = 0.53 and τ = 1.3 s; under vacuum (0.3 bar), X falls to 0.05. The ECU compensates with the inverse model, `injected = (wanted − estimated_film/τ̂)/(1 − X̂)`, with X̂ and τ̂ from its 90 °C calibration. At 90 °C it is exact on tip-in; on lift-off it cuts everything but cannot remove what evaporates from the wall. When cold, the mixture goes lean on tip-in (under 0.85 of the wanted richness) and rich on lift-off (over 1.1); torque follows `torqueOfRichness`, the carburettor's. `DrivingModel` reads the coolant temperature through `setCoolantC`, 90 °C until the thermal agent provides it: at 90 °C the film does not run, and the model stays bit-exact. The carburettor gets the same cold correction (`coldFilmShare`), nothing at 90 °C. Direct injection has no film.

**Diesel.** `mechanical` is the original diesel, bit-exact. Combustion is computed point by point (`dieselBurn`). Ignition delay from Hardenberg and Hase (1979, Heywood eq. 10.37): `τ(°CA) = (0.36 + 0.22·S̄p)·exp[E_A(1/(R̃T) − 1/17190) + (21.2/(p − 12.4))^0.63]`, `E_A = 618,840/(CN + 25)`, at top dead centre of a polytropic compression (n = 1.35, ε = 18), EN 590 diesel (cetane 51). The mechanical pump delivers through its cam, the same volume per degree at any speed; its pressure follows, from 150 to 850 bar (assumed). What is injected during the delay burns at once, as a 0.8 ms triangle (Heywood: 5 to 10°). The common rail delivers through an orifice, from 250 to 1600 bar with load and speed; a 1.5 mg pilot (for 500 cm³, 1 to 2 mg published) burns 12° earlier, and the main injection arrives in its flame: only the physical delay of a breaking jet remains, `t = 28.65·ρ_l·d/√(ρ_a·Δp)` (Hiroyasu). The rest burns by diffusion (Wiebe, m = 1), over the injection plus a mixing time of 30°·√(800 bar/p), in degrees because swirl follows engine speed (Heywood: 40 to 60° at any speed). The pressure rise is `(γ − 1)·(dQ/dθ)/V` at each peak (pilot, premix, diffusion), where it falls around the combustion centroid, set at 8° after top dead centre. At idle on the stock 2 L: 5.2 bar/° with the pump, 2.5 bar/° with common rail (5 to 10 and 2 to 5 bar/° published), i.e. 6.4 dB less. The knock (`knockEnv`) and Anderton's diesel block law take this difference, drawn from 81 load and speed points at each engine change. LAeq at idle: 78.0 → 73.5 dB(A) in the bay (−4.5), 47.0 → 44.0 behind (−3.0); PSA claims 3 dB for the pilot, Denso 6.5 dB at idle for its 1800 bar rail. At full load, the faster diffusion gives 2 to 4 dB more than the pump: a model result, not verified. Efficiency follows the degree of constant volume, `η(θc) + ½·η''(θc)·σ²`, σ² the spread of the combustion. Full-load torque follows the smoke limit, `λ_min = 1 + c/√p`, with λ = 1.43 at 600 bar: the excess air of the original full load (8.5 bar BMEP plus 2 bar friction at 46 % indicated efficiency).

| `diesel_four`, 2 L turbo | Torque | Power | 0-100 | WLTC | Best BSFC | Idle, bay |
|---|---|---|---|---|---|---|
| Mechanical pump | 315.1 Nm | 113.5 kW | 12.94 s | 7.58 L | 196 g/kWh | 78.0 dB(A) |
| Common rail | 364.6 Nm | 124.1 kW | 12.08 s | 7.54 L | 189 g/kWh | 73.3 dB(A) |
| Recirculation | 315.1 Nm | 113.5 kW | 12.94 s | 7.55 L | 196 g/kWh | |
| Particulate filter | 313.4 Nm | 112.4 kW | 13.04 s | 7.62 L | 196 g/kWh | |

Common rail gives +29 % torque at 1000 rpm, +22 % at 1500, +9 % at 4000: Denso claims +35 % torque and +24 % power over its previous system, PSA went from 196 Nm (1.9 TD) to 250 Nm (2.0 HDi 110). At part load, the pilot burns early: 1.5 to 3.6 % more specific consumption, at equal timing. The model does not credit the timing the ECU optimises, the main source of the real gain.

**Recirculation.** A share of exhaust gas in the charge, with load and speed: up to 15 % on a petrol engine (cooled external EGR), between 30 and 55 % load, none at idle nor at full load; up to 30 % on a diesel at light load, none beyond 75 %; none above 85 % of maximum revs (assumed, within published ranges). On a petrol engine, laminar flame speed follows Metghalchi and Keck (1982), `S_L ∝ 1 − 2.06·x^0.77` (0.52 at 15 %), combustion lengthens as `S_L^−1/3` (×1.24), and combustion noise drops accordingly (−1.9 dB). The diluted flame is cooler by `x·ΔT_ad`: wall losses drop following Woschni (`h ∝ T^−0.53`, 22 % of the energy to the walls at part load), and for the same fresh air the manifold is fuller by `1/(1 − x)`: less pumping. Specific consumption at 2000 rpm and 2 bar: −2.7 % (2 to 5 % published); WLTC of the city car: 6.76 → 6.56 L (−3 %). On a diesel, only the missing oxygen (`1 − x/λ`) cools the flame and slows the diffusion: consumption barely moves (−0.3 %), noise drops by 0.4 to 0.7 dB. A rotary has none: it keeps its burnt gas from one chamber to the next.

**Particulate filter.** On a diesel or a petrol direct-injection engine. A monolith of 1.25 times the displacement, 15 cm long, 0.8 m² of walls per litre. Back-pressure follows Darcy in the wall (0.3 mm, k = 10⁻¹²) and in the soot cake (100 kg/m³, k = 3·10⁻¹⁴, Konstandopoulos et al.), plus the channel entry: 3.7 kPa clean, 16 kPa at mean soot, 26 kPa full, at full load and 4000 rpm (2 to 5 and 15 to 30 kPa published). The piston pays it, `Δp·V/4π`: −1.7 Nm and −1.1 kW at the peak; combustion does not see it. Soot follows an emission index that rises towards the smoke limit (0.4 to 6 g/kg); a diesel ECU requests regeneration at 7 g/L and stops it at 1 g/L. Post-injection burns in the oxidation catalyst and brings the gas to 620 °C: `ṁ_fuel = ṁ_gas·c_p·ΔT/(LHV·0.95)`; soot burns per Arrhenius (150 kJ/mol). At 2000 rpm and 35 % load, a regeneration lasts 4 min 43 s and costs 190 g of diesel; that point fills the filter in about ten hours: around 0.5 % average extra fuel (1 to 3 % published). This fuel goes through `extraFuelGps`, like the anti-lag's: consumption reads it, nothing comes back. A petrol filter regenerates on its own, during fuel cut on a hot filter. The filter starts halfway between two regenerations, its average: a regeneration does not show in an ordinary trip. In the line, it sits after the catalyst: its channels lose by viscosity and conduction (Kirchhoff, 0.0675 Np/m/√Hz at 0.55 mm radius), and its walls are a series resistance, 0.20 ρc/S at mean soot. −2.9 dB from 100 to 500 Hz, −4.9 from 500 to 2000, −5.7 from 2 to 8 kHz. The original diesel already has 6 dB less at the exhaust (`kDieselFilter`), attributed to "a turbine and a filter": with this setting, part of it may be counted twice. To be settled by listening and integration; the default does not change.

**What I read, what I expose.** I read the coolant temperature (`setCoolantC`, `PortFilmInput::coolantC`, `CarburetorInput::coolantC`, 90 °C by default), the fuel (`InjectedFuel`, `DieselFuel`, RON 95 and EN 590 by default), the intake air (`intakeAirK`) and the charge pressure (`DieselPoint::intakeBar`). I expose `chargeCooling` (cooling at intake closing and at top dead centre, for knock), `vaporizationDropK`, `directFillGain`, `dieselBurn` (delay, premix, pressure rise, efficiency), `smokeLimitLambda`, `egrRate`, `egrEfficiencyShare`, `exhaustStateOf` (gas flow, temperature and richness) and `ParticulateFilter` (soot, back-pressure, regeneration).

**Simplifications and limits.** No stratified direct injection nor split injection; no cold film on the piston of a direct-injection engine; no NOx, no soot on screen, no oil diluted by post-injection. The common rail has neither multiple pilots nor rail-pressure control; its injectors' tick is not simulated, its knock covers it. The mechanical pump does not distinguish in-line, distributor or unit injector. The filter does not change the pressure at the turbine outlet. The on-screen gas and views show neither injector, nor filter, nor recirculation. Sources are cited from memory: Heywood (1988, chapters 7, 9 and 10), Zhao, Lai and Harrington (*Prog. Energy Combust. Sci.*, 1999), Anderson et al. (SAE 962018), Wyszynski et al. (SAE 2002-01-0839), Aquino (SAE 810494), Hardenberg and Hase (SAE 790493), Hiroyasu and Arai (1990), Metghalchi and Keck (*Combust. Flame*, 1982), Konstandopoulos et al. (SAE 2000-01-1016), SAE 2011-01-0930; the PSA and Denso figures come from their communication. To be cross-checked before citing them elsewhere. Listening remains to be done.

## The cam

The cam profile, variable valve timing and what they do to the filling, the idle and the sound: `core/src/cam.cpp`, copied for the drawing and the on-screen gas in `web/src/lib/cam.ts`. The stock cam goes through none of these calculations (`camIsStock`): the 29 fingerprints did not move. A rotary and a two-stroke have no cam, and its settings are ignored there.

**The lift law.** L(θ) = Lmax · g(x), with x = (θ − centreline)/half seat-to-seat duration and g(x) = (1 − x²)²(1 − x⁴) = 1 − 2x² + 2x⁶ − x⁸. It is the 3-4-5-6 polynomial of a single-dwell cam, (1 − x²)³ (Norton, *Cam Design and Manufacturing Handbook*, from memory), filled out by (1 + x²): lift, velocity and acceleration are zero at the seat, hence continuous with the base circle. This filling gives a duration at 1.27 mm over duration at 0.15 mm of 0.84 to 0.86, like American catalogues (0.83 to 0.84, from memory), and a nose deceleration of 64 % of the peak opening acceleration. g″(0) = −4, hence the nose deceleration `camNoseDecelerationMs2` = 4·L·ω²/half-duration², with the square of the speed: 313 g at 7000 rpm on the stock cam of a 2 L. A 0.25 mm lash (assumed) is taken up before the valve leaves its seat.

**The profile.** The settings read like a European cam card, at 1 mm of lift: duration, valve lift, lobe separation. The intake centreline is the lobe separation after top dead centre (cam ground "straight up"), the exhaust as much before. The stock cam, 240° at 1 mm, 110° of lobe separation, lift 0.12 times the bore (that of `valvetrain.cpp`), opens the exhaust at 130°, closes it at 370°, opens the intake at 350° and closes it at 590°: exactly the sound's `kEvo`…, which keep their value. Seat to seat, it lasts 308°. A lift too small for a duration too long cannot hold: the lobe, seat to seat, is capped at 420° so that it never covers firing top dead centre, and the 1 mm duration is read from what remains (260° at most with 5 mm of lift). Below the 0.25 mm lash, the valve does not leave its seat.

**The filling, calculated.** A zero-dimensional cylinder (mass, energy, burnt share), over three cycles, in half-degree steps below 3000 rpm and one-degree steps above:

- the valves as compressible orifices, effective area Cd·(1/A_curtain² + 1/A_throat²)^(−1/2), Cd = 0.7, curtain π·d·L, throat 0.636·d², the diameters of `valveTrainOf`;
- the intake: a cast port of 0.15 times the unit displacement, then an air column of the throats' area, with inertia, ρ·L·du/dt = p_plenum − p_port − ½ρK·u|u| − ζρc·u, K = 1 and ζ = 0.15 (assumed); what flows back against the valve stays there as a slug and returns first;
- the exhaust: 0.3 times the unit displacement, then a 0.62 m primary, ζ = 0.25, against a back pressure of 8 kPa at rated speed, with the square of the speed (assumed, stock line);
- combustion, all at once at top dead centre: 0.75 × 2.9 MJ per kg of trapped air, i.e. 5 bar at exhaust opening, as in `tools/valve_filling.py`.

The runner is tuned for the stock cam: its length comes from the Helmholtz resonance with the cylinder at mid-stroke, f = c/2π·√(A/(L·V)), placed at 2.5 times the rotation frequency at the base model's torque peak (Engelman, from memory: 2 to 3). Nothing in it is adjusted to the cam. The cycle's work, ∮p·dV, gives the net indicated mean pressure, which counts the trapped air, the expansion lost by an early opening and the pumping. `breathing` receives its ratio to the stock cam, friction kept apart, as for the carburettor: ((bmep + fmep)·r − fmep)/bmep. Fourteen speeds, from 600 rpm to 1.25 times the redline, each starting from the state the previous one left; an engine costs 10 to 80 ms natively, 40 to 130 ms in WebAssembly (measured on a loaded machine), and four are kept in memory. The turbo, the supercharger and the gearbox stay those of the stock cam, as for the filter.

**Intake closing places the best filling.** Closed late, the valve lets back out what came in when the piston rises slowly, and keeps what the column still pushes when it rises fast. **The effective compression** is read at the same point: ε_eff = 1 + (ε − 1)·V(IVC)/V_d, with a rod of 3.2 crank radii: 9.25 on the stock cam at 10.5, 8.3 on a race cam (closing 66° after bottom dead centre). **The overlap** lets burnt gas back in, at idle above all.

| 2 L, 86 × 86, 6800 rpm, 1200 kg compact | Peak torque | Power | 0 to 100 km/h | WLTC (`hot_hatch_na`) | Idle: manifold, residuals, COV |
|---|---|---|---|---|---|
| Stock, 240°/10.3 mm/110° | 173.4 Nm at 4100 | 96.8 kW at 6250 | 9.53 s | 9.06 L | 38.9 kPa, 15 %, 3.0 % |
| Fast road, 265°/11/110° | 162.8 Nm at 4850 | 95.5 kW at 6550 | 10.10 s | 9.19 L | 44.5 kPa, 21 %, 5.2 % |
| Race, 280°/12/106° | 150.8 Nm at 4850 | 91.7 kW at 6800 | 10.60 s | 9.25 L | 49.4 kPa, 31 %, 20 % |
| Stock, limiter at 8000 | 193.1 Nm at 4800 | 126.7 kW at 7350 | 8.14 s | | |
| Race, limiter at 8000 | 172.1 Nm at 5650 | 129.3 kW at 8000 | 9.05 s | | |
| Phaser | 183.0 Nm at 3650 | 97.2 kW at 6300 | 9.37 s | 9.03 L | as stock |
| Two profiles, switch at 5200 | 184.0 Nm at 3600 | 96.8 kW at 6800 | 9.52 s | 9.00 L | 34.7 kPa, 14 %, 2.7 % |
| Phaser and two profiles | 190.1 Nm at 3600 | 97.3 kW at 6800 | 9.47 s | 8.99 L | 34.7 kPa, 14 %, 2.7 % |

A race cam gives nothing without revs: at 6800 rpm it loses 13 % of torque and 5 % of power; with a limiter at 8000, it gains 2 % of power and moves the torque peak by 850 rpm. That is the known direction (a "fast road" cam moves the peak by 500 to 1000 rpm and costs low-end, according to tuners' catalogues, from memory), without having been fitted to it. **No published curves of one engine, stock cam against race cam, could be cross-checked**: the figures above are those of the calculation.

**Residual gas and idle.** The residual gas fraction comes from the correlation of Fox, Cheng and Heywood (SAE 931025, from memory): x = 1.266·(OF/N)·(p_i/p_e)^−0.87·√|p_e − p_i| + 0.632·(φ/ε)·(p_i/p_e)^−0.74, pressures in kPa, with the overlap factor OF = (1.45/B)(107 + 7.8Δθ + Δθ²)(L·ΣD/B²), in mm and degrees at 1 mm, ΣD the sum of the intake valve diameters (an assumed reading for four valves). The idle pressure is solved: the calculated cycle, at half its heat (the spark is retarded to keep a torque reserve, assumed), must supply the engine's friction and 0.3 bar of accessories. The stock cam holds 39 kPa, i.e. 18 inHg of vacuum (17 to 21 in the workshop, from memory); the race cam 49 kPa, 15 inHg, where workshops quote 8 to 12 inHg for the wildest cams: **the direction is right, the gap smaller than in reality**.

**Combustion spread.** Burnt gas slows the laminar flame: S_L = S_L0·(1 − 2.06·x^0.77) (Metghalchi and Keck, 1982). The spread of the indicated mean pressure follows its inverse: COV = 1.04 %·(S_L0/S_L)^1.62. Both constants are set on two orders of magnitude, 3 % at a stock idle and 10 % (the driveability limit) near 27 % burnt gas (Heywood, chapter 9, from memory); beyond, misfires. A diesel ignites by itself: none of this applies to it.

**The sound.** The cam changes the timing of the puffs (the sound's `evo`…, the stock ones as long as the cam is), the area it uncovers in its first 60 degrees (`ExhaustGas::setTiming`; the pulse's duration comes out of it, through the computation of "The exhaust pulse"), and the pressure at opening, read from the calculated cycle speed by speed. The idle lopes: at each firing, the pressure is drawn from a normal law (sum of three uniform draws) with the spread the cam adds to the stock one, √(COV² − COV₀²), the residuals taken at the current filling; below 5 % of the expected pressure, it is a misfire. A weaker firing kicks the crankshaft less, in the order of its idle jolt, and the governor erases it in 0.25 s: the speed wanders. All of it draws from its own generator, and shifts no draw of the rest. Rendered at standstill, `hot_hatch_na` at idle: puff crests spread by 25 % on the stock cam (the sound's own spread, not a measurement), and by as much on 265°/11 mm and 280°/12/106°: nothing more. On 300°/13/104°, a cam nobody would leave idling at 775 rpm, it reaches 55 %: one firing in two or three is missing, and the speed wanders by ± 6 ms per interval instead of ± 2.7.

**Variable valve timing.** The intake phaser has ± 20 crank degrees around the base timing (40° in all, of the order of a VVT-i, from memory). Its best full-load timing comes from the same cycle: three timings, then the top of the parabola through them. It advances the intake low down (+ 16 to + 20° below 4000 rpm) and retards it up high (− 9° at 7000, − 18° at 8000). Off throttle and at idle, it stays against the retard stop, the least overlap possible; it turns at 150°/s (assumed). A two-step cam brackets the chosen profile: 25° and 15 % of lift less for the mild one, as much more for the wild one (assumed, of the order of a VTEC). The switch happens where their torque curves cross, calculated, with ± 2 % of hysteresis, and only above 60 % filling (assumed). The data-sheet torque is the better of the two; within the hysteresis band they differ by less than 1 %, and the driving model does not count it. At the switch, each cylinder locks its rocker at its next intake closing, back on the base circle: a 4.5 kHz tick, with half the energy of the seat's (a 5 g pin at 1 m/s against a 40 g valve at 0.5 m/s, assumed), from its own generator.

**Closing the intake on its own: the Atkinson and Miller cycles** (`intakeClosingDeg`, `--intake-closing`, −110 to +80°). The stock cam has the same duration on both sides: lengthening it to close the intake later also opened the exhaust earlier, and lost in expansion what it gained in compression. This setting only touches the intake (`shiftedIntakeClosing`). There is no "Atkinson engine" in the model: the name is read from the setting, and one button on the site sets the closing, the compression ratio and the boost that make it (`web/src/lib/cycles.ts`).

- **Later, fixed cam:** the opening does not move, the cam holds the valve open longer. **Later, with a phaser:** the cam turns by that much, so the intake also opens later and the overlap goes negative (the EPA reads −35 to −10° on real ones, except at full load). That late timing becomes the retard stop, and the travel runs to 20° beyond the stock cam; five timings are computed there instead of three. **Earlier:** a shorter cam, which lifts less, in the ratio of the durations. Lift velocity is what bounds a lobe on a tappet; the springs are assumed sized for that cam, and valve float does not see it.
- **The Atkinson ratio** is the effective expansion over the effective compression, at 1 mm of lift (`atkinsonRatio`, the EPA's definition): 1.0 on the stock cam, 1.54 at +45°, 1.97 at +60°.
- **Consumption** now sees what each gram of air gives: the mean pressure of the computed cycle over its filling, against the stock cam, multiplies the efficiency. The throttle only chokes what the cam lets in. With a phaser, the engine control unit takes at each load the most frugal timing among those that let enough air in (`ConsumptionModel::chooseCam`), and `DrivingModel` moves the vane there: that is the timing the sound hears. At idle and off throttle, this gives back the retard stop, or nearly.
- **Knock** starts from that closing, at the phaser's full-load timing if there is one.

| The same 1.8 L (80.5 mm, 6400 rpm) | Peak torque | Effective compression, expansion | Best point | 2000 rpm, 4 bar |
|---|---|---|---|---|
| Otto, 10:1 | 148.6 Nm | 8.8 and 8.8 | 247 g/kWh | 314 g/kWh |
| Otto, 13:1 | 155.8 Nm | 11.4 and 11.4 | 236 g/kWh | 304 g/kWh |
| Atkinson, 13:1, +45°, fixed cam | 121.3 Nm | 7.4 and 11.4 | 267 g/kWh | 300 g/kWh |
| Atkinson, 13:1, +60°, phaser | 164.4 Nm | 5.8 and 11.4 | 231 g/kWh | 302 g/kWh |

**Against published engines, with nothing tuned.** Toyota built this 1.8 L in both cycles: 173 Nm at 10:1 as an Otto, 142 Nm at 13:1 as an Atkinson, that is 0.82; the model gives 0.82 here, 0.81 in the test (81 mm bore). One engine taken from 10.5 to 13:1 with late closing falls from 250 to 234.5 g/kWh at its best point, −6.2 % (SAE 2016-01-0680, abstract); the model, from 245 to 232, −5.6 %. The EPA measures on a 2.5 L at 13:1 an effective compression of 7:1 at part load and over 11:1 at full load (SAE 2019-01-0249): 7.4 and 11.4 here, at +45°. **The absolute level is higher than the best ones:** that 2.5 L reaches 39.8 % efficiency, the model 36.3 %; its friction is that of an ordinary engine, and it has neither cooled recirculation nor combustion sped up by strong tumble.

**What the cycle alone brings is small.** At equal compression, late closing gains 1 to 1.5 % at medium load: the throttle chokes less, but it still chokes. The rest comes from the higher ratio it allows. On `hot_hatch_na`, the WLTC cycle goes from 9.06 to 8.81 L with 13:1, and to 8.77 with 13:1, +60° and a phaser; with a fixed cam at +45°, only to 8.96, because the engine, weaker, spends more time at full load and enriches there. A hybrid escapes this with its electric motor, which is not modelled.

**Miller: both schools.** A 1.5 L turbo at 10.5:1 and 0.9 bar, then at 12.5:1 and 1.3 bar. The knock margin is read at 2500 rpm, full load:

| | Torque at 1500, 3500 and 5500 rpm | Power | Margin | Best point |
|---|---|---|---|---|
| Otto, 10.5:1, 0.9 bar | 193, 220, 188 Nm | 108 kW | +1.2° | 238.5 g/kWh |
| 12.5:1, 1.3 bar, stock cam | 238, 272, 232 Nm | 134 kW | −4.7° | 228.5 g/kWh |
| 12.5:1, 1.3 bar, closing +30° | 101, 220, 215 Nm | 129 kW | +7.4° | 234.5 g/kWh |
| 12.5:1, 1.3 bar, closing −100° | 224, 166, 71 Nm | 62 kW | +1.9° | 228.9 g/kWh |

Closing late pushes air back out and leaves an engine weak at the bottom; closing very early keeps the bottom and chokes the top. The second is the choice of Volkswagen's 1.5 TSI evo (12.5:1, 96 kW), and **the model loses too much power there**: its stock cam is long for a small turbo, and its phaser only has 20° to reopen the top. A closing advanced by 50 to 70° is not a Miller cycle: it closes near bottom dead centre, fills better at low revs and knocks more.

**What the cam exposes to other topics**, as pure functions of `cam.hpp`: `intakeClosingAbdcDeg`, `effectiveCompressionRatio`, `valveOverlapDeg`, `overlapFactor` and `residualGasFraction` (which take the pressures as parameters), `combustionCov`, `camDurationAtLiftDeg`, `camProfileOf` (effective lift and duration), `camNoseDecelerationMs2`. It reads the valve float speed as a parameter of `camSwitchRpm`: a second profile that would only help beyond it does not switch. It also reads `compressionRatio`.

**The day's air** (finishing work). The cycle breathes the day's air (ambient air): pressure and temperature in the plenum, the speed of sound in the runner's damping, and a line loss that follows ρv², hence the pressure the gas exhausts into. The runner, tuned in reference air, keeps its length. Altitude alone changes every pressure together, and a compressible flow at the same temperature does not depend on it: on the two-step 2 L, the switch stays at 5178 rpm at 3000 m. Heat moves the tuning like the speed of sound, as √T, and the switch a little more: 4963 rpm at −20 °C, 5555 at 45 °C (√T would give −7% and +4%; the crossing of two curves moves more or less than each of them). In reference air nothing changes, bit for bit.

**What is not modelled.** The primary is not tuned to the cam: scavenging by the exhaust wave stays that of a damped pipe. The cycle has a single γ and no heat transfer. Consumption reads the work drawn from the air at each profile's best timing, without the extra residual gas a race cam keeps at part load. The on-screen gas and the drawing follow the base profile, without the phaser or the switch live, and the gas does not follow the lift. Valve float has no consequence here: it belongs to the pushrods topic. **Nothing has been listened to**: to do, `revforge-render --out idle.wav --preset hot_hatch_na --scenario idle --seconds 8 --cam-duration 300 --cam-lift 13 --lsa 104`, the same without the cam options, and `--vvt two_step --scenario launch --listener bay` for the switch.

## Pushrods and valve float

`Camshaft::Ohv` no longer passes for a single cam: one camshaft in the block for the whole engine, hydraulic lifters, pushrods, 1.6 rocker arms and two valves in line under a wedge head. Valve float applies to every valvetrain. Everything lives in `core/src/valve_float.cpp` (pure functions) and `core/src/valvetrain_sound.cpp` (the two noises, each with its own generator). `revforge-render --valves 1` prints the valvetrain of a setting.

**The parts, seen from the valve.** The spring sees the equivalent mass m = m_valve + m_retainer + m_spring/3 + m_bucket + I_rocker/L² + (m_lifter + m_pushrod)/R², R being the rocker ratio: what sits on the cam side moves R times slower. A valve weighs like a solid head 6.5 mm thick (44 g at 33 mm, 103 g at 50.8 mm, the order of real valves, from memory); retainer 18 %, spring 90 % (a third moves), bucket 70 %, single-cam rocker 80 %, stamped rocker 60 %, lifter 85 % of the valve (assumed from common parts). An arm pivoting between its ends gives I/L² = m (R² − R + 1)/(3R²). The pushrod is 2.1 strokes long (183 mm on a small block, 188 on an LS), a tube 0.155 times the head (6 mm at least) bored to 60 %. Stiffnesses add in series, seen from the valve: stem E·A/L, cam and bucket 30 kN/mm, rocker arm 12 kN/mm, the lifter's oil column 40 kN/mm and the pushrod E·A/L, these last two multiplied by R² (assumed orders of magnitude). Hence f_n = √(k/m)/2π:

| 2 L, 86 × 86 | Moving mass | Natural frequency | Spring seated, open |
|---|---:|---:|---:|
| Twin cam | 94 g | 2.2 kHz | 231 N, 579 N |
| Single cam | 117 g | 1.15 kHz | 287 N, 717 N |
| Pushrods | 147 g | 800 Hz | 361 N, 903 N |
| LS1, 99 × 92, 6000 rpm | 203 g | 716 Hz | 489 N, 1222 N (110 and 275 lb) |
| Small block 350, 101.6 × 88.4, 5500 rpm | 215 g | 708 Hz | 445 N, 1113 N (100 and 250 lb) |

Published springs (from memory): 80 and 200 lb on a stock small block, 76 to 85 and 220 to 240 lb on an LS1, 105 and 280 lb on an LS6. The model sits 20 to 25 % above the small block, between the two LS. Published natural frequencies are 2 to 3 kHz for direct acting and 500 to 900 Hz for pushrods.

**Nose deceleration.** The lift law accelerates as a half sine on each flank, then decelerates as a half sine over the middle 60 % of the event (assumed: a road cam decelerates over half to two thirds of its event, less hard than it accelerates). Lift is L = v_max·T·s with s = (1 − f)/4 + f/π, f = 0.6, and the nose deceleration a = π·v_max/(f·T), so a = π·L·ω²/(f·s·D²) ≈ 18·L·ω²/D², D being the duration in crank radians. It follows the square of engine speed. The stock cam lifts 0.12 bore (`valvetrain.cpp`) over 240° (the sound, `kEvo` to `kEvc`): 613 g at the nose at 7200 rpm on an 86 mm bore, the order of road cams.

**The stock spring.** The maker sizes it kinematically for the stock cam: at full lift, F = 1.25·m·a(redline), and the seated force is 2.5 times less (80 and 200 lb, 105 and 280 lb). The valvetrain's compliance is not in it: that is what separates the valvetrains. A higher redline means a stronger spring: the preset describes the engine as its maker revved it.

**Valve float speed.** The valve leaves the cam when inertia, amplified by the valvetrain, exceeds the spring at the nose. To first order, the deceleration seen by the valve is a/(1 − (f_d/f_n)²), f_d = 1/(2·f·T) being the frequency of the deceleration half sine. Hence m·α·N²/(1 − β·N²) = F, so N² = F/(m·α + β·F), with a = α·N² and (f_d/f_n)² = β·N². With the stock spring, N_f = N_r·√(1.25/(1 + 1.25·β·N_r²)): the maker's margin, minus what the valvetrain takes from it. `valveFloatRpm(const EngineConfig&)` gives it; the rev limiter and the cam will read it.

| Preset, stock springs | Redline | Valve float | Margin |
|---|---:|---:|---:|
| `city_14` | 6200 | 6921 | +11.6 % |
| `four_cyl_sport` | 7200 | 8027 | +11.5 % |
| `three_cyl_turbo` | 6000 | 6698 | +11.6 % |
| `hot_hatch_turbo` | 6500 | 7252 | +11.6 % |
| `hot_hatch_na` | 7300 | 8140 | +11.5 % |
| `five_cyl_turbo` | 7000 | 7807 | +11.5 % |
| `inline_six` | 8000 | 8913 | +11.4 % |
| `v6_gt` | 6500 | 7251 | +11.5 % |
| `flat_six` | 7800 | 8682 | +11.3 % |
| `boxer_four_turbo` | 6800 | 7578 | +11.4 % |
| `v8_cross_plane` | 6000 | 6692 | +11.5 % |
| `v10_open` | 8500 | 9467 | +11.4 % |
| `v12` | 8900 | 9901 | +11.2 % |
| `diesel_four` | 4500 | 5026 | +11.7 % |
| `retro_coupe` (single cam) | 6400 | 7099 | +10.9 % |
| `v8_supercharged` | 6400 | 7133 | +11.5 % |
| `carb_twin_cam` | 6400 | 7140 | +11.6 % |
| `twin_rotor_13`, `electric` | — | no valves | — |

All stay 11 to 12 % above their redline, where the limiter cuts: nothing changes by default, and the 29 fingerprints held. That is the order of known float speeds, 5 to 15 % above the limiter; the LS1 comes out at 6584 rpm for 6000, its stock springs being quoted good to about 6300 to 6500. On pushrods, the valvetrain takes one or two more points of the margin (+7.9 to +10.9 % on the same engines): they can rev high, but with much stronger springs, which rub.

A sharper cam on its stock springs lowers valve float: on `hot_hatch_na`, 12.5 mm of lift over 200° bring it down to 6490 rpm, below the redline; stiff springs raise it back to 7394. The adjustable cam reads these figures through `camLobeOf` (`camLiftMm`, `camDurationDeg`, 0 for stock); the spring stays the one sized for the stock cam.

**Stiff springs.** 30 % more force, seated as open (24 to 50 % on common aftermarket springs): valve float rises by about √1.3, 13 to 14 %. Cam follower friction follows the load, so 30 % more of it: +0.03 bar at 6000 rpm on a 2 L with an 86 mm stroke, 1 to 4 % of total friction, more at idle where the cam weighs most. Like the rest of the valvetrain friction, it is taken from brake torque in `breathing` (against 12 bar of indicated mean pressure, like `sohcBreathingRatio`) and added to `frictionTorqueNm`, which driving and fuel read.

**Beyond valve float.** The force needed exceeds the spring by a ratio ρ = (N/N_f)²·(1 − β·N_f²)/(1 − β·N²). The valve now decelerates at only 1/ρ of what the cam asks: it stays in the air ρ times longer, and the intake closes late by Δθ = f·D·(ρ − 1), capped by the closing flank ((1 − f)·D/2, 48° stock). The piston rises meanwhile and pushes the charge back: the cylinder keeps V(closing + Δθ)/V(closing), with a rod of 1.6 strokes and the stock compression ratio. The valve lands at v_flank·(1 − 1/ρ), v_flank = L·ω/(s·D), instead of the closing ramp speed (0.013 mm per degree, assumed), and bounces: each bounce keeps e = 0.5 of the speed (assumed) and lasts 2·e·m·v/F₀. Bouncing is chaotic: each cycle keeps its charge within ± the mean loss. On `hot_hatch_na`, 10 % beyond: 30° late, 79 % of the charge kept, landing at 1.3 m/s for 0.7 m/s on the ramp. The torque curve dives (`valveFloatShare`, exactly 1 below), and the sound follows.

**Pushrod friction and inertia.** Twin-cam follower friction follows Patton, Nitschke and Heywood (C = 133, see "The single cam"); the single cam has 50 % more. Since the spring is sized on the moving mass, and the cam sees it multiplied by the ratio, pushrods have (m·R)_pushrods/(m·R)_single cam times the single cam's: 2.2 times the twin cam on the 2 L, 0.144 bar at the redline against 0.067 and 0.100. That is 3 to 10 % of total friction, most at idle. One camshaft in the block for the whole engine instead of two per bank: −0.1 to −0.3 % inertia. Lifters and pushrods reciprocate: their energy, referred to the crank, weighs less than 10⁻⁵ kg·m², neglected.

**Pushrod breathing.** Two valves in line along the crankshaft are bounded by the same edge and the same bridge as two valves across the bore: the same section as the single cam, so the same high-rpm drop, the same lower tuning, the same longer blowdown. What really sets a pushrod head apart is not modelled: ports pinched by the pushrods, the wall shrouding in-line valves, the hemispherical head of a Hemi.

| Engine | Valvetrain | Peak torque | Peak power | 0–100 km/h | WLTC | Valve float |
|---|---|---|---|---|---|---|
| 2 L, 86 × 86, 6500 rpm, 1200 kg compact | twin | 168.5 Nm at 3900 | 89.9 kW at 5950 | 9.95 s | 8.40 L | 7251 |
| | single | 166.9 Nm at 3050 | 79.7 kW at 5700 | 10.38 s | 8.48 L | 7205 |
| | pushrods | 166.2 Nm at 3050 | 79.5 kW at 5700 | 10.40 s | 8.58 L | 7140 |
| | pushrods, stiff springs | 165.6 Nm at 3100 | 79.2 kW at 5700 | 10.44 s | 8.69 L | 8099 |
| `hot_hatch_na` | twin | 194.1 Nm at 4500 | 117.8 kW at 6750 | 8.72 s | 9.07 L | 8140 |
| | pushrods | 188.2 Nm at 3400 | 95.8 kW at 6100 | 9.44 s | 9.16 L | 7985 |
| | pushrods, stiff springs | 187.5 Nm at 3400 | 95.5 kW at 6100 | 9.46 s | 9.25 L | 9047 |
| `v8_cross_plane` | twin | 428.9 Nm at 3700 | 214.0 kW at 5550 | 6.95 s | 13.90 L | 6692 |
| | single | 424.0 Nm at 3000 | 194.5 kW at 5400 | 6.78 s | 14.13 L | 6646 |
| | pushrods | 422.3 Nm at 3000 | 193.8 kW at 5400 | 6.78 s | 14.35 L | 6592 |
| | pushrods, stiff springs | 420.7 Nm at 3000 | 193.1 kW at 5400 | 6.78 s | 14.56 L | 7478 |

Against the single cam, pushrods only lose their friction: −0.4 % torque, +1 to +1.6 % on the WLTC. Against the twin cam, the two-valve section costs most. A real pair: the 1992 Corvette's LT1 pushrod V8 (101.6 × 88.4, limiter near 5700), 224 kW at 5000 and 461 Nm at 3600; the ZR-1's twin-cam LT5 (99 × 93, 7000), 280 kW at 5800, later 302 kW (figures from memory). The model gives 208 kW at 5200 and 472 Nm at 2850 for the first, 315 kW at 6450 and 542 Nm at 4350 for the second: a ratio of 1.52 instead of 1.25 to 1.35. The direction is right, the gap too large: the LT5's higher redline also raises its mean pressure (`naturalBmep`), and the LT1 had its own ports and cam. Nothing was tuned to match these figures. Two more pushrod engines, set up the same way (from memory): the Ford Windsor 302 HO (101.6 × 76.2), 168 kW at 4200 and 407 Nm at 3200, which the model gives as 173 kW at 5300 and 386 Nm at 2850 (assumed 5800 redline), valves floating at 6376 rpm; the 1275 cc BMC A-series of the Mini Cooper S (70.6 × 81.3), 57 kW at 5800 and 107 Nm at 3000, which the model gives as 51 kW at 5700 and 106 Nm at 3100 (6500 redline), 97 g moving at each valve, a valvetrain ringing at 964 Hz, valves floating at 7179 rpm.

**Lifter noise.** At each opening, the lifter body, pushed by the cam on its ramp, takes up the plunger's leak-down travel and strikes everything above it: pushrod, rocker and valve, seen from the lifter multiplied by R². The impulse is μ·v, μ being the reduced mass of both sides and v the ramp speed divided by the ratio. Against the single cam's rocker taking up its lash on the stem (`kRockerShare`, the only assumed level in this chain), it is 1.79 times stronger on the V8: +5 dB. The blow rings the pushrod in bending, at the second mode of a pinned beam, 4·(π/2L²)·√(EI/ρA): 2.1 kHz on the V8, 1.9 to 2.9 kHz on published engines. It radiates through the valve cover, like the rocker, from its own generator. Measured against the single cam at idle (800 rpm): relief of the blow's band in 1 ms windows +1.7 dB under the hood, +0.01 dB outside, and the 8–16 kHz band against 500–2000 Hz does not move outside (−67.29 dB against −67.29). The blow does not get in front of the exhaust. A mechanical take-up (solid lifters with lash) would strike harder; the model assumes hydraulic lifters, whose oil film is not modelled otherwise.

**The sound of valve float.** Less charge means weaker blowdowns; chaotic bouncing, uneven cycles; a valve landing fast, a seat that clatters. The clatter follows the landing speed (impulse m·v), against the seat's stock tick, set at idle where the valve lands at that speed's ramp velocity, from its own generator; it finishes its bounces when revs drop. Measured on `hot_hatch_na` against the same engine whose valves would never float: 15 % beyond (9361 rpm), −2.1 dB(A) outside and a cycle-to-cycle energy spread of 0.27 instead of 0.10; 25 % beyond, +1.1 dB under the hood between 6 and 12 kHz. Below valve float, the sound is identical to the bit (test). When driving, the limiter stops the engine before stock valve float: it is only heard with a sharper cam, or a downshift that over-revs the engine.

**What other subjects read and what this exposes.** Exposed: `valveFloatRpm(const EngineConfig&)` (0 without valves), and for a given setting `valvetrainParts`, `valveSpringOf`, `noseDecelerationMs2`, `valvetrainProfileOf`, `floatOverload`, `floatTrappedShare`, `valveFloatShare`. Read as parameters: `camLiftMm` and `camDurationDeg` (`camLobeOf`, 0 for stock), from which intake closing follows symmetrically about the cam axis (50° after bottom dead centre stock); `compressionRatio` (0: the starter's rule). A rotary and a two-stroke have no valves (`hasValves`): none of this applies to them.

**What is assumed, and what is missing.** A one-degree-of-freedom valvetrain, amplified to first order: no pushrod bounce, no hydraulic lifter pump-up when the valve floats (it would hold the valve open), no camshaft bending. The 1.25 margin, the lift law, the part shares and the stiffnesses are assumed, set from a few parts known from memory. The lighter exhaust valve is not computed separately: the intake floats first. Residual gas from a late exhaust closing is not counted. The view always draws a wedge head with in-line valves.

**On screen.** `engineLayout` places the cam in the block from the layout: at the bottom of the V, above the counterweights, or on the intake flank of an inline engine (`blockCamPosition`). The rockers reuse the single cam's lever, flipped: the stem leans towards the exhaust, the pushrod rises on the intake side, and the lifter axis aims at the pad at mid-lift. The lifter rises by the lift divided by the ratio (`lifterTop`), the pad follows the rocker's exact angle (`rockerPad`), and the pushrod joins them: its length varies by less than 3 % of the bore over a cycle (`culbuteurs.spec.ts`). The on-screen gas keeps the two-valve section (`twoValves`, `valves.ts`). The valvetrain panel shows the valve float speed, the moving mass and the springs computed by the C++ (`rf_valve_sheet`).

**Listening still to do.** Lifter tick: `revforge-render --out idle_pushrods.wav --preset v8_cross_plane --cam ohv --scenario steady --rpm 800 --listener bay`, against `--cam sohc` and `--cam dohc`, then outside (`--listener outside`). Valve float: `revforge-render --out float.wav --preset hot_hatch_na --cam-lift 12.5 --cam-duration 200 --scenario lap`, against `--springs stiff`, and `--scenario steady --rpm 9000 --listener bay` against 7500.

## Boost control

Three ways to hold a turbo's pressure (`boostControl`, `--boost-control`), in `core/src/boost_control.cpp`. `TurboCharger` only gains one input, `TurboInput::gateDemand`: negative, it is the spring, and nothing changes, bit for bit. On a supercharger the setting has no meaning: it has no wastegate, its pressure follows the crankshaft. It is ignored there bit for bit, and the panel only offers it on a turbo.

### The spring (`spring`), the original model

A diaphragm, pushed by the charge pressure above the outside air, opens the wastegate against a spring. In `TurboCharger::step`:

  g* = clamp((p + τa·dp/dt − p₀ − (1 − 0.2·b)·Δp) / (b·Δp), 0, 1),  then  dg/dt = (g* − g)/τg

with Δp the preset's boost, b = 0.12 the spring's band (its stiffness over the diaphragm), τa = 0.12 s an anticipation, τg = 0.05 s the rod's lag. The preload cracks it open at 97.6 % of Δp, and it is wide open 12 % higher. `springGateDemand` redoes this as a pure function, checked bit for bit against the turbo's step.

**Creep at high revs.** At equilibrium, p − p₀ = Δp·(0.976 + 0.12·g): the faster the engine turns, the more gas there is to dump, the wider the wastegate must open, and the more pressure the diaphragm must see. Full throttle at a held speed, deviation from Δp:

| | 2500 rpm | 3500 | 4500 | 5500 | 6500 |
|---|---:|---:|---:|---:|---:|
| `hot_hatch_turbo` (1.3 bar) | −0.9 % | +0.7 % | +1.5 % | +2.0 % | +2.1 % |
| `three_cyl_turbo` (1.2 bar) | +0.7 % | +2.2 % | +3.0 % | +3.3 % | +3.4 % (6000) |
| `five_cyl_turbo` (1.5 bar) | −1.3 % | +0.4 % | +1.3 % | +1.8 % | +2.1 % (7000) |
| `diesel_four` (1.8 bar) | −1.4 % | −0.7 % | −0.5 % (4500) | | |

The other creep, that of a wastegate too small that saturates, does not occur on the presets: it never opens beyond 0.49 (`wastegateK` is twice the turbine).

**Overshoot.** There is almost none: under 0.1 % on a tip-in at a held speed, thanks to the 0.12 s anticipation, which a purely pneumatic diaphragm does not have. Measured without it (a copy of `turbo.cpp` outside the repository): 2 to 19 % overshoot, then an oscillation that does not die out within 8 s, shaft and valve bouncing off each other. Removing the anticipation from the default to get this overshoot would change every turbo fingerprint, and leave the pressure oscillating: the spring stays as it is.

### Electronic (`electronic`)

This is an ECU's chain: absolute pressure sensor, control task, pulsed solenoid valve, diaphragm. As on vacuum-actuated wastegates (BMW N54 and N55, from memory), the diaphragm is held open by its spring and closed by the vacuum the solenoid valve sets: a failure opens the wastegate.

- **The target.** An *absolute* pressure: p_c = p_ref + Δp, p_ref = 101,325 Pa, the atmosphere of the calibration. It falls with rpm where the compressor would exceed the speed its wheels can take: `turboSteady` gives, at each rpm, the pressure ratio where the 520 m/s limit bites, and the target is brought back to it (r_max·p_ambient). On the presets, at sea level, this limit does not bite: the target is flat.
- **The solenoid valve.** 25 Hz, 5 ms to open, 3 ms to close (assumed orders of magnitude). The duty cycle is latched at the start of each period. Effective duty: 0 if the pulse is shorter than the opening time (duty < 12.5 %), 1 if the pause is shorter than the closing time (> 92.5 %), otherwise D + (t_c − t_o)·f. The diaphragm's vacuum follows within 40 ms (its hose, assumed), the opening is 1 − vacuum, then the same 50 ms lag as the spring.
- **The PID.** A 10 ms task, ideal form: u = u_ff + Kc·e + I + D, bounded to [0, 1]. The derivative acts on the measurement, not the error (no kick when the target jumps), filtered at τD/10. The feedforward u_ff is the duty that holds `turboSteady`'s equilibrium opening at this rpm, interpolated between the target and half the boost, in pressure ratio.
- **Anti-windup.** Conditional integration (Åström and Hägglund, *Advanced PID Control*, 2006): the integral stops when the valve is at its stop and the error pushes it there, and when the pressure is reaching the target on its own before τI (|dp/dt|·τI > |e|). Well below the target, when feedforward and proportional action saturate on their own, the loop is open: the integral restarts from zero, like an ECU leaving closed-loop control. Without this, after part-throttle climbs, the fourth-gear tip-in kept the earlier integral: a +27 % crest instead of +8 % on `three_cyl_turbo`.

**Tuning the gains: a bench, then SIMC.** At configuration, a `TurboCharger` is held at full throttle at 40, 55, 70 and 88 % of the redline, wastegate set to its equilibrium opening, then closed by one point. The pressure's response gives a first-order-plus-dead-time model, δp = K·e^(−θs)/(τs + 1)·δu, by Smith's two-point method (28.3 % and 63.2 %: τ = 1.5·(t₆₃ − t₂₈), θ = t₆₃ − τ); the final value is extrapolated by Aitken's Δ². The effective delay adds half a task period and half a PWM period. Skogestad's SIMC rule (*Journal of Process Control* 13, 2003) with τc = θ gives Kc = τ/(2Kθ), τI = min(τ, 8θ), and τD = 40 ms cancels the diaphragm's hose. The gains are interpolated in rpm, like an ECU's tables. Measured by the test, on the complete linearised loop (delays, hose, filtered derivative):

| | K (bar per unit opening) | τ | θ | Kc (per bar) | τI | Phase margin | Gain margin |
|---|---:|---:|---:|---:|---:|---:|---:|
| `hot_hatch_turbo`, 2600 rpm | 20.2 | 1.08 s | 0.076 s | 0.28 | 0.84 s | 57° | 3.0 |
| `hot_hatch_turbo`, 5720 rpm | 7.6 | 0.65 s | 0.098 s | 0.37 | 0.69 s | 61° | > 100 |
| `five_cyl_turbo`, 2800 rpm | 31.1 | 1.27 s | 0.071 s | 0.22 | 0.81 s | 55° | 3.0 |
| `diesel_four`, 3150 rpm | 14.6 | 0.68 s | 0.10 s | 0.20 | 0.72 s | 61° | > 100 |

The bench gain matches, within 25 %, the one given by two neighbouring `turboSteady` equilibria.

**Against the spring**, full-throttle tip-in after 8 s at half load, held rpm (`tests/boost_control_test.cpp`):

| | Steady-state error | 90 % of the pressure | Overshoot |
|---|---|---|---|
| Spring, `hot_hatch_turbo` 3500 / 5980 rpm | +0.8 % / +2.1 % | 0.68 s / 0.51 s | < 0.1 % |
| Electronic, same | −0.03 % / −0.007 % | 0.62 s / 0.45 s | 3.9 % / 1.9 % |
| Spring, `three_cyl_turbo` 3300 / 5520 rpm | +2.0 % / +3.3 % | 0.48 s / 0.43 s | < 0.1 % |
| Electronic, same | −0.01 % / −0.002 % | 0.40 s / 0.34 s | 2.7 % / 5.3 % |

No more creep, a 6 to 21 % shorter rise (the solenoid valve keeps the wastegate shut until the end, where the spring starts opening at 97.6 %), but an overshoot: 1 to 6 % above 3000 rpm, 9 % at 2500 rpm. In the car, in fourth from 1800 rpm (`--scenario turbo`), rpm rising: a +5.9 % crest on `hot_hatch_turbo`, +8.4 % on `three_cyl_turbo`, against +1.8 and +2.5 % for the spring, which are its creep. Without anti-windup: +137 % at 2500 rpm, +102 % at 3500, and still 1 to 3 % too high after 12 s.

**Dead zones.** When the wastegate has almost nothing to dump, at the bottom of the range where the target becomes reachable, the wanted opening falls between 0 and 12.5 %, which the valve cannot hold: it alternates between both ends, and the pressure oscillates by ±2 % around 2.7 Hz (`five_cyl_turbo` and `diesel_four` around 2500 rpm). This is the limit of a pulsed solenoid valve; a lower frequency or a faster valve reduces it.

**Altitude.** The spring's diaphragm breathes the outside air: it holds Δp above it, so less absolute pressure, less air, at altitude. The ECU aims at an absolute pressure: at 2000 m (79,495 Pa in the standard atmosphere), it asks for 0.218 bar more above the outside air, so a bigger pressure ratio, a faster shaft, more lag, up to the wheels' limit, which is a pressure ratio and lowers the absolute target. Ambient pressure is a parameter (`BoostControlInput::ambientPa`, `boostTargetPa`), at 101,325 Pa until the atmosphere is wired in; `turboSteady` and the turbo itself still keep their fixed atmosphere.

### By gear (`by_gear`)

The same control, with each gear's target bounded by the torque it can pass, taken from the car and not from a table:

- the force the driven tyres pass, weight transfer included (the acceleration it gives loads the rear): F = μ·m·g·f/(1 + μ·h/L) for front drive, μ·m·g·(1 − f)/(1 − μ·h/L) for rear drive, μ·m·g for all-wheel drive, with μ = 1.05 (that of `DrivingModel`), f the share of weight on the front, h the height of the centre of gravity, L the wheelbase;
- the crankshaft torque that gives it, C = F·r/(i·η), bounded by the gearbox's admissible torque;
- the pressure that gives this torque, by inverting `fullLoadTorqueNm` by bisection: the filling model run backwards, like a torque-structured ECU.

The engaged gear is read in `DrivingModel`; in neutral, first gear. On `three_cyl_turbo` (front drive, 1150 kg), first gear passes 137 Nm, against 192 Nm at the engine: the target falls there from 2.21 to 1.46-1.71 bar absolute depending on rpm, second gear (260 Nm) is not bounded. From a standing start, the peak slip in first falls from 5.6 to 1.9 m/s. With the former tyre, without a peak, 0-100 km/h still went from 10.03 to 10.22 s: more slip always gave a little more force there. With the finishing work's peaked tyre, foot to the floor, it goes from 10.48 s (spring) to 10.19 s: capping the torque keeps the tyre near its peak. The spec sheet, for its part, measures a tester who already modulates the pedal: 10.04 s on the spring, 10.19 s by gear. On all-wheel drives (`hot_hatch_turbo`, 388 Nm in first for 357 Nm), nothing changes.

**What does not change.** The spec sheet (`torqueCurveNm`) stays the spring's: at sea level, electronic control holds `turboSteady`'s equilibrium exactly, and the gearbox stays designed for this engine. WLTC consumption does not move: 8.90 L/100 km in both cases on `hot_hatch_turbo`, 6.34 and 6.32 on `three_cyl_turbo` by gear.

**Telemetry.** `rf_boost_target` and `rf_boost_charge` (bar absolute), `rf_boost_duty` (−1 on a spring). The turbo boost chart shows the target next to the real pressure, and the manifold gauge the solenoid's duty cycle. `--trace` writes `target_abs_bar`, `charge_abs_bar` and `duty`.

**What is assumed, and what is missing.** The valve's and hose's times are orders of magnitude, not measurements. The PWM is averaged: the diaphragm's 25 Hz ripple is not computed, nor the valve's click. No part-load target: the throttle keeps its role, and pressure builds ahead of it as with the spring. No surge margin in the target. A diesel keeps a wastegate here; variable geometry is another setting. Listening still to do: `--scenario turbo` and `--scenario launch`, with and without `--boost-control electronic`.

### Two turbos: one solenoid, calibrated on their bench

On two turbos in parallel or in sequence, and on vanes, electronic (and by-gear) control only handed its target to the twin's wastegate
law: its PID, identified on a single-turbo bench, overshot by 0.49 bar on a sequential pair, and the staging oscillated. A single solenoid
now drives both wastegates (or the vanes) together, as on an N54 or a 2JZ-GTE, and everything is calibrated on that layout by the same
method as a single turbo: the bench at four speeds (`identifyTwinBoostPlant`, Smith's two-point method, shared with `identifyBoostPlant`),
SIMC gains (`simcPid`), and the feed-forward taken from the layout's equilibrium (`twinSteadyGate`: the primary alone before the switch,
each half after; the vane travel as a share of its range). The wheels are protected by each shaft (`TwinTurbo::step`), not by the target.
While a sequential pair stages, the second turbo's exhaust valve open and its check valve still shut, the ECU, which drives the valves
itself, holds its integral at zero: it had learnt a single turbo. Also holding its command deepened the dip until the staging fell back to
one turbo; shutting the wastegates instead gave a 0.45 bar overshoot. A twincharger keeps its flap, which sets its pressure, and only reads
the target.

| 3 L V6 at 1 bar, third-gear tip-in | From 2000 rpm: 90% of boost | Overshoot | From 3000 rpm | Overshoot |
|---|---|---|---|---|
| One turbo, spring | 1.77 s | +0.016 bar (creep) | 1.01 s | +0.019 bar |
| One turbo, electronic | 1.75 s | +0.058 bar | 0.97 s | +0.049 bar |
| Parallel, wastegate law | 1.43 s | +0.018 bar (creep) | 0.83 s | +0.021 bar |
| Parallel, electronic | 1.41 s | +0.110 bar | 0.78 s | +0.057 bar |
| Sequential, wastegate law | 0.70 s | +0.242 bar | 0.51 s | +0.225 bar |
| Sequential, electronic | 0.72 s | +0.155 bar | 0.56 s | +0.149 bar |

No more creep at the top (final error under 0.005 bar), a third less overshoot at staging, no staging falling back; the parallel pair
overshoots more than a single turbo, its lighter shafts rising faster than the solenoid and its hose can follow (an N54's boost spikes on
tip-in are known, of that order: from memory, no source re-read). Phase margins of 60 to 61° on the eight benches. The staging dip is
deeper than with the wastegate law (up to 0.49 bar under the target for 0.3 s, against 0.05): the price of a PID tuned for robustness,
slower than a law with anticipation. Test: "deux turbos : une électrovanne pour les deux soupapes", counter-tested by calibrating on a
single turbo (0.54 bar) and without the held integral (0.37 bar).

### At altitude, the spec sheet

The spec sheet of electronic control stayed an equilibrium at relative pressure, the spring's. `fullLoadTurboSteady` now gives the
full-load equilibrium at the control's target: relative on a spring, absolute under an ECU (the calibration's pressure, in reference air).
The spec sheet, the equilibrium pressure (`steadyBoost`), the filter and the knock map read it. In reference air, or on a spring, nothing
changes, bit for bit. Where the wheels reach their speed limit, the equilibrium (`turboSteady`) kept the wastegate shut and sent all the
gas to the turbine: 5 bar before it, 34 to 41 Nm of back-pressure, when driving opens the wastegate to hold the wheels (3.4 bar). It now
opens it just enough to hold them there.

| Turbo 2.0, spec sheet | Spring | Electronic |
|---|---|---|
| Sea level | 357.0 Nm, 194.4 kW | identical |
| 1500 m | 327.1 Nm, 175.5 kW | 333.1 Nm, 189.0 kW |
| 3000 m | 301.1 Nm, 157.8 kW | 312.6 Nm, 157.8 kW |
| 4500 m | 278.5 Nm, 125.1 kW | 295.4 Nm, 125.1 kW |

At the top of the rev range the wheels bound both: the same peak power. A remainder: at 6500 rpm and 3000 m, the electronic spec sheet
still drops to 196 Nm, where driving holds 228.

## Two turbos, twincharger and variable geometry

`turboLayout` (`single`, `twin_parallel`, `twin_sequential`, `twincharger`) and `variableGeometry` choose the layout. The single wastegated turbo stays `TurboCharger`, bit for bit: `TwinTurbo` (`core/src/twin_turbo.cpp`) only runs for the other layouts, and for a single turbo with vanes (`usesTwinTurbo`). It uses the laws of `turbo.cpp` (Moore-Greitzer compressor, Stodola turbine, bearings, windage, intercooler, blow-off valve) through a forwarding header, `turbo_laws.hpp`, and those of the supercharger through `supercharger_laws.hpp`: nothing is copied.

### Each shaft, one shared volume

Each shaft integrates its own power balance, like the single turbo:

    J_i · ω_i · dω_i/dt = P_turbine,i − P_compressor,i − P_bearings,i

Each compressor blows through its own duct, with the inertia of its air column (`ductInertance`), into one volume before the throttle:

    dp_charge/dt = R·T / V_charge · (Σ ṁ_compressor,i − ṁ_engine − ṁ_blow-off)

This shared volume couples the shafts: the slower one delivers less, and can surge. The filter and the intercooler are shared, their losses follow the total flow; so is the blow-off valve.

### Parallel

Each turbo is the one of half an engine (`turboSpecFor` on half the displacement): half the rated flow. At the same pressure and tip speed, flow goes as D², so the wheel is √2 smaller, and the shaft spins √2 faster.

**Inertia as D⁵.** With similar geometry, mass goes as D³ and the squared radius of gyration as D²: J ∝ D⁵, the law the sizes of `turbo.cpp` already use. Each shaft has 2^(−5/2) = 0.177 of the single turbo's inertia. Spool time goes as J·ω²/P, that is D^(n−4) for J ∝ Dⁿ: with n = 5, two small turbos spool in 0.71 times the time of a large one; with n = 3, they would be 1.41 times slower, which contradicts all twin-turbo experience. n must exceed 4; a real small rotor is a bit heavier than similarity says (shaft, nut, bearings), so between 4 and 5. We keep 5.

Two air paths, each with its compressor and hot pipe: the volume before the throttle is that of two halves, 3 L + 2.5·V instead of 1.5 L + 2.5·V. That is 1.5 L more to fill, which takes back part of the gain.

**Two shaft speeds.** Each turbine gets its bank; an inline engine is split front and rear. Gas loses heat along the header, as exp(−k·L) of its excess over ambient, with k = 0.27 /m (about 15 % over 0.6 m between the valve and the turbine, assumed). A bank with longer headers sends slightly cooler gas to its turbine: on a V6, 110,495 and 110,090 rpm one second after the stab at 2500 rpm. These 0.4 % are enough for the two whistles to beat.

Inline six, 3 L, 1 bar:

| | single turbo | parallel twins |
|---|---|---|
| wheel | 60.7 mm | 42.9 mm each |
| inertia | 8.39·10⁻⁵ kg·m² | 1.48·10⁻⁵ kg·m² each |
| 90 % of the boost, `--scenario turbo` | 2.55 s | 2.07 s (−19 %) |
| 90 % of the boost at a held 2500 rpm | 1.62 s | 1.19 s (−27 %) |
| steady boost, torque | — | within 3 % |

On a small engine, two half turbos hit the smallest wheel made (`kSmallestWheel`, 34 mm): on the 2 L diesel they lose the inertia advantage and keep the volume of two paths, and boost arrives later (3.9 s against 2.6 s). This is why small diesels went sequential or variable-geometry.

### Sequential

Two identical turbos, as on the Toyota 2JZ-GTE, the Porsche 959 (two KKK) and the Mazda 13B-REW (two Hitachi). Three stages:

- **0, primary alone.** Both headers are joined; the secondary's exhaust valve, downstream of its turbine, is shut: all the gas goes through the primary, a small turbo on a big engine, which spools very fast.
- **1, pre-spool.** A small valve lets some gas to the secondary turbine (16 % of the section, the ratio of a 20 mm valve to a 50 mm one, assumed), its wastegate shut. Its compressor blows into a small volume (0.3 L per 2 L, assumed), returned to its inlet by a recirculation valve.
- **2, both.** The exhaust valve opens in 0.12 s (vacuum actuator, assumed): gas splits between the turbines by their sections, through the ellipse law at a common pressure. The recirculation valve closes, and the intake check valve opens by itself once the secondary pushes harder than the charge.

The switch follows engine air flow, as a share of one turbo's rated flow: pre-spool at 1.25, opening at 1.42, back to the primary below 1.10, as the primary nears its choke. The threshold is set on the 2JZ-GTE (second turbo's exhaust valve near 3800 rpm, from published Aristo logs), then checked without retouching on the other two:

| | published | model, full throttle in second |
|---|---|---|
| 2JZ-GTE (2997 cm³, 0.8 bar) | near 3800 rpm | 3670 rpm, pre-spool at 3230 |
| Porsche 959 (2849 cm³, 1 bar) | near 4000 rpm | 4030 rpm |
| Mazda 13B-REW (2 × 654 cm³, 0.7 bar) | 4000 to 4500 rpm | 4340 rpm |

The boost dip is not written in: it comes from the switch. The primary loses half its gas at once while the secondary is only at three quarters of its speed: on the 2JZ, boost goes from 1.02 to 0.91 of the target. At a held 2500 rpm, 90 % of the boost arrives in 0.51 s, against 1.19 s in parallel.

### Twincharger

As on VW's 1.4 TSI (1390 cm³, 125 kW, 240 Nm from 1750 rpm; Self-Study Programme 359): an Eaton Roots ahead of the turbo, belt-driven through an electromagnetic clutch, and a flap that bypasses it. Air → filter → supercharger or flap → volume between the stages → turbo → intercooler → throttle. That volume, tied to the inlet by the open flap, is stepped implicitly: explicit, the 1 ms step oscillated.

- **The clutch.** VW keeps it engaged under load up to 2400 rpm, only when needed up to 3500 rpm, and open beyond. Here, `turboAloneRpm` is where the turbo alone holds the target in steady state; below it, the clutch closes as soon as boost is asked for; above, only when more than 10 % is missing; it opens once the flap has held nothing back for 0.5 s, and always beyond `clutchOffRpm`, in VW's ratio (3500/2400). 10 % hysteresis.
- **The supercharger** is sized to hold the target alone at 40 % of the cut-off speed, like `superchargerSpecFor`, and its ratio brings its rotors to 16,000 rpm (an Eaton Roots) at the cut-off. Rotor inertia goes as V^(5/3) (4·10⁻⁴ kg·m² for 0.5 L per turn, assumed); the clutch carries 1.5 times their torque at the sizing point (assumed). While it slips, the crank pays that torque times the ratio.
- **The flap** returns to the inlet what exceeds the target; while the supercharger is engaged, the turbo's wastegate stays shut (unless 10 % over) to spool it.

On the 1.4: the turbo holds alone from 2000 rpm, cut-off at 2920 rpm, ratio 5.5, 0.51 L per turn (VW: cut-off near 3500 rpm per Autozine, 3000 per Top Gear; the model's turbo, sized by `turboSpecFor`, is a little quicker than VW's). At a held 1600 rpm, 90 % of the boost in 0.41 s; the turbo alone never gets there. The data-sheet equilibrium multiplies the two stages' ratios, giving the turbo the ratio it would have alone: an approximation, as the denser air actually gives it a little more gas.

### Variable geometry

Vanes ahead of the turbine change its section: K_eff = K·v, with no wastegate. The widest opening is the one that holds the target at redline, plus 15 % (assumed); the travel spans 1 to 4 in section (order of magnitude of modern vane turbines, assumed). Efficiency is best near 60 % of the travel:

    η(v) = η₀ · (1 − 0.4 · (x − 0.6)²),   x = (v − v_min) / (v_max − v_min)

that is 14 % less with the vanes shut, 6 % wide open (assumed, from the shape of published maps). The vanes follow the same law as the single turbo's wastegate, with its anticipation, and a 0.08 s actuator.

| | closed vanes, as a share of the fixed turbine | 90 % of the boost |
|---|---|---|
| 2 L diesel, 2000 rpm | 0.53 | 1.21 s against 2.10 s (−42 %) |
| inline-six petrol, 2500 rpm | 0.95 | 2.21 s against 1.62 s |

On the diesel, steady boost at 1500 rpm rises from 0.36 to 0.80. On petrol, hotter gas and a wider flow range need a much larger widest opening: shut, the vanes are no smaller than the small wastegated fixed turbine, and less efficient. They only win at the top, through lower back pressure. That is what their rarity on petrol says: the Porsche 911 Turbo (997, 2006) was the first production petrol engine with vane turbines (BorgWarner), with materials for exhaust gas around 1000 °C. Variable geometry does not show in the on-screen gas, whose turbine stays fixed.

### Sound

The second shaft has its whistle, at 2 and 1 times its speed, with its own filters and its own generator (`setTurboB`): the first is not shifted, and nothing runs without it. Two small compressors together make the noise of one large one: each whistle is scaled by √(ṁ_turbo / ṁ_single turbo) (`TurboDrive::levelShare`, exactly 1 for a single turbo). A twincharger's supercharger goes through `SuperchargerSound`, at its rotors' real speed, silent when declutched. **Listening is still to be done**: `revforge-render --out twin.wav --cylinders 6 --layout v --cc 3000 --bore 86 --redline 6800 --aspiration turbo --boost 1 --exhaust sport --turbo-layout twin_parallel --scenario turbo`, then `twin_sequential`, `--preset hot_hatch_turbo --turbo-layout twincharger --scenario launch`, `--preset diesel_four --vgt 1 --scenario turbo`.

### On-screen gas

With two turbos, `GasNetwork` has two headers (an inline engine split front and rear), a turbine at the end of each, pipes that merge before the line, and two air paths from airbox to plenum, each with its compressor and throttle. Their total volume is the C++ one. The second compressor's ratio follows the square of the shaft speed ratio (same wheel, head as U²). Sequential: a pipe joins both headers, the secondary turbine is throttled by its valve, and its air path stays shut while its check valve is. The single turbo keeps its own code path.

### Not modelled

- Anti-lag and the remote turbo pipe, single turbo only: the panel hides them on the other layouts.
- Pulse energy is the same per turbine (`kPulsePa`): the gain of split headers with better-spaced pulses is not counted, except with twin-scroll turbines.
- A single turbo on a V is still drawn one per bank in the views (earlier choice).

### From elsewhere

- Target boost and wastegate opening are parameters (`TwinTurboInput::targetBar`, `wastegate`): negative, they are today's (the spring). Boost control will provide them.
- The day's air (finishing work): each shaft draws that of the reference from `turboSpecOf` (`ambientPa`, `ambientK`), the line exhausts into it, and the spring wastegate holds a relative pressure, as on the single turbo; the boost control target is compared with it. Sizing stays in reference air (`turbo_laws::constants()`). At 5000 rpm and 3000 m: a parallel pair's shaft goes from 174,600 to 202,600 rpm, for 1.70 bar absolute (2.01 at sea level); the sequential pair, which stays on its primary, tops out at 1.18 bar, its wheel at its speed limit (231,200 rpm); the twincharger holds 2.20 bar at equilibrium, but 1.32 bar gauge instead of 1.50 in the fixed-step model, where the turbo alone still crosses the flap loss that the equilibrium ignores. In reference air, bit for bit.
- Banks and header lengths come from `EngineConfig::toProfile` (`bank`, `headerM`).
- `DrivingModel::turboState()` and `turboStateB()` expose each shaft, with the shared charge pressure and temperature; `twinTurboSteady` the equilibrium.

## Charge air

`core/src/charge_air.cpp`: the intercooler (air-to-air, air-to-water, none), water injection and nitrous oxide, as pure functions. What changes while driving (the water loop, the bottle) is the `ChargeAir` state, advanced by `DrivingModel` at each 1 ms step through `revforge::portable`. At the defaults (air-to-air, no water, no nitrous), `chargeAirActive` is false and none of the `ChargeAir` state runs; the air-to-air cooler itself is, since the finishing work, the ε-NTU core held by the turbo, the twin turbos and the supercharger themselves (`AirCoolerCore`). On a diesel, water and nitrous have no effect (the setting only appears on a spark-ignition engine); on a naturally aspirated engine, there is no intercooler.

**One principle throughout.** The base torque (`fullLoadTorqueNm`) assumes the original intercooler, the law `ε = 0.86 − 0.14·ṁ/ṁ_rated` on which `kBoostEfficiency` was set. Whatever changes the charge changes the mass of air admitted at equal pressure: `C = ((C₀ + f)·T_ref/T·air_share − f)`, where `f` is friction, which does not follow density. On the sheet, `torqueCurveNm` applies it at equilibrium, at 100 km/h; while driving, `DrivingModel` multiplies the indicated torque by the same ratio, read from the current state. The gearbox and clutch remain those of the original engine (`chargeAirStock`), as for the air filter: an intercooler does not redesign a gearbox, and a clutch does not grow stronger for nitrous.

### The intercooler

- **Air-to-air by ε-NTU, with road air: the production intercooler** (finishing work). On the turbo, the twin turbos and the supercharger it replaces the original law (`ε = 0.86 − 0.14·ṁ/ṁ_rated` and a 1.5 s mass, outside air on the other side, whatever the speed). The core is cut into four slices along the charge path (`kCoolerSlices`); in each, the charge and the road air exchange with a wall at a single temperature, each through `ε = 1 − e^−NTU`, and the road air only crosses one slice: a cross-flow exchanger in finite differences. At equilibrium each slice removes the same share `e = ε_c·ε_r·(C_r/N)/(ε_c·C_c + ε_r·C_r/N)` of the gap to the air, and the exchanger `1 − (1 − e)^N` (`airToAirOutletK`). `hA_charge ∝ ṁ^0.8` (Dittus-Boelter), `hA_road ∝ ṁ_road^0.5` (louvered fins, laminar), `ṁ_road = ρ·A·(0.3·v + 1 m/s)` (a grille lets through only part of the speed; the fan, at a standstill; both assumed). Face of 0.85 m² per kg/s (600 × 300 mm for a 2 L), both sides of equal conductance, fitted to give the original at the rated point at 100 km/h. **The core's mass**: 4 kg of aluminium for 0.21 kg/s (assumed: a production core of this face weighs 3 to 5 kg, tanks apart), at 900 J/(kg·K), shared between the slices: `C_wall·dT_wall/dt = ε_c·C_c·(T_in − T_wall) − ε_r·(C_r/N)·(T_wall − T_air)` (`AirCoolerCore`, `revforge::portable`, at every 1 ms step). With no flow, the air sleeping in the core is at the last wall; at a standstill the fan alone cools it, with a time constant of about thirty seconds.

  **The spec sheet is measured on the dyno**, in front of a fan that gives the core the air of 100 km/h (`kChargeReferenceSpeedMs`, `benchCoolerOutletK`): the equilibrium of the turbo, twin turbos and supercharger, hence their curves, see this core, and a positive-displacement supercharger is sized with it. On a chassis dyno the fan follows the roll speed, within ±6.5 mi/h above 30 mi/h, and may be capped at 70 mi/h, 113 km/h (40 CFR 1066.105(c)(2), read): 100 km/h is below that cap. For net power on an engine dyno, UN Regulation No. 85 and SAE J1349 ask for charge cooling that reproduces the vehicle's (seen quoted), without setting a speed. A turbo's base torque stays set on the original law: the sheet corrects it by `T_original/T` at equal pressure (`turboCoolerTorqueShare`), exactly 1 at the rated flow; while driving, `DrivingModel::airCoolerShare` does the same with the current charge, core and speed included. A supercharger already read its intercooler's temperature (`superchargerAirShare`): while driving it only gets the gap to the dyno.

  At peak power, at equilibrium and equal pressure, against the original:

| Preset | Original | 0 km/h | 50 km/h | 100 km/h | 150 km/h |
|---|---|---|---|---|---|
| three_cyl_turbo | 52.4 °C | 91.0 °C, −10.6 % | 60.5 °C, −2.4 % | 52.1 °C, +0.1 % | 47.8 °C, +1.4 % |
| hot_hatch_turbo | 53.5 °C | 93.5 °C, −10.9 % | 61.9 °C, −2.5 % | 53.3 °C, +0.1 % | 48.8 °C, +1.4 % |
| five_cyl_turbo | 56.7 °C | 100.6 °C, −11.7 % | 65.9 °C, −2.7 % | 56.5 °C, +0.1 % | 51.6 °C, +1.6 % |
| boxer_four_turbo | 51.8 °C | 89.8 °C, −10.5 % | 59.8 °C, −2.4 % | 51.6 °C, +0.1 % | 47.4 °C, +1.4 % |
| diesel_four | 61.2 °C | 110.3 °C, −12.8 % | 71.4 °C, −3.0 % | 60.8 °C, +0.1 % | 55.4 °C, +1.8 % |
| v8_supercharged | 39.9 °C | 63.8 °C, −7.1 % | 44.9 °C, −1.6 % | 39.8 °C, +0.1 % | 37.1 °C, +0.9 % |

  These gaps are equilibrium ones. A standing start lasts only a few seconds and the cold core soaks up the heat: the charge stays around 21 °C for the first second and a half, and the 0–100 km/h gains (table). On the dyno, low down, the core gives more than the old law, capped at 0.86: a few percent of torque low down, nothing up high.

  | Preset | Sheet before → after | 0–100 km/h (former tyre, before the merge) |
  |---|---|---|
  | three_cyl_turbo | 192.3 → 195.9 Nm; 94.6 → 94.7 kW | 10.05 → 9.84 s |
  | hot_hatch_turbo | 357.0 → 363.9 Nm; 194.4 → 194.6 kW | 6.86 → 6.60 s |
  | five_cyl_turbo | 505.9 → 516.8 Nm; 296.9 → 297.2 kW | 5.29 → 5.12 s |
  | boxer_four_turbo | 444.2 → 452.5 Nm; 253.1 → 253.3 kW | 5.45 → 5.26 s |
  | diesel_four | 315.1 → 319.8 Nm; 113.5 → 113.7 kW | 12.94 → 12.55 s |
  | v8_supercharged | 767.3 → 772.6 Nm; 393.6 → 393.6 kW | 6.99 → 6.95 s |
  | w12_continental | 778.0 → 777.9 Nm; 405.9 → 405.8 kW | 5.38 → 5.28 s |
  | w16_hypercar | 1306.0 → 1305.5 Nm; 670.8 → 670.9 kW | 3.61 → 3.60 s |

  **Heat soak.** Twenty seconds after a first standing start to 100 km/h and a stop, the core has kept some of its heat: 1.5 s into the next start, the charge is at 24.6 °C instead of 21.0 on `hot_hatch_turbo` (−1.2% torque at equal pressure, 0–100 km/h in 6.88 s instead of 6.82), at 31.0 instead of 21.4 °C on `diesel_four` (−3.1%, 12.83 s instead of 12.57), at 24.9 instead of 22.9 °C on `v8_supercharged` (−0.7%, 6.62 s instead of 6.57), with sport slip control. The core keeps the heat the compressor brought it: its outlet exceeds the air by 81 K on average during the turbo's first start, by 122 K on the diesel, by only 53 K on the V8's Roots, which compresses less. The test therefore expects a proportionate soak, 2.0/81.2 of that excess, the share set on the turbo. The engine bay does not heat the air-to-air cooler, mounted in front in the outside air; the heat of the pipes and the manifold, which makes most of a real soak, is not modelled.
- **Air-to-water.** A brick cooled by a glycol-water loop, its electric pump and its low-temperature radiator at the grille:

  ```
  C_loop·dT_water/dt = ε_b·ṁ·cp·(T2 − T_water) − K_rad(v)·(T_water − T_air) + G·(T_bay(v) − T_water)
  T3 = T2 − ε_b·(T2 − T_water)
  ```

  The brick: ε-NTU, water side four times the air side (assumed), 85 % at the rated point (assumed). The pump: 2 kg of coolant per kg of air at the rated point (24 L/min for a 2 L); at 1 kg/kg, the coolant heated by more than 20 K in the brick, and no radiator of this size could return the original point. The radiator: 0.7 m² per kg/s, ε-NTU against road air, its conductance fitted so that equilibrium at the rated point, at 100 km/h, gives the original air-to-air: the same intercooler, cooled differently. The loop: 3 L of coolant and 3.5 kg of aluminium for 0.21 kg/s, i.e. 68 kJ/K per kg/s. The engine bay: at a standstill, its air is halfway between the outside air and the engine coolant (55 °C on a 20 °C day, warm engine), half that rise at 36 km/h; it gives 70 W/K per kg/s to the loop. All these sizes are assumed, in the range of production systems.

  `--scenario soak` (hot_hatch_turbo, a minute at a standstill, then three 8 s standing starts with 20 s stops between them):

  | | Standstill (60 s) | End of start 1 | 2 | 3 | Water at start 1/2/3 |
  |---|---|---|---|---|---|
  | Air-to-air, integration | 19.9 °C | 48.6 °C | 48.6 °C | 48.7 °C | — |
  | Air-to-air ε-NTU | 19.9 °C | 41.2 °C | 42.9 °C | 43.1 °C | — |
  | Air-to-water | 21.3 °C | 43.9 °C | 45.6 °C | 46.2 °C | 21.3/24.9/26.2 °C |

  The loop's mass makes the first start cooler than the old air-to-air; the ε-NTU core, cooled by road air as soon as the car moves and cold at the start, does better still. The loop then keeps what it took, and the radiator, without speed, only gives it back in about 90 s. At a standstill alone, the loop gains only 1.4 K in a minute (3 K at equilibrium): what a sensor in a hot manifold reads at very low flow comes mostly from the manifold, which is not modelled, for any intercooler. Published order of magnitude: a front-mounted air-to-air cooler holds the charge about 15 K above ambient at full power (Behr, patent US 7,779,791 B2), 20 to 30 K according to other patents from the same maker; here, 21.2 K at the end of a start (28.6 with the old law) and 33.3 K at equilibrium at peak power, at 100 km/h.
- **None.** The compressor outlet goes straight to the throttle: `T3 = T2`. The air path (`ChargePath`, copied by `fluidGas.ts`): hot pipe 0.45 m, core 0.45 m at four times the section, cold pipe 0.5 m for a turbo's air-to-air; a 0.25 m brick and a 0.2 m cold pipe for air-to-water; a single 0.8 m pipe without intercooler. The volume follows: 6.5, 3.9 and 1.9 L on a 2 L. The loss follows `ρv²`: Darcy (`f = 0.02`) and 0.3 per bend; the core carries about 80 % of the original 0.12 bar, a brick half that (assumed). Lag hardly improves: 90 % of the boost at 3000 rpm in 0.85, 0.80 and 0.76 s, because shaft inertia dominates. The turbo and supercharger stay those of the original intercooler.

| | Peak torque | Power | 0–100 km/h | Charge at peak power |
|---|---|---|---|---|
| hot_hatch_turbo, ε-NTU air-to-air | 364 Nm at 2850 | 194.6 kW | 6.60 s | 53.3 °C |
| air-to-water | 363 Nm at 2850 | 195.0 kW | 6.63 s | 52.6 °C |
| none | 258 Nm at 4850 | 144.4 kW | 8.20 s | 131.7 °C |
| water injection | 383 Nm at 2850 | 209.6 kW | 6.39 s | 27.7 °C |
| nitrous 75 kW | 603 Nm at 3000 | 271.6 kW | 5.47 s | 18.1 °C |
| v8_supercharged, ε-NTU air-to-air | 773 Nm at 3550 | 393.6 kW | 6.95 s | 39.8 °C |
| air-to-water | 771 Nm at 3600 | 393.5 kW | 6.97 s | 39.8 °C |
| none | 634 Nm at 3950 | 338.3 kW | 7.18 s | 87.2 °C |
| hot_hatch_na | 194 Nm at 4500 | 117.8 kW | 8.68 s | 19.9 °C |
| water injection | 203 Nm at 4550 | 123.7 kW | 8.38 s | 6.4 °C |
| nitrous 75 kW | 417 Nm at 3000 | 192.3 kW | 7.18 s | −27.5 °C |

Without an intercooler, the engine loses 23 % of its power from density alone: knock, which an ECU would avoid by pulling timing, is not in this calculation (see what knock reads, below).

### Water injection

Water, at 30 % of the fuel mass (assumed; according to the press, BMW's M4 GTS asks for its 5 L of water to be refilled at every fuel stop on track, where injection only works at full load), sprayed into the manifold from 80 % fill, all of it beyond 95 %. It evaporates until the air is saturated, or until the last drop:

```
cp_air·(T_in − T) = x_water·c_water·(T − T_tank) + x_vap·h_fg(T),   x_vap = min(x_water, 0.622·p_s(T)/(p − p_s(T)))
ln(p_s/p₀) = (a/R_v)·(1/T₀ − 1/T) − (b/R_v)·ln(T/T₀),   h_fg = a − b·T
```

Clausius-Clapeyron integrated with a linear latent heat (Kirchhoff): `a = 3.1615 MJ/kg`, `b = 2386 J/(kg·K)`, from boiling at 1 atm; within 1 % of the tables at 20 and 60 °C. The temperature is found by bisection. The air admitted is `(p − p_vap)/p·T_in/T` of the dry air: colder, but the vapour takes its place. Dry air at 20 °C goes down to 6.4 °C, its adiabatic saturation temperature (6 to 7 °C on a psychrometric chart): +4.5 % torque on hot_hatch_na. On a turbo, the warm air from the intercooler carries much more water: 53.6 → 27.8 °C, +7 % air. What stays liquid is exposed (`liquidWaterPerAir`): it will evaporate during compression, which is the knock model's business. Outside air is assumed dry; there is no tank to empty.

### Nitrous oxide

- **Saturated nitrous**: ESDU 91022 correlations (pressure, liquid and vapour densities, enthalpies), from 183 to 309 K. 50.5 bar, 786 and 158 kg/m³, 169 kJ/kg at 20 °C; 31.3 bar at 0 °C (NIST: 3.12 MPa).
- **Combustion.** `2 N₂O → 2 N₂ + O₂`: 36.4 % oxygen by mass, against 23.1 % in air, and 82.05 kJ/mol released, i.e. 1.86 MJ/kg, in the flame. The oxygen burns `O₂/(14.7·0.2314) = 0.107` kg of petrol per kg of nitrous; `P_ind = η·(m_fuel·LHV + ṁ_N₂O·Δh)`, `η = 0.39` (between the 0.375 and 0.405 of `consumption.cpp`), i.e. 2.52 MJ indicated per kg. A 75 kW kit flows 29.8 g/s, 0.30 kg in 10 s for 100 hp: the tuners' rule says 0.8 lb, 0.36 kg.
- **The jets.** The fuel jet is at regulated pressure: 1 kg per 6 of nitrous at the design point (a common recommendation, richer than the stoichiometric 9.4), and it does not follow the bottle; the mixture richens as it empties. Its whole flow is paid at the pump, burnt or not. The nitrous jet passes liquid (`ṁ = Cd·A·√(2ρ_l·Δp)`), sized with a full bottle at ambient temperature and the manifold at full load; vapour alone goes through a choked throat (`ṁ = Cd·A·0.667·√(ρp)`, γ = 1.3).
- **The bottle.** 10 lb (4.536 kg), at the regulatory filling ratio of 0.68 kg per litre (6.67 L), 6.8 kg of aluminium (assumed). Liquid leaving frees a volume that liquid must boil to fill: `ṁ_vap = ṁ·ρ_v/(ρ_l − ρ_v)`, and `C·dT/dt = −ṁ_vap·h_fg + hA·(T_air − T)` (liquid at 2.5 kJ/(kg·K), wall at 2 W/K, assumed). For 75 kW: −0.8 bar in 10 s; no liquid left after 133 s, the bottle at 8.8 °C; 5 s later, vapour alone gives 4.5 g/s, 85 % less. Forums speak of 80 to 120 s at 100 hp for this bottle, Holley of 7 to 10 quarter miles for a 125 hp kit. But the bottle is a single lump at equilibrium here: the clear pressure drop by the third pass that tuners report comes from a stratifying liquid, and is not in it. It refills at every engine change, or with the gauge's button.
- **Activation.** Wide-open-throttle switch (pedal at 95 %), rpm window from max(3000, 0.4·redline) to 97 % of the redline (makers advise against opening below 3000 rpm), combustion running. A constant flow gives a constant power, hence a torque in `1/ω`: 417 Nm at 3000 rpm on a 2 L that makes 194. The clutch stays the original one, at 1.6 times the original torque: it can slip.
- **The charge.** The liquid vaporises at the bottle temperature, then the vapour and the fuel take the mixture's: `ṁ_air·cp·(T3 − T) = ṁ_N₂O·[h_fg(T_b) + c_v·(T − T_b)] + ṁ_fuel·[L + c_fuel·(T − T_b)]`, with the fuel's latent heat read as a parameter. At equal pressure, the cylinder is shared between the moles: nitrous and fuel take air's place, and the cold gives some back. On hot_hatch_na at 6750 rpm, −27.5 °C, and the air admitted stays at 100 %: the two effects cancel, and the kit gives its power (+74.5 kW). Tuners claim 60 to 75 °F (33 to 42 K) less at the intake; here 47 K, for a 75 kW kit on a 2 L, large for this engine. The vapour's departure from an ideal gas (around 60 kJ/kg) is ignored: the cooling is rather underestimated.
- **Sound.** `EngineSound::setCharge` adds to the exhaust opening pressure what the charge adds to torque, at the ratio of `boostFill` (0.4 for 0.9 of torque). On `--scenario launch`, hot_hatch_na and 100 kW: 86.9 → 88.9 dB(A) LAeq, the car also going faster. **No listening has been done.**

### What is read, what is exposed

Read as parameters, at the reference values while the other subjects are not plugged in: `ChargeConditions` (`ambientK`, `ambientPa` from the atmosphere, `engineCoolantK` from the thermal model) and `ChargeFuel` (`latentJPerKg`, `stoichiometricAfr`, `lowerHeatingJPerKg` from combustion, `fullLoadLambda` from the ECU). Exposed for knock: `ManifoldCharge` (pressure and temperature at the manifold, water injected and still liquid, nitrous, oxygen in the oxidiser, air share), through `DrivingModel::manifoldCharge()` while driving and `steadyManifoldCharge(p, rpm)` on the sheet; and the pure functions `mixCharge`, `waterSpray`, `waterSaturationPa`, `nitrousSaturation`, `chargeCoolerSteadyK`. The production air-to-air cooler (finishing work): `airToAirCoolerFor`, `airToAirOutletK`, `benchCoolerOutletK`, `AirCoolerCore` (held by `TurboCharger`, `Supercharger` and `TwinTurbo`, which get the speed through `coolingAirMs`), `turboCoolerTorqueShare`, `turboCoolerOutletK`, `superchargerCoolerOutletK`, and `DrivingModel::airCoolerShare` while driving. On the site: `rf_charge_c`, `rf_charge_water_c`, `rf_water_gps`, `rf_nitrous_bar`, `rf_nitrous_kg`, `rf_nitrous_flow`, `rf_nitrous_refill`, `rf_nitrous_activation_rpm`; the bottle gauge and the charge under the manifold gauge. Tests: `tests/charge_air_test.cpp`, `web/tests/air-de-charge.spec.ts`; fingerprints `golden_charge_*`.

## The two-stroke

`EngineCycle::TwoStroke`: one firing per turn and per cylinder, ports in the liner instead of valves, and a sealed crankcase that draws in the fresh charge and then pushes it into the cylinder. `core/src/two_stroke.cpp`, copied for the drawing and the gas in `web/src/lib/twoStroke.ts`. The four-stroke goes through nothing in this section: the 29 earlier fingerprints did not move. `isTwoStroke(config)` exists in C++ and on the site; a rotary keeps its own cycle.

**The cycle: the only quantity that changes the counts.** Like the rotary, the two-stroke goes through `sweptCcPerTwoTurns` (twice the displacement) and `firingsPerTwoTurns` (twice the cylinders): torque (`bmepToNm`, p·V/2π), air flow, carburetor, consumption and torque ripple follow. In the sound, `firing` stays a two-turn cycle, with two firings per cylinder 360° apart: firing i and i + N belong to the same cylinder.

**Ports, by their height.** Piston travel follows the rod and crank, x/S = ½(1 − cos θ) + λ(1 − √(1 − sin²θ/4λ²)), with a rod two strokes long (λ = l/S = 2, assumed). A port of height h opens when x/S = 1 − h and closes symmetrically after bottom dead centre; the crankcase inlet, uncovered by the skirt, opens when `inletTravel` of the stroke remains before top dead centre. Heights grow with the redline, which needs the same flow area in less time (Blair's "time-area"): from 0.28 to 0.42 of the stroke for the exhaust, 0.17 to 0.24 for the transfers, between 4500 and 9500 rpm (assumed bounds, the order of a touring and a racing engine). On the preset (5000 rpm): exhaust from 107° to 253°, 146°; transfers from 124° to 236°, 112°; inlet 68.5° either side of top dead centre. Widths: 0.62 of the bore for the exhaust (the limit of a window a ring crosses without catching), 0.95 for all transfers, 0.6 for the inlet (assumed). The trapped ratio, counted from exhaust closing, is 1 + (1 − h)(ε − 1): 5.6 for a geometric 7.5 (Saab 96: 7.3; Trabant 601: 7.8).

**The integrated cycle.** `twoStrokeCycle` integrates one cylinder at a fixed 40 µs step over a few turns, with no filling constant: a zero-dimensional crankcase (ratio 1.35, assumed), its inlet column with its own inertia (30 cm: port, manifold and carburetor), transfers and exhaust port in compressible flow (discharge coefficients 0.65 and 0.7, assumed), the cylinder as mass, energy and fresh-air share, and the firing at top dead centre (the heat of the trapped fresh air, 3.0 MJ/kg of which 66 % stays in the gas, as on screen). At the port, the exhaust line: each constant-area stretch is a forward and a backward delay, and at each area change the wave splits, r = (A₁ − A₂)/(A₁ + A₂) (Kelly and Lochbaum); the open end returns it inverted (−0.95). The port pressure, p = p₀ + 2p⁻ + (c/A)·ṁ, and the flow, which depends on it, are solved together at each step (false position). The line is the sound's (`lineStretches`), with boundary-layer and turbulent friction losses (0.05 Np/m) instead of the wider ones of the sound response. Each engine keeps a 16-point table, from a tenth of the redline to 1.2 times it, computed once (13 to 30 ms) and cached for four engines.

**Scavenging.** Benson and Brandham (1969, seen quoted): a share x of the cylinder swept by perfect displacement, the rest by perfect mixing, and a share y of the flow going straight to the exhaust. In volume and at a single temperature, SE = (1 − y)Λ while (1 − y)Λ ≤ x, then SE = 1 − (1 − x)·exp(x − (1 − y)Λ). The integrated cylinder has a single temperature, so the displacement phase is counted on the burnt gas pushed out (a share x of what the cylinder held when the transfers open), not on the cold, dense air that came in. x = 0.5, as a 1991 SAE study recommends (911249, seen quoted); y = 0.12, assumed. What left last is nearest the port: when the returning wave pushes gas back into the cylinder, that comes first, with the fresh air it holds (memory degree by degree).

| Saab 96, 3 cyl. 841 cc | 1600 rpm | 3067 | 3800 | 4533 | 5267 |
|---|---:|---:|---:|---:|---:|
| Delivery ratio, stock line | 0.47 | 0.84 | 0.74 | 0.58 | 0.49 |
| Trapping efficiency | 0.67 | 0.53 | 0.56 | 0.60 | 0.66 |
| Trapped purity | 0.75 | 0.78 | 0.75 | 0.71 | 0.68 |
| Charging efficiency (fresh air / ρV) | 0.33 | 0.44 | 0.42 | 0.35 | 0.35 |
| Delivery ratio, expansion chamber | 0.54 | 0.94 | 0.91 | 0.82 | 0.73 |
| Charging efficiency, expansion chamber | 0.38 | 0.48 | 0.46 | 0.45 | 0.40 |

These efficiencies fall within the ranges published for loop scavenging (delivery ratio 0.5 to 0.9, trapping 0.5 to 0.8: Heywood, chapter 6; Blair), trapping at the low end.

**From charging to torque.** Indicated mean pressure = η × charging efficiency × ρ × LHV / (A/F)ₛ, with ρ = 1.2 kg/m³, 42.9 MJ/kg and 14.7 (a rich mixture burns no more than the air allows). η is the naturally aspirated four-stroke's indicated efficiency (0.405, the consumption's) times the ratio of the Otto cycles at γ = 1.3: 5.6 against 10.5, 0.80. Friction per turn is a four-stroke's of the same displacement without the valvetrain, a quarter less (assumed; 20 to 30 % in Heywood); engine braking is the crankcase alone pumping against the throttle, half (assumed). The flywheel is sized on the displacement, not the swept volume: twice as many firings, half as strong. On a carburetor, the throat loss takes density from the air entering the crankcase, and its pumping work.

**Part load and idle: misfires.** The throttle only passes a share `fill` of the full-load flow; scavenging follows the ratio of the two Benson-Brandham models, which keeps the full-load calculation at full load. At low flow the trapped charge is mostly burnt gas: below a purity of 0.30, with a triangular cycle-to-cycle spread of ± 0.12 (assumed), the spark no longer lights it. After a misfire, the cylinder keeps its mixture and the next scavenging tops it up, π' = 1 − (1 − SE)(1 − π): the next turn fires. This is the "four-stroking" of two-strokes at light load, and at idle one firing every two or three turns, the "ring-ding". `twoStrokeFiring` gives its average through the Markov chain of successive misfires; `DrivingModel` multiplies the torque by what the fresh air really gives (`twoStrokePartLoad`), and the idle control opens further.

| Scavenging purity | 0.75 (full load) | 0.40 | 0.27 | 0.15 (idle) |
|---|---:|---:|---:|---:|
| Turns that fire | 100 % | 100 % | 58 % | 36 % |

**Consumption.** When the petrol comes with the air (carburetor, port injection), what goes straight to the exhaust and what leaves after a misfire are lost: fuel = burnt / (trapping × share that burns). Injected into the cylinder (`Direct`), it arrives after the port closes: only misfires cost. The oil is mixed into the petrol at 1 to 50 by volume (Trabant 601) and leaves with it: no mixture flowing, no oil. CO₂ counts all the fuel, including the unburnt part, which would really be hydrocarbons: it is overestimated.

**Sound.** It is every engine's computation ("The exhaust pulse"), with ports instead of valves. The piston uncovers a port with rounded corners, 0.4 times its height (assumed): gently, then fully; its height and width are those of the cycle. During the transfer, the air coming in, warmed in the crankcase (335 K), takes the place of as much burnt gas and pushes it towards the exhaust, instead of the piston expelling its displacement over 240°. A cylinder's two firings share its pipe; with an expansion chamber, each pipe enters its own. The pressure at opening comes from the integrated cycle: what combustion adds there, relative to a four-stroke at valve opening, 0.54 (2.1 bar against 3.9). No valve seats; no rocker; the mechanical hash loses the valvetrain (−1.5 dB). Block at −2 dB (peak pressure of 35 to 45 bar instead of 70, −5 dB, but twice the firings, +3 dB, assumed), idle floor at −3 dB as on the rotary. Misfires draw from their own generator: the rest of the engine does not move. Each cylinder keeps the purity of its charge; a misfire opens the port on air that only has its own pressure, and strikes the block at a quarter.

Measured at held speed, preset, outside: 65 % misfires at 830 rpm and 0.15 load, 44 % at 0.3, none at 0.5. On the idle spectrogram, in 40 ms windows, the firing rate (41.5 Hz) comes with lines between its own, absent at 0.6 load; the stock line of the 80s body has a bump near 83 Hz that dominates the idle of both cycles. At 3000 rpm full load, the lines fall at 150, 300 and 450 Hz, an octave above the same engine as a four-stroke (75 Hz). Outside, at 3000 rpm and full load: 75.6 dB(A), 66.4 as a four-stroke, 80.3 with the expansion chamber. **Listening remains to be done.**

**The expansion chamber (`Exhaust::Expansion`).** Its geometry, per cylinder: a header 1.1 times the port's equivalent diameter, a diffuser up to 2.75 times it (Blair: 2.5 to 3.25), a belly, a baffle cone down to a stinger 0.6 times the header (Jennings: 0.58 to 0.62) and 12 of its diameters long, then a small packed silencer of ten times its area and a tail (assumed: a car needs a silencer). The tuning comes from the speed of sound of the hot gas, c = √(γRT) = 501 m/s at 650 K (assumed; Jennings counts 1700 ft/s, 518 m/s): the blowdown peaks when the transfers open, and the middle of the baffle cone must return it while the exhaust port is still half open, 2L = c × travel / 6N, at rated power speed (0.88 of the maximum). Jennings's rule, which returns the wave at closing itself, put the peak 25 % below the target in the integrated cycle: the almost-closed port lets nothing be pushed back. The length shares (header 0.27, diffuser 0.38, belly 0.17, cone 0.36, the latter counted for half) are assumed. The diffuser sends back a suction during scavenging, which draws more air into the crankcase; the baffle cone, an overpressure that pushes the fresh charge back before closing. On the preset: 0.27 m of header, 0.39 of diffuser, 0.17 of belly, 0.37 of cone, 38, 104 and 23 mm diameters.

The sound response is computed from this geometry with the same transfer matrices as the other lines (`ExhaustLine::computeExpansion`), the cones in eight and six steps; N chambers in parallel make one tube of N times their area, same lengths, hence same tuning. On a four-stroke (only the CLI allows it), the chamber is tuned on the valve, from 20° after opening to 30° before closing, and breathes like a sport line: the valves close the cylinder before the wave pushes anything back. Pops leave it like a sport line (`POP_JOULES`, the turbo's line factor).

| Preset (Saab 96 as 3 cyl. 841 cc, 813 kg) | Torque | Power | 0 to 100 km/h | 90 km/h | WLTC | Oil, 90 km/h |
|---|---|---|---|---|---|---|
| Stock line | 55.5 Nm at 2900 | 20.1 kW at 3800 | 33.1 s | 7.73 L/100 | 11.77 L/100 (22.9 km of 23.3) | 1.5 L/1000 km |
| Expansion chamber | 60.9 Nm at 3050 | 26.1 kW at 4900 | 26.2 s | 7.93 L/100 | 12.14 L/100 | 1.6 L/1000 km |
| In-cylinder injection | 60.3 Nm at 3050 | 22.2 kW at 3800 | 28.5 s | 4.66 L/100 | 6.25 L/100 | 0.9 L/1000 km |
| Same engine as a four-stroke | 62.9 Nm at 2600 | 24.5 kW at 4550 | 25.9 s | 4.94 L/100 | 6.25 L/100 | 34 mL/1000 km |
| Saab 96, 1960-1966 (Saab museum, read) | 79 Nm at 3000 | 38 hp (28 kW) at 4250 | 0 to 97 km/h in 25.6 s | 32.3 mpg tested | | |

The model reads 28 to 30 % below the Saab in torque and power, and below the same engine as a four-stroke, when real two-strokes of the time did better per litre. The computed trapping at peak torque (0.53) is at the low end of a loop-scavenging range; the trapped ratio of 5.6, the 0.12 short-circuit and the port widths are assumed; nothing was tuned to match the Saab. The best point of the map (492 g/kWh, at low speed, 267 as a four-stroke) and the 90 km/h consumption (7.7 L/100, against 32.3 mpg, 7.3 L/100 in US gallons or 8.7 in imperial gallons, the source does not say) show the short-circuit loss: injected in the cylinder, the same petrol goes 40 % further, of the order direct-injection two-strokes claimed (Orbital, from memory). In the WLTC, the preset does not keep up with the end of the cycle (22.9 km of 23.3): 20 kW cannot hold 131 km/h. Idle: 1.0 L/h.

**Reed valves (`reedValves`).** Piston-port intake stays open as long after top dead centre as before it: at low speed, the crankcase spits back through the carburettor part of what it took. A reed box replaces it with petals that open when the crankcase draws and close when it pushes. It frees the skirt for more transfers (1.4 bores wide instead of 0.95), and the crankcase can squeeze harder (1.5 instead of 1.35). The petals lift from 2 to 9 kPa of depression, 0.4 ms late, and leak 2 % once closed. All these figures are assumed, within common ranges: no measurement was found on a 50. On `scooter_50`: 4.1 Nm and 2.8 kW, against 3.6 Nm and 2.5 kW without reeds (`--reed 0`). Off by default, they change nothing, bit for bit. The on-screen gas has the same petals, and the engine view shows them move.

**The cold.** The crankshaft turns on rolling bearings, and there is no oil in the bottom of the crankcase: the cold only thickens the film of the skirts, at the temperature of the metal, which warms up much faster than a sump of oil. Before this fix, a cold two-stroke dragged a car's plain bearings and oil: at full throttle after a night at 20 °C, the scooter was only at 48 km/h after 30 s, against 55 now. Three fingerprints of the triple change with it; between the two renders, the level only moves by 0.1 dB and the octaves by 0.43 dB at most.

**Special cases.**
- **The diesel two-stroke** (Detroit Diesel, uniflow-scavenged by a Roots blower with exhaust valves) is not simulated: its scavenging does not go through a crankcase, nor its ports through the piston alone. `coherentTwoStroke` (C++, CLI and WASM) and `coherentConfig` (site) bring a diesel two-stroke back to petrol, as on the rotary.
- **The supercharged two-stroke**: under a turbo alone, nothing would scavenge the cylinder at start-up, the turbine having no energy yet (EMD locomotive diesels drive their turbo through gears for this). A blower pushing the crankcase would change the whole scavenging calculation, with no source to calibrate it. Both go back to natural aspiration, with a note in the panel.
- **At most six cylinders**: each fires twice in two turns, and the sound counts at most 12 firings per cycle. A cross-plane crank means nothing here: it goes back to a V.
- Cam, variable timing, rockers and springs mean nothing: the base already hides the valvetrain, and `valvetrain()` returns the stock double cam, which goes through no valve calculation.

**On screen.** The gas (`GasNetwork`) computes each cylinder and its crankcase, a zero-dimensional volume that follows the piston, with the three ports it uncovers and the same coefficients as the C++ cycle: you see the crankcase rise above atmospheric with the piston down, the mixture pass through the transfers, and fresh mixture reach the outlet. The expansion chamber there is tuned on the engine (`expansionSections`), its cones in a few steps of at least 3 cells; `EXHAUST_LINES.expansion` is only the preset's, for drawing. The gas view draws its cones as slopes. The blue smoke is the diesel's soot tracer, tinted blue: thicker as the leaving gas is fresher (oil only half burns in the trapped charge, assumed). The car draws the chamber at its real size under the floor.

**What stays simplified.** At the inlet, the piston skirt or reed valves, no rotary disc. No freewheel (Saab two-strokes had one, so that oil arrived with the foot off). Oil lubricates nothing in the calculation: without mixture, nothing seizes. The other cylinders' pulses do not travel in the integrated cycle's line: each only has its share of the common line. The wave is linear: the higher speed of large amplitudes is not there. The minimum purity and its spread are assumed, and listening will tell whether the ring-ding comes out. Sources read: the Saab museum sheet (saabmuseum.com, Saab 96 1960-1966), the Westsächsische Hochschule Zwickau sheet (Trabant P 601: 594 cc, 72 × 73, 26 PS at 4240 rpm, 7 L/100 km, 620 kg), English Wikipedia (Trabant 601: 54 Nm at 3000 rpm, ratio 7.8, 1:50 mixture). From memory or seen quoted: Benson and Brandham (1969), Blair (*Design and Simulation of Two-Stroke Engines*, 1996), Jennings (*Two-Stroke Tuner's Handbook*), Heywood (1988), SAE study 911249.

## When settings meet (2)

The twelve engine topics together: architectures, atmosphere, thermal, combustion, ECU, injection, cam, pushrods, boost control, twin turbo, charge air, two-stroke. Here, only what exists once they meet. At the defaults nothing changes: the 29 original fingerprints and the presets stay bit-exact (except the Cadillac, see below). Eight topic fingerprints change, each explained in `CMakeLists.txt` (at integration; the finishing work then changes 62 of 76, see the fingerprints' header). The tests are in `tests/jonctions_test.cpp` (eight more cases, each counter-tested by removing what it protects) and `web/tests/jonctions.spec.ts`.

### What is connected

**The day's air.** The radiator is sized in reference air and crossed by the day's (`ThermalSpec::airPressureRatio`). A spring wastegate holds a relative pressure, the ECU an absolute one, capped by the wheels' speed as a pressure ratio (`boostTargetPa`, `BoostControlInput::ambientPa`): at 3000 m, the spring aims at 2.0 bar absolute, electronic control at 2.31 up to 4100 rpm, then 2.03 at 5900, the shaft at its speed limit. The air-to-air intercooler cools towards the day's air (the ε-NTU core, `AirCoolerCore`). The cam cycle and the twin turbo's shafts read it too (finishing work). The knock map reads a naturally aspirated engine's pressure; temperature already reaches it through the intake air. Everything sized once (turbo, supercharger, gearbox, clutch, shift map, boost calibration) is sized in reference air (`withReferenceAir`).

**The knock map** is built as soon as anything it reads changes (`knockConditionsStock`), not only the combustion: the air, the cam (intake closing), direct injection (how much more its vaporisation cools than port injection), the ECU's advance and the charge air (the manifold charge). A 45 °C day brings it closer to its limit; the stock map, set in reference air, does not move. Finishing work: it is tabulated at 90 and 20 °C coolant, and the driving model reads the thermal network's coolant in it.

**The ECU's advance.** On a four-stroke spark engine, the torque the advance offset changes comes from the knock map alone (`ecuAdvanceInKnockMap`): it starts from the real stock map, retarded from best torque where knock bounds it, where the ECU assumed best torque. Finishing: that map's cycle gave its best work about 9° earlier than its best-torque criterion, and the ECU costed the offset by a 68° parabola: +6° gained 1.6%. A single model now says both, the cycle with its wall losses (see "Best torque, and what a deviation costs"); the ECU takes the published correlation it matches (Ayala, Gerty and Heywood). Above 3500 rpm the stock map sits at best torque: ±6° cost 1.5% of power there (naturally aspirated 2.0: 194.1 → 191.4 Nm at +6°, 191.5 at −6°; 117.8 → 116.0 and 116.1 kW). Lower, it is bounded by knock: the margin drops to −4.0° at +6° (−2.3° on RON 98), and the sensor takes advance back under load. Fuel follows the air, and no longer counts the advance a second time in the efficiency. What the sensor takes away, `ecuAdvanceDeg` reads. The spec sheet (`rf_knock_margin_deg`, `--knock`) reads that same map.

**Thermal.** Finishing work: the network always acts, warm or cold, through the gap to 90 °C coolant and 100 °C oil. The coolant drives the film of port injection and carburettors, the ECU's enrichment (one law, `coldEnrichment`), the knock map and the wall that warms the trapped air (`trappedAirK`, now the coolant rather than the metal); the oil, friction. While the coolant is below 70 °C, fast idle keeps the starting authority (0.8 of the fill, against 0.45 when warm): capped as when warm, it could not hold the low-compression Cadillac's cold oil. After a warm start, fuel use stays within 0.5% of the engine held at the reference.

**Vaporisation** is counted once: the chosen fuel gives the latent heat (`fuelPropertiesOf`), the fuel system the share taken from the air (`mixtureAirShare`: 0.5 for a carburetor, 0.2 for port injection; direct injection has its droplet calculation). Combustion, direct injection (`injectedFuelOf`), charge air and the knock map read the same figures. Before, combustion took 0.15 for every fuel system, and injection 305 kJ/kg for every petrol, ethanol included.

**Twin turbo.** One turbine per head: a W counts two (`architectureOf`). The shared intercooler is the ε-NTU core, and the shafts draw the day's air (finishing work). Electronic and by-gear boost control drive both wastegates (or the vanes) through a single solenoid, calibrated on the twin-turbo bench (see "Two turbos: one solenoid" in "Boost control"); a twincharger only reads the target. By gear, the W12's target drops by 0.29 bar in first, and its two shafts follow it.

**The two-stroke.** The set ratio is its geometric ratio (7.5 stock): it changes the trapped ratio the exhaust port leaves, and combustion does not count it a second time (`compressionEfficiencyShare` is 1). The knock map compresses from port closing. At 9:1, torque gains more than 3 %. Six cylinders at most, and no VR, W or cross-plane crank: they fall back to a V.

**Cam and pushrods.** Valve float reads the cam profile (lift and duration, those of the high profile on a two-step). The limiter stays set on the stock cam's float: a wild cam floats before it. No preset is affected: their stock cam floats at least 9 % above their redline. A two-step cam's switch reads valve float.

**Charge air** reads the chosen fuel and the ECU's mixture.

### Double counts

- **Vaporisation**: one function, above. Water injection adds on its own: it is water.
- **Particulate filter**: `kDieselFilter`, in the exhaust line, was a diesel's turbine and the mass of its line, not a filter: it stays. The computed filter (`ParticulateFilter`) adds its resistance (`filterResistance`): 61.2 → 61.0 dB(A) on the diesel at 2500 rpm.
- **Trapped air**: the wall (atmosphere) warms the air leaving the intercooler (charge air), once: `trappedAirK` reads the manifold charge, already cooled.
- **Efficiency**: compression ratio (combustion), advance and mixture (ECU), direct injection's filling gain and the cam multiply, each a distinct effect. The advance no longer goes through the ECU (above); on a two-stroke, the ratio is only counted by its cycle. Pumping is counted once, in friction (`pumpingTorqueNm`), plus the filter's back-pressure; the cam compares indicated mean pressures in the same air, and EGR only acts at part load.

### What is not connected, and why

- The under-bonnet heat read by the charge air (air-to-water loop) stays that of a warm engine.
- A stock engine's knock map is not computed, so overheating does not make it knock ("Engine temperatures").
- Gas heat reads the advance through the ECU's correlation, which the knock map's cycle matches within a point; the fuel spec sheet takes the map's full-load share at every load.
- The fuel's volatility in the port-injection film stays that of petrol.

### Where they meet, in figures

Re-measured on the merged code of the finishing work (peaked tyre, warm-engine thermal network, ε-NTU air-to-air core, Woschni cycle), except the marked rows, which keep the measurement of their topic's branch. Spec sheet: `revforge-render --out none --scenario idle --seconds 1 --fuel 1`; knock margin: the smallest of the `--knock 1` table.

| Meeting | Measurement |
|---|---|
| E85 and direct injection, turbo 2.0 at 11:1 | RON 95: 358 Nm, 194 kW, margin −4.4°; E85: 403 Nm, +3.2°; RON 95 direct: 389 Nm, −2.2°; E85 direct: 463 Nm, 252 kW, +12.1°. Direct injection gains 2.2° on RON 95 and 8.9° on E85: three times the latent heat, one and a half times the fuel. At integration, before the Woschni cycle: −6.4°, +2.9°, −4.0° and +12.7°. |
| Cold start at altitude (city car, WLTC) | At sea level, 6.76 → 6.90 L/100 (+2.1 %); at 2500 m and −10 °C, 6.17 → 6.52 (+5.7 %). |
| Thermal and knock (city car at 13:1, flat out in fourth; thermal and air alone) | The sensor takes 7.1° warm, 4.7° right after a cold start (coolant around 25 °C). The stock map would start knocking from 94 to 100 °C coolant at full load. |
| Air-to-air and speed (turbo 2.0, peak power) | At equilibrium (thermal and air alone): −10.9 % torque at a standstill, −2.5 % at 50 km/h, +0.1 % at 100, +1.4 % at 150. A standing start with a cold core: 0-100 km/h in 6.57 s, against 6.82 with the former law on the driving work alone; 20 s after a first start, the charge is 3.6 K warmer at 1.5 s. |
| Cam and day's air (two-step 2.0; thermal and air alone) | The switch moves from 5178 rpm to 5555 at 45 °C and 4963 at −20 °C; at 3000 m, it stays put. |
| Wild cam and stock springs (2.0, redline 7300) | Float at 8140 rpm stock; 12.5 mm over 200°: 6490 (−11 %), below the limiter; stiff springs: 7394 (+1.3 %); two-step: 8752. Nothing in the finishing work touches it. |
| Sequential twin and electronic control (3 L V6, 1 bar, third-gear tip-in from 2000, then 3000 rpm) | 90% of boost in 1.43 and 0.78 s in parallel, 0.69 and 0.52 s sequential; with the solenoid calibrated on both turbos, the sequential pair overshoots by 0.12 and 0.15 bar at staging (0.23 and 0.22 with the wastegate law), the parallel pair by 0.07 and 0.06 bar. On the boost-control branch: 0.155 bar sequential, 0.11 parallel; 0.49 with a single turbo's PID. One turbo (1.75 s) and the twincharger (0.43 s) were not re-measured. |
| W16 with parallel twins | Same equilibrium (1306 Nm, against 1321 on one turbo); 0-100 km/h in 4.11 s against 4.03 on one turbo (4.33 and 4.18 before the spin rule): its four wheels go past the tyre's peak, and the spec sheet's tester holds that peak in both cases (3.61 against 3.82 s at integration, with the former tyre). |
| Two-stroke at altitude | 56.5 Nm and 20.2 kW at sea level; at 2000 m, 43.1 Nm (−24 %, while the air loses only 22 %) and 15.3 kW: 100 km/h is no longer reached; 7.72 → 7.14 L/100 at 90 km/h. |
| Nitrous and a race cam (2.0, 75 kW) | 194 → 417 Nm, 118 → 192 kW; 280° cam alone: 173 Nm, 116 kW; both: 375 Nm, 189 kW. |
| Launch control and twincharger (turbo 2.0, without slip control) | 0-100 km/h: 6.57 s; launch at 4500: 6.86; twincharger: 6.03; both: 6.82. At release, the still-cold core leaves enough torque for all four wheels to spin (κ = 2): first gear runs out at 30 km/h, and launch control lost time. The gearbox now takes second only once the wheels have gripped again: launch 6.15, both 6.15. With sport slip control: 6.57 and 6.21 s. At integration, with the former tyre: 6.86, 6.13, 6.35 and 6.15. |
| Altitude and boost control (turbo 2.0, 3000 m) | Spec sheet: 364 → 309 Nm with the spring, 328 Nm with electronic control, which aims at the absolute pressure; 0-100 km/h in 8.34 s with the spring, 8.24 with electronic control. |

### The rest

- **Cadillac**: its published ratio (5.35) was outside the range; the range now goes down to 4:1, and the preset takes it. 456 Nm and 138 kW, against 367 to 432 Nm and 123 to 138 kW published (578 Nm and 179 kW at 10.5). After a cold start it held its idle at 5 °C, not at 0 °C; since the finishing work, it holds it at −30 °C ("The cold start").
- **`decideShift`**, changed by the two-stroke: the fingerprints of the journeys, launch control, flat shift and `by_gear` stay bit-exact.
- **Twin turbo and anti-lag**: the C++ ignores anti-lag and the remote pipe on twin turbos, a twincharger or vanes; `coherentConfig` brings them back to their defaults, and the panel says so, along with boost control's target-only role.
- **Merging the finishing work** made the tyre, the warm-engine thermal network, the ε-NTU air-to-air core and the Woschni cycle meet. Fixed in the model: the full manifold at the start only applies after a cold start (the network also acts on a warm engine); `turboSteady` opens the wastegate when the wheels are what limits, even when the bisection stops past their limit (5 bar before the turbine at 3000 m otherwise); the boost-control calibration bench waits for the pressure to settle, core stabilised (at 2600 rpm it read twice the equilibrium slope); a supercharger's sizing is kept from one step to the next (ten times slower otherwise). Four tests the meeting contradicted changed conditions, thresholds unchanged: a knock test's gear changes read the car's speed (the wheels spun at the start, and the engine stalled in second); holding the gear in a corner is measured with the engine held at its warm reference (the oil at 112 °C near the maximum speed triggered the speed protection); launch control and heat soak are measured with sport slip control. Three other failures were explained before the full check. Air-injection anti-lag (`anti_lag_test`) held 0.98 of the boost with the foot off, and the engine no longer braked (+1.6 Nm): the ε-NTU core, more effective than the former law at a third of its flow, makes the charge 3.7% denser, enough for compressor, flame and turbine to hold the pressure up to the opening of the turbine valve. It lacked the boost limit of ECUs (see "Anti-lag"); counter-test: without it, the test fails. Heat soak expected 2 K on every engine, and the supercharged V8 kept 1.99: the core keeps the heat the compressor brings it, and the Roots only compresses to 53 K above the air, against 81 K for the turbo the 2 K were set on. The expectation now follows that heat, at the same share (1.30 K for the V8); counter-test: a core a hundred times lighter makes all three engines fail. On the site, "the chosen mode changes the speed where the gearbox shifts" (`modes.spec.ts`) is measured on the city car: at half pedal in first, the 115 kW compact asks 5.85 kN of its front axle for 6.3 kN of grip, load transfer included; it passes the tyre's peak as the clutch closes, keeps only 0.76 of the grip while spinning, and the gearbox then waits for the speed before shifting up, whatever the mode. It is the tyre, not the robot; counter-test: on the compact, Eco shifts at 3780 rpm and Normal at 3611.
- **On screen**, the knock row (`Dynamics`) shows as soon as the map is built, with the same conditions as `knockConditionsStock`.

Listening remains to be done: the knock of +6° of advance (`--preset hot_hatch_na --advance 6 --scenario turbo`), E85 with direct injection (`--preset hot_hatch_turbo --compression 11 --grade e85 --fuel-system direct --scenario turbo`), the Cadillac at its ratio (`--preset v16_cadillac --scenario lap`) and the cold start at altitude (`--preset city_14 --start cold --altitude 2500 --ambient -10 --scenario start`).

## The motorcycle and the single-seater

Two machines the model could not make: a one-litre sports bike that revs to 14,000 rpm, and a Formula 1 car. No piece of the simulator is written for them. They called for four engine settings, an extended friction law and two open bodies, all of them available to any engine; the five presets (`bike_four`, `bike_crossplane`, `bike_supercharged`, `formula_v6`, `formula_v10`) only adjust those. By default nothing runs: the fingerprints of the cars have not moved by one bit.

### The engine settings

- **Crankpins at 90°** (`crossPins`, `--cross-pins`). An in-line four has its crankpins in one plane: the middle pistons rise while the others fall, and it fires every 180°. Set at 90°, the order is 1-3-2-4 and the intervals are 270, 180, 90 and 180°; on a twin, 270 and 450°. The architecture says so (`crossInline`, `architecture.cpp`), and the sound comes from that table, as for a VR or a W. What you hear: at 6,000 rpm, orders 0.5 to 1.5 go from 20 dB below order 2 to 12 dB above it.
- **The idle speed** (`idleRpm`, `--idle`, 500 to 5,000 rpm; 0, the one of the displacement). A long cam and a light flywheel cannot hold 900 rpm. A torque converter, if one is fitted, stalls at twice that at least.
- **The rotating mass** (`flywheelPercent`, `--flywheel-mass`, 15 to 200%). Flywheel, clutch and crankshaft, against a car engine of that displacement. At 30%, the bike goes from idle to 9,000 rpm in 0.33 s in neutral, against 0.66 at 100%.
- **The pneumatic return** (`valveSprings: pneumatic`). A nitrogen cylinder instead of coils: a fifth of the moving mass of the spring and its retainer (assumed). Sized with the same margin as a steel spring, it holds the same speed while pushing less, and the cam rubs that much less. The model does not know that a steel spring surges around 19,000 rpm: it does not forbid what no manufacturer would do.
- **The electric turbo** (`electricTurboKw`, `--electric-turbo`, on a single turbo). A motor on the shaft, in the same power balance as the turbine and the compressor. On the throttle it pushes as long as pressure is missing; off the throttle, engine high, it holds the shaft at 62% of its rated speed (assumed). On the V6, 80% of the pressure is back in 0.35 s with 60 kW, in 0.99 s without.

### Friction beyond 9,500 rpm

The friction law is fitted on road engines, where stroke and speed go together. An engine only goes beyond 9,500 rpm with a short stroke, and then the rings, the skirt and the big end do the rubbing: piston speed counts, no longer engine speed. `frictionKrpm` moves from one to the other between redlines of 9,500 and 12,000 rpm, against a stroke of 86 mm. At 19,000 rpm the original law gave the V10 14 bar of friction, more than its brake mean effective pressure of 11.8 bar; it now has 4.4. No engine below 9,500 rpm is touched.

The advance an engine wants also grows with speed: the knock map went up to 50°, it now goes up to 65°, since the V10 wants about sixty at its limiter.

### In the open air

`Body::Motorcycle` and `Body::Formula` have an `OpenBody`: the head of the rider, the outlet, the intake and the engine are where the machine has them, from the rear axle. No cabin, no bonnet: the seat is a place in the open air, insulation and windows change nothing there, and the engine radiates bare. The engine has a single place, and the driven wheel is at the rear.

| | Motorcycle | Single-seater |
|---|---|---|
| Cd·A | 0.33 m² (rider tucked in) | 1.56 m² |
| Downforce (−Cl·A) | 0 | 4.88 m², 45% at the front |
| Wheelbase, length | 1.42 m, 2.07 m | 3.60 m, 5.50 m |
| Centre of gravity | 0.62 m, rider included | 0.30 m |
| Tyres | sport (17 inch) | slicks (1.60 times the grip of the stock tyre) |

These are orders of magnitude, not the measurements of one given model. The drag, the downforce and its split are those of the lap time simulator of the Technical University of Munich (TUMFTM/laptime-simulation, `F1_Shanghai.ini`, read), and so is the shape of the single-seater's tyre (`TyreShape::Racing`): it loses less grip under load than a road tyre, and the wider rear holds 18% more than the front.

**The wheelie.** On a bike, the front wheel leaves the ground before the rear wheel spins: F = m·g·(front share)·wheelbase/height, 11.2 m/s² here. Beyond that, the one-dimensional model has nothing useful to show; the rider doses. `riderThrottle` holds the pedal at 95% of that limit, and so does the clutch at the start. That is what bounds the 0-100 km/h of the three bikes, not power.

**Downforce.** It grows with the square of speed and loads the driven wheels: it equals the weight of the single-seater around 185 km/h. On a car it is zero, as before.

**The start of a racing engine.** The clutch slipped up to 25 km/h; at 19,000 rpm and with a long first gear, closing it there emptied the flywheel into the wheels. Above a redline of 9,500 rpm, it slips until first gear has caught up with the engine.

**Anti-stall.** A racing engine pulls next to nothing below its idle: braked hard, the V10 died. Below 70% of idle, an automated gearbox now opens its clutch completely, and the throttle opens as much as when starting. The rule holds for every engine; no existing fingerprint has changed.

### Against the real ones

Power and 0-100 km/h as measured by the sheet. The published figures are those of comparable machines: an order of magnitude, never a target. Those of the Formula 1 cars and the cam of the bikes were read, the others are from memory.

| Preset | Torque | Power | 0 to 100 km/h | Published (comparable machine) |
|---|---|---|---|---|
| `bike_four` | 127 N·m at 9,600 rpm | 143 kW at 12,100 | 3.29 s | 131 kW at 12,000, 3.0 to 3.2 s |
| `bike_crossplane` | 127 N·m at 10,200 | 151 kW at 12,850 | 3.29 s | 147 kW at 13,500 |
| `bike_supercharged` | 146 N·m at 11,950 | 183 kW at 12,000 | 3.53 s | 170 kW at 11,500, 2.9 to 3 s |
| `formula_v6` | 463 N·m at 4,150 | 459 kW at 10,600 | 3.31 s | 575 kW at 11,400 (TU München), 2.6 s |
| `formula_v10` | 362 N·m at 16,950 | 685 kW at 18,400 | 3.19 s | about 700 kW at 18,700 (Honda RA005E, 2005) |

- **The V6 is bounded by its fuel, like the real ones.** At 100 kg/h its power only depends on what it draws from each gram: lean burn (λ 1.4), a passive prechamber, 13:1. It draws 38.5%, where the published 575 kW call for 48: it is 20% short of power. The rules allow 18:1, which those engines come close to; at 14:1 this one already knocks. Nor does it have the 120 kW electric motor the real ones carry on the crankshaft. Before this limit it gave 730 kW, far too much.
- **The V10 is within 2%.** It was a fifth short of its power, for three reasons: its trumpets were cut too short, its filter breathed the hot air of a bonnet it does not have, and its walls took as much heat from its gases as on a slow engine ("Compression ratio"). Its cam is now that of a real one (316° and 13.5 mm, 13:1: Honda RA005E, *Grand Prix Engines*, note 121, read). Nothing else is set for it.
- **The bikes have the cam of a real one** (244° at 1 mm, 8.9 mm: Honda CBR1000RR 2004, the manufacturer's sheet, read), and give 2 to 9% too much. Their ignition is 4 to 5° behind the stock map, which would make their 12 to 13:1 ratio knock at low revs.
- **The supercharged bike starts more slowly** than its published 3 s: it is heavier, its first gear is longer, and its power comes high.

### The sound, against recordings

Three motorcycles and a hybrid V6 Formula 1 from a sound bank, measured and never copied. The gap is the mean of the level differences, per octave and then per crankshaft order, at the same speed.

| Preset | Difference by octave | Difference by order |
|---|---|---|
| `bike_four` | 4.0 dB | 6.5 dB |
| `bike_crossplane` | 9.2 dB | 6.4 dB |
| `bike_supercharged` | 2.6 dB | 6.0 dB |
| `formula_v6` | 7.2 dB | 8.0 dB |
| `formula_v10` | — | — |

The recording of the bike with crankpins at 90° is cut above 2 kHz, hence its gap per octave. The V10 was compared with nothing, for want of a recording. **None of this replaces listening.**

### What is missing

- The one-dimensional model of the site and of the command line neither leans nor wheelies: the vehicle brick does ("The motorcycle on the road").
- A Formula 1 car does not start cold: hot water is run through its block before it is fired. The trials therefore only start it at 20 °C.
- The chain makes no noise, nor does the dry clutch. The gearbox is sized like a car's, and whines with those teeth.

## The motorcycle on the road

The vehicle brick ("Vehicle dynamics") can also carry a motorcycle and a single-seater. The single-seater is a car: four wheels, other values. The motorcycle called for a model of its own, in `core/src/motorcycle.cpp`, behind the same interface: the host's body with six degrees of freedom, the same 1 ms substeps, the same TMeasy tyre, the same powertrain. A car does not run one line of it.

**Nothing holds it up.** There is no roll spring, and no angle decided in advance. A rider sits on it, and has only what a real one has: the handlebar, their upper body (45 kg), a foot on the ground at walking pace, the throttle and the brakes. If they did nothing, it would fall.

### The machine

- **The fork** is raked by 24° and pivots; its offset gives 10 cm of trail. The bar has its inertia, its damper and its stop. The road turns it through the trail, the wheels through their gyroscopic effect.
- **The tyres are round**: their crown radius (60 mm at the front, 92 at the rear) moves the contact when it leans. They turn mostly by their camber (0.95 per radian and per newton), and slip by a few degrees only.
- **The two suspensions** are those of the brick, without anti-roll bar or roll centre. The swingarm has full anti-squat (100%), and the fork dives freely.
- **The two wheels are the front left and rear left contacts** of the interface; the right-hand wheels follow them, without load. A host therefore casts the same four rays, and two are of no use to it.

The values are those of a one-litre sports bike, **from memory**: *Motorcycle Dynamics* (Cossalter) and the article by Sharp, Evangelou and Limebeer (2004) could not be read again. Two figures come from a source that was read: the bar torque of a professional rider on a simulator, from −80 to +60 N·m (BMD 2016, Soton 411611), and an average deceleration of 0.80 to 0.86 g on the front brake, at the limit of going over the bars (SAE 2019-01-0426).

### The rider

The command is not a bar angle but **a lean** (`steeringWheelRad`, positive to the left); the aids for the stick and for keys give it, up to what grip and the footpeg (56°) allow.

- **To go left, they push left**, so steer right for an instant: the contact moves to the wrong side under the bike, and it lies down. From one side to the other (45° to −40°) it takes them 1.5 s at 100 km/h.
- **In a bend**, the lean is that of balance, tan φ = v²/(g·R), corrected for the round tyres and for their body, which they move to the inside.
- **At walking pace**, they turn the bar to the angle of the bend; below 3.8 m/s they put a foot down, and carry the bike on their leg. Leaning too far for their speed, they add a little throttle and let go of the brake.
- **In reverse**, they push with their feet.

### Wheelies, and the opposite

Nothing is written to make it wheelie: when the push passes above the centre of gravity with more moment than the weight, the front wheel rises. The `REVFORGE_AID_STABILITY` aid closes the throttle to keep it low, and holds the rear one the same way under braking. Switched off, a wide-open throttle goes over backwards, and full braking over the bars.

`revforge_vehicle_set_rider_shift` moves their weight. **Back**, on the throttle, the aid lets the front wheel rise to about 30° and holds it there: 17° from a standing start, where the wheel does not yet turn fast enough to keep the bike upright, and 34° from 40 km/h. For this, the automatic box goes down to the gear that pushes the most (`setEager`): they can wheelie from 90 km/h. Until they have the lean they want, they leave a quarter of the weight on the front wheel: a wheel that skims the road turns nothing. In the air they balance with their body and the gyroscope of the front wheel. **Forward**, they keep the wheel down, and let the rear one rise under braking.

### Falling

Beyond 68° to the side, 80° backwards or 62° forwards, or on a blow that changes its speed by 5 m/s in one step, the bike is down (`REVFORGE_RIDER_FALLEN`): the rider lets go of everything, until the host stands it up again with `revforge_vehicle_place`.

A player on a keyboard presses fully and lets go at once. The throttle and the brake lever therefore have the slowness of a hand, all the more when the bike leans; leaning, the brake only takes what grip is left; and the rear wheel keeps a little of its load under braking, unless their weight is forward. Throttle closed, if engine braking would make the rear wheel slide, the slipper clutch lets go a little, and the ECU keeps the engine at the wheel's speed. Weight back and throttle wide open, engine too low, they kick the clutch: the front wheel is at 20° in about a second, even from 27 km/h. Without this, it fell every 22 s under keys pressed at random.

### What is measured

| Trial | Measured | Reference |
|---|---|---|
| 0 to 100 km/h, `bike_four`, `bike_crossplane`, `bike_supercharged` | 3.33, 3.33, 3.57 s | 3.29, 3.29, 3.53 s on the data sheet |
| Strongest acceleration | 9.8 m/s² | 11.2 m/s², where the front wheel leaves the ground |
| 100 to 0 km/h, aids on | 42 m, 0.97 g once the brake is squeezed | 0.80 to 0.86 g on average on the front brake (SAE) |
| 200 to 0 km/h | 145 m | — |
| Balance | upright and leaning, 8 to 300 km/h, host at 60 and at 120 steps per second | — |
| Random keys (throttle, brake, steering), 8 simulated hours on flat ground or on a slope | no fall | — |
| The same, on a very bumpy road, 4 h | 2 falls | — |
| Random keys, weight keys included, on flat, sloped or bumpy ground, 5 h | 42 falls, one every 7 min (31 on the same rides with the previous cams and tyre) | — |
| Turning fully, throttle wide open, just as the front wheel lifts (1,296 trials from 20 to 100 km/h) | keys: no fall; stick: 2; without steering aid, the full command at once: 8 | — |
| A kerb of 3 to 5 cm taken leaning up to the limit, from 80 to 200 km/h | no fall in 216 crossings | — |
| `formula_v6`, 290 to 0 km/h | 101 m | — |
| `formula_v10`, 290 to 0 km/h | 91 m | — |
| `formula_v6`, `formula_v10`: fast bend, at 220 and 215 km/h | 3.6 and 4.2 g | 4.5 to 6 g from 250 to 290 km/h |
| `formula_v6`, `formula_v10`: 45.72 m circle (`--scenario skidpad --seconds 240`) | 2.3 and 2.6 g | — |

These trials do not say what riding it feels like: only trying it, on a keyboard or a gamepad, does.

### The scooter

The same model, with other dimensions (`Body::Scooter`, preset `scooter_50`): a 1.16 m wheelbase, 10-inch wheels, 150 kg with its rider, the engine and gearbox on the swingarm, 26.5° of rake and 8 cm of trail. The rider sits upright, feet on a floorboard that touches down at 40° of lean; they hardly shift their weight, and their moves on the handlebar are lighter. Two drum brakes, no ABS.

| | Measured | Published |
|---|---|---|
| Torque, power | 4.1 Nm at 5500 rpm, 2.8 kW at 7250 | 6.6 Nm at 6500 (Yamaha YV50H), 5.1 kW at 7000 (the same scooter, a tester's sheet); 3.5 kW (Łatas and Kot, another 49 cc) |
| Engine speed held from 22 to 50 km/h, full throttle | 6800 to 7150 rpm | — |
| Top speed | 58.9 km/h at 7520 rpm | — |
| 0 to 40 km/h | 8.4 s, 8.5 s under a host | — |
| 30 km/h held | 2.11 L/100 km | 1.67 L/100 km (Yamaha, 60 km/L) |
| Braking | 0.63 to 0.70 g | — |

**It lacks power**: 20 % less than the engine of Łatas and Kot, 45 % less than the Yamaha, one of the most highly tuned of its time. It is the gap already read on the triple ("The two-stroke"), and nothing was tuned to hide it. Also assumed: the springs and dampers, the inertia of the wheels, the drag (0.55 m²), the weight of the rider. The real one is air-cooled: the model lends it its water circuit. At −30 °C it catches, then stalls. No kick starter.

### What is missing

- **The Formula 1 car still corners a little less hard than a real one**: with the steering wound on to the limit, 3.9 g around 245 km/h for the V6 and 5.4 g around 255 km/h for the lighter V10. It used to stay at 2.5 g: its downforce was too low, its tyre lost too much under load, and above all the ESP ignored the wings and braked the outer front wheel in every fast bend. The front lets go before the rear.
- At 300 km/h and 45° of lean, the motorcycle weaves slightly. Full braking, leaning, on ice makes it fall.
- A kerb no longer lays it down: the tyre envelops what is shorter than its contact patch (`envelopedRelief`, the same length as for the sounds of the chassis). What remains is falls on a 7 cm kerb taken at the limit (about one in fifteen), on the grass beyond the kerb, leaning, and the scooter, whose small wheels do not cross a kerb at 35° of lean (one fall in four). The rider does not stand on the pegs.
- The rider's gains were searched so that they hold, not measured on anyone. The speed of their hands, the margins they keep and their one-piece upper body are assumed.
- No passenger, no frame flexibility, no tyre heating.
- The `skidpad`, `step-steer`, `brake` and `slalom` trials of the command line refuse a motorcycle, which has no steering wheel to turn.

## The tyre, slip control and the start

The tyre now has a grip peak, beyond which it loses force: slip control, launch control, by-gear boost and the shift logic draw their meaning from it. The 0-100 km/h figures quoted earlier in this document were measured with the former tyre, without a peak; this section's table is authoritative. Its figures, and those that follow, are re-measured on the merged code of the three finishing works (the warm-engine thermal network, the stock ε-NTU air-to-air core and the Woschni cycle join the tyre there), unless stated otherwise. Code: `core/src/tyre.cpp`, `DrivingModel::integrate`; tests: `tests/tyre_test.cpp`, `tests/cold_start_test.cpp`.

### The tyre law

Pacejka's "magic formula", in pure longitudinal slip:

```
F = D·sin(C·atan(φ)),   φ = B·κ − E·(B·κ − atan(B·κ)),   D = μ·N,   B·C·D = K
κ = (ωr − v) / max(v, 1 m/s)        (SAE J670)
```

N is the driven axle's load, load transfer included, as before. κ is taken between −1 and 1. The four coefficients are those of **a single tyre, from a single fit**: TNO's MF 6.1 example, a 205/60R15 at its nominal load of 4 kN (ExternData's `sample.tir`, BSD licence, read; its comment says "225/50R17", but its dimensions say 205/60R15, and the same set circulates as `TASS_car205_60R15.tir`). It is also the shape of the vehicle brick's eighties tyre, the other bodies having other shapes ("Vehicle dynamics"):

| | Value | In the file | Before |
|---|---|---|---|
| Peak μ = D/N | 1.0422 (`kTyreGrip`) | PDX1 | 1.05 |
| Stiffness K/N | 21.687 | PKX1 | 21.5 |
| Shape C | 1.579 | PCX1 | 1.5 |
| Curvature E | 0.111 | PEX1 (PEX4, 0.0017, neglected) | −0.45 |
| Range, \|κ\| | 1 (`kTyreSlipRange`) | KPUMIN, KPUMAX | unbounded |
| Low speed | 1 m/s (`kTyreLowSpeedMs`) | VXLOW | 1 m/s, assumed |
| Hence B = K/(C·μ) | 13.18 | computed | 13.65 |
| Peak κ* | 12.2 % | computed | 11.0 % |
| 90 % of the peak | 6.6 % | computed | 6.3 % (written 6.5 here) |
| Full slide, \|κ\| ≥ 1 | 71.3 % of the peak, 0.743·N | computed | 76 % at κ = 1, 71 % for a wheel spinning freely |

Everything goes through `revforge::portable` (a portable arctangent joins `portable_math.hpp`, within 2·10⁻¹⁶ of the library's): the tyre comes back at every step.

**The compound** (`tyre`, `--tyre`) raises the whole curve, without touching its stiffness or shape (`tyreGradeGrip`): touring 1, summer 1.12 (ratio of one car's decelerations depending on its tyres, sport auto and ADAC),
sport 1.18, semi-slick 1.30 (drawn from the skidpad of coupés and supercars, Car and Driver), the vehicle brick's λ_μ. The street-legal drag tyre is 1.70: **assumed** for ordinary asphalt, since published figures (the 1.8 g peak
Dodge claims for the Demon) come from a prepared strip. From touring to drag, the naturally aspirated hot hatch's 0-100 goes from 9.04 to 7.86 s, the V8's from 6.78 to 5.89 s. At the default, nothing changes, bit for bit.

**What the published fits say.** The former set drew B, C and E from three characteristics of various origins: K/N from memory, a peak "between 8 and 12 %" that had been asked for, a full slide read in Bosch. Checked at the source, each set computed at 4 kN (5 kN for Weber) with the formula, without its shifts:

| Set | K/N | μ | C | E | κ* | F(κ = 1)/peak | Reading |
|---|---|---|---|---|---|---|---|
| **TNO 205/60R15** (kept) | 21.7 | 1.04 | 1.579 | **+0.11** | 12.2 % | 0.71 | read |
| Pacejka, *Tyre and Vehicle Dynamics*, 2002, 205/60R15 | 21.5 | 1.21 | 1.685 | +0.34 | 14.5 % | 0.66 | seen quoted (x-engineer.org) |
| Adams, `pac2002_235_60R16.tir` | 21.4 | 1.20 | 1.641 | +0.42 | 15.7 % | 0.72 | read (Chrono, TAD Sim) |
| 185/80R14, "Dry" (Chrono, `mf_185_80R14.tir`) | 19.9 | 1.09 | 1.559 | +0.28 | 15.2 % | 0.76 | read |
| Bakker, Nyborg and Pacejka, SAE 870421 | 30.6 | 1.06 | 1.69 | +0.62 | 10.5 % | 0.65 | read in Wong, table 1.6 |
| IIT Madras, 245/60R16, "Asphalt" (MathWorks) | 28.0 | 1.17 | 1.575 | **−0.18** | 9.6 % | 0.69 | read |
| Continental UC6 225/50R18, "Dry" (TAD Sim, MF-Tool, 2020) | 29.4 | 1.31 | 1.420 | **−2.05** | 8.0 % | 0.81 | read |
| Hankook 205/65R15 (Cabrera et al., *Sensors* 18(3):896, 2018, table 2) | 38.5 | 1.10 | 1.397 | **−0.46** (−0.88 driving, through PEX4) | 7.1 % (6.3) | 0.83 | read |
| Summer 225/55R16 on a test bench, 5 kN, 80 km/h (Weber, thesis, TU Darmstadt, 2005, table 2.2) | 30.2 | 1.13 | | | | 0.80; 0.69 to 0.94 in the literature it surveys | read |
| Burckhardt, dry asphalt | 30.2 | 1.17 | | | 17 % (braking) | 0.65 | from memory |
| Wong, table 1.2, dry asphalt and concrete | | 0.8 to 0.9 | | | | 0.83 to 0.94 (0.75) | read |
| Rill, 4 kN | 30 | 1.10 | | | 11 % | 0.97 | read (the study) |
| *Revforge, before* | 21.5 | 1.05 | 1.5 | −0.45 | 11.0 % | 0.76 | |

- **K/N = 21.5 and μ = 1.05 were right**: those of TNO and Pacejka for a 205/60R15, within 1 %.
- **"E = −0.45 has no support, every fit has E > 0"** (the study, § 2) **was too strong.** Three passenger tyres fitted in F_x have E < 0 (Hankook, IIT Madras, Continental), and a military tyre measured by Calspan (335/65R22.5, Chrono, E = −4.5 at its nominal load of 30 kN). What nothing supported is the assembly: E had been solved to place the peak at 11 %, whereas at K/N ≈ 21 every fit read places it between 12 and 16 %; a peak at 11 % and below goes with K/N of 27 to 38. The sign of E alone says nothing.
- **The Bosch quotation was misread.** The table of the *Automotive Handbook* gives adhesion coefficients μ_HF (hence at the peak), by state of the road: 0.85 is the dry road, 0.65 the wet one (0.2 mm of water), new tyre at 50 km/h. The columns (dry, wet 0.2 mm, heavy rain, puddles, ice) are those of the table reprinted by K. Reif, *Brakes, Brake Control and Driver Assistance Systems*, Springer, 2014; the values (0.85/1, 0.8/0.95, 0.75/0.9 then 0.65/0.5, 0.6/0.2, 0.55/0.2, new/worn at 50, 90 and 130 km/h) come from the extract of *Fahrstabilisierungssysteme und Fahrerassistenzsysteme* a search engine kept, the page having been removed (seen quoted in two extracts, not read in the book). It is not a locked-to-peak ratio.
- **The 0.76 drawn from it still stood up**: measurements range from 0.65 to 0.97. C = 1.5 was not wrong, it was no tyre's. Taking a whole tyre from one file rather than assembling one is the choice made here, and the brick's; 0.71 is in the lower part of the range, and rear-wheel drives' 0-100 without slip control depends on it.

**The range.** The fit holds for \|κ\| ≤ 1 (the file's KPUMIN, KPUMAX). A wheel spinning at the start reaches κ = 10 and more: the formula would go down to 62 % of the peak there, which no measurement says, and at those speeds the contact does not slide faster (5 to 25 m/s) than at κ = 1 at the test speed (16.7 m/s). The force therefore stays that of the edge, as MFeval does (`Solver.m` saturates κ at KPUMIN and KPUMAX) and Chrono (κ bounded to ±1), and as TMeasy keeps its full slide from s_x = 0.5, that is κ = 1. The same tyre delivered by TASS extends its range to 1.5, where the formula gives 68 %: stopping at 1 is a choice, that of the file kept, of Chrono and of the brick. Without a bound, a wheel spinning freely would lose another 12 % of force.

**The same tyre as the brick's.** TMeasy has the shape of the same example, at the same load: stiffness, peak, slip of the peak and full slide coincide (0.1 %, 0.2 %, 1.5 %, 0.4 %). The two equations differ between those points: driving, 8.8 % at worst (κ = 0.04, TMeasy rounder on the way up), 0.4 % from κ = 1 on. Braking, 22 % near κ = −0.33: TMeasy, symmetric in s_x = κ/(1 + κ), is already in full slide there; the locked slide is the same (`tyre_test.cpp`).

**Integration.** At low speed the tyre's stiffness runs to tens of kN per m/s: on an 8 kN axle at 1 m/s, dF/dv ≈ 170 kN·s/m, and the wheel (1.6 kg·m² with the axle) would beat from one 1 ms step to the next (dt·r²·dF/dv/I ≈ 10). The wheel is therefore integrated implicitly, the force linearised over the step (`TyreContact::perWheelMs`), and the body receives the same force, the wheel's at the end of the step (`tyreForceN`). Beyond the peak the slope is negative, then zero beyond the range: nothing is linearised there (`perWheelMs` is never negative, tested), and the wheel runs away, like a real one. On a flat-out start of the 7 L V8, the slip changes direction 40 times in 6000 steps (driveline shunt and the limiter); without the implicit term, it beats at every step (test).

**Assumed:** a single tyre and one dry grip for every car, at the file's nominal load (4 kN per wheel; PDX2 and PKX2 would take μ from 1.08 at 2 kN to 0.96 at 8 kN, and K/N from 18.2 to 23.5), the two wheels of an axle merged; an odd law, the same driving as braking. The file tells neither the bench nor the surface; an indoor bench gives a higher μ than the road (SAE 2026-26-0578, seen quoted: 10 to 16 %). No combined slip with cornering, no relaxation length, no tyre temperature. The brake still acts on the body, at μ·N at most, like an ABS at the peak.

### What the settings draw from it

**Slip control** targets a slip ratio κ: the peak in sport (12.2 %), 90 % of the peak in full (6.6 %), which keeps √(1 − 0.9²) = 44 % of the lateral grip by Kamm's circle (assumed). The error is counted in m/s, `ωr − v − κ_target·max(v, 1 m/s)`: the speed the wheel's inertia integrates, which the same torque cut corrects at any speed. Its gains are no longer tuned by trial: they are placed on the driveline of the engaged gear. All the engine's torque gives the slip an acceleration `a = r·T_max·g·η/J`, J the inertia seen from the wheel (wheels, input shaft and engine reflected through the ratio); the loop has its poles at ω = 6 rad/s (1 Hz, below the drive shafts' wind-up, 2 to 3 Hz in first) and ζ = 0.7 (assumed): `kp = 2ζω/a`, `ki = ω²/a`. At the start it also acts while the clutch slips: the robot only closes it up to the torque the engine announces, the engine management's cut included (below). Before, it only acted with the clutch closed, and its target was read in m/s on a tyre without a peak: it could only hold wheelspin back.

**The loop, reviewed with the TNO tyre.** Its gains do not read the curve, and have not changed. Past the peak the tyre is unstable: its pole, r²·μN·|slope|/(v·J), goes as 1/v. The steepest slope there is 0.79 of the peak per unit of κ (0.85 before), at κ = 0.20 (0.17). Clutch closed, above about 25 km/h, the loop holds its target as before: on the presets that reach it, mean slip and standard deviation, relative to the target, are the same within 0.15. Below, it cannot hold the peak, no more than before: the wheels pass twice the target, grip again, pass it again, while the car gathers speed. Since the tyre holds less from κ = 0.33 to 1, those excursions last longer (in sport, 669 → 796 ms on `v8_cross_plane`, 453 → 650 on `twin_rotor_13`, 431 → 605 on `v6_gt`), and sport loses 0 to 0.24 s. On `v6_gt` and `v8_cross_plane` it thus falls behind full (0.09 and 0.05 s), which spins for less time. The target was not moved for all that.

**The start robot** (the start branch of `updateClutch`) used to close the clutch on engine speed alone, up to 1.6 times the engine's torque: the flywheel, spun above the start speed, emptied itself into the wheels. The peakless tyre absorbed that surplus; with a peak, it spins the wheels, and slip control, which only acts on the spark, could do nothing about it while the clutch slipped. While the engine drives, the robot no longer closes beyond the announced torque, `engine-management share × filling × full-load torque`, plus what brings the engine back to its start speed in 0.3 s (`J·(ω − ω_start)/0.3 s`, assumed): the wheels receive its torque, and its momentum gradually rather than all at once. Once the plates are within 150 rpm of each other (assumed), foot on the pedal, there is no momentum left to empty: it closes, and the clutch locks. Foot off, it stays capped: without this, the W16 slowing down on a 16 % hill was dragged by its wheels until it stalled. Without this last rule, it stayed half open up to 25 km/h, and Eco and Normal took second gear at the same speed. Since the announced torque counts what the engine management takes off, slip control acts from the start: without this cap, sport 0-100 lost 0.05 to 0.5 s (`v8_supercharged`: 6.27 → 6.74 s; measured without the return to the start speed, like the rest of this paragraph with the former coefficients), full up to 0.4 s; without slip control, 0.02 s at most. Without the return to the start speed, the engine stayed where it had flared, and the clutch slipped up to 25 km/h. Counter-check: without this cap, the W16 stalls on the 16 % hill start, in all four modes: the "every journey goes to the end" test fails.

| 0-100 km/h, foot to the floor | Peakless tyre (driving work alone): off / sport / full | Peaked tyre: off / sport / full |
|---|---|---|
| 7 L V8, rear drive, 1700 kg | 6.18 / 6.20 / 6.86 s | 6.95 / 6.49 / 6.61 s (8.63 without the spin rule; 8.54 / 6.25 / 6.48 with the former coefficients) |
| The same, launch control at 3500 rpm (off; sport) | 6.03; 6.05 s | 6.74; 6.32 s (8.47 without the rule; 8.37; 6.07 with the former coefficients) |
| `hot_hatch_turbo`, all-wheel drive | 6.86 s throughout | 6.57 s throughout |

The peakless-tyre column was measured on the driving work alone, with the slip control of the time and the former air-to-air law (`hot_hatch_turbo`: 6.86 s, 6.57 s with the ε-NTU core, cold at the start). Without slip control, foot to the floor, the rear-wheel drive spins well past the peak in first (κ from 1 to 10): it loses 0.8 s (2.5 s when the gearbox took second while spinning). With it, it gets back to the former figure within 0.3 s: the former tyre only gave its full force while slipping by several m/s. The spec sheet's tester (below), without slip control, loses only 0.55 s: 6.73 s.

**Launch control** is unchanged: it holds the speed and lets go at 1 m/s. Without slip control it often spun harder and lost time, the gearbox taking second while the wheels spun (`hot_hatch_turbo` at 4500 rpm: 6.86 s, against 6.57 without launch). It now waits for them to grip again, and launch gains time on every preset against the floored start without it (below, "off, launch"), except `three_cyl_turbo` and `v16_cadillac`, where it costs 0.03 and 0.04 s: `hot_hatch_turbo` in 6.15 s, `five_cyl_turbo` from 5.05 to 4.77, `boxer_four_turbo` from 5.22 to 4.91. With slip control, it gains up to 0.65 s (`diesel_four`), except on `three_cyl_turbo`, `flat_six`, `v10_open`, `v12` and `v8_supercharged`, where it costs up to 0.22 s. `hot_hatch_turbo` with sport slip control, 6.21 against 6.57 s; with the flat shift, without slip control, 5.79 against 6.23 s.

**By-gear boost (`by_gear`)** caps the torque at what the tyres pass at their peak, load transfer included (`gearTorqueCapNm`, unchanged: it only reads μ, hence 136.4 Nm in `three_cyl_turbo`'s first gear, 137.2 before). It gains a little time foot to the floor: `three_cyl_turbo`, 0-100 km/h in 9.99 s on the spring, 9.99 electronic, 9.87 by gear (9.84, 9.83 and 9.88 with the tyre without a peak; 10.20, 10.20 and 9.87 when the gearbox shifted up while spinning). The spec sheet's tester, who already modulates the pedal, no longer gains anything from it: 9.87, 9.90 and 9.87 s.

**The shift logic.** Past the tyre's peak, κ > κ* (`ShiftView::slipRatio`), engine speed no longer tells the car's speed: it is that of wheels holding nothing. **No mode therefore shifts up while the driven wheels spin**, neither on a flat road (`autoGear`, Normal mode), nor elsewhere (`decideShift`), nor to protect the engine at its maximum speed: the limiter bounds it, the car catches up with its wheels, and the upshift starts then. The first peaked tyre only had a guard: not shifting up to a gear that would land under 1.3 times idle at the car's speed (a 3 L rear-wheel drive, uphill, took second at 4 km/h and stalled); and Normal mode, on a flat road, did not even have that one. Floored, the supercharged V8 then took second at 7 km/h (κ = 9), came back to first at 15 km/h, shifted up again at 45 then at 79, still spinning; `hot_hatch_na` and `inline_six` were in third before 40 km/h, and the engine dragged in it. The wheels of a host already had this rule, and their 0-100 is now the internal model's ("The wheels of a host"). Tests: `tests/shift_modes_test.cpp` (seven cars, two gearboxes, five modes: no upshift past the peak, no going back), counter-checked in both branches. Assumed: a real gearbox sees the spin (the ABS sensors) and forbids the upshift; a driver sometimes shifts up on purpose to regain grip, which shifting by hand still allows.

**The spec sheet** (`measurePerformance`) used to time the 0-100 foot to the floor, without slip control: with a peaked tyre, that meant timing a rear-wheel drive smoking its tyres. It now measures a tester's best start, like a press test. He first floors it and lets the gearbox work. If the wheels went past the peak (κ > κ*), without slip control or launch control, he makes eight more starts, shifting himself, at the speed where the gearbox would shift foot to the floor, like it once the wheels have gripped again:
- he starts with the pedal at 40, 60, 80 or 100 % of its travel, which sets the speed at which the robot slips the clutch: that is how he picks his start speed;
- once the clutch is closed, he either floors it or modulates the pedal on the spin he feels. That modulation is the slip-control loop, slip in m/s towards the peak, gains placed on the same driveline (`DrivingModel::slipPlantGain`), but at a human driver's bandwidth: according to McRuer's model, driver and vehicle together behave near crossover like an integrator of pulsation ω_c, delayed by τ (McRuer and Jex, *A Review of Quasi-Linear Pilot Models*, 1967: ω_c from 2 to 5 rad/s, τ from 0.1 to 0.3 s, from memory). Chosen: ω_c = 3 rad/s, ζ = 0.7, and what he feels is 0.2 s old (assumed).

He keeps the best time; a start already slower is abandoned on the way, which changes nothing in the figure. With slip control or launch control set, the spec sheet takes them as they are, foot to the floor; so does an electric car, whose inverter already doses the torque. A car that does not spin keeps its figure to the hundredth. When driving (site, journeys, autopilot), nothing changes: the fingerprints are the same. On the 7 L V8: 6.73 s, against 6.95 foot to the floor (8.63 when the gearbox shifted up while spinning) and 6.49 with sport slip control. The 40 % start wins most often: at 30 %, three presets would still gain up to 0.2 s, the others nothing (measured with the former coefficients). Top speed is not driven (`topSpeedKmh`, separate, which `rf_top_speed` reads without redoing the 0-100).

### 0-100 km/h of every preset

Measured by `measurePerformance`: `revforge-render --out none --preset X --scenario idle --seconds 1 --fuel 1 [--traction sport|full] [--launch RPM]`. "Sheet" is the tester above, without slip control; "Floored", foot to the floor without slip control, the gearbox left to itself, what the spec sheet originally measured; "No peak", that same start with the tyre from before the finishing work, without a peak (only the tyre law put back). The following columns are the spec sheet with those settings, hence foot to the floor. "a → b": with the former coefficients (E = −0.45), then with TNO's; a single figure, unchanged; in bold, now that the gearbox and the tester no longer shift up while the wheels spin (only the sheet, the floored start and launch without slip control change). Launch control is set at 60 % of the maximum speed (2000 to 7000 rpm, assumed). The published figures are those of a comparable car (maker or press tests, from memory): an order of magnitude, never a target; no preset was touched.

| Preset | No peak | Sheet | Floored | Sport | Full | Off, launch | Sport, launch | Published (comparable car) |
|---|---|---|---|---|---|---|---|---|
| `city_14` (57 kW, 1100 kg, front) | 13.28 | 13.37 → 13.45 | 13.42 → 14.20 → **13.49** | 13.40 → 13.42 | 13.52 | 13.28 → 13.99 → **13.35** | 13.27 → 13.30 | 12 to 14 s (1.4 city cars of 55 to 70 kW) |
| `four_cyl_sport` (115 kW, 1300 kg, front) | 9.05 | 9.20 → 9.41 → **9.31** | 9.39 → 9.57 → **9.43** | 8.91 → 8.99 | 9.24 → 9.23 | 9.24 → 9.43 → **9.30** | 8.70 → 8.80 | 8 to 9 s (2.0 compacts of 110 to 120 kW) |
| `three_cyl_turbo` (95 kW, 1150 kg, front) | 9.84 | 10.01 → 10.04 → **9.87** | 10.15 → 10.20 → **9.99** | 9.44 → 9.46 | 9.59 → 9.61 | 10.62 → 10.63 → **10.02** | 9.67 → 9.68 | 9.4 s (Fiesta 1.0 EcoBoost 125 PS) |
| `hot_hatch_turbo` (194 kW, 1400 kg, AWD) | 6.58 | 6.57 | 6.57 | 6.57 | 6.57 | 6.44 → 6.77 → **6.12** | 6.09 → 6.20 | 5.7 to 6.1 s (Golf R VI) |
| `hot_hatch_na` (118 kW, 1250 kg, front) | 8.68 | 9.03 → 9.19 → **9.04** | 9.21 → 10.24 → **9.16** | 8.65 → 8.72 | 8.94 → 8.96 | 9.06 → 10.07 → **9.03** | 8.53 → 8.57 | ≈ 8 s (Focus ST170) |
| `five_cyl_turbo` (297 kW, 1500 kg, AWD) | 5.11 | 5.05 | 5.05 | 5.05 | 5.08 → 5.09 | 6.55 → 6.53 → **4.77** | 4.71 → 4.70 | 4.1 s (RS3 8V, launch) |
| `inline_six` (223 kW, 1500 kg, rear) | 6.45 | 6.70 → 6.95 → **6.86** | 8.53 → 8.90 → **6.97** | 6.36 → 6.46 | 6.57 → 6.70 | 8.38 → 8.77 → **6.87** | 6.18 → 6.15 | 5.2 s (M3 E46, 252 kW) |
| `iron_six_biturbo` (228 kW, 1565 kg, rear; launch at 4300) | — | 6.84 | — | 6.46 | 6.92 | 7.10 | 6.48 | 4.6 to 5.6 s to 97 km/h (a 1990s sequential 3.0 coupe) |
| `iron_six_warhorse` (1481 kW, 1340 kg, rear; launch at 5500) | — | 6.58 | — | 6.14 | 6.37 | 6.98 | 6.35 | — |
| `v6_gt` (146 kW, 1650 kg, rear) | 8.29 | 8.55 | 9.61 → 9.64 → **9.01** | 8.78 → 9.00 | 8.77 → 8.91 | 9.44 → 9.48 → **8.86** | 8.58 → 8.74 | ≈ 8 s |
| `flat_six` (250 kW, 1450 kg, rear) | 4.81 | 5.71 → 5.63 → **5.33** | 6.12 → 6.29 → **5.90** | 5.40 → 5.50 | 5.61 → 5.68 | 6.06 → 6.24 → **5.87** | 5.35 → 5.52 | 4.8 s (911 Carrera S 997) |
| `boxer_four_turbo` (253 kW, 1450 kg, AWD) | 5.24 | 5.22 | 5.22 | 5.22 | 5.22 | 5.82 → 6.96 → **4.91** | 4.90 → 4.92 | ≈ 5 s (Impreza WRX STI) |
| `v8_cross_plane` (214 kW, 1700 kg, rear) | 6.93 | 6.90 → 6.93 → **6.79** | 9.32 → **7.43** | 6.95 → 7.14 | 7.09 | 7.44 → 7.45 → **7.24** | 6.80 → 6.94 | ≈ 5.5 s (Mustang GT 2005) |
| `v10_open` (410 kW, 1500 kg, AWD) | 3.48 | 3.78 → 3.79 | 4.00 → 4.10 → **3.96** | 3.68 → 3.72 | 3.87 → 3.86 | 3.95 → 4.05 → **3.89** | 3.72 → 3.84 | 3.7 s (Gallardo LP560-4) |
| `v12` (544 kW, 1650 kg, AWD) | 3.30 | 3.72 → 3.75 → **3.63** | 4.01 → 4.16 → **3.97** | 3.53 → 3.59 | 3.79 → 3.81 | 3.93 → 4.07 → **3.88** | 3.62 → 3.69 | 2.9 s (Aventador LP700-4) |
| `diesel_four` (114 kW, 1950 kg, front) | 12.55 | 12.50 → **12.38** | 12.50 → 12.51 → **12.38** | 12.31 → 12.32 | 12.37 → 12.38 | 13.30 → 13.28 → **12.23** | 11.65 → 11.67 | 11 to 12.5 s (Transporter 2.0 TDI) |
| `electric` (190 kW, 1800 kg, rear) | 7.74 | 7.74 | 7.74 | 7.74 | 7.74 | — | — | 6.1 s (Model 3 RWD) |
| `retro_coupe` (101 kW, 1150 kg, rear) | 8.72 | 8.96 → 8.97 | 9.71 → 9.76 → **9.35** | 9.07 → 9.10 | 9.32 → 9.34 | 9.61 → 9.65 → **9.26** | 8.93 → 8.94 | 8.3 s (325i E30, 125 kW) |
| `v8_supercharged` (394 kW, 1850 kg, rear) | 6.99 | 6.78 → 6.76 | 9.14 → 9.37 → **7.17** | 6.27 → 6.33 | 6.78 → 6.80 | 8.84 → 9.19 → **6.98** | 6.21 → 6.34 | 4.0 to 4.3 s (Camaro ZL1, CTS-V) |
| `carb_twin_cam` (90 kW, 1040 kg, rear) | 8.61 | 8.78 → 8.79 | 9.30 → 9.32 → **9.14** | 9.01 → 9.08 | 9.08 → 9.23 | 9.09 → 9.13 → **8.94** | 8.81 → 8.91 | ≈ 9 s (Alfa Romeo 2000 GTV) |
| `twin_rotor_13` (167 kW, 1300 kg, rear) | 7.11 | 7.42 → 7.75 → **7.53** | 7.67 → 8.81 → **7.65** | 7.05 → 7.27 | 7.21 → 7.34 | 7.54 → 8.68 → **7.54** | 6.81 → 6.85 | 6.4 s (RX-8 231 PS) |
| `vr6_golf` (110 kW, 1285 kg, front) | 9.04 | 9.42 → 9.45 | 9.53 → 9.67 → **9.63** | 9.05 → 9.10 | 9.40 → 9.51 | 9.46 → 9.61 → **9.56** | 8.97 → 9.05 | 7.8 s (Golf III VR6) |
| `w12_continental` (406 kW, 2385 kg, AWD) | 5.28 | 5.33 | 5.33 | 5.33 | 5.33 | 5.15 → 5.16 → **5.05** | 4.86 → 4.88 | 4.8 s (Continental GT 2003) |
| `w16_hypercar` (671 kW, 1888 kg, AWD) | 3.60 | 4.16 → 4.33 → **4.11** | 4.19 → 4.33 → **4.11** | 3.65 → 3.67 | 3.80 → 3.83 | 4.04 → 4.17 → **3.95** | 3.47 → 3.55 | 2.5 s (Veyron 16.4) |
| `v16_cadillac` (138 kW, 2400 kg, rear) | 12.31 | 12.20 → 12.40 | 12.82 → 12.90 → **12.60** | 12.42 → 12.48 | 12.55 → 12.57 | 15.17 → 15.14 → **12.64** | 12.42 → 12.34 | — |
| `two_stroke_triple` (20 kW, 813 kg, front) | 32.80 | 32.76 → 33.07 | 32.76 → 33.07 | 32.76 → 33.07 | 32.76 → 33.07 | 32.53 → 32.74 | 32.53 → 32.74 | 25.6 s to 97 km/h (Saab 96, 28 kW) |
| `bike_four` (143 kW, 278 kg with the rider, rear) | — | 3.29 | 3.29 | 3.29 | 3.29 | 4.35 | 4.56 | 3.0 to 3.2 s (one-litre sports bikes, from memory) |
| `bike_crossplane` (151 kW, 276 kg, rear) | — | 3.29 | 3.29 | 3.29 | 3.29 | 4.41 | 4.58 | — |
| `bike_supercharged` (183 kW, 313 kg, rear) | — | 3.53 | 3.53 | 3.53 | 3.53 | 4.32 | 4.48 | 2.9 to 3 s (from memory) |
| `formula_v6` (459 kW, 800 kg, rear-wheel drive) | — | 3.31 | 3.68 | 3.31 | 3.68 | 4.11 | 3.70 | 2.6 s (from memory) |
| `sedan_16v` (85 kW, 1300 kg, front-wheel drive) | — | 11.05 | — | 10.92 | 11.05 | 10.96 | 10.81 | 10 to 11.4 s (2.0 16V family cars of 97 to 99 kW) |
| `sedan_record` (1656 kW, 1500 kg, all-wheel drive; launch at 4500) | — | 4.65 | — | 4.66 | 4.66 | 3.27 | 3.23 | — |
| `formula_v10` (685 kW, 605 kg, rear-wheel drive) | — | 3.19 | 3.74 | 3.19 | 3.71 | 4.01 | 3.41 | — |

What it shows:
- **What TNO's coefficients change** (first arrow). The sheet moves by −0.08 to +0.33 s (`flat_six` to `twin_rotor_13`), +0.06 s on average; cars that do not spin do not move by a hundredth. The peak is further and 0.7 % lower, but most of it comes from the fall: from 40 to 200 % of slip, the tyre holds 1 to 7 % less. Foot to the floor without slip control, the effect was sometimes more than a second, by thresholds, the gearbox shifting up while spinning (`hot_hatch_na` 9.21 → 10.24 s, third at 36 km/h).
- **What the spin rule changes** (in bold). Foot to the floor, without slip control, nothing loses, and 0.04 to 2.2 s are gained: `v8_supercharged` 9.37 → 7.17 s, `inline_six` 8.90 → 6.97, `v8_cross_plane` 9.32 → 7.43, `twin_rotor_13` 8.81 → 7.65, `hot_hatch_na` 10.24 → 9.16, `city_14` 14.20 → 13.49. The sheet gains 0.09 to 0.30 s on ten presets (`flat_six` 5.63 → 5.33).
- **Foot to the floor, without slip control**, rear-wheel drives spin past the peak and lose, against the tyre without a peak, from 0.2 s (`v8_supercharged`) to 1.1 s (`flat_six`); petrol front-wheel drives, 0.15 to 0.6 s; turbo all-wheel drives, nothing, and the most powerful (V10, V12, W16) 0.5 to 0.7 s.
- **The sheet** gets back through the tester part of what the spinning still costs: 0.6 s on `v8_cross_plane` (7.43 → 6.79 s) and `flat_six`, 0.5 s on `v6_gt`, 0.4 s on `v8_supercharged` and `retro_coupe`, 0 to 0.2 s on petrol front-wheel drives. It does better than sport slip control on six presets (`v6_gt`, `flat_six`, `v8_cross_plane`, `retro_coupe`, `carb_twin_cam`, `v16_cadillac`, up to 0.45 s), worse on those that still spin (up to 0.44 s on `w16_hypercar`): a foot that feels 0.2 s late does not hold the peak as closely as a computer, but it picks its start speed, which the robot does not. Turbo all-wheel drives, the electric car and the two-stroke keep their figure, and so does `w12_continental`: its wheels stay below the peak (κ = 0.113).
- **With slip control**, sport is never slower than floored without it (up to 0.8 s better, 3.0 when the gearbox shifted up while spinning), nor than full, except on `v6_gt` and `v8_cross_plane` (0.09 and 0.05 s: "The loop, reviewed with the TNO tyre"); where the wheels do not spin (turbo all-wheel drives, the electric car), nothing changes. The best start (sport and launch) gets back to the peakless tyre's figure within 0.7 s (`flat_six`), and beats it on 13 presets out of 23.
- **Against published cars**, TNO's coefficients rather took the model away (eleven of the sixteen presets whose sheet moves, by 0.01 to 0.33 s); the spin rule brings the ten it touches closer, except `diesel_four`, which stays within the range. The model stays slow on the most powerful (V12, W16, supercharged V8: a single grip, standard tyres, no torque split between the axles), and on the electric car, whose motor does not spin the wheels and which slip control therefore does not change: its gap comes from its torque curve, not from the tyre. Nothing was tuned to come closer.

### The cold start

**What stalled.** After a cold start, the model set running at idle (built with the engine turning: that is how journeys, tests and the site, when it changes mode, begin) stalled within a second: every port-injected engine at −20 °C, the Cadillac from 0 °C. With the starter, every preset already held its idle at −30 °C. Neither cold-oil friction, nor the advance, nor the idle valve's authority were the cause: the set engine's manifold started empty, and the port-injection fuel film (Aquino's x-τ, see "Injection") settled at the equilibrium of that zero flow. The idle control opened up, the cold wall drank half the fuel while it wetted (richness 0.49 to 0.52, 10 to 17 % of the torque), and friction won. With the starter, on the contrary, the film settles when the engine catches (`catching_`), at its real flow.

**The fix.** With a cold engine, the model set at idle starts with what a settled idle has in its manifold: the air that balances its friction, cold oil included, `friction / indicated torque` at idle, the same balance as the idle control. The film and the carburetor then settle on a real flow. Started warm, the manifold starts empty, as originally, bit for bit: a dip of about a hundred rpm in the first tenth, harmless. Nothing of the cold physics was touched: friction, enrichment, film and fast idle are those of the thermal and injection topics.

| Set at idle, then 10 s in neutral and 5 s at 30 % pedal | Before | After |
|---|---|---|
| Port-injected engines, −20 °C | stall within 0.34 to 0.72 s | idle never below 970 rpm |
| Cadillac, 0 °C; −30 °C | stalls within 1.3 s; within 0.4 s | 1009 rpm; 1121 rpm at the lowest |
| Every preset, −30 °C, set or with the starter | the Cadillac and the two-stroke stalled when set | none stalls |

The test (`cold_start_test.cpp`) starts every preset at −20 °C, with the starter and set, holds 10 s of idle above 95 % of the warm idle, then sets off without stalling; a second one, at −30 °C, set. Counter-check: without the fix, the first fails on the 19 set port-injected presets, and the second on 20; without the enrichment of an engine catching (`catching_`), the first fails with the starter on the diesel, the Cadillac, the W12 and the W16. The `blips_cold_carb` fingerprint (carburetors at −10 °C, set) changes, the only one of its kind.

### The tip-in (`--scenario tipin`)

This measuring journey shifted gears on engine speed, while the clutch was still slipping at the start: second went in around 3 km/h, third around 2.5 km/h, and with `--advance 6` the engine stalled ("Tip-in from 0 rpm"). It now reads the speed the next gear would impose at the car's speed, as a speedometer does: neither the engine, which turns faster than the car rolls while the clutch slips, nor the wheels, which can spin. `hot_hatch_na` from 1500 rpm: 145.1 Nm over the first second with `--advance 6`, 142.5 without (143.7 before, second gear lugging at 870 rpm); the single carburetor's dip stays at 23 % (81.4 Nm). A `ctest` test (`tipin_advance`) holds it.

### The fingerprints

The tyre changes every fingerprint where the car moves: each is explained in `CMakeLists.txt`, with the measured gap (speed at the end of the journey, peak slip). Those where it stays still do not move: held speed, neutral blips, starts, idles. `blips_cold_carb` changes through the cold-start fix.

TNO's coefficients then change 58 of the 96 `golden_*` fingerprints, two of the library's five trials (a host's wheels: on Revforge's tyre, and on the host's with Revforge's brakes, sized on μ) and the two fingerprints of `library_test` (`v8_supercharged` setting off): each line of `CMakeLists.txt` gives the old one, the new one, the slip and the level. They are all those where a car rolls on this tyre, the benches of the chassis sounds included, where only the engine that follows changes (the wheels come from the bench); the 38 others, at a standstill, without a driving model, or on the vehicle brick's tyre, do not move by a bit. The whole level moves by 0.11 dB at most, except `drive_drag_track` (−0.23 dB) and `host_city` (−0.72 dB).

### The spec sheet, off the page thread

The site computes the spec sheet (`Engine.spec`) on the page thread: 20 to 120 ms per setting, plus the 0-100, from 0.05 to 0.64 s in the WASM depending on the preset (the tester makes up to nine starts when the wheels spin). Recomputed at every slider movement, it froze the page: on the rear-drive V8, thirty movements of the mass each held the page 198 ms on average, in 33 long tasks of up to 0.88 s, 418 lost frames, and a half-second drag lasted 7.4 s; at release, the sound sheet (four renders of the sound) froze it another 0.9 s. The 0-100 and the sound sheet are now computed in a third copy of the WASM, a worker (`web/src/lib/calcWorker.ts`), which receives the arguments of `config.ts` and returns the same figures, one computation at a time, only the latest request of each kind waiting. The rest of the spec sheet is computed at once for a placed setting and, during a drag, once the slider has been still for 150 ms; "…" stands in for the 0-100 until it is that of the displayed setting. After: 2 to 4 ms per movement, no long task during the drag, the 0-100 shown a few tens of milliseconds after release (measured under headless Chromium; `web/tests/fiche.spec.ts`, counter-tested: the spec sheet recomputed at every movement holds it 279 ms).

The sound waits too. Each settings message (`car`, `gearbox`, `config`) rebuilds the whole driving model in the worklet (`applyPowertrain`): 0.8 ms on the city car, 8.6 ms on a turbo, 28 ms when the ECU controls the boost (its calibration bench), on the sound thread, which has 2.7 ms per block of 128 samples at 48 kHz. The page sent all three at every movement: dragging the displacement of a controlled 2 L turbo in 0.5 s took it 87 rebuilds and 2.4 s. `Engine.setConfig` now only sends what changed, and a dragged slider goes to the worklet once still for 150 ms, like the spec sheet, or at release: one rebuild, 22 ms, for the same gesture. The engine view does the same: rebuilding its 3D cost 50 to 180 ms per movement (twelve long tasks of up to 184 ms, 2.5 s for a 0.5 s gesture); its parts now follow the settled setting (`posed` in `App.svelte`), and the gesture lasts 0.75 s, with no long task. Both tests of `fiche.spec.ts` are counter-tested: the sound sent at every movement, or the three messages at the stop, or the 3D rebuilt at every movement, make them fail.

The sizing of a supercharger, which the driving model asks for at every step, went five times through the ε-NTU core once it became stock: a driving step of a supercharged engine cost ten times what it did at integration (a 20 s start of the supercharged V8: 1.57 s of native computation against 0.15), and its spec-sheet 0-100 5.8 s in the WASM. The latest sizings are kept (`superchargerSpecFor`), bit-exact: 0.27 s and 0.29 s.

### What is missing

- One dry curve, which the compound only scales up; no rain or snow. The two wheels of an axle, and the four of an all-wheel drive, are a single wheel: no differential, no torque split. The path of a host's wheels does have four wheels, their differentials and a surface per wheel: "The wheels of a host".
- A single measured tyre, at a single load; the published full-slide grip ranges from 0.65 to 0.97 of the peak depending on the source, and rear-wheel drives' 0-100 without slip control depends directly on it.
- The autopilot does not lift off when the wheels spin: without slip control, it keeps the foot to the floor. The spec sheet's tester only modulates the pedal: the clutch stays with the robot, the gears go in at the full-load shift speed. His bandwidth, his delay and his four start pedals are assumed; since the spec sheet is the best of nine starts, it keeps a little of a start's luck, a few hundredths to a few tenths depending on the pedal. It also costs more to compute: in the WASM (measured under headless Chromium), from 0.05 s (`hot_hatch_turbo`, which does not spin) to 0.64 s (`two_stroke_triple`), 0.19 s for `v8_cross_plane` and 0.30 s for `city_14`. Recomputed at every slider movement on the page thread, it froze the page as long: the site now computes it in a worker, once the setting is placed ("…" meanwhile; see "The spec sheet, off the page thread").
- **Some tests changed conditions, not thresholds.** Three checked, while driving, a claim that assumed unlimited grip: Sport is never slower than Eco and Eco shifts before Normal (`shift_modes_test`), a blown carburetor's film (`jonctions_test`). Without slip control the peaked tyre contradicts them for a physical reason (the car spins); they are now measured with sport slip control, thresholds unchanged. Three others, on the spec sheet (mass decides the 0-100, `powertrain_test`; nitrous gains 0.5 s, `charge_air_test`; the light retro body beats the compact, `retro_body_test`), had moved to sport slip control with the peaked tyre: the tester makes them pass again as they were written. Two gearbox tests also changed their measurement: the driveline oscillation is read at its spectral peak, no longer by counting zero crossings, which the slow drift skewed once the oscillation had died out (3.45 Hz in second for 3.56 expected, 1.66 with the former count); the "under load" gear waits for the clutch to be closed. To be checked in review. With TNO's coefficients, two others: the length of a sequential shift is measured with the wheels gripping (it was at 28 km/h and κ = 0.3, the dogs waiting: 92 ms instead of 67), and the two turbos' independence of the step length is measured with all-wheel drive (with rear drive, the limiter's bounce, wheels spinning, amplified a quarter of an rpm of gap up to 0.2 % on the shaft; counter-check: with the step's remainder forgotten, it fails).
- Listening remains to be done: the tyre squeal ("The tyres of the one-dimensional model") follows the slip, now louder and longer on rear-wheel drives without slip control (`--preset v8_cross_plane --scenario launch`, then `--traction sport`), and the set cold start (`--preset city_14 --start cold --ambient -20 --scenario lap --seconds 30`).

## The start: how long the engine was parked

The site used to start from a warm engine (`startTemp: warm`): at −30 °C, coolant and oil were at 90 and 100 °C on the first start. It now starts as a car parked outside overnight: coolant, oil, metal and radiator at the outside air. The choice becomes a parking time: **just driven** (`warm`, the warm reference), **30 min** (`half_hour`), **2 h** (`two_hours`), **overnight** (`cold`, everything at the air). The two intermediate stops were added at the end of `StartTemp`, which keeps `Warm` = 0 and `Cold` = 1.

### The calculation: the same network, engine off

Half an hour or two hours parked start from the warm state (coolant 90 °C, oil 100 °C, metal 95 °C, radiator halfway to the air) and integrate the network of "Engine temperatures" engine off, in the day's air (`ThermalNetwork::soak`): no fuel, no friction, no pump, no wind. What remains of the equations, the pump stopped:

```
C_m dT_m/dt = − G_mc·(T_m − T_c) − 0.3·G_mo·(T_m − T_o) − G_ma·(T_m − T_air)
C_c dT_c/dt =   G_mc·(T_m − T_c)
C_o dT_o/dt =   0.3·G_mo·(T_m − T_o) − G_oa·(T_o − T_air)
C_r dT_r/dt = − G_r,still·(T_r − T_air)
```

No curve is entered: the heat capacities, conductances and natural convection (8 W/(m²·K) on the block and sump, the radiator's draft) are those the driving model uses at a standstill. The step is 1 s, against 10 ms in the driving model: the shortest time constant of the network engine off is the exchange between metal and coolant (8 to 11 s). The gap stays below 0.002 K after 30 min at −30 °C (test). What comes out:

- **The rise after shutdown.** The still coolant first warms from the hotter metal and oil: 93.5 °C after one minute, from 90. The oil joins the coolant within about ten minutes, as Ford's patent US 6,393,357 describes it (the oil decays toward the coolant, which decays toward the air; on a short soak, the oil can rise toward a hotter coolant, read).
- **One time constant.** Then everything cools together: τ ≈ (C_m + C_c + C_o)/(G_ma + G_oa), 2.2 h for the 1.4 L city car, 2.9 h for the 5 L V8, 3.4 h for the W16. Capacities follow the displacement, surfaces its 2/3 power: τ grows as the cube root of the displacement.
- **The radiator** reaches the air within minutes: with the pump stopped, it no longer gets the engine's coolant.

**No node for the under-bonnet air.** The block and sump give their heat straight to the outside air, through one still-air coefficient. That is the published identification method: the Chalmers thesis on a Volvo ECU coolant model (*Modelisation of the engine coolant warming-up behavior*, read) derives the product h·S from a cool-down curve measured between the coolant and the outside air, the under-bonnet air being unknown to the ECU. A compartment node would need two conductances and a capacity with no data to set them, and would change the network with the engine running, hence every warm fingerprint.

### The figures

Coolant and oil at the start (°C), from warm; `--fuel 1` prints them ("At the start"):

| Preset | 30 min, 20 °C | 2 h, 20 °C | Overnight, 20 °C | 30 min, −30 °C | 2 h, −30 °C | Overnight, −30 °C |
|---|---|---|---|---|---|---|
| `city_14` | 80.1 / 80.6 | 50.2 / 50.5 | 20 / 20 | 69.7 / 70.7 | 20.2 / 20.6 | −30 / −30 |
| `hot_hatch_turbo` | 81.1 / 81.6 | 52.2 / 52.4 | 20 / 20 | 71.4 / 72.2 | 23.4 / 23.9 | −30 / −30 |
| `diesel_four` | 81.1 / 81.6 | 52.2 / 52.5 | 20 / 20 | 71.4 / 72.3 | 23.5 / 23.9 | −30 / −30 |
| `v8_cross_plane` | 83.9 / 84.3 | 58.4 / 58.7 | 20 / 20 | 76.0 / 76.8 | 33.7 / 34.2 | −30 / −30 |
| `v16_cadillac` | 85.1 / 85.5 | 61.3 / 61.6 | 20 / 20 | 78.0 / 78.7 | 38.5 / 39.0 | −30 / −30 |
| `w16_hypercar` | 85.3 / 85.7 | 61.9 / 62.1 | 20 / 20 | 78.3 / 79.1 | 39.5 / 39.9 | −30 / −30 |

Overnight stays exactly the outside air, the former `cold` to the bit: left 12 h, the network would end 0.3 K (city car) to 2.2 K (W16) above it, within the ±2 K asked of force-cooled tests.

| Measurement | Model | Published | Source |
|---|---|---|---|
| Coolant of an engine shut down at 93 °C, at 26.7 °C, after 7 h | 2.8 K above the air (city car) | "the ECT will equal AAT" in about 7 hours, on curves recorded at 4.4, 15.6, 26.7 and 37.8 °C | patent US 9,790,842 B2, cooling system diagnostic (read) |
| "Cold" start: engine within 5.6 K (10 °F) of the air | 5.7 h (city car) to 8.8 h (W16) at 20 °C | EPA definition (1993); the FTP waits 12 to 36 h | EPA 1993 and CFR, quoted by Kockelman et al., TRB 2015 (read) |
| Pace of the cooling | 57 % of the gap lost in 2 h, 99.6 % in 12 h (city car) | "up to 12 hours to fully cool an engine, but heat loss is most significant in the first two hours" | Kockelman et al., TRB 2015 (read) |
| A test night | 9 h at 14 °C: coolant at 15.3 °C (city car, +1.3 K) | at least 9 h at 14 °C for the ATCT, meant as a night; force-cooled, the engine must be within ±2 °C of the set point | Regulation (EU) 2017/1151, Sub-Annex 6a (read) |
| What an insulated bonnet keeps | without insulation, the city car is still 12 K above the air after 4 h | under-bonnet encapsulation keeps 9 K more coolant and 11 K more oil after 4 h; 6 and 10 K after 9 h | Jaguar Land Rover and Autoneum, quoted by Yuan et al., *Applied Thermal Engineering* 164 (2020); SAE 2020-01-0158 (read, absolute values confidential) |

The model cools a little more slowly than the patent's car: a time constant of 1.7 to 2 h, not 2.2, would bring the coolant within 1 or 2 K of the air after 7 h. Nothing was refitted: the still-air coefficient is the network's own, assumed, and refitting it would change the driving.

**Fuel** (`city_14`, full WLTC, `--fuel 1`): at 20 °C, 6.76 L/100 km from warm, 6.76 after 30 min (the coolant is already above 70 °C, the end of warm-up), 6.79 after 2 h, 6.90 overnight; at −30 °C, 7.15, 7.16, 7.31 and 7.70. The coolant reaches 70 °C in 143 s after 2 h parked at 20 °C, in 271 s after a night.

### On the site

- **The default.** `DEFAULTS.startTemp` is `cold`, overnight; the C++, the CLI and `gen_presets.py` keep `warm`, the bench reference of the fingerprints, the spec sheet and the tests: this is the exception to "an engine's default values" in `CLAUDE.md`. The car button's summary says what differs from overnight ("start: 2 h"). **An old link without the `start` code now starts cold**: it did not write `warm`, which was the default; a `start=cold` link stays overnight.
- **Gauges before the first start.** They wrote 90 and 100 °C, or the outside air. They now read the chosen state, computed by the page's C++ (`rf_start_thermal`, `Spec.startCoolantC`), which the panel shows too.
- **Engine off.** The model cools step by step while the sound runs. But 2.2 s after switching off, the sound is suspended, and the model with it: the engine used to stay frozen at its temperature, and the gauges fell back to the chosen start state. The gauges now read the cooling computed from the last telemetry (`rf_rest_thermal`), and the worklet catches up the suspended time when it resumes (`rf_soak`), before cranking. Changing the air or the start state resets the engine to the chosen state.
- **The ride.** Switching to the ride, or back, rebuilds the driving model: it restarted from the chosen state, and a warm engine went cold again. It now keeps its temperatures (`carryThermal`).
- **The model set running at idle** (ride, journeys, tests) starts with the air of an established idle as long as the coolant has not finished warming up (the ECU still holds a fast idle), as after a night ("The cold start"); beyond, like a warm engine. Starting from a warm engine's empty manifold, the speed dips in the first tenth: down to 530 rpm for 777 on `carb_twin_cam`'s carburettors at −30 °C. On the two-stroke, the air of an established idle at 80 °C coolant made it dip further (551 rpm against 762): hence the limit at warm-up.

### Tests, fingerprints and parity

`tests/depart_test.cpp`: the stops fall between the warm engine and the night for every preset, at 20 and −30 °C; the stop is the cooling of the driving model engine off within 0.01 K; the coolant rises first, and the night leaves less than 2.5 K; the model set running after 2 h does not dip; a rebuilt model takes the temperatures back. Each fails when what it protects is removed: the cooling at the start, the same path as the model (wind in the parking step), the metal hotter than the coolant, a tripled convection, the manifold of an established idle, `carryThermal`, `soakThermal`. `web/tests/depart.spec.ts`: by default, the gauges read the air at −30 °C, then the computed state of 2 h and 30 min; engine off, sound suspended, the gauges cool down and the engine restarts from there; changing the start state resets it to the chosen state. Counter-tests: gauges written in, warm default, no catch-up on resuming, state kept after a change. The specs that measure a warm engine ask for one; `socle.spec.ts` follows the new default.

No fingerprint changes: `Warm` and `Cold` take the same path as before, to the bit. `check_wasm.mjs` compares a 2 h stop cranked at −20 °C (sound, fuel, temperatures, and the start state: `start_coolant_c` and `start_oil_c`, added to the `raw` line) and half an hour set running at idle at 10 °C.

### What is missing

- **No under-bonnet air**: neither the heat that lingers under the bonnet after shutdown, nor the bonnet radiating, nor any encapsulation. The still-air coefficient is assumed, and constant: natural convection would grow as (ΔT)^1/4, radiation would drop in deep cold; no wind, rain or snow on a car parked outside.
- **The radiator at rest** gets nothing more from the engine: no thermosiphon, no fan running on after shutdown.
- **Overnight is exactly the outside air**, like the former cold start; a car parked in a garage is not offered.
- **The battery**: its temperature, and what it gives the starter, belong to the starter. Since the integration, the network has a battery node that follows the stop with its own inertia: see "When settings meet (3)".
- Both intermediate stops apply to every engine, rotary and two-stroke included: the network is the same, with masses assumed per litre.

### What is read, what is exposed

Exposed: `parkedSeconds(StartTemp)`, `ThermalNetwork::soak(seconds, air)` and `place(coolant, oil, metal)`, `DrivingModel::startThermal()` (the chosen state, without changing the model), `soakThermal(seconds)` and `carryThermal(network)`; `rf_start_thermal`, `rf_soak`, `rf_rest_thermal`. The starter can read the coolant and oil at the start from `DrivingModel::thermal()` right after construction, and the parking time from `parkedSeconds` (−1 overnight) for its battery temperature.

Listening remains to be done, where the fast idle changes with the stop: `revforge-render --out start_2h.wav --preset city_14 --start two_hours --ambient -30 --scenario start --seconds 20`, against `--start cold` and `--start half_hour`.

## The starter, the battery and a cold engine catching

Before, at −30 °C, the city car cranked at 250-290 rpm, as when warm, and caught after 0.82 s: the starter saw neither the cold battery nor the thick oil (the running engine's square-root law added only 30 % friction at cranking), and the engine caught at a fixed time. Now the lead-acid battery, the starter it feeds, the oil of the engine's era and every firing of the crank are computed. Code: `core/src/cold_start.cpp` (pure functions and `StartModel`), the cranking branch of `DrivingModel::updateEngine`, `EngineSound::setStart`; tests: `tests/demarreur_test.cpp`; constants rebuilt by `tools/cold_start_fits.py`.

### Warm, nothing changes

The original starter is calibrated on its reference battery: full, in the bay of a warm engine on a 20 °C day (32 °C). The real battery acts only through the gap between its current and that reference's at the same speed, `ΔT_pinion = k·(I − I_ref)`, both integrated step by step: warm at 20 °C, the gap is exactly zero, and torque, speed and sound are the original ones, bit for bit (of the 77 former fingerprints, only the two cold starts change). Above 80 °C oil, cranking also keeps its friction law and its synchronisation time, in seconds; and if every cycle fires for sure, spread included, the engine catches at the first firing, as before.

### The battery

A 12 V battery sized for the engine, as in a catalogue (Varta Blue Dynamic, from memory: 44 Ah 440 A, 60 Ah 540 A, 74 Ah 680 A, 95 Ah 800 A): `CCA = 300 + 120 A/L`, 1.25 times on a diesel, 300 to 1000 A; capacity `CCA/9` Ah.

```
V = E(SOC) − I·R(T, SOC) − V_K·x/(1 − x),   x = q/Q(T, SOC)       (Shepherd)
E = 11.8 + 0.9·SOC     dq/dt = I − q/60 s     R(T) ∝ exp(706 K·(1/T − 1/255 K))     Q(T) ∝ exp(−1060 K·(1/T − 1/255 K))
```

- **Fitted to the EN 50342-1 test** at −18 °C: 7.5 V after 10 s at the rated current, then 6 V after 73 s at 60 % of it, after a 10 s rest; the knee reached at the end of the test (assumed), the falling charge included: `I·R = 5.06 V`, `V_K = 0.139 V`, `Q = 33.3 s × I`. A battery that just meets its rating; a new one does better.
- **Cold.** Resistance follows the rating convention (BCI: the 0 °C current is 1.2 times the −18 °C one), 706 K: 30 % less at 25 °C than at −18 °C, 15 % more at −30 °C. The high-rate charge falls faster (55 % at −18 °C of the 25 °C one, the order of Battery University): this is what makes a battery that is made to insist run out. The Exide table reproduced everywhere (available power 100, 65, 40, 25 % at 27, 0, −18, −35 °C) is harsher: it probably mixes both.
- **The electrolyte freezes** according to the charge: −60 °C full, −24 °C half charged, −7 °C empty (specific-gravity tables). Frozen, the battery has thirty times its resistance (assumed).
- **The current drawn** lowers the charge; at rest the acid returns to the plates (60 s, assumed); with the engine running the alternator holds 14.2 V and returns what the battery accepts, four times its discharge resistance (assumed), at most a quarter of its capacity in amps. It costs the engine nothing: the calibrated friction already includes it.
- **Its temperature.** After a night outside, the air's; warm engine, the bay's, 12 K above (like the air-filter bay air, assumed); in between, by how far the coolant has come (computed by the other subject, "the state at the start"). A mid or rear engine has its battery up front: at air temperature. Glow plugs draw 48 A (four times 12 A, assumed). Since the integration, this is the air around the battery: the battery itself follows it with its own inertia, a node of the thermal network ("When settings meet (3)").

### The starter

A DC motor: `I = (E − V_p − k·ω)/(R_bat + R_cables + R_armature)`, `T = k·I` at the pinion, then the reduction and the ring gear (`starterTeeth`). The original line sets `k = E_ref/ω_free` and the total resistance `E_ref²/(4P)`, the one that gives the starter's power; cables are 1.5 mΩ, the armature the rest. Its copper (60 % of its resistance, assumed) follows 0.393 %/K: at −30 °C it almost makes up for the battery. The starter sits halfway between the air and the coolant (assumed). Cranking speed is the balance of this torque against the compressions (`compressionLoadNm`) and the friction of the oil at its temperature.

**A small engine has a small starter.** Below 500 cc, the power of the starter and the current of the battery follow the displacement to the power 2/3 (`smallEngineShare`, assumed: no data sheet was found for a 50), and the inertia of the armature follows it further: a car's starter spun a 49 cc engine like a top, too fast for it to catch. Above 500 cc, nothing changes.

### The oil of each era

One Vogel law per grade, fitted on three points: KV40 and KV100 of a typical oil, and the SAE J300 CCS limit of its W class (0W: 6200 mPa·s at −35 °C, 10W and 15W: 7000 at −25 and −20 °C, 20W: 9500 at −15 °C), at the same margin as the reference 5W-30 (4250 mPa·s for 6600 at −30 °C). The single-grade SAE 30, with no winter class, takes the ASTM D341 (Walther) extrapolation at −10 °C. At −20 °C: 0W-20 1.0 Pa·s, 5W-30 1.7, 10W-40 2.9, 15W-40 4.5, 20W-50 10, SAE 30 19.

| Preset | Oil | Why |
|---|---|---|
| `three_cyl_turbo` | 0W-20 | small 2010s boosted engine (VW 508, Ford WSS-M2C947) |
| `retro_coupe` | 15W-40 | 1980s six, mineral oil |
| `vr6_golf` | 10W-40 | 1990s (VW 500.00) |
| `carb_twin_cam` | 20W-50 | 1970s twin cam with carburettors, mineral |
| `v16_cadillac` | SAE 30 | a 1930 summer single grade; owners switched to a winter oil |
| the others | 5W-30 | the reference, 1995 to 2015 |

**Friction.** Above 80 °C every grade rubs like the reference, bit for bit: the warm engine is calibrated there, and its fingerprints do not move. Below, the shape of its own curve: running, the thermal subject's square-root law (Sandoval and Heywood), joined at 80 °C. **At cranking** cold oil weighs more: `(μ/μ₈₀)^0.86`, joined at 80 °C. The exponent is fitted to the Exide table (power an engine asks of its starter: 100, 155, 210, 350 % at 27, 0, −18, −35 °C), city car at 150 rpm; Petroff would give 1, and the square root 0.5 asked for only 129 % at −35 °C: this is what made cold starting so easy. The switch from one law to the other happens at once, when the engine catches.

### Catching

With oil below 80 °C, the ECU synchronises in revolutions, as many as the original start makes at its warm cranking speed (`referenceCrankRpm`): cranked half as fast, it waits twice as long. Then every cylinder passing its top dead centre tries its luck, from a generator of its own:

- **Petrol.** A winter petrol of nine pure compounds (butane to decane, Antoine, shares set on the EN 228 winter class: E70 25 %, E100 48 %, E150 87 %, true vapour pressure at 37.8 °C 79 kPa). What reaches the cylinder (the injection's x-τ film, a carburettor's manifold film) evaporates at equilibrium in the trapped air, at the wall temperature (Raoult, Rachford-Rice with a non-condensing gas). At −30 °C, 13 % of an injection at 8 times stoichiometric; at 20 °C, 88 % at stoichiometric. The ECU aims at a rich vapour (φ 1.3, assumed), at most 20 times stoichiometric per cycle (assumed), and only compensates a warm engine's film: a cold engine's first cycles are 40 % lean. A choke, with no ECU, compensates ahead of time the share a dry manifold soaks up. The cycle fires if the vapour, spread by ±15 % from cycle to cycle (assumed, bounded law), falls between 0.6 (the lean limit measured at cranking by Shin et al., 1997) and 3 (light vapour, Zabetakis). The accelerator pump throws its petrol into the manifold at every pedal stroke.
- **Diesel.** The end of compression is integrated from intake closing to top dead centre, with Hohenberg's wall losses (which keep an exchange with the piston almost still) and a ring leak fitted to the compression test (14.7 bar at 10.5:1, 31.6 bar at 18:1 at 250 rpm warm; manuals: 12 to 14 and 25 to 31 bar). At −30 °C and 150 rpm: 24 bar, 490 K, exponent 1.25; at 90 rpm, 16 bar, 406 K, exponent 1.18. The delay is the existing model's (Hardenberg and Hase); the injection misfires if it exceeds 30° (assumed, spread by ±20 %). The glow plug (metal: 1000 °C, 3 s) heats up to 850 °C below 20 °C coolant, about 5.8 s, and warms by a quarter of the gap the gas where the flame starts (assumed).
- **A firing** releases half the charge's heat at its richness (cold walls, slow flame: assumed); added as pressure at top dead centre and expanded with 1.3, it gives back an Otto cycle's work. The engine has caught when it exceeds the pinion's free speed, or one and a half times its cranking speed (and at least 150 rpm: the driver hears it go, assumed); the driving model takes over, with the share of firing cycles as long as it has not reached idle. If it drops back, key held, the pinion cranks it again.

**Two-stroke and rotary.** Battery, starter and oil apply to them; a two-stroke's oil is mixed in the petrol and its bearings roll: only the film of its skirts thickens, at the temperature of the metal ("The two-stroke"), and its grade does not count (a limit). The two-stroke goes through its carburettor and its port compressions, one firing per turn and per cylinder; the rotary through its injection, one per rotor and per shaft turn, its chambers expanding over 270°. Neither a rotary's flooding nor the petrol wetting a two-stroke's crankcase is modelled.

### The key

The starter turns as long as the key is held (`crank`, `releaseKey`). Let go before the engine has caught, the ECU keeps the starter going for 10 s at most (`kAutoCrankS`, the order of owner's manuals: no more than 10 s per attempt), like a push-button start: this is how a short click starts a warm engine as before. Past that, the start has failed: the engine stops, and one can try again. On the site, the restart button is held with the finger (or the D key); a lamp says "Glow plugs" and "Won't start", and a battery gauge shows its voltage and the starter current. On the command line, `--scenario start` prints the record (time to catch, cranking speed, misfires, lowest voltage, current, charge), with `--oil`, `--battery PCT`, `--crank-max S`, `--attempts N` (30 s rest between two) and `--crank FILE` (CSV every 10 ms).

### Sound

The starter receives the real current, as a gap to the reference battery (`setStarter`, `supply`): the brushes follow it, and the tooth contact follows the torque, which slackens at every firing. While cranking, every cylinder that opens fires at the share the model gives, drawn from a generator of its own (`setStart`, `startRandom`): a firing blows out its charge, a misfire only the compressed air. Warm, none of this runs. Measured (`--db 1`, against the former start): +0.3 dB at 20 °C, +2.2 dB at −30 °C (twice as much starter, and the idle taking off), −3.4 dB for the diesel at −20 °C (5.8 s of silent preheat).

### Figures

Cold start, everything at air temperature, battery full: `revforge-render --out none --preset X --scenario start --start cold --ambient T --seconds 14`. Mean cranking speed before the first firing, time from the key to the catch, misfires/firings while cranking, lowest voltage. | Preset | Oil | 20 °C | −10 °C | −20 °C | −30 °C |
|---|---|---|---|---|---|
| `city_14` | 5W-30 | 283 rpm, 0.99 s, 0/1, 9.5 V | 249, 1.13 s, 0/1, 8.6 V | 214, 1.30 s, 0/1, 8.3 V | 154, 1.80 s, 0/1, 7.8 V |
| `four_cyl_sport` | 5W-30 | 262, 0.96 s, 0/1, 9.5 V | 225, 1.12 s, 0/1, 8.6 V | 187, 1.33 s, 0/1, 8.2 V | 121, 2.08 s, 0/1, 7.8 V |
| `three_cyl_turbo` | 0W-20 | 293, 1.00 s, 0/1, 9.6 V | 261, 1.12 s, 0/1, 8.7 V | 229, 1.27 s, 0/1, 8.3 V | 172, 1.69 s, 0/1, 7.9 V |
| `hot_hatch_turbo` | 5W-30 | 263, 0.96 s, 0/1, 9.5 V | 224, 1.12 s, 0/1, 8.6 V | 187, 1.34 s, 0/1, 8.2 V | 121, 2.05 s, 0/1, 7.8 V |
| `hot_hatch_na` | 5W-30 | 263, 0.96 s, 0/1, 9.5 V | 223, 1.13 s, 0/1, 8.6 V | 183, 1.36 s, 0/1, 8.2 V | 113, 2.22 s, 0/1, 7.8 V |
| `five_cyl_turbo` | 5W-30 | 247, 1.01 s, 0/1, 9.4 V | 209, 1.19 s, 0/1, 8.5 V | 174, 1.42 s, 0/1, 8.1 V | 116, 2.12 s, 0/1, 7.7 V |
| `inline_six` | 5W-30 | 232, 0.99 s, 0/1, 9.4 V | 197, 1.15 s, 0/1, 8.5 V | 164, 1.38 s, 0/1, 8.1 V | 111, 2.01 s, 0/1, 7.7 V |
| `v6_gt` | 5W-30 | 235, 0.98 s, 0/1, 9.4 V | 203, 1.12 s, 0/1, 8.5 V | 173, 1.31 s, 0/1, 8.1 V | 122, 1.84 s, 0/1, 7.7 V |
| `flat_six` | 5W-30 | 226, 0.93 s, 0/1, 9.3 V | 198, 1.06 s, 0/1, 8.4 V | 169, 1.23 s, 0/1, 8.0 V | 121, 1.70 s, 0/1, 7.6 V |
| `boxer_four_turbo` | 5W-30 | 250, 1.00 s, 0/1, 9.4 V | 216, 1.15 s, 0/1, 8.5 V | 182, 1.36 s, 0/1, 8.1 V | 119, 1.89 s, 0/1, 7.7 V |
| `v8_cross_plane` | 5W-30 | 180, 0.95 s, 0/1, 9.3 V | 165, 1.05 s, 0/1, 8.4 V | 148, 1.16 s, 0/1, 8.0 V | 118, 1.44 s, 0/1, 7.6 V |
| `v10_open` | 5W-30 | 181, 0.91 s, 0/1, 9.2 V | 164, 1.00 s, 0/1, 8.3 V | 147, 1.11 s, 0/1, 7.9 V | 116, 1.39 s, 0/1, 7.5 V |
| `v12` | 5W-30 | 169, 0.93 s, 0/1, 8.9 V | 156, 1.02 s, 0/1, 8.0 V | 141, 1.12 s, 0/1, 7.6 V | 115, 1.35 s, 0/1, 7.2 V |
| `diesel_four` | 5W-30 | 223, 0.98 s, 0/1, 9.7 V | 201, 6.81 s (preheat 5.7 s), 0/1, 8.5 V | 178, 6.97 s (5.8 s), 0/1, 8.1 V | 130, 8.17 s (5.8 s), 8/1, 7.7 V |
| `retro_coupe` | 15W-40 | 238, 0.97 s, 0/1, 9.4 V | 192, 1.19 s, 0/1, 8.5 V | 149, 1.52 s, 0/1, 8.1 V | 89, 2.54 s, 0/1, 7.7 V |
| `v8_supercharged` | 5W-30 | 171, 0.92 s, 0/1, 9.1 V | 156, 1.01 s, 0/1, 8.2 V | 141, 1.11 s, 0/1, 7.8 V | 113, 1.38 s, 0/1, 7.4 V |
| `carb_twin_cam` | 20W-50 | 257, 0.98 s, 0/1, 9.5 V | 184, 1.36 s, 0/1, 8.6 V | 115, 2.17 s, 0/1, 8.2 V | 44, 5.65 s, 0/3, 7.8 V |
| `twin_rotor_13` | 5W-30 | 271, 0.93 s, 0/1, 9.4 V | 258, 0.97 s, 0/1, 8.5 V | 245, 1.02 s, 0/1, 8.1 V | 217, 1.15 s, 0/1, 7.7 V |
| `vr6_golf` | 10W-40 | 233, 0.99 s, 0/1, 9.4 V | 193, 1.18 s, 0/1, 8.5 V | 157, 1.44 s, 0/1, 8.1 V | 105, 2.15 s, 0/1, 7.7 V |
| `w12_continental` | 5W-30 | 170, 0.95 s, 0/1, 9.2 V | 155, 1.05 s, 0/2, 8.3 V | 139, 1.15 s, 0/1, 7.9 V | 111, 1.41 s, 0/1, 7.5 V |
| `w16_hypercar` | 5W-30 | 162, 0.99 s, 1/2, 8.3 V | 147, 1.04 s, 0/2, 7.3 V | 133, 1.15 s, 0/2, 6.9 V | 106, 1.40 s, 0/1, 6.5 V |
| `v16_cadillac` | SAE 30 | 154, 1.07 s, 1/3, 8.7 V | 103, 1.46 s, 0/3, 7.7 V | 55 rpm, **does not start** (108 firings in 10 s), 7.3 V | 16 rpm, **does not start**, 6.8 V |
| `two_stroke_triple` | 5W-30 | 312, 1.00 s, 0/1, 9.5 V | 280, 1.36 s, 3/2, 8.6 V | 247, 1.68 s, 4/3, 8.2 V | 189, 2.77 s, 9/4, 7.8 V |
| `scooter_50` | 5W-30 | 350, 1.05 s, 0/1, 9.7 V | 329, 1.12 s, 0/1, 8.8 V | 304, 1.22 s, 0/1, 8.4 V | 255, 1.45 s, 0/1, 8.0 V, then stalls |

In short:

| | 20 °C | −10 °C | −20 °C | −30 °C |
|---|---|---|---|---|
| Cranking speed, 5W-30 and 0W-20 | 160 to 310 rpm | 147 to 271 | 133 to 245 | 106 to 172 (rotary 217) |
| Time to catch, petrol | 0.91 to 1.07 s | 0.97 to 1.46 s | 1.02 to 2.17 s | 1.15 to 2.57 s (5.65 s, 20W-50) |
| Diesel (preheat included) | 0.98 s | 6.81 s | 6.97 s | 8.17 s, 8 misfires |
| Lowest voltage | 8.3 to 9.7 V | 7.3 to 8.7 V | 6.9 to 8.3 V | 6.5 to 7.9 V |
| Fails | — | — | Cadillac, SAE 30 (55 rpm) | Cadillac, SAE 30 (16 rpm) |

| Measure | Model | Published | Source |
|---|---|---|---|
| Cold cranking speed | 106 to 172 rpm at −30 °C on 5W-30 or 0W-20 (the rotary, without skirts, 217); 44 to 105 on older oils | 60 to 150 rpm | common order of magnitude; minimum firing speed of a petrol engine 60 to 100 rpm (Bosch, from memory) |
| Warm cranking speed | 160 to 310 rpm | 150 to 300 | same |
| Power asked of the starter | ×1.16 at 0 °C, ×1.64 at −18 °C, ×4.0 at −35 °C (city car, 150 rpm) | ×1.55, ×2.1, ×3.5 | Exide table, reproduced by manuals and forums (seen quoted): the 0.86 exponent is fitted on it |
| Voltage under the starter | 8.3 to 9.7 V at 20 °C, 6.5 to 7.9 V at −30 °C | at least 9.6 V at half the rated current (load test); 7.2 to 7.5 V at the rated current at −18 °C | EN 50342-1, SAE J537 (from memory) |
| First vapour | 31 % of the injected fuel at 20 °C (5 times stoichiometric), 6 % at −30 °C | 15 to 20 % (first cycle, room temperature), under 10 % in deep cold | Shin et al., KSME Int. J. 1997; Lang and Cheng, SAE 2004-01-3057 (abstracts seen quoted) |
| Lean limit at cranking | 0.6 (taken) | 0.6 | Shin et al. 1997 |
| Start at −30 °C | 1.4 to 2.2 s, modern engines; the Cadillac on summer oil does not start | "about 5 s" (methanol V6, plasma ignition); below −30 °C a block heater is advised for direct injection | SAE 930331; GM TechLink (seen quoted) |

What it shows: the city car cranks at 154 rpm at −30 °C instead of 250-290, catches in 1.8 s instead of 0.82, and its battery falls to 7.8 V. Older oils slow the crank far more than cold alone: the Alfa's 20W-50 cranks it at 44 rpm at −30 °C (5.7 s), the Cadillac's SAE 30 keeps it from going from −20 °C. The diesel catches quickly once preheated; at −30 °C and 130 rpm, a few injections misfire before the catch.

### What is assumed, and what is missing

- **Assumed**: the vapour the ECU aims at and its injection ceiling, the mixture spread (±15 %) and the delay spread (±20 %), the diesel window (30°), the heat a firing keeps (half), the glow plug's share (a quarter of the gap), the catch threshold (one and a half times the cranking speed, at least 150 rpm), the bay (12 K), the starter's copper share, the cables, the alternator's recharge, the margin of commercial oils under their J300 limit.
- **The first cycle evaporates too well**: at equilibrium, everything that reaches the cylinder, when Shin et al. measure half as much; neither the film on the cold liner and piston nor the evaporation time is counted. So at −30 °C a modern engine catches from its first firings: the slow crank and the synchronisation revolutions make its struggle, more than misfires.
- **A diesel's delay** (Hardenberg and Hase, the running diesel's model) is fitted to running engines, 700 to 900 K: at cranking its pressure term dominates and temperature weighs little. Preheating only lowers the minimum speed by a few tens of rpm (between 90 and 120 rpm at −30 °C, it only lights a share of the injections). With Wolfer's law, in exp(4650/T), temperature would dominate.
- **The oil film does not heat** while cranking: the cranking law holds until the catch, the running one afterwards. An engine already firing every cycle but turning too slowly (the Cadillac on SAE 30 at −20 °C, 108 firings in 10 s) does not catch, where a heating film would probably help it.
- Neither waxing diesel (a French winter diesel, filterable down to −15 or −20 °C, clogs its filter at −30 °C), nor direct injection at cranking (rail pressure not yet built: "slightly longer" according to GM), nor E10 (ethanol makes petrol more volatile than Raoult says), nor a starter's magnet (ferrite gives more flux when cold), nor its armature heating over a long crank.
- **A test changed conditions**: the cold-start test (`cold_start_test.cpp`) judged the idle 2 s after the key; it now judges it 2 s after the catch, the start now taking its real time (5.8 s of preheat for the diesel). It no longer asks a summer single grade (the Cadillac) to start at −20 °C nor to hold at −30 °C when set running: it cannot (counter-check: with it, the test fails; with a 0W-20, it starts, `demarreur_test.cpp`). To be checked in review.

### What is read, and what is exposed

Read: the air temperature (`ambientC`), the coolant and oil when the key turns (`ThermalNetwork`, computed by the state at the start), the air pressure (atmosphere), the fuel (`FuelGrade`), the starter's compression ratio. Exposed: `batteryStartC`, `starterWindingC`, `batterySpecOf`, `batteryVolts`, `stepBattery`, `crankingViscosityExcess`, `runningViscosityExcess`, `oilViscosityPaS(OilGrade, T)`, `crankCompression`, `vaporizedShare`, `startFuelShare`, `petrolFiringChance`, `crankIgnitionDelayDeg`, `glowPreheatS`; in `DrivingModel`: `releaseKey`, `startFailed`, `batteryVolts`, `starterAmps`, `preheatLeft`, `start()` (the record).

Listening remains to be done, on files: `revforge-render --out cold.wav --preset city_14 --start cold --ambient -30 --scenario start --seconds 8`, the preheated diesel (`--preset diesel_four --start cold --ambient -20 --scenario start --seconds 10`), the misfiring two-stroke (`--preset two_stroke_triple --start cold --ambient -30 --scenario start --seconds 8`), and the Cadillac that does not catch (`--preset v16_cadillac --start cold --ambient -20 --scenario start --seconds 14`).

## When settings meet (3): the stop and the starter

The two previous sections were written at the same time, each without the other: "The start" computes the engine after a stop, "The starter" the battery, the starter, the oil and the catch. Brought together (`feat/froid`), they meet in four places. Code: the battery node of `ThermalNetwork` (`thermal.cpp`), `batteryThermalOf` (`cold_start.cpp`), `StartConditions::batteryC`; tests: the end of `tests/jonctions_test.cpp` and of `web/tests/jonctions.spec.ts`.

### The battery after a stop

The starter only knew the night (battery at the outside air) and the warm engine (in the bay, 12 K above); in between, it put the battery at the bay air, by how far the coolant had come, at once. There were two choices: read the bay temperature that the network gives, or give the battery its own mass in the network. The calculation decides:

```
Varta Blue Dynamic D24: 60 Ah, 540 A, 14.7 kg, 242 × 175 × 190 mm           (retailer data sheets)
mass          m = Ah × 14.7/60 kg                       city car, 51.5 Ah: 12.6 kg
capacity      C = m × 896 J/(kg·K)                      (lead-acid, literature value quoted by NREL; 872 measured)
                                                        11.3 kJ/K
area          S = 0.201 m² × (m/14.7)^(2/3)             the five faces off the tray: 0.181 m²
conductance   G = 8 W/(m²·K) × S                        the network's still air, that of the block and sump: 1.45 W/K
              τ = C/G = 7,800 s ≈ 2.2 h                 2 L diesel (75 Ah): 2.5 h; Cadillac (111 Ah): 2.8 h
```

A battery therefore takes as long to cool as the engine coolant (2.2 h for the same city car): putting it at the bay air after half an hour or two hours parked took away all its inertia. Hence a **battery node** in the network, with nothing typed in:

```
C_b dT_b/dt = G_b·(T_around − T_b)        T_around = batteryStartC(T_air, T_coolant, placement)
```

The air around it stays the starter's: the bay's, which follows the coolant, or the outside air for a mid or rear engine (its battery is up front). The node gives nothing back to the rest of the network: neither the coolant, nor the oil, nor the driving change. It steps with the network, engine running or off, and inside `soak` (1 s steps: within 0.01 K of the 10 ms step, test). Started warm, it is exactly the starter's reference battery; overnight, the air: the 80 fingerprints from before do not move.

Battery at the start (°C) and the city car's start (`city_14`), against the battery without inertia from before the merge:

| Air | Stop | Battery | Without inertia | Start |
|---|---|---|---|---|
| −30 °C | just driven | −18.0 | −18.0 | 277 rpm, caught at 0.82 s, 8.67 V |
| −30 °C | 30 min | −18.2 | −20.0 | 282 rpm, 0.99 s, 8.60 V (8.54 without inertia) |
| −30 °C | 2 h | −20.6 | −25.0 | 277 rpm, 1.01 s, 8.35 V (8.21 without inertia) |
| −30 °C | overnight | −30.0 | −30.0 | 154 rpm, 1.80 s, 7.84 V |
| 20 °C | 30 min | 31.9 | | 286 rpm, 0.82 s, 9.90 V |
| 20 °C | 2 h | 29.5 | | 289 rpm, 0.97 s, 9.79 V |

After two hours at −30 °C, the oil is down to 20.6 °C, but the engine cranks almost as when warm: below 80 °C of oil, cranking is played cycle by cycle, but at 20 °C the oil brakes little, and the battery has kept ten degrees more than the air. The other engines follow (`revforge-render --out none --preset X --scenario start --start two_hours --ambient -30`): the diesel (−20.3 °C, 219 rpm, without preheat, its coolant being at 23.5 °C), the Alfa's 20W-50 (−20.4 °C, 253 rpm), the Cadillac (−19.5 °C, 153 rpm: it starts, where the night stops it), the mid-engined flat six (its battery stays at −30 °C).

**The cold-start table** of "The starter" is re-measured as it stands: the 23 presets at 20, −10, −20 and −30 °C give the same figures, overnight putting the battery at the air as before. The only difference in the code, without effect on these presets: the starter put an engine at its "natural" placement up front; it now takes the body's placement (`placementOf`), and a supercar left at its natural (mid) placement keeps its battery at the outside air.

No published cooling curve of a battery under the bonnet was found: τ is not checked against a measurement.

### Stop and restart on the site

- **The suspended time.** Engine off, the sound is suspended 2.2 s later; on resuming, the worklet catches up that time (`rf_soak`): the battery cools with the rest of the network, and acid returns to its plates (`StartModel::rest`, the exact solution of `stepBattery` without current, one-minute time constant). The starter starts from that battery.
- **The drive.** Switching to the drive, or back, rebuilds the model: it kept its temperatures (`carryThermal`), it now also keeps its battery, charge and acid included (`carryBattery`); a failed start just before no longer leaves a fresh battery.
- **The gauges.** Coolant, oil and battery all come from the C++. Before the first start, the state at the start (`rf_start_thermal`: 0 coolant, 1 oil, 3 battery; `rf_rest_battery_v` for the open-circuit voltage of a full, rested battery, 12.7 V); engine off, sound suspended, the cooling since the last telemetry (`rf_rest_thermal`, which takes the battery, and `rf_rest_battery_v` from `rf_battery_state`: charge, depleted acid, temperature); running, the telemetry. Under its gauge, the battery shows its temperature; the panel shows the battery at the start.
- **Its place.** The starter had made the battery a seventh dial among the right-hand gauges: one more row (189 px) pushed the sound level down by 190 px and the dynamics by 30 px, off the screen of the dashboard tests (`tableau.spec.ts`, 1440 × 1100 and 1440 × 1320), which failed on every pass. It became a bar in the driving station, under the starter it feeds (`BatteryGauge`): 6 to 16 V, red below 9.6 V (the lowest the load test allows), a mark at 12.7 V; the station, sticky and scrolling, does not make the row taller.

### The site's first start

The site starts overnight: its first start goes through the cold catch. Measured with Playwright on the site's default engine (2 L four-cylinder, city car), from the key to the catch, lowest voltage read from the telemetry (30 times a second, which misses the inrush dip; on the same engine, the command line gives 261 rpm, 0.96 s and 9.47 V overnight at 20 °C, 119 rpm, 2.11 s and 7.76 V at −30 °C):

| Start | Cranking | Catch | Voltage read |
|---|---|---|---|
| overnight, 20 °C | 257 rpm | 1.0 s | 9.9 V |
| overnight, −30 °C | 115 rpm | 2.1 s | 8.3 V |
| 2 h, −30 °C (battery −20.4 °C) | 270 rpm | 0.9 s | 10.7 V |
| just driven, 20 °C | 280 rpm | 0.8 s | 11.7 V |

### Every value of `StartTemp`

Nothing in the starter reads the start label: the synchronisation in revolutions and the cranking law (oil below 80 °C), the certain catch (oil), the film left by an engine that has just run (coolant), the preheat (coolant below 20 °C) and the battery (its node) read temperatures. The model set running at idle still tested `startTemp != Warm` before reading the coolant: it now reads only the coolant, and started warm it is at 90 °C, without fast idle, bit for bit. Two readings of the label remain, outside the starter: the spec sheet is measured warm (`measurePerformance`), and the command-line report names the chosen stop.

### Tests, fingerprints and parity

- `tests/jonctions_test.cpp`: warm, the reference battery bit for bit, overnight the air; after 30 min and 2 h, colder than before, warmer than the bay air; step by step or at once, the same; the starter reads this node; a mid engine keeps its battery at the air; `rf_soak` lets acid return as step by step, and a rebuilt model keeps its battery. Counter-checks, all failing: a battery without inertia (at the bay air), a starter back on the coolant interpolation, `soakThermal` without the battery's rest, `carryBattery` without effect.
- `web/tests/jonctions.spec.ts`: two hours at −30 °C, coolant, oil and battery read from the C++ before the start, and found again running; stop then restart, the battery cooled for two hours and read by the starter; a failed start then the stop, the voltage rising at rest. Counter-checks, all failing: the gauge without temperature, the battery engine off without cooling, the voltage without rest, the worklet without catching up.
- **Fingerprints**: one more, `start_two_hours_minus30`; no other changes.
- **Parity**: `check_wasm.mjs` compares the battery at the start (`start_battery_c`, added to the `raw` line of `--fuel 1`) and the start after two hours at −30 °C.
- **`app.spec.ts:153`**, "the spec sheet follows the settings", waited 5 s for the worker's 0-100: it had failed four times out of four in a loaded pass on the start branch. Measured in Node on the requests the page sends (three settings, three passes), the WASM of `main` and that of the merged branch compute as fast (0-100 in 145 to 262 ms, acoustic sheet in 555 to 731 ms, on both sides, started warm or overnight); in the page, 250 to 390 ms then 1.0 to 1.2 s. This is no regression: it now waits with `CALCUL_A_PART`, like its neighbours.

### What is missing

- **The air around the battery** is the one the starter assumed: the bay 12 K above the air, warm engine, then by how far the coolant has come. Neither the heat that stagnates under the bonnet right after switching off (the bay air rises first), nor the airflow while driving (the battery keeps still air), nor the insulating sleeve of some cars, nor the heat the battery itself gives off under the starter.
- **τ is checked against no measurement**; mass and area follow a single catalogue battery.
- Changing the engine's placement on the site keeps the network's battery at its temperature, until the next change of air or start state.

Listening remains to be done, on files, without playing them (rendered into `sons2/froid/ecoute`): the city car at −30 °C overnight, after 2 h, then warm (`--preset city_14 --ambient -30 --start cold|two_hours|warm --scenario start --seconds 12`), the diesel at −20 °C (`--preset diesel_four --ambient -20 --start cold --seconds 14`), the two-stroke at −30 °C (`--preset two_stroke_triple --ambient -30 --start cold --seconds 10`), the Cadillac at −20 °C that does not start (`--preset v16_cadillac --ambient -20 --start cold --seconds 14`), the Alfa on 20W-50 at −30 °C (`--preset carb_twin_cam --ambient -30 --start cold --seconds 12`), all with `--scenario start`.

## Motorcycle and single-seater engines on screen

A motorcycle or a single-seater does not have a small car engine: no flywheel, no starter ring, no belt, no gearbox behind a bellhousing. When the body is `motorcycle` or `formula` (`familyOf`, `web/src/lib/machine.ts`), the five views draw other parts. The body decides, never a preset: a V-twin in a motorcycle or a V8 in a single-seater follow the same rules. All of this is drawing: nothing returns to the physics or the sound, and a car keeps its views.

| | Motorcycle | Single-seater |
|---|---|---|
| Block | leaning forward, crankcase and gearbox in one piece, short wet sump | very short and load-bearing, flat dry sump, pumps along the block |
| Valve drive | chain at one end, in its tunnel | gear train, finger followers, pneumatic return if set |
| Intake | one throttle and one trumpet per cylinder, under the airbox | trumpets under the air scoop; a turbo goes through a plenum |
| Exhaust | one header in front of the block | one header per bank; with a turbo, a single central outlet |
| Turbo | in front of the block (assumed) | in the V, at the end of the block, turbine and compressor on one long shaft, with the electric motor between them if `electricTurboKw` > 0 |
| Supercharger | behind the cylinders, driven by gears | same |
| Clutch | wet multiplate, coil springs, driven by the primary gears | four dry carbon plates, diaphragm, at the end of the crankshaft |
| Gearbox | two shafts, drum and forks, chain sprocket | two shafts, bevel pair, then spur pair to the differential |

**Published dimensions.** Bore and stroke are those of the settings; the rest relies on these figures:

- Formula 1 technical regulations, 2006 V8: 106.5 mm bore spacing for a 98 mm bore, crankshaft axis at least 58 mm above the reference plane, 95 kg; 2014 V6: axis at 90 mm, 145 kg;
- Formula 1 clutch: 97 mm and four friction plates (Sachs, 1.2 kg); AP Racing gives 97 mm for 900 bhp at 18,000 rpm, then 115 and 140 mm;
- motorcycle clutch: 9 lined and 9 plain plates of 138 mm (STM, superbike), 112 to 157 mm and 4 to 11 plates in catalogues, plain plates of 1.5 to 2 mm;
- one-litre inline four: block leaning by 32°, 103 mm rods for 80 × 49.7 mm (BMW S 1000 RR). `raceRodMm` (stroke + 0.65 bore) gives 102, and the on-screen gas uses the same rod.

**What is assumed**, for lack of a source: the lean of the other motorcycle engines (15° for a single, 25° at most for a V), the 46/76 primary, the 17-tooth sprocket, the 62 mm centre distance of a one-litre gearbox, the place of the gears on the shafts, the tooth counts (a sum of about 49, `pairTeeth`), how the final drive of a single-seater splits between the bevel and spur pairs (`formulaFinalTeeth`), the plate lift (about 2.1 mm on a motorcycle, 1.3 mm on a single-seater, drawn three times larger, as the screen says), and the place of the intercooler, brought next to the engine although it sits in a sidepod. Clutch diameters follow the cube root of an estimated torque (`sizingTorqueNm`), not the simulated one.

**The scale.** A small engine framed like a large one looks just as big. For every car, the engine view therefore carries a ruler, the size of the bare engine in centimetres (`engineEnvelope`, `engineSize.ts`) and a 66 × 115 mm drink can at the same scale. The clutch has a 50 mm ruler, and the gas view the real length and diameter of the line, which always takes the same room on screen. With these dimensions the motorcycle four fits in 41 × 39 × 37 cm, gearbox included, the single-seater V6 in 29 × 44 × 31, the V10 in 56 × 49 × 30, and a car V8 in 50 × 66 × 48.

**The gas.** `LINE_SCALE` (0.3) shortens the line as in C++. A V without a turbo, with two outlets (`routing: dual`) and no volume on the line, has two separate lines all the way out (`separateLines`, `fluidGas.ts`), each with the diameter of half an engine; elsewhere the two banks merge on screen. A single plume is computed, and drawn at both outlets. The calculation keeps one common throttle and volume, so the throttles of the cylinders open together.

**What is not done.** The C++ sizes a car gearbox (three shafts, hypoid final drive, reverse), of which the view only takes the ratios: the whine follows those teeth, not the ones on screen. On a motorcycle the gears themselves slide; the view shows separate dog rings. A dual-clutch or torque-converter gearbox keeps the car views. Straight-cut gears, as on these machines, need `boxTeeth: spur`: the default is helical.

## Tyre smoke and flames on screen

Two effects of the car view, with no feedback to the physics or to the sound. They are computed in metres and in real time, like the car and
the road, whereas the gas in the exhaust line follows the slow motion of the display.

**Smoke** (`tyreSmoke.ts`) follows the slip of the driven wheels computed by `DrivingModel`. The skin of the tyre heats by 34 K per metre
slid, loses 0.8 times its rise per second, starts smoking 90 K above the rolling rubber and smokes fully at 260 K. A stab of throttle thus
gives a wisp, a long wheelspin a cloud, and the smoke goes on while the rubber cools. Each puff leaves the contact patch, stays in the air
while the car moves away, and thins out as it spreads.

**Flames** (`exhaustFlames.ts`) come from the pops of the sound (`pops`), one per pop, never from a timer. Their size follows the square root
of the energy the line lets out (90 J as the reference). A real pop burns for a few hundredths of a second: it is shown three times slower,
long enough to be seen.

**Limit:** these constants are orders of magnitude chosen by eye, not measurements.

## The wheels of a host

So that a video game can use it, Revforge has a second path: the game's physics engine keeps the body (a rigid body, with its collisions), and Revforge takes everything that turns and touches the road. Four separate wheels, their brakes, their differentials, and the tyre of "The tyre, slip control and the start", wheel by wheel; the engine, clutch and gearbox are the internal model's, with their own way of choosing gears and of clutching ("The gearbox on the wheels of a host"). This is step 2; step 3 (combined-slip tyre, suspension, steering) follows the study `docs/vehicule.md` on the `etude/dynamique` branch, whose § 1 set the contract below. Code: `core/src/driving_wheels.cpp` (the path inside `DrivingModel`), `core/src/driveline.cpp` (wheels and differentials), `core/src/line_host.cpp` (a demonstration host); tests: `tests/roues_test.cpp`.

**The internal path does not move.** What it shares with the new one (the clutch, the twist of the drive shafts, the cones, stalling: `clutchStep`, `shaftTorque`, `freeShafts`, `guardStall`; the step and the pedals: `driving_steps.hpp`) was extracted without changing a single operation: every fingerprint stays the same, and so does `check_wasm.mjs`. What only serves a host's wheels sits behind `wheels_`, false in the internal model.

### The contract

Once: `attachWheels(WheelLink::Tyre)` (Revforge's tyre) or `attachWheels(WheelLink::Torque)` (the host's own tyres). From then on only `stepWheels` advances the model. The differentials come from the car (`drivelineSpecOf`), or from `setDriveline`.

At each host step, **before its own physics step** (Unity's `FixedUpdate`, Godot's `_integrate_forces`): it applies the returned forces within that same step; applied at the next step, they would arrive one step late.

| Input | Unit | Note |
|---|---|---|
| `dt` | s | the host's step, 1/60 to 1/240 s in practice |
| `HostBody::massKg` | kg | its body's mass, which the copy sets against the tyres; 0: no copy |
| `HostBody::speedMs` | m/s | its speed along the car, positive forwards |
| `HostBody::gravityMs2` | m/s² | gravity along the car (−g·sin θ uphill): the copy needs it, the host applies it alone |
| per wheel `loadN` | N | the normal load (load transfer included: the host knows it) |
| per wheel `contactMs` | m/s | the speed of the contact point along the wheel's longitudinal axis |
| per wheel `surfaceGrip` | — | the surface's grip, as a share of dry (1: `kTyreGrip` at the peak) |
| per wheel `lateralMs` | m/s | reserved for step 3, read nowhere |
| `WheelControls` | — | accelerator, brake, handbrake, ignition; the lever through `setSelector`, a manual's gears through `requestShift`, the clutch through `setClutchPedal` |
| `Torque`: `reactionNm`, `reactionNmPerRad`, `reactionMaxNm` | Nm, N·m·s/rad, Nm | the torque the ground opposes to the wheel, its slope against wheel speed, its bound μ·N·r; the last two optional |

| Output | Unit | Note |
|---|---|---|
| `BodyOutput::forceN` | N | the mean force of the four tyres on the body, gravity excluded: the impulse applied to the copy, divided by the step |
| `BodyOutput::speedMs` | m/s | the copy's speed at the end of the step: the host sees whether it has drifted from it |
| per wheel `forceN`, `driveNm`, `brakeNm` | N, Nm | averaged the same way: tyre force on the body, driveline torque, brake torque |
| per wheel `omega`, `slipRatio` | rad/s, — | at the last substep |
| the rest | | what `DrivingModel` already returns: rpm, gear, load, turbo, gearbox, consumption, and everything the sound reads |

Signs: a speed is positive moving forwards; a reaction or brake torque is positive when it holds back forward motion. The wheels: front left, front right, rear left, rear right.

**The fixed step stays exact.** Revforge advances in substeps of 1 ms, never of another length: at 60 Hz it makes 16, then 17, and keeps the remainder (`pending_`), like the internal model. Dividing the impulse of the substeps done by the step would make the returned force beat by ±6 % from one step to the next (6.3 % measured on the electric car at half pedal, at 60 Hz); Revforge therefore extends the last force over the remainder it has not yet computed, and removes at the next step what it extended. The steps join up: the sum of the returned impulses is that of the substeps, to the last millisecond, and the force no longer beats (0.17 %). Counter-test: without this part, the test "the returned force does not beat" fails at 6.3 %.

**The copy of the body.** A stiff tyre force against a body frozen for the whole host step makes the speed beat at low speed, then diverge (the study computes it: longitudinally, with the wheel locked or held by the engine, below 1 m/s the tyre answers the body's speed at K/N·g ≈ 213 s⁻¹; integrated explicitly it needs a step under 9 ms). Revforge therefore integrates a copy of the body, longitudinally, at every substep: it starts from the speed the host gives, and gains only what the four tyres and gravity give it. The contacts move with it. At the next step it is reset to the host. Measured at a 1/60 s host step, the city car braked at 0.6 to a stop then held: with the copy, the speed comes down without rebound (a single change of direction, as it stops), and the body stops (10⁻²³⁸ m/s); without it, the speed changes direction 255 times in 5 s, and the body still beats at 0.09 m/s. The standing start is the same with or without: four changes of direction of the acceleration in 2 s, which the internal model has too (driveline shunt).

**What is held during the substeps, and what it costs.**
- The load, the grip, the lateral speed, and for the copy its mass and gravity, are held over the step. Load transfer is therefore one step late (the host computes it from its acceleration at the previous step): on a start, of the order of 0.01 s, with no measurable effect on the 0-100.
- The copy ignores what the host adds during its step (air, a crash into a wall): it is wrong for one step, then resets. The city car's road load at 100 km/h (about 450 N) moves the copy's speed by only 7 mm/s over a 1/60 s step.
- Gravity must be given: on a 20 % slope, brakes held, a copy that ignores it believes the body still at every step, and the body slides down at 3.3 cm/s; with it, at 0.91 cm/s. That remainder is not the contract: the Pacejka tyre only holds through slip, with no stiffness of its own at rest, and the car slides at the speed where it balances the slope, κ·1 m/s, exactly (test). The tyre's deflection (the study, § 2) will hold it at step 3.
- **The host's tyres** (`Torque`): its reaction is computed at the start of its step, at the wheel speed Revforge returned. Revforge linearises it around that point with the slope it gives, bounds it at `reactionMaxNm`, and makes it follow the copy of the body assuming it depends on the slip ωr − v (its slope against contact speed is then −slope/r; assumed). With slope and bound, the city car's 0-100 is within 0.03 % of Revforge's tyre at 120 and 240 Hz, 0.37 % at 60 Hz (the car, which spins longer in first, changes gear slightly later there); without the slope, the reaction stays frozen for the whole step, and the wheel changes direction 227 times in 300 steps of 1/60 s (20 with it).

**Reverse and negative speeds.** The internal model never reverses: its logic reads the speed in the direction of the gear. The new path keeps the wheels and the body with their sign, and brings what it gives the internal logic back to the direction of the engaged gear (`travelSign`, −1 in reverse): `speedKmh`, `rpmInGear`, the robot and the shift logic read a speed that is never negative; the signed speed is `carSpeedMs`. The lever (`setSelector`) of an automatic or an electric car chooses the direction: the robot only engages a gear in the direction the car is moving, or under 0.7 m/s; a gear against the lever comes out at once; in reverse it does as in forward, and takes the gear out almost stopped, foot off. A manual engages reverse with `requestShift(-1)`, and its forward gears wait, likewise, until the car no longer rolls back. A host can lift that refusal (`setCounterEngage`, the speed up to which a gear is forced against the motion; by default nothing changes): the forward gear then engages without a cone, the dogs grind, since no synchroniser stops a shaft to spin it the other way, and the clutch slips around a launch speed until the wheels turn the other way. A real gearbox would lose teeth; here it does not wear. Slip is counted with each contact's sign, below the 1 m/s reference speed (`kTyreLowSpeedMs`) as above it. The input shaft can turn backwards (the car rolls back in a forward gear, clutch open); the combustion engine cannot: the clutch slips. An electric car turns in the chosen direction; if the wheels drove its motor backwards, the motor stays at rest and holds them (a limit of the model, not a modelled hill hold).

Two things do not exist in the internal model, whose brakes act on the body and whose wheels never lock. **The robot declutches when the brakes hold the driven wheels** below 80 % of idle, like an automated gearbox that feels the engine drop; without it, the city car braked in reverse stalled. It also opens at once (40 ms) when a collision stops the wheels without the brakes (a wall, another car): if it sees the engine lose more than 3000 rpm per second and drop under 80 % of idle within the next tenth of a second (assumed); without it, 37 walls out of 276 stalled the engine, which did not start again (`tests/boite_roues_test.cpp`: 23 cars, three speeds, two modes, foot down or on the brake). **Slip control reads the driven wheel that slips the most**, each against its own contact (`κ_target·max(|v|, 1 m/s)`), and its gains are placed on the sum of the driven wheels' inertias (`slipPlantGain`), the same as the internal model's. It only holds the engine back: it does not brake a single wheel. The rear-wheel drive with a rear wheel on ice, open differential: without slip control the wheel spins at κ = 52 on average; with the sport setting, 0.52 (up to 2.5 in the jolts).

The sound receives the body's speed, whatever its direction, and the largest slip of the four wheels (`roadSpeedMs`, `roadSlipMs`); the gearbox its state as usual (`gearboxDrive`, shafts in the direction of the gear).

### Wheels and brakes

| | Value | Source |
|---|---|---|
| Inertia of a driven wheel | 0.8 kg·m² | the internal model: 1.6 kg·m² for "two wheels and the axle", shared |
| Inertia of a free wheel | 0.774 kg·m² | steel rim and 195/60R15 tyre (Ubysz, "Problems of rotational mass in passenger vehicles", *Transport Problems* 5(1), 2010, table 3), for every rim (assumed) |
| Brakes, pedal to the floor | 1.5 times what the tyres hold on dry, μ·m·g·r | assumed: a driver who stamps on the pedal locks his wheels; no ABS |
| Front share | weight share at the front + μ·h/L | the one that locks both axles together at the dry peak: below it the front locks first, as UN Regulation No. 13-H requires (annex 5: the rear axle's adhesion utilisation curve does not lie above the front's, from 0.15 to 0.8 g) |
| Handbrake | 1.5 times what a rear tyre holds under its static load | assumed; far beyond the 20 % slope the same regulation asks it to hold |

Free wheels have their inertia, which the internal model does not count: two wheels of 0.774 kg·m² weigh 2·I/r² on the body, 1.75 % of the city car, whose 0-100 loses 1.50 %. The comparison with the internal model (below) therefore removes their inertia, and takes a locked centre differential for an all-wheel drive: it is the internal model's only wheel.

**Integration.** Each wheel is integrated implicitly against the slope of its tyre, like the internal model's single wheel: (I + dt·dR/dω)·Δω = dt·(τ − R − brake). A brake, clutch plates or a bounded reaction are frictions: each has a regime (the brake holds the wheel or it turns; the plates stick or slip; the reaction is linear or at its bound). The regimes the state suggests are assumed, the whole step is solved (`Driveline::solve`), checked, and started again at most twelve times. As long as no regime changes, everything is linear: each differential has a response ω = a + b·T, which the next one composes. The engine connects through a torque T = E − K·ω: K is zero for the drive shafts, which push with a known torque; K > 0 for an electric motor or a locked-up converter, connected without slip. Nothing in it allocates.

Counter-test: without the implicit term, the slipping rear wheel of the rear-wheel drive changes direction 1233 times in 6000 substeps (35 with it, 37 since the TNO tyre), and the comparison with the internal model fails on all six presets (the all-wheel drive does not even reach 100 km/h).

### The differentials

Two outputs, the first being the left of an axle or the front for the centre. The planet gears share the input torque T according to `firstShare` (½ for an axle, the split for the centre); the coupling moves Δ more towards the slower output, bounded or not:

| Kind | The coupling | Default | Source |
|---|---|---|---|
| Open | Δ = 0 | | |
| Locked | both outputs at the same speed, Δ unbounded | | |
| Plate (`clutch`) | Δ ≤ preload + S·\|T\|/2, S the ramps' locking value on drive or coast | preload 50 Nm, S = 25 % both ways | 25 % locking: BMW E30 ("Limited-slip differential 25% locking value", workshop documentation) and "up to 25 per cent" on the 2000 M3 (BMW press release); 25 to 40 % for most (Wünsche, *auto motor und sport*, 2019). Breakaway: 50 to 75 Nm on the E34, one side gear held, the other turned (BMW). Same ramps both ways: assumed |
| Torsen | (τ₁/s)/(τ₂/(1 − s)) ≤ R: Δ ≤ (R − 1)·s(1 − s)·\|T\|/(1 − s + R·s) towards the first | R = 3 | type 1: 2.8 to 4; type 2: 2 to 2.5 (Torsen, FAQ). As a 50:50 centre, R = 3 sends up to 75 % to one axle, like the Torsen of the 1986 Audi 80 quattro (audi-technology-portal). Audi's crown-gear centre, 40:60 and "up to 70 percent to the front, 85 to the rear", comes back with R = 3.5: 70 and 84 % (test) |
| Viscous | Δ = c·(ω₂ − ω₁), implicit | c = 31.8 N·m·s/rad | 250 Nm at 75 rpm of slip, a centre coupling (Ford patent US 7,653,471 B2); the same for an axle (assumed). The "hump" effect (Peschke, SAE 860386), where hot oil welds the coupling, is not modelled |

The centre sits at the gearbox output: brought to the wheels, its preload is multiplied by the final drive, its viscous coefficient by the square of the final drive (`drivelineSpecOf`). Its default split, 50:50, is assumed; published: Subaru with a manual gearbox 50:50 (viscous), its DCCD 41:59, the Lancer Evolution 50:50 (ACD), Audi 50:50 then 40:60, the Porsche 964 Carrera 4 31:69. A clutch-coupled drive (Haldex) is described as a centre that sends everything to the front (`--center-split 1`) plus a coupling. **By default every differential is open**: no preset declares one, and the internal model reads none. An open centre limits a powerful all-wheel drive's start to what the lighter axle holds: the W16, 5.87 s instead of 4.36 with a Torsen centre (`--scenario host`).

What the tests measure, the city car in first gear, pedal at 60 %, the front left wheel on ice (μ ≈ 0.1 at the peak against 0.8 to 0.9 on dry asphalt: Wong, *Theory of Ground Vehicles*, table 1.2):

| Differential | Torques left / right | Forces left / right |
|---|---|---|
| Open | 80 / 80 Nm (the left spins, κ = 21) | 275 / 278 N (1602 N per wheel on dry) |
| Plate | 73 / 255 Nm (Δ = 57 Nm, at its bound) | 269 / 889 N |
| Torsen | 74 / 232 Nm, ratio 3.12 | |
| Viscous | Δ = 267 Nm for 8.4 rad/s of difference | |
| Locked | zero speed difference | 257 / 2138 N |

`hot_hatch_turbo`, the front on ice: the rear pushes with 917 N with an open centre, 3247 N viscous, 3526 N locked.

### The gearbox on the wheels of a host

The internal model's gearbox was tuned on a driver who follows a journey: he never holds 25 km/h, and his car has one wheel. On the wheels of a host and the vehicle brick (`wheels_`), a player does, and the automatic changed gear 8 to 10 times in 12 s, from 20 to 25 km/h, on a light foot; at each return to first, a rear-wheel drive spun up to 5 m/s, and its tyres squealed. The internal model keeps its logic; what follows only runs behind `wheels_` (`ShiftView::hostWheels` in `decideShift`), except the spin rule, which it now has too. Code: `core/src/shift_logic.cpp`, `core/src/driving_wheels.cpp`; tests: `tests/boite_roues_test.cpp`.

**The cause.** In normal mode, on a light foot, one shifts up at max(2.6 idle, 0.38 N_max) and down below max(1.7 idle, 0.23 N_max): 1.53 to 1.65 apart, when first and second are 1.7 to 2.3 apart. On 19 presets out of 23, the 1→2 upshift therefore lands below second's floor, which shifts back down. Three defects added to it: the floor read the engine's speed, which the driveline's surge sweeps by 200 rpm after a shift; the downshift waited for nothing; and it opened the throttle to three quarters as long as the engine was below its target, while the cone took 0.2 s to synchronise: on `inline_six`, 3930 rpm for the 3400 asked, which the clutch, closed to 30 % of its capacity in 15 ms, passed to the wheels. The downshift fell back, the foot lifted, the upshift returned.

**Shifting up if the next gear holds.** The mode's upshift point and its floor, U(g, d) and P, become, for the step s between these two gears and h = 1 + (s − 1)/3:

- the upshift: max(U(g, d), P_eco·h·s) (`heldUpshift`);
- the floor of the gear above: min(P, upshift/(s·h)) (`heldFloor`), never below Eco's, max(1.2 idle, 0.14 N_max).

One therefore only shifts down if, once down, the same foot would not shift back up: the hysteresis is h in speed, 24 % from first to second, 8 % on the last gears, in every mode and at every demand (test, on the 23 engines). The next gear must also pull 1.25 to 2.6 times (depending on the mode) what the road opposes, which the gearbox reads on its wheels: the driven wheels' force minus m·a, smoothed over 1 s, brakes released; a slope or a tight corner are in it. The upshift's speed is the car's; the floor's and the kick-down's, the larger of the wheels' and the car's, without which wheels locked under braking called for first at 94 km/h. The foot that is read is the driver's, not the throttle that shifts lift.

**No upshift while the wheels spin** (in the internal model too): beyond the tyre's peak (κ = 0.122) on one driven wheel, one waits. The limiter bounds their speed, the car catches up with them, and the upshift comes then: on a road at 0.35 of the dry one, flat out, the rear-wheel drive spins for 19 s, and no upshift starts at κ > 0.122. A downshift is only refused if all of them spin.

**Matching, then biting.** A downshift, or a gear engaged while rolling, aims at the speed the wheels will impose (bounded to ±15 % of the car's): wanted torque J·Δω/0.1 s, in phase lead on the manifold, whose pedal is the inverse of `updateEngine`. The clutch only waits for it, within 100 rpm, 0.6 s at most. It then only passes the larger of what the foot asks and what brings the engine back, T + J·Δω/τ (τ from 0.3 s foot lifted to 0.1 s flat out); at 150 rpm, it clamps. Flat out, it is the original law. The oncoming clutch of a dual clutch starts from what it may pass, instead of being closed beforehand: it emptied the flywheel into the wheels in one millisecond (up to 583 Nm). A converter opens its lock-up for the shift, its internal clutch passes no more than that, and the lock-up closes by slipping; at once, it was 2 to 4 m/s of slip in one substep. Lock-up and robot open when the brakes hold the wheels back.

**The foot.** The kick-down goes down in a row (0.4 s between two gears, instead of 2.5 s), if the gear below is of use, h² under its upshift point; in normal, only below 0.42 N_max, as in the internal model. It keeps its gear for 4 s after the foot has come back under half, and a pedal being pressed (more than 4 % in 40 ms) does not shift up for 0.3 s: a keyboard player went through every light demand, shifted up, then back down. A car placed while rolling takes the gear its speed holds. In reverse, the robot clamps as it does forward, to the torque the engine announces; and the brick's brake-based slip control reads the direction of travel: in reverse, it held the stopped wheel, and the city car did not back up below 30 % pedal.

Six cars (`city_14`, `four_cyl_sport`, `inline_six`, `flat_six`, `diesel_four`, `retro_coupe`) on the brick, twelve speeds from 10 to 130 km/h held 12 s by a calm foot, in a 0.35 g corner and in a straight line:

| Mode, the preset's gearbox | Shifts before (most in one test) | after | Back-and-forths | Slip below 60 km/h (van at 20 left out) |
|---|---|---|---|---|
| Normal, corner | 61 (9) | 3 (1) | 42 → 0 | 4.98 → 0.16 m/s |
| Normal, straight | 59 (9) | 0 | 40 → 0 | 1.83 → 0.08 |
| Eco, corner; straight | 15; 14 | 1; 1 | 0 | 0.16 → 0.42; 0.07 → 0.06 |
| Sport, corner; straight | 49; 47 (2) | 5; 5 (1) | 0 | 0.17 → 0.59; 0.14 → 0.53 |
| Track, corner; straight | 97; 97 (3) | 4; 3 (1) | 0 | 0.93 → 0.24; 0.87 → 0.18 |
| Normal, all as dual clutch, corner | 52 (9) | 1 | 35 → 0 | 6.67 → 0.15 |
| Normal, all as converter, corner | 60 (7) | 3 (1) | 20 → 0 | 4.41 → 0.15 |

| Test, the preset's gearbox; dual clutch; converter | Driven wheels' slip, before | after |
|---|---|---|
| Acceleration at 15, 30 and 50 % pedal, normal | 2.6; 5.3; 5.4 m/s (49, 59 and 6 back-and-forths) | 1.4; 1.4; 0.7 (none) |
| Braking at 0.4 g from 130 km/h to a stop, normal | 1.6; 3.4; 3.0 | 0.6; 0.6; 0.6 |
| same, track | 6.8; 7.3; 6.4 | 0.9; 0.9; 0.8 |
| Kick-down at 40, 80 and 110 km/h, track | 7.5; 7.5; 10.4 | 2.4; 3.2; 2.2 |

Under braking, the gap between the engine and the wheels at the bite goes from 615 rpm (normal) and 1643 (track) to 82 and 139. On a keyboard, pedal floored or released, 35 and 50 km/h in normal: 5 or 6 shifts in 18 s, 1 to 4 now.

**The 0-100** of the cars that spin without slip control was the only one to depart from the internal model's, which shifted up while they spun and bogged down in second (`city_14` −4.9 %, `inline_six` −21 %, `flat_six` −6.9 %): it took the rule, and the gap went with it. `city_14` 13.71 s (+0.02 %), `inline_six` 7.20 s (0.01 %), the W16 with a Torsen centre 4.15 s for 4.15; `flat_six`, 5.90 s, keeps 1.1 %: its dual clutch, above. The others stay within 0.05 %. The same driver, gears by hand at the same speed on both sides, is at 0.04 %, 0.9 % and 0.02 % (test). On the brick (TMeasy, load transfer), `city_14`, `inline_six` and `retro_coupe` do not move (13.98, 6.09 and 9.62 s), `four_cyl_sport` and `diesel_four` gain 0.02 and 0.05 s, `flat_six` loses 0.08 (4.79 s): its dual clutch no longer empties the flywheel into the wheels.

Assumed: the hysteresis at a third of the step, the times of matching, biting, locking up and of the foot. Remaining: in normal, two upshifts are 2.5 s apart, even if it means touching the limiter, as in the internal model (the W12 would gain 3.8 %); foot lifted, normal does not shift up; a sequential still shifts up at once, clutch closed; a turbo diesel with a converter, which no preset has, stalls at 30 % pedal; the logic does not know it is in a corner (`setCornerRadius`), except by what the wheels oppose to it.

### Validation

The test host (`LineHost`) does a game's job: a one-dimensional body, its mass, the internal model's road load (`roadLoadN`), the load transfer the internal model derives from acceleration (`cgHeightM`, `wheelbaseM`), on the flat and in a straight line. Foot to the floor from idle, same wheels as the internal model (free wheels without inertia, locked centre):

| Preset | Internal: 0-100, top speed | Host at 1/60 s | 1/120 s | 1/240 s |
|---|---|---|---|---|
| `city_14` (front drive, synchros, spinning) | 13.708 s, 175.9 km/h | +0.02 %, −0.01 % | +0.02 %, −0.00 % | +0.02 %, −0.00 % |
| `inline_six` (rear drive without slip control, spinning) | 7.199 s, 283.2 km/h | +0.01 %, −0.01 % | +0.01 %, −0.00 % | −0.01 %, −0.00 % |
| `hot_hatch_turbo` (all-wheel drive) | 6.839 s, 265.5 km/h | −0.00 %, −0.01 % | −0.00 %, −0.00 % | +0.00 %, −0.00 % |
| `electric` | 7.747 s, 257.2 km/h | +0.01 %, −0.01 % | +0.01 %, −0.00 % | +0.01 %, −0.00 % |
| `w12_continental` (all-wheel drive, converter) | 5.436 s, 322.8 km/h | −0.04 %, −0.01 % | −0.05 %, −0.01 % | −0.05 %, −0.01 % |
| `flat_six` (rear drive, dual clutch, spinning) | 5.966 s, 298.9 km/h | −0.75 %, −0.01 % | −1.10 %, −0.00 % | −1.05 %, −0.00 % |

The tests' threshold is 1 %, except for `flat_six`'s 0-100 (1.5 %): its dual clutch, on a host's wheels, starts from what it can pass (above). The same driver, gears by hand, is within 0.9 %, that of the rear-wheel drive, whose wheels pass the tyre's peak. The other tests: each wheel without oscillation (above); the host's tyres; the five differentials and the centre; reverse, stop and forward for the city car, the W12 with its converter, the dual-clutch six and the electric car (−4.2 to −12.8 m/s in 4 s at 30 % pedal, stopped, then 4.1 to 12.5 m/s), and for a manual; braking pedal to the floor from 100 km/h (all four wheels locked, κ = −1, 7.49 m/s² for the 7.29 the sliding tyre gives; then stopped, without stalling), the same at 0.4 without locking; the handbrake, which locks the rear at 50 km/h; slip control; the force that does not beat; the copy of the body on a standing start and braking to a stop, at 1/60 s; the 20 % slope; nothing allocates during a step.

`--scenario host` drives this path: `revforge-render --preset hot_hatch_turbo --scenario host --center-diff locked` writes "Host 0-100 km/h: 6.827 s (host step 1/60 s); internal model: 6.829 s", and renders the sound, which follows as usual (`--host-hz` changes the host's step). Against the internal model's start (`--scenario launch`), the city car's 12 s render has the same level within 0.01 dB and the same octave spectrum within 0.2 dB. Two fingerprints hold it (`host_city`, `host_w16_torsen`), and `host_zero_to_100` the 0-100; `tools/check_library.mjs` replays them in WebAssembly (the command line under WASI), to the bit, and the C interface exposes the path (`revforge_car_set_wheels`, docs/integration.md). Everything goes through `revforge::portable` except `sqrt`: the tyre through tyre.cpp, and the rest is only sums, products and divisions.

### What is assumed, and what is missing

- Assumed: a free wheel's inertia for every rim, the brakes' authority (1.5), the handbrake, the centre's 50:50 split, the symmetric ramps and the preload of the plate differential, the axle viscous coupling equal to the centre one, the slope of the host's tyre reaction against contact speed.
- No ABS, no brake-based slip control, no actively controlled locking (DCCD, ACD): their fixed settings only. The viscous "hump", wear and heating of the plates are missing.
- The copy of the body is longitudinal only: lateral speed is reserved, and nothing drifts or yaws. Step 3's vehicle brick makes it a six-degree-of-freedom body, with the combined-slip tyre and its deflection, which holds the car still on a slope ("Vehicle dynamics").
- An electric car in forward does not roll back: its motor stays at rest. The site does not expose this path, nor the differentials; the library (`revforge.h`, its WebAssembly and its npm package) exposes the path, and the differentials through a car's JSON file.
- Listening remains to be done: the squeal now follows the wheel that slips the most, and a wheel locked under braking (`--preset city_14 --scenario host --seconds 16 --host-brake 12`).

## The sounds of the chassis

What the wheels do, not the engine: the rolling of the tyres, their rubbing and their squeal when they slide, the impacts of a kerb or of rumble strips, gravel, grass, a suspension that bottoms out. They come from the state of each wheel, which the vehicle brick gives (`docs/vehicule.md`, § 8 for what follows); a test bench writes these states by hand to isolate them. Code: `core/include/revforge/chassis_drive.hpp` (the input), `core/src/tyre_sound.cpp` (`TyreSound`, one tyre), `core/src/chassis_sound.cpp` (`ChassisSound`, the four and the rest), `core/src/chassis_bench.cpp` (the bench); tests: `tests/tyre_sound_test.cpp`, `tests/chassis_sound_test.cpp`.

**Nothing changes without them.** Until `EngineSound::setChassis` is called, nothing of it runs. A car at rest on asphalt, wheels given, sounds bit for bit as without them (a test checks it). With the wheels, the road only makes the wind: each wheel rolls, rubs and squeals for itself.

### The input

Per wheel, at every physics step (`ChassisWheel`, in the order of `driveline.hpp`):

| Quantity | Unit | What the sound does with it |
|---|---|---|
| `at` | m, car frame | where the wheel's source is (`Source::WheelFrontLeft`…), 10 cm above the contact; it follows only beyond 2 cm |
| `loadN` | N | rolling, rubbing, squeal (a wheel in the air is silent), the contact patch, the strength of impacts |
| `slipLongMs`, `slipLatMs` | m/s | the sliding speed in the contact patch, and its direction: rubbing, squeal, heating, gravel scraping |
| `rollMs`, `radiusM` | m/s, m | what the tread travels: rolling, what the blocks take away as they leave the patch, gravel thrown, grass, what comes back every turn |
| `saturation` | – | the combined slip over that of the grip peak (TMeasy, s/s_M): the share of the contact patch that slides. Negative, it is unknown, and the sound estimates it |
| `ground` | `Ground` | asphalt, rumble strips, kerb, grass, gravel, gravel trap, smooth floor (painted or polished concrete of a car park) |
| `reliefM` | m | where the contact is along the relief, advancing as the wheel rolls |
| `bumpStopN` | N | the bump stop bottoming out |
| `damperN` | N | the force of the damper and of dry friction on the body, averaged over the step: what a bump sends in (off relief) |
| `damperNsPerM` | N·s/m | the damper at the speed it works at, for the wheel the sound makes follow the relief |
| `unsprungKg`, `tyreNPerM`, `springNPerM` | kg, N/m | the wheel the sound makes follow the relief, and the length of the contact patch (defaults: the compact of § 3 of the study) |
| `treadMm` | mm | the tread rubber thickness: the pitch of the squeal |

and the car's speed (`ChassisDrive::speedMs`, for display: the sound reads that of each wheel). The relief belongs to the ground (`reliefOf`): one table, for the physics that moves the wheel and for the sound. `restingChassis` places the wheels of a car at rest.

**Cadence.** States arrive every millisecond or at the host's step; everything is synthesized at the audio rate and smoothed by 32-sample ramps. The speed along the relief is measured between two marks separated by rendered sound: several received at once, when a block of sound lasts longer than a physics step, count as one. The tracked position catches up with the last mark in 20 ms, without jumps. `SoundDrive` carries them (`hasChassis`, applied after everything else); `blendSoundDrive` blends continuous quantities, the position on the relief included, and switches the ground: nothing accumulates, impacts being born of the position or of a draw.

**Sources.** Four more, one per wheel, after the road: the first six keep their index (`rf_source_*`, `REVFORGE_SOURCE_*`). Like the road, the body does not mask them, and they enter the cabin through the floor and the wheel arches (the road group of `CabinPath`). What the body shakes enters directly at the head (`CabinPath::process`, `chassis`), like the engine mounts. Each sound draws from its own generator, one per sound and per wheel: a squealing wheel changes nothing for the others, and nothing shifts the engine's draws. The four extra delay lines take 256 KB at 48 kHz; the site's module still fits in its 4 MB (`check_wasm.mjs`).

### The noise of the tyres

A first version had a squeal with a threshold in sliding speed, then a plateau, and a rolling noise of fixed spectrum. Its measures were close to the recordings, and listening rejected it: "the tyres make the same noise all the time and squeal at the slightest turn". What caused it, measured: the threshold, constant above 60 km/h (1.75 m/s), fell to 55 to 63 % of the limit at 130 km/h (table below); past it, the level reached its plateau (3.5 Pa) within 0.5 m/s and never moved again, whatever happened; the four wheels had the same pitch; below it, almost nothing announced the squeal; rolling had the same spectrum at every speed (500 Hz, 2 kHz and 4 kHz at −2, −5 and −13 dB of 1 kHz at 50 km/h, −3, −4 and −11 at 130) and its level only moved by its own chance (0.3 to 0.5 dB, 1 kHz octave, 125 ms), when recordings at a held speed move by 0.6 to 1.0 dB and a trip by 2 to 4. Each tyre now has its whole range (`TyreSound`), from its causes.

**Rolling.** The octave spectrum of CNOSSOS (A_R and B_R of the amended directive 2015/996, via RIVM 2019-0023, category 1, from 125 Hz to 4 kHz), where each octave has its own slope: 25.7·lg(v) at 500 Hz, 37.2 at 2 kHz, 39 at 4 kHz. So the timbre moves with speed (+4 dB between 2 kHz and 500 Hz from 30 to 130 km/h). The four wheels give the previous law, 72 + 34·lg(v/70) dB(A) at 7.5 m, within 1.3 dB from 30 to 110 km/h. Load: +1.1 dB per doubling (0.7 to 1.5, Taryma quoted by Sandberg and Ejsmont). Ground: +2.5 dB on a concrete kerb (CNOSSOS, brushed concrete), −3 dB on a smooth floor (assumed), −6 dB and no highs on grass (assumed). The rate of the tread blocks, v/29 mm, makes a band that follows the speed, 9 dB below the 1 kHz octave (assumed). The road changes along the metres, over 1.8 m for each wheel and 14 m for the four, the rear after the front (lengths assumed): the level of a wheel moves by 1 dB. Through the hub, the body makes the structure-borne road noise heard (85, 218 and 320 Hz: the carcass, the air in the tyre, the belt), fitted to ten cabin recordings at a held speed (table).

| Cabin, against the 1 kHz octave (dB) | 63 | 125 | 250 | 500 | 2 k | 4 k |
|---|---:|---:|---:|---:|---:|---:|
| Ten recordings, 50 to 130 km/h | +2 to +27 | +9 to +20 | +8 to +22 | +1 to +12 | −3 to −16 | −15 to −26 |
| Synthesis, electric car, 50 to 130 km/h | +17 to +18 | +18 to +20 | +10 to +15 | +2 to +8 | −3 to −4 | −12 to −13 |
| Before | +4 to +6 | +8 | +6 to +8 | +4 | −4 to −5 | −15 to −17 |

The cabin of a city car at a held speed gives 55 dB(A) at 50 km/h, 63 at 90, 69 at 130 (52, 61 and 67 before). At 63 and 125 Hz it sits at the upper edge of the recordings: that is CNOSSOS's airborne noise through the walls; above 2 kHz it stays a little bright.

**Rubbing.** The blocks that slide at the rear of the contact patch make a broad noise that rises with slip, well before any squeal: 0.28 Pa at 1 m at 1 m/s of sliding, nearly proportional to it, and to the square root of the load; its band follows v/λ, the texture that goes by (λ = 1.6 mm, assumed), from 750 Hz to 2.4 kHz. Fitted to a pass-by at 30 km/h under 3500 N of traction (Stalter and Gauterin, Inter-Noise 2014: +6 dB, "direct connection between the increasing slip zone and the emission of high-frequency noise"), and to Sakai: in the 700 Hz octave, from 0° to 4°, he measures +5 to +7 dB at 30 and 60 km/h; the synthesis gives +10 and +5. Ejsmont (1990, quoted by Li 2018) sees the noise rise from 0.5°. Under a wheel sliding at 0.25 m/s (0.2 to 0.3 g), it adds 0.1 dB to rolling at 90 km/h, 0.6 at 60, 4.8 at 30; at 0.7 m/s (0.5 to 0.6 g), 0.8, 3.0 and 11.5 dB.

**The cause of the squeal.** The self-excited vibration of sliding tread blocks, born of the falling branch of friction (Senda et al., 1984). It only grows if the slope of friction gives it more than it loses; and a block only vibrates during the sliding zone, then leaves the patch with its vibration. The growth rate (`growthPerS`, 1/s):

> σ = K·w·(1 − e^(−(v_g − v_m)/w)) − v_r / (q·L) − c

with v_g the sliding speed, v_m that of the friction peak (below it, the slope damps), K the slope as a growth rate, w the speed over which it flattens, v_r the rolling speed, q the share of the patch that slides (brush tyre: the slip over that of the peak, at most 1), L = 2·√(r·Δz) the patch length, c = 10 /s the rubber's damping. That second term was what was missing: at 130 km/h a block stays only 4 ms in the patch, a few periods; it must slide over almost all of it for the vibration to settle. A locked wheel keeps its blocks and squeals at any speed.

This law finds again, changing only the slope and the peak of each bench, the two published series of thresholds, the second of which rises with speed (Senda puts it down to heating):

| | 30 km/h | 40 | 50 | 60 |
|---|---:|---:|---:|---:|
| Senda (lined drum; K = 270, v_m = 0.43), m/s | 1.1 | 1.35 | 1.6 | 1.75 |
| The law | 1.09 | 1.30 | 1.51 | 1.72 |
| Sakai (abrasive cloth; K = 760, v_m = 0.62), m/s | 0.78 | 0.91 | 0.99 | 1.05 |
| The law | 0.77 | 0.85 | 0.97 | 1.11 |

The q of these benches is computed from their F_y/F_z against an assumed peak; Sakai also writes that the squeal comes at a smaller share of grip when speed or load rise, as the law does. **On asphalt**, K = 160 and v_m = 0.65, smaller than on these cloths (assumed): macrotexture replaces adhesion by hysteresis, whose friction depends less on speed. They are fitted to what Senda observes for real: a car only squeals "when all four tires begin to skid". **A smooth floor** leaves only adhesion, whose peak is at a few centimetres per second (Grosch, Savkoor: 1 to 1000 mm/s depending on the rubber): v_m = 0.10 m/s, K = 1500 (assumed), it squeals at car-park pace. A kerb is painted concrete, in between (assumed). Grass and gravel do not squeal.

**Where the squeal is born** (steering wound on slowly, speed held, reference chassis, stability control off; `revforge-scenes limite-…`): as a share of the greatest lateral acceleration.

| | 30 km/h | 60 km/h | 90 km/h | 130 km/h |
|---|---:|---:|---:|---:|
| City car, before → after | 80 → 86 % | 83 → 89 % | 75 → 94 % | 61 % → none |
| Turbo hot hatch | 89 → 95 % | 84 → 89 % | 72 → 91 % | 60 % → none |
| Supercar (flat six) | 87 → 98 % | 92 → 95 % | 76 → 98 % | 59 → 100 % |
| V8 | 86 → 93 % | 85 → 89 % | 66 → 86 % | 55 → 98 % |
| Diesel van | 81 → 86 % | 71 → 83 % | 64 → 90 % | 59 % → none |
| 80s coupe | 92 → 96 % | 88 → 89 % | 77 → 96 % | 63 % → none |

The squealing tyre is at 0.81 of its grip peak at least, almost always above 0.86. Below 0.5 g, from 20 to 130 km/h, on the six bodies, none squeals; nor under 0.4 g of braking.

**The amplitude** follows the normal form of a Hopf bifurcation, what Senda's averaging method gives (his equations 3 to 5): ȧ = (σ − s·|a|²)·a + noise, on the complex amplitude a of the vibration. Below the threshold only a coloured noise remains around the pitch, under the rubbing; at the threshold the vibration grows within a few hundredths of a second, and dies by itself when σ turns negative again. The level at 1 m, 3.2·v_g/(v_g + 1.7) Pa for |a| = 1, finds 1.2 Pa (Sakai, 107 dB(A) at 27 cm) to 1.7 Pa (Senda, 97 dB at 1.2 m) at 1.1 to 1.75 m/s, and keeps rising: there is no plateau any more (beyond 2 m/s, assumed). Harmonics are the powers of the vibration: 2f as |a|², 3f as |a|³, sinusoidal at the threshold (Senda, fig. 2), rich afterwards. Three groups of blocks per tyre, from shoulder to shoulder, at ±4.5 % (assumed). The phase diffuses at the rate at which blocks renew, v_r/(q·L), and at which the texture goes by under them (v_g/6 cm, assumed): the line is thin at low speed, broad and noisy at high speed.

**The pitch** is that of a block in shear: f = (1/2π)·√(E / (ρ·t²·(4.5 + 4t²/b²))), E = 5.88 MPa, ρ = 1050 kg/m³, t the rubber thickness minus 2 mm, b = 25 mm across and 60 mm along (assumed): 700 Hz for 9.7 mm, 2200 Hz for 4.4 mm, as Senda; about 950 Hz for the default 8 mm. It changes with:

- **temperature**: the friction power heats half a millimetre of rubber, over the whole tread if the wheel turns, over the contact patch alone if it is locked; its modulus loses 0.4 % per kelvin (order of magnitude). A wheel locked at 70 km/h loses 21 % in a second (a Volvo's handbrake: from 1400 to 950 Hz), a cornering wheel 3 %;
- **sliding**: when it is slow, the blocks stick during part of the cycle, which lengthens (−20 % at most, assumed);
- **direction, load** (a squeezed block is shorter) and **the wheel**: each of the four has its offset (0, +5, −13 and −9 %, assumed; recordings of a held turn show two lines, at 750 and 1050 Hz), the changing road moves them by a few per cent, and a 9 Hz noise by 2 %.

**Against recordings**: the line, frame by frame, over 32 ms windows (median and range of eighteen passages, line changes left out; the renders are those of the vehicle brick).

| | Recordings | Before | After |
|---|---:|---:|---:|
| Pitch, frame-to-frame standard deviation | 3.2 to 9 % | 1.9 to 4.0 % | 4.0 to 8.1 % |
| Level of the line, standard deviation | 2.2 to 5.1 dB | 3.9 to 4.0 dB | 2.6 to 4.0 dB |
| 2f, 3f against f | −7 to −18; −12 to −31 dB | −11 to −14; −15 to −17 dB | −11 to −13; −15 to −18 dB |
| Lines against the rest (400 Hz to 6 kHz) | −3 to +9.5 dB, median +4.8 | +9 to +10.5 dB | +1.5 to +5.3 dB |
| Pitch glide, handbrake or locked wheels | −12 to −32 % | −11 % | −21 to −29 % |

Spectrograms show what none of these lines says: broad lines that waver, are born within a twentieth of a second, glide as a U or as a bell, and a broad noise around. A cabin recording of a calm trip through two roundabouts (Freesound 808203) shows no tyre line at all.

### Kerbs and rumble strips

**Cause.** The wheel follows the relief as the contact patch sees it (a moving average over 1.5 times its length, load over inflation and width, assumed), with its unsprung mass, the tyre, the spring and the damper, integrated every sample: their force on the body goes through its modes (seven, from 31 to 250 Hz, assumed) to the head, 0.015 Pa per newton (fitted, see below; of the order of usual body transfer functions, from memory). Outside, the tyre radiates: tread blocks hitting each sharp edge (one impact per groove edge, climbing out more than dropping in), and a noisy slap following the velocity the relief imposes on a 30 mm block, in the tyre's band (500 Hz to 2.5 kHz: NCHRP 1107, nothing from the tyre below 400 Hz). The shaken body also radiates outside, as a dipole (0.001 Pa at 1 m per newton, computed). A relief fades in and out over three pitches, around its mean height: one does not enter it with a step.

**Reliefs.** Milled strips: 178 mm grooves, 13 mm deep, 305 mm pitch (NCHRP 641). Circuit kerb: **no published profile**; a 0.30 m, 13 mm wave, that of a sinusoidal strip (assumed). The slap is fitted to this wave: 1.5 Pa(A) at 1 m from a wheel at 97 km/h, i.e. 83 to 89 dB(A) at 7.6 m for one side of the car (NCHRP 1107). Grooves come out much louder, as the studies that led to sinusoidal strips say.

| Measure | Synthesis | Reference |
|---|---:|---:|
| Rate, 60 and 120 km/h | 55.6 and 111.0 Hz for 55.6 and 111.1 | v / pitch |
| Kerb at 7.5 m, 97 km/h, far side | 82.6 dB(A) (road and engine: 76) | 83 to 89 dB(A) at 7.6 m (NCHRP 1107) |
| Cabin, kerb, 97 km/h | 77.6 dB(A) (62.4 before) | 73 to 80.5 (NCHRP 1107); 74 to 85 (Asano, 9 to 15 mm, 40 to 80 km/h); 58 to 63 without strips |
| Cabin, milled strips, 97 km/h | 81 dB(A) | same |
| Harmonics in the cabin, strips, 108 km/h | 0, −30, −33, −35, −35, −43, −39… | 0, −20, −23, −25, −31, −38, −43… (motorway exit) |
| Harmonics outside | from 66 to 800 Hz within ±10 dB | flat from 200 Hz to 1 kHz, then −3 dB per harmonic |

In the cabin the fundamental dominates as in the recording, but harmonics 2 to 4 are 10 dB too low; beyond the seventh they range from −2 to +13 dB around the recording.

### Gravel

**Cause** (Kebig, 2013): the tread crushes stones and throws some under the body. The crackle: dense grains (2000 per metre travelled, 700 for the big stones of a gravel trap; assumed), of exponential strength, flat from 150 Hz to 2 kHz, following the tread speed and the scraping of a slide. Throws: 15 per second per wheel above 50 km/h, few below 30 (Kebig), log-normal strength with a 3 dB standard deviation; each one clicks, rings the underbody (3.6 kHz) and knocks a hollow panel (1 kHz, one stone in two); that panel is also a cabin wall and radiates into it without crossing anything, mostly its hollow note (the "ping" becomes a "thud", Wyerman). The gravel trap: 16 to 32 mm stones, thrown less but hitting harder (assumed).

| Measure | Synthesis | Reference |
|---|---:|---:|
| Near the tyre, 50 km/h: impacts per second | 14 | 13 to 26 (two takes, microphone near the tyre) |
| Median prominence, 9th decile | 16.1; 19.6 dB | 14.2 to 15.3; 18.3 to 20.9 dB |
| Share of the highs carried by impacts | 0.31 | 0.25 to 0.61 |
| Octaves against 1 kHz (125 Hz to 8 kHz) | −2, +1, +2, 0, −3, −10, −20 | −3/−12, −1/−8, +1/0, 0, −6/−4, −13/−11, −18/−17 |
| Outside at 7.5 m, 50 km/h, against asphalt | +3.6 dB(A) | +4 dB(A) (Leipus 2010) |
| Cabin at 60 km/h, octaves in dB(A) | 1 k: 63.5; 2 k: 56; 4 k: 52.5; 8 k: 46; 16 k: 35 | 63-66; 55-56; 51-53; 44-50; 35-44 (Kebig) |
| Cabin, impacts per second, prominence | 63; 20.6 dB | 26; 15.3 dB (Honda CR-V) |

In the cabin, impacts stand out more than in the Honda recording: the crackle passes through the walls, which strip its highs, while struck panels radiate directly.

### Grass

**No publication and no recording.** Assumed, at its simplest: the rolling of a wheel on grass loses 6 dB and its highs, a faint rubbing (0.12 Pa at 1 m at 72 km/h, 700 Hz) is added, and nothing squeals.

### Bottoming out

The bump stop force and the damper's knock over a bump go through the same body modes as the relief: a dull thump in the cabin, proportional to the force (a test checks it), faint outside. **No source**: the frequency and level of a real bottoming; no recording was found. On the bench (8 cm at 50 km/h, bump stop at 2.8 kN front and 2.1 kN rear), from 53 to 74 dB(A) in the cabin, LAF.

**The damper gives a force, not a position.** The sound used to receive the travel, take a speed from it, and multiply it by the low-speed slope. But the brick's damper is digressive (beyond 0.13 m/s its slope drops): over a 4 cm bump at 40 km/h, where the suspension reaches 2.1 m/s, the real force is 31 % of what that slope gave. And a car put back in place jumps in travel without any bump: 93 dB(A) in the cabin, for nothing. It now receives `damperN`, the force the physics applies, dry friction included, averaged over the host's step; on a relief, where the wheel is rebuilt at the audio rate, the damper is its secant at the wheel's mean speed (over 50 ms, assumed), which only differs below 35 km/h on a kerb.

### The test bench

`--scenario chassis --bench NAME [--kmh N]` (cli/render.cpp, `ChassisBench`): `turn` (a turn at 55 km/h that slides more and more, front first), `lockup` (locked wheels from 90 km/h), `kerb` (left wheels on a kerb, 60 km/h), `rumble` (milled strips, 100 km/h), `gravel_trap` (off into a gravel trap at 80 km/h), `gravel_road` (gravel road at 50 km/h), `grass` (right wheels on grass at 60 km/h), `bottoming` (an 8 cm bump at 50 km/h). Speeds, slips and load transfers follow hand-written laws; only the suspension is integrated at 1 ms, over the relief and bumps, so that travel and bump stop have a cause. The engine follows the bench's speed, which it reaches first, silently. Nine fingerprints (`golden_chassis_*`) keep their sound.

### The tyres of the one-dimensional model

The site and the command line only have one slip, that of the driven wheels. Their squeal was a noise through a band-pass at 1650 Hz, without harmonics, above 2.5 m/s: the study said it was wrong. They now go through the same synthesis, `TyreSound`, on the driven wheels (`CarAcoustics::frontDriven`, `rearDriven`), at their place, 3500 N per wheel (assumed), the share of the peak slip of `tyre.hpp` for q. Rolling and wind remain those of the road, to the bit; and below 60 % of the peak slip, or below 0.8 m/s, where asphalt does not make them squeal, nothing runs. Twenty-one fingerprints of the one-dimensional model, and the two of a host's wheels, change: those whose wheels spun beyond 2.5 m/s and already squealed, and those only (the list is in `CMakeLists.txt`). With a host's wheels (`DrivingModel::roadSlipMs`), the slip is signed: a wheel that locks does not turn.

### The listening scenes

`revforge-scenes SCENE [--preset ID] [--ground asphalt|smooth|kerb] [--listener chase|roadside|cabin] [--out …] [--csv …] [--sources …]` (`tools/tyre_scenes.cpp`): trips one can really make, driven on the vehicle brick: town, roundabouts at 30, 40 and 50 km/h, country road, motorway, steering wound on to the limit at 30, 60, 90 and 130 km/h, gentle, firm, ABS and locked braking, launches, handbrake, car park on asphalt or on a smooth floor, keyboard taps, held speeds. `--csv` writes the state of each wheel and its squeal, `--sources` the pressure at 1 m from each wheel.

### What remains assumed, and what to listen to

- Assumed, for the tyres: the slope and peak of the friction of asphalt, of a kerb and of a smooth floor (bounded by two benches and one observation), the level of the squeal beyond 2 m/s of sliding, the three groups of blocks and their offsets, the pitch of each wheel, the fall of the modulus with temperature and the layer that heats, the lengthening of the cycle at low sliding, the texture that blurs the phase; the pitch of the rolling blocks and its level, the lengths over which the road changes, the rolling on a smooth floor; the rubber stays at 8 mm on the vehicle brick, inflation pressure and wear do not exist.
- Assumed, for the rest: the silence of the squeal on grass and gravel; the envelopment by the contact patch, the 30 mm block, the body modes and their damping, the kerb profile; the grains per metre, the share of the panel in the cabin, the stones of a trap; everything about grass and bottoming.
- Fitted to published levels, not derived: the body transfer function (rumble strips), the tyre slap (NCHRP 1107), the edge impacts (harmonics of a recording), the crackle and panels (Leipus, Kebig).
- None of these measures says a sound is right. The first squeal, whose measures were good, was rejected by ear; this one has not been listened to: it risks the "organ" (too many stable lines), the "latex balloon" or the "pressure cooker" (too much noise around), gravel the "rain", the kerb the "drone", bottoming the "drum".

## Vehicle dynamics

Step 3 of Revforge in a game: the **vehicle brick**. The game's physics engine keeps the sprung body, a rigid body with its collisions; Revforge takes everything that turns and touches the road: engine, clutch, gearbox and differentials (those of "The wheels of a host"), and now the four wheels with their travel, their tyres, their suspension, their brakes and their steering. It follows the study `docs/vehicule.md`, which sets the contract (§ 1), the tyre (§ 2), the suspension (§ 3), the steering (§ 4), the brakes (§ 5), the air (§ 6), the validation (§ 7) and the reference chassis (§ 9); this section says what has been made of it, where it departs from it, and why. Code: `core/include/revforge/vehicle.hpp` (the brick), `tmeasy.hpp` (the tyre), `chassis.hpp` (the chassis per body style), `proving_ground.hpp` (grounds, test host, driver), `steering_assist.hpp` (the keyboard and stick aids); tests: `tests/vehicule_test.cpp`, `tests/conduite_test.cpp`, `tests/tmeasy_test.cpp`.

**The internal path and that of step 2 do not move.** The Pacejka tyre (`tyre.hpp`) remains the one of the internal model and of a host's wheels (`WheelLink::Tyre` and `Torque`); TMeasy only serves in the brick. All existing fingerprints, `golden_host_*` included, are identical, and so is `check_wasm.mjs`.

### The contract

Once, at set-up: `Vehicle car(powertrain)` (or with an adjusted `ChassisSpec`, and a `Memo*`). The host sets its rigid body to `sprungMassKg()` and `sprungInertia()` (diagonal, body frame); it casts its rays from `attachment(i)` (body frame), along `suspensionAxis()`, over `rayLength()`. `place(state)` sets the car down, suspensions at equilibrium, wheels rolling at its speed: a car can appear already moving.

Then, at each host step, **before** its own physics step: `car.step(VehicleInput)`, and it applies `car.output().forceN` and `torqueNm` within that same step.

| Input (`VehicleInput`) | Unit | Note |
|---|---|---|
| `dt` | s | the host's step |
| `body`: position, orientation (body → world quaternion), velocities | m, m/s, rad/s | at the sprung body's centre of gravity, world frame (z up) |
| `gravity` | m/s² | the copy applies it; the host applies it alone to its body |
| `ground[i]`: `hit`, `point`, `normal`, `velocity`, `surface`, `grip` | m, m/s | the ground plane under the wheel during the step, its velocity (platform), its surface, a grip factor from the host; `distanceM` is informative |
| `controls`: steering wheel (rad), accelerator, brake, handbrake, ignition | | the lever and the gears through `model()` |
| `wind` | m/s | optional |

| Output (`VehicleOutput`) | Unit | Note |
|---|---|---|
| `forceN`, `torqueNm` | N, N·m | averaged over the step, about the sprung centre of gravity, world frame, gravity excluded: tyres, springs, dampers, bars, bump stops, air, reaction of the engine and the wheels |
| `wheels[i]` | | the corner's force on the body and its point; wheel centre (body frame), rotation angle, steer angle, camber; κ, α, Rill's slips, slip velocities; load, tyre forces, self-aligning moment, share of grip; surface, relief, travel, bump stop; drive and brake torques, pressure, ABS |
| `end` | | the copy at the end of the step: the host sees from it whether it has diverged |
| `steeringTorqueNm` | N·m | what the road sends back to the steering wheel, assistance deducted |
| `absActive`, `tractionActive`, `stabilityActive`, `yawTarget`, `sideslip` | | what the aids are doing |

Frames: the world is the host's, z up (it converts its axes); the body frame is that of ISO 8855, x forwards, y to the left, z up. The wheels: front left, front right, rear left, rear right.

**The fixed step.** Revforge advances in substeps of 1 ms, never of another length: at 60 Hz it makes 16 or 17 and keeps the remainder. As for a host's wheels, the last force is extended over that remainder and removed at the next step: the sum of the returned impulses is that of the substeps.

**The copy of the body.** Reset to the host at the start of each step; its corners, its wheels and its tyres, however, belong to Revforge and keep their state. If a wall has hit the body, the copy is wrong for one step, then resets.

### What is integrated every millisecond

| Degrees of freedom | Number | Integration |
|---|---|---|
| Sprung body | 6 | semi-implicit Euler (velocities, then positions), orientation as a renormalised quaternion; angular velocity in the body frame, Euler's equation, explicit gyroscopic term (Baraff, SIGGRAPH 1997) |
| Travel of each corner (the unsprung mass) | 4 | semi-implicit Euler, along the body's z axis |
| Wheel rotation | 4 | implicit against the tyre's slope, with the driveline and differentials of step 2 |
| Carcass deflection, longitudinal and lateral | 8 | Rill's first order |

**The corners follow the body laterally.** Each unsprung mass slides along the body's axis; in the body's plane (its x and y), it is carried along by the body. Their inertia therefore enters the body's: a 6 × 6 system (the body and the corners, projected onto its plane), symmetric positive definite, factorised once (Cholesky) at the wheel centres at equilibrium, and solved at each substep. The force returned to the host is the one the sprung body alone receives: the mass of its rigid body is indeed the sprung mass.

**Where the forces apply (§ 1).** The tyre acts at the contact; each wheel's lateral force, redirected towards its axle's roll centre, adds a vertical force −F_y·h_cr/y to the body (and the opposite to the corner): the geometric load transfer. Likewise for the longitudinal force, through the side-view geometry of the suspension ("The suspension"). Each wheel's rotation returns −I·ω̇ about its axis to the body (the reaction of the engine and the brakes, minus what the tyre takes) and its gyroscopic term, −I·ω·(Ω × axis).

**The ground.** The plane the host found, held during its step; the wheel follows it by moving with the copy. The surface's fine relief (a kerb) is added to it every millisecond, at the wheel's position on it: the path the wheel has rolled over it, which the sound also receives.

### The tyre: TMeasy

Rill's tyre (`tmeasy.hpp`), in combined slip: a normalised generalised slip (Rill, eq. 3.128 to 3.133), a rational fraction up to the peak, then a cubic up to full sliding. The slips are Rill's, s_x = (r·Ω − v_x)/(r·|Ω| + v_N), s_y = −v_y/(r·|Ω| + v_N). The default parameters (`TmeasySpec`) are the study's set (§ 2): the shape of the TNO MF 6.1 205/60R15 example, calculated, and what TNO does not give, from Chrono and Rill.

**Three tyre shapes** (`TyreShape`). A single sample from the 1990s lent to every car was the bad data: its cornering stiffness (13.3 per unit of load) and its peak (9°) are not those of the tyres fitted to the tested cars. The public sets, reduced to their own F_N by the load-index rule, are brought to the same longitudinal level (μ_x = 1.04 at F_N, that of all-season tyres on the road: 0.97 to 1.05, NHTSA, DOT HS 811 154 and 809 747, read) by Rill's rule (eq. 3.111: peaks and slips multiplied, slopes kept). The longitudinal level and the λ_μ therefore do not change; stiffness, peak, isotropy and load dependence come from measurements.

| Shape | dF_x0; s_xM; F_xM, at F_N then 2·F_N | dF_y0; s_yM; F_yM, at F_N then 2·F_N | Body styles | Source |
|---|---|---|---|---|
| `Tno` | 21.7; 0.12; 1.04 then 23.5; 0.12; 0.96 | 13.3; 0.160; 0.88 then 7.6; 0.230; 0.81 | 80s coupé (195/60R14) | TNO 205/60R15, the oldest (calculated) |
| `HighProfile` | 20.9; 0.126; 1.04 then 24.1; 0.126; 0.95 | 15.4; 0.156; 0.91 then 10.2; 0.213; 0.80 | city car (185/65R15), van (215/65R16C) | mean of TNO, MSC PAC2002 235/60R16 (× 0.895) and Chrono "70" (× 0.92) (read, calculated) |
| `LowProfile` | 29.9; 0.098; 1.04 then 34.7; 0.063; 0.93 | 19.6; 0.0945; 0.953 then 13.4; 0.090; 0.746 | compact (225/45R17), coupé, supercar | Continental UC6 225/50R18, MF 6.2, 2020 (Tencent TAD_Sim, coefficients read; × 0.843, the rig reading 10 to 16 % above the road, SAE 2026-26-0578) |
| `Racing` | 0.97 then 0.81 (F_xM) | 1.09 then 0.94 (F_yM) | single-seater (slicks, F_N 5 kN) | TU München, `F1_Shanghai.ini` (read: μ of 1.65 and 1.85 at 3 kN, 0.05 less per kN), divided by the 1.60 of a slick; slopes and slips of `LowProfile` (assumed) |

Full sliding follows: F_xS/F_xM 0.71 to 0.74 (TNO), 0.82 and 0.80 (UC6); F_yS/F_yM 0.83 and 0.85 (Chrono). The low tyre's trail is its own (33 mm at 4.49 kN, 0.21 of the contact length). What remains debatable: the three sets are examples from software vendors, the UC6 is the only recent public tyre and only one tyre, its rig-to-road ratio is unknown laterally, and the only lateral road measurement read (Klempau, Darmstadt 2004: μ_y 0.85 at 3.5 kN on a 195/65R15) is below all these sets.

| Quantity (`Tno`) | at F_N | at 2·F_N | Source |
|---|---|---|---|
| dF_x0/F_z; s_xM; F_xM/F_z; s_xS; F_xS/F_z | 21.7; 0.12; 1.04; 0.50; 0.74 | 23.5; 0.12; 0.96; 0.50; 0.71 | TNO, calculated; s_xS assumed |
| dF_y0/F_z; s_yM; F_yM/F_z; s_yS; F_yS/F_yM | 13.3; 0.16; 0.88; 0.97; 0.83 | 7.6; 0.23; 0.81; 1.07; 0.85 | TNO, calculated; Chrono |
| (n/L)₀; s_0y; s_Ey | 0.178; 0.16; 0.97 | 0.19; 0.20; 1.07 | Rill, Chrono |
| Carcass c_x; d_x; c_y; d_y; v_N | 160 kN/m; 500 N·s/m; 180 kN/m; 250 N·s/m; 0.01 m/s | | Rill |
| Vertical damping | 100 N·s/m | | Besselink 2023: 53 to 109 rolling straight, 163 at rest (read) |

The test finds TNO again: C_α from 32.9 to 60.6 kN/rad from 2 to 8 kN, within 3 %; μ_y 0.88 and 0.81, peak at 9.0° and 12.8°.

- **Load**: the forces follow Rill's parabola through F_N and 2·F_N (eq. 3.109), the slips a straight line (eq. 3.110). Beyond 2·F_N, the per-newton value at 2·F_N (assumed: the parabola would come back down there until it vanished around 13 kN). F_N follows the tyre's load index: 4 kN × maximum load / 615 kg (Chrono's rule, scaled to TNO, assumed), the indices of the study's sizes being taken from memory (assumed): 185/65R15 88, 225/45R17 91, 235/40R18 95, 245/35R20 95, 305/30R21 104, 215/65R16C 109, 195/60R14 86.
- **Camber**: one more lateral slip, carried by the wheel's rotation (it dies out at a standstill), which gives TNO's camber stiffness, 0.9·F_z per radian, in steady state. The peak does not change: the curve shifts.
- **The self-aligning moment**: Rill's pneumatic trail, which vanishes before the F_y peak, over a contact length 2·√(r₀·Δz); with (n/L)₀ = 0.178, it gives 27 mm at 4 kN, TNO's 28 mm (calculated). The trail's slips follow λ (assumed).
- **λ_μ** multiplies s_M, F_M, s_S and F_S (Rill, eq. 3.111), without touching the slope: touring 1, summer 1.12, sport 1.18, semi-slick 1.30, drag 1.70 (`TyreGrade`, § 2), times the surface, times the host's factor.
- **Rolling resistance**: Pauwelussen, f_R = 0.0082 + 0.0015·(V/100) + 0.0003·(V/100)⁴ (0.0095 at 80 km/h), or the surface's. It acts as a friction on the wheel, F_z·f_R·r, which the driveline treats as a brake: the stopped wheel stays held.

**The carcass** (Rill's first order, § 4.2): a damped spring, c·x + d·ẋ, whose velocity ẋ makes its force equal the steady-state force at the slip it sees, (v*·d + f)·ẋ = f·(r·Ω − v) − |r·Ω|·c·x, f the global derivative F/s. **The standstill variant** removes v_N from the transport term: at a standstill, the carcass keeps its force, like a spring. It also bounds the force: by the ellipse of the peaks as long as the tyre grips; when it slides, each component by the steady-state one, otherwise a locked wheel, with no transport, would see its carcass wind up. At a standstill or nearly (wheel and contact under 0.25 m/s, assumed), the bound is that of the vector, along the carcass: the ellipse of the peaks, or the share the steady state keeps of it beyond. The contact's velocity is no longer a slip there, but the sway of the carcass itself, whose direction keeps changing: bounded component by component, the force holding the car went with it, and a car braked across a 15 % slope swayed without end around 4 Hz while creeping down 300 to 440 mm a minute. The deflection advances by semi-implicit Euler: longitudinally, the force is exactly linear in the end-of-step rolling speed, which gives the wheel its slope without approximation; laterally, explicit against the body (ω·h ≈ 0.02, far from the limit).

The ground is the chassis sounds' (`Ground`, chassis_drive.hpp): one table, and one relief (`reliefOf`, `reliefHeightM`), for the physics that moves the wheel and for the sound. The brick only adds what the tyre sees of it (`surfaceSpec`):

| Ground (`Ground`) | λ | f_R | Relief (`reliefOf`) | Source |
|---|---|---|---|---|
| Asphalt (`Asphalt`) | 1 | the tyre's | | Wong, tables 1.1 and 1.2 |
| Rumble strips (`RumbleStrip`), kerb (`Kerb`) | 1 | the tyre's | 178 mm grooves every 305 mm, 13 mm deep; 0.30 m waves, 13 mm | no published grip, the surface stays a road (assumed); the reliefs: "The sounds of the chassis" |
| Dry grass (`Grass`) | 0.45 | 0.10 | | Cenek et al.; f_R at the bottom of a field's range (assumed) |
| Road gravel (`Gravel`) | 0.7 | 0.03 | | Wong |
| Gravel trap (`GravelTrap`) | 0.6 | 0.30 | | Ambrož et al. 2020; the sinkage when rolling (assumed) |

### The seam with step 2

The driveline receives from each wheel, every millisecond, the TMeasy tyre's force and its slope. `DrivingModel::substepWheels(controls, WheelSubstep)` makes one substep of the engine, the clutch, the gearbox and their logic, like `stepWheels`, but with, for each wheel: the speed of its contact, the torque its tyre opposes to it (F_x·r), its slope (r²·dF_x/dw, never negative), its bound (the standstill variant), and what its brakes and its rolling resistance can give. `Driveline` integrates the wheel implicitly against this slope, with the differentials, exactly as with the Pacejka tyre or the host's tyres; `reactionSaturated` says whether the reaction stayed at its bound (the tyre slides). The brick reads back the force actually received (`reactionUsedNm`) for the body: nothing is lost between the wheel and the body.

`WheelLink::Tyre` and `Torque`, and their tests, are intact: the new path passes a null pointer everywhere else. Two things are added to the path of a host's wheels, with no effect on step 2: `setWheelOmegas` (a car set down while rolling, or put back in place: an electric car's rotor and an engine in gear take the speed of the wheels; at a speed the engine cannot hold, the clutch opens and an automatic starts again from neutral), and the robot which, wheels attached and the car already moving, engages the gear its speed can hold instead of first; from a standstill it is still first. Without the former, a car put back at rest with the throttle down spun its wheels by 14 to 26 m/s, and the diesel stalled.

### The suspension

The study's choices per body style (§ 3 and summary), and the rest calculated for the car's mass, rim and engine position (`chassisSpecOf`): the test finds the stiffnesses, sprung masses, centres of gravity, inertias and turning-circle diameters of the study's table within 3 %. Damping, friction, side-view geometry, camber and toe are those of the table, further down.

| | City | Compact | Coupe | Supercar | Van | Retro |
|---|---|---|---|---|---|---|
| Front / rear frequencies | 1.15 / 1.30 Hz | 1.25 / 1.40 | 1.45 / 1.60 | 1.70 / 1.85 | 1.10 / 1.30 | 1.10 / 1.25 |
| Mean ζ below 0.13 m/s; slope beyond, as a share | 0.45; 0.30 | 0.50; 0.25 | 0.70; 0.20 | 0.80; 0.20 | 0.45; 0.30 | 0.40; 0.50 |
| Dry friction front / rear, per wheel | 130 / 75 N | 145 / 80 | 140 / 80 | 90 / 90 | 200 / 120 | 180 / 100 |
| Anti-dive; rear anti-lift; front anti-lift in traction; anti-squat | 22; 59; 9; 25 % | 22; 59; 9; 25 | 25; 45; 0; 30 | 32; 23; 0; 30 | 22; 59; 9; 25 | 15; 40; 0; 25 |
| Front / rear camber; toe per wheel | −0.6 / −1.4°; 0.08 / 0.04° | −0.5 / −1.33; 0.08 / 0.08 | −1.0 / −1.75; 0.08 / 0.10 | −0.7 / −1.5; 0.08 / 0.08 | −0.5 / −1.0; 0.08 / 0.04 | 0 / 0; 0.08 / 0 |
| Front roll share; target gradient | 0.65; 6.0 °/g | 0.63; 5.0 | 0.57; 3.5 | 0.48; 2.0 | 0.62; 7.0 | 0.58; 5.5 |
| Roll centres | 80 / 150 mm | 80 / 120 | 60 / 100 | 50 / 80 | 100 / 200 | 100 / 150 |
| Travel; bump stop engaged before the end | 90 / 100 mm; 25 | 95 / 105; 25 | 75 / 85; 20 | 60 / 70; 20 | 110 / 120; 30 | 90 / 100; 25 |
| Unsprung masses; vertical tyre stiffness | 38 / 33 kg; 200 kN/m | 42 / 40; 230 | 45 / 45; 250 | 50 / 55; 280 / 300 | 60 / 65; 300 | 33 / 32; 190 |
| Suspensions (assumed, by class) | MacPherson, twist beam | MacPherson, twist beam | MacPherson, multi-link | double wishbone, multi-link | MacPherson, twist beam | MacPherson, rigid axle |

**The anti-roll bars depart from the study.** The study computes them as what the springs lack for the target gradient, with rigid tyres and without the moment of gravity on the centre of gravity that roll displaces; its bars of 13.3 and 1.6 kN·m/rad give the city car 7.7 °/g measured instead of 6. Yet the target gradient is that of measured cars, body relative to the ground: here, the total stiffness satisfies m_s·g·h'/(K − m_s·g·h') = gradient, each axle in series with its tyres (`rollGradientDegPerG`). The bars are stiffer (21 kN·m/rad at the front of the city car), and the city car rolls at 5.6 °/g measured (6.2 without dry friction).

**The damper** is bilinear, at the wheel: one slope below the knee (0.13 m/s), another beyond, rebound and bump of the same mean in a ratio of 1.9 at the front and 2.7 at the rear. Before, the study took ζ = 0.22 to 0.40 from an OptimumG text, whose slope halved beyond 0.1 m/s: the body kept 0.12 to 0.15 of it in roll, and bounced. Real curves say otherwise:

| Source | What it gives |
|---|---|
| Volvo "standard dynamic", supplier curves (Albinsson and Routledge, Chalmers 2013:47, fig. 12, 14, 15, 22; read) | mean ζ at the wheel: 0.77 at 0.05 m/s; 0.71 at 0.13; 0.44 at 0.27; 0.33 at 0.40; 0.28 at 0.54; 0.21 at 1.08. Slope beyond the knee: 0.18 to 0.20 times the one before. Rebound/bump: 1.95 at the front, 2.7 at the rear. Roll ζ: 0.78 at 10 °/s, 0.40 at 30, 0.22 at 115 |
| Honda Civic 2007 (Bennett, Oxford Brookes 2012; read) | 4.7 kN·s/m at the front from 1 to 4 Hz, friction included, ζ ≈ 0.69; 3.66 and 2.45 over the whole band, ζ 0.43 and 0.50 |
| Mini Cooper (Ibicek, Oxford Brookes 2012; read) | ζ 0.55 at the front, 0.34 at the rear (calculated) |
| VAZ-2110, Moskvich 2141, factory settings at 0.31 m/s (seen quoted) | 752/153 N, 799/247 N, 1127/284 N in rebound and bump |
| Hillman Minx 1968 (Watson, Aston 1970; read) | progressive, no knee; hydraulic ζ 0.34, 0.41 with friction |
| Porsche 964 RS (Bilstein, forum, seen quoted) | 259/84 and 415/237 daN at 0.5 m/s: ζ ≈ 0.55, almost twice the Volvo |

The coupé is the Volvo (the test compares it with its curves and its roll ζ); the compact, the Civic, its friction removed; the others are assumed between these points, by class.

**Dry friction** (damper rod and seals, ball joints, bushings), which was missing altogether: 135 to 222 N per wheel on front MacPhersons (Civic 135 to 155, Isuzu D-Max 158, Minx 222, American saloons of the 60s 133 to 245), 70 to 90 on the Civic's twist beam, 18 to 111 on rigid axles, 35 to 50 for a damper rod alone (Bennett 2012, Guzek and Zdanowicz 2020, Watson 1970, TTI 140-9, Stretz, TU Darmstadt 2012; read). The double wishbone and the van are assumed. At 0.1 m/s, 150 N are worth 1900 N·s/m: that is what ends the oscillation. The model is Dahl's, dF/dz = (F_c/z_c)·(1 − F/F_c·sign(ż)), advanced by implicit Euler: bounded by F_c whatever the step, a stiff spring until it has slid, with no motion nor noise at rest (less than 25 µm in 3 s). z_c = 0.5 mm is assumed: Bennett's loops flip in less than 0.2 mm, no value is published. The car stops within 0.1° and 2 mm of its equilibrium.

**The side-view geometry** (anti-dive…): the longitudinal force goes up through the path of the suspension, by virtual work, j = ±(F_x·tan θ_c + (brake torque/r)·(tan θ_b − tan θ_c)): θ_b the path of the contact, wheel locked on its carrier (outboard brakes), θ_c that of the wheel centre (traction, the differential being carried by the body). Acura RSX, measured drawings: 16 % anti-dive, 59 % rear anti-lift, 8.8 % front anti-lift in traction (read); passenger cars, 14 to 48 % and 40 to 120 % (Heißing and Ersoy, seen quoted); Dodge Viper 32, 23 and 30 % (forum, seen quoted). The rigid axle is assumed at the bottom of the range. Dive comes out at 2.3 °/g for the city car and 1.8 for the compact (4.4 and 3.3 before), against 1.63 measured on a VW Polo (Jensen et al., MSSP 2025, read) and 2.4 to 3.4 at the peak on seven cars (AAFS 2008, calculated).

**Static camber and toe**: Golf −0.5°/−1.33° and 10′ per axle, Fiesta −0.7°/−1.5°, BMW M3 E46 −1.0°/−1.75°, Porsche 991 0°/−1.5°, Corvette −0.7°/−0.8° (vwgolf.org, fofiesta7, forums; read or seen quoted); the van, assumed.

**The bump stops**: zero before engagement, then a stiffness that starts from the spring's and grows tenfold over the engagement length, k·10^(x/e), and goes on that way beyond it (assumed, after the shape of the DuPont patent). The same in rebound (assumed). The wheel hops at 12 Hz on its tyre and its spring (11 to 13 Hz published).

### Steering and understeer

Steering ratio, maximum steer angle of the inner wheel and Ackermann share per body style (the study's summary); the rack stops when the inner wheel reaches its maximum steer angle, and the test finds the study's turning-circle diameters (9.8 to 11.6 m).

The study shows that the tyres and load transfer give only 0.1 to 0.7 °/g of understeer, when measured cars show about 3. What is missing is modelled by the **kinematics and compliances** of each suspension (`axleKinematics`), sourced by research done for this step:

| Effect | Front (MacPherson) | Rear (twist beam) | Rear (multi-link) | Sources |
|---|---|---|---|---|
| Compliance under the moment about the kingpin (at the front, steering with the steering wheel held) | 0.6 °/100 N·m, between the two ranges (assumed) | 0.1 °/100 N·m, oversteering | 0.1 | Chen, thesis, Leeds 1997, Michelin K&C of the Hyundai X2: 0.33 to 0.49 (read); 0.40 to 1.6 at the front, 0 to 0.25 at the rear (seen quoted) |
| Lateral-force steer | 0.05 °/kN, understeering | 0.03 °/kN | 0.105 °/kN | Kawata et al., Trans. JSME 2023, and Ogawa and Kawata 2026, four front-wheel-drive cars on the ABD rig: 0.02 to 0.09 (read); FSAE forum, 0.03 (seen quoted, weak); Huang and Tsai, Appl. Sci. 2019 (read) |
| Roll steer | 0.082 °/°, the X2's mean | 0.02 °/° (assumed) | 0.023 °/° | Milliken, MMM manual, 4 °/m (read); Chen, 3.4 to 9.7 °/m (read); Huang and Tsai (read) |
| Camber kept in roll (1: the wheel follows the body) | 0.85 (0.80 double wishbone) | 0.55 | 0.80 | Reimpell, Stoll and Betzler (seen quoted); Chen, 0.93 (read) |
| Lateral-force camber | 0.2 °/kN | 0.2 | 0.2 | Danielsson and González Cocaña, Chalmers 2015 (read) |
| Mechanical trail at the ground | 18 mm | | | Jacobson, Vehicle Dynamics Compendium, Chalmers 2017: 15 to 20 mm (read) |

The rigid axle of the 80s coupé keeps its wheel upright (Reimpell: 0); neither steer nor compliance is sourced for it (assumed zero). Nothing has been fudged in the tyre: with these compliances, the gradient measured at constant radius is 2.4 °/g (city car), 2.2 (compact), 3.2 (van), within the 3 ± 1 °/g tolerance. The front compliances make 1.8 °/g of it; Vilela and Barbosa (2011, read) attribute 1.95 to 2.24 to those of two cars measured at 3.85 and 4.03 °/g. The first values (0.4 °/100 N·m and 0.05 °/°, the bottom of the ranges) made only 1.2.

**The steering torque**: Σ (M_z − trail·F_y) of the front wheels, brought to the steering wheel through the steering ratio, then the assistance. Without it, 2.6 to 3.4 N·m at 0.1 g and 6 to 8 at 0.3 g, what a manual steering gives back (20.7 N·m/g on the X2, Chen). With it, the effort left by a **supplier's map** (Volvo EPAS, "untuned", Ljungberg, KTH, fig. 20, read off the figure) as a function of the rack force, read through an 8 mm pinion (Han 2014: 7.95), and of the speed: almost no help near the centre, and more and more afterwards. The friction of the steering is added, 0.7 N·m at the rim (0.5 to 0.8 with the motor compensated; torque at 0 g measured from 0.9 to 1.7, KTH), a Dahl element on the steering-wheel angle (1.5°, assumed from the dead band of 1.2 to 2°). At 100 km/h:

| | On-centre gradient | 0.1 g | 0.3 g | 0.5 g | 0.7 g |
|---|---|---|---|---|---|
| City / compact / coupé | 26 / 32 / 32 N·m/g | 2.4 / 2.7 / 2.7 N·m | 3.3 / 3.5 / 3.5 | 3.6 / 3.9 / 3.9 | 3.8 / 4.0 / 4.1 |
| Before (a fixed 85 % of help) | 3.5 | 0.35 | 1.0 | 1.6 | |
| Measured (Norman, Higuchi, Han, Li; Volvo, Gil Gómez 2015; sports cars, Pfeffer and Harrer) | 18 to 32 | 2.4 to 2.8 (sport 2.7 to 4.2) | 3.6 to 4.5 (3.9 to 5.3) | 4.3 to 4.7 (4.3 to 5.8) | levels off or drops |

Large efforts remain 10 to 15 % below the measurement: the Volvo map is not tuned, and that of a Golf V (VW SSP 317, read) is heavier, but its worm ratio is not published. At a standstill, 1.5 N·m plus friction, against 3 to 4 measured: the friction of a tyre pivoting on the spot is not modelled.

### The steering aids

`SteeringAssist` turns a key or a stick into a steering-wheel angle, before the brick. They are not physics: they switch off for a steering wheel.

**What was wrong before.** The input was an angle: dead zone, gamma, then a bound at the μ·g turn plus the slip angle at the peak. That bound let through almost twice the tyres' peak, and at 130 km/h a stick at 30 % or a 0.3 s key press already reached 0.66 to 0.76 g: in the slightest bend, everything slid.

**The input now asks for a turn**, in lateral acceleration. The aid draws from it the steady-state road-wheel angle: L/R, plus the slip angle of each axle for that acceleration (its two tyres, unequally loaded by the load transfer, by bisection on TMeasy), plus what the compliances take. Then it bounds it, in closed loop, by the **actual slip angle** of the front wheels (the steer angle stays within 95 % of the peak slip angle of the path the axle follows, on both sides: Assetto Corsa Advanced Gamepad Assist, `targetSlip` 0.95, read), which leaves as much countersteer as one wants and straightens by itself a wheel that would go beyond. It countersteers what the rear slides beyond its slip angle in a turn at the limit: 0.85 on the keyboard, 0.5 on the stick (Vehicle Physics Pro, 0.8 to 0.9 and 0.4 to 0.6, read), the stick's help fading when one commands (AGA, read). Below 2 to 4 m/s both bounds fade; in reverse, the key keeps its direction and there is no automatic countersteer.

**A banked turn.** Gravity pulls the car towards the inside there, and the road, more heavily loaded, gives more grip (`Vehicle::lean`, the load of the four wheels). The aid read a flat road: on a ring banked at 0.5 rad, it bounded the demand to what tyres hold on the flat, and at high speed the car ran wide with the key held. The limit on each side now counts that share (4.7 m/s² towards the inside), and the measured load, smoothed over 0.3 s; on the flat the share is exactly zero. The ESP read the same flat road and took the banked turn for oversteer: it braked the outer wheel for the whole lap (18.5 s out of 18.5 at 130 as at 180 km/h, 170 m radius), and no longer does. At 180 km/h the hot hatch stays within 2.9 m of its line and the V12 supercar within 1.7 m; on the flat, the same speed takes them off the track.

The demand laws are **choices**, set as orders of magnitude for the game, not published values:

- **The keyboard** (`applyKeys`, `revforge_vehicle_assist_keys`): a held key says one wants to turn more. The demand rises at 7.5 m/s³, ever more slowly down to half that rate at the limit (1 − 0.5·demand/limit), with no plateau nor step: 0.3 to 0.4 g at about 0.7 s, the limit at about 1.5 to 2 s, at any speed. Below 60 km/h it rises more slowly (0.45 times at a standstill), the car answering there almost without delay, when at high speed it has 0.3 s of it; on a slippery ground it takes at least 1.2 s to reach the limit. A 0.2 to 0.3 s key press corrects by 0.1 to 0.2 g. Released, straight in 0.5 s (in proportion above 3.5 m/s²); the opposite direction 1.4 times faster (Assetto Corsa, 2.5/1.8, read). The steering wheel of a key turns at 400 °/s at most at a standstill, full lock in 1.3 s.
- **The stick** (`apply`): a 12 % dead zone (AGA), then the share of the limit, to the power 1.15: a sixth at 30 % of the travel, 0.3 to 0.4 g at half, the limit at the end (98 % of what the front axle holds); the input takes at least 0.45 s from nothing to the limit.
- **The steering-wheel rate**: 800 °/s at a standstill, half at 90 km/h (500 to 1000 °/s in an emergency, Breuer and NHTSA, read); the full rate when the rear slides (BeamNG, read).

A first version kept to the turn of an ordinary driver (85th percentile of Xu et al. 2015: 0.32 g at 50 km/h, 0.15 at 130), held for a second before seeking the limit. It did the opposite of the original defect: on a circuit, a 110 km/h bend asks for 0.6 g at once, and the keyboard player ran wide. A simulated player (he looks at the path 0.8 s ahead, presses or releases the key, 0.14 s of delay) on an 18 m hairpin at 40 km/h (0.70 g) and a 160 m bend at 110 km/h (0.59 g), with no transition:

| Deviation from the path (m), hairpin; bend | `main` | ordinary turn and plateau | now |
|---|---|---|---|
| City car | 3.0; 18 | 13; 54 | 1.8; 2.1 |
| Hot hatch | 3.5; 23 | 13; 54 | 1.5; 1.5 |
| Coupé | 2.1; 21 | 13; 53 | 1.1; 1.2 |
| Supercar | 3.5; 18 | 13; 53 | 1.1; 1.1 |
| Van | 14; 84 | 13; 64 | 3.9; 2.7 |
| 80s | 4.6; 28 | 14; 61 | 2.6; 2.6 |

| Hot hatch (`hot_hatch_turbo`) | `main` | ordinary turn and plateau | now |
|---|---|---|---|
| Held key at 50 km/h: at 0.5 s; 1 s; 2 s | 0.69; 0.81; 0.79 g, 5 s beyond the peak | 0.17; 0.32; 0.34 g | 0.29; 0.53; 0.78 g, never beyond |
| at 80 km/h | 0.72; 0.83; 0.80 | 0.10; 0.21; 0.23 | 0.27; 0.53; 0.79 |
| at 110 km/h | 0.70; 0.83; 0.76 | 0.07; 0.14; 0.16 | 0.25; 0.51; 0.78 |
| at 130 km/h | 0.70; 0.82; 0.72 | 0.06; 0.14; 0.15 | 0.25; 0.49; 0.74 |
| 0.3 s key press, at 50, 80, 110 km/h | 0.55; 0.62; 0.64 g | 0.10; 0.05; 0.03 g | 0.17; 0.15; 0.14 g |
| Stick at 30 %, at 50, 80, 110 km/h | 0.39; 0.62; 0.71 g | 0.09; 0.06; 0.05 g | 0.14; 0.14; 0.13 g |
| Half stick | 0.77; 0.73; 0.76 g | 0.20; 0.13; 0.09 g | 0.32; 0.31; 0.30 g |
| Strongest slip of a key held for 6 s | 5.2; 7.4; 10.3 m/s | 1.1; 1.5; 1.9 m/s | 1.1; 1.7; 2.4 m/s |
| Rear thrown out by 14° at 70 km/h, key released | 37 to 64° of sideslip, aid included | 16 to 18°, caught | 16 to 18°, caught |

**The departures from these orders of magnitude.** At 15 km/h, the steering lock is the limit (0.35 to 0.45 g), and a 0.3 s key press sways the body up to 0.18 to 0.25 g while the turn (v·yaw) makes only 0.1. The hot hatch and the city car reach 90 % of their limit in 1.5 to 1.7 s, the coupé and the supercar, which hold more, in 1.8 to 2.1. At high speed the body answers 0.3 s after the steering wheel: a 0.2 s key press makes only 0.07 g of body acceleration there, but 0.13 to 0.15 g of v·yaw. The supercar at half stick makes 0.40 to 0.43 g, its limit being higher. A held key brings the front to 95 % of its peak, and leaves it there.

### Brakes and aids

| | Value | Source |
|---|---|---|
| Total torque, at maximum pressure | 1.3·μ·m·g·r (μ = 1, 1.2 for the supercar); the 1.3 margin assumed | the study, § 5 |
| Front share | 0.77 / 0.74 / 0.68 / 0.58 / 0.72 / 0.70 | the study, after R13-H (β ≥ ψ + 0.8·h/L) |
| Handbrake | the study's torque, scaled to the mass | the study |
| Pressure rise | 0.17 s from zero to the maximum: more than 550 bar/s at the front in emergency braking, 60 to 100 bar during regulation (TRL PPR 227, 2008, read); the maximum, 104 bar, is 1.3 times the lock-up pressure | calculated |
| ABS | on what a real one measures: the slip λ = 1 − r·Ω/v and the wheel's acceleration. Releases beyond −40 m/s² with λ > 0.09, or beyond λ > 0.17; holds from +20 m/s²; reapplies at once to 90 % of the release pressure, then slowly. −500 bar/s, +275, then 15 bar/s growing with the time without slip. The acceleration thresholds, the reapply and its knee are those of a Bosch ABS recorded on a BMW 5 Series; the drop, that of the hydraulic brake of its rig (Gérard, TU Delft 2011, § 4.6, read); the slip thresholds, the 90 % reapply and its growth are assumed. It no longer needs the wheel to touch the ground: before, a wheel in the air received full pressure and locked until it came back | Gérard 2011 |
| Brake-based slip control | brakes the driven wheel that spins beyond s_x = 0.2 (assumed), like a differential that locks | |
| ESP | target v·δ/(L·(1 + v²/v_ch²)), v_ch drawn from 3 °/g, bounded by 0.85·μ·g/v, the banking of the road and the load it adds included, as well as the downforce of the wings if there are any; oversteer: the outer front wheel braked, understeer: the inner rear; beyond 5° of sideslip, harder | Rajamani (from memory); patent US 5,671,143 (read); thresholds and gain assumed |

Each aid can be switched off (`VehicleAids`). The ABS runs at 3.6 to 6 cycles per second (2 to 15 published, 2.4 recorded on the 5 Series), its pressure swinging by ±8 %, and draws 93 to 97 % of what the four tyres would give at their peak at each instant. Five American cars reached 0.81 to 0.90 of their tyre's trailer μ (DOT HS 809 747, 2005, read): it needs no improvement.

### Aerodynamics

The drag C_x·S of the body style, at the day's air density, at the centre of pressure, halfway up the body (assumed), along the relative wind; the lift C_z·S of each axle (§ 6): +0.05 / +0.10 m² for the city car down to −0.15 / −0.25 for the supercar. It enters the tyres' load.

### The reference chassis

The copy left to itself (`stepAlone`, § 9): nothing resets it, and its ground is probed at each substep. There is only one code; what the tests validate is what runs in a game. The grounds, behind the `Terrain` interface (a ray, like a game's): `FlatGround` (a plane, inclined, with strips of other grounds) and `HeightGround` (a height map, bilinear, its normal drawn from the gradient). The test host, `RigidHost`, plays the part of a game: a rigid body integrated at its own rate by semi-implicit Euler, its rays, `Vehicle::step`, then the force and torque applied; `setMidpoint` advances its position by the step's mean velocity, to separate its integration error from the brick's. The driver, `PathDriver`, follows a path towards a look-ahead point (pure pursuit), with an integral term to hold a radius, or by the front axle (heading error and lateral error, the curvature as feed-forward) where the path grazes the cones; it controls its speed.

### Validation

The tests of § 7, on the reference chassis. The tolerances are the study's. A gap that remains is not corrected by fudging a parameter: the test then checks what the model does, the gap bounded, and it is written here. "Before": the TNO tyres, the original damping and ABS.

| # | Test | Target | Before | Obtained | Status |
|---|---|---|---|---|---|
| 1 | Skidpad 45.72 m, city car | 0.82 ± 0.03 g | 0.757 | 0.772 | −6 %, out |
| 2 | same, compact | 0.84 ± 0.03 | 0.765 | 0.817 | met |
| 3 | same, compact on summer tyres | 0.95 ± 0.04 | 0.815 | 0.885 | −7 %, out |
| 4 | same, coupé on sport tyres (sets λ) | 0.97 ± 0.05 | 0.920 | 0.998 | met |
| 5 | same, supercar on sport tyres | 1.04 ± 0.05 | 0.951 | 1.066 | met |
| 6 | same, supercar on semi-slicks | 1.11 ± 0.03 | 1.036 | 1.154 | +4 %, out |
| 7 | same, van | 0.79 ± 0.03 | 0.715 | 0.691 | −13 %, out (0.713 counted one second of an upshift while the wheel spun) |
| 8 | Skidpad 30.48 m, 80s coupé | 0.78 ± 0.04 | 0.788 | 0.792 | met |
| 9 | Understeer gradient at constant radius | 3.0 ± 1.0 °/g, K > 0 | 2.21 / 2.29 / 2.76 | 2.45 / 2.26 / 3.22 (city, compact, van) | met |
| 10 | K by method | constant speed > constant radius > constant steer | 2.24; 2.29; 2.55 °/g | 2.25; 2.26; 2.27 °/g | order not reproduced, all three within 0.5 °/g |
| 11 | Slowly Increasing Steer, city car | A = 25.0 ± 1.5° | 22.6° | 22.9° | −9 %, out |
| 12 | same, compact | 24 to 35° | 24.7° | 23.8° | met (± 10 %) |
| 13 | same, van | 29.4 to 35.6° | 33.4° | 35.4° | met |
| 14 | Roll gradient | 5.5 ± 1.5 °/g | 6.2 / 5.2 / 5.8 | 6.2 / 5.0 / 5.4 (city, compact, 80s) | met |
| 15 | Zero sideslip, city car | 51 ± 10 km/h | 51.4 | 54.7 km/h | met |
| 16 | Step steer, yaw response time | 0.18 ± 0.05 s | 0.167 | 0.133 s | at the bound (Astra 0.184, CATARC 0.16) |
| 17 | same, yaw peak; overshoot | 0.30 ± 0.08 s; 20 to 45 % | 0.41 s; 21 % | 0.29 s; 20 % | met |
| 18 | same, a_y response and peak | 0.27 ± 0.05; 0.50 ± 0.1 s | 0.44; 0.83 s | 0.30; 0.50 s | met |
| 19 | Astra H copied | 0.569 g/rad, 0.282 s⁻¹ ± 5 % | 0.593; 0.302 | 0.600; 0.304 | +5 %; +8 %, out: unknown steering ratio (15.5 instead of 14.5 would give both) |
| 20 | Sine with dwell, at 1.07 s | ≥ 1.83 m (2.8 to 3.8 observed) | 2.79 / 2.71 m | 2.88 / 3.07 m | met |
| 21 | same, yaw with ESP | ≤ 35 % and ≤ 20 % | 0.8 % and 0.04 % | 0.8 % and 0.1 % | met |
| 22 | Braking 100-0, city car, summer, +200 kg | 34.5 ± 2 m | 40.3 m | 38.3 m from the pedal; 35.6 m as a window | met as a window |
| 23 | same, compact | 34.5 ± 2 | 39.3 | 38.4; 35.9 | met as a window |
| 24 | same, coupé, sport | 33.5 ± 1.5 | 36.3 | 35.8; 33.3 | met as a window |
| 25 | same, supercar, sport, hot brakes | 31.0 ± 1.5 | 35.1 | 34.3; 32.1 | met as a window |
| 26 | same, semi-slicks | 29 ± 1 | 32.8 | 31.8; 29.3 | met as a window |
| 27 | same, van | 37.0 ± 2 | 41.2 | 38.3; 35.4 | met |
| 28 | same, 80s, no ABS, threshold braking | 45 ± 4 | 53.1 (locked wheels) | 43.4; 41.9 | met |
| 29 | 18 m slalom, city car | 62 ± 3 km/h | 56.9 | 57.9 | −7 %, out |
| 30 | same, compact | 64.5 ± 2.5 | 58.0 | 62.7 | met |
| 31 | same, supercar | 72 ± 1.5 | 60.9 | 67.0 | −7 %, out |
| 32 | ISO 3888-2, compact, summer, entry speed | 76 ± 5 km/h | not reproduced | 77.5 (76.0 without ESP) | met |
| 33 | same, van | 70 ± 4 | not reproduced | 63.6 | −9 %, out |

**Where the grip gaps came from.** The grip-limited tests were all 5 to 18 % below, for four reasons, and none was the longitudinal level of the tyre, which road measurements confirm.

1. **The rocking body.** Under braking, the rear of the city car left the ground for 0.2 s at each dive, its wheels locked there (the ABS kept only wheels in contact) and the overloaded front was no longer braked to its limit. With damping, friction and anti-dive, the city car's stop goes from 40.3 to 38.3 m and the van's from 41.2 to 38.3, tyre unchanged.
2. **The tyre's cornering stiffness.** A tyre twice too soft works at 9° of slip angle instead of 6: cornering drag is larger, a front-wheel-drive car supplies it through its front wheels, and the inner one spins on its open differential. The low tyre's shape is worth 5 to 12 % of skidpad and the delay of the step steer.
3. **The starting point of the braking.** From the pedal, pressure rise and dive cost 2.2 to 2.8 m (TRL PPR 227: 1.04 g at 0.26 s, the equivalent of 3.1 m at 100 km/h, read). A device set on a speed window does not count them (Racelogic, read; Edmunds, seen quoted), and neither the ADAC, nor *sport auto*, nor *auto motor und sport* publish their trigger. The test writes both: the window is within tolerance everywhere, the pedal 4 to 11 % above the middle of the range.
4. **The 1985 tester** braked at the threshold, without locking the front: the strongest pedal that does not lock gives 43.4 m, locked wheels 53.

**What remains far.** The city car and the van on the skidpad, the compact on summer tyres and the slalom: front-wheel-drive cars with an open differential, whose inner front wheel, loaded with 70 to 100 kg, spins (the van also has its centre of gravity at 0.85 m, that of a loaded van, when the tests are those of small vans at 0.65-0.70 m: that is its avoidance too); their tall tyre keeps a peak at 9 to 12°, the mean of three old sets. The semi-slicks exceed by 4 %: the λ of 1.30 comes from a skidpad calculated with the former tyre; the ratios read give 1.09 to 1.12 times the UHP when hot (1.30/1.18 = 1.10, kept) and 0.93 to 1.0 when cold. The city car's Slowly Increasing Steer follows its understeer, 2.4 °/g for about 3. Dixit's order of methods comes from the non-linearities of the steering and tyres at low speed, which the model, almost linear from 0.1 to 0.4 g, does not have. Yaw responds slightly early (0.133 s).

**The ISO 3888-2 avoidance** now runs. The geometry was almost right, the path wrong: the lanes (2002 and 2011, table and figures read; 12, 13.5, 11, 12.5 and 12 m; 1.1·W + 0.25, W + 1, 1.3·W + 0.25 and **at least** 3 m; the right edge of the third 1 m to the left of the left edge of the first; the fifth aligned **on the left** with the first; five pairs of tangent cones, at a spacing assumed equal) shift the centre by W + 1 = 2.8 m at least, which the driver followed from one axis to the other, within the 13.5 free metres: 2 g. A tester grazes the cones: he stays right, steers inside the first lane, peaks in the middle of the third and straightens in the fifth. The path of each car is sought outside the repository by an evolution strategy (12 points, speed raised by 1.5 km/h steps), the way a tester practises, and kept in the test; changing the physics means redoing it. Throttle released 2 m after the entry, no brake: the compact enters at 77.4 km/h, leaves at 54, at 1.09 g at most; a Volvo S60 with a robot, 74.3 (65.9 without ESP), a Hyundai Kona 67 to 77 (body a_y 1.0 to 1.15 g, exit at 47-54) and the press 69 to 83.

**The contract tests**, and their counter-tests:

| Test | Obtained | Counter-test |
|---|---|---|
| 20 % slope, handbrake, from 5 to 65 s | 0.048 mm (reference chassis), 0.0002 mm (host at 60 Hz); < 1 mm | without the standstill variant: 13.6 mm; without the carcass: 241 mm |
| Across a 15 % slope, brakes on, six cars and four headings, from 5 to 65 s | 0.22 mm at most (`diesel_four`), 0.1 mm/s at most after 20 s; < 1 mm | bound per component: 300 to 440 mm, 25 to 40 mm/s without end |
| Same trajectory at 50 and 60 Hz, 10 s of open slalom (steering in 100 ms stages) | 0.15 cm; < 1 cm | without the copy of the body: 8.0 cm. A host using semi-implicit Euler adds its own error to it, (h/2)·Δv: 1.07 cm, which does not come from Revforge |
| Start and stop at 50 Hz: changes of direction of the lateral velocity less than 100 ms apart, below 3 m/s | 0 | tyre forces once per step (no copy, no carcass): 475; without the copy alone: 41; without the carcass alone: 233 |
| Native and WASM bit for bit | `check_library.mjs`: the `golden_vehicle_*` and `golden_host_*` fingerprints of the command line compiled to WebAssembly, and five trials through the C interface (`tools/library_trials.cpp`) replayed from JavaScript, identical sound and states | a 1e-7 change of one control changes both fingerprints |
| Nothing moves without a car | all existing fingerprints identical | |

Also: a host step allocates nothing and returns the same result every time; the wheel hops at about 12 Hz; a 6 cm bump at 40 km/h works the bump stop; brake-based slip control pulls a front-wheel drive with one wheel on the grass better (33 km/h in 5 s, against 27 without); the state of the wheels in the sound, on a kerb and with a locked wheel.

### What the driver feels

Those 33 tests measure the car at the limit, or on a robot's steering wheel. None saw a body that bounces nor a tyre that slides in the slightest bend, and the first driver said so. `tests/conduite_test.cpp` measures what he feels, for each body style. On the former code, eight of its nine tests fail (the ninth is that of dry friction, which did not exist), and each body test replays the former damping as a counter-test.

**The free modes**: the body released from a held offset of 0.25 g (heave, roll) or from braking (pitch), at 50 km/h; the successive extremes. Published: a Mercury Tracer in roll, ζ 0.21 released at rest and 0.56 to 0.70 rolling (Cameron, Penn State 2005, read).

| | Heave (mm), before | now | Roll (°), before | now | Pitch (°), before | now |
|---|---|---|---|---|---|---|
| City car | −46, +19.1, −11.1, +3.1, −1.7 | −49, 0 | 1.16, −0.47, +0.16, −0.06 | 1.01, −0.03 | 1.47, −0.74, +0.29, −0.12 | 0.51, 0 |
| Compact | −40, +15.3, −8.8, +2.4 | −41, 0 | 0.98, −0.42, +0.15, −0.06 | 0.90, −0.05 | 1.05, −0.48, +0.18, −0.07 | 0.44, 0 |
| Coupé | −31, +8.9, −4.8, +1.0 | −28, 0 | 0.72, −0.29, +0.09 | 0.59, −0.01 | 0.67, −0.26, +0.08 | 0.28, −0.01 |
| Supercar | −23, +3.9, −1.9 | −22, 0 | 0.45, −0.16, +0.03 | 0.36, −0.01 | 0.57, −0.14, +0.03 | 0.31, 0 |
| Van | −49, +20.2, −11.4, +3.0 | −53, +0.6 | 1.36, −0.59, +0.23, −0.09 | 1.45, −0.14 | 1.42, −0.71, +0.27, −0.09 | 0.66, 0 |
| 80s | −50, +23.4, −14.7, +4.9, −2.6 | −49, 0 | 1.12, −0.45, +0.15, −0.06 | 0.68, 0 | 1.47, −0.78, +0.35, −0.15 | 0.45, 0 |

At rest, in roll: 68 % overshoot before for the city car (ζ 0.12), 13 % now; 46 % for the van, the tallest, the Tracer's being 51 %.

**Watts' hump** (TRRL LR597, 3.66 m × 0.10 m) at 30 km/h, height of the body behind it (mm):

| | Before | Now |
|---|---|---|
| City car | +44, −39, +18, −12, +4 | +8, 0 |
| Compact | +36, −32, +14, −10, +3 | +15, −2 |
| Coupé | −20, +21, −22, +9, −6 | −35, +12, −2 |
| Supercar | −33, +10, −11, +1 | −36, +8, −2 |
| Van | +38, −33, +14, −9, +3 | +10, −1 |
| 80s | −56, +55, −47, +25, −17 | −46, +3 |

At the front seat, the city car takes 0.35 g at 24 km/h and 0.69 at 32; Watts measured 0.58 and 0.93 g on the lap of a Mini's passenger (shorter, stiffer, seat included).

**What does what** (removing it, city car): without dry friction, heave overshoots by 15 %, roll by 30 %, pitch by 25 %, and the hump leaves +25, −15 mm; with the former dampers and friction, 14, 6 and 0 %, and +32, −11 mm; without the side-view geometry, dive doubles; the tyre's vertical damping does not count. Friction ends the small motions, the damper the large ones.

**At the stop**, braked at 0.3 of the pedal: the city car rocked by −1.13, +0.49, −0.24, +0.11°, it now settles (less than 0.03°). **The aids**: the table of "The steering aids".

### The sound of the wheels

The chassis sounds ("The sounds of the chassis", above) hear the brick's real wheels. At each 1 ms substep (`substepCount`, `substepWheel`) it fills one `ChassisWheel` per wheel (chassis_drive.hpp): the contact in the car's acoustic frame (on the ground, at the middle of its length), the load, the slip velocities in the contact patch, longitudinal (r·Ω − v_x) and lateral (−v_y), the peripheral speed r·Ω, the loaded radius, the ground and the wheel's place on its relief (the distance rolled), the compression bump-stop force, that of the damper and of dry friction (averaged since the start of the step), the damper at the speed it works at, the unsprung mass and the tyre and spring rates, and the combined slip over that of the peak (s/s_M, TMeasy, at this load and grip); the tread depth keeps the sounds' default (8 mm, assumed). `Vehicle::soundDrive` puts them in `SoundDrive` (`hasChassis`, `chassis`, at the last substep, with `ChassisDrive::speedMs`), alongside what the model returns: `EngineSound::apply` makes them heard, in the command-line scenarios too. At 60 km/h, rubbing adds 6 dB(A) to rolling between 0 and 0.73 g, and the squeal, born at 0.76 g, 7 more at the limit (behind the car); listening remains to be done.

### The command line

`revforge-render --preset city_14 --scenario skidpad|step-steer|brake|slalom` drives the brick on the reference chassis (or under the test host, `--host on`, at `--host-hz`), the sound following its model as usual, and writes its measurements and what it costs. `--tyre touring|summer|sport|semislick`, `--abs`, `--esp`, `--tcs on|off`, `--kmh`, `--steer-deg`, and `--body` for the body style. The chassis sound follows the real wheels there. Four fingerprints (`golden_vehicle_*`) and the city car's braking distance (`vehicle_brake_distance`) hold them.

### The cost

Measured on the development machine: **91 µs per 1/60 s step** for one car, under the test host, i.e. 5.4 µs per 1 ms substep (four tyres, suspension, body, and the driveline with the engine, its thermal model and its logic); 54 µs per 1/120 s step. A game that runs ten cars at 60 Hz spends less than a millisecond per frame on it.

### What is assumed, and what is missing

- Assumed: s_xS = 0.5, the extrapolation beyond 2·F_N, the load indices of the study's sizes, each body style's tyre shape (by its aspect ratio), the trail's slips scaled by λ, the kerb's relief, the f_R of grass and of the gravel trap, the suspensions by class, the steering compliance between two published ranges, the roll steer of the twist-beam axle, the rigid axle without compliance, the damping apart from the Volvo, the Civic and the Minx, the dry friction of the double wishbone and of the van, its characteristic displacement (0.5 mm), the anti-dive of the rigid axle and of the van, the van's camber, the bump-stop law, the rebound stop, the tyre's unloaded radius (r_D + deflection/3, Rill from memory), the ABS slip thresholds, its 90 % reapply and its growth, brake-based slip control, the ESP thresholds and gain, the centre of pressure, the keyboard's demand rates, the stick's power, the Astra's steering ratio, the cone spacing of ISO 3888-2.
- The tyre: three sets from software vendors and a single recent tyre, with no published lateral rig-to-road ratio; λ_μ is the same longitudinally and laterally, while the measured ratios between classes differ (1.05 to 1.15 under braking, 1.06 to 1.10 on the skidpad); μ_x drops by 6 % from 20 to 64 km/h (NHTSA), which the model does not have.
- The Pacejka tyre (`tyre.hpp`) has since taken the coefficients of the same TNO example ("The tyre law"): with the TNO shape (the 1980s car), the two laws describe the same tyre at 4 kN, within 10 % driving; the other body styles have another lateral shape. They remain two equations.
- No inflation pressure, no temperature, no wear of the tyre; no wet, no snow; no enveloping of a short obstacle; the height map is held flat during the host's step.
- Caster and kingpin inclination do not change camber under steering; the roll centres do not migrate; the lateral inertia of the corners acts at the wheel centre, not along the arms.
- The steering assistance is a single map for all cars, not tuned; the tyre pivoting on the spot does not resist, so the effort at a standstill is too low. The engine does not reduce its torque when the ESP brakes. The handbrake, sized for a 20 % slope, does not lock the rear on dry ground.
- The brick is exposed by the C interface (`revforge_vehicle_*`, `revforge_terrain_*`), its WebAssembly and the npm package (`RevforgeVehicle`), and drives in the test track (`examples/web/track.html`, docs/integration.md); not by the site. Listening to its renders remains to be done.
