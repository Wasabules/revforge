/**
 * La taille réelle du moteur dessiné. Tout le dessin est en millimètres, tiré de l'alésage, de la course et de l'entraxe des
 * cylindres ; ici, on en sort l'encombrement, le bloc d'une voiture, et ce qui donne l'échelle à l'écran : une règle de 300 mm
 * et une canette de 33 cl, à côté du moteur en 3D ; une barre de 100 mm sous chaque coupe en 2D.
 */
import type * as T from 'three';
import { bankToFront, DEG, type EngineLayout } from './engineLayout';
import { SIZE_REFERENCE } from './machine';
import { MeshBuilder, m34, type Stage3D, toGeometry } from './render3d';

type P2 = [number, number];

/**
 * Le rayon du cadre d'un gros moteur de voiture (un V8 de 5 L : 500 mm). Une moto et une monoplace prennent au moins
 * celui-là : cadrées au plus près, elles paraîtraient aussi grosses qu'un V8.
 */
export const FRAME_RADIUS_MM = 510;

/** La règle posée à côté du moteur. */
export const RULER_MM = 300;

export interface CarBlock {
  outline: P2[];
  panWidth: number;
  panTop: number;
  panDepth: number;
  /** Ce que balaient les contrepoids. */
  swing: number;
}

/** Le bloc d'une voiture vu de face, et son carter d'huile. Une moto et une monoplace ont les leurs (`raceGeometry`). */
export function carBlock(layout: EngineLayout): CarBlock {
  const { bore, deck } = layout;
  const ported = layout.twoStroke;
  const swing = Math.max(layout.crank * 1.25 + bore * 0.1, layout.mainRadius * 1.6);
  // Un VR, un W : le bloc couvre les deux rangées de chaque culasse.
  const blockHalf = bore * 0.66 + layout.rowSpread;
  const fp = [0, 0];
  const fromBank = (beta: number, x: number, y: number): P2 => {
    bankToFront(fp, beta, x, y);
    return [fp[0], fp[1]];
  };
  let outline: P2[];
  let panWidth: number;
  let panTop: number;
  if (layout.banks === 1) {
    const flange = Math.max(swing + bore * 0.05, blockHalf);
    panWidth = flange;
    panTop = -swing * 0.7;
    outline = [[-flange, panTop], [flange, panTop], [flange, deck * 0.08], [blockHalf, deck * 0.42], [blockHalf, deck], [-blockHalf, deck], [-blockHalf, deck * 0.42], [-flange, deck * 0.08]];
  } else if (layout.flat) {
    const cc = Math.max(swing, blockHalf);
    panWidth = cc * 0.8;
    panTop = -cc;
    outline = [[-deck, -blockHalf], [-cc, -blockHalf], [-cc * 0.8, -cc], [cc * 0.8, -cc], [cc, -blockHalf], [deck, -blockHalf], [deck, blockHalf], [cc, blockHalf], [cc * 0.8, cc], [-cc * 0.8, cc], [-cc, blockHalf], [-deck, blockHalf]];
  } else {
    const flange = Math.max(swing + bore * 0.05, blockHalf);
    panWidth = flange;
    panTop = -swing * 0.72;
    const half = layout.halfDeg;
    const outerR = fromBank(half, blockHalf, deck);
    const innerR = fromBank(half, -blockHalf, deck);
    const innerL = fromBank(-half, blockHalf, deck);
    const outerL = fromBank(-half, -blockHalf, deck);
    const valleyY = fromBank(half, -blockHalf, blockHalf / Math.tan(half * DEG))[1];
    outline = [[-flange, panTop], [flange, panTop], [flange, swing * 0.3], outerR, innerR, [0, valleyY], innerL, outerL, [-flange, swing * 0.3]];
  }
  // Un deux-temps a un carter fermé au plus près du vilebrequin.
  const panDepth = ported ? (layout.flat ? bore * 0.3 : Math.max(ported.caseRadius + panTop, bore * 0.2)) : layout.flat ? bore * 0.55 : Math.max(layout.crank * 1.25 + bore * 0.55, bore * 1.1);
  return { outline, panWidth, panTop, panDepth, swing };
}

/**
 * L'encombrement du moteur nu (mm) : bloc, culasses, couvre-culasses et carter d'huile. Sans volant ni poulie, admission ni
 * échappement. Sur une moto, avec la boîte et l'embrayage, qui sont dans le même carter, et penché comme il l'est sur la machine.
 */
export function engineEnvelope(layout: EngineLayout): { length: number; width: number; height: number } {
  const { bore, valve, race } = layout;
  const lean = race ? race.leanDeg : 0;
  let xMin = Infinity;
  let xMax = -Infinity;
  let yMin = Infinity;
  let yMax = -Infinity;
  const out = [0, 0];
  const see = (x: number, y: number) => {
    bankToFront(out, lean, x, y);
    xMin = Math.min(xMin, out[0]);
    xMax = Math.max(xMax, out[0]);
    yMin = Math.min(yMin, out[1]);
    yMax = Math.max(yMax, out[1]);
  };
  const point = [0, 0];
  for (let bank = 0; bank < layout.banks; bank++) {
    const beta = layout.banks === 1 ? 0 : bank === 0 ? -layout.halfDeg : layout.halfDeg;
    const cover = valve.coverW + layout.rowSpread;
    const half = layout.twoStroke ? valve.coverW : layout.head.half + layout.rowSpread;
    for (const side of [-1, 1]) {
      for (const [x, y] of [[half, layout.deck], [half * 0.92, valve.headTop], [cover, valve.coverTop - bore * 0.14], [cover - bore * 0.18, valve.coverTop]]) {
        bankToFront(point, beta, side * x, y);
        see(point[0], point[1]);
      }
    }
  }
  let z0 = layout.rearZ - bore * 0.04;
  let z1 = layout.frontZ + bore * 0.06;
  if (race) {
    for (const item of [race.block, ...race.cases, race.sump]) {
      for (const [x, y] of item.outline) see(x, y);
      z0 = Math.min(z0, item.z0);
      z1 = Math.max(z1, item.z1);
    }
    if (race.alternator) z0 = Math.min(z0, race.alternator.z0 - 9);
  } else {
    const { outline, panTop, panDepth } = carBlock(layout);
    for (const [x, y] of outline) see(x, y);
    see(0, panTop - panDepth);
  }
  return { length: z1 - z0, width: xMax - xMin, height: yMax - yMin };
}

/** La vue de départ d'un moteur : les angles de la caméra autour de lui. */
export const START_VIEW = { yaw: 0.72, pitch: 0.3 };
/** Demi-angle de champ de la caméra de `render3d.ts` (30° de haut). */
const HALF_FIELD = 15 * (Math.PI / 180);

/** Le rayon à cadrer pour que la règle et la canette, `box`, restent au-dessus du bas de l'image dans la vue de départ. */
export function radiusToShow(box: T.Box3, center: readonly number[]): number {
  const { yaw, pitch } = START_VIEW;
  let need = 0;
  for (const x of [box.min.x, box.max.x]) {
    for (const z of [box.min.z, box.max.z]) {
      const dx = x - center[0];
      const dy = box.min.y - center[1];
      const dz = z - center[2];
      const out = dx * Math.sin(yaw) + dz * Math.cos(yaw);
      const down = out * Math.sin(pitch) - dy * Math.cos(pitch);
      const near = out * Math.cos(pitch) + dy * Math.sin(pitch);
      need = Math.max(need, Math.sin(HALF_FIELD) * (down / (0.9 * Math.tan(HALF_FIELD)) + near));
    }
  }
  return need;
}

/** La règle et la canette, posées au niveau du bas du moteur, du côté de la caméra de départ. En millimètres, comme lui. */
export function referenceProps(stage: Stage3D, bounds: T.Box3): T.Group {
  const { THREE, materials } = stage;
  const group = new THREE.Group();
  group.name = 'size-reference';
  const floor = bounds.min.y;
  const x = bounds.max.x - 16;
  const z = (bounds.min.z + bounds.max.z) / 2 + RULER_MM * 0.1;
  const at = (dx: number, dy: number, dz: number) => m34.translation(m34.create(), x + dx, floor + dy, z + dz);
  const light = new MeshBuilder();
  const dark = new MeshBuilder();
  // Trois segments de 100 mm, clair et foncé en alternance ; une graduation par centimètre, plus longue tous les cinq.
  for (let k = 0; k < 3; k++) (k % 2 ? dark : light).transform(at(0, 1.5, (1 - k) * 100)).box(26, 3, 100);
  for (let k = 1; k < 30; k++) {
    if (k % 10 === 0) continue;
    const long = k % 5 === 0 ? 14 : 8;
    (Math.floor(k / 10) % 2 ? light : dark).transform(at(13 - long / 2, 3.2, 150 - k * 10)).box(long, 0.6, 1.2);
  }
  const { diameter, height } = SIZE_REFERENCE;
  const r = diameter / 2;
  const can = new MeshBuilder().transform(at(-4, 0, -RULER_MM / 2 - r - 14)).lathe([
    [0, 5], [r * 0.6, 3], [r * 0.76, 0], [r * 0.82, 0], [r, 9], [r, height - 13], [r * 0.82, height - 1.5], [r * 0.82, height], [r * 0.77, height], [r * 0.75, height - 5], [0, height - 5],
  ], 32, 40);
  const tab = new MeshBuilder().transform(at(-4, height - 4, -RULER_MM / 2 - r - 14)).box(9, 1.4, 21);
  const add = (builder: MeshBuilder, material: T.Material) => {
    const mesh = new THREE.Mesh(toGeometry(THREE, builder.build()), material);
    mesh.matrixAutoUpdate = false;
    group.add(mesh);
  };
  add(light, stage.surface({ color: 0xe8e2d2, metalness: 0, roughness: 0.7 }));
  add(dark, stage.surface({ color: 0x23262a, metalness: 0, roughness: 0.7 }));
  add(can, materials.alloy);
  add(tab, materials.steel);
  return group;
}
