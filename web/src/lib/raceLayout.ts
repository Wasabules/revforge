/**
 * Ce qui entoure le moteur d'une moto ou d'une monoplace, en millimètres : le carter-boîte, la réduction primaire, l'embrayage,
 * l'alternateur et le pignon de chaîne de l'une ; le bloc très bas, le carter sec, la cascade de pignons et le turbo central de
 * l'autre ; leurs cornets, leurs boîtes à air et leurs collecteurs. Calculé une fois par moteur, pour les vues 2D et 3D : elles
 * dessinent la même chose. Rien ici ne dépend du préréglage : l'alésage, la course, le régime maximal, l'architecture, la
 * suralimentation et la carrosserie décident de tout.
 *
 * Le repère est celui du moteur (`engineLayout.ts`) : vue de face, x à droite, y en haut, z vers l'avant du vilebrequin. Sur une
 * moto, cette vue est celle du côté droit : l'avant de la machine est à droite, le vilebrequin tourne comme les roues. Le moteur
 * s'y penche vers l'avant de `leanDeg` : la vue entière tourne, et ce qui suit la machine (le carter d'huile, les tubes sous le
 * moteur) est placé dans son repère à elle, puis ramené ici.
 */
import type { EngineConfig } from './config';
import { bankToFront, DEG, type EngineLayout } from './engineLayout';
import { cassetteCentreMm, cassetteRatios, clutchStackMm, chainTeeth, formulaCrankHeightMm, PRIMARY_RATIO, PRIMARY_TEETH, raceClutchSize, type RaceClutchSize, sizingTorqueNm, sprocketRadiusMm } from './machine';

export type P2R = [number, number];
export type P3R = [number, number, number];

/** Une roue dentée à axe parallèle au vilebrequin. `ratio` : sa vitesse sur celle du vilebrequin, négative en sens inverse. */
export interface RaceGear {
  x: number;
  y: number;
  z: number;
  width: number;
  teeth: number;
  radius: number;
  ratio: number;
  /** L'angle de départ (radians, sens trigonométrique) qui met ses dents dans les creux de la précédente. */
  phase: number;
}

/** Un cornet et son corps de papillon : du bord de la culasse à sa bouche. */
export interface Trumpet {
  /** Le cylindre qu'il sert, ou −1 pour un corps commun. */
  cylinder: number;
  /** Du conduit de la culasse à la bouche, dans le plan de la vue de face, à cette place le long de l'arbre. */
  path: P2R[];
  z: number;
  radius: number;
  /** Le point du chemin où est le papillon, et la direction du tube à cet endroit. */
  throttle: P2R;
  dir: P2R;
  mouth: P2R;
}

export interface RaceBox {
  /** Contour vu de face, et étendue le long de l'arbre. */
  outline: P2R[];
  z0: number;
  z1: number;
}

export interface RaceHeader {
  /** Les tubes primaires, un par cylindre, et leur rayon. */
  primaries: P3R[][];
  radius: number;
  /** Le collecteur où ils se rejoignent, puis la sortie. Rayons par point. */
  collector: P3R[];
  collectorRadii: number[];
  cylinders: number[];
}

/** Une volute : l'angle de sa sortie, vue de face, et son sens d'enroulement. */
export interface Scroll {
  angle: number;
  sign: 1 | -1;
}

/** Une volute s'enroule sur presque un tour ; le centre de sa sortie est à cette part de son rayon extérieur. */
export const SCROLL_TURN = Math.PI * 2 * 0.94;
export const SCROLL_SECTION = 0.27;

/** Le centre de la sortie d'une volute de rayon extérieur `radius`, et la direction où l'air la quitte. */
export function scrollExit(x: number, y: number, radius: number, scroll: Scroll): { x: number; y: number; dx: number; dy: number } {
  const r = radius * (1 - SCROLL_SECTION * 0.1);
  return { x: x + Math.cos(scroll.angle) * r, y: y + Math.sin(scroll.angle) * r, dx: -scroll.sign * Math.sin(scroll.angle), dy: scroll.sign * Math.cos(scroll.angle) };
}

export interface RaceTurbo {
  /** L'arbre, parallèle au vilebrequin. */
  x: number;
  y: number;
  shaft: 0 | 1;
  turbineZ: number;
  compressorZ: number;
  turbineWheel: number;
  turbineHousing: number;
  compressorWheel: number;
  compressorHousing: number;
  /** Le moteur électrique sur l'arbre : `null` sans lui. */
  motor: { z: number; radius: number; length: number } | null;
  /** Les gaz entrent dans la turbine : un tube par collecteur. Ils en sortent par un seul, dans l'axe. */
  outlet: P3R[];
  outletRadius: number;
  wastegate: P3R[];
  inlet: P3R[];
  /** Où la volute du compresseur finit, et le sens où elle s'enroule (+1 : trigonométrique). */
  scroll: Scroll;
  /** De la volute du compresseur à l'échangeur ou à la boîte à air. */
  delivery: P3R[];
}

export interface RaceCharger {
  volumetric: boolean;
  x: number;
  y: number;
  z: number;
  /** Rayon de la volute, ou demi-côtés d'un volumétrique. */
  housing: number;
  wheel: number;
  /** Demi-longueur le long de l'arbre. */
  halfZ: number;
  /** Les pignons qui l'entraînent, du vilebrequin à son arbre. Pas de courroie. */
  drive: RaceGear[];
  scroll: Scroll;
  inlet: P3R[];
  delivery: P3R[];
}

export interface RaceGearbox {
  input: P2R;
  output: P2R;
  centre: number;
  /** Une paire par rapport : place le long de l'arbre, rayons primitifs, dents. */
  pairs: { gear: number; z: number; width: number; inRadius: number; outRadius: number; inTeeth: number; outTeeth: number }[];
  sprocket: { z: number; teeth: number; radius: number };
  zFront: number;
  zRear: number;
}

export interface RaceGeometry {
  family: 'motorcycle' | 'formula';
  /** De combien le moteur penche vers l'avant de la machine (degrés, sens horaire vu de face). */
  leanDeg: number;
  /** Le bloc-cylindres et le carter moteur, vus de face, et leur étendue. */
  block: RaceBox;
  cases: RaceBox[];
  sump: RaceBox & { dry: boolean; oil: P2R[] };
  /** Hauteur du vilebrequin au-dessus de la face inférieure (mm). */
  crankHeight: number;
  torqueNm: number;
  /** Un injecteur dans la chambre ; sinon, un par corps de papillon. */
  direct: boolean;
  clutchSize: RaceClutchSize;
  clutch: { x: number; y: number; z0: number; z1: number; radius: number };
  /** Vilebrequin puis cloche : `null` sur une monoplace, dont l'embrayage est en bout d'arbre. */
  primary: [RaceGear, RaceGear] | null;
  gearbox: RaceGearbox | null;
  alternator: { z0: number; z1: number; radius: number } | null;
  /** Le démarreur et son train, jusqu'à la roue libre du vilebrequin : `null` sur une monoplace, lancée de l'extérieur. */
  starter: { x: number; y: number; z0: number; z1: number; radius: number; gears: RaceGear[] } | null;
  /** La distribution par pignons d'une monoplace : une cascade par rangée. Vide avec une chaîne. */
  timing: RaceGear[][];
  /** Les pompes d'un carter sec, le long du bloc. */
  pumps: { x: number; y: number; radius: number; z0: number; z1: number }[];
  /** Une bride qui porte la boîte, sur une monoplace : ses quatre goujons. */
  studs: P3R[];
  trumpets: Trumpet[];
  /** Un tube par cylindre jusqu'au corps commun d'un seul carburateur. */
  runners: { path: P3R[]; radius: number }[];
  /** La boîte à air autour des cornets : `pressurised`, elle reçoit l'air comprimé. */
  airbox: (RaceBox & { pressurised: boolean }) | null;
  headers: RaceHeader[];
  turbos: RaceTurbo[];
  charger: RaceCharger | null;
  cooler: { x: number; y: number; z: number; hx: number; hy: number; hz: number; out: P3R[] } | null;
  /** Le cadre des deux coupes. */
  front: { xMin: number; xMax: number; yMin: number; yMax: number };
  side: { zMin: number; zMax: number };
}

const front = (betaDeg: number, x: number, y: number): P2R => {
  const out = [0, 0];
  bankToFront(out, betaDeg, x, y);
  return [out[0], out[1]];
};

/** L'enveloppe convexe d'un nuage de points, dans le sens trigonométrique. */
export function hull(points: readonly P2R[]): P2R[] {
  const sorted = [...points].sort((p, q) => p[0] - q[0] || p[1] - q[1]);
  const cross = (o: P2R, a: P2R, b: P2R) => (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0]);
  const half = (list: readonly P2R[]): P2R[] => {
    const out: P2R[] = [];
    for (const p of list) {
      while (out.length >= 2 && cross(out[out.length - 2], out[out.length - 1], p) <= 1e-6) out.pop();
      out.push(p);
    }
    out.pop();
    return out;
  };
  return [...half(sorted), ...half([...sorted].reverse())];
}

const ringPoints = (x: number, y: number, r: number, count = 20): P2R[] =>
  Array.from({ length: count }, (_, k) => [x + Math.cos((k / count) * Math.PI * 2) * r, y + Math.sin((k / count) * Math.PI * 2) * r]);

/** Une courbe lisse par ces points (Catmull-Rom), `per` segments entre deux. */
export function smoothPath(points: readonly P3R[], per = 6): P3R[] {
  const out: P3R[] = [];
  const at = (k: number) => points[Math.min(Math.max(k, 0), points.length - 1)];
  for (let k = 0; k < points.length - 1; k++) {
    const p0 = at(k - 1);
    const p1 = at(k);
    const p2 = at(k + 1);
    const p3 = at(k + 2);
    for (let s = 0; s < per; s++) {
      const u = s / per;
      const point: P3R = [0, 0, 0];
      for (let i = 0; i < 3; i++) {
        point[i] = 0.5 * (2 * p1[i] + (p2[i] - p0[i]) * u + (2 * p0[i] - 5 * p1[i] + 4 * p2[i] - p3[i]) * u * u + (3 * p1[i] - p0[i] - 3 * p2[i] + p3[i]) * u * u * u);
      }
      out.push(point);
    }
  }
  out.push([...points[points.length - 1]] as P3R);
  return out;
}

/**
 * L'angle de départ d'une roue de `teeth` dents en prise avec la précédente : une dent de l'une dans un creux de l'autre, sur la
 * ligne des centres. Une roue dessinée à l'angle 0 a une dent vers +x.
 */
export function meshPhase(previous: RaceGear, x: number, y: number, teeth: number): number {
  const line = Math.atan2(y - previous.y, x - previous.x);
  const turn = Math.PI * 2;
  // La dent de la précédente la plus proche de la ligne des centres, en part de pas.
  const share = (((line - previous.phase) * previous.teeth) / turn) % 1;
  // Vue de l'autre centre, la ligne est retournée et le sens inversé.
  return line + Math.PI + ((share + 0.5) * turn) / teeth;
}

/** Des pignons de même rayon entre deux roues données, sur la droite qui les joint : `count` intermédiaires, un seul module. */
function idlerTrain(first: RaceGear, x: number, y: number, count: number): RaceGear[] {
  const gears: RaceGear[] = [first];
  const distance = Math.hypot(x - first.x, y - first.y);
  const ux = (x - first.x) / distance;
  const uy = (y - first.y) / distance;
  const lastRadius = 0;
  const radius = (distance - first.radius - lastRadius) / (2 * count);
  const module = (2 * first.radius) / first.teeth;
  for (let k = 0; k < count; k++) {
    const previous = gears[gears.length - 1];
    const along = first.radius + radius * (2 * k + 1);
    const teeth = Math.max(9, Math.round((2 * radius) / module));
    const cx = first.x + ux * along;
    const cy = first.y + uy * along;
    gears.push({ x: cx, y: cy, z: first.z, width: first.width, teeth, radius, ratio: (-previous.ratio * previous.teeth) / teeth, phase: meshPhase(previous, cx, cy, teeth) });
  }
  return gears;
}

/**
 * La cascade de pignons d'une rangée : du vilebrequin aux arbres à cames, qui tournent à la moitié de son régime et dans son
 * sens, donc par un nombre impair d'intermédiaires. Tous les intermédiaires ont le même rayon `x`, cherché par dichotomie :
 * les premiers sont sur l'axe de la rangée, le dernier engrène avec les deux arbres.
 */
export function timingTrain(betaDeg: number, camX: number, camY: number, cams: readonly number[], z: number, width: number): RaceGear[] {
  const twin = cams.length > 1;
  const camRadius = twin ? camX * 0.94 : Math.min(Math.abs(camY) * 0.22, 44);
  const crankRadius = camRadius / 2;
  const crankTeeth = Math.max(17, Math.round((2 * crankRadius) / 1.9));
  // Trois intermédiaires sous des arbres en tête ; un seul si l'arbre est dans le bloc, tout près.
  const count = Math.hypot(twin ? 0 : camX, camY) > crankRadius * 7 ? 3 : 1;
  // Où est le dernier intermédiaire, et de combien il manque les arbres, pour ce rayon.
  const reach = (radius: number) => crankRadius + radius * (2 * count - 1);
  const gap = (radius: number) => {
    const y = reach(radius);
    return twin ? Math.hypot(camX, camY - y) - camRadius - radius : Math.hypot(camX, camY) - y - camRadius - radius;
  };
  let low = 1;
  // Au plus, le dernier intermédiaire est à la hauteur des arbres.
  let high = (Math.hypot(twin ? 0 : camX, camY) - crankRadius) / (2 * count - 1);
  for (let k = 0; k < 60; k++) {
    const mid = (low + high) / 2;
    if (gap(mid) > 0) low = mid;
    else high = mid;
  }
  const radius = low;
  const module = (2 * crankRadius) / crankTeeth;
  const teeth = Math.max(11, Math.round((2 * radius) / module));
  const tilt = twin ? 0 : Math.atan2(camX * cams[0], camY) / DEG;
  const gears: RaceGear[] = [{ x: 0, y: 0, z, width, teeth: crankTeeth, radius: crankRadius, ratio: 1, phase: 0 }];
  for (let k = 0; k < count; k++) {
    const previous = gears[gears.length - 1];
    const p = front(betaDeg + tilt, 0, crankRadius + radius * (2 * k + 1));
    gears.push({ x: p[0], y: p[1], z, width, teeth, radius, ratio: (-previous.ratio * previous.teeth) / teeth, phase: meshPhase(previous, p[0], p[1], teeth) });
  }
  const last = gears[gears.length - 1];
  for (const side of cams) {
    const p = front(betaDeg, side * camX, camY);
    gears.push({ x: p[0], y: p[1], z, width, teeth: crankTeeth * 2, radius: camRadius, ratio: 0.5, phase: meshPhase(last, p[0], p[1], crankTeeth * 2) });
  }
  return gears;
}

const direction = (deg: number, length: number): P2R => [Math.sin(deg * DEG) * length, Math.cos(deg * DEG) * length];

/** De combien le bloc penche vers l'avant de la moto (supposé, sauf les 32° publiés d'un quatre cylindres en ligne). */
function leanOf(layout: Pick<EngineLayout, 'banks' | 'count' | 'halfDeg' | 'flat'>, family: 'motorcycle' | 'formula'): number {
  if (family === 'formula' || layout.flat) return 0;
  if (layout.banks === 1) return layout.count === 1 ? 15 : 32;
  // Un V très ouvert se couche vers l'avant, pour que son cylindre arrière reste près de la verticale.
  return Math.max(0, Math.min(layout.halfDeg - 25, 25));
}

export function raceGeometry(layout: Omit<EngineLayout, 'race'>, config: EngineConfig): RaceGeometry {
  const family = layout.family === 'formula' ? 'formula' : 'motorcycle';
  const { bore, deck, valve, head } = layout;
  const bike = family === 'motorcycle';
  const lean = leanOf(layout, family);
  /** Du repère de la machine à celui du moteur, et retour. */
  const own = (x: number, y: number): P2R => front(-lean, x, y);
  const world = (x: number, y: number): P2R => front(lean, x, y);
  const own3 = (x: number, y: number, z: number): P3R => {
    const p = own(x, y);
    return [p[0], p[1], z];
  };
  const torqueNm = sizingTorqueNm(config);
  const clutchSize = raceClutchSize(family, torqueNm);
  const boosted = layout.turbo || layout.charger !== null;
  const betaOf = (bank: number) => (layout.banks === 1 ? 0 : bank === 0 ? -layout.halfDeg : layout.halfDeg);
  const half = bore * (bike ? 0.62 : 0.6) + layout.rowSpread;
  const swing = Math.max(layout.crank + layout.pinRadius + bore * 0.07, layout.weightRadius);
  const caseR = swing + 7;
  const zFrontAll = Math.max(...layout.cylinders.map((c) => c.z)) + bore * 0.56;
  const zRearAll = Math.min(...layout.cylinders.map((c) => c.z)) - bore * 0.56;
  const zMid = (zFrontAll + zRearAll) / 2;
  const chainFront = layout.sprocket.z.length > 0 ? Math.max(...layout.sprocket.z) + bore * 0.1 : layout.frontZ;

  // ── Le bloc-cylindres ──
  const blockOutline: P2R[] = [];
  let crankHeight: number;
  if (layout.banks === 1) {
    crankHeight = bike ? caseR : Math.max(formulaCrankHeightMm(boosted), caseR + 4);
    const base = bike ? caseR * 0.55 : 0;
    blockOutline.push([-half, base], [half, base], [half, deck], [-half, deck]);
  } else if (layout.flat) {
    crankHeight = Math.max(bike ? caseR : formulaCrankHeightMm(boosted), half + 4, caseR + 4);
    blockOutline.push([-deck, -half], [deck, -half], [deck, half], [-deck, half]);
  } else {
    crankHeight = bike ? caseR : Math.max(formulaCrankHeightMm(boosted), caseR + 4);
    const h = layout.halfDeg;
    const base = bike ? 0 : -crankHeight * 0.1;
    const valley = front(h, -half, half / Math.tan(h * DEG))[1];
    blockOutline.push([-caseR, base], [caseR, base], front(h, half, Math.max(deck * 0.35, caseR)), front(h, half, deck), front(h, -half, deck), [0, valley], front(-h, half, deck), front(-h, -half, deck), front(-h, -half, Math.max(deck * 0.35, caseR)));
  }
  const block: RaceBox = { outline: blockOutline, z0: zRearAll, z1: zFrontAll };

  // ── L'embrayage, et sur une moto tout ce qui est dans le même carter ──
  const stack = clutchStackMm(clutchSize);
  const basket = clutchSize.outer / 2 + (bike ? 4.5 : 5);
  const cases: RaceBox[] = [];
  const crankZ0 = layout.rearZ;
  const crankZ1 = layout.frontZ;
  let clutch: RaceGeometry['clutch'];
  let primary: RaceGeometry['primary'] = null;
  let gearbox: RaceGearbox | null = null;
  let alternator: RaceGeometry['alternator'] = null;
  let starter: RaceGeometry['starter'] = null;
  let sump: RaceGeometry['sump'];
  const pumps: RaceGeometry['pumps'] = [];
  const studs: P3R[] = [];
  const timing: RaceGear[][] = [];
  let caseBottom: number;
  let caseFrontX: number;
  let collectorZ = zMid;

  if (bike) {
    const rearBeta = layout.banks === 1 ? 0 : -layout.halfDeg;
    const primaryCentre = basket + swing + 3;
    const inDeg = Math.min(-75 - lean, rearBeta - 62);
    const input = direction(inDeg, primaryCentre);
    const centre = cassetteCentreMm(torqueNm);
    const outDeg = Math.min(-140 - lean, inDeg - 25);
    const step = direction(outDeg, centre);
    const output: P2R = [input[0] + step[0], input[1] + step[1]];
    // Un quatre cylindres taille le pignon primaire dans un flasque ; un mono ou un bicylindre le porte en bout d'arbre.
    const inside = layout.banks === 1 && layout.throws.length >= 3;
    const gearWidth = inside ? layout.webWidth * 0.92 : 13;
    const zGear = inside ? layout.throws[0].zRear + layout.webWidth / 2 : chainFront + 5 + gearWidth / 2;
    const clutchRadius = (primaryCentre * PRIMARY_RATIO) / (1 + PRIMARY_RATIO);
    const small: RaceGear = { x: 0, y: 0, z: zGear, width: gearWidth, teeth: PRIMARY_TEETH.crank, radius: primaryCentre - clutchRadius, ratio: 1, phase: 0 };
    primary = [small, { x: input[0], y: input[1], z: zGear, width: gearWidth * 0.94, teeth: PRIMARY_TEETH.clutch, radius: clutchRadius, ratio: -1 / PRIMARY_RATIO, phase: meshPhase(small, input[0], input[1], PRIMARY_TEETH.clutch) }];
    const z0 = zGear + gearWidth / 2 + 1;
    clutch = { x: input[0], y: input[1], z0, z1: z0 + stack + 26, radius: basket };

    // La boîte à cassette : ses deux arbres derrière l'embrayage, le pignon de chaîne à l'autre bout.
    const ratios = cassetteRatios(config);
    const n = ratios.length;
    const order = n === 6 ? [1, 5, 4, 3, 6, 2] : Array.from({ length: n }, (_, k) => k + 1);
    const width = centre * 0.235;
    const pitch = width + centre * 0.085;
    const first = zGear - gearWidth / 2 - 18;
    const pairs = order.map((gear, k) => {
      const ratio = Math.max(ratios[gear - 1], 0.4);
      const sum = 58;
      const inTeeth = Math.max(11, Math.round(sum / (1 + ratio)));
      const outTeeth = Math.round(inTeeth * ratio);
      const inRadius = (centre * inTeeth) / (inTeeth + outTeeth);
      return { gear, z: first - width / 2 - k * pitch, width, inRadius, outRadius: centre - inRadius, inTeeth, outTeeth };
    });
    const zStack = first - n * pitch;
    const teeth = chainTeeth(config.boxFinal > 0 ? config.boxFinal : 4.4).front;
    gearbox = { input, output, centre, pairs, sprocket: { z: zStack - 26, teeth, radius: sprocketRadiusMm(teeth) }, zFront: first + 12, zRear: zStack - 10 };

    // L'alternateur en bout de vilebrequin, à gauche de la moto, et devant lui la roue libre du démarreur.
    const rotor = Math.min(Math.max(bore * 0.7, 44), 60);
    const ringZ = layout.ring.z;
    alternator = { z0: ringZ - 9 - Math.min(Math.max(bore * 0.5, 30), 44), z1: ringZ - 9, radius: rotor };
    // Le démarreur : au-dessus de la boîte, derrière le bloc.
    const spot: P2R = layout.banks === 1
      ? direction(inDeg + 50, Math.max(primaryCentre * 1.06, basket + 62))
      : (() => { const p = direction(Math.min(rearBeta - 45, -80), basket + 34); return [input[0] + p[0], input[1] + p[1]] as P2R; })();
    const free: RaceGear = { x: 0, y: 0, z: ringZ, width: 8, teeth: layout.ring.teeth, radius: layout.ring.radius, ratio: 1, phase: 0 };
    const pinionR = 8;
    const far = Math.hypot(spot[0], spot[1]);
    const reachP: P2R = [spot[0] * (1 - pinionR / far), spot[1] * (1 - pinionR / far)];
    const train = idlerTrain(free, reachP[0], reachP[1], far - free.radius > 84 ? 2 : 1);
    const lastIdler = train[train.length - 1];
    const pinionTeeth = 10;
    train.push({ x: spot[0], y: spot[1], z: ringZ, width: 8, teeth: pinionTeeth, radius: pinionR, ratio: (-lastIdler.ratio * lastIdler.radius) / pinionR, phase: meshPhase(lastIdler, spot[0], spot[1], pinionTeeth) });
    starter = { x: spot[0], y: spot[1], z0: ringZ + 12, z1: ringZ + 12 + 92, radius: 26, gears: train };

    // Le carter moteur : autour du vilebrequin sur toute sa longueur, autour des arbres de boîte derrière.
    const crankCase: RaceBox = { outline: hull([...ringPoints(0, 0, caseR), ...(layout.banks === 1 ? [[-half, caseR * 0.6], [half, caseR * 0.6]] as P2R[] : [])]), z0: crankZ0 - 2, z1: crankZ1 + 2 };
    const biggestOut = Math.max(...pairs.map((pair) => pair.outRadius));
    const biggestIn = Math.max(...pairs.map((pair) => pair.inRadius));
    const boxCase: RaceBox = { outline: hull([...ringPoints(0, 0, caseR * 0.96), ...ringPoints(input[0], input[1], biggestIn + 9), ...ringPoints(output[0], output[1], biggestOut + 8)]), z0: gearbox.zRear, z1: gearbox.zFront };
    const clutchCover: RaceBox = { outline: ringPoints(input[0], input[1], clutchRadius + 6, 32), z0: zGear - gearWidth / 2 - 3, z1: clutch.z1 + 5 };
    cases.push(crankCase, boxCase, clutchCover);
    const all = [...crankCase.outline, ...boxCase.outline, ...clutchCover.outline].map((p) => world(p[0], p[1]));
    caseBottom = Math.min(...all.map((p) => p[1]));
    caseFrontX = Math.max(...crankCase.outline.map((p) => world(p[0], p[1])[0]));

    // Le carter d'huile : petit, sous le carter moteur, d'un côté si les tubes passent de l'autre.
    const length = crankZ1 - crankZ0;
    const beside = layout.count >= 3 && length > 210;
    const depth = Math.min(Math.max(bore * 0.7, 44), 62);
    const topW = 62;
    const cx = Math.max(world(input[0], input[1])[0] * 0.55, -70);
    const top = caseBottom + 26;
    const bottom = caseBottom - depth;
    const z0s = beside ? zMid - length * 0.36 : crankZ0 + 4;
    const z1s = beside ? zMid + length * 0.02 : crankZ1 - 4;
    const wall = (y: number): number => topW - (topW * 0.32 * (top - y)) / (top - bottom);
    const level = bottom + depth * 0.52;
    sump = {
      dry: false,
      outline: [own(cx - topW, top), own(cx - wall(bottom), bottom), own(cx + wall(bottom), bottom), own(cx + topW, top)],
      oil: [own(cx - wall(level), level), own(cx - wall(bottom), bottom + 1), own(cx + wall(bottom), bottom + 1), own(cx + wall(level), level)],
      z0: z0s,
      z1: z1s,
    };
    collectorZ = beside ? zMid + length * 0.2 : crankZ1 + 34;
    crankHeight = -bottom;
  } else {
    // Une monoplace : l'embrayage en bout de vilebrequin, à peine plus gros que son empilage ; pas de volant, pas de couronne.
    const z1 = crankZ0 - 10;
    clutch = { x: 0, y: 0, z0: z1 - stack - 16, z1, radius: basket };
    const wb = Math.max(caseR + 6, layout.flat ? caseR + 6 : 0);
    const bottom = -crankHeight;
    const plate = 13;
    const outer = layout.flat ? deck * 0.72 : wb;
    sump = {
      dry: true,
      outline: [[-outer, bottom + plate], [-outer + 5, bottom], [outer - 5, bottom], [outer, bottom + plate]],
      oil: [[-outer + 7, bottom + 5.5], [-outer + 7, bottom + 3], [outer - 7, bottom + 3], [outer - 7, bottom + 5.5]],
      z0: zRearAll,
      z1: zFrontAll,
    };
    if (!layout.flat) cases.push({ outline: [[-outer, bottom + plate], [outer, bottom + plate], [caseR, layout.banks === 1 ? caseR * 0.4 : -crankHeight * 0.1], [-caseR, layout.banks === 1 ? caseR * 0.4 : -crankHeight * 0.1]], z0: zRearAll, z1: zFrontAll });
    else cases.push({ outline: [[-outer, bottom + plate], [outer, bottom + plate], [outer, -half], [-outer, -half]], z0: zRearAll, z1: zFrontAll });
    // Les pompes d'un carter sec, huile et eau, de part et d'autre, dans l'axe du bloc.
    const long = (zFrontAll - zRearAll) * 0.62;
    for (const side of [-1, 1]) pumps.push({ x: side * (outer + 15), y: bottom + 22, radius: 16, z0: zFrontAll - long, z1: zFrontAll });
    for (const x of [-1, 1]) for (const y of [bottom + 20, deck * 0.42]) studs.push([x * (y < 0 ? outer - 10 : half * 0.9), y, zRearAll]);
    caseBottom = bottom;
    caseFrontX = outer;
    if (!layout.twoStroke) {
      // Deux rangées qui se gênent au premier intermédiaire prennent chacune leur plan.
      const width = Math.max(bore * 0.13, 9);
      const zs = layout.sprocket.z;
      if (valve.inline) {
        // Des culbuteurs : un seul arbre, dans le bloc.
        timing.push(timingTrain(betaOf(0), valve.camX, valve.camY, [-layout.byBank[0][0].intakeSide], zs[0], width));
      } else {
        for (let bank = 0; bank < layout.banks; bank++) timing.push(timingTrain(betaOf(bank), valve.sohc ? 0 : valve.camX, valve.camY, valve.sohc ? [1] : [-1, 1], zs[bank] ?? zs[0], width));
      }
    }
  }

  // ── L'admission : un corps et un cornet par cylindre, dans la boîte à air ──
  const stackDeg = layout.banks === 1 ? 45 : Math.min(Math.max(90 - layout.halfDeg, 0), 62);
  const trumpets: Trumpet[] = [];
  const runners: RaceGeometry['runners'] = [];
  const trumpetR = layout.twoStroke ? bore * 0.24 : bore * 0.29;
  const visible = Math.max(layout.stackMm - bore * 0.78, bore * 0.85);
  const common = layout.carb !== null && layout.carb.kind !== 'multi' && layout.count > 1;
  const mouthPoint = (index: number): { from: P2R; dir: P2R; z: number } => {
    const cylinder = layout.cylinders[index];
    const beta = betaOf(cylinder.bank);
    const ported = layout.twoStroke;
    const mx = ported ? ported.mouthX : head.inX + layout.rowSpread;
    const my = ported ? ported.inletMouthY : deck + head.inY;
    const from = front(beta, cylinder.intakeSide * mx, my);
    const dir = front(beta, cylinder.intakeSide * Math.cos(stackDeg * DEG), Math.sin(stackDeg * DEG));
    return { from, dir, z: cylinder.z };
  };
  for (const cylinder of layout.cylinders) {
    const { from, dir, z } = mouthPoint(cylinder.index);
    // Du conduit de la culasse au cornet : le tube tourne d'abord, s'il ne sort pas déjà dans l'axe.
    const beta = betaOf(cylinder.bank);
    const portDir = layout.twoStroke ? front(beta, cylinder.intakeSide, 0.1) : front(beta, cylinder.intakeSide * head.inDir[0], head.inDir[1]);
    const turn = bore * 0.32;
    const knee: P2R = [from[0] + portDir[0] * turn * 0.5 + dir[0] * turn * 0.5, from[1] + portDir[1] * turn * 0.5 + dir[1] * turn * 0.5];
    const mouth: P2R = [knee[0] + dir[0] * (visible - turn), knee[1] + dir[1] * (visible - turn)];
    const throttle: P2R = [knee[0] + dir[0] * (visible - turn) * 0.32, knee[1] + dir[1] * (visible - turn) * 0.32];
    trumpets.push({ cylinder: cylinder.index, path: [from, knee, throttle, mouth], z, radius: trumpetR, throttle, dir, mouth });
  }
  if (common && layout.carb) {
    // Un seul carburateur : un tube par cylindre jusqu'à lui, à mi-longueur.
    const mean = trumpets.reduce<P2R>((sum, item) => [sum[0] + item.mouth[0] / trumpets.length, sum[1] + item.mouth[1] / trumpets.length], [0, 0]);
    const dir = layout.banks === 1 ? trumpets[0].dir : ([0, 1] as P2R);
    const throat = (layout.carb.throatM * 1000) / 2;
    const long = bore * 0.9;
    for (const item of trumpets) {
      runners.push({ path: smoothPath([[item.path[0][0], item.path[0][1], item.z], [item.path[1][0], item.path[1][1], item.z], [(item.path[1][0] + mean[0]) / 2, (item.path[1][1] + mean[1]) / 2, (item.z + zMid) / 2], [mean[0], mean[1], zMid]], 5), radius: Math.min(bore * 0.2, throat * 1.1) });
    }
    trumpets.length = 0;
    trumpets.push({ cylinder: -1, path: [mean, [mean[0] + dir[0] * long * 0.2, mean[1] + dir[1] * long * 0.2], [mean[0] + dir[0] * long * 0.4, mean[1] + dir[1] * long * 0.4], [mean[0] + dir[0] * long, mean[1] + dir[1] * long]], z: zMid, radius: throat * 1.15, throttle: [mean[0] + dir[0] * long * 0.4, mean[1] + dir[1] * long * 0.4], dir, mouth: [mean[0] + dir[0] * long, mean[1] + dir[1] * long] });
  }

  // La boîte à air : une caisse dans le repère de la machine, autour des bouches. Des cônes à l'air libre la remplacent.
  let airbox: RaceGeometry['airbox'] = null;
  const mouths = trumpets.map((item) => world(item.mouth[0], item.mouth[1]));
  const mouthX0 = Math.min(...mouths.map((p) => p[0]));
  const mouthX1 = Math.max(...mouths.map((p) => p[0]));
  // Le plancher suit les bouches de chaque côté : sur un V penché, elles ne sont pas à la même hauteur.
  const mouthLeft = Math.min(...mouths.filter((p) => p[0] < mouthX0 + 1).map((p) => p[1]));
  const mouthRight = Math.min(...mouths.filter((p) => p[0] > mouthX1 - 1).map((p) => p[1]));
  const mouthY1 = Math.max(...mouths.map((p) => p[1]));
  const room = trumpetR * 1.9 + 12;
  const airZ0 = trumpets.length > 1 ? zRearAll - bore * 0.02 : zMid - bore * 0.9;
  const airZ1 = trumpets.length > 1 ? zFrontAll + bore * 0.02 : zMid + bore * 0.9;
  if (boosted || layout.airFilter !== 'cone') {
    const under = Math.min(bore * 0.42, visible * 0.4);
    const high = mouthY1 + (boosted ? bore * 0.75 : bore * 1.05);
    const taper = boosted ? 0.86 : 0.7;
    const mid = (mouthX0 + mouthX1) / 2;
    const wide = (mouthX1 - mouthX0) / 2 + room;
    airbox = {
      outline: [own(mid - wide, mouthLeft - under), own(mid + wide, mouthRight - under), own(mid + wide, mouthY1 + bore * 0.35), own(mid + wide * taper, high), own(mid - wide * taper, high), own(mid - wide, mouthY1 + bore * 0.35)],
      z0: airZ0,
      z1: airZ1,
      pressurised: boosted,
    };
  }
  const airTop: P2R = world(...((airbox ? airbox.outline[3] : trumpets[0].mouth) as P2R));

  // ── L'échappement ──
  const headers: RaceHeader[] = [];
  const pipeR = bore * 0.25;
  const portOut = (index: number): { from: P2R; dir: P2R; z: number } => {
    const cylinder = layout.cylinders[index];
    const beta = betaOf(cylinder.bank);
    const ported = layout.twoStroke;
    const side = -cylinder.intakeSide;
    const from = front(beta, side * (ported ? ported.mouthX : head.exX + layout.rowSpread), ported ? ported.exhaustMouthY : deck + head.exY);
    const dir = ported ? front(beta, side, -0.2) : front(beta, side * head.exDir[0], head.exDir[1]);
    return { from, dir, z: cylinder.z };
  };
  // Le faisceau à l'entrée d'un collecteur : les tubes côte à côte, en carré, en triangle ou en couronne.
  const bundle = (count: number, k: number, radius: number): P2R => {
    if (count === 1) return [0, 0];
    const ring = radius / Math.sin(Math.PI / count);
    const a = (k / count) * Math.PI * 2 + Math.PI / count;
    return [Math.cos(a) * ring * 0.96, Math.sin(a) * ring * 0.96];
  };
  const separate = config.routing === 'dual' && layout.banks === 2;

  const turbos: RaceTurbo[] = [];
  let charger: RaceCharger | null = null;
  let cooler: RaceGeometry['cooler'] = null;

  if (bike) {
    // Le turbo d'une moto : devant le moteur, là où se rejoignent les tubes (supposé).
    const turboAt: P2R | null = layout.turbo ? [caseFrontX + 62 + 66 * layout.turboScale, 14] : null;
    const groups: number[][] = layout.banks === 2 && !turboAt && (separate || !layout.flat) ? [layout.byBank[0].map((c) => c.index), layout.byBank[1].map((c) => c.index)] : [layout.cylinders.map((c) => c.index)];
    const rearX = Math.min(...cases[1].outline.map((p) => world(p[0], p[1])[0]), ...cases[2].outline.map((p) => world(p[0], p[1])[0]));
    groups.forEach((group, which) => {
      const primaries: P3R[][] = [];
      // La rangée arrière d'un V sort derrière le moteur, et descend derrière la boîte.
      const rear = layout.banks === 2 && !layout.flat && which === 0 && groups.length === 2;
      const cz = rear ? collectorZ - Math.min(pipeR * 4, 60) : collectorZ;
      group.forEach((index, k) => {
        const { from, dir, z } = portOut(index);
        const p = world(from[0], from[1]);
        const d = world(dir[0], dir[1]);
        const [oy, oz] = bundle(group.length, k, pipeR);
        const lerp = (share: number) => z + (cz + oz - z) * share;
        const points: P3R[] = [own3(p[0], p[1], z), own3(p[0] + d[0] * pipeR * 2.4, p[1] + d[1] * pipeR * 2.4, z)];
        if (turboAt) {
          points.push(own3(Math.max(p[0] + 30, turboAt[0] - 10), (p[1] + turboAt[1]) / 2 + 40, lerp(0.55)), own3(turboAt[0], turboAt[1] + 58, lerp(1)));
        } else if (rear) {
          points.push(own3(rearX - 34, p[1] * 0.45, lerp(0.4)), own3(rearX - 30, caseBottom * 0.4, lerp(0.85)), own3(rearX - 44 + oy, caseBottom - 22, lerp(1)));
        } else {
          const under = caseBottom - 24 - pipeR + oy;
          points.push(own3(caseFrontX + pipeR + 18, 6, lerp(0.12)), own3(caseFrontX * 0.72 + pipeR, caseBottom * 0.72, lerp(0.5)), own3(12, under, lerp(0.96)), own3(-34, under, lerp(1)));
        }
        primaries.push(smoothPath(points, 6));
      });
      if (turboAt) {
        headers.push({ primaries, radius: pipeR, collector: [own3(turboAt[0], turboAt[1] + 66, cz), own3(turboAt[0], turboAt[1] + 40, cz)], collectorRadii: [pipeR * 1.9, pipeR * 1.5], cylinders: group });
        return;
      }
      const startX = rear ? rearX - 44 : -34;
      const y = rear ? caseBottom - 22 : caseBottom - 24 - pipeR;
      const wide = group.length === 1 ? pipeR : pipeR * (group.length === 2 ? 1.9 : 2.3);
      const tail = Math.max(pipeR * 1.45, 20);
      const endX = Math.min(rearX, startX) - (rear ? 120 : 90);
      headers.push({
        primaries,
        radius: pipeR,
        collector: smoothPath([own3(startX, y, cz), own3(startX - 26, y, cz), own3(startX - 92, y + 2, cz), own3((startX - 92 + endX) / 2, y + 10, cz), own3(endX, y + 26, cz)], 4),
        collectorRadii: [],
        cylinders: group,
      });
      const h = headers[headers.length - 1];
      h.collectorRadii = h.collector.map((_, k) => (k < 4 ? wide : k < 8 ? wide + ((tail - wide) * (k - 3)) / 5 : tail));
    });
    if (turboAt) {
      const s = layout.turboScale;
      const inPlenum: P3R = own3((mouthX0 + mouthX1) / 2 + room * 0.6, airTop[1] - bore * 0.35, zFrontAll);
      const zT = collectorZ;
      const unit: RaceTurbo = {
        x: own(...turboAt)[0], y: own(...turboAt)[1], shaft: 0,
        turbineZ: zT, compressorZ: zT + 104 * s,
        turbineWheel: 26 * s, turbineHousing: 46 * s, compressorWheel: 30 * s, compressorHousing: 52 * s,
        motor: config.electricTurboKw > 0 ? { z: zT + 52 * s, radius: 24, length: 34 } : null,
        outlet: smoothPath([own3(turboAt[0], turboAt[1], zT - 30 * s), own3(turboAt[0] - 6, turboAt[1] - 40, zT - 62 * s), own3(caseFrontX * 0.5, caseBottom - 40, zT - 40), own3(-60, caseBottom - 42, zT - 10), own3(rearX - 90, caseBottom - 16, zT)], 6),
        outletRadius: Math.max(24 * s, 20),
        wastegate: smoothPath([own3(turboAt[0] + 44 * s, turboAt[1], zT), own3(turboAt[0] + 40 * s, turboAt[1] - 46, zT - 20), own3(turboAt[0] - 10, turboAt[1] - 74, zT - 34)], 5),
        inlet: [own3(turboAt[0], turboAt[1], zT + 104 * s + 20), own3(turboAt[0], turboAt[1], zT + 104 * s + 62)],
        // L'air sort vers le haut de la moto, du côté de la roue avant.
        scroll: { angle: lean * DEG, sign: 1 },
        delivery: [],
      };
      const lift = turboAt[1] + 52 * s;
      const from = own3(turboAt[0] + 52 * s * (1 - SCROLL_SECTION * 0.1), turboAt[1], unit.compressorZ);
      if (layout.intercooler === 'none') {
        unit.delivery = smoothPath([from, own3(turboAt[0] + 50 * s, lift + 60, unit.compressorZ), own3(turboAt[0] - 30, airTop[1] - 20, unit.compressorZ - 12), inPlenum], 7);
      } else {
        const cx = turboAt[0] + 78 * s;
        const cy = lift + 130;
        cooler = { x: own(cx, cy)[0], y: own(cx, cy)[1], z: zMid, hx: 22, hy: 58, hz: Math.min(110, (zFrontAll - zRearAll) * 0.45), out: smoothPath([own3(cx, cy + 58, zMid - 40), own3(cx - 30, cy + 120, zMid - 20), inPlenum], 7) };
        unit.delivery = smoothPath([from, own3(turboAt[0] + 54 * s, lift, unit.compressorZ), own3(cx, cy - 58, zMid + 60)], 6);
      }
      turbos.push(unit);
    }
  } else {
    // Une monoplace : les tubes de chaque rangée se rejoignent en arrière, puis une sortie par rangée, ou la turbine.
    const twin = layout.turbo && layout.twinTurbo;
    const s = layout.turboScale;
    const Rt = 56 * s;
    const Rc = 62 * s;
    const motor = layout.turbo && config.electricTurboKw > 0;
    const motorR = 31;
    // L'arbre du turbo : au fond du V, au-dessus de l'embrayage ; au-dessus d'un boxer ; à côté d'une rangée seule.
    const inV = layout.banks === 2 && !layout.flat;
    let shaftX = 0;
    let shaftY = 0;
    if (inV) shaftY = Math.max((half + (motor ? motorR + 5 : 16)) / Math.sin(layout.halfDeg * DEG), clutch.radius + Rt + 14);
    else if (layout.flat) shaftY = half + Math.max(Rc, Rt) + 26;
    else {
      shaftX = head.exX + pipeR * 3 + Rt;
      shaftY = deck * 0.62;
    }
    const zT = zRearAll - 16 - 30 * s;
    const zC = motor || !inV ? zFrontAll + (inV ? 44 : -20) + 34 * s : zT + 92 * s;
    for (let bank = 0; bank < layout.banks; bank++) {
      const group = layout.byBank[bank].map((c) => c.index);
      const primaries: P3R[][] = [];
      const reference = portOut(group[0]);
      const side = reference.dir[0] >= 0 ? 1 : -1;
      const out: P2R = [reference.from[0] + reference.dir[0] * pipeR * 3.1, reference.from[1] + reference.dir[1] * pipeR * 3.1];
      const drop = layout.flat ? -pipeR * 1.2 : 0;
      const cz = zRearAll + bore * 0.18;
      const to: P3R = [out[0], out[1] + drop, cz];
      group.forEach((index, k) => {
        const { from, dir, z } = portOut(index);
        const [ox, oy] = bundle(group.length, k, pipeR);
        const far = Math.max(z - cz, 1);
        const points: P3R[] = [[from[0], from[1], z], [from[0] + dir[0] * pipeR * 2.1, from[1] + dir[1] * pipeR * 2.1, z - pipeR * 0.7]];
        if (far > bore * 1.3) points.push([to[0] + ox * 1.05, to[1] + oy * 1.05, z - Math.min(far * 0.45, bore * 1.05)]);
        points.push([to[0] + ox, to[1] + oy, cz + 14], [to[0] + ox, to[1] + oy, cz]);
        primaries.push(smoothPath(points, 6));
      });
      const wide = group.length === 1 ? pipeR : pipeR * (group.length === 2 ? 1.95 : group.length === 3 ? 2.15 : group.length === 4 ? 2.4 : 2.7);
      const tail = Math.max(pipeR * 1.42, 24);
      let collector: P3R[];
      if (layout.turbo) {
        const enter: P3R = twin ? [side * (Math.abs(out[0]) - Rt * 0.2), out[1] - Rt * 0.8, zT] : [shaftX + (inV || layout.flat ? side * Rt * 0.92 : -Rt * 0.3), shaftY + (inV || layout.flat ? 8 : Rt * 0.9), zT];
        collector = smoothPath([to, [to[0], to[1], cz - 24], [to[0] * 0.92, to[1] * 0.96 + 4, cz - 74], [(to[0] + enter[0]) / 2, (to[1] + enter[1]) / 2 + 6, (cz - 80 + zT) / 2 - 14], enter], 5);
      } else {
        const end: P3R = separate || layout.banks === 1 || config.routing !== 'single' ? [to[0] * 0.94, to[1] + 34, cz - 330] : [side * tail * 1.05, Math.max(to[1] * 0.75, clutch.radius + 60), cz - 330];
        collector = smoothPath([to, [to[0], to[1], cz - 26], [to[0], to[1] + 3, cz - 120], [(to[0] + end[0]) / 2, (to[1] + end[1]) / 2, cz - 220], end], 5);
      }
      const reduced = layout.turbo ? pipeR * 1.25 : tail;
      headers.push({ primaries, radius: pipeR, collector, collectorRadii: collector.map((_, k) => (k < 3 ? wide : k < 9 ? wide + ((reduced - wide) * (k - 2)) / 7 : reduced)), cylinders: group });
      if (twin) turbos.push(turboUnit(side * (Math.abs(out[0]) - Rt * 0.2 + 0), out[1] - Rt * 1.5, bank as 0 | 1, side, zT, zT + 92 * s, false));
    }
    if (layout.turbo && !twin) turbos.push(turboUnit(shaftX, shaftY, 0, 1, zT, zC, motor));
    if (layout.turbo && layout.intercooler !== 'none') {
      // L'échangeur : dans un ponton sur la vraie voiture ; ici ramené contre le moteur, à côté du compresseur (supposé).
      const water = layout.intercooler === 'air_to_water';
      const unit = turbos[0];
      const z = Math.max(unit.compressorZ, zFrontAll + 40);
      const hx = water ? 34 : 44;
      const x = -Math.max(unit.compressorHousing + 46 + hx, twin ? 0 : 120);
      const y = Math.max(-crankHeight + 100, 40);
      const plenumEnd: P3R = airbox ? [-airbox.outline[1][0] * 0.55, (airbox.outline[1][1] + airbox.outline[3][1]) / 2, airbox.z1] : [0, deck + bore, zFrontAll];
      cooler = { x, y, z, hx, hy: water ? 62 : 92, hz: water ? 44 : 58, out: smoothPath([[x, y + (water ? 62 : 92), z - 16], [x, y + 132, z - 16], [plenumEnd[0] - 10, plenumEnd[1], z - 10], plenumEnd], 7) };
      for (const item of turbos) {
        item.scroll = { angle: -Math.PI / 2, sign: -1 };
        const exit = scrollExit(item.x, item.y, item.compressorHousing, item.scroll);
        const foot = y - (water ? 62 : 92);
        item.delivery = smoothPath([[exit.x, exit.y, item.compressorZ], [exit.x - item.compressorHousing * 0.7, exit.y - 3, item.compressorZ + 2], [(exit.x - item.compressorHousing + x) / 2, Math.min(exit.y, foot) - 24, (item.compressorZ + z) / 2 + 8], [x, foot - 14, z + 8], [x, foot, z + 8]], 6);
      }
    } else if (layout.turbo) {
      for (const item of turbos) {
        const plenumEnd: P3R = airbox ? [-airbox.outline[1][0] * 0.5, (airbox.outline[1][1] + airbox.outline[3][1]) / 2, airbox.z1] : [0, deck + bore, zFrontAll];
        item.scroll = { angle: Math.PI, sign: -1 };
        const exit = scrollExit(item.x, item.y, item.compressorHousing, item.scroll);
        item.delivery = smoothPath([[exit.x, exit.y, item.compressorZ], [exit.x - 6, exit.y + item.compressorHousing, item.compressorZ], [plenumEnd[0] - 20, plenumEnd[1] - 12, Math.max(item.compressorZ, plenumEnd[2] + 30)], plenumEnd], 7);
      }
    }
  }

  function turboUnit(x: number, y: number, shaft: 0 | 1, side: number, zT: number, zC: number, motor: boolean): RaceTurbo {
    const s = layout.turboScale;
    const Rt = 56 * s;
    const Rc = 62 * s;
    const outletRadius = 40 * s;
    return {
      x, y, shaft, turbineZ: zT, compressorZ: zC,
      turbineWheel: 38 * s, turbineHousing: Rt, compressorWheel: 41 * s, compressorHousing: Rc,
      motor: motor ? { z: (zT + zC) / 2, radius: 31, length: 82 } : null,
      outlet: smoothPath([[x, y, zT - 26 * s], [x, y + 2, zT - 90 * s], [x, y + 16, zT - 250]], 6),
      outletRadius,
      wastegate: smoothPath([[x + side * Rt * 0.7, y + Rt * 0.55, zT - 6], [x + side * (outletRadius + 22), y + 34, zT - 60 * s], [x + side * (outletRadius + 20), y + 30, zT - 250]], 6),
      inlet: [[x, y, zC + 24 * s], [x, y, zC + 58 * s]],
      scroll: { angle: Math.PI, sign: -1 },
      delivery: [],
    };
  }

  // ── Le compresseur mécanique : entraîné par des pignons, jamais par une courroie ──
  if (layout.charger) {
    const volumetric = layout.charger !== 'centrifugal';
    const housing = volumetric ? bore * 0.6 : bore * 0.72;
    const wheel = bore * 0.47;
    let x: number;
    let y: number;
    let z: number;
    if (bike && layout.banks === 1) {
      // Derrière les cylindres, au-dessus de la boîte : le démarreur lui laisse la place.
      x = -(half + housing + 14);
      y = Math.max((starter ? starter.y + starter.radius : 0) + housing + 6, deck * 0.86);
      z = zMid;
    } else if (layout.banks === 2 && !layout.flat) {
      x = 0;
      y = Math.max((half + housing * 0.6) / Math.sin(layout.halfDeg * DEG), clutch.radius);
      z = volumetric ? zMid : zFrontAll + 46;
    } else if (layout.flat) {
      x = 0;
      y = half + housing + 24;
      z = zMid;
    } else {
      x = -(head.inX + housing + bore * 0.5);
      y = deck * 0.45;
      z = zFrontAll - housing;
    }
    const halfZ = volumetric ? Math.min((zFrontAll - zRearAll) * 0.36, bore * 1.3) : bore * 0.26;
    // Le train : sur le nez du vilebrequin, devant la distribution, jusqu'au petit pignon de l'arbre.
    const zDrive = Math.max(chainFront + 9, layout.frontZ + 9);
    const far = Math.hypot(x, y);
    const crankGear: RaceGear = { x: 0, y: 0, z: zDrive, width: 11, teeth: 44, radius: Math.min(far * 0.27, bore * 0.6), ratio: 1, phase: 0 };
    const pinionR = volumetric ? far * 0.18 : far * 0.09;
    const gears = idlerTrain(crankGear, x * (1 - pinionR / far), y * (1 - pinionR / far), 1);
    const last = gears[gears.length - 1];
    const module = (2 * crankGear.radius) / crankGear.teeth;
    const teeth = Math.max(9, Math.round((2 * pinionR) / module));
    gears.push({ x, y, z: zDrive, width: 11, teeth, radius: pinionR, ratio: (-last.ratio * last.teeth) / teeth, phase: meshPhase(last, x, y, teeth) });
    const target: P2R = airbox ? [(airbox.outline[0][0] + airbox.outline[5][0]) / 2, (airbox.outline[0][1] + airbox.outline[5][1]) / 2] : trumpets[0].mouth;
    const rise: P2R = own(0, 1);
    // L'air quitte la volute vers le haut, du côté opposé aux cylindres.
    const scroll: Scroll = { angle: Math.PI + lean * DEG, sign: -1 };
    const exit = volumetric ? { x: x + rise[0] * housing * 0.7, y: y + rise[1] * housing * 0.7, dx: rise[0], dy: rise[1] } : scrollExit(x, y, housing, scroll);
    charger = {
      volumetric, x, y, z, housing, wheel, halfZ, drive: gears, scroll,
      inlet: smoothPath([[x, y, z - halfZ - 4], [x, y, z - halfZ - bore * 0.45], [x + rise[0] * bore * 0.5 - bore * 0.5, y + rise[1] * bore * 0.5, z - halfZ - bore * 0.9]], 6),
      delivery: smoothPath([[exit.x, exit.y, z], [exit.x + exit.dx * housing * 0.8, exit.y + exit.dy * housing * 0.8, z], [target[0] - rise[1] * bore * 0.3, target[1] + rise[0] * bore * 0.3, z], [target[0] + 4, target[1] + 2, z]], 6),
    };
  }

  // ── Le cadre des deux coupes, dans le repère de la machine ──
  const seen: P2R[] = [];
  const see = (points: readonly (readonly number[])[]) => { for (const p of points) seen.push(world(p[0], p[1])); };
  see(block.outline);
  for (const item of cases) see(item.outline);
  see(sump.outline);
  if (airbox) see(airbox.outline);
  for (const item of trumpets) see(item.path);
  for (const item of headers) {
    for (const path of item.primaries) see(path);
    if (!layout.turbo) see(item.collector.slice(0, 8));
  }
  for (const item of turbos) see([...ringPoints(item.x, item.y, Math.max(item.turbineHousing, item.compressorHousing) + 6), ...item.delivery]);
  if (cooler) see([[cooler.x - cooler.hx, cooler.y - cooler.hy], [cooler.x + cooler.hx, cooler.y + cooler.hy], ...cooler.out]);
  if (charger) see([...ringPoints(charger.x, charger.y, charger.housing + 4), ...charger.delivery]);
  if (gearbox) see(ringPoints(gearbox.output[0], gearbox.output[1], gearbox.sprocket.radius + 8));
  if (starter) see(ringPoints(starter.x, starter.y, starter.radius));
  for (let bank = 0; bank < layout.banks; bank++) {
    for (const side of [-1, 1]) see([front(betaOf(bank), side * (valve.coverW + layout.rowSpread), valve.coverTop), front(betaOf(bank), 0, valve.coverTop + bore * (layout.twoStroke ? 1.1 : 0.42))]);
  }
  const margin = 10;
  const frontFrame = { xMin: Math.min(...seen.map((p) => p[0])) - margin, xMax: Math.max(...seen.map((p) => p[0])) + margin, yMin: Math.min(...seen.map((p) => p[1])) - margin, yMax: Math.max(...seen.map((p) => p[1])) + margin };
  let zMin = Math.min(zRearAll, clutch.z0, gearbox ? gearbox.sprocket.z - 14 : 0, alternator ? alternator.z0 : 0);
  let zMax = Math.max(zFrontAll, chainFront + bore * 0.05, clutch.z1);
  for (const item of turbos) {
    zMin = Math.min(zMin, item.turbineZ - 60);
    zMax = Math.max(zMax, item.compressorZ + 60);
  }
  if (charger) zMax = Math.max(zMax, charger.drive[0].z + 12);

  return {
    family, leanDeg: lean, block, cases, sump, crankHeight, torqueNm, direct: config.fuelSystem === 'direct', clutchSize, clutch, primary, gearbox, alternator, starter, timing, pumps, studs,
    trumpets, runners, airbox, headers, turbos, charger, cooler,
    front: frontFrame, side: { zMin: zMin - 8, zMax: zMax + 8 },
  };
}
