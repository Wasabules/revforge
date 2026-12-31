/**
 * Les pièces de l'embrayage d'une moto ou d'une monoplace, en maillages : sans WebGL ni three.js. La vue de l'embrayage les
 * montre coupées, celle de la boîte entières, au bout de leur arbre. Même repère que `raceClutch.ts` : x le long de l'arbre.
 */
import { m34, type MeshData, MeshBuilder, revolve } from './mesh3d';
import type { RaceClutchLayout, RaceClutchPart, RaceMaterial } from './raceClutch';

const TAU = Math.PI * 2;
type P2 = [number, number];
type P3 = [number, number, number];

/** Y d'un `MeshBuilder` devient l'axe de l'embrayage, X ; Z d'une roue dentée aussi. */
export const yToX = m34.rotationZ(m34.create(), -Math.PI / 2);
export const zToX = m34.rotationY(m34.create(), Math.PI / 2);
export const at = (x: number, y: number, z: number) => m34.translation(m34.create(), x, y, z);
export const onAxis = (x: number, y: number, z: number, turn = yToX) => m34.multiply(m34.create(), at(x, y, z), turn);

/** Ce qui enferme l'embrayage ne se montre que derrière lui. */
const ENCLOSING = new Set(['cover', 'bell', 'caseWall', 'leftWall', 'boxWall']);

export interface RaceClutchPiece extends Pick<RaceClutchPart, 'group' | 'rank' | 'drive'> {
  material: RaceMaterial;
  data: MeshData;
}

/** Un secteur du même profil, répété : les doigts de la cloche, les languettes d'un disque. */
function sectors(builder: MeshBuilder, points: number[], count: number, share: number, shift: number): void {
  for (let k = 0; k < count; k++) {
    const middle = ((k + shift) / count) * TAU;
    const half = (TAU / count) * share * 0.5;
    builder.add(revolve(points, middle - half, middle + half, 5));
  }
}

/** Toutes les pièces à profil fixe, une par corps et par matière. `only` : les seules parties voulues. */
export function raceClutchPieces(l: RaceClutchLayout, fine = 84, only: (part: RaceClutchPart) => boolean = () => true): RaceClutchPiece[] {
  const groups = new Map<string, { builder: MeshBuilder; piece: Omit<RaceClutchPiece, 'data'> }>();
  const take = (part: Pick<RaceClutchPart, 'group' | 'rank' | 'drive' | 'material'>) => {
    const key = `${part.group}/${part.rank}/${part.drive}/${part.material}`;
    let entry = groups.get(key);
    if (!entry) {
      entry = { builder: new MeshBuilder(), piece: { group: part.group, rank: part.rank, drive: part.drive, material: part.material } };
      groups.set(key, entry);
    }
    return entry.builder;
  };
  const fixed = (group: RaceClutchPart['group'], material: RaceMaterial) => take({ group, material, rank: -1, drive: null });
  for (const part of l.parts) {
    if (!only(part)) continue;
    const builder = take(part);
    if (part.id === 'basketFingers' || part.id === 'cageLegs') {
      // Entre les doigts, la place des languettes.
      sectors(builder, part.points, l.fingers, 0.68, 0.5);
      continue;
    }
    if (ENCLOSING.has(part.id)) {
      builder.add(revolve(part.points, Math.PI, TAU, 40));
      continue;
    }
    if (part.id === 'primaryGear' && l.primary) {
      const { wheel, wheelTeeth, x0, x1 } = l.primary;
      builder.transform(onAxis((x0 + x1) / 2, 0, 0, zToX)).gear(wheelTeeth, wheel - 2, wheel + 1.6, x1 - x0, wheel * 0.84).transform(null);
      builder.add(revolve([-4, wheel * 0.85, -4, 24, -9, 24, -9, wheel * 0.85], 0, TAU, fine));
      // Les ressorts d'amortisseur, entre la roue et la cloche.
      const steel = fixed('basket', 'steel');
      const r = wheel * 0.62;
      for (let k = 0; k < 6; k++) {
        const path: P3[] = [];
        for (let i = 0; i <= 40; i++) {
          const u = i / 40;
          path.push([Math.cos(u * 5 * TAU) * 4.6, Math.sin(u * 5 * TAU) * 4.6, (u - 0.5) * 24]);
        }
        steel.transform(m34.multiply(m34.create(), m34.rotationX(m34.create(), (k / 6) * TAU), at(-6, r, 0))).tube(path, 1.1, 5);
      }
      steel.transform(null);
      continue;
    }
    if (part.id === 'needles' || part.id === 'raceBalls') {
      const [x0, r0, , r1, x1] = part.points;
      const r = (r1 - r0) / 2;
      const count = part.id === 'needles' ? 22 : 16;
      for (let k = 0; k < count; k++) {
        const a = (k / count) * TAU;
        const matrix = onAxis((x0 + x1) / 2, Math.cos(a) * (r0 + r), Math.sin(a) * (r0 + r));
        if (part.id === 'needles') builder.transform(matrix).cylinder(r, x1 - x0, 8);
        else builder.transform(matrix).sphere(Math.min(r, (x1 - x0) / 2), 12, 8);
      }
      builder.transform(null);
      continue;
    }
    builder.add(revolve(part.points, 0, TAU, part.points.length > 20 ? 56 : fine));
    if (part.group === 'pack' && part.drive === 'basket') {
      // Les languettes, dans les créneaux de la cloche ou de la cage.
      const [x0, , , outer, x1] = part.points;
      sectors(builder, [x0, outer - 1, x0, l.R - 0.6, x1, l.R - 0.6, x1, outer - 1], l.fingers, 0.26, 0);
    }
  }

  // Les cannelures de la noix ou du moyeu.
  const teeth = l.wet ? 40 : 30;
  const outer = l.wet ? l.ri - 3 : (24 * l.size.outer) / 97;
  const splines = fixed('hub', l.wet ? 'alloy' : 'steel');
  for (let k = 0; k < teeth; k++) {
    const turn = m34.multiply(m34.create(), m34.rotationX(m34.create(), (k / teeth) * TAU), at((l.x0 + l.xe) / 2, outer + 0.3, 0));
    splines.transform(turn).box(l.stack, 1.8, ((TAU * outer) / teeth) * 0.45);
  }
  splines.transform(null);

  if (l.springs) {
    // Les godets du plateau, les plots de la noix et les vis qui y retiennent les ressorts.
    const s = l.springs;
    const wide = s.coil + s.wire;
    const cups = fixed('plate', 'alloy');
    const posts = fixed('hub', 'alloy');
    const bolts = fixed('hub', 'steel');
    for (let k = 0; k < s.count; k++) {
      const a = springAngle(l, k);
      const y = Math.cos(a) * s.at;
      const z = Math.sin(a) * s.at;
      cups.transform(onAxis(s.from, y, z)).lathe([[5, 0], [5, -2.4], [wide + 2.6, -2.4], [wide + 2.6, l.xe + 6.6 - s.from], [wide + 0.6, l.xe + 6.6 - s.from], [wide + 0.6, 0], [5, 0]], 24);
      posts.transform(onAxis((17 + s.to) / 2, y, z)).cylinder(4.4, s.to - 17, 12);
      bolts.transform(onAxis(s.to + 1, y, z)).cylinder(wide, 2, 20);
      bolts.transform(onAxis(s.to + 4.5, y, z)).cylinder(5, 5, 6);
    }
  } else {
    // Les vis de la cage : au vilebrequin, et au bout de ses colonnes.
    const s = l.size.outer / 97;
    const heads = fixed('basket', 'steel');
    for (let k = 0; k < 8; k++) {
      const a = (k / 8) * TAU;
      heads.transform(onAxis(4.6, Math.cos(a) * 26 * s, Math.sin(a) * 26 * s)).cylinder(3.4 * s, 4, 6);
    }
    for (let k = 0; k < l.fingers; k++) {
      const a = ((k + 0.5) / l.fingers) * TAU;
      heads.transform(onAxis(l.xe + 18.6, Math.cos(a) * (l.R - 4), Math.sin(a) * (l.R - 4))).cylinder(3 * s, 3.4, 6);
    }
  }
  return [...groups.values()].map((entry) => ({ ...entry.piece, data: entry.builder.transform(null).build() }));
}

/** L'angle du ressort `k` autour de l'arbre. */
export const springAngle = (l: RaceClutchLayout, k: number): number => ((k + 0.25) / l.springs!.count) * TAU;

/** Le bout du vilebrequin d'une moto : le tourillon, et le dernier flasque, une masse d'un côté et le bras de l'autre. */
export function crankEndData(): MeshData {
  const shaft = new MeshBuilder();
  shaft.add(revolve([-64, 0, -64, 17, 14, 17, 14, 0], 0, TAU, 40));
  const web: P2[] = [];
  for (let k = 0; k <= 12; k++) {
    const a = Math.PI + (k / 12 - 0.5) * 2.2;
    web.push([Math.cos(a) * 42, Math.sin(a) * 42]);
  }
  for (let k = 0; k <= 6; k++) {
    const a = (k / 6 - 0.5) * 2.2;
    web.push([20 + Math.cos(a) * 20, Math.sin(a) * 20]);
  }
  shaft.transform(onAxis(-46, 0, 0, zToX)).extrude(web, 16, 30);
  return shaft.build();
}

/** Le diaphragme d'une monoplace, à plat autour de x = 0 : la scène place chaque sommet selon son rayon. */
export function diaphragmData(l: RaceClutchLayout): MeshData {
  const { fulcrumR, tipR, fingers } = l.diaphragm!;
  const builder = new MeshBuilder();
  const ring = fulcrumR * 0.84;
  const steps = 5;
  for (let k = 0; k < fingers; k++) {
    const a = (k / fingers) * TAU;
    const left: P2[] = [];
    const right: P2[] = [];
    for (let s = 0; s <= steps; s++) {
      const r = tipR + ((ring - tipR) * s) / steps;
      const half = (TAU / fingers) * (0.34 + (0.08 * s) / steps);
      left.push([Math.cos(a - half) * r, Math.sin(a - half) * r]);
      right.push([Math.cos(a + half) * r, Math.sin(a + half) * r]);
    }
    builder.transform(zToX).extrude([...left, ...right.reverse()], 2, 5);
  }
  builder.transform(null).add(revolve([-1, ring - 0.4, -1, fulcrumR + 1.5, 1, fulcrumR + 1.5, 1, ring - 0.4], 0, TAU, 72));
  return builder.build();
}

/** Le même maillage, retourné le long de x autour de `about` : l'embrayage d'une moto, vu depuis sa boîte. */
export function mirrorX(data: MeshData, about: number): MeshData {
  const positions = Float32Array.from(data.positions);
  const normals = data.normals ? Float32Array.from(data.normals) : undefined;
  for (let k = 0; k < positions.length; k += 3) {
    positions[k] = about - positions[k];
    if (normals) normals[k] = -normals[k];
  }
  const indices = Uint32Array.from(data.indices);
  for (let k = 0; k < indices.length; k += 3) {
    const keep = indices[k + 1];
    indices[k + 1] = indices[k + 2];
    indices[k + 2] = keep;
  }
  return { positions, normals, indices };
}
