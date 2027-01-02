// Le processeur d'AudioWorklet de Revforge : JavaScript pur, sans import, comme celui du site (web/public/worklet.js).
// Mode 'car' : toute la voiture ici, physique comprise, avancée du temps de chaque bloc (le site, au bit près).
// Mode 'sound' : le son seul, nourri par la physique de la page (`RevforgeNode.follow`, une voiture ou un véhicule, châssis
// compris), en octets, à la cadence de la physique ; il rejoint chaque état en ligne droite. Sans SharedArrayBuffer : de simples
// messages. `measure` : une fois par seconde, ce que coûte le rendu (message 'stats').
const STATE_BYTES = 120;
const POSE_BYTES = 56;
const INPUT_BYTES = 48;

function utf8(text) {
  const out = [];
  for (const char of text) {
    const c = char.codePointAt(0);
    if (c < 0x80) out.push(c);
    else if (c < 0x800) out.push(0xc0 | (c >> 6), 0x80 | (c & 63));
    else if (c < 0x10000) out.push(0xe0 | (c >> 12), 0x80 | ((c >> 6) & 63), 0x80 | (c & 63));
    else out.push(0xf0 | (c >> 18), 0x80 | ((c >> 12) & 63), 0x80 | ((c >> 6) & 63), 0x80 | (c & 63));
  }
  return new Uint8Array(out);
}

class RevforgeProcessor extends AudioWorkletProcessor {
  constructor(options) {
    super();
    const o = options.processorOptions;
    try {
      const module = new WebAssembly.Module(o.wasm);
      this.rf = new WebAssembly.Instance(module, {}).exports;
      this.rf._initialize?.();
      this.mode = o.mode;
      this.scratch = this.rf.revforge_wasm_alloc(64 + STATE_BYTES);
      this.error = this.rf.revforge_wasm_alloc(268);
      if (this.mode === 'car') {
        this.handle = this.create(o, (id) => this.rf.revforge_car_create(id, sampleRate, this.error), (t, n) => this.rf.revforge_car_create_json(t, n, sampleRate, this.error));
        this.voice = this.rf.revforge_car_sound(this.handle);
        if (o.conditions) this.conditions(o.conditions);
      } else {
        this.voice = this.create(o, (id) => this.rf.revforge_sound_create(id, sampleRate, this.error), (t, n) => this.rf.revforge_sound_create_json(t, n, sampleRate, this.error));
      }
    } catch (error) {
      this.port.postMessage({ type: 'error', message: String(error) });
      this.rf = null;
      return;
    }
    this.left = this.rf.revforge_wasm_alloc(128 * 4);
    this.right = this.rf.revforge_wasm_alloc(128 * 4);
    this.around = options.numberOfOutputs > 1 && this.mode === 'sound' ? this.rf.revforge_wasm_alloc(128 * 4) : 0;
    this.every = Math.round(sampleRate / (o.telemetryHz || 30));
    // Le coût du rendu : `performance` n'existe pas dans un AudioWorklet, et `Date.now()` compte en millisecondes ; sommé sur une
    // seconde de blocs dont la phase ne suit pas l'horloge, il donne pourtant la bonne moyenne.
    this.measure = o.measure === true;
    this.spentMs = 0;
    this.spentFrames = 0;
    this.worstMs = 0;
    this.untilState = 0;
    this.pops = 0;
    this.port.onmessage = ({ data }) => this.command(data);
    this.port.postMessage({ type: 'ready' });
  }

  /** Un texte UTF-8 fini par un zéro, dans le module : TextEncoder n'existe pas partout dans un AudioWorklet. */
  text(text) {
    const bytes = utf8(`${text}\0`);
    const pointer = this.rf.revforge_wasm_alloc(bytes.length);
    new Uint8Array(this.rf.memory.buffer, pointer, bytes.length).set(bytes);
    return [pointer, bytes.length - 1];
  }

  create(o, byPreset, byJson) {
    let handle;
    if (o.json) {
      const [pointer, length] = this.text(o.json);
      handle = byJson(pointer, length);
      this.rf.revforge_wasm_free(pointer);
    } else if (o.preset) {
      const [pointer] = this.text(o.preset);
      handle = byPreset(pointer);
      this.rf.revforge_wasm_free(pointer);
    } else {
      handle = byPreset(0);
    }
    if (!handle) {
      const bytes = new Uint8Array(this.rf.memory.buffer, this.error + 12, 256);
      throw new Error(String.fromCharCode(...bytes.subarray(0, bytes.indexOf(0))));
    }
    return handle;
  }

  conditions(c) {
    const start = { warm: 0, cold: 1, half_hour: 2, two_hours: 3 };
    this.rf.revforge_car_set_conditions(this.handle, c.ambientC ?? 20, c.altitudeM ?? 0, typeof c.start === 'string' ? start[c.start] : (c.start ?? 0));
  }

  bytes(buffer, call) {
    const view = new Uint8Array(buffer);
    const pointer = this.rf.revforge_wasm_alloc(view.length);
    new Uint8Array(this.rf.memory.buffer, pointer, view.length).set(view);
    call(this.voice, pointer, view.length);
    this.rf.revforge_wasm_free(pointer);
  }

  command(m) {
    const rf = this.rf;
    const car = this.handle;
    switch (m.type) {
      case 'driver': if (car) rf.revforge_car_set_driver(car, m.driver); break;
      case 'controls': if (car) rf.revforge_car_set_controls(car, m.throttle, m.brake, m.clutch); break;
      case 'manual': if (car) rf.revforge_car_set_transmission(car, m.manual ? 1 : 0); break;
      case 'shift': if (car) rf.revforge_car_shift(car, m.direction); break;
      case 'shiftMode': if (car) rf.revforge_car_set_shift_mode(car, m.mode); break;
      case 'crank': if (car) rf.revforge_car_crank(car); break;
      case 'releaseKey': if (car) rf.revforge_car_release_key(car); break;
      case 'conditions': if (car) this.conditions(m.conditions); break;
      case 'configure': {
        if (!car) break;
        const [pointer, length] = this.text(m.json ?? m.preset);
        if (m.json) rf.revforge_car_configure_json(car, pointer, length, this.error);
        else rf.revforge_car_configure(car, pointer, this.error);
        rf.revforge_wasm_free(pointer);
        break;
      }
      case 'volume': rf.revforge_sound_set_volume(this.voice, m.volume); break;
      case 'mix': for (const [part, gain] of m.mix) rf.revforge_sound_set_mix(this.voice, part, gain); break;
      case 'perspective': rf.revforge_sound_set_perspective(this.voice, m.share); break;
      case 'detail': rf.revforge_sound_set_detail(this.voice, m.detail); break;
      case 'listener': rf.revforge_sound_set_listener(this.voice, m.listener); break;
      case 'pose': {
        const view = new DataView(rf.memory.buffer, this.scratch, POSE_BYTES);
        const p = m.pose;
        view.setUint32(0, POSE_BYTES, true);
        for (let i = 0; i < 3; i++) {
          view.setFloat32(4 + 4 * i, p.position?.[i] ?? 0, true);
          view.setFloat32(16 + 4 * i, p.forward?.[i] ?? 0, true);
          view.setFloat32(28 + 4 * i, p.up?.[i] ?? (i === 2 ? 1 : 0), true);
        }
        view.setFloat32(40, p.seconds ?? 0, true);
        view.setFloat64(48, p.time ?? 0, true);
        rf.revforge_sound_set_listener_pose(this.voice, this.scratch);
        break;
      }
      case 'setup': this.bytes(m.bytes, rf.revforge_sound_push_setup); break;
      case 'frame': this.bytes(m.bytes, rf.revforge_sound_push_frame); break;
      case 'input': {
        const i = m.input;
        const view = new DataView(rf.memory.buffer, this.scratch, INPUT_BYTES);
        view.setUint32(0, INPUT_BYTES, true);
        view.setUint32(4, (i.cut ? 1 : 0) | (i.cranking ? 2 : 0), true);
        view.setFloat64(8, i.time ?? 0, true);
        view.setFloat32(16, i.rpm ?? 0, true);
        view.setFloat32(20, i.throttle ?? -1, true);
        view.setFloat32(24, i.load ?? 0, true);
        view.setFloat32(28, i.boost ?? 0, true);
        view.setInt32(32, i.gear ?? 0, true);
        view.setFloat32(36, i.clutch ?? 1, true);
        view.setFloat32(40, i.speedMs ?? 0, true);
        view.setFloat32(44, i.wheelSlipMs ?? 0, true);
        rf.revforge_sound_set_input(this.voice, this.scratch);
        break;
      }
      default: break;
    }
  }

  process(_inputs, outputs) {
    const rf = this.rf;
    if (!rf) return false;
    const output = outputs[0];
    const frames = output[0].length;
    const started = this.measure ? Date.now() : 0;
    if (this.mode === 'car') rf.revforge_car_process(this.handle, this.left, this.right, frames);
    else if (this.around) rf.revforge_sound_render_around(this.voice, this.left, this.right, this.around, frames);
    else rf.revforge_sound_render(this.voice, this.left, this.right, frames);
    if (this.measure) this.account(Date.now() - started, frames);
    output[0].set(new Float32Array(rf.memory.buffer, this.left, frames));
    output[1]?.set(new Float32Array(rf.memory.buffer, this.right, frames));
    if (this.around) outputs[1][0].set(new Float32Array(rf.memory.buffer, this.around, frames));
    const pops = rf.revforge_sound_pops(this.voice, this.scratch) >>> 0;
    if (pops !== this.pops) {
      this.pops = pops;
      this.port.postMessage({ type: 'pop', count: pops, force: new DataView(rf.memory.buffer).getFloat32(this.scratch, true) });
    }
    if (this.mode === 'car') {
      this.untilState -= frames;
      if (this.untilState <= 0) {
        this.untilState = this.every;
        this.port.postMessage({ type: 'state', state: this.state() });
      }
    }
    return true;
  }

  account(ms, frames) {
    this.spentMs += ms;
    this.spentFrames += frames;
    if (ms > this.worstMs) this.worstMs = ms;
    if (this.spentFrames < sampleRate) return;
    const seconds = this.spentFrames / sampleRate;
    // Millisecondes de calcul par seconde de son, et la part du temps réel qu'elles prennent.
    this.port.postMessage({ type: 'stats', stats: { msPerSecond: this.spentMs / seconds, load: this.spentMs / (1000 * seconds), worstBlockMs: this.worstMs, blockFrames: frames } });
    this.spentMs = 0;
    this.spentFrames = 0;
    this.worstMs = 0;
  }

  state() {
    const rf = this.rf;
    const at = this.scratch + 64;
    const view = new DataView(rf.memory.buffer, at, STATE_BYTES);
    view.setUint32(0, STATE_BYTES, true);
    rf.revforge_car_get_state(this.handle, at);
    const f = (offset) => view.getFloat32(offset, true);
    const flags = view.getUint32(104, true);
    return {
      time: view.getFloat64(8, true), rpm: f(16), idleRpm: f(20), redlineRpm: f(24), speedMs: f(28),
      gear: view.getInt32(32, true), gears: view.getInt32(36, true), throttle: f(40), load: f(44), boostBar: f(48),
      torqueNm: f(52), powerKw: f(56), clutch: f(60), wheelSlipMs: f(72), turboRpm: f(76), coolantC: f(80), levelDbA: f(100),
      flags, running: (flags & 1) !== 0, cranking: (flags & 2) !== 0, stalled: (flags & 4) !== 0, carSpeedMs: f(108),
    };
  }
}

registerProcessor('revforge', RevforgeProcessor);
