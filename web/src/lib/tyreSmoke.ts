/**
 * La fumée des pneus qui patinent, en vraies grandeurs et en temps réel, comme la voiture et la route : ce n'est pas un décor, elle suit
 * le glissement que calcule la simulation. La gomme chauffe tant qu'elle glisse, fume passé un seuil, et continue le temps de refroidir :
 * un coup d'accélérateur donne un filet, un long patinage un nuage. Chaque bouffée part de l'aire de contact, chassée vers l'arrière par la
 * bande de roulement, puis reste dans l'air pendant que la voiture s'en va. Rien n'alloue ; le dessin est dans `effects.ts`.
 *
 * Repère : l'axe x vers l'avant de la voiture, à partir de l'essieu, l'axe y vers le haut, à partir du sol, en mètres.
 */
import { GasRandom } from './gasRandom';

export const MAX_PUFFS = 220;
/**
 * Un pneu est dimensionné pour sa charge : la force de frottement et la gomme qui chauffe grandissent ensemble, donc l'échauffement ne dépend
 * que du glissement : quelques dizaines de kelvins par mètre glissé pour une peau de moins d'un dixième de millimètre (ordre de grandeur,
 * comme le refroidissement vers la masse du pneu et l'air).
 */
const HEAT_K_PER_M = 34;
const COOL_PER_S = 0.8;
/** Au-dessus de la gomme déjà chaude de rouler : les premières fumées, puis la pleine fumée. */
const SMOKE_FROM_K = 90;
const SMOKE_FULL_K = 260;
const RISE_MAX_K = 420;
/** Une bouffée se dissipe au plus tard à cet âge (s). */
export const PUFF_LIFE_S = 3;
/** Vitesse de montée d'une fumée tiède (m/s), et temps pour que l'air l'arrête (s). */
const RISE_MS = 0.38;
const DRAG_S = 0.35;
const REFERENCE_LOAD_KG = 1500;

export class TyreSmoke {
  /** Entrées, posées avant chaque pas : glissement (m/s, positif quand les roues tournent trop vite), vitesse (m/s), masse (kg), essieux moteurs. */
  slipMs = 0;
  speedMs = 0;
  massKg = REFERENCE_LOAD_KG;
  rear = true;
  front = false;
  /** Rayon du pneu (m) : la fumée qu'il entraîne remonte derrière lui. */
  radius = 0.32;

  /** Échauffement de la peau du pneu (K), et part de la pleine fumée (0 à 1) : lus par les essais. */
  riseK = 0;
  strength = 0;

  alive = 0;
  readonly x = new Float32Array(MAX_PUFFS);
  readonly y = new Float32Array(MAX_PUFFS);
  readonly r = new Float32Array(MAX_PUFFS);
  readonly age = new Float32Array(MAX_PUFFS);
  readonly turn = new Float32Array(MAX_PUFFS);
  /** Ce que la bouffée contient de fumée (m²) : elle s'éclaircit en s'étalant, sans en perdre. */
  readonly mass = new Float32Array(MAX_PUFFS);
  readonly front01 = new Uint8Array(MAX_PUFFS);
  /** 1 : la roue du côté de l'œil, devant la voiture ; 0 : l'autre, derrière elle. */
  readonly near = new Uint8Array(MAX_PUFFS);
  readonly shape = new Uint8Array(MAX_PUFFS);
  private readonly vx = new Float32Array(MAX_PUFFS);
  private readonly vy = new Float32Array(MAX_PUFFS);
  private due = 0;
  private side = 0;
  private random = new GasRandom(0x5eed);

  clear(): void {
    this.alive = 0;
    this.riseK = 0;
    this.strength = 0;
    this.due = 0;
  }

  /** Avance de `seconds` secondes réelles. */
  advance(seconds: number): void {
    const slip = Math.abs(this.slipMs);
    // Sous un demi-mètre par seconde, le pneu glisse comme il glisse toujours un peu : rien ne chauffe.
    const heating = slip > 0.5 ? HEAT_K_PER_M * slip : 0;
    this.riseK = Math.min(RISE_MAX_K, Math.max(0, this.riseK + (heating - COOL_PER_S * this.riseK) * seconds));
    const hot = Math.min(1, Math.max(0, (this.riseK - SMOKE_FROM_K) / (SMOKE_FULL_K - SMOKE_FROM_K)));
    // La gomme arrachée suit la puissance de frottement ; ce qui fume encore après vient de la gomme déjà chaude.
    this.strength = hot * hot * (3 - 2 * hot) * Math.min(1, 0.06 + slip / 9);
    this.move(seconds);
    if (this.strength < 0.02 || (!this.rear && !this.front)) {
      this.due = 0;
      return;
    }
    const rate = 26 + 44 * this.strength;
    this.due += rate * seconds;
    while (this.due >= 1) {
      this.due -= 1;
      this.emit(seconds);
    }
  }

  private emit(seconds: number): void {
    if (this.alive >= MAX_PUFFS) return;
    const random = this.random;
    const k = this.alive++;
    const R = this.radius;
    // À tour de rôle : la roue proche, la roue éloignée, puis l'autre essieu d'une quatre roues motrices.
    this.side = (this.side + 1) & 3;
    this.near[k] = this.side & 1;
    this.front01[k] = this.front && (!this.rear || this.side > 1) ? 1 : 0;
    const surface = Math.max(0, this.slipMs);
    // Une bouffée sur quatre suit le pneu et remonte derrière lui ; les autres filent au ras du sol.
    const lifted = random.next() < 0.25 && surface > 1;
    if (lifted) {
      const angle = 0.4 + 0.7 * random.next();
      const speed = Math.min(1.8, 0.14 * surface);
      this.x[k] = -R * Math.sin(angle);
      this.y[k] = R * (1 - Math.cos(angle));
      this.vx[k] = -speed * Math.cos(angle);
      this.vy[k] = speed * Math.sin(angle);
    } else {
      this.x[k] = -R * (0.15 + 0.3 * random.next());
      this.y[k] = 0.05;
      this.vx[k] = -Math.min(5, 0.3 * surface) * (0.5 + random.next());
      this.vy[k] = 0.1 + 0.4 * random.next();
    }
    // Née quelque part pendant ce pas : à grande vitesse, les bouffées ne forment pas des paquets réguliers.
    this.x[k] -= this.speedMs * seconds * random.next();
    const size = Math.sqrt(Math.min(1.4, this.massKg / REFERENCE_LOAD_KG));
    this.r[k] = (0.08 + 0.05 * random.next() + Math.min(0.1, 0.008 * this.speedMs)) * size;
    this.mass[k] = (0.01 + 0.055 * this.strength) * (0.7 + 0.6 * random.next()) * size * size;
    this.age[k] = 0;
    this.turn[k] = random.next() * 1.2 - 0.6;
    this.shape[k] = Math.floor(random.next() * 4) & 3;
  }

  private move(seconds: number): void {
    const { x, y, r, age, turn, mass, front01, near, shape, vx, vy } = this;
    const keep = Math.exp(-seconds / DRAG_S);
    const lift = 1 - Math.exp(-seconds / 0.9);
    const speed = this.speedMs;
    let kept = 0;
    for (let k = 0; k < this.alive; k++) {
      const older = age[k] + seconds;
      if (older > PUFF_LIFE_S || x[k] < -14) continue;
      const drift = vx[k] * keep;
      const climb = vy[k] + (RISE_MS - vy[k]) * lift;
      // Le tourbillon la fait grandir d'autant plus vite qu'elle file dans l'air, ou dans le sillage de la voiture.
      const stirred = 0.12 + 0.05 * Math.abs(drift) + Math.min(0.25, 0.015 * speed);
      const radius = r[k] + (stirred / (2 * r[k])) * seconds;
      // Dans l'air immobile, la voiture s'éloigne : la fumée reste sur place, donc recule à l'écran.
      x[kept] = x[k] + (drift - speed) * seconds;
      // Le sol la retient : elle s'étale au lieu de passer dessous.
      y[kept] = Math.max(y[k] + climb * seconds, 0.7 * radius);
      r[kept] = radius;
      age[kept] = older;
      turn[kept] = turn[k];
      mass[kept] = mass[k];
      front01[kept] = front01[k];
      near[kept] = near[k];
      shape[kept] = shape[k];
      vx[kept] = drift;
      vy[kept] = climb;
      kept++;
    }
    this.alive = kept;
  }
}
