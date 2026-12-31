/**
 * Les flammes d'une détonation à la sortie de l'échappement : du gaz riche qui finit de brûler à l'air. Une flamme naît d'une détonation du
 * simulateur (`Telemetry.pops`), jamais d'un minuteur, et sa taille de l'énergie que cette ligne laisse sortir. Le jet s'arrête dans l'air
 * en s'élargissant, refroidit du jaune pâle au rouge, et le sillage de la voiture l'emporte. Rien n'alloue ; le dessin est dans `effects.ts`.
 *
 * Une vraie détonation brûle quelques centièmes de seconde : à l'écran, elle est `FLAME_SLOW` fois plus lente, le temps de la voir.
 * Repère : l'axe x dans le sens du jet, à partir de la sortie, l'axe y vers le haut, en mètres ; le temps est celui de l'écran.
 */
import { GasRandom } from './gasRandom';

export const MAX_FLAMES = 180;
export const FLAME_SLOW = 3;
/** Ce que laisse sortir une ligne sport (J) : la flamme de référence. */
const REFERENCE_J = 90;
const BURST_S = 0.075;
const BURST_PARTS = 34;
const JET_MS = 8.5;
const DRAG_S = 0.1;

export class ExhaustFlames {
  /** Entrées : vitesse de la voiture (m/s), rayon de la sortie (m). */
  speedMs = 0;
  mouth = 0.03;

  /** Force du jet en cours (0 à 1) : la base bleue à la sortie. */
  jet = 0;
  /** Nombre de flammes depuis le début : une par détonation. */
  bursts = 0;
  alive = 0;
  readonly x = new Float32Array(MAX_FLAMES);
  readonly y = new Float32Array(MAX_FLAMES);
  readonly r = new Float32Array(MAX_FLAMES);
  /** Vitesse le long du jet (m/s) : la flamme s'étire d'autant. */
  readonly vx = new Float32Array(MAX_FLAMES);
  readonly vy = new Float32Array(MAX_FLAMES);
  /** Part de sa vie déjà brûlée (0 à 1) : sa couleur. */
  readonly burnt = new Float32Array(MAX_FLAMES);
  private readonly life = new Float32Array(MAX_FLAMES);
  private left = 0;
  private power = 1;
  private due = 0;
  private random = new GasRandom(0xf1a3e);

  clear(): void {
    this.alive = 0;
    this.left = 0;
    this.jet = 0;
    this.due = 0;
  }

  /** Une détonation de `joules` à la sortie. */
  burst(joules: number): void {
    this.bursts++;
    this.power = Math.sqrt(joules / REFERENCE_J) * (0.8 + 0.4 * this.random.next());
    this.left = BURST_S * (0.8 + 0.4 * this.random.next());
  }

  /** Avance de `seconds` secondes à l'écran. */
  advance(seconds: number): void {
    this.move(seconds);
    if (this.left <= 0) {
      this.jet = Math.max(0, this.jet - seconds / 0.05);
      return;
    }
    this.jet = Math.min(1, this.left / BURST_S + 0.3);
    const burning = Math.min(seconds, this.left);
    this.left -= seconds;
    this.due += (BURST_PARTS / BURST_S) * burning;
    while (this.due >= 1) {
      this.due -= 1;
      this.emit(burning);
    }
  }

  private emit(seconds: number): void {
    if (this.alive >= MAX_FLAMES) return;
    const random = this.random;
    const k = this.alive++;
    const power = this.power;
    // De −1 à 1 en travers de la sortie : le milieu du jet va plus vite que ses bords, et brûle plus longtemps.
    const across = random.next() + random.next() - 1;
    const core = 1 - 0.55 * Math.abs(across);
    const speed = JET_MS * power * core * (0.45 + 0.75 * random.next());
    this.vx[k] = speed;
    this.vy[k] = speed * (0.1 * across + 0.07 * (random.next() - 0.5));
    this.x[k] = speed * seconds * random.next();
    this.y[k] = 0.7 * this.mouth * across;
    this.r[k] = this.mouth * (0.7 + 0.5 * random.next());
    this.life[k] = (0.09 + 0.13 * random.next() * core) * (0.65 + 0.35 * power);
    this.burnt[k] = 0;
  }

  private move(seconds: number): void {
    const { x, y, r, vx, vy, burnt, life } = this;
    const keep = Math.exp(-seconds / DRAG_S);
    // L'air derrière la voiture est en partie entraîné par elle : la flamme ne reçoit qu'un quart de sa vitesse, au ralenti de la flamme.
    const wake = Math.min(3, (0.25 * this.speedMs) / FLAME_SLOW);
    let kept = 0;
    for (let k = 0; k < this.alive; k++) {
      const done = burnt[k] + seconds / life[k];
      if (done >= 1) continue;
      const along = wake + (vx[k] - wake) * keep;
      const climb = vy[k] * keep + 1.6 * seconds;
      x[kept] = x[k] + along * seconds;
      y[kept] = y[k] + climb * seconds;
      // Elle s'élargit en brûlant, puis se défait par les bords.
      r[kept] = r[k] + (0.42 - 0.5 * done) * seconds;
      vx[kept] = along;
      vy[kept] = climb;
      burnt[kept] = done;
      life[kept] = life[k];
      kept++;
    }
    this.alive = kept;
  }
}
