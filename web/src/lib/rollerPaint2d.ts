/**
 * Le variateur à galets en 2D : à gauche, la coupe par les deux arbres (les galets qui montent sur leur rampe et poussent la joue, le ressort et les
 * masselottes de l'autre côté) ; à droite, la vue de face, joues avant et cloche ôtées. Sur un écran étroit, l'une au-dessus de l'autre.
 */
import { mix, type Theme } from './canvas';
import {
  BELT_MARKS, beltOutline, drumPoints, PER_COG, plainSheave, platePoints, rampSheave, rollerBeltX, rollerDistance, SHOES, shoeArc, slidingFlank,
  type RollerAnchor, type RollerLayout, type RollerMotion,
} from './rollerModel';
import { circle, drawRatioGauge, FONT, GAUGE, polygon, spokes, type Frame2d } from './variatorPaint';

const TAU = Math.PI * 2;
/** Ce que seule la coupe montre. */
const IN_SECTION: ReadonlySet<string> = new Set(['rollers.part.moving', 'rollers.part.rollers', 'rollers.part.spring', 'rollers.part.shoes', 'rollers.part.drum', 'rollers.part.fan']);

export class RollerPainter {
  private readonly section: Frame2d = { x: 0, y: 0, scale: 1 };
  private readonly face: Frame2d = { x: 0, y: 0, scale: 1 };
  private readonly back: [number, number][];
  private readonly cog: [number, number][];
  private readonly plate: number[];
  private readonly ramp: number[];
  private readonly fixedFront: number[];
  private readonly fixedRear: number[];
  private readonly sliding: number[];
  private readonly drum: number[];
  private narrow = false;
  /** L'écart des deux axes sur la coupe : raccourci, sans quoi les poulies seraient minuscules. Un trait de coupure le dit. */
  private readonly gap: number;

  constructor(private readonly layout: RollerLayout) {
    const { primary, secondary, size, sleeve } = layout;
    this.back = beltOutline(layout, false);
    this.cog = beltOutline(layout, true);
    this.plate = platePoints(layout);
    this.ramp = rampSheave(layout);
    this.fixedFront = plainSheave(layout, primary, 1, primary.shaft, 6 * size);
    this.fixedRear = plainSheave(layout, secondary, -1, secondary.shaft + 2 * size, 0);
    this.sliding = plainSheave(layout, secondary, 1, sleeve - 4 * size, 10 * size);
    this.drum = drumPoints(layout);
    this.gap = Math.min(primary.rim + layout.drum.inner + layout.drum.wall + 26 * size, layout.roller.centerMm);
  }

  private frame(width: number, height: number): void {
    const { bounds, primary, secondary, drum, rollerOuter, rollerRadius, size } = this.layout;
    const usable = height - GAUGE - 22;
    this.narrow = width < 620;
    const top = Math.max(primary.rim, rollerOuter + rollerRadius + 4 * size);
    const bottom = Math.max(secondary.rim, drum.inner + drum.wall);
    const wide = bounds.u1 - bounds.u0 + 10;
    const high = this.narrow ? primary.rim + secondary.v + bottom + 10 : bounds.v1 - bounds.v0 + 10;
    const w = this.narrow ? width : width / 2;
    const h = this.narrow ? usable / 2 : usable;
    const s = this.section;
    s.scale = Math.min((w - 24) / (bounds.x1 - bounds.x0), (h - 8) / (top + this.gap + bottom + 8));
    s.x = w / 2 - ((bounds.x1 + bounds.x0) / 2) * s.scale;
    s.y = 18 + (this.narrow ? h : 0) + h / 2 - ((this.gap + bottom - top) / 2) * s.scale;
    const f = this.face;
    f.scale = Math.min((w - 24) / wide, (h - 8) / high);
    f.x = (this.narrow ? 0 : w) + w / 2 - ((bounds.u0 + bounds.u1) / 2) * f.scale;
    const middle = this.narrow ? (secondary.v + bottom - primary.rim) / 2 : (bounds.v0 + bounds.v1) / 2;
    f.y = 18 + h / 2 + middle * f.scale;
  }

  anchorAt(anchor: RollerAnchor, out: { x: number; y: number }): boolean {
    const { primary, secondary, rollerRadius, spring, shoe, drum } = this.layout;
    if (!IN_SECTION.has(anchor.key)) {
      if (this.narrow && anchor.key === 'rollers.part.reduction') return false;
      out.x = this.face.x + anchor.u * this.face.scale;
      out.y = this.face.y - anchor.v * this.face.scale;
      return true;
    }
    const s = this.section;
    const far = Math.hypot(anchor.u - secondary.u, anchor.v - secondary.v);
    const near = Math.hypot(anchor.u, anchor.v);
    const y = anchor.key === 'rollers.part.spring' ? this.gap + spring.radius
      : anchor.key === 'rollers.part.shoes' ? this.gap + (shoe.inner + shoe.outer) / 2
      : anchor.key === 'rollers.part.drum' ? this.gap - drum.inner * 0.8
      : anchor.key === 'rollers.part.moving' ? primary.rim * 0.86
      : anchor.key === 'rollers.part.rollers' ? -near
      : -Math.min(near, far, primary.rim * 0.7 + rollerRadius);
    out.x = s.x + anchor.x * s.scale;
    out.y = s.y + y * s.scale;
    return true;
  }

  draw(ctx: CanvasRenderingContext2D, theme: Theme, kin: RollerMotion, width: number, height: number, text: { section: string; face: string; high: string; low: string }): void {
    this.frame(width, height);
    this.drawSection(ctx, theme, kin);
    this.drawFace(ctx, theme, kin);
    ctx.font = FONT;
    ctx.fillStyle = theme.dim;
    ctx.textAlign = 'center';
    const w = this.narrow ? width : width / 2;
    if (!this.narrow) ctx.fillText(text.section, w / 2, 13);
    ctx.fillText(text.face, this.narrow ? w / 2 : w * 1.5, 13);
    drawRatioGauge(ctx, theme, this.layout.roller, kin.ratio, 0, [], width, height, text);
  }

  private drawSection(ctx: CanvasRenderingContext2D, theme: Theme, kin: RollerMotion): void {
    const { layout, section: f } = this;
    const { primary, secondary, size, bounds, plate, rollerRadius, sleeve, spring, carrier, shoe, drum, gears, gearFace } = layout;
    const axis = this.gap;
    const steel = mix(theme.metal, theme.surface, 0.25);
    const middling = mix(theme.metal, theme.surface, 0.42);
    const dark = mix(theme.metal, theme.surface, 0.55);
    ctx.lineWidth = 1;
    ctx.strokeStyle = theme.bg;
    const rect = (x0: number, x1: number, y0: number, y1: number) => ctx.fillRect(f.x + x0 * f.scale, f.y + Math.min(y0, y1) * f.scale, (x1 - x0) * f.scale, Math.abs(y1 - y0) * f.scale);
    const piece = (profile: readonly number[], shift: number, y: number, fill: string) => {
      ctx.fillStyle = fill;
      for (const side of [1, -1] as const) {
        polygon(ctx, f, profile, shift, y, side);
        ctx.fill();
        ctx.stroke();
      }
    };
    const front = primary.flank + Math.tan((15 * Math.PI) / 180) * (primary.rim - primary.least) + layout.back;
    const inner = secondary.flank - Math.tan((15 * Math.PI) / 180) * (secondary.rim - secondary.least) - layout.back;

    // Le vilebrequin et l'arbre de la cloche.
    ctx.fillStyle = mix(theme.metal, theme.text, 0.12);
    rect(bounds.x0, front + 8 * size, -primary.shaft, primary.shaft);
    rect(inner - gearFace - 14 * size, drum.back + drum.wall + 5 * size, axis - secondary.shaft, axis + secondary.shaft);

    // La poulie menante : la contre-rampe, la joue que poussent les galets, la joue ventilée.
    const slide = slidingFlank(layout, primary, kin.path.primary) - slidingFlank(layout, primary, primary.least);
    piece(this.plate, 0, 0, dark);
    piece(this.ramp, slide, 0, steel);
    piece(this.fixedFront, primary.flank, 0, middling);
    ctx.fillStyle = dark;
    for (const side of [1, -1]) rect(front, front + 7 * size, side * primary.rim * 0.5, side * primary.rim * 0.96);
    const distance = rollerDistance(layout, kin.share);
    for (const side of [1, -1]) {
      ctx.beginPath();
      ctx.arc(f.x + (plate + rollerRadius) * f.scale, f.y + side * distance * f.scale, rollerRadius * f.scale, 0, TAU);
      ctx.fillStyle = theme.accent;
      ctx.fill();
      ctx.stroke();
      ctx.beginPath();
      ctx.arc(f.x + (plate + rollerRadius) * f.scale, f.y + side * distance * f.scale, rollerRadius * 0.45 * f.scale, 0, TAU);
      ctx.fillStyle = mix(theme.metal, theme.text, 0.2);
      ctx.fill();
    }

    // La poulie menée : la joue fixe sur son manchon, la mobile que retient le ressort, puis l'embrayage.
    ctx.fillStyle = middling;
    for (const side of [1, -1]) rect(inner, carrier + 2 * size, axis + side * (secondary.shaft + 2 * size), axis + side * (sleeve - 4 * size));
    piece(this.fixedRear, secondary.flank, axis, middling);
    const moved = slidingFlank(layout, secondary, kin.path.secondary);
    piece(this.sliding, moved, axis, steel);
    ctx.fillStyle = dark;
    for (const side of [1, -1]) rect(carrier, carrier + 4 * size, axis + side * (sleeve - 4 * size), axis + side * (shoe.outer - 4 * size));
    const seat = moved + Math.tan((15 * Math.PI) / 180) * (spring.radius - secondary.least) + layout.back * 1.4 + spring.wire;
    ctx.fillStyle = theme.text;
    for (const side of [1, -1]) {
      for (let k = 0; k <= spring.coils; k++) {
        const share = (k + (side > 0 ? 0 : 0.5)) / (spring.coils + 0.5);
        ctx.beginPath();
        ctx.arc(f.x + (seat + (carrier - spring.wire - seat) * share) * f.scale, f.y + (axis + side * spring.radius) * f.scale, Math.max(spring.wire * f.scale, 1), 0, TAU);
        ctx.fill();
      }
    }
    const out = kin.shoes * (drum.inner - shoe.outer);
    for (const side of [1, -1]) {
      ctx.fillStyle = middling;
      rect(carrier + 6 * size, carrier + 6 * size + shoe.width, axis + side * (shoe.inner + out), axis + side * (shoe.outer - 4 * size + out));
      ctx.fillStyle = theme.accent;
      rect(carrier + 6 * size, carrier + 6 * size + shoe.width, axis + side * (shoe.outer - 4 * size + out), axis + side * (shoe.outer + out));
    }
    piece(this.drum, 0, axis, dark);
    // Le pignon de sortie, au bout de l'arbre de la cloche, du côté du moteur.
    ctx.fillStyle = dark;
    for (const side of [1, -1]) rect(inner - gearFace - 8 * size, inner - 8 * size, axis + side * secondary.shaft, axis + side * gears.driver.radius);

    // La courroie : du côté opposé à l'autre poulie, et ses crans vers l'arbre.
    for (const pulley of [primary, secondary]) {
      const far = pulley === primary ? -1 : 1;
      const y = pulley === primary ? 0 : axis;
      const radius = pulley === primary ? kin.path.primary : kin.path.secondary;
      const x = rollerBeltX(layout, pulley, radius);
      for (const [shape, fill] of [[this.cog, mix(theme.text, theme.surface, 0.35)], [this.back, kin.sliding ? theme.danger : theme.text]] as const) {
        ctx.fillStyle = fill;
        ctx.beginPath();
        shape.forEach(([across, h], i) => {
          const px = f.x + (x + across) * f.scale;
          const py = f.y + (y + far * (radius + h)) * f.scale;
          if (i === 0) ctx.moveTo(px, py);
          else ctx.lineTo(px, py);
        });
        ctx.closePath();
        ctx.fill();
      }
    }
    ctx.strokeStyle = theme.dim;
    ctx.setLineDash([8, 3, 2, 3]);
    ctx.beginPath();
    for (const y of [0, axis]) {
      ctx.moveTo(f.x + (bounds.x0 - 4) * f.scale, f.y + y * f.scale);
      ctx.lineTo(f.x + bounds.x1 * f.scale, f.y + y * f.scale);
    }
    ctx.stroke();
    ctx.setLineDash([]);
    if (this.gap >= layout.roller.centerMm) return;
    // Le trait de coupure : l'entraxe n'est pas à l'échelle.
    const y = f.y + ((primary.rim + axis - drum.inner - drum.wall) / 2) * f.scale;
    ctx.lineWidth = 1;
    ctx.strokeStyle = theme.dim;
    for (const shift of [-3, 3]) {
      ctx.beginPath();
      for (let k = 0; k <= 12; k++) {
        const px = f.x + (bounds.x0 + ((bounds.x1 - bounds.x0) * k) / 12) * f.scale;
        const py = y + shift + (k % 4 === 1 ? -4 : k % 4 === 3 ? 4 : 0);
        if (k === 0) ctx.moveTo(px, py);
        else ctx.lineTo(px, py);
      }
      ctx.stroke();
    }
  }

  private drawFace(ctx: CanvasRenderingContext2D, theme: Theme, kin: RollerMotion): void {
    const { layout, face: f } = this;
    const { primary, secondary, gears, above, below, rollerRadius, shoe, drum } = layout;
    if (!this.narrow) {
      ctx.lineWidth = 1.5;
      for (const { gear, angle } of [{ gear: gears.ring, angle: kin.ringAngle }, { gear: gears.driven, angle: kin.drivenAngle }, { gear: gears.pinion, angle: kin.drivenAngle }, { gear: gears.driver, angle: kin.drumAngle }]) {
        ctx.fillStyle = mix(theme.metal, theme.surface, 0.68);
        ctx.strokeStyle = mix(theme.metal, theme.surface, 0.3);
        circle(ctx, f, gear.u, gear.v, gear.radius);
        ctx.fill();
        ctx.stroke();
        spokes(ctx, f, gear.u, gear.v, gear.radius * 0.3, gear.radius * 0.9, angle, 5);
      }
    }
    for (const pulley of [primary, secondary]) {
      const angle = pulley === primary ? kin.primaryAngle : kin.secondaryAngle;
      ctx.fillStyle = mix(theme.metal, theme.surface, 0.5);
      circle(ctx, f, pulley.u, pulley.v, pulley.rim);
      ctx.fill();
      ctx.strokeStyle = mix(theme.metal, theme.surface, 0.25);
      ctx.lineWidth = 1;
      spokes(ctx, f, pulley.u, pulley.v, pulley.shaft + 4, pulley.rim - 3, angle, 6);
    }
    // Les galets, derrière la joue mobile : on les voit à travers.
    const distance = rollerDistance(layout, kin.share);
    ctx.fillStyle = theme.accent;
    ctx.globalAlpha = 0.75;
    const count = Math.max(Math.round(layout.roller.rollers), 1);
    for (let k = 0; k < count; k++) {
      const a = kin.primaryAngle + (k * TAU) / count;
      ctx.save();
      ctx.translate(f.x + distance * Math.cos(a) * f.scale, f.y - distance * Math.sin(a) * f.scale);
      ctx.rotate(-a);
      ctx.beginPath();
      ctx.roundRect(-rollerRadius * f.scale, -rollerRadius * 1.1 * f.scale, 2 * rollerRadius * f.scale, 2.2 * rollerRadius * f.scale, 2);
      ctx.fill();
      ctx.restore();
    }
    ctx.globalAlpha = 1;
    for (const pulley of [primary, secondary]) {
      const angle = pulley === primary ? kin.primaryAngle : kin.drumAngle;
      ctx.fillStyle = mix(theme.metal, theme.text, 0.12);
      circle(ctx, f, pulley.u, pulley.v, pulley.shaft);
      ctx.fill();
      ctx.fillStyle = theme.surface;
      circle(ctx, f, pulley.u + pulley.shaft * 0.55 * Math.cos(angle), pulley.v + pulley.shaft * 0.55 * Math.sin(angle), pulley.shaft * 0.2);
      ctx.fill();
    }

    // La courroie : son dos d'un trait, ses crans un par un, quelques-uns marqués pour la voir avancer.
    const e = kin.elements;
    const line = (i: number, low: number, high: number) => {
      const c = Math.cos(e[i * 4 + 2]);
      const s = Math.sin(e[i * 4 + 2]);
      ctx.moveTo(f.x + (e[i * 4] + low * c) * f.scale, f.y - (e[i * 4 + 1] + low * s) * f.scale);
      ctx.lineTo(f.x + (e[i * 4] + high * c) * f.scale, f.y - (e[i * 4 + 1] + high * s) * f.scale);
    };
    const pitch = kin.path.length / kin.count;
    ctx.strokeStyle = kin.sliding ? theme.danger : theme.text;
    ctx.lineWidth = Math.max(pitch * 1.25 * f.scale, 0.8);
    ctx.beginPath();
    for (let i = 0; i < kin.count; i++) line(i, -below * 0.3, above);
    ctx.stroke();
    ctx.lineWidth = Math.max(pitch * PER_COG * 0.55 * f.scale, 0.8);
    ctx.beginPath();
    for (let i = 0; i < kin.count; i += PER_COG) line(i, -below, 0);
    ctx.stroke();
    ctx.strokeStyle = theme.accent;
    ctx.beginPath();
    const every = kin.count / PER_COG / BELT_MARKS;
    for (let k = 0; k < BELT_MARKS; k++) line(Math.floor(k * every) * PER_COG, -below, above);
    ctx.stroke();

    // Les masselottes, devant la poulie menée : leur contour, qui s'écarte jusqu'à la cloche.
    const arc = shoeArc();
    const out = kin.shoes * (drum.inner - shoe.outer);
    const { u, v } = secondary;
    ctx.lineWidth = 1.5;
    for (let k = 0; k < SHOES; k++) {
      const a = kin.secondaryAngle + (k * TAU) / SHOES;
      const cx = f.x + (u + out * Math.cos(a)) * f.scale;
      const cy = f.y - (v + out * Math.sin(a)) * f.scale;
      ctx.beginPath();
      ctx.arc(cx, cy, shoe.outer * f.scale, -(a + arc.from), -(a + arc.to), true);
      ctx.arc(cx, cy, shoe.inner * f.scale, -(a + arc.to), -(a + arc.from), false);
      ctx.closePath();
      ctx.fillStyle = theme.surface;
      ctx.globalAlpha = 0.35;
      ctx.fill();
      ctx.globalAlpha = 1;
      ctx.strokeStyle = theme.dim;
      ctx.stroke();
      ctx.beginPath();
      ctx.arc(cx, cy, shoe.outer * f.scale, -(a + arc.from), -(a + arc.to), true);
      ctx.strokeStyle = kin.shoes > 0.97 ? theme.accent : theme.dim;
      ctx.stroke();
    }
    // Le bord de ce qu'on a ôté : la joue avant et la cloche.
    ctx.lineWidth = 1;
    ctx.strokeStyle = theme.lineStrong;
    ctx.setLineDash([4, 4]);
    circle(ctx, f, primary.u, primary.v, primary.rim);
    ctx.stroke();
    circle(ctx, f, u, v, drum.inner + drum.wall);
    ctx.stroke();
    ctx.setLineDash([]);
  }
}

/** L'embrayage centrifuge, de face et en grand : les trois masselottes, leurs axes, leurs ressorts, et la cloche qu'elles serrent. */
export function drawShoes(ctx: CanvasRenderingContext2D, theme: Theme, layout: RollerLayout, kin: RollerMotion, f: Frame2d): void {
  const { shoe, drum, size, sleeve, secondary } = layout;
  const steel = mix(theme.metal, theme.surface, 0.35);
  const out = kin.shoes * (drum.inner - shoe.outer);
  const middle = (shoe.inner + shoe.outer) / 2;
  const lining = 4 * size;
  const { from, to } = shoeArc();
  const px = (r: number, a: number) => f.x + r * Math.cos(a) * f.scale;
  const py = (r: number, a: number) => f.y - r * Math.sin(a) * f.scale;
  // La cloche : elle suit la roue. Six trous disent si elle tourne.
  ctx.fillStyle = mix(theme.metal, theme.surface, 0.8);
  circle(ctx, f, 0, 0, drum.inner);
  ctx.fill();
  ctx.fillStyle = theme.surface;
  for (let k = 0; k < 6; k++) {
    const a = kin.drumAngle + (k * TAU) / 6;
    circle(ctx, f, 25 * size * Math.cos(a), 25 * size * Math.sin(a), 5 * size);
    ctx.fill();
  }
  ctx.strokeStyle = mix(steel, theme.accent, kin.heat);
  ctx.lineWidth = drum.wall * 1.6 * f.scale;
  circle(ctx, f, 0, 0, drum.inner + drum.wall * 0.8);
  ctx.stroke();
  ctx.strokeStyle = theme.text;
  ctx.lineWidth = 2;
  for (let k = 0; k < 6; k++) {
    const a = kin.drumAngle + (k * TAU) / 6;
    ctx.beginPath();
    ctx.moveTo(px(drum.inner + 0.4 * size, a), py(drum.inner + 0.4 * size, a));
    ctx.lineTo(px(drum.inner + drum.wall * 1.5, a), py(drum.inner + drum.wall * 1.5, a));
    ctx.stroke();
  }
  // Les masselottes, écartées de ce que veut leur vitesse, et leur garniture.
  for (let k = 0; k < SHOES; k++) {
    const a = kin.secondaryAngle + (k * TAU) / SHOES;
    const cx = f.x + out * Math.cos(a) * f.scale;
    const cy = f.y - out * Math.sin(a) * f.scale;
    const sector = (r0: number, r1: number) => {
      ctx.beginPath();
      ctx.arc(cx, cy, r1 * f.scale, -(a + from), -(a + to), true);
      ctx.arc(cx, cy, r0 * f.scale, -(a + to), -(a + from), false);
      ctx.closePath();
    };
    sector(shoe.inner, shoe.outer - lining);
    ctx.fillStyle = steel;
    ctx.fill();
    ctx.strokeStyle = theme.bg;
    ctx.lineWidth = 1;
    ctx.stroke();
    sector(shoe.outer - lining, shoe.outer);
    ctx.fillStyle = mix(theme.dim, theme.accent, 0.15 + 0.85 * kin.heat);
    ctx.fill();
    // L'axe où elle pivote, et le ressort qui la tient à la suivante.
    ctx.fillStyle = theme.text;
    ctx.beginPath();
    ctx.arc(px(middle - lining, a + from + 0.16), py(middle - lining, a + from + 0.16), 2.6 * size * f.scale, 0, TAU);
    ctx.fill();
    const start = a + to - 0.1;
    const end = a + TAU / SHOES + from + 0.1;
    ctx.strokeStyle = theme.text;
    ctx.lineWidth = 1.5;
    ctx.beginPath();
    for (let i = 0; i <= 28; i++) {
      const s = i / 28;
      const r = middle - lining + out + (i === 0 || i === 28 ? 0 : (i % 2 === 0 ? 1 : -1) * 2.2 * size);
      if (i === 0) ctx.moveTo(px(r, start), py(r, start));
      else ctx.lineTo(px(r, start + (end - start) * s), py(r, start + (end - start) * s));
    }
    ctx.stroke();
  }
  // Le manchon de la poulie menée, et l'arbre de la cloche dedans.
  ctx.fillStyle = mix(theme.metal, theme.surface, 0.5);
  circle(ctx, f, 0, 0, sleeve);
  ctx.fill();
  ctx.strokeStyle = theme.bg;
  ctx.lineWidth = 1.5;
  spokes(ctx, f, 0, 0, secondary.shaft + 2 * size, sleeve, kin.secondaryAngle, SHOES);
  ctx.fillStyle = mix(theme.metal, theme.text, 0.12);
  circle(ctx, f, 0, 0, secondary.shaft);
  ctx.fill();
  ctx.fillStyle = theme.surface;
  circle(ctx, f, secondary.shaft * 0.55 * Math.cos(kin.drumAngle), secondary.shaft * 0.55 * Math.sin(kin.drumAngle), secondary.shaft * 0.2);
  ctx.fill();
}
