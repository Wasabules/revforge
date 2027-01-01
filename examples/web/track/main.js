// La piste d'essai de Revforge : la brique véhicule et son châssis de référence, dans le WebAssembly, sur la carte de hauteurs de la
// piste, sans moteur de jeu ; la physique dans la page à pas fixe (1/120 s, un accumulateur la découple de l'affichage), le son dans
// un AudioWorklet qui suit chaque état (mode découplé), l'écoute à la caméra. Voir docs/integration.md, « La piste d'essai ».
import * as THREE from 'three';
import { GROUNDS, Revforge, compileRevforge, createRevforgeNode, wasmBytes } from 'revforge';

import { CarModel } from './car.js';
import { CAMERA_MODES, CameraRig } from './cameras.js';
import { Controls } from './input.js';
import { SPAWNS, heightMap, patches } from './layout.js';
import { PhysicsOverlay } from './overlay.js';
import { TrackScene } from './scene.js';
import { fixed, i18n, presetName, t, translatePage } from './i18n.js';

const STEP = 1 / 120;
const PRESETS = ['hot_hatch_turbo', 'city_14', 'inline_six', 'flat_six', 'v8_cross_plane', 'v10_open', 'retro_coupe', 'diesel_four', 'electric', 'twin_rotor_13',
  'bike_four', 'bike_crossplane', 'bike_supercharged', 'formula_v6', 'formula_v10', 'scooter_50', 'sedan_16v', 'sedan_record'];
const BODIES = ['car', 'city', 'compact', 'coupe', 'supercar', 'van', 'retro', 'motorcycle', 'formula', 'scooter', 'sedan'];
const TYRES = ['body', 'touring', 'summer', 'sport', 'semislick', 'drag', 'slick'];
const ZONES = ['start', 'slalom', 'skidpad', 'braking', 'surfaces'];

const $ = (id) => document.getElementById(id);

// ── Le repère : la physique a z vers le haut, three.js y ──
const unrotate = (q, v) => {
  // v + 2·u × (u × v + w·v), u la partie vectorielle de l'inverse.
  const [w, x, y, z] = q;
  const ux = -x, uy = -y, uz = -z;
  const tx = uy * v[2] - uz * v[1] + v[0] * w;
  const ty = uz * v[0] - ux * v[2] + v[1] * w;
  const tz = ux * v[1] - uy * v[0] + v[2] * w;
  return [v[0] + 2 * (uy * tz - uz * ty), v[1] + 2 * (uz * tx - ux * tz), v[2] + 2 * (ux * ty - uy * tx)];
};
const physOf = (v) => [v.x, -v.z, v.y];

function slerp(a, b, s) {
  let dot = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
  const sign = dot < 0 ? -1 : 1;
  dot *= sign;
  if (dot > 0.9995) {
    const out = a.map((v, i) => v + (sign * b[i] - v) * s);
    const n = Math.hypot(...out);
    return out.map((v) => v / n);
  }
  const theta = Math.acos(dot);
  const sa = Math.sin((1 - s) * theta) / Math.sin(theta), sb = (sign * Math.sin(s * theta)) / Math.sin(theta);
  return a.map((v, i) => sa * v + sb * b[i]);
}

/**
 * Ce que coûte chaque image, sur les deux dernières secondes : la moyenne et le pire. `steps` : le travail est rapporté à une image de
 * 60 Hz (deux pas de physique), pour que le chiffre ne dépende pas de la cadence de l'écran.
 */
class Meter {
  constructor(stepsPerFrame = 0) {
    this.samples = [];
    this.stepsPerFrame = stepsPerFrame;
  }
  add(now, ms, steps = 1) {
    this.samples.push([now, ms, steps]);
    while (this.samples.length && now - this.samples[0][0] > 2000) this.samples.shift();
  }
  get mean() {
    const ms = this.samples.reduce((s, [, v]) => s + v, 0);
    if (!this.stepsPerFrame) return this.samples.length ? ms / this.samples.length : 0;
    const steps = this.samples.reduce((s, [, , n]) => s + n, 0);
    return steps ? (ms / steps) * this.stepsPerFrame : 0;
  }
  get worst() {
    return this.samples.reduce((m, [, v, n]) => Math.max(m, this.stepsPerFrame && n ? (v / n) * this.stepsPerFrame : v), 0);
  }
}

async function main() {
  // ── La physique : un module dans la page ; ses octets servent aussi au worklet ──
  const bytes = await wasmBytes();
  const revforge = new Revforge(await compileRevforge(bytes));
  const names = Object.fromEntries(revforge.presets().map((p) => [p.id, p.name]));
  const terrain = revforge.createHeightTerrain({ ...heightMap(), surface: 'grass' });
  for (const p of patches()) terrain.addPatch(p.x0, p.x1, p.y0, p.y1, p.ground);

  const settings = { preset: 'hot_hatch_turbo', body: 'car', tyre: 'body', manual: false, reverse: false, assist: true, zone: 'start', volume: 0.7, physics: false };
  const vehicle = revforge.createVehicle({ preset: settings.preset });

  // ── La scène ──
  const canvas = $('view');
  // Un tampon de profondeur logarithmique : les revêtements, à quelques millimètres du sol, ne scintillent pas au loin.
  const renderer = new THREE.WebGLRenderer({ canvas, antialias: true, powerPreference: 'high-performance', logarithmicDepthBuffer: true });
  renderer.setPixelRatio(Math.min(window.devicePixelRatio, 2));
  renderer.shadowMap.enabled = true;
  renderer.shadowMap.type = THREE.PCFShadowMap;
  const track = new TrackScene();
  const camera = new THREE.PerspectiveCamera(60, 1, 0.05, 2000);
  const rig = new CameraRig(camera, canvas);
  let car = new CarModel(track.scene, vehicle.mount);
  const overlay = new PhysicsOverlay($('overlay'));
  const controls = new Controls(window);

  function resize() {
    const w = window.innerWidth, h = window.innerHeight;
    renderer.setSize(w, h, false);
    camera.aspect = w / h;
    camera.updateProjectionMatrix();
    overlay.resize(w, h, Math.min(window.devicePixelRatio, 2));
  }
  window.addEventListener('resize', resize);
  resize();

  // ── L'état de la voiture entre deux pas : de quoi interpoler l'image ──
  let out = vehicle.output();
  let previous = { position: out.body.position, orientation: out.body.orientation };
  let carState = vehicle.carState();

  function place(zone) {
    const s = SPAWNS[zone];
    const h = s.heading / 2;
    const body = { position: [s.x, s.y, vehicle.mount.rideHeightM + terrain.height(s.x, s.y)], orientation: [Math.cos(h), 0, 0, Math.sin(h)], velocity: [0, 0, 0], angularVelocity: [0, 0, 0] };
    vehicle.place(body);
    out = vehicle.output(out);
    previous = { position: out.body.position, orientation: out.body.orientation };
    overlay.clear();
    rig.jump();
  }

  function applyCar() {
    vehicle.configure({ preset: settings.preset, body: settings.body, tyre: settings.tyre });
    car.dispose();
    car = new CarModel(track.scene, vehicle.mount);
    place(settings.zone);
  }

  // ── Le son : au premier geste, un AudioWorklet qui ne fait que le son, nourri par la physique de la page ──
  let sound = null;
  let analyser = null;
  let starting = false;
  async function startSound() {
    if (sound || starting) return;
    starting = true;
    try {
      const context = new AudioContext({ sampleRate: 48000, latencyHint: 'interactive' });
      await context.resume();
      const node = await createRevforgeNode(context, { mode: 'sound', wasm: bytes, measure: true });
      analyser = context.createAnalyser();
      analyser.fftSize = 2048;
      node.connect(analyser);
      analyser.connect(context.destination);
      node.setVolume(settings.volume);
      sound = node;
      $('start-sound').hidden = true;
      rig.jump();
    } finally {
      starting = false;
    }
  }
  for (const type of ['pointerdown', 'keydown']) window.addEventListener(type, () => startSound(), { capture: true });

  // ── Les réglages ──
  function fillSelects() {
    const fill = (select, values, label, current) => {
      select.replaceChildren(...values.map((v) => new Option(label(v), v, false, v === current)));
    };
    fill($('preset'), PRESETS, (id) => presetName(id, names[id] ?? id), settings.preset);
    fill($('body'), BODIES, (b) => t(`body.${b}`), settings.body);
    fill($('tyre'), TYRES, (k) => t(`tyre.${k}`), settings.tyre);
    fill($('zone'), ZONES, (z) => t(z === 'surfaces' ? 'zone.surfaces' : `zone.${z}`), settings.zone);
    $('hud-abs').textContent = t('ov.abs');
    $('hud-tcs').textContent = t('ov.tcs');
    $('hud-esp').textContent = t('ov.esp');
  }
  function retranslate() {
    translatePage();
    fillSelects();
    track.relabel();
  }
  i18n.onChange(retranslate);
  retranslate();

  $('preset').addEventListener('change', (e) => {
    settings.preset = e.target.value;
    applyCar();
  });
  $('body').addEventListener('change', (e) => {
    settings.body = e.target.value;
    applyCar();
  });
  $('tyre').addEventListener('change', (e) => {
    settings.tyre = e.target.value;
    applyCar();
  });
  $('gearbox').addEventListener('change', (e) => {
    settings.manual = e.target.value === 'manual';
    vehicle.setManual(settings.manual);
  });
  const aids = () => ({ abs: $('aid-abs').checked, traction: $('aid-tcs').checked, stability: $('aid-esp').checked });
  for (const id of ['aid-abs', 'aid-tcs', 'aid-esp']) $(id).addEventListener('change', () => (vehicle.aids = aids()));
  $('aid-steer').addEventListener('change', (e) => {
    settings.assist = e.target.checked;
    vehicle.setSteeringAssist(settings.assist);
  });
  $('zone').addEventListener('change', (e) => {
    settings.zone = e.target.value;
    place(settings.zone);
    e.target.blur();
  });
  $('reset').addEventListener('click', () => place(settings.zone));
  $('lang').addEventListener('click', () => i18n.set(i18n.lang === 'fr' ? 'en' : 'fr'));
  $('volume').addEventListener('input', (e) => {
    settings.volume = Number(e.target.value);
    sound?.setVolume(settings.volume);
  });
  $('physics').addEventListener('change', (e) => (overlay.visible = e.target.checked));
  const cameraButtons = [...document.querySelectorAll('[data-camera]')];
  const showCamera = () => cameraButtons.forEach((b) => b.setAttribute('aria-pressed', String(b.dataset.camera === rig.mode)));
  cameraButtons.forEach((b) => b.addEventListener('click', () => {
    rig.setMode(b.dataset.camera);
    showCamera();
  }));
  showCamera();
  // Les listes et les boutons ne gardent pas le clavier : il conduit la voiture.
  for (const el of document.querySelectorAll('.panel select, .panel input')) el.addEventListener('change', () => el.blur());
  for (const el of document.querySelectorAll('.panel button')) el.addEventListener('click', () => el.blur());

  function handle(event) {
    if (event === 'shiftUp' && settings.manual) vehicle.shift(1);
    else if (event === 'shiftDown' && settings.manual) vehicle.shift(-1);
    else if (event === 'reverse' && !settings.manual) {
      settings.reverse = !settings.reverse;
      vehicle.setSelector(settings.reverse ? 'reverse' : 'drive');
    } else if (event === 'camera') {
      rig.next();
      showCamera();
    } else if (event === 'physics') {
      overlay.visible = !overlay.visible;
      $('physics').checked = overlay.visible;
    } else if (event === 'reset') place(settings.zone);
  }

  // ── La boucle : la physique à pas fixe, l'image à la cadence de l'écran ──
  const physicsMeter = new Meter(1 / 60 / STEP), renderMeter = new Meter();
  let accumulator = 0;
  let last = performance.now();
  let hudAt = 0;
  let wallTime = 0;
  const commands = { steeringWheelRad: 0, throttle: 0, brake: 0, handbrake: 0 };

  let fallenS = 0;
  function stepPhysics() {
    previous = { position: out.body.position, orientation: out.body.orientation };
    // Les aides de la brique : le stick ou les touches deviennent un angle de volant (coupées : droit au bout de course).
    commands.steeringWheelRad = controls.keyed && settings.assist ? vehicle.assistKeys(controls.key, STEP) : vehicle.assistSteering(controls.steer, STEP);
    commands.throttle = controls.throttle;
    commands.brake = controls.brake;
    commands.handbrake = controls.handbrake;
    vehicle.stepAlone(STEP, commands, terrain);
    out = vehicle.output(out);
    // Une moto tombée ne se relève pas seule : on la remet debout, là où la zone commence.
    fallenS = out.rider?.fallen ? fallenS + STEP : 0;
    sound?.follow(vehicle);
    const [along, across] = planeAcceleration(out);
    overlay.record(out.time, { steering: out.steeringWheelRad / (vehicle.mount.maxSteerRad * vehicle.mount.steeringRatio), throttle: commands.throttle, brake: commands.brake, gear: carState.gear, along, across });
  }

  /** L'accélération de la caisse dans le plan du sol, en g : en avant, à gauche. */
  function planeAcceleration(o) {
    const [w, x, y, z] = o.body.orientation;
    let fx = 1 - 2 * (y * y + z * z), fy = 2 * (x * y + w * z);
    const n = Math.hypot(fx, fy) || 1;
    fx /= n;
    fy /= n;
    const a = o.acceleration;
    return [(a[0] * fx + a[1] * fy) / 9.81, (-a[0] * fy + a[1] * fx) / 9.81];
  }

  function frame(now) {
    const dt = Math.min((now - last) / 1000, 0.1);
    last = now;
    wallTime += dt;
    controls.update(dt, wallTime);
    for (const event of controls.take()) handle(event);
    $('pad').hidden = controls.gamepad === null;

    const physicsStart = performance.now();
    accumulator += dt;
    let steps = 0;
    while (accumulator >= STEP) {
      stepPhysics();
      accumulator -= STEP;
      steps++;
    }
    if (fallenS > 2.5) {
      fallenS = 0;
      place(settings.zone);
    }
    carState = vehicle.carState();
    if (steps > 0) physicsMeter.add(now, performance.now() - physicsStart, steps);

    const renderStart = performance.now();
    const alpha = accumulator / STEP;
    const p = previous.position.map((v, i) => v + (out.body.position[i] - v) * alpha);
    const q = slerp(previous.orientation, out.body.orientation, alpha);
    car.update(p, q, out, rig.mode === 'cabin');
    track.follow(car.group.position);
    const seat = vehicle.mount.seat, off = vehicle.mount.acousticOffset;
    const cut = rig.update(dt, { position: car.group.position, quaternion: car.group.quaternion, length: vehicle.mount.bodyLengthM, seat: new THREE.Vector3(seat[0] - off[0], seat[2] - off[2], -(seat[1] - off[1])) });
    renderer.render(track.scene, camera);
    // L'écoute suit la caméra : sa place et son regard dans le repère du son de la voiture, à la durée de l'image (le vrai Doppler) ;
    // un saut de caméra, en fondu.
    if (sound) {
      const rel = unrotate(q, physOf(camera.position).map((v, i) => v - p[i]));
      const look = unrotate(q, physOf(new THREE.Vector3(0, 0, -1).applyQuaternion(camera.quaternion)));
      const head = unrotate(q, physOf(new THREE.Vector3(0, 1, 0).applyQuaternion(camera.quaternion)));
      sound.setListenerPose({ position: rel.map((v, i) => v + off[i]), forward: look, up: head, seconds: cut ? 0 : dt });
    }
    const speedKmh = Math.hypot(...out.body.velocity) * 3.6;
    const yawRate = unrotate(out.body.orientation, out.body.angularVelocity)[2];
    const [along, across] = planeAcceleration(out);
    overlay.draw({ out, mount: vehicle.mount, time: out.time, along, across, yawRate, speedKmh, rpm: carState.rpm, gears: carState.gears, aids: vehicle.aids, lockDeg: (vehicle.mount.maxSteerRad * vehicle.mount.steeringRatio * 180) / Math.PI });
    renderMeter.add(now, performance.now() - renderStart);

    if (now - hudAt > 66) {
      hudAt = now;
      updateHud(speedKmh);
    }
    requestAnimationFrame(frame);
  }

  function updateHud(speedKmh) {
    $('speed').textContent = fixed(speedKmh, 0);
    $('rpm').textContent = fixed(carState.rpm, 0);
    $('gear').textContent = carState.gear < 0 ? t('hud.reverse') : carState.gear === 0 ? t('hud.neutral') : String(carState.gear);
    $('hud-abs').classList.toggle('on', out.abs);
    $('hud-tcs').classList.toggle('on', out.traction);
    $('hud-esp').classList.toggle('on', out.stability);
    const grounds = [...new Set(out.wheels.filter((w) => w.contact).map((w) => t(`ground.${GROUNDS[w.surface]}`)))];
    $('surface').textContent = grounds.join(' · ') || '—';
    const s = sound?.stats;
    $('perf').textContent = `${t('perf.physics')} ${fixed(physicsMeter.mean, 2)} ${t('perf.frame60')} · ${t('perf.render')} ${fixed(renderMeter.mean, 1)} ${t('perf.ms')}` + (s ? ` · ${t('perf.sound')} ${fixed(s.load * 100, 1)} ${t('perf.load')}` : '');
  }

  // Les essais (examples/web/tests) : une commande imposée, l'état, ce que coûte chaque image, et le niveau du son.
  window.__track = {
    setScript(script) {
      controls.script = script;
    },
    setCamera(mode) {
      if (CAMERA_MODES.includes(mode)) rig.setMode(mode);
      showCamera();
    },
    setPhysics(visible) {
      overlay.visible = visible;
      $('physics').checked = visible;
    },
    goto(zone) {
      settings.zone = zone;
      $('zone').value = zone;
      place(zone);
    },
    startSound,
    state() {
      const [w, x, y, z] = out.body.orientation;
      return {
        time: out.time,
        position: out.body.position,
        heading: Math.atan2(2 * (w * z + x * y), 1 - 2 * (y * y + z * z)),
        speedKmh: Math.hypot(...out.body.velocity) * 3.6,
        rpm: carState.rpm,
        gear: carState.gear,
        steeringWheelRad: out.steeringWheelRad,
        lean: out.rider?.lean ?? null,
        surfaces: out.wheels.map((wheel) => GROUNDS[wheel.surface]),
        loads: out.wheels.map((wheel) => wheel.loadN),
        aids: { abs: out.abs, traction: out.traction, stability: out.stability },
      };
    },
    perf() {
      // La physique : par image de 60 Hz (deux pas de 1/120 s, avec la lecture des sorties et l'envoi au worklet) ; le rendu : par image.
      return { physicsMs: physicsMeter.mean, physicsWorstMs: physicsMeter.worst, renderMs: renderMeter.mean, renderWorstMs: renderMeter.worst, sound: sound?.stats ?? null };
    },
    soundRms() {
      if (!analyser) return 0;
      const data = new Float32Array(analyser.fftSize);
      analyser.getFloatTimeDomainData(data);
      return Math.sqrt(data.reduce((s, v) => s + v * v, 0) / data.length);
    },
    overlayVisible: () => overlay.visible,
  };

  place(settings.zone);
  $('loading').hidden = true;
  requestAnimationFrame(frame);
}

main().catch((error) => {
  console.error(error);
  const loading = $('loading');
  loading.hidden = false;
  loading.textContent = `${t('error.load')} : ${error.message}`;
});
