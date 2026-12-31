/**
 * Le variateur en 2D : à gauche, la coupe par les deux arbres (les joues qui s'écartent, l'huile qui les serre) ; à droite, la vue de
 * face, joues avant ôtées, où l'on voit la courroie monter sur une poulie et descendre sur l'autre. Sur un écran étroit, l'une
 * au-dessus de l'autre.
 */
import { mix, type Theme } from './canvas';
import { beltX, chamber, cylinderProfile, elementOutline, MARKS, movingFlank, sheaveProfile, type CvtAnchor, type CvtLayout, type CvtMotion, type Pulley } from './cvtModel';

interface Frame2d {
  /** Le centre et l'échelle (px par mm) d'une vue. */
  x: number;
  y: number;
  scale: number;
}

const TAU = Math.PI * 2;
const FONT = '11px "Inter Tight", system-ui, sans-serif';
/** La jauge du rapport tient dans cette hauteur, en bas. */
const GAUGE = 40;
/** Pression où l'huile du cylindre est à sa pleine teinte (bar). */
const FULL_BAR = 40;

/** Sur une vue étroite, ni convertisseur ni pignons : il ne reste que le variateur. */
const SHOWN_NARROW: ReadonlySet<string> = new Set(['cvt.part.moving', 'cvt.part.fixed', 'cvt.part.belt', 'cvt.part.cylinder']);

export class CvtPainter {
  private readonly section: Frame2d = { x: 0, y: 0, scale: 1 };
  private readonly face: Frame2d = { x: 0, y: 0, scale: 1 };
  private readonly element: [number, number][];
  private readonly sheaves: { profile: number[]; pulley: Pulley; moving: boolean }[];
  private readonly cylinders: { profile: number[]; pulley: Pulley }[];
  /** Un écran étroit ne garde que les deux poulies, sans convertisseur ni réducteur. */
  private narrow = false;

  constructor(private readonly layout: CvtLayout) {
    this.element = elementOutline(layout);
    const sides: { pulley: Pulley; moving: boolean }[] = [
      { pulley: layout.primary, moving: false }, { pulley: layout.primary, moving: true },
      { pulley: layout.secondary, moving: false }, { pulley: layout.secondary, moving: true },
    ];
    this.sheaves = sides.map(({ pulley, moving }) => ({ pulley, moving, profile: sheaveProfile(layout, pulley, (moving ? -pulley.fixed : pulley.fixed) as -1 | 1, moving) }));
    this.cylinders = [layout.primary, layout.secondary].map((pulley) => ({ pulley, profile: cylinderProfile(layout, pulley) }));
  }

  private frame(width: number, height: number): void {
    const { bounds, primary, secondary, cvt, converter } = this.layout;
    const usable = height - GAUGE - 22;
    this.narrow = width < 620;
    const x0 = this.narrow ? converter.x1 + 40 : converter.x0;
    const long = bounds.x1 - x0;
    const tall = primary.rim + cvt.centerMm + secondary.rim + 14;
    const wide = bounds.u1 - bounds.u0 + 10;
    const high = this.narrow ? primary.rim + secondary.v + secondary.rim + 10 : bounds.v1 - bounds.v0 + 10;
    const w = this.narrow ? width : width / 2;
    const h = this.narrow ? usable / 2 : usable;
    const s = this.section;
    s.scale = Math.min((w - 24) / long, (h - 8) / tall);
    s.x = w / 2 - ((bounds.x1 + x0) / 2) * s.scale;
    s.y = 18 + (this.narrow ? h : 0) + h / 2 - ((cvt.centerMm + secondary.rim - primary.rim) / 2) * s.scale;
    const f = this.face;
    f.scale = Math.min((w - 24) / wide, (h - 8) / high);
    f.x = (this.narrow ? 0 : w) + w / 2 - ((bounds.u0 + bounds.u1) / 2) * f.scale;
    const middle = this.narrow ? (secondary.v + secondary.rim - primary.rim) / 2 : (bounds.v0 + bounds.v1) / 2;
    f.y = 18 + h / 2 + middle * f.scale;
  }

  /** La place d'un repère : dans la vue de face, sauf ce que seule la coupe montre. Faux si la pièce n'est pas dessinée, faute de largeur. */
  anchorAt(anchor: CvtAnchor, out: { x: number; y: number }): boolean {
    if (this.narrow && !SHOWN_NARROW.has(anchor.key)) return false;
    const { secondary, cvt, primary } = this.layout;
    const s = this.section;
    const inSection = anchor.key === 'cvt.part.cylinder' || anchor.key === 'cvt.part.converter' || anchor.key === 'cvt.part.moving' || anchor.key === 'cvt.part.fixed';
    if (inSection) {
      const low = anchor.key === 'cvt.part.fixed';
      const radius = anchor.key === 'cvt.part.converter' ? this.layout.converter.radius * 0.8 : anchor.key === 'cvt.part.cylinder' ? primary.rim * 0.6 : low ? secondary.rim * 0.7 : primary.rim * 0.8;
      out.x = s.x + anchor.x * s.scale;
      out.y = s.y + (low ? cvt.centerMm + radius : -radius) * s.scale;
    } else {
      out.x = this.face.x + anchor.u * this.face.scale;
      out.y = this.face.y - anchor.v * this.face.scale;
    }
    return true;
  }

  draw(ctx: CanvasRenderingContext2D, theme: Theme, kin: CvtMotion, step: number, steps: readonly number[], width: number, height: number, text: { section: string; face: string; high: string; low: string }): void {
    this.frame(width, height);
    this.drawSection(ctx, theme, kin);
    this.drawFace(ctx, theme, kin);
    ctx.font = FONT;
    ctx.fillStyle = theme.dim;
    ctx.textAlign = 'center';
    const w = this.narrow ? width : width / 2;
    if (!this.narrow) ctx.fillText(text.section, w / 2, 13);
    ctx.fillText(text.face, this.narrow ? w / 2 : w * 1.5, 13);
    drawRatioGauge(ctx, theme, this.layout, kin.ratio, step, steps, width, height, text);
  }

  private polygon(ctx: CanvasRenderingContext2D, f: Frame2d, profile: readonly number[], shift: number, axis: number, side: 1 | -1): void {
    ctx.beginPath();
    for (let i = 0; i < profile.length; i += 2) {
      const px = f.x + (profile[i] + shift) * f.scale;
      const py = f.y + (axis + side * profile[i + 1]) * f.scale;
      if (i === 0) ctx.moveTo(px, py);
      else ctx.lineTo(px, py);
    }
    ctx.closePath();
  }

  private drawSection(ctx: CanvasRenderingContext2D, theme: Theme, kin: CvtMotion): void {
    const { layout, section: f } = this;
    const { primary, secondary, cvt, converter, gears, gearFace, size, bounds } = layout;
    const steel = mix(theme.metal, theme.surface, 0.25);
    const dark = mix(theme.metal, theme.surface, 0.55);
    const edge = theme.bg;
    ctx.lineWidth = 1;
    ctx.strokeStyle = edge;
    const rect = (x0: number, x1: number, y0: number, y1: number) => {
      ctx.fillRect(f.x + x0 * f.scale, f.y + y0 * f.scale, (x1 - x0) * f.scale, (y1 - y0) * f.scale);
    };
    for (const pulley of [primary, secondary]) {
      const axis = pulley === primary ? 0 : cvt.centerMm;
      const radius = pulley === primary ? kin.path.primary : kin.path.secondary;
      const start = pulley === primary ? (this.narrow ? converter.x1 + 40 : converter.x1) : -gearFace;
      // L'arbre.
      ctx.fillStyle = mix(theme.metal, theme.text, 0.12);
      rect(start, bounds.x1 - 6 * size, axis - pulley.shaft, axis + pulley.shaft);
      // L'huile qui serre : sa teinte dit la pression.
      const oil = chamber(layout, pulley, radius);
      ctx.fillStyle = mix(theme.surface, theme.accent, 0.12 + 0.68 * Math.min(kin.clampBar / FULL_BAR, 1));
      const ox0 = Math.min(oil.x0, oil.x1);
      const ox1 = Math.max(oil.x0, oil.x1);
      rect(ox0, ox1, axis - oil.r1, axis - oil.r0);
      rect(ox0, ox1, axis + oil.r0, axis + oil.r1);
    }
    for (const { pulley, profile } of this.cylinders) {
      const axis = pulley === primary ? 0 : cvt.centerMm;
      ctx.fillStyle = dark;
      for (const side of [1, -1] as const) {
        this.polygon(ctx, f, profile, 0, axis, side);
        ctx.fill();
        ctx.stroke();
      }
    }
    for (const { pulley, profile, moving } of this.sheaves) {
      const axis = pulley === primary ? 0 : cvt.centerMm;
      const radius = pulley === primary ? kin.path.primary : kin.path.secondary;
      const shift = moving ? movingFlank(layout, pulley, radius) : pulley.flank;
      ctx.fillStyle = moving ? steel : mix(theme.metal, theme.surface, 0.42);
      for (const side of [1, -1] as const) {
        this.polygon(ctx, f, profile, shift, axis, side);
        ctx.fill();
        ctx.stroke();
      }
    }
    // La courroie : dans ce plan, elle n'est que du côté opposé à l'autre poulie.
    for (const pulley of [primary, secondary]) {
      const far = pulley === primary ? -1 : 1;
      const axis = pulley === primary ? 0 : cvt.centerMm;
      const radius = pulley === primary ? kin.path.primary : kin.path.secondary;
      const middle = beltX(layout, pulley, radius);
      ctx.fillStyle = kin.slipMs > 0.3 ? theme.danger : theme.text;
      ctx.beginPath();
      this.element.forEach(([x, h], i) => {
        const px = f.x + (middle + x) * f.scale;
        const py = f.y + (axis + far * (radius + h)) * f.scale;
        if (i === 0) ctx.moveTo(px, py);
        else ctx.lineTo(px, py);
      });
      ctx.closePath();
      ctx.fill();
      // Les deux jeux d'anneaux, dans leurs fentes.
      ctx.fillStyle = theme.accent;
      const y0 = axis + far * (radius + 0.3 * size);
      const y1 = axis + far * (radius + 2.1 * size);
      rect(middle - layout.beltWidth * 0.44, middle - 3.6 * size, Math.min(y0, y1), Math.max(y0, y1));
      rect(middle + 3.6 * size, middle + layout.beltWidth * 0.44, Math.min(y0, y1), Math.max(y0, y1));
    }
    // Le pignon du réducteur, sur l'arbre secondaire.
    ctx.fillStyle = dark;
    rect(-gearFace, 0, cvt.centerMm - gears.driver.radius, cvt.centerMm - secondary.shaft);
    rect(-gearFace, 0, cvt.centerMm + secondary.shaft, cvt.centerMm + gears.driver.radius);
    if (!this.narrow) this.drawConverter(ctx, theme, dark);
    // Les axes.
    ctx.strokeStyle = theme.dim;
    ctx.setLineDash([8, 3, 2, 3]);
    ctx.beginPath();
    for (const axis of [0, cvt.centerMm]) {
      ctx.moveTo(f.x + (axis === 0 ? (this.narrow ? converter.x1 + 40 : converter.x0) : -gearFace - 6) * f.scale, f.y + axis * f.scale);
      ctx.lineTo(f.x + bounds.x1 * f.scale, f.y + axis * f.scale);
    }
    ctx.stroke();
    ctx.setLineDash([]);
  }

  private drawConverter(ctx: CanvasRenderingContext2D, theme: Theme, fill: string): void {
    const f = this.section;
    const { converter, primary, size } = this.layout;
    const mid = (converter.x0 + converter.x1) / 2;
    const half = (converter.x1 - converter.x0) / 2;
    ctx.fillStyle = fill;
    for (const side of [1, -1]) {
      ctx.beginPath();
      ctx.ellipse(f.x + mid * f.scale, f.y + side * converter.radius * 0.64 * f.scale, half * f.scale, converter.radius * 0.36 * f.scale, 0, 0, TAU);
      ctx.fill();
      ctx.fillRect(f.x + (mid - 8 * size) * f.scale, f.y + (side > 0 ? primary.shaft : -converter.radius * 0.4) * f.scale, 16 * size * f.scale, (converter.radius * 0.4 - primary.shaft) * f.scale);
      // Les aubes : pompe et turbine face à face, le réacteur entre elles.
      ctx.fillStyle = mix(theme.surface, theme.cool, 0.35);
      ctx.beginPath();
      ctx.ellipse(f.x + mid * f.scale, f.y + side * converter.radius * 0.64 * f.scale, half * 0.76 * f.scale, converter.radius * 0.27 * f.scale, 0, 0, TAU);
      ctx.fill();
      ctx.strokeStyle = theme.bg;
      ctx.beginPath();
      ctx.moveTo(f.x + mid * f.scale, f.y + side * converter.radius * 0.37 * f.scale);
      ctx.lineTo(f.x + mid * f.scale, f.y + side * converter.radius * 0.91 * f.scale);
      ctx.stroke();
      ctx.fillStyle = fill;
    }
  }

  private circle(ctx: CanvasRenderingContext2D, u: number, v: number, r: number): void {
    const f = this.face;
    ctx.beginPath();
    ctx.arc(f.x + u * f.scale, f.y - v * f.scale, r * f.scale, 0, TAU);
  }

  /** Des rayons qui tournent avec la pièce : l'œil lit la vitesse sur eux. */
  private spokes(ctx: CanvasRenderingContext2D, u: number, v: number, r0: number, r1: number, angle: number, count: number): void {
    const f = this.face;
    ctx.beginPath();
    for (let i = 0; i < count; i++) {
      const a = angle + (i * TAU) / count;
      ctx.moveTo(f.x + (u + r0 * Math.cos(a)) * f.scale, f.y - (v + r0 * Math.sin(a)) * f.scale);
      ctx.lineTo(f.x + (u + r1 * Math.cos(a)) * f.scale, f.y - (v + r1 * Math.sin(a)) * f.scale);
    }
    ctx.stroke();
  }

  private drawFace(ctx: CanvasRenderingContext2D, theme: Theme, kin: CvtMotion): void {
    const { layout, face: f } = this;
    const { primary, secondary, gears, above, below } = layout;
    // Le réducteur, derrière les poulies.
    if (!this.narrow) {
      const wheels = [
        { gear: gears.ring, angle: kin.ringAngle }, { gear: gears.driven, angle: kin.drivenAngle }, { gear: gears.pinion, angle: kin.drivenAngle }, { gear: gears.driver, angle: kin.secondaryAngle },
      ];
      ctx.lineWidth = 1.5;
      for (const { gear, angle } of wheels) {
        if (!gear) continue;
        ctx.fillStyle = mix(theme.metal, theme.surface, 0.68);
        ctx.strokeStyle = mix(theme.metal, theme.surface, 0.3);
        this.circle(ctx, gear.u, gear.v, gear.radius);
        ctx.fill();
        ctx.stroke();
        this.spokes(ctx, gear.u, gear.v, gear.radius * 0.3, gear.radius * 0.9, angle, 5);
      }
    }
    // La joue du fond de chaque poulie.
    for (const pulley of [primary, secondary]) {
      const angle = pulley === primary ? kin.primaryAngle : kin.secondaryAngle;
      ctx.fillStyle = mix(theme.metal, theme.surface, 0.5);
      this.circle(ctx, pulley.u, pulley.v, pulley.rim);
      ctx.fill();
      ctx.strokeStyle = mix(theme.metal, theme.surface, 0.25);
      ctx.lineWidth = 1;
      this.spokes(ctx, pulley.u, pulley.v, pulley.shaft + 4, pulley.rim - 3, angle, 6);
      ctx.fillStyle = mix(theme.metal, theme.text, 0.12);
      this.circle(ctx, pulley.u, pulley.v, pulley.shaft);
      ctx.fill();
      ctx.fillStyle = theme.surface;
      this.circle(ctx, pulley.u + pulley.shaft * 0.6 * Math.cos(angle), pulley.v + pulley.shaft * 0.6 * Math.sin(angle), pulley.shaft * 0.16);
      ctx.fill();
    }
    // Les éléments, un par un ; quelques-uns marqués, pour voir la courroie avancer.
    const e = kin.elements;
    const line = (i: number) => {
      const u = e[i * 4];
      const v = e[i * 4 + 1];
      const c = Math.cos(e[i * 4 + 2]);
      const s = Math.sin(e[i * 4 + 2]);
      ctx.moveTo(f.x + (u - below * c) * f.scale, f.y - (v - below * s) * f.scale);
      ctx.lineTo(f.x + (u + above * c) * f.scale, f.y - (v + above * s) * f.scale);
    };
    const pitch = kin.path.length / kin.count;
    ctx.lineWidth = Math.max(pitch * f.scale * 0.68, 0.6);
    ctx.strokeStyle = kin.slipMs > 0.3 ? theme.danger : theme.text;
    ctx.beginPath();
    for (let i = 0; i < kin.count; i++) line(i);
    ctx.stroke();
    ctx.strokeStyle = theme.accent;
    ctx.lineWidth = Math.max(pitch * f.scale * 4, 2.5);
    ctx.beginPath();
    const every = kin.count / MARKS;
    for (let k = 0; k < MARKS; k++) line(Math.floor(k * every));
    ctx.stroke();
    // Le bord des joues avant, ôtées.
    ctx.lineWidth = 1;
    ctx.strokeStyle = theme.lineStrong;
    ctx.setLineDash([4, 4]);
    for (const pulley of [primary, secondary]) {
      this.circle(ctx, pulley.u, pulley.v, pulley.rim);
      ctx.stroke();
    }
    ctx.setLineDash([]);
  }
}

/** Où en est le rapport, entre le plus court et le plus long, et les rapports simulés sur la même échelle. */
export function drawRatioGauge(ctx: CanvasRenderingContext2D, theme: Theme, layout: CvtLayout, ratio: number, step: number, steps: readonly number[], width: number, height: number, text: { high: string; low: string }): void {
  const { low, high } = layout.cvt;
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
