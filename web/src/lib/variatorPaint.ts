/** Ce que partagent les coupes des variateurs, celui d'une CVT (`cvtPaint2d.ts`) et celui d'un scooter (`rollerPaint2d.ts`). */
import type { Theme } from './canvas';

const TAU = Math.PI * 2;
export const FONT = '11px "Inter Tight", system-ui, sans-serif';
/** La jauge du rapport tient dans cette hauteur, en bas. */
export const GAUGE = 40;

export interface Frame2d {
  /** Le centre et l'échelle (px par mm) d'une vue. */
  x: number;
  y: number;
  scale: number;
}

/** Un profil (x, r) déplacé de `shift` le long d'un arbre, d'un côté ou de l'autre de son axe. */
export function polygon(ctx: CanvasRenderingContext2D, f: Frame2d, profile: readonly number[], shift: number, axis: number, side: 1 | -1): void {
  ctx.beginPath();
  for (let i = 0; i < profile.length; i += 2) {
    const px = f.x + (profile[i] + shift) * f.scale;
    const py = f.y + (axis + side * profile[i + 1]) * f.scale;
    if (i === 0) ctx.moveTo(px, py);
    else ctx.lineTo(px, py);
  }
  ctx.closePath();
}

export function circle(ctx: CanvasRenderingContext2D, f: Frame2d, u: number, v: number, r: number): void {
  ctx.beginPath();
  ctx.arc(f.x + u * f.scale, f.y - v * f.scale, r * f.scale, 0, TAU);
}

/** Des rayons qui tournent avec la pièce : l'œil lit la vitesse sur eux. */
export function spokes(ctx: CanvasRenderingContext2D, f: Frame2d, u: number, v: number, r0: number, r1: number, angle: number, count: number): void {
  ctx.beginPath();
  for (let i = 0; i < count; i++) {
    const a = angle + (i * TAU) / count;
    ctx.moveTo(f.x + (u + r0 * Math.cos(a)) * f.scale, f.y - (v + r0 * Math.sin(a)) * f.scale);
    ctx.lineTo(f.x + (u + r1 * Math.cos(a)) * f.scale, f.y - (v + r1 * Math.sin(a)) * f.scale);
  }
  ctx.stroke();
}

/** Où en est le rapport, entre le plus court et le plus long, et les rapports simulés sur la même échelle. */
export function drawRatioGauge(ctx: CanvasRenderingContext2D, theme: Theme, ends: { low: number; high: number }, ratio: number, step: number, steps: readonly number[], width: number, height: number, text: { high: string; low: string }): void {
  const { low, high } = ends;
  const y = height - 22;
  const x0 = 16;
  const x1 = Math.min(width - 16, x0 + 420);
  const span = Math.log(low / high);
  const xOf = (value: number) => x0 + ((x1 - x0) * Math.log(low / value)) / span;
  ctx.font = FONT;
  ctx.lineWidth = 3;
  ctx.strokeStyle = theme.lineStrong;
  ctx.beginPath();
  ctx.moveTo(x0, y);
  ctx.lineTo(x1, y);
  ctx.stroke();
  ctx.textAlign = 'left';
  ctx.fillStyle = theme.dim;
  ctx.fillText(text.low, x0, y + 16);
  ctx.textAlign = 'right';
  ctx.fillText(text.high, x1, y + 16);
  if (step > 0) {
    ctx.textAlign = 'center';
    steps.forEach((value, i) => {
      ctx.fillStyle = i + 1 === step ? theme.text : theme.dim;
      ctx.fillRect(xOf(value) - 1, y - 6, 2, 12);
      ctx.fillText(String(i + 1), xOf(value), y - 10);
    });
  }
  ctx.fillStyle = theme.accent;
  ctx.beginPath();
  ctx.arc(xOf(Math.min(Math.max(ratio, high), low)), y, 6, 0, TAU);
  ctx.fill();
}
