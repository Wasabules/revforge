/**
 * La vue 2D de l'embrayage d'une moto ou d'une monoplace : la coupe le long de l'arbre, hachurée comme un plan, et la vue de
 * face en trois secteurs qui découvrent chacun une couche. Elle lit `raceClutch.ts` et une `RaceClutchFrame`, comme la 3D.
 *
 * Les profils deviennent des `Path2D` une fois ; une image ne fait que les remplir et les déplacer.
 */
import { mix, type Theme } from './canvas';
import { type Box, type ClutchLive, FLUID_COLOR, frictionColor, HATCH_MATERIALS, makeHatch, mirrored, steelColor, toHex } from './clutchDraw2d';
import { heatColors } from './heat';
import { t, type MessageKey } from './i18n.svelte';
import { RACE_LIFT_SCALE, raceClutchLabels, raceDiaphragmX, raceOffset, type RaceClutchFrame, type RaceClutchLabel, type RaceClutchLayout, type RaceClutchPart, type RaceMaterial } from './raceClutch';
import type { Stage3D } from './render3d';

const TAU = Math.PI * 2;
const AXIS_DASH = [6, 2, 1.5, 2];
const FACE_DASH = [2, 2];
const NO_DASH: number[] = [];
const FONT = '10.5px "Inter Tight", system-ui, sans-serif';
/** Hauteur d'une ligne de noms. */
const LINE = 13;
const CARBON = '#3b3d42';
const CARBON_RED = heatColors(620).fill;
const CARBON_GLOW = heatColors(850).fill;
const OIL = '#8a5a14';
const clamp = (value: number, low: number, high: number) => (value < low ? low : value > high ? high : value);

/** Le carbone reste noir bien plus haut qu'une garniture : il rougit vers 550 °C. */
export function carbonColor(celsius: number): string {
  if (celsius < 480) return CARBON;
  if (celsius < 700) return mix(CARBON, CARBON_RED, (celsius - 480) / 220);
  return mix(CARBON_RED, CARBON_GLOW, clamp((celsius - 700) / 200, 0, 1));
}

/** Une roue ou un disque denté, vu de face, axe à l'origine : `lobes` créneaux entre `low` et `high`. */
function notched(lobes: number, low: number, high: number, share: number, bore = 0): Path2D {
  const path = new Path2D();
  const step = TAU / lobes;
  for (let k = 0; k < lobes; k++) {
    const a = k * step;
    const half = (step * share) / 2;
    if (k === 0) path.moveTo(Math.cos(a - half) * high, Math.sin(a - half) * high);
    else path.lineTo(Math.cos(a - half) * high, Math.sin(a - half) * high);
    path.arc(0, 0, high, a - half, a + half);
    path.arc(0, 0, low, a + half + step * 0.02, a + step - half - step * 0.02);
  }
  path.closePath();
  if (bore > 0) {
    path.moveTo(bore, 0);
    path.arc(0, 0, bore, 0, TAU, true);
  }
  return path;
}

interface Drawn {
  part: RaceClutchPart;
  path: Path2D;
}

export class RaceClutchPainter {
  private readonly layout: RaceClutchLayout;
  private readonly drawn: Drawn[];
  private readonly labels: RaceClutchLabel[];
  /** Les points nommés, la place des noms, leurs textes et leurs demi-largeurs : rien n'alloue à l'image. */
  private readonly anchors: Float32Array;
  private readonly places: Float32Array;
  private readonly texts: string[];
  private readonly widths: Float32Array;
  private readonly clip: Path2D;
  private readonly cups: Path2D | null = null;
  private readonly posts: Path2D | null = null;
  private readonly oil: Path2D | null = null;
  private readonly hose: Path2D;
  /** Vue de face, en millimètres. */
  private readonly face: { rim: Path2D; basket: Path2D; lined: Path2D; plain: Path2D; hub: Path2D; plate: Path2D; bolts: Path2D; diaphragm: Path2D | null; shaft: Path2D };
  private readonly faceR: number;
  private theme: Theme | null = null;
  private colors = {} as Record<RaceMaterial, string>;
  private hatches: [CanvasPattern | null, CanvasPattern | null] = [null, null];
  private hatchScale = 0;
  private heatKey = NaN;
  private lining = '';
  private steel = '';
  scale = 1;

  constructor(layout: RaceClutchLayout) {
    this.layout = layout;
    const l = layout;
    this.drawn = l.parts.map((part) => ({ part, path: mirrored(part.points) }));
    this.labels = raceClutchLabels(l);
    this.anchors = new Float32Array(this.labels.length * 2);
    this.places = new Float32Array(this.labels.length * 2);
    this.texts = this.labels.map(() => '');
    this.widths = new Float32Array(this.labels.length);
    const clip = new Path2D();
    clip.rect(l.xMin - 4, -l.rMax - 4, l.xMax - l.xMin + 8, l.rMax - l.rMin + 8);
    this.clip = clip;
    if (l.springs) {
      const { at, coil, wire, from, to } = l.springs;
      const wide = coil + wire;
      const cups = new Path2D();
      const posts = new Path2D();
      for (const side of [-1, 1]) {
        const y = side * at;
        cups.rect(from - 2.4, y - wide - 2.6, l.xe + 1 - from + 2.4, 2);
        cups.rect(from - 2.4, y + wide + 0.6, l.xe + 1 - from + 2.4, 2);
        cups.rect(from - 2.4, y - wide - 2.6, 2.4, wide - 2.4);
        cups.rect(from - 2.4, y + 5, 2.4, wide - 2.4);
        // Le plot de la noix, la rondelle et la vis.
        posts.rect(17, y - 4.4, to - 17, 8.8);
        posts.rect(to, y - wide, 2, 2 * wide);
        posts.rect(to + 2, y - 4.6, 5, 9.2);
      }
      this.cups = cups;
      this.posts = posts;
    }
    if (l.wet) {
      // L'huile du moteur, où trempe le bas de la cloche.
      const oil = new Path2D();
      const low = l.R + 13;
      const high = l.R - 9;
      oil.moveTo(-26, high);
      oil.lineTo(l.xe + 21, high);
      oil.lineTo(l.xe + 9, low);
      oil.lineTo(-26, low + 1);
      oil.closePath();
      this.oil = oil;
    }
    const hose = new Path2D();
    const y0 = -this.commandR();
    if (l.primary) {
      hose.moveTo(-134, -17);
      hose.lineTo(-134, y0 + 46);
      hose.quadraticCurveTo(-134, y0 + 30, -128, y0 + 6);
    } else {
      const x = l.slave.end - 6;
      hose.moveTo(x, -l.slave.outer - 5);
      hose.lineTo(x, y0);
      hose.lineTo(x + 18, y0);
    }
    this.hose = hose;

    this.faceR = Math.max(l.R, l.primary ? l.primary.wheel + 1.6 : 0) + 1;
    const plates = l.fingers;
    const tab = (TAU / plates) * 0.3;
    const basket = new Path2D();
    for (let k = 0; k < plates; k++) {
      const a = ((k + 0.5) / plates) * TAU;
      const half = TAU / plates / 2 - tab / 2 - 0.012;
      basket.moveTo(Math.cos(a - half) * l.R, Math.sin(a - half) * l.R);
      basket.arc(0, 0, l.R, a - half, a + half);
      basket.arc(0, 0, l.ro + 0.6, a + half, a - half, true);
      basket.closePath();
    }
    const plate = new Path2D();
    const bolts = new Path2D();
    let diaphragm: Path2D | null = null;
    plate.arc(0, 0, l.ro - 2, 0, TAU);
    if (l.springs) {
      for (let k = 0; k < l.springs.count; k++) {
        const a = (k / l.springs.count) * TAU;
        const x = Math.cos(a) * l.springs.at;
        const y = Math.sin(a) * l.springs.at;
        for (const r of [l.springs.coil + 2.4, 4.8]) {
          bolts.moveTo(x + r, y);
          bolts.arc(x, y, r, 0, TAU);
        }
      }
    }
    if (l.diaphragm) {
      const { fulcrumR, tipR, fingers } = l.diaphragm;
      diaphragm = new Path2D();
      for (let k = 0; k < fingers; k++) {
        const a = (k / fingers) * TAU;
        const inner = (TAU / fingers) * 0.36;
        const outer = (TAU / fingers) * 0.42;
        const x = (r: number, da: number) => Math.cos(a + da) * r;
        const y = (r: number, da: number) => Math.sin(a + da) * r;
        diaphragm.moveTo(x(tipR, -inner), y(tipR, -inner));
        diaphragm.lineTo(x(fulcrumR * 0.84, -outer), y(fulcrumR * 0.84, -outer));
        diaphragm.lineTo(x(fulcrumR * 0.84, outer), y(fulcrumR * 0.84, outer));
        diaphragm.lineTo(x(tipR, inner), y(tipR, inner));
        diaphragm.closePath();
      }
      diaphragm.moveTo(fulcrumR + 1.5, 0);
      diaphragm.arc(0, 0, fulcrumR + 1.5, 0, TAU);
      diaphragm.moveTo(fulcrumR * 0.83, 0);
      diaphragm.arc(0, 0, fulcrumR * 0.83, 0, TAU, true);
    }
    const s = l.size.outer / 97;
    // Le disque qu'entraîne la cloche a ses languettes dehors ; celui que mène la noix, ses cannelures dedans.
    const outside = (low: number, bore: number) => notched(plates, low, l.R - 0.5, 0.28, bore);
    const inside = (outer: number, bore: number) => {
      const path = new Path2D();
      path.arc(0, 0, outer, 0, TAU);
      path.addPath(notched(l.wet ? 40 : 30, bore, bore + 2.2, 0.5));
      return path;
    };
    this.face = {
      rim: l.primary ? notched(l.primary.wheelTeeth, l.primary.wheel - 2, l.primary.wheel + 1.4, 0.42, l.R + 0.4) : new Path2D(),
      basket,
      lined: l.wet ? outside(l.ro, l.ri) : inside(l.ro, 24.4 * s),
      plain: l.wet ? inside(l.ro - 2, l.ri - 3) : outside(l.ro - 0.5, l.ri),
      hub: notched(l.wet ? 40 : 30, (l.wet ? l.ri - 5 : 22 * s), (l.wet ? l.ri - 3 : 24 * s), 0.5),
      plate, bolts, diaphragm,
      shaft: notched(22, l.shaftR - 1.6, l.shaftR, 0.5, l.boreR),
    };
  }

  /** Hauteur de la commande sur la coupe : au-dessus de l'arbre, là où rien d'autre ne passe. */
  private commandR(): number {
    return this.layout.rMax - 18;
  }

  private refresh(ctx: CanvasRenderingContext2D, theme: Theme, scale: number, heat: number): void {
    if (theme !== this.theme) {
      const metal = toHex(theme.metal);
      const text = toHex(theme.text);
      const bg = toHex(theme.bg);
      this.colors = {
        cast: metal, steel: mix(metal, text, 0.35), sheet: mix(metal, text, 0.18), friction: '#8a6a48', ring: mix(metal, bg, 0.3), race: mix(metal, text, 0.6),
        carrier: mix(metal, bg, 0.55), brass: '#c69a52', shaft: mix(metal, text, 0.45), housing: mix(metal, bg, 0.5), crank: mix(metal, bg, 0.25), rubber: '#1c1d1f',
        lever: toHex(theme.cool), carbon: CARBON, alloy: mix(metal, text, 0.1),
      };
      this.heatKey = NaN;
    }
    if (theme !== this.theme || scale !== this.hatchScale) this.hatches = [makeHatch(ctx, theme.bg, 0, scale), makeHatch(ctx, theme.bg, 1, scale)];
    this.theme = theme;
    this.hatchScale = scale;
    const key = Math.round(heat);
    if (key !== this.heatKey) {
      this.heatKey = key;
      this.lining = this.layout.wet ? frictionColor(key) : carbonColor(key);
      this.steel = this.layout.wet ? steelColor(theme, key) : this.lining;
    }
  }

  private fillOf(part: RaceClutchPart): string {
    if (part.group === 'pack') return part.material === 'steel' ? this.steel : this.lining;
    if (part.material === 'carbon') return this.lining;
    return this.colors[part.material];
  }

  drawSection(ctx: CanvasRenderingContext2D, theme: Theme, frame: RaceClutchFrame, live: ClutchLive, box: Box, labels: boolean): void {
    const l = this.layout;
    const spanX = l.xMax - l.xMin;
    const spanR = l.rMax - l.rMin;
    const S = Math.min(box.w / spanX, box.h / spanR);
    this.scale = S;
    this.refresh(ctx, theme, S, live.heat);
    const ox = box.x + (box.w - spanX * S) / 2 - l.xMin * S;
    const oy = box.y + (box.h - spanR * S) / 2 + l.rMax * S;
    const px = 1 / S;
    ctx.save();
    ctx.translate(ox, oy);
    ctx.scale(S, S);
    ctx.save();
    ctx.clip(this.clip);

    // Les axes, en trait mixte : l'embrayage, et le vilebrequin qui l'entraîne par la réduction primaire.
    ctx.strokeStyle = theme.line;
    ctx.lineWidth = px;
    ctx.setLineDash(AXIS_DASH);
    ctx.beginPath();
    ctx.moveTo(l.xMin, 0);
    ctx.lineTo(l.xMax, 0);
    if (l.primary) {
      ctx.moveTo(-70, -l.primary.centre);
      ctx.lineTo(24, -l.primary.centre);
    }
    ctx.stroke();
    ctx.setLineDash(NO_DASH);

    if (this.oil) {
      ctx.fillStyle = OIL;
      ctx.globalAlpha = 0.45;
      ctx.fill(this.oil);
      ctx.globalAlpha = 1;
    }
    if (l.primary) this.drawPinion(ctx, theme, frame, px);

    for (let k = 0; k < this.drawn.length; k++) {
      const { part, path } = this.drawn[k];
      const offset = raceOffset(l, part, frame);
      ctx.save();
      ctx.translate(offset, 0);
      ctx.fillStyle = this.fillOf(part);
      ctx.fill(path);
      const material = part.material === 'alloy' ? 'cast' : part.material;
      const hatch = part.group === 'pack' || material === 'carbon' ? undefined : HATCH_MATERIALS[material];
      const pattern = hatch === undefined ? null : this.hatches[hatch];
      if (pattern) {
        ctx.fillStyle = pattern;
        ctx.fill(path);
      }
      ctx.strokeStyle = theme.bg;
      ctx.lineWidth = 0.55 * px;
      ctx.stroke(path);
      ctx.restore();
    }
    if (l.springs) this.drawSprings(ctx, theme, frame, px);
    if (l.diaphragm) this.drawDiaphragm(ctx, theme, frame, px);
    if (l.primary) this.edgeTeeth(ctx, theme, -13, 0, 0, l.primary.wheel, l.primary.wheelTeeth, frame.basketAngle, px);

    // La lueur, là où ça frotte.
    const from = l.wet ? 120 : 480;
    if (live.heat > from) {
      ctx.fillStyle = CARBON_GLOW;
      ctx.globalAlpha = clamp((live.heat - from) / 500, 0, 0.6);
      for (let side = -1; side <= 1; side += 2) ctx.fillRect(l.x0, side > 0 ? l.ri : -l.ro, l.stack + frame.lift * RACE_LIFT_SCALE, l.ro - l.ri);
      ctx.globalAlpha = 1;
    }

    // Traits de peinture : on lit la rotation de la cloche et de l'arbre jusque sur la coupe.
    this.mark(ctx, theme.bg, l.xe, l.R - 2.2, frame.basketAngle, px);
    this.mark(ctx, theme.bg, l.primary ? -66 : l.slave.end + 26, l.shaftR - 2.5, frame.hubAngle * 2, px);
    this.drawSlave(ctx, theme, frame, px);
    ctx.restore();
    this.drawCommand(ctx, theme, frame, px);
    ctx.restore();
    if (labels) this.drawLabels(ctx, theme, frame, ox, oy, S, box);
  }

  private mark(ctx: CanvasRenderingContext2D, color: string, x: number, r: number, angle: number, px: number): void {
    ctx.fillStyle = color;
    ctx.globalAlpha = 0.45 + 0.55 * Math.abs(Math.sin(angle));
    ctx.fillRect(x - 1.6 * px, -r * Math.cos(angle) - 1.6 * px, 3.2 * px, 3.2 * px);
    ctx.globalAlpha = 1;
  }

  /** Les dents d'une roue vue par la tranche, qui défilent. */
  private edgeTeeth(ctx: CanvasRenderingContext2D, theme: Theme, x0: number, x1: number, y: number, radius: number, teeth: number, angle: number, px: number): void {
    const step = TAU / teeth;
    const start = ((angle % step) + step) % step;
    ctx.strokeStyle = theme.bg;
    ctx.globalAlpha = 0.6;
    ctx.lineWidth = 0.8 * px;
    ctx.beginPath();
    for (let a = -Math.PI / 2 + start; a < Math.PI / 2; a += step) {
      const v = Math.sin(a) * radius;
      if (Math.abs(v) < radius * 0.85) continue;
      ctx.moveTo(x0, y + v);
      ctx.lineTo(x1, y + v);
    }
    ctx.stroke();
    ctx.globalAlpha = 1;
  }

  /** Le vilebrequin et son pignon primaire, coupés comme le reste. */
  private drawPinion(ctx: CanvasRenderingContext2D, theme: Theme, frame: RaceClutchFrame, px: number): void {
    const { centre, pinion, pinionTeeth } = this.layout.primary!;
    ctx.strokeStyle = theme.bg;
    ctx.lineWidth = 0.6 * px;
    for (const [x0, x1, r, material] of [[-64, -34, 40, 'crank'], [-34, 14, 17, 'crank'], [-13.5, 0.5, pinion, 'ring']] as const) {
      ctx.fillStyle = this.colors[material];
      ctx.fillRect(x0, -centre - r, x1 - x0, 2 * r);
      const pattern = this.hatches[material === 'ring' ? 0 : 1];
      if (pattern) {
        ctx.fillStyle = pattern;
        ctx.fillRect(x0, -centre - r, x1 - x0, 2 * r);
      }
      ctx.strokeRect(x0, -centre - r, x1 - x0, 2 * r);
    }
    this.edgeTeeth(ctx, theme, -13.5, 0.5, -centre, pinion, pinionTeeth, frame.crankAngle, px);
  }

  /** Les ressorts d'une moto : le plateau les comprime contre les rondelles des vis, qui tiennent à la noix. */
  private drawSprings(ctx: CanvasRenderingContext2D, theme: Theme, frame: RaceClutchFrame, px: number): void {
    const { at, coil, wire, from, to } = this.layout.springs!;
    const lift = frame.lift * RACE_LIFT_SCALE;
    ctx.fillStyle = this.colors.alloy;
    ctx.strokeStyle = theme.bg;
    ctx.lineWidth = 0.5 * px;
    ctx.fill(this.posts!);
    ctx.stroke(this.posts!);
    ctx.save();
    ctx.translate(lift, 0);
    ctx.fill(this.cups!);
    ctx.stroke(this.cups!);
    ctx.restore();
    ctx.strokeStyle = this.colors.race;
    ctx.lineWidth = wire;
    ctx.lineJoin = 'round';
    const start = from + lift + wire / 2;
    const length = to - wire / 2 - start;
    const turns = 6;
    for (let side = -1; side <= 1; side += 2) {
      ctx.beginPath();
      for (let k = 0; k <= turns * 2; k++) {
        const x = start + (length * k) / (turns * 2);
        const y = side * at + (k % 2 ? coil : -coil);
        if (k === 0) ctx.moveTo(x, y);
        else ctx.lineTo(x, y);
      }
      ctx.stroke();
    }
    ctx.lineJoin = 'miter';
  }

  private drawDiaphragm(ctx: CanvasRenderingContext2D, theme: Theme, frame: RaceClutchFrame, px: number): void {
    const l = this.layout;
    const d = l.diaphragm!;
    ctx.lineCap = 'round';
    for (const [width, color] of [[2.6, theme.bg], [2, this.colors.race]] as const) {
      ctx.lineWidth = width;
      ctx.strokeStyle = color;
      for (let side = -1; side <= 1; side += 2) {
        ctx.beginPath();
        ctx.moveTo(raceDiaphragmX(l, frame, d.fulcrumR + 1.5), side * (d.fulcrumR + 1.5));
        ctx.lineTo(raceDiaphragmX(l, frame, d.pivotR), side * d.pivotR);
        ctx.lineTo(raceDiaphragmX(l, frame, d.tipR), side * d.tipR);
        ctx.stroke();
      }
    }
    ctx.lineCap = 'butt';
    ctx.lineWidth = px;
  }

  /** Le liquide derrière le piston du récepteur : il pousse la tige d'une moto, ou la butée d'une monoplace. */
  private drawSlave(ctx: CanvasRenderingContext2D, theme: Theme, frame: RaceClutchFrame, px: number): void {
    const l = this.layout;
    const s = l.slave;
    const moved = raceOffset(l, { group: 'rod', rank: -1 }, frame);
    const piston = s.rest + moved;
    ctx.fillStyle = FLUID_COLOR;
    ctx.globalAlpha = 0.85;
    const x = Math.min(piston, s.end);
    const wide = Math.abs(s.end - piston);
    if (s.inner <= 0) ctx.fillRect(x, -s.outer, wide, 2 * s.outer);
    else {
      ctx.fillRect(x, -s.outer, wide, s.outer - s.inner);
      ctx.fillRect(x, s.inner, wide, s.outer - s.inner);
    }
    ctx.globalAlpha = 1;
    ctx.strokeStyle = theme.dim;
    ctx.lineWidth = 3.4;
    ctx.stroke(this.hose);
    ctx.strokeStyle = FLUID_COLOR;
    ctx.lineWidth = 1.8;
    ctx.stroke(this.hose);
    ctx.lineWidth = px;
  }

  /** La commande : le levier au guidon d'une moto, la palette et l'électrovanne d'une monoplace. */
  private drawCommand(ctx: CanvasRenderingContext2D, theme: Theme, frame: RaceClutchFrame, px: number): void {
    const l = this.layout;
    const y0 = -this.commandR();
    ctx.lineWidth = px;
    ctx.strokeStyle = theme.text;
    if (l.primary) {
      // La poignée, le corps du maître-cylindre, son piston, et le levier qui se ferme sur la poignée.
      ctx.fillStyle = this.colors.rubber;
      ctx.beginPath();
      ctx.roundRect(-176, y0 - 7, 40, 14, 5);
      ctx.fill();
      ctx.stroke();
      ctx.fillStyle = this.colors.housing;
      ctx.beginPath();
      ctx.roundRect(-134, y0 - 8, 34, 16, 3);
      ctx.fill();
      ctx.stroke();
      const piston = -111 - frame.command * 11;
      ctx.fillStyle = FLUID_COLOR;
      ctx.fillRect(-130, y0 - 4.5, piston + 130, 9);
      ctx.fillStyle = theme.text;
      ctx.fillRect(piston, y0 - 4.5, 4, 9);
      ctx.save();
      ctx.translate(-101, y0 + 13);
      ctx.rotate(frame.command * 0.2);
      ctx.fillStyle = this.colors.lever;
      ctx.beginPath();
      ctx.moveTo(4, -14);
      ctx.lineTo(9, -13);
      ctx.lineTo(6, 4);
      ctx.quadraticCurveTo(-30, 6, -72, 13);
      ctx.lineTo(-73, 8);
      ctx.quadraticCurveTo(-32, -1, -4, -3);
      ctx.closePath();
      ctx.fill();
      ctx.stroke();
      ctx.fillStyle = theme.bg;
      ctx.beginPath();
      ctx.arc(1, 0, 2.2, 0, TAU);
      ctx.fill();
      ctx.restore();
      return;
    }
    // L'électrovanne : son tiroir ouvre le passage vers le récepteur, à la demande de la palette.
    const x = l.slave.end + 12;
    ctx.fillStyle = this.colors.housing;
    ctx.beginPath();
    ctx.roundRect(x, y0 - 9, 34, 18, 2.5);
    ctx.fill();
    ctx.stroke();
    ctx.fillStyle = theme.bg;
    ctx.fillRect(x + 3, y0 - 4, 28, 8);
    ctx.fillStyle = theme.text;
    const slide = frame.command * 7;
    for (const at of [5, 14]) ctx.fillRect(x + at + slide, y0 - 3.6, 5, 7.2);
    ctx.fillRect(x + 5 + slide, y0 - 1, 13, 2);
    // Le fil, puis la palette derrière la jante du volant.
    const px0 = l.xMax - 9;
    ctx.strokeStyle = theme.cool;
    ctx.lineWidth = 1.2;
    ctx.beginPath();
    ctx.moveTo(x + 17, y0 + 9);
    ctx.lineTo(x + 17, y0 + 18);
    ctx.lineTo(px0 - 3, y0 + 18);
    ctx.stroke();
    ctx.lineWidth = px;
    ctx.strokeStyle = theme.text;
    ctx.fillStyle = this.colors.rubber;
    ctx.beginPath();
    ctx.ellipse(px0 + 5, y0 + 2, 4.5, 11, 0, 0, TAU);
    ctx.fill();
    ctx.stroke();
    ctx.save();
    ctx.translate(px0 - 3, y0 + 18);
    ctx.rotate(frame.command * 0.32);
    ctx.fillStyle = this.colors.lever;
    ctx.beginPath();
    ctx.roundRect(-1.6, -24, 3.2, 25, 1.6);
    ctx.fill();
    ctx.stroke();
    ctx.restore();
  }

  /**
   * Les noms, une fois leurs points et leurs places connus : chacun reste dans le cadre, et celui qui en couvrirait un autre
   * s'écarte d'une ligne, vers le haut au-dessus de l'arbre et vers le bas en dessous.
   */
  private writeLabels(ctx: CanvasRenderingContext2D, theme: Theme, left: number, right: number, axis: number): void {
    const { anchors, places, texts, widths } = this;
    const count = this.labels.length;
    ctx.font = FONT;
    for (let k = 0; k < count; k++) {
      const text = t(this.labels[k].key as MessageKey);
      if (text !== texts[k]) {
        texts[k] = text;
        widths[k] = ctx.measureText(text).width / 2 + 2;
      }
      const half = widths[k];
      places[k * 2] = clamp(places[k * 2], left + half, Math.max(right - half, left + half));
      const away = places[k * 2 + 1] < axis ? -LINE : LINE;
      for (let tries = 0, other = 0; tries < 5 && other < k; other++) {
        if (Math.abs(places[k * 2] - places[other * 2]) >= half + widths[other] || Math.abs(places[k * 2 + 1] - places[other * 2 + 1]) >= LINE - 1) continue;
        places[k * 2 + 1] += away;
        tries++;
        other = -1;
      }
    }
    ctx.lineWidth = 0.9;
    ctx.strokeStyle = theme.dim;
    ctx.fillStyle = theme.text;
    ctx.globalAlpha = 0.7;
    ctx.beginPath();
    for (let k = 0; k < count; k++) {
      ctx.moveTo(places[k * 2], places[k * 2 + 1]);
      ctx.lineTo(anchors[k * 2], anchors[k * 2 + 1]);
    }
    ctx.stroke();
    ctx.globalAlpha = 1;
    ctx.beginPath();
    for (let k = 0; k < count; k++) {
      ctx.moveTo(anchors[k * 2] + 1.6, anchors[k * 2 + 1]);
      ctx.arc(anchors[k * 2], anchors[k * 2 + 1], 1.6, 0, TAU);
    }
    ctx.fill();
    ctx.textBaseline = 'middle';
    ctx.textAlign = 'center';
    ctx.lineJoin = 'round';
    ctx.lineWidth = 3;
    ctx.strokeStyle = theme.surface;
    for (let k = 0; k < count; k++) {
      ctx.strokeText(texts[k], places[k * 2], places[k * 2 + 1]);
      ctx.fillText(texts[k], places[k * 2], places[k * 2 + 1]);
    }
    ctx.lineJoin = 'miter';
    ctx.textAlign = 'left';
    ctx.textBaseline = 'alphabetic';
  }

  private drawLabels(ctx: CanvasRenderingContext2D, theme: Theme, frame: RaceClutchFrame, ox: number, oy: number, S: number, box: Box): void {
    for (let k = 0; k < this.labels.length; k++) {
      const label = this.labels[k];
      this.anchors[k * 2] = ox + (label.ax + raceOffset(this.layout, label, frame)) * S;
      this.anchors[k * 2 + 1] = oy - label.ar * S;
      this.places[k * 2] = ox + label.lx * S;
      this.places[k * 2 + 1] = oy - label.lr * S;
    }
    this.writeLabels(ctx, theme, box.x, box.x + box.w, oy);
  }

  /** Les mêmes noms, projetés depuis le plan de coupe du modèle 3D. */
  drawLabels3d(ctx: CanvasRenderingContext2D, theme: Theme, frame: RaceClutchFrame, stage: Stage3D, out: number[], width: number, height: number): void {
    for (let k = 0; k < this.labels.length; k++) {
      const label = this.labels[k];
      stage.project(out, label.ax + raceOffset(this.layout, label, frame), label.ar, 0);
      if (out[2] === 0) return;
      this.anchors[k * 2] = out[0] * width;
      this.anchors[k * 2 + 1] = out[1] * height;
      stage.project(out, label.lx, label.lr, 0);
      this.places[k * 2] = out[0] * width;
      this.places[k * 2 + 1] = clamp(out[1] * height, 10, height - 24);
    }
    stage.project(out, 0, 0, 0);
    this.writeLabels(ctx, theme, 0, width, out[1] * height);
  }

  private sector(ctx: CanvasRenderingContext2D, from: number, to: number): void {
    ctx.save();
    ctx.beginPath();
    ctx.moveTo(0, 0);
    ctx.arc(0, 0, this.faceR + 2, from, to);
    ctx.closePath();
    ctx.clip();
  }

  /**
   * La vue de face, en trois secteurs fixes. À droite, ce qui serre : plateau et ressorts, ou diaphragme. À gauche, un disque
   * que mène la cloche. En bas, un disque que mène la noix. Au centre, l'arbre de la boîte.
   */
  drawFace(ctx: CanvasRenderingContext2D, theme: Theme, frame: RaceClutchFrame, live: ClutchLive, cx: number, cy: number, R: number): void {
    const l = this.layout;
    this.refresh(ctx, theme, this.hatchScale || 1, live.heat);
    const k = R / this.faceR;
    const px = 1 / k;
    ctx.save();
    ctx.translate(cx, cy);
    ctx.scale(k, -k);
    ctx.lineWidth = px;
    ctx.strokeStyle = theme.bg;
    // La cloche et sa roue primaire, partout.
    ctx.save();
    ctx.rotate(frame.basketAngle);
    ctx.fillStyle = this.colors.ring;
    ctx.fill(this.face.rim, 'evenodd');
    ctx.stroke(this.face.rim);
    ctx.fillStyle = theme.raised;
    ctx.beginPath();
    ctx.arc(0, 0, l.R, 0, TAU);
    ctx.fill();
    ctx.restore();

    const third = TAU / 3;
    const top = TAU / 4;
    // À gauche : le disque lié à la cloche.
    this.sector(ctx, top, top + third);
    ctx.rotate(frame.basketAngle);
    ctx.fillStyle = this.lining;
    ctx.fill(l.wet ? this.face.lined : this.face.plain, 'evenodd');
    ctx.stroke(l.wet ? this.face.lined : this.face.plain);
    if (l.wet) this.pads(ctx, theme);
    ctx.restore();
    // En bas : celui que mène la noix, ou le moyeu.
    this.sector(ctx, top + third, top + 2 * third);
    ctx.rotate(frame.hubAngle);
    ctx.fillStyle = l.wet ? this.steel : this.lining;
    ctx.fill(l.wet ? this.face.plain : this.face.lined, 'evenodd');
    ctx.stroke(l.wet ? this.face.plain : this.face.lined);
    ctx.restore();
    // La noix, dans ces deux secteurs.
    this.sector(ctx, top, top + 2 * third);
    ctx.rotate(frame.hubAngle);
    ctx.fillStyle = this.colors.alloy;
    ctx.fill(this.face.hub);
    ctx.stroke(this.face.hub);
    ctx.restore();
    // À droite : ce qui serre.
    this.sector(ctx, top + 2 * third, top + TAU);
    ctx.rotate(l.springs ? frame.hubAngle : frame.basketAngle);
    ctx.fillStyle = l.springs ? this.colors.alloy : this.lining;
    ctx.fill(this.face.plate);
    ctx.stroke(this.face.plate);
    if (this.face.diaphragm) {
      ctx.fillStyle = this.colors.race;
      ctx.fill(this.face.diaphragm);
      ctx.lineWidth = 0.7 * px;
      ctx.stroke(this.face.diaphragm);
      ctx.lineWidth = px;
    }
    ctx.restore();

    // Les doigts de la cloche passent par-dessus tout, avec un repère peint.
    ctx.save();
    ctx.rotate(frame.basketAngle);
    ctx.fillStyle = l.wet ? this.colors.alloy : this.colors.steel;
    ctx.fill(this.face.basket);
    ctx.stroke(this.face.basket);
    ctx.strokeStyle = theme.text;
    ctx.lineWidth = 2;
    ctx.beginPath();
    ctx.arc(0, 0, l.R - 2, 0.1, 0.34);
    ctx.stroke();
    ctx.restore();

    ctx.save();
    ctx.rotate(frame.hubAngle);
    if (l.springs) {
      this.sector(ctx, top + 2 * third - frame.hubAngle, top + TAU - frame.hubAngle);
      ctx.strokeStyle = this.colors.race;
      ctx.lineWidth = 2;
      ctx.stroke(this.face.bolts);
      ctx.restore();
    }
    ctx.fillStyle = this.colors.shaft;
    ctx.strokeStyle = theme.bg;
    ctx.lineWidth = px;
    ctx.fill(this.face.shaft, 'evenodd');
    ctx.stroke(this.face.shaft);
    ctx.restore();

    ctx.strokeStyle = theme.bg;
    ctx.lineWidth = 1.2 * px;
    ctx.setLineDash(FACE_DASH);
    ctx.beginPath();
    for (let i = 0; i < 3; i++) {
      const a = top + i * third;
      ctx.moveTo(Math.cos(a) * (l.shaftR + 2), Math.sin(a) * (l.shaftR + 2));
      ctx.lineTo(Math.cos(a) * (l.ro - 1), Math.sin(a) * (l.ro - 1));
    }
    ctx.stroke();
    ctx.setLineDash(NO_DASH);
    ctx.restore();

    if (R < 70) return;
    ctx.font = '10px "Inter Tight", system-ui, sans-serif';
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';
    ctx.lineWidth = 2.5;
    ctx.strokeStyle = theme.surface;
    ctx.fillStyle = theme.text;
    for (let i = 0; i < 3; i++) {
      const a = top + (i + 0.5) * third;
      const key = i === 2 ? (l.springs ? 'clutch.race.plate' : 'clutch.diaphragm') : i === 0 ? (l.wet ? 'clutch.race.lined' : 'clutch.race.driving') : l.wet ? 'clutch.race.steel' : 'clutch.race.driven';
      const text = t(key);
      const x = cx + Math.cos(a) * R * 0.72;
      const y = cy - Math.sin(a) * R * 0.76;
      ctx.strokeText(text, x, y);
      ctx.fillText(text, x, y);
    }
    ctx.textAlign = 'left';
    ctx.textBaseline = 'alphabetic';
  }

  /** Les tampons collés d'un disque garni, séparés par les rainures où passe l'huile. */
  private pads(ctx: CanvasRenderingContext2D, theme: Theme): void {
    const l = this.layout;
    ctx.strokeStyle = theme.bg;
    ctx.globalAlpha = 0.55;
    ctx.lineWidth = 1.3;
    ctx.beginPath();
    for (let k = 0; k < 36; k++) {
      const a = (k / 36) * TAU;
      ctx.moveTo(Math.cos(a) * l.ri, Math.sin(a) * l.ri);
      ctx.lineTo(Math.cos(a) * (l.ro - 0.6), Math.sin(a) * (l.ro - 0.6));
    }
    ctx.stroke();
    ctx.globalAlpha = 1;
  }

  /** Une barre de 50 mm, à l'échelle de la coupe. */
  drawScale(ctx: CanvasRenderingContext2D, theme: Theme, x: number, y: number): void {
    drawClutchScale(ctx, theme, this.scale, x, y);
  }

  drawNote(ctx: CanvasRenderingContext2D, theme: Theme, x: number, y: number, align: CanvasTextAlign): void {
    ctx.fillStyle = theme.dim;
    ctx.font = '10px "Inter Tight", system-ui, sans-serif';
    ctx.textAlign = align;
    ctx.textBaseline = 'alphabetic';
    ctx.fillText(t('clutch.note.lift', { factor: RACE_LIFT_SCALE }), x, y);
    ctx.textAlign = 'left';
  }
}

/** Une barre de 50 mm à l'échelle `scale` (pixels par millimètre), son bout gauche en (x, y) : la même sur tous les embrayages. */
export function drawClutchScale(ctx: CanvasRenderingContext2D, theme: Theme, scale: number, x: number, y: number): void {
  const length = 50 * scale;
  ctx.strokeStyle = theme.text;
  ctx.lineWidth = 1.4;
  ctx.beginPath();
  ctx.moveTo(x, y - 4);
  ctx.lineTo(x, y);
  ctx.lineTo(x + length, y);
  ctx.lineTo(x + length, y - 4);
  ctx.stroke();
  ctx.lineWidth = 1;
  ctx.beginPath();
  for (let k = 1; k < 5; k++) {
    ctx.moveTo(x + (length * k) / 5, y - 2.5);
    ctx.lineTo(x + (length * k) / 5, y);
  }
  ctx.stroke();
  ctx.font = '10px "Inter Tight", system-ui, sans-serif';
  ctx.textAlign = 'center';
  ctx.textBaseline = 'alphabetic';
  ctx.fillStyle = theme.text;
  ctx.fillText(t('clutch.scale'), x + length / 2, y - 6);
  ctx.textAlign = 'left';
}
