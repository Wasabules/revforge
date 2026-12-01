// Les commandes de la piste d'essai : le clavier (pédales et volant qui se dosent, comme dans l'exemple minimal) et la manette, par
// l'API Gamepad (gâchettes progressives, stick). Elles rendent une position de stick de −1 à 1 ou une touche, que les aides de la brique
// (`assistSteering`, `assistKeys`) changent en angle de volant ; rien de la physique n'est ici.

const KEYS = {
  throttle: ['ArrowUp', 'KeyW'],
  brake: ['ArrowDown', 'KeyS'],
  left: ['ArrowLeft', 'KeyA'],
  right: ['ArrowRight', 'KeyD'],
  handbrake: ['Space'],
};
const EVENTS = { KeyE: 'shiftUp', KeyQ: 'shiftDown', KeyX: 'reverse', KeyC: 'camera', KeyP: 'physics', KeyR: 'reset' };
// Manette standard : RB, LB, A, B, Y, X, Start.
const PAD_EVENTS = { 5: 'shiftUp', 4: 'shiftDown', 1: 'reverse', 3: 'camera', 2: 'physics', 9: 'reset' };

const toward = (value, target, up, down, dt) => {
  const rate = Math.abs(target) > Math.abs(value) && Math.sign(target) !== -Math.sign(value) ? up : down;
  return value + Math.max(-rate * dt, Math.min(rate * dt, target - value));
};

export class Controls {
  constructor(target = window) {
    this.held = new Set();
    this.events = [];
    this.throttle = 0;
    this.brake = 0;
    this.handbrake = 0;
    this.steer = 0;
    /** La touche de direction (−1, 0 ou 1), et si c'est elle qui commande (le clavier), pour les aides de la brique. */
    this.key = 0;
    this.keyed = false;
    this.padButtons = [];
    this.gamepad = null;
    this.usingPad = false;
    /** Une commande imposée de l'extérieur (essais) : `(t) => ({ throttle, brake, steer, handbrake })`. */
    this.script = null;
    target.addEventListener('keydown', (e) => {
      if (e.target instanceof HTMLSelectElement || e.target instanceof HTMLInputElement) return;
      if (Object.values(KEYS).some((codes) => codes.includes(e.code)) || EVENTS[e.code]) e.preventDefault();
      this.held.add(e.code);
      this.usingPad = false;
      if (!e.repeat && EVENTS[e.code]) this.events.push(EVENTS[e.code]);
    });
    target.addEventListener('keyup', (e) => this.held.delete(e.code));
    target.addEventListener('blur', () => this.held.clear());
    target.addEventListener('gamepadconnected', (e) => (this.gamepad = e.gamepad.index));
    target.addEventListener('gamepaddisconnected', () => {
      this.gamepad = null;
      this.usingPad = false;
    });
  }

  down(name) {
    return KEYS[name].some((code) => this.held.has(code));
  }

  /** Les événements depuis le dernier appel : passages de rapport, caméra, remise en place… */
  take() {
    const events = this.events;
    this.events = [];
    return events;
  }

  /** La manette, lue à chaque image (l'API Gamepad ne prévient pas). */
  pollPad() {
    const pads = navigator.getGamepads?.() ?? [];
    const pad = this.gamepad !== null ? pads[this.gamepad] : [...pads].find((p) => p);
    if (!pad) return null;
    this.gamepad = pad.index;
    const buttons = pad.buttons.map((b) => (typeof b === 'object' ? b.value : b));
    buttons.forEach((value, i) => {
      const was = this.padButtons[i] ?? 0;
      if (value > 0.5 && was <= 0.5 && PAD_EVENTS[i]) this.events.push(PAD_EVENTS[i]);
    });
    this.padButtons = buttons;
    const stick = pad.axes[0] ?? 0;
    const active = buttons.some((v) => v > 0.05) || Math.abs(stick) > 0.15;
    if (active) this.usingPad = true;
    return { throttle: buttons[7] ?? 0, brake: buttons[6] ?? 0, handbrake: buttons[0] ?? 0, steer: -stick };
  }

  /** La commande de cette image : pédales de 0 à 1, volant de −1 (droite) à 1 (gauche). */
  update(dt, time) {
    const pad = this.pollPad();
    if (this.script) {
      const s = this.script(time);
      this.throttle = s.throttle ?? 0;
      this.brake = s.brake ?? 0;
      this.handbrake = s.handbrake ?? 0;
      this.steer = s.steer ?? 0;
      this.key = s.key ?? 0;
      this.keyed = s.key !== undefined;
      return this;
    }
    if (pad && this.usingPad) {
      // La manette : les gâchettes et le stick tels quels ; la zone morte et le gamma sont ceux des aides de la brique.
      this.throttle = pad.throttle;
      this.brake = pad.brake;
      this.handbrake = pad.handbrake;
      this.steer = pad.steer;
      this.keyed = false;
      return this;
    }
    // Le clavier : les pédales montent en un cinquième de seconde ; la touche de direction va telle quelle aux aides de la brique
    // (`assistKeys`), qui en font un virage selon le temps qu'elle est tenue ; aides coupées, le volant va vers sa butée en 0,4 s.
    this.throttle = toward(this.throttle, this.down('throttle') ? 1 : 0, 5, 8, dt);
    this.brake = toward(this.brake, this.down('brake') ? 1 : 0, 5, 8, dt);
    this.handbrake = this.down('handbrake') ? 1 : 0;
    const target = (this.down('left') ? 1 : 0) - (this.down('right') ? 1 : 0);
    this.steer = toward(this.steer, target, 2.5, 4, dt);
    this.key = target;
    this.keyed = true;
    return this;
  }
}
