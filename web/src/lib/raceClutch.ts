/**
 * L'embrayage d'une moto et celui d'une monoplace, sans rien dessiner : leurs cotes, leur commande, et la coupe en millimètres
 * que la 2D découpe et que la 3D tourne, comme `clutchSection.ts` pour une voiture.
 *
 * Moto : multidisque humide. Le vilebrequin entraîne la cloche par la réduction primaire ; les disques garnis tournent avec
 * elle, les lisses avec la noix, donc avec la boîte. Des ressorts hélicoïdaux serrent l'empilage. Au levier, une tige au cœur
 * de l'arbre primaire pousse le plateau vers l'extérieur.
 * Monoplace : multidisque à sec, tout carbone, en bout de vilebrequin. Les disques menés tournent avec le moyeu, les disques
 * intermédiaires avec la cage. Un diaphragme serre ; une palette au volant ouvre une électrovanne, et un récepteur annulaire
 * pousse ses doigts.
 *
 * Rien n'en revient au calcul. La simulation ne donne qu'une part de couple, `clutchShare` ; la levée s'en déduit, comme sur
 * l'embrayage d'une voiture. `x` court le long de l'arbre : vers la boîte sur une monoplace, vers l'extérieur du moteur, donc
 * la droite de la machine, sur une moto. `r` part de l'axe.
 */
import type { PartMaterial } from './clutchSection';
import { type EngineFamily, clutchStackMm, PRIMARY_RATIO, PRIMARY_TEETH, raceClutchSize, type RaceClutchSize } from './machine';

/** Ce à quoi une pièce est solidaire. `pack` : un disque de l'empilage, à son rang. */
export type RaceGroup = 'crank' | 'basket' | 'hub' | 'plate' | 'rod' | 'race' | 'static' | 'pack';
export type RaceMaterial = PartMaterial | 'carbon' | 'alloy';

export interface RaceClutchPart {
  id: string;
  material: RaceMaterial;
  group: RaceGroup;
  /** Contour fermé x, r, x, r… sur le demi-plan r > 0. */
  points: number[];
  /** Rang dans l'empilage, de 0 au fond, et à quoi le disque est lié. */
  rank: number;
  drive: 'basket' | 'hub' | null;
}

export interface RaceClutchLayout {
  family: EngineFamily;
  wet: boolean;
  size: RaceClutchSize;
  /** L'empilage : son épaisseur, où il commence, où il finit, et le nombre de faces qui frottent. */
  stack: number;
  x0: number;
  xe: number;
  faces: number;
  /** Rayons : garniture, cloche. */
  ro: number;
  ri: number;
  R: number;
  fingers: number;
  /** La roue primaire et son pignon, sur une moto : rayons primitifs, dents, largeur, entraxe. */
  primary: { wheel: number; pinion: number; wheelTeeth: number; pinionTeeth: number; centre: number; x0: number; x1: number } | null;
  shaftR: number;
  boreR: number;
  rodR: number;
  /** Les ressorts d'une moto : cercle de pose, rayon de spire, bouts. */
  springs: { count: number; at: number; coil: number; wire: number; from: number; to: number } | null;
  /** Le diaphragme d'une monoplace. */
  diaphragm: { fulcrumR: number; pivotR: number; tipR: number; fulcrumX: number; pivotX: number; tipX: number; fingers: number } | null;
  /** Commande : garde, part élastique de l'empilage, levée totale, levier entre la tige (ou la butée) et le plateau (mm). */
  play: number;
  elastic: number;
  lift: number;
  lever: number;
  /** Le piston du récepteur : où il est au repos, son rayon intérieur et extérieur, et le fond de son cylindre. */
  slave: { rest: number; inner: number; outer: number; thick: number; end: number; way: 1 | -1 };
  parts: RaceClutchPart[];
  xMin: number;
  xMax: number;
  rMin: number;
  rMax: number;
}

/** La levée dessinée est agrandie, comme sur l'embrayage d'une voiture : moins de deux millimètres ne se verraient pas. */
export const RACE_LIFT_SCALE = 3;
/** Au-dessus de cette part de couple, l'empilage est serré à fond ; en dessous de la seconde, il est ouvert à l'œil. */
const SHARE_FULL = 0.985;
const SHARE_OPEN = 0.03;
const RELAX_LAW = 1.6;

const rect = (x0: number, x1: number, r0: number, r1: number) => [x0, r0, x0, r1, x1, r1, x1, r0];
const clamp = (value: number, low: number, high: number) => Math.min(Math.max(value, low), high);

/** Les cotes et la coupe. `centre` : l'entraxe vilebrequin et embrayage de la vue du moteur, s'il est connu. */
export function raceClutchLayout(family: EngineFamily, torqueNm: number, centre = 0): RaceClutchLayout {
  const size = raceClutchSize(family, torqueNm);
  return family === 'formula' ? formulaClutch(size, torqueNm) : motorcycleClutch(size, torqueNm, centre);
}

function builder() {
  const parts: RaceClutchPart[] = [];
  return {
    parts,
    add: (id: string, material: RaceMaterial, group: RaceGroup, points: number[], rank = -1, drive: RaceClutchPart['drive'] = null) => {
      parts.push({ id, material, group, points, rank, drive });
    },
  };
}

function motorcycleClutch(size: RaceClutchSize, torqueNm: number, given: number): RaceClutchLayout {
  const { parts, add } = builder();
  const stack = clutchStackMm(size);
  const ro = size.outer / 2;
  const ri = size.inner / 2;
  const R = ro + 4.5;
  const x0 = 12;
  const xe = x0 + stack;
  const shaftR = clamp(12.5 * Math.cbrt(torqueNm / 115), 10, 14.5);
  const rodR = 3.6;
  const boreR = rodR + 1.6;
  const centre = given > 0 ? given : R + 46;
  const wheel = (centre * PRIMARY_RATIO) / (1 + PRIMARY_RATIO);
  const pinion = centre - wheel;

  // La cloche : roue primaire, tôle d'amortisseur, fond et doigts. Elle tourne librement sur l'arbre primaire, sur des aiguilles.
  add('primaryGear', 'ring', 'basket', [-13, wheel * 0.84, -13, wheel, 0, wheel, 0, wheel * 0.84, -4, wheel * 0.8, -4, 24, -9, 24, -9, wheel * 0.8]);
  add('basketFloor', 'alloy', 'basket', rect(0.6, 5, shaftR + 8, R));
  add('basketFingers', 'alloy', 'basket', rect(5, xe + 4, ro + 0.6, R));
  add('basketBush', 'race', 'basket', rect(-12, 5, shaftR + 7.6, shaftR + 11));
  add('needles', 'steel', 'static', rect(-10, 3, shaftR + 4.4, shaftR + 7.2));
  add('sleeve', 'race', 'hub', rect(-14, 6, shaftR + 0.2, shaftR + 4));
  // La noix : son plateau d'appui, sa jupe cannelée, son voile et son moyeu, tenus par l'écrou.
  add('hub', 'alloy', 'hub', [
    8, ri - 10, 8, ro - 4, x0, ro - 4, x0, ri - 3, xe + 1, ri - 3, xe + 1, ri - 9, 17, ri - 9, 17, shaftR + 8, 26, shaftR + 8, 26, shaftR + 0.2, 7, shaftR + 0.2, 7, shaftR + 12, 10, shaftR + 12, 10, ri - 10,
  ]);
  add('nut', 'steel', 'hub', rect(26.4, 34, shaftR - 1.5, shaftR + 8));
  const springs = { count: size.springs, at: (ri - 9 + shaftR + 8) / 2, coil: Math.min((ri - 9 - shaftR - 8) / 2 - 4.5, 8), wire: 2.2, from: xe - 20, to: xe + 11 };

  // L'empilage : un disque garni d'abord, un disque garni à la fin.
  let at = x0;
  for (let k = 0; k < size.friction; k++) {
    add(`friction${k}`, 'friction', 'pack', rect(at + 0.15, at + size.frictionThick - 0.15, ri, ro + 0.4), 2 * k, 'basket');
    at += size.frictionThick;
    if (k < size.plain) {
      add(`steel${k}`, 'steel', 'pack', rect(at + 0.1, at + size.plainThick - 0.1, ri - 2.6, ro - 2), 2 * k + 1, 'hub');
      at += size.plainThick;
    }
  }

  // Le plateau : une couronne sur le dernier disque, un voile, et la butée à aiguilles en son centre.
  add('plate', 'alloy', 'plate', [xe, ri - 1, xe, ro - 2, xe + 5, ro - 2, xe + 6.5, ri - 4, xe + 6.5, 17, xe + 2.5, 17, xe + 2.5, ri - 4, xe + 0.5, ri - 1]);
  add('bearingRace', 'race', 'plate', rect(xe - 1.4, xe + 1.6, 4.5, 16));
  add('bearingRollers', 'brass', 'plate', rect(xe - 3.6, xe - 1.6, 6, 15));
  add('plateBoss', 'alloy', 'plate', rect(xe + 1.8, xe + 6.5, 0, 17));
  const play = 0.4;
  // La garde se dessine agrandie comme la levée, pour que la tige touche quand elle doit toucher.
  const free = xe - 3.6 - play * RACE_LIFT_SCALE;
  add('lifter', 'steel', 'rod', [xe - 14, 0, xe - 14, rodR, free - 2, rodR, free - 2, 14, free, 14, free, 0]);
  add('rod', 'lever', 'rod', rect(-116, xe - 14.4, 0, rodR));

  // L'arbre primaire, creux, avec le premier pignon de la boîte ; son roulement et la paroi du carter.
  add('shaft', 'shaft', 'hub', [-106, boreR, -106, shaftR, -74, shaftR, -74, shaftR + 9, -58, shaftR + 9, -58, shaftR, 34, shaftR, 34, boreR]);
  add('bearingInner', 'race', 'hub', rect(-42, -28, shaftR + 0.2, shaftR + 4));
  add('bearingOuter', 'race', 'static', rect(-42, -28, shaftR + 11, shaftR + 15));
  add('caseWall', 'housing', 'static', rect(-44, -27, shaftR + 15.2, R + 18));
  add('leftBearing', 'race', 'static', rect(-104, -92, shaftR + 0.4, shaftR + 13));
  add('leftWall', 'housing', 'static', rect(-108, -91, shaftR + 13.2, R + 4));
  add('slaveBody', 'housing', 'static', [-146, 0, -146, 17, -109, 17, -109, 12, -141, 12, -141, 0]);
  add('slavePiston', 'steel', 'rod', rect(-124, -116.4, 0, 11.6));
  // Le couvercle droit, étanche : l'embrayage baigne dans l'huile du moteur.
  add('cover', 'housing', 'static', [-27, R + 18, -27, R + 14.5, xe + 8, R + 12, xe + 19, R - 2, xe + 21, 0, xe + 24.5, 0, xe + 22.5, R, xe + 10, R + 15.5]);

  const primary = { wheel, pinion, wheelTeeth: PRIMARY_TEETH.clutch, pinionTeeth: PRIMARY_TEETH.crank, centre, x0: -13, x1: 0 };
  return {
    family: 'motorcycle', wet: true, size, stack, x0, xe, faces: 2 * size.friction, ro, ri, R, fingers: 12,
    primary, shaftR, boreR, rodR, springs, diaphragm: null,
    play, elastic: 0.5, lift: 0.5 + 2 * size.friction * 0.09, lever: 1,
    slave: { rest: -124, inner: 0, outer: 11.6, thick: 7.6, end: -141, way: 1 },
    parts,
    xMin: -176, xMax: xe + 34, rMin: -(R + 22), rMax: centre + pinion * 0.45,
  };
}

function formulaClutch(size: RaceClutchSize, torqueNm: number): RaceClutchLayout {
  const { parts, add } = builder();
  const stack = clutchStackMm(size);
  const s = size.outer / 97;
  const ro = size.outer / 2;
  const ri = size.inner / 2;
  const R = ro + 5;
  const x0 = 6;
  const xe = x0 + stack;
  const shaftR = clamp(10.5 * Math.cbrt(torqueNm / 300), 9.5, 14);

  // Le bout du vilebrequin, sans volant ni couronne : la cage s'y boulonne, et son fond est la première face de friction.
  add('crank', 'crank', 'crank', [-46, 0, -46, 24 * s, -9, 24 * s, -9, 35 * s, 0, 35 * s, 0, 12 * s, -14, 12 * s, -14, 0]);
  add('cageFloor', 'steel', 'basket', [0, 14 * s, 0, R, x0, R, x0, ri - 1, 3, ri - 3, 3, 14 * s]);
  add('cageLegs', 'steel', 'basket', rect(x0, xe + 14, ro + 0.6, R));
  add('cageRing', 'steel', 'basket', [xe + 14, 33 * s, xe + 14, R, xe + 17, R, xe + 17, 33 * s]);
  add('pilot', 'race', 'crank', rect(-12, -4, shaftR - 2, 11.6 * s));

  // Le moyeu cannelé, et les disques menés qui y coulissent.
  add('hub', 'steel', 'hub', [4, shaftR + 0.2, 4, shaftR + 4, 12, shaftR + 4, 12, 20 * s, x0 + 1, 20 * s, x0 + 1, 24 * s, xe + 1, 24 * s, xe + 1, 20 * s, 18, 20 * s, 18, shaftR + 4, xe + 2, shaftR + 4, xe + 2, shaftR + 0.2]);
  let at = x0;
  for (let k = 0; k < size.friction; k++) {
    add(`driven${k}`, 'carbon', 'pack', rect(at + 0.12, at + size.frictionThick - 0.12, 24.4 * s, ro), 2 * k, 'hub');
    at += size.frictionThick;
    if (k < size.plain) {
      add(`driving${k}`, 'carbon', 'pack', rect(at + 0.12, at + size.plainThick - 0.12, ri, ro + 4), 2 * k + 1, 'basket');
      at += size.plainThick;
    }
  }
  const fulcrumR = 42 * s;
  const pivotR = 36 * s;
  const tipR = 17 * s;
  add('plate', 'carbon', 'plate', [xe, ri, xe, ro - 0.4, xe + 5, ro - 0.4, xe + 5, fulcrumR + 2, xe + 7.4, fulcrumR + 0.8, xe + 7.4, fulcrumR - 0.8, xe + 5, fulcrumR - 2, xe + 5, ri], -1, 'basket');
  const diaphragm = { fulcrumR, pivotR, tipR, fulcrumX: xe + 8.4, pivotX: xe + 9.8, tipX: xe + 13.6, fingers: 18 };
  add('pivotFront', 'steel', 'basket', rect(diaphragm.pivotX - 3, diaphragm.pivotX - 1, pivotR - 1, pivotR + 1));
  add('pivotRear', 'steel', 'basket', rect(diaphragm.pivotX + 1, xe + 14, pivotR - 1, pivotR + 1));

  // La butée et le récepteur annulaire, autour de l'arbre.
  const play = 0.3;
  const nose = diaphragm.tipX + 1 + play;
  add('raceInner', 'race', 'race', [nose, tipR - 3.5, nose, tipR + 1.5, nose + 2, tipR + 2.5, nose + 9, tipR + 2.5, nose + 9, tipR - 3.5]);
  add('raceBalls', 'brass', 'race', rect(nose + 3, nose + 8, tipR + 2.7, tipR + 6.6));
  add('raceOuter', 'race', 'rod', rect(nose + 2, nose + 9, tipR + 6.8, tipR + 9.6));
  add('piston', 'lever', 'rod', [nose + 9.3, tipR - 3.5, nose + 9.3, tipR + 9.6, nose + 12, tipR + 9.6, nose + 12, tipR + 6, nose + 20, tipR + 6, nose + 20, tipR - 3]);
  const bodyEnd = nose + 38;
  add('slaveBody', 'housing', 'static', [nose + 14, tipR + 6.4, nose + 14, tipR + 11, bodyEnd, tipR + 11, bodyEnd, tipR - 6, nose + 14, tipR - 6, nose + 14, tipR - 3.4, bodyEnd - 5, tipR - 3.4, bodyEnd - 5, tipR + 6.4]);
  add('boxWall', 'housing', 'static', rect(bodyEnd - 8, bodyEnd, tipR + 11.4, R + 10));
  add('shaft', 'shaft', 'hub', [-12, 0, -12, shaftR - 2.4, -2, shaftR - 2.4, -2, shaftR, bodyEnd + 34, shaftR, bodyEnd + 34, 0]);
  add('bell', 'housing', 'static', [-6, R + 7, -6, R + 10, bodyEnd - 8, R + 10, bodyEnd - 8, R + 7]);

  return {
    family: 'formula', wet: false, size, stack, x0, xe, faces: 2 * size.friction, ro, ri, R, fingers: 9,
    primary: null, shaftR, boreR: 0, rodR: 0, springs: null, diaphragm,
    play, elastic: 0.3, lift: 0.3 + 2 * size.friction * 0.12, lever: (pivotR - tipR) / (fulcrumR - pivotR),
    slave: { rest: nose + 20, inner: tipR - 3, outer: tipR + 6, thick: 0, end: bodyEnd - 5, way: -1 },
    parts, xMin: -52, xMax: bodyEnd + 62, rMin: -(R + 14), rMax: R + 62,
  };
}

/** L'état de l'embrayage à une image. Toutes les longueurs en millimètres réels. */
export interface RaceClutchFrame {
  share: number;
  /** Course du levier ou de la palette, 0 relâché à 1 à fond ; de la tige ou de la butée ; du plateau. */
  command: number;
  rod: number;
  lift: number;
  /** Jeu ouvert à chaque face, une fois l'empilage détendu. */
  gap: number;
  contact: boolean;
  /** Angles, dans le sens trigonométrique vu du bout des x positifs. */
  crankAngle: number;
  basketAngle: number;
  hubAngle: number;
}

export const emptyRaceFrame = (): RaceClutchFrame => ({ share: 1, command: 0, rod: 0, lift: 0, gap: 0, contact: false, crankAngle: 0, basketAngle: 0, hubAngle: 0 });

/** La levée du plateau pour une part de couple : l'empilage se détend d'abord, puis le jeu s'ouvre. */
export function raceLiftFromShare(layout: Pick<RaceClutchLayout, 'elastic' | 'lift'>, share: number): number {
  const s = clamp(share, 0, 1);
  if (s >= SHARE_FULL) return 0;
  const relaxed = layout.elastic * (1 - Math.pow(Math.max(s, SHARE_OPEN) / SHARE_FULL, 1 / RELAX_LAW));
  if (s >= SHARE_OPEN) return relaxed;
  return relaxed + (layout.lift - relaxed) * (1 - s / SHARE_OPEN);
}

/** Ce qu'il faut au plateau pour rester serré : l'inverse, pour les essais. */
export function raceShareFromLift(layout: Pick<RaceClutchLayout, 'elastic' | 'lift'>, lift: number): number {
  if (lift <= 0) return 1;
  if (lift >= layout.elastic) return 0;
  return SHARE_FULL * Math.pow(1 - lift / layout.elastic, RELAX_LAW);
}

export interface RaceClutchClock {
  clutchShare: number;
  flywheelTotal: number;
  boxInputTotal: number;
}

const TAU = Math.PI * 2;

/** Lit l'horloge commune et remplit l'image. N'alloue rien. */
export function readRaceFrame(layout: RaceClutchLayout, clock: RaceClutchClock, out: RaceClutchFrame): RaceClutchFrame {
  const share = clamp(clock.clutchShare, 0, 1);
  out.share = share;
  out.lift = raceLiftFromShare(layout, share);
  const full = layout.play + layout.lift * layout.lever;
  // La garde se rattrape avant que le plateau ne bouge.
  out.rod = out.lift > 0 ? layout.play + out.lift * layout.lever : (layout.play * (1 - share)) / (1 - SHARE_FULL);
  out.contact = out.lift > 0;
  out.command = clamp(out.rod / full, 0, 1);
  out.gap = Math.max(out.lift - layout.elastic, 0) / layout.faces;
  if (layout.primary) {
    // Vu de la droite de la moto, le vilebrequin tourne dans le sens horaire ; la cloche, entraînée par lui, à l'inverse.
    out.crankAngle = -(clock.flywheelTotal % TAU);
    out.basketAngle = (clock.flywheelTotal / PRIMARY_RATIO) % TAU;
    out.hubAngle = (clock.boxInputTotal / PRIMARY_RATIO) % TAU;
  } else {
    out.crankAngle = clock.flywheelTotal % TAU;
    out.basketAngle = out.crankAngle;
    out.hubAngle = clock.boxInputTotal % TAU;
  }
  return out;
}

/** De combien une pièce a bougé le long de l'arbre, telle qu'on la dessine. */
export function raceOffset(layout: RaceClutchLayout, part: Pick<RaceClutchPart, 'group' | 'rank'>, frame: RaceClutchFrame): number {
  switch (part.group) {
    case 'plate': return frame.lift * RACE_LIFT_SCALE;
    // Chaque disque suit le plateau, de sa part : les jeux s'ouvrent partout à la fois.
    case 'pack': return (frame.lift * RACE_LIFT_SCALE * (part.rank + 1)) / (layout.size.friction + layout.size.plain + 1);
    case 'rod':
    case 'race': return layout.slave.way * frame.rod * (layout.lever > 1 ? 1 : RACE_LIFT_SCALE);
    default: return 0;
  }
}

export function raceAngle(part: Pick<RaceClutchPart, 'group' | 'drive'>, frame: RaceClutchFrame): number {
  switch (part.group) {
    case 'crank': return frame.crankAngle;
    case 'basket': return frame.basketAngle;
    case 'hub': return frame.hubAngle;
    // Le plateau d'une moto tourne avec la noix, où ses vis le tiennent ; celui d'une monoplace avec la cage.
    case 'plate': return part.drive === 'basket' ? frame.basketAngle : frame.hubAngle;
    case 'pack': return part.drive === 'basket' ? frame.basketAngle : frame.hubAngle;
    // La butée ne tourne avec le diaphragme que tant qu'elle le touche.
    case 'race': return frame.contact ? frame.basketAngle : 0;
    default: return 0;
  }
}

/** Où se trouve le feuillet du diaphragme à un rayon, tel qu'on le dessine : une droite de chaque côté de son appui. */
export function raceDiaphragmX(layout: RaceClutchLayout, frame: RaceClutchFrame, r: number): number {
  const d = layout.diaphragm!;
  const lift = frame.lift * RACE_LIFT_SCALE;
  if (r >= d.pivotR) return d.pivotX + ((r - d.pivotR) / (d.fulcrumR - d.pivotR)) * (d.fulcrumX + lift - d.pivotX);
  const finger = Math.max(frame.rod - layout.play, 0);
  return d.pivotX + ((d.pivotR - r) / (d.pivotR - d.tipR)) * (d.tipX - finger - d.pivotX);
}

export interface RaceClutchLabel {
  key: string;
  ax: number;
  ar: number;
  lx: number;
  lr: number;
  group: RaceGroup;
  rank: number;
}

/** Les noms, et où les écrire : une rangée au-dessus de la coupe, une au-dessous. */
export function raceClutchLabels(l: RaceClutchLayout): RaceClutchLabel[] {
  const out: RaceClutchLabel[] = [];
  const add = (key: string, ax: number, ar: number, lx: number, lr: number, group: RaceGroup = 'static', rank = -1) => out.push({ key, ax, ar, lx, lr, group, rank });
  const mid = 2 * (l.size.friction >> 1);
  const middle = (l.x0 + l.xe) / 2;
  if (l.primary) {
    const top = l.rMax;
    add('clutch.race.pinion', -6, l.primary.centre - l.primary.pinion * 0.5, 34, top - 6, 'crank');
    add('clutch.race.wheel', -6, l.primary.wheel - 3, 46, l.R + 32, 'basket');
    add('clutch.race.basket', l.xe - 4, l.R - 2, l.xe + 30, l.R + 21, 'basket');
    add('clutch.race.plate', l.xe + 3, l.ri + 4, l.xe + 40, l.ri + 2, 'plate');
    add('clutch.race.spring', l.springs!.to - 4, l.springs!.at, l.xe + 40, l.springs!.at - 4);
    add('clutch.race.lifter', l.xe - 4, 8, l.xe + 40, 6, 'rod');
    add('clutch.race.lined', middle, -l.ro + 3, 62, l.rMin + 4, 'pack', mid);
    add('clutch.race.steel', middle - 12, -l.ri - 1, 6, l.rMin + 4, 'pack', 1);
    add('clutch.race.hub', 13, -l.ri + 14, -48, l.rMin + 4, 'hub');
    add('clutch.race.rod', -84, -2, -86, l.rMin + 26, 'rod');
    add('clutch.shaft', -66, -l.shaftR - 6, -102, l.rMin + 4, 'hub');
    add('clutch.race.lever', -150, l.rMax - 34, -138, l.rMax - 52);
    add('clutch.slave', -130, -16, -142, l.rMin + 26);
  } else {
    const wall = l.slave.end + 5;
    add('clutch.race.crank', -28, 20, -30, l.R + 22, 'crank');
    add('clutch.race.cage', l.x0 + 3, l.R - 2, 8, l.R + 36, 'basket');
    add('clutch.race.plate', l.xe + 3, l.ro - 3, l.xe + 22, l.R + 22, 'plate');
    add('clutch.diaphragm', l.diaphragm!.pivotX + 2, l.diaphragm!.pivotR - 8, l.xe + 40, l.R + 36);
    add('clutch.race.driven', l.x0 + l.size.frictionThick / 2, -l.ri + 3, -34, l.rMin + 4, 'pack', 0);
    add('clutch.race.driving', l.x0 + l.size.frictionThick * 3.5, -l.ro - 2, 18, l.rMin + 4, 'pack', 3);
    add('clutch.race.driveHub', l.xe - 4, -21 * (l.size.outer / 97), 68, l.rMin + 4, 'hub');
    add('clutch.bearing', l.diaphragm!.tipX + 8, -l.diaphragm!.tipR - 6, wall + 8, l.rMin + 20, 'race');
    add('clutch.race.annular', wall - 8, -l.diaphragm!.tipR - 9, wall + 38, l.rMin + 4);
    add('clutch.race.valve', wall + 14, l.rMax - 26, wall + 6, l.rMax - 46);
    add('clutch.race.paddle', l.xMax - 12, l.rMax - 34, l.xMax - 24, l.rMax - 58);
    add('clutch.shaft', wall + 22, l.shaftR - 2, wall + 34, l.shaftR + 16, 'hub');
  }
  return out;
}
