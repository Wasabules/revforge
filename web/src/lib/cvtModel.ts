/**
 * Le variateur d'une CVT à l'écran : deux poulies dont une joue coulisse, et une courroie d'acier poussante dont la longueur ne
 * change pas. Sans DOM ni WebGL : la coupe 2D (`cvtPaint2d.ts`) et la scène 3D (`cvtScene.ts`) dessinent le même état.
 *
 * Les rayons, l'entraxe et la courroie sont ceux du C++ (`cvtRadii`, cvt.cpp, que cvt.spec.ts compare au WASM). La largeur de la
 * courroie, les épaisseurs et la place du réducteur ne sont que du dessin.
 *
 * Repère d'une vue de face, en mm : `u` vers la droite, `v` vers le haut, la poulie primaire à l'origine. `x` suit les arbres, le
 * moteur du côté négatif.
 */
import type { BoxSpec, CvtBox } from './engine';

/** La boîte de référence de cvt.cpp : entraxe, plus petit rayon, rapport le plus court. */
const REFERENCE_CENTER = 171;
const REFERENCE_SMALL = 32.5;
const REFERENCE_LOW = 2.65;
/** L'angle des flasques, celui de cvt.cpp. */
export const HALF_ANGLE = (11 * Math.PI) / 180;
const TAN = Math.tan(HALF_ANGLE);
const TAU = Math.PI * 2;

/** Un élément marqué sur combien : c'est à eux qu'on voit la courroie avancer. */
export const MARKS = 9;

export const beltLength = (center: number, primary: number, secondary: number): number =>
  2 * center + Math.PI * (primary + secondary) + (secondary - primary) ** 2 / center;

/** Le rayon où court la courroie sur la poulie primaire (mm). Sur la secondaire, il vaut `ratio` fois celui-là. */
export function primaryRadius(cvt: CvtBox, ratio: number): number {
  const length = beltLength(REFERENCE_CENTER, REFERENCE_SMALL, REFERENCE_SMALL * REFERENCE_LOW);
  const a = (ratio - 1) ** 2 / REFERENCE_CENTER;
  const b = Math.PI * (1 + ratio);
  const c = length - 2 * REFERENCE_CENTER;
  return ((2 * c) / (b + Math.sqrt(b * b + 4 * a * c))) * (cvt.centerMm / REFERENCE_CENTER);
}

export interface Pulley {
  u: number;
  v: number;
  /** Rayons extrêmes de la courroie, rayon des joues, de l'arbre et du piston. */
  least: number;
  most: number;
  rim: number;
  shaft: number;
  piston: number;
  /** De quel côté est la joue fixe : -1 vers le moteur, 1 à l'opposé. Elle est inversée d'une poulie à l'autre, pour que la courroie reste droite. */
  fixed: -1 | 1;
  /** Le flanc de la joue fixe au plus petit rayon (mm, le long de l'arbre). */
  flank: number;
}

export interface CvtGear {
  u: number;
  v: number;
  teeth: number;
  radius: number;
  /** Le module apparent (mm), et l'angle où poser les dents pour qu'elles tombent dans les creux de la roue qui l'entraîne. */
  module: number;
  phase: number;
}

export interface CvtLayout {
  cvt: CvtBox;
  /** La taille, face à la boîte de référence. */
  size: number;
  /** L'inclinaison de la ligne des centres (radians). */
  lead: number;
  primary: Pulley;
  secondary: Pulley;
  /** Largeur de la courroie sur sa ligne primitive, hauteur d'un élément au-dessus et au-dessous d'elle (mm). */
  beltWidth: number;
  above: number;
  below: number;
  /** Épaisseur du dos d'une joue, à la jante. */
  back: number;
  moduleT: number;
  moduleN: number;
  helix: number;
  /** Le réducteur : pignon de la poulie secondaire, roue, pignon de pont, couronne (absents d'un pont conique). */
  gears: { driver: CvtGear; driven: CvtGear; pinion: CvtGear | null; ring: CvtGear | null };
  gearFace: number;
  converter: { radius: number; x0: number; x1: number };
  bounds: { u0: number; u1: number; v0: number; v1: number; x0: number; x1: number };
}

const DEG = Math.PI / 180;

/** Le calage de la roue menée, `toward` la direction de la menante vers elle : une dent en face d'un creux. Une dent sans calage pointe vers le haut. */
export function meshPhase(toward: number, driver: number, driven: number): number {
  const turns = ((toward - Math.PI / 2) * driver) / TAU;
  return toward + Math.PI / 2 + ((turns - 0.5) * TAU) / driven;
}

/** `null` si ce n'est pas une CVT. */
export function cvtLayout(box: BoxSpec): CvtLayout | null {
  const cvt = box.cvt;
  if (!cvt || cvt.centerMm <= 0) return null;
  const size = cvt.centerMm / REFERENCE_CENTER;
  const least = primaryRadius(cvt, cvt.low);
  const most = primaryRadius(cvt, cvt.high);
  const beltWidth = 28 * size;
  const above = 5 * size;
  const below = 8 * size;
  const pulley = (u: number, v: number, small: number, large: number, piston: number, fixed: -1 | 1, flank: number): Pulley =>
    ({ u, v, least: small, most: large, rim: large + above + 3 * size, shaft: small - below - 3 * size, piston: piston * size, fixed, flank });
  // Les deux joues fixes se placent pour que la courroie soit droite quand les deux rayons sont égaux.
  const even = primaryRadius(cvt, 1);
  const secondaryLeast = primaryRadius(cvt, cvt.high) * cvt.high;
  const secondaryMost = primaryRadius(cvt, cvt.low) * cvt.low;
  const middle = 62 * size;
  const theta = 20 * DEG;
  // Les surfaces des pistons de cvt.cpp : 235 et 190 cm² à la taille de référence.
  const primary = pulley(0, 0, least, most, 86, -1, middle - beltWidth / 2 + TAN * (even - least));
  const secondary = pulley(cvt.centerMm * Math.cos(theta), cvt.centerMm * Math.sin(theta), secondaryLeast, secondaryMost, 78, 1, middle + beltWidth / 2 - TAN * (even - secondaryLeast));

  const helix = box.helix * DEG;
  const moduleN = box.moduleMm;
  const moduleT = moduleN / Math.cos(helix);
  const pair = box.gears[0] ?? { driver: 23, driven: 37 };
  const wheel = (u: number, v: number, teeth: number, module = moduleT, phase = 0): CvtGear => ({ u, v, teeth, radius: (teeth * module) / 2, module, phase });
  const driver = wheel(secondary.u, secondary.v, pair.driver);
  const first = ((pair.driver + pair.driven) * moduleT) / 2;
  const drop = -100 * DEG;
  const driven = wheel(secondary.u + first * Math.cos(drop), secondary.v + first * Math.sin(drop), pair.driven, moduleT, meshPhase(drop, pair.driver, pair.driven));
  let pinion: CvtGear | null = null;
  let ring: CvtGear | null = null;
  if (!box.hypoid && box.finalPinion > 0) {
    pinion = wheel(driven.u, driven.v, box.finalPinion, moduleT * 1.1);
    const second = ((box.finalPinion + box.finalRing) * moduleT * 1.1) / 2;
    const down = -96 * DEG;
    ring = wheel(driven.u + second * Math.cos(down), driven.v + second * Math.sin(down), box.finalRing, moduleT * 1.1, meshPhase(down, box.finalPinion, box.finalRing));
  }
  const converter = { radius: 108 * size, x0: -150 * size, x1: -62 * size };
  const low = ring ? ring.v - ring.radius : driven.v - driven.radius;
  return {
    cvt, size, lead: theta, primary, secondary, beltWidth, above, below, back: 7 * size, moduleT, moduleN, helix,
    gears: { driver, driven, pinion, ring },
    gearFace: Math.max(box.faceMm, 14 * size),
    converter,
    bounds: {
      u0: -primary.rim,
      u1: Math.max(secondary.u + secondary.rim, ring ? ring.u + ring.radius : 0),
      v0: Math.min(low, -primary.rim),
      v1: secondary.v + secondary.rim,
      x0: converter.x0,
      x1: middle + beltWidth / 2 + 58 * size,
    },
  };
}

/** Le milieu de la courroie le long d'un arbre (mm), quand elle court à ce rayon : la joue mobile s'écarte, elle glisse vers la fixe. */
export function beltX(layout: CvtLayout, pulley: Pulley, radius: number): number {
  return pulley.flank - pulley.fixed * (layout.beltWidth / 2 - TAN * (radius - pulley.least));
}

/** Où est la joue mobile : son flanc au plus petit rayon (mm, le long de l'arbre). */
export function movingFlank(layout: CvtLayout, pulley: Pulley, radius: number): number {
  return pulley.flank - pulley.fixed * (layout.beltWidth - 2 * TAN * (radius - pulley.least));
}

/**
 * La coupe d'une joue, en (x, r) : le flanc au plus petit rayon est en x = 0, la matière du côté `side`. Une joue mobile a un moyeu
 * long, qui coulisse sur l'arbre.
 */
export function sheaveProfile(layout: CvtLayout, pulley: Pulley, side: -1 | 1, moving: boolean): number[] {
  const { size, back } = layout;
  const at = (r: number) => side * TAN * (r - pulley.least);
  const rear = at(pulley.rim) + side * back;
  const hub = moving ? rear + side * 16 * size : rear;
  const sleeve = pulley.shaft + 7 * size;
  return [at(pulley.shaft), pulley.shaft, at(pulley.rim), pulley.rim, rear, pulley.rim, rear, sleeve, hub, sleeve, hub, pulley.shaft];
}

/** Le fond et la paroi du cylindre, solidaires de l'arbre, en x absolu : la joue mobile y coulisse, l'huile pousse entre les deux. */
export function cylinderProfile(layout: CvtLayout, pulley: Pulley): number[] {
  const { size, back } = layout;
  const side = -pulley.fixed;
  // La joue mobile à son plus loin : courroie au plus petit rayon.
  const far = movingFlank(layout, pulley, pulley.least) + side * (TAN * (pulley.rim - pulley.least) + back + 18 * size);
  const near = movingFlank(layout, pulley, pulley.most) + side * (TAN * (pulley.rim - pulley.least) + back * 0.4);
  const wall = 4 * size;
  const inner = Math.max(pulley.piston, pulley.rim + 1.5 * size);
  return [far + side * wall, pulley.shaft, far + side * wall, inner + wall, near, inner + wall, near, inner, far, inner, far, pulley.shaft];
}

/** L'huile du cylindre : du dos de la joue mobile au fond. */
export function chamber(layout: CvtLayout, pulley: Pulley, radius: number): { x0: number; x1: number; r0: number; r1: number } {
  const { size, back } = layout;
  const side = -pulley.fixed;
  const rear = movingFlank(layout, pulley, radius) + side * (TAN * (pulley.rim - pulley.least) + back);
  const far = movingFlank(layout, pulley, pulley.least) + side * (TAN * (pulley.rim - pulley.least) + back + 18 * size);
  return { x0: rear, x1: far, r0: pulley.shaft + 7 * size, r1: Math.max(pulley.piston, pulley.rim + 1.5 * size) };
}

/** Le contour d'un élément, vu de face : `x` en travers, `h` au-dessus de la ligne primitive. Deux fentes y tiennent les anneaux. */
export function elementOutline(layout: CvtLayout): [number, number][] {
  const w = layout.beltWidth / 2;
  const s = layout.size;
  const foot = w - TAN * layout.below;
  return [[-foot, -layout.below], [foot, -layout.below], [w, 0], [3.2 * s, 0], [3.2 * s, 2.4 * s], [w * 0.86, 2.4 * s], [w * 0.3, layout.above], [-w * 0.3, layout.above], [-w * 0.86, 2.4 * s], [-3.2 * s, 2.4 * s], [-3.2 * s, 0], [-w, 0]];
}

/** Le tracé de la courroie à un rapport donné. Un seul objet, réécrit à chaque image. */
export interface BeltPath {
  primary: number;
  secondary: number;
  /** L'inclinaison des brins sur la ligne des centres, l'arc embrassé sur la poulie primaire, un brin, le tour entier (mm). */
  tilt: number;
  arcPrimary: number;
  strand: number;
  length: number;
}

export const newBeltPath = (): BeltPath => ({ primary: 0, secondary: 0, tilt: 0, arcPrimary: 0, strand: 0, length: 0 });

export function traceBelt(layout: CvtLayout, ratio: number, out: BeltPath): BeltPath {
  return traceBetween(layout.cvt.centerMm, primaryRadius(layout.cvt, ratio), ratio, out);
}

/** La courroie entre deux poulies distantes de `center` : la menante à ce rayon, la menée à `ratio` fois ce rayon. */
export function traceBetween(center: number, primary: number, ratio: number, out: BeltPath): BeltPath {
  const secondary = primary * ratio;
  out.primary = primary;
  out.secondary = secondary;
  out.tilt = Math.asin((secondary - primary) / center);
  out.arcPrimary = Math.PI - 2 * out.tilt;
  out.strand = center * Math.cos(out.tilt);
  out.length = 2 * out.strand + primary * out.arcPrimary + secondary * (TAU - out.arcPrimary);
  return out;
}

/**
 * Le point de la courroie à la distance `out[at]` (mm) du haut de la poulie primaire, dans le sens où elle avance. `out` reçoit u, v,
 * la direction vers l'extérieur (radians) et la part du chemin d'une poulie à l'autre (0 primaire, 1 secondaire). La distance se lit
 * dans le tableau : passée en argument, elle ferait un objet par élément et par image.
 */
export function beltAt(layout: { lead: number; secondary: { u: number; v: number } }, path: BeltPath, out: Float64Array, at: number): void {
  const s = out[at];
  const arc1 = path.primary * path.arcPrimary;
  const top = Math.PI / 2 + path.tilt;
  let angle: number;
  let cu = 0;
  let cv = 0;
  let r = path.primary;
  let along = 0;
  let share = 0;
  if (s < arc1) {
    angle = top + s / path.primary;
  } else if (s < arc1 + path.strand) {
    // Le brin qui pousse : de la primaire à la secondaire, par-dessous.
    angle = -top;
    along = s - arc1;
    share = along / path.strand;
  } else if (s < path.length - path.strand) {
    angle = -top + (s - arc1 - path.strand) / path.secondary;
    cu = layout.secondary.u;
    cv = layout.secondary.v;
    r = path.secondary;
    share = 1;
  } else {
    angle = top;
    cu = layout.secondary.u;
    cv = layout.secondary.v;
    r = path.secondary;
    along = s - (path.length - path.strand);
    share = 1 - along / path.strand;
  }
  const outward = angle + layout.lead;
  // Le long d'un brin, on avance d'un quart de tour après la normale.
  out[at] = cu + r * Math.cos(outward) - along * Math.sin(outward);
  out[at + 1] = cv + r * Math.sin(outward) + along * Math.cos(outward);
  out[at + 2] = outward;
  out[at + 3] = share;
}

/** Ce que la vue lit de la télémétrie, recopié à chaque image. */
export interface CvtFrame {
  inputRpm: number;
  ratio: number;
  /** Le rapport simulé, 0 en D. */
  step: number;
  clampBar: number;
  slipMs: number;
  torqueNm: number;
  slow: number;
  frozen: boolean;
}
export const newCvtFrame = (): CvtFrame => ({ inputRpm: 0, ratio: 1, step: 0, clampBar: 0, slipMs: 0, torqueNm: 0, slow: 12, frozen: false });

/** Le mouvement : tout suit la poulie primaire par le rapport, la courroie ne glisse que si le calcul le dit. */
export class CvtMotion {
  readonly path: BeltPath;
  ratio: number;
  clampBar = 0;
  slipMs = 0;
  torqueNm = 0;
  /** Vitesse de la courroie (m/s), et régime de la poulie secondaire (tr/min). */
  beltMs = 0;
  secondaryRpm = 0;
  primaryAngle = 0;
  secondaryAngle = 0;
  drivenAngle = 0;
  ringAngle = 0;
  /** Où en est la courroie dans son tour, de 0 à 1. */
  turn = 0;
  /** u, v, direction, part du chemin : quatre nombres par élément. */
  readonly elements: Float64Array;
  readonly count: number;

  constructor(readonly layout: CvtLayout) {
    this.ratio = layout.cvt.low;
    this.count = Math.max(Math.round(layout.cvt.elements), 1);
    this.elements = new Float64Array(this.count * 4);
    this.path = traceBelt(layout, this.ratio, newBeltPath());
    this.place();
  }

  update(frame: CvtFrame, seconds: number): void {
    const glide = 1 - Math.exp(-seconds / 0.05);
    if (frame.ratio > 0) this.ratio += (frame.ratio - this.ratio) * glide;
    this.clampBar += (frame.clampBar - this.clampBar) * glide;
    this.torqueNm += (frame.torqueNm - this.torqueNm) * glide;
    this.slipMs = frame.slipMs;
    traceBelt(this.layout, this.ratio, this.path);
    const omega = (frame.inputRpm * TAU) / 60;
    this.beltMs = (omega * this.path.primary) / 1000;
    const secondary = ((this.beltMs - this.slipMs) * 1000) / this.path.secondary;
    this.secondaryRpm = (secondary * 60) / TAU;
    if (!frame.frozen) {
      const dt = seconds / frame.slow;
      const { driver, driven, pinion, ring } = this.layout.gears;
      this.primaryAngle = (this.primaryAngle + omega * dt) % TAU;
      const turned = secondary * dt;
      this.secondaryAngle = (this.secondaryAngle + turned) % TAU;
      this.drivenAngle = (this.drivenAngle - (turned * driver.teeth) / driven.teeth) % TAU;
      if (pinion && ring) this.ringAngle = (this.ringAngle + (((turned * driver.teeth) / driven.teeth) * pinion.teeth) / ring.teeth) % TAU;
      const turn = (this.turn + (this.beltMs * 1000 * dt) / this.path.length) % 1;
      this.turn = turn < 0 ? turn + 1 : turn;
    }
    this.place();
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

/** Les pièces nommées, en (x, u, v). */
export interface CvtAnchor {
  key: 'cvt.part.fixed' | 'cvt.part.moving' | 'cvt.part.belt' | 'cvt.part.cylinder' | 'cvt.part.converter' | 'cvt.part.reduction' | 'cvt.part.ring' | 'cvt.part.propshaft';
  x: number;
  u: number;
  v: number;
}

export function cvtAnchors(layout: CvtLayout, path: BeltPath, out: CvtAnchor[]): CvtAnchor[] {
  const { primary, secondary, gears, converter, size } = layout;
  const put = (i: number, key: CvtAnchor['key'], x: number, u: number, v: number) => {
    const a = out[i];
    if (a) {
      a.key = key;
      a.x = x;
      a.u = u;
      a.v = v;
    } else out[i] = { key, x, u, v };
  };
  const reach = (path.primary + path.secondary) / 2;
  // Sur le plan des deux arbres, où la 3D coupe les pièces avant.
  const along = Math.cos(layout.lead);
  const across = Math.sin(layout.lead);
  put(0, 'cvt.part.moving', movingFlank(layout, primary, path.primary) + 8 * size, -primary.rim * 0.84 * along, -primary.rim * 0.84 * across);
  put(1, 'cvt.part.fixed', secondary.flank + 8 * size, secondary.u + secondary.rim * 0.84 * along, secondary.v + secondary.rim * 0.84 * across);
  put(2, 'cvt.part.belt', beltX(layout, primary, path.primary), secondary.u * 0.5 - Math.sin(layout.lead) * reach, secondary.v * 0.5 + Math.cos(layout.lead) * reach);
  put(3, 'cvt.part.cylinder', chamber(layout, primary, path.primary).x1, primary.rim * 0.62 * along, primary.rim * 0.62 * across);
  put(4, 'cvt.part.converter', converter.x0 + 30 * size, primary.u, primary.v + converter.radius);
  put(5, 'cvt.part.reduction', 0, gears.driven.u + gears.driven.radius, gears.driven.v);
  if (gears.ring) put(6, 'cvt.part.ring', -layout.gearFace, gears.ring.u, gears.ring.v - gears.ring.radius);
  else put(6, 'cvt.part.propshaft', 60 * size, gears.driven.u, gears.driven.v);
  return out;
}
