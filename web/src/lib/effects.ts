/**
 * Le dessin de la fumée des pneus (`tyreSmoke.ts`) et des flammes d'échappement (`exhaustFlames.ts`), partagé par les vues : des images
 * calculées une fois, posées à la place, à la taille et à l'opacité que donne chaque calcul.
 */
import type { ExhaustFlames } from './exhaustFlames';
import { GasRandom } from './gasRandom';
import { PUFF_LIFE_S, type TyreSmoke } from './tyreSmoke';

const PUFF_SIZE = 128;
const PUFF_SHAPES = 4;
const FLAME_SIZE = 64;
const FLAME_LEVELS = 20;

type Rgb = readonly [number, number, number];

/** De la sortie de la flamme à sa fin : le jaune presque blanc des suies les plus chaudes, l'orange, puis le rouge qui s'éteint. */
const FLAME_STOPS: readonly (readonly [number, Rgb])[] = [
  [0, [255, 244, 214]],
  [0.18, [255, 220, 130]],
  [0.42, [255, 158, 48]],
  [0.7, [232, 84, 20]],
  [1, [120, 28, 10]],
];

function canvasOf(size: number): [HTMLCanvasElement, CanvasRenderingContext2D] {
  const canvas = document.createElement('canvas');
  canvas.width = size;
  canvas.height = size;
  return [canvas, canvas.getContext('2d')!];
}

/** Un bruit lissé à plusieurs échelles (0 à 1), sur une grille qui ne se répète pas dans l'image. */
function cloudNoise(random: GasRandom): (x: number, y: number) => number {
  const grid = 32;
  const values = new Float32Array(grid * grid);
  for (let i = 0; i < values.length; i++) values[i] = random.next();
  const at = (x: number, y: number) => values[(x & (grid - 1)) + (y & (grid - 1)) * grid];
  const smooth = (x: number, y: number) => {
    const ix = Math.floor(x);
    const iy = Math.floor(y);
    let fx = x - ix;
    let fy = y - iy;
    fx = fx * fx * (3 - 2 * fx);
    fy = fy * fy * (3 - 2 * fy);
    return (1 - fy) * ((1 - fx) * at(ix, iy) + fx * at(ix + 1, iy)) + fy * ((1 - fx) * at(ix, iy + 1) + fx * at(ix + 1, iy + 1));
  };
  return (x, y) => (smooth(x, y) * 4 + smooth(x * 2 + 7, y * 2 + 3) * 2 + smooth(x * 4 + 13, y * 4 + 5)) / 7;
}

/** Une bouffée : un bord déchiré, un ventre moins dense par endroits, le dessus plus clair que le dessous. */
function puffImage(seed: number, light: Rgb, shade: Rgb): HTMLCanvasElement {
  const [canvas, context] = canvasOf(PUFF_SIZE);
  const image = context.createImageData(PUFF_SIZE, PUFF_SIZE);
  const noise = cloudNoise(new GasRandom(seed));
  const half = PUFF_SIZE / 2;
  for (let j = 0; j < PUFF_SIZE; j++) {
    for (let i = 0; i < PUFF_SIZE; i++) {
      const x = (i + 0.5 - half) / half;
      const y = (j + 0.5 - half) / half;
      const n = noise(i / 30 + 2, j / 30 + 2);
      const away = Math.sqrt(x * x + y * y) + 0.6 * (n - 0.5);
      let body = Math.min(1, Math.max(0, (0.88 - away) / 0.85));
      // Rien n'atteint le bord de l'image : jamais de carré visible.
      const edge = Math.min(1, Math.max(0, (1 - Math.sqrt(x * x + y * y)) / 0.18));
      body = body * body * (3 - 2 * body) * edge;
      const relief = noise(i / 26 + 40, j / 26 + 17);
      const lit = Math.min(1, Math.max(0, 0.58 - 0.4 * y + 0.55 * (relief - 0.5)));
      const out = (i + j * PUFF_SIZE) * 4;
      image.data[out] = shade[0] + (light[0] - shade[0]) * lit;
      image.data[out + 1] = shade[1] + (light[1] - shade[1]) * lit;
      image.data[out + 2] = shade[2] + (light[2] - shade[2]) * lit;
      image.data[out + 3] = 255 * body * (0.8 + 0.2 * relief);
    }
  }
  context.putImageData(image, 0, 0);
  return canvas;
}

function flameRgb(burnt: number): Rgb {
  for (let i = 1; i < FLAME_STOPS.length; i++) {
    const [to, b] = FLAME_STOPS[i];
    if (burnt > to) continue;
    const [from, a] = FLAME_STOPS[i - 1];
    const f = (burnt - from) / (to - from);
    return [a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f, a[2] + (b[2] - a[2]) * f];
  }
  return FLAME_STOPS[FLAME_STOPS.length - 1][1];
}

/** Une tache de lumière, pleine au milieu et sans bord. */
function glowImage([r, g, b]: Rgb, plateau: number): HTMLCanvasElement {
  const [canvas, context] = canvasOf(FLAME_SIZE);
  const half = FLAME_SIZE / 2;
  const gradient = context.createRadialGradient(half, half, 0, half, half, half);
  const color = (alpha: number) => `rgba(${Math.round(r)}, ${Math.round(g)}, ${Math.round(b)}, ${alpha})`;
  gradient.addColorStop(0, color(1));
  gradient.addColorStop(plateau, color(0.82));
  gradient.addColorStop(plateau + (1 - plateau) * 0.5, color(0.26));
  gradient.addColorStop(1, color(0));
  context.fillStyle = gradient;
  context.fillRect(0, 0, FLAME_SIZE, FLAME_SIZE);
  return canvas;
}

const puffs: { dark: HTMLCanvasElement[] | null; light: HTMLCanvasElement[] | null } = { dark: null, light: null };
let flames: HTMLCanvasElement[] | null = null;
let blue: HTMLCanvasElement | null = null;
let halo: HTMLCanvasElement | null = null;

function puffsOf(dark: boolean): HTMLCanvasElement[] {
  const key = dark ? 'dark' : 'light';
  return (puffs[key] ??= Array.from({ length: PUFF_SHAPES }, (_, i) => (dark ? puffImage(0x1234 + i * 977, [222, 219, 214], [138, 134, 130]) : puffImage(0x1234 + i * 977, [176, 174, 172], [96, 94, 94]))));
}

/** Un nuage qui arrive au bord du dessin s'y efface : jamais de coupure nette. */
function edgeFade(px: number, radius: number, width: number, reach: number): number {
  const inside = Math.min(px + radius * 0.4, width - px + radius * 0.4) / reach;
  return inside <= 0 ? 0 : inside >= 1 ? 1 : inside;
}

export interface SmokeStage {
  /** Abscisse des essieux arrière et avant, sol (px), et échelle (px par mètre). */
  rearX: number;
  frontX: number;
  ground: number;
  scale: number;
  width: number;
  dark: boolean;
}

/** La fumée d'un côté de la voiture : `near` 0 derrière elle, 1 devant. */
export function drawTyreSmoke(ctx: CanvasRenderingContext2D, smoke: TyreSmoke, near: 0 | 1, stage: SmokeStage): void {
  if (smoke.alive === 0) return;
  const images = puffsOf(stage.dark);
  const { scale } = stage;
  ctx.save();
  ctx.imageSmoothingQuality = 'low';
  // Le sol l'arrête ; du côté de l'œil, elle déborde à peine sur la route.
  ctx.beginPath();
  ctx.rect(0, 0, stage.width, stage.ground + (near ? 0.035 * scale : 0));
  ctx.clip();
  for (let k = 0; k < smoke.alive; k++) {
    if (smoke.near[k] !== near) continue;
    const radius = smoke.r[k];
    const age = smoke.age[k] / PUFF_LIFE_S;
    const px = (smoke.front01[k] ? stage.frontX : stage.rearX) + smoke.x[k] * scale;
    // Une même quantité de fumée dans un nuage plus grand : plus claire, d'après la loi de Beer et Lambert.
    let alpha = 1 - Math.exp(-smoke.mass[k] / (radius * radius));
    alpha *= Math.min(1, 0.4 + smoke.age[k] / 0.04) * (1 - age * age) * edgeFade(px, radius * scale, stage.width, 0.55 * scale);
    if (alpha < 0.004) continue;
    // L'image de la bouffée déborde de son rayon : son bord est déchiré.
    const size = radius * scale * 1.35;
    ctx.globalAlpha = Math.min(0.62, alpha);
    ctx.drawImage(images[smoke.shape[k]], px - size, stage.ground - smoke.y[k] * scale - size, size * 2, size * 2);
  }
  ctx.restore();
}

/**
 * Les flammes, à la sortie (`exitX`, `exitY`), à `scale` pixels par mètre, vers la droite (1) ou la gauche (-1).
 * Sur fond sombre, la lumière s'ajoute : là où les flammes se superposent, elles virent au blanc, comme sur une photo.
 */
export function drawFlames(ctx: CanvasRenderingContext2D, fire: ExhaustFlames, exitX: number, exitY: number, scale: number, direction: 1 | -1, dark: boolean): void {
  if (fire.alive === 0 && fire.jet <= 0) return;
  flames ??= Array.from({ length: FLAME_LEVELS }, (_, i) => glowImage(flameRgb(i / (FLAME_LEVELS - 1)), 0.34));
  blue ??= glowImage([70, 130, 255], 0.2);
  halo ??= glowImage([255, 128, 40], 0.05);
  ctx.save();
  ctx.translate(exitX, exitY);
  ctx.scale(direction, 1);
  ctx.globalCompositeOperation = dark ? 'lighter' : 'source-over';
  // La lueur que la flamme jette autour d'elle.
  let light = 0;
  let middle = 0;
  for (let k = 0; k < fire.alive; k++) {
    const hot = 1 - fire.burnt[k];
    light += hot;
    middle += hot * fire.x[k];
  }
  if (light > 0.5) {
    middle /= light;
    const reach = (0.22 + 0.5 * Math.min(1, light / 20)) * scale;
    ctx.globalAlpha = Math.min(1, light / 16) * (dark ? 0.2 : 0.12);
    ctx.drawImage(halo, middle * scale - reach * 1.3, -reach, reach * 2.6, reach * 2);
  }
  // Les plus brûlées d'abord : le cœur clair reste au-dessus.
  for (let k = 0; k < fire.alive; k++) {
    const burnt = fire.burnt[k];
    const radius = fire.r[k] * scale * 1.5;
    const stretch = 1 + Math.min(1.6, 0.3 * Math.abs(fire.vx[k]));
    ctx.globalAlpha = (dark ? 0.4 : 0.75) * (1 - burnt) * (1 - 0.3 * burnt);
    ctx.drawImage(flames[Math.min(FLAME_LEVELS - 1, Math.floor(burnt * FLAME_LEVELS))], fire.x[k] * scale - radius * stretch, -fire.y[k] * scale - radius, radius * 2 * stretch, radius * 2);
  }
  // Au ras de la sortie, ce qui s'est mêlé à l'air avant de brûler donne une base bleue.
  if (fire.jet > 0) {
    const mouth = fire.mouth * scale * 1.7;
    ctx.globalAlpha = 0.75 * fire.jet;
    ctx.drawImage(blue, -mouth * 0.6, -mouth, mouth * 3.4, mouth * 2);
  }
  ctx.restore();
}
