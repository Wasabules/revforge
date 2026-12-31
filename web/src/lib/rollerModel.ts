/**
 * Le variateur à galets d'un scooter à l'écran : des galets que la rotation chasse le long de rampes, une courroie de caoutchouc crantée, un
 * ressort et une came sur la poulie menée, puis trois masselottes dans une cloche. Sans DOM ni WebGL : la coupe 2D (`rollerPaint2d.ts`) et la
 * scène 3D (`rollerScene.ts`) dessinent le même état.
 *
 * Les rayons, l'entraxe, la course et la largeur de la courroie sont ceux du C++ (roller_variator.cpp, que scooter.spec.ts compare au WASM). Les
 * épaisseurs, la forme des rampes, la cloche et la place du réducteur ne sont que du dessin.
 *
 * Même repère que la CVT (`cvtModel.ts`) : `u` vers la droite, `v` vers le haut, la poulie menante à l'origine, `x` le long des arbres, le moteur
 * du côté négatif.
 */
import { beltAt, meshPhase, newBeltPath, traceBetween, type BeltPath, type CvtGear } from './cvtModel';
import type { BoxSpec, RollerBox } from './engine';

const TAU = Math.PI * 2;
const DEG = Math.PI / 180;
/** Des flasques à 15° (`kTanHalfAngle`), et les cotes de référence de roller_variator.cpp (mm). */
export const ROLLER_HALF_ANGLE = 15 * DEG;
const TAN = Math.tan(ROLLER_HALF_ANGLE);
const REFERENCE_CENTER = 255;
const ROLLER_INNER = 27;
const ROLLER_OUTER = 39.5;
/** Un cran marqué sur combien, et les morceaux de courroie entre deux crans. */
export const BELT_MARKS = 5;
export const PER_COG = 3;
export const SHOES = 3;
/** Le jeu des masselottes au repos : dessiné trois fois trop grand, pour qu'on le voie se fermer (mm). */
const SHOE_GAP = 3;
/** Le caoutchouc rampe toujours de quelques pour cent (`rollerCreep`, 8 % au plus) : en deçà de cette part, rien ne patine. */
const CREEP_SHARE = 0.12;
/** L'embrayage à sa pleine teinte (kW). */
const HOT_KW = 1.5;

export interface RollerPulley {
  u: number;
  v: number;
  least: number;
  most: number;
  rim: number;
  shaft: number;
  /** De quel côté est la joue fixe : 1 à l'opposé du moteur, sur la poulie menante ; -1 de son côté, sur la menée. */
  fixed: -1 | 1;
  flank: number;
}

export interface RollerLayout {
  roller: RollerBox;
  size: number;
  lead: number;
  primary: RollerPulley;
  secondary: RollerPulley;
  beltWidth: number;
  above: number;
  below: number;
  /** Épaisseur d'une joue. */
  back: number;
  /** Les galets : leur rayon, et la distance de leur axe à celui du vilebrequin, aux deux bouts de leur course. */
  rollerRadius: number;
  rollerInner: number;
  rollerOuter: number;
  /** La contre-rampe : là où s'appuient les galets (mm, le long de l'arbre). */
  plate: number;
  /** Le manchon de la poulie menée, le ressort, les masselottes et la cloche. */
  sleeve: number;
  spring: { radius: number; wire: number; coils: number };
  carrier: number;
  shoe: { inner: number; outer: number; width: number };
  drum: { inner: number; wall: number; back: number };
  gears: { driver: CvtGear; driven: CvtGear; pinion: CvtGear; ring: CvtGear };
  gearFace: number;
  helix: number;
  bounds: { u0: number; u1: number; v0: number; v1: number; x0: number; x1: number };
}

/** Le rayon où court la courroie sur la poulie menante (mm) : recopie de `rollerRadii`. */
export function drivingRadius(roller: RollerBox, ratio: number): number {
  const a = (ratio - 1) ** 2 / roller.centerMm;
  const b = Math.PI * (1 + ratio);
  const c = roller.beltMm - 2 * roller.centerMm;
  return (2 * c) / (b + Math.sqrt(b * b + 4 * a * c));
}

/** `null` si ce n'est pas un variateur à galets. */
export function rollerLayout(box: BoxSpec): RollerLayout | null {
  const roller = box.roller;
  if (!roller || roller.centerMm <= 0) return null;
  const size = roller.centerMm / REFERENCE_CENTER;
  const beltWidth = roller.widthMm;
  const above = 3 * size;
  const below = 6 * size;
  const least = drivingRadius(roller, roller.low);
  const most = drivingRadius(roller, roller.high);
  const even = drivingRadius(roller, 1);
  const lead = 14 * DEG;
  const pulley = (u: number, v: number, small: number, large: number, shaft: number, fixed: -1 | 1, flank: number): RollerPulley =>
    ({ u, v, least: small, most: large, rim: large + above + 3 * size, shaft: shaft * size, fixed, flank });
  const secondaryLeast = most * roller.high;
  // Les joues fixes se font face d'une poulie à l'autre : la courroie est droite quand les deux rayons sont égaux.
  const primary = pulley(0, 0, least, most, 8, 1, beltWidth / 2 - TAN * (even - least));
  const secondary = pulley(roller.centerMm * Math.cos(lead), roller.centerMm * Math.sin(lead), secondaryLeast, least * roller.low, 7, -1, -beltWidth / 2 + TAN * (even - secondaryLeast));

  const rollerRadius = 7.5 * size;
  const rollerInner = ROLLER_INNER * size;
  const plate = primary.flank - beltWidth - 5 * size - 2 * rollerRadius;
  const back = 3 * size;
  const sleeve = 15 * size;
  const spring = { radius: 25 * size, wire: 2 * size, coils: 5 };
  // Le porte-masselottes : derrière la joue mobile, à son plus loin, avec la place du ressort comprimé.
  const farthest = secondary.flank + beltWidth + TAN * (secondary.rim - secondary.least) + back;
  const carrier = farthest + 24 * size;
  const drumInner = 53.5 * size;
  const width = 15 * size;
  const shoe = { inner: 34 * size, outer: drumInner - SHOE_GAP * size, width };
  const drum = { inner: drumInner, wall: 2.5 * size, back: carrier + 6 * size + width + 3 * size };

  const helix = box.helix * DEG;
  // Le module vient d'une boîte dimensionnée au couple ; ici, il fixe surtout la taille du réducteur à l'écran.
  const moduleT = box.moduleMm / Math.cos(helix);
  const pair = box.gears[0] ?? { driver: 13, driven: 48 };
  const wheel = (u: number, v: number, teeth: number, module: number, phase = 0): CvtGear => ({ u, v, teeth, radius: (teeth * module) / 2, module, phase });
  const fit = Math.min(1, (46 * size) / ((pair.driven * moduleT) / 2));
  const module = moduleT * fit;
  const driver = wheel(secondary.u, secondary.v, pair.driver, module);
  const down = -62 * DEG;
  const first = ((pair.driver + pair.driven) * module) / 2;
  const driven = wheel(secondary.u + first * Math.cos(down), secondary.v + first * Math.sin(down), pair.driven, module, meshPhase(down, pair.driver, pair.driven));
  const pinion = wheel(driven.u, driven.v, box.finalPinion, module * 1.1);
  const toward = 24 * DEG;
  const second = ((box.finalPinion + box.finalRing) * module * 1.1) / 2;
  const ring = wheel(driven.u + second * Math.cos(toward), driven.v + second * Math.sin(toward), box.finalRing, module * 1.1, meshPhase(toward, box.finalPinion, box.finalRing));
  const gearFace = 11 * size;
  const inner = secondary.flank - TAN * (secondary.rim - secondary.least) - back;
  return {
    roller, size, lead, primary, secondary, beltWidth, above, below, back, rollerRadius, rollerInner, rollerOuter: ROLLER_OUTER * size, plate, sleeve, spring, carrier, shoe, drum,
    gears: { driver, driven, pinion, ring }, gearFace, helix,
    bounds: {
      u0: -Math.max(primary.rim, ROLLER_OUTER * size + rollerRadius + 4 * size),
      u1: Math.max(secondary.u + secondary.rim, ring.u + ring.radius),
      v0: Math.min(-primary.rim, driven.v - driven.radius, ring.v - ring.radius),
      v1: secondary.v + Math.max(secondary.rim, drumInner + drum.wall),
      x0: Math.min(plate - 26 * size, inner - 2.6 * gearFace - 12 * size),
      x1: drum.back + 10 * size,
    },
  };
}

/** Le milieu de la courroie le long d'un arbre, et le flanc de la joue mobile au plus petit rayon, quand la courroie court à ce rayon (mm). */
export function rollerBeltX(layout: RollerLayout, pulley: RollerPulley, radius: number): number {
  return pulley.flank - pulley.fixed * (layout.beltWidth / 2 - TAN * (radius - pulley.least));
}
export function slidingFlank(layout: RollerLayout, pulley: RollerPulley, radius: number): number {
  return pulley.flank - pulley.fixed * (layout.beltWidth - 2 * TAN * (radius - pulley.least));
}

/** Où sont les galets (mm de l'axe), à cette part de leur course : l'énergie qu'ils rendent y croît comme la course. */
export function rollerDistance(layout: RollerLayout, share: number): number {
  const inner = layout.rollerInner ** 2;
  return Math.sqrt(inner + Math.min(Math.max(share, 0), 1) * (layout.rollerOuter ** 2 - inner));
}

/** Une joue simple, en (x, r) : le flanc au plus petit rayon est en x = 0, la matière du côté `side`. `hub` : jusqu'où va son moyeu, au-delà de son dos. */
export function plainSheave(layout: RollerLayout, pulley: RollerPulley, side: -1 | 1, bore: number, hub: number): number[] {
  const { size, back } = layout;
  const at = (r: number) => side * TAN * (r - pulley.least);
  const rear = at(pulley.rim) + side * back;
  const collar = bore + 4 * size;
  const inner = at(collar + 4 * size) + side * back * 1.4;
  return [at(bore), bore, at(pulley.rim), pulley.rim, rear, pulley.rim, inner, collar + 4 * size, inner + side * hub, collar, inner + side * hub, bore];
}

/** La joue mobile de la poulie menante, au rapport le plus court, en x absolu : devant, le cône ; derrière, la rampe où montent les galets. */
export function rampSheave(layout: RollerLayout): number[] {
  const { primary, size, plate, rollerRadius, rollerInner, rollerOuter, roller, back } = layout;
  const flank = slidingFlank(layout, primary, primary.least);
  const face = (r: number) => flank - TAN * (r - primary.least);
  const skirt = Math.max(primary.rim, rollerOuter + rollerRadius + 3 * size);
  const bore = primary.shaft + 3 * size;
  const points = [face(bore), bore, face(primary.rim), primary.rim, face(primary.rim) - back * 0.6, skirt, plate + rollerRadius * 0.8, skirt, plate + rollerRadius * 0.8, rollerOuter + rollerRadius + 0.6 * size];
  const steps = 10;
  for (let i = steps; i >= 0; i--) {
    const share = i / steps;
    // Le galet s'appuie d'un côté sur la contre-rampe, de l'autre sur la rampe : elle recule de ce qu'il fait avancer la joue.
    points.push(plate + 2 * rollerRadius - share * roller.travelMm, rollerDistance(layout, share) + (i === steps ? rollerRadius * 0.6 : 0));
  }
  points.push(plate + 2 * rollerRadius, rollerInner - rollerRadius * 0.8, plate + 1.5 * size, rollerInner - rollerRadius * 0.8, plate + 1.5 * size, bore);
  return points;
}

/** La contre-rampe, fixée au vilebrequin. */
export function platePoints(layout: RollerLayout): number[] {
  const { plate, size, primary, rollerOuter, rollerRadius } = layout;
  const reach = rollerOuter + rollerRadius + 1.5 * size;
  return [plate - 3 * size, primary.shaft, plate - 3 * size, reach, plate, reach, plate, primary.shaft];
}

/** La cloche : son fond, et sa paroi que serrent les masselottes. */
export function drumPoints(layout: RollerLayout): number[] {
  const { drum, secondary, carrier, size } = layout;
  const outer = drum.inner + drum.wall;
  const lip = carrier + 2 * size;
  return [drum.back, secondary.shaft, drum.back, drum.inner, lip, drum.inner, lip, outer, drum.back + drum.wall, outer, drum.back + drum.wall, secondary.shaft];
}

/** Le contour d'un morceau de courroie, `x` en travers, `h` au-dessus de la ligne où elle court : le dos seul, ou le cran. */
export function beltOutline(layout: RollerLayout, cog: boolean): [number, number][] {
  const { beltWidth, above, below } = layout;
  const at = (h: number) => beltWidth / 2 + TAN * h;
  const middle = -below * 0.3;
  return cog ? [[-at(-below), -below], [at(-below), -below], [at(middle), middle], [-at(middle), middle]] : [[-at(middle), middle], [at(middle), middle], [at(above), above], [-at(above), above]];
}

/** Une masselotte, vue de face : un arc de `SHOES` sur le tour, au repos ; `r` puis l'angle (radians), en contour. */
export const shoeArc = (): { from: number; to: number } => ({ from: -0.82, to: 0.82 });

export interface RollerFrame {
  engineRpm: number;
  secondaryRpm: number;
  drumRpm: number;
  ratio: number;
  travelMm: number;
  slipMs: number;
  /** Ce que dissipe l'embrayage (kW). */
  slipKw: number;
  slow: number;
  frozen: boolean;
}
export const newRollerFrame = (): RollerFrame => ({ engineRpm: 0, secondaryRpm: 0, drumRpm: 0, ratio: 1, travelMm: 0, slipMs: 0, slipKw: 0, slow: 12, frozen: false });

/** Le mouvement : la poulie menante suit le moteur, la menée la courroie, la cloche et tout ce qui suit les roues. */
export class RollerMotion {
  readonly path: BeltPath = newBeltPath();
  ratio: number;
  /** Où en sont les galets sur leur rampe, de 0 à 1, et les masselottes vers la cloche. */
  share = 0;
  shoes = 0;
  slipMs = 0;
  beltMs = 0;
  /** La courroie patine : au-delà de ce que rampe toujours le caoutchouc. */
  sliding = false;
  /** L'échauffement de la garniture, de 0 à 1 : ce que l'embrayage dissipe, lissé (un repère pour l'œil, pas une température). */
  heat = 0;
  secondaryRpm = 0;
  drumRpm = 0;
  primaryAngle = 0;
  secondaryAngle = 0;
  drumAngle = 0;
  drivenAngle = 0;
  ringAngle = 0;
  turn = 0;
  readonly elements: Float64Array;
  readonly count: number;

  constructor(readonly layout: RollerLayout) {
    this.ratio = layout.roller.low;
    this.count = Math.max(Math.round(layout.roller.cogs), 8) * PER_COG;
    this.elements = new Float64Array(this.count * 4);
    this.trace();
    this.place();
  }

  /** Le régime de la poulie menée où les masselottes touchent la cloche. */
  get biteRpm(): number {
    return this.layout.roller.clutchInRpm / this.layout.roller.low;
  }

  update(frame: RollerFrame, seconds: number): void {
    const { layout } = this;
    const glide = 1 - Math.exp(-seconds / 0.05);
    if (frame.ratio > 0) this.ratio += (frame.ratio - this.ratio) * glide;
    const share = layout.roller.travelMm > 0 ? Math.min(Math.max(frame.travelMm / layout.roller.travelMm, 0), 1) : 0;
    this.share += (share - this.share) * glide;
    this.slipMs = frame.slipMs;
    this.secondaryRpm = frame.secondaryRpm;
    this.drumRpm = frame.drumRpm;
    // Les ressorts retiennent les masselottes jusqu'aux deux tiers du régime de prise, puis elles s'écartent.
    const spun = Math.min(Math.max((frame.secondaryRpm / Math.max(this.biteRpm, 1) - 0.65) / 0.35, 0), 1);
    this.shoes += (spun - this.shoes) * glide;
    this.trace();
    const omega = (frame.engineRpm * TAU) / 60;
    this.beltMs = (omega * this.path.primary) / 1000;
    this.sliding = this.slipMs > Math.max(CREEP_SHARE * this.beltMs, 0.5);
    this.heat += (Math.min(frame.slipKw / HOT_KW, 1) - this.heat) * (1 - Math.exp(-seconds / 0.4));
    if (!frame.frozen) {
      const dt = seconds / frame.slow;
      const { driver, driven, pinion, ring } = layout.gears;
      this.primaryAngle = (this.primaryAngle + omega * dt) % TAU;
      this.secondaryAngle = (this.secondaryAngle + ((frame.secondaryRpm * TAU) / 60) * dt) % TAU;
      const turned = ((frame.drumRpm * TAU) / 60) * dt;
      this.drumAngle = (this.drumAngle + turned) % TAU;
      this.drivenAngle = (this.drivenAngle - (turned * driver.teeth) / driven.teeth) % TAU;
      this.ringAngle = (this.ringAngle + (((turned * driver.teeth) / driven.teeth) * pinion.teeth) / ring.teeth) % TAU;
      const turn = (this.turn + (this.beltMs * 1000 * dt) / this.path.length) % 1;
      this.turn = turn < 0 ? turn + 1 : turn;
    }
    this.place();
  }

  private trace(): void {
    traceBetween(this.layout.roller.centerMm, drivingRadius(this.layout.roller, this.ratio), this.ratio, this.path);
  }

  private place(): void {
    const { path, count, elements, layout } = this;
    const pitch = path.length / count;
    const offset = this.turn * path.length;
    for (let i = 0; i < count; i++) {
      let s = offset + i * pitch;
      if (s >= path.length) s -= path.length;
      elements[i * 4] = s;
      beltAt(layout, path, elements, i * 4);
    }
  }
}

export interface RollerAnchor {
  key: 'rollers.part.moving' | 'rollers.part.rollers' | 'rollers.part.belt' | 'rollers.part.spring' | 'rollers.part.shoes' | 'rollers.part.drum' | 'rollers.part.reduction' | 'rollers.part.fan';
  x: number;
  u: number;
  v: number;
}

export function rollerAnchors(layout: RollerLayout, kin: RollerMotion, out: RollerAnchor[]): RollerAnchor[] {
  const { primary, secondary, gears, size, plate, rollerRadius, spring, carrier, shoe, drum, bounds } = layout;
  const { path } = kin;
  const put = (i: number, key: RollerAnchor['key'], x: number, u: number, v: number) => {
    const a = out[i];
    if (a) {
      a.key = key;
      a.x = x;
      a.u = u;
      a.v = v;
    } else out[i] = { key, x, u, v };
  };
  const along = Math.cos(layout.lead);
  const across = Math.sin(layout.lead);
  const reach = (path.primary + path.secondary) / 2;
  const distance = rollerDistance(layout, kin.share);
  put(0, 'rollers.part.moving', slidingFlank(layout, primary, path.primary) - 2 * size, -primary.rim * 0.9 * along, -primary.rim * 0.9 * across);
  put(1, 'rollers.part.rollers', plate + rollerRadius, -distance * along, -distance * across);
  put(2, 'rollers.part.belt', 0, secondary.u * 0.5 - across * reach, secondary.v * 0.5 + along * reach);
  put(3, 'rollers.part.spring', (slidingFlank(layout, secondary, path.secondary) + layout.carrier) / 2 + 4 * size, secondary.u + spring.radius * along, secondary.v + spring.radius * across);
  put(4, 'rollers.part.shoes', carrier + 6 * size + shoe.width / 2, secondary.u + shoe.outer * 0.86 * along, secondary.v + shoe.outer * 0.86 * across);
  put(5, 'rollers.part.drum', drum.back, secondary.u + (drum.inner + drum.wall) * along, secondary.v + (drum.inner + drum.wall) * across);
  put(6, 'rollers.part.reduction', bounds.x0 + 20 * size, gears.ring.u + gears.ring.radius * 0.7, gears.ring.v - gears.ring.radius * 0.7);
  put(7, 'rollers.part.fan', primary.flank + TAN * (primary.rim - primary.least) + layout.back + 5 * size, primary.rim * 0.7 * along, primary.rim * 0.7 * across);
  return out;
}
