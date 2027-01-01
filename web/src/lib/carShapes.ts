/**
 * Les silhouettes des carrosseries, vues de profil : ce que dessinent la voiture animée (`CarStage`) et les cartes des préréglages
 * (`CarGlyph`), avec les mêmes tracés. Leurs dimensions recopient `BodySpec` du C++ (`retro.spec.ts` les compare).
 *
 * Tout est en mètres, l'avant à droite, le sol à 0 et les hauteurs vers le haut. Un tracé est une suite de sommets, chacun avec le rayon de son
 * arrondi (0 : une arête). Les passages de roue ne se dessinent pas : ils suivent le pneu monté, au même jeu partout.
 */
import type { Body } from './config';

/** Un sommet : sa place, et le rayon de son arrondi s'il n'est pas celui du tracé. */
export type Vertex = [x: number, y: number, radius?: number];

/** La jante : ses branches, par une ou par deux, leur largeur au moyeu et au bord (en parts du rayon). */
export interface Rim {
  spokes: number;
  twin?: number;
  hub: number;
  edge: number;
  /** Une jante pleine : l'enjoliveur d'une monoplace. */
  disc?: boolean;
}
/** Silhouette vue de profil. */
export interface Shape {
  length: number;
  height: number;
  rearAxle: number;
  wheelbase: number;
  /** Le dessus, du bas de caisse arrière au bas de caisse avant ; pour un engin ouvert, tout le tour de la caisse. */
  over: Vertex[];
  /** La hauteur du bas de caisse, et le jeu autour du pneu. */
  sill: number;
  gap: number;
  /** Les vitres de côté, une par panneau : les montants sont ce qui reste entre elles. */
  panes: Vertex[][];
  /** Les jours entre les panneaux : portières, capot, pare-chocs. */
  seams: Vertex[][];
  /** Les plis de la tôle, plus discrets. */
  creases: Vertex[][];
  /** Poignées et rétroviseurs, pleins. */
  details: Vertex[][];
  headlight?: Vertex[];
  taillight: Vertex[];
  rim: Rim;
  /** Une moto, une monoplace : ni portière ni vitre, un pilote dont on voit le casque. */
  open?: OpenShape;
}
/** Un membre ou un tube : son axe et son épaisseur. */
export interface Limb {
  path: Vertex[];
  width: number;
}
/** Ce qu'une carrosserie fermée n'a pas. */
export interface OpenShape {
  /** Le point le plus haut, casque compris. */
  top: number;
  /** Un flanc de pneu plus haut que celui d'une voiture : `BodySpec::sidewallM`. */
  sidewall: number;
  /** Le casque : sa place, celle de la tête dans le C++ (`OpenBody::seatXM`, `seatZM`). */
  helmet: [number, number];
  /** Le corps du pilote, qui se voit sur une moto. */
  rider: Limb[];
  /** Les tubes derrière la caisse : arceau, supports d'aileron. */
  struts: Limb[];
  /** Ce qui tient les roues, devant elles : fourche et bras oscillant. */
  arms: Limb[];
  /** Les autres pièces pleines : ailerons, réservoir, selle, garde-boue. */
  panels: Vertex[][];
  /** Les pièces qui passent devant la caisse : réservoir, selle, ponton. */
  front: Vertex[][];
  /** La bulle. */
  screen: Vertex[];
  /** La sortie d'échappement (depuis l'arrière et le sol) : `rearAxleM + outletXM` et `outletHeightM` du C++. */
  exit: [number, number];
  /** Le milieu et le bas du moteur, s'il n'est pas à la place habituelle : `OpenBody::engineXM`. */
  engine?: [number, number];
}

const n = (value: number) => value.toFixed(4);

/** Un tracé dont chaque sommet est arrondi de son rayon, sans dépasser la moitié des côtés qui s'y rejoignent. */
export function smooth(points: readonly Vertex[], radius = 0.04, closed = true): string {
  const count = points.length;
  let path = '';
  for (let i = 0; i < count; i++) {
    const [x, y, own] = points[i];
    const end = !closed && (i === 0 || i === count - 1);
    if (end) {
      path += `${i ? 'L' : 'M'}${n(x)} ${n(y)}`;
      continue;
    }
    const [ax, ay] = points[(i + count - 1) % count];
    const [bx, by] = points[(i + 1) % count];
    const before = Math.hypot(ax - x, ay - y);
    const after = Math.hypot(bx - x, by - y);
    const r = own ?? radius;
    const p = Math.min(r, before / 2) / before;
    const q = Math.min(r, after / 2) / after;
    path += `${i ? 'L' : 'M'}${n(x + (ax - x) * p)} ${n(y + (ay - y) * p)}Q${n(x)} ${n(y)} ${n(x + (bx - x) * q)} ${n(y + (by - y) * q)}`;
  }
  return closed ? `${path}Z` : path;
}

/** Un garde-boue : la bande de `inner` à `outer` autour d'un moyeu, de l'angle `from` à l'angle `to` (degrés, 0 vers l'avant). */
function fender(x: number, y: number, inner: number, outer: number, from: number, to: number): Vertex[] {
  const arc = (radius: number, backwards: boolean) =>
    Array.from({ length: 9 }, (_, i): Vertex => {
      const angle = ((from + ((to - from) * (backwards ? 8 - i : i)) / 8) * Math.PI) / 180;
      return [x + Math.cos(angle) * radius, y + Math.sin(angle) * radius, i % 8 ? 0.1 : 0.01];
    });
  return [...arc(inner, false), ...arc(outer, true)];
}

/** Le contour d'une caisse fermée : le dessus, puis le bas de caisse, ouvert autour de chaque pneu de rayon `tyre`. */
export function outlineOf(shape: Shape, tyre: number): string {
  if (shape.open) return smooth(shape.over, 0.08);
  const { over, sill, gap, rearAxle, wheelbase } = shape;
  const r = tyre + gap;
  const half = Math.sqrt(Math.max(r * r - (tyre - sill) ** 2, 0));
  // Du bas de caisse avant vers l'arrière : le bord, l'arc au-dessus du pneu, puis le bas de caisse jusqu'à l'autre.
  const arch = (axle: number) => `L${n(axle + half)} ${n(sill)}A${n(r)} ${n(r)} 0 ${tyre > sill ? 1 : 0} 1 ${n(axle - half)} ${n(sill)}`;
  return `${smooth(over, 0.08, false)}${arch(rearAxle + wheelbase)}${arch(rearAxle)}Z`;
}

/** Les branches d'une jante de rayon 1, au centre : des trapèzes du moyeu au bord. */
export function spokesOf(rim: Rim): string {
  if (rim.disc) return '';
  let path = '';
  const inner = 0.16;
  const outer = 0.93;
  for (let i = 0; i < rim.spokes; i++) {
    const middle = Math.PI / 2 + (i * 2 * Math.PI) / rim.spokes;
    for (const side of rim.twin ? [-1, 1] : [0]) {
      // Une paire part du même point du moyeu et s'ouvre vers le bord.
      const at = (radius: number, across: number) => {
        const shift = across + side * (rim.twin ?? 0) * ((radius - inner) / (outer - inner));
        return `${n(Math.cos(middle) * radius - Math.sin(middle) * shift)} ${n(Math.sin(middle) * radius + Math.cos(middle) * shift)}`;
      };
      path += `M${at(inner, -rim.hub / 2)}L${at(outer, -rim.edge / 2)}L${at(outer, rim.edge / 2)}L${at(inner, rim.hub / 2)}Z`;
    }
  }
  return path;
}

/** Le rayon de la jante et celui du pneu (m), d'après sa taille en pouces. */
export function wheelRadii(shape: Shape, rimInch: number): { rim: number; tyre: number } {
  const rim = (rimInch * 25.4) / 2000;
  return { rim, tyre: rim + 0.095 - 0.002 * (rimInch - 14) + (shape.open?.sidewall ?? 0) };
}

export const SHAPES: Record<Body, Shape> = {
  // Une petite deux-volumes : capot court et plongeant, pare-brise très couché, hayon presque droit.
  city: {
    length: 3.75, height: 1.5, rearAxle: 0.6, wheelbase: 2.45,
    sill: 0.21, gap: 0.05,
    over: [[0.1, 0.21], [0.02, 0.25, 0.05], [0, 0.55, 0.06], [0.04, 0.76, 0.06], [0.12, 1.08, 0.2], [0.3, 1.41, 0.14], [0.8, 1.5, 0.45], [1.55, 1.51, 0.5], [2.06, 1.41, 0.34], [2.7, 0.975, 0.1], [3.36, 0.86, 0.3], [3.68, 0.66, 0.18], [3.75, 0.42, 0.1], [3.71, 0.23, 0.05], [3.62, 0.21]],
    panes: [
      [[0.42, 0.985, 0.03], [0.55, 1.34, 0.09], [0.82, 1.41, 0.2], [1.42, 1.43, 0.03], [1.42, 0.965, 0.03]],
      [[1.5, 0.965, 0.03], [1.5, 1.43, 0.03], [1.8, 1.405, 0.2], [2.04, 1.31, 0.12], [2.54, 0.955, 0.04]],
    ],
    seams: [[[1.46, 0.94], [1.46, 0.36, 0.08], [2.54, 0.3, 0.1], [2.62, 0.62, 0.2], [2.6, 0.93]], [[2.72, 0.95], [3.1, 0.885, 0.2], [3.52, 0.75]]],
    creases: [[[0.02, 0.78], [1.2, 0.83, 0.5], [3.4, 0.74]]],
    details: [[[1.55, 0.83, 0.015], [1.55, 0.865, 0.015], [1.72, 0.865, 0.015], [1.72, 0.83, 0.015]], [[2.4, 0.95, 0.02], [2.38, 1.06, 0.04], [2.51, 1.06, 0.04], [2.57, 0.955, 0.02]]],
    headlight: [[3.34, 0.9, 0.02], [3.72, 0.76, 0.02], [3.72, 0.6, 0.02], [3.5, 0.62, 0.05], [3.32, 0.74, 0.06]],
    taillight: [[0, 0.74, 0.02], [0.02, 1.06, 0.02], [0.17, 1.04, 0.05], [0.16, 0.76, 0.04]],
    rim: { spokes: 7, hub: 0.24, edge: 0.2 },
  },
  // Une compacte : toit long, hanches marquées, montant arrière épais.
  compact: {
    length: 4.3, height: 1.45, rearAxle: 0.75, wheelbase: 2.62,
    sill: 0.2, gap: 0.05,
    over: [[0.14, 0.2], [0.03, 0.24, 0.05], [0, 0.55, 0.06], [0.05, 0.74, 0.06], [0.12, 1.02, 0.16], [0.26, 1.27, 0.1], [0.22, 1.37, 0.03], [0.9, 1.45, 0.5], [1.7, 1.46, 0.5], [2.3, 1.365, 0.4], [3.0, 0.955, 0.12], [3.82, 0.835, 0.35], [4.22, 0.62, 0.18], [4.3, 0.4, 0.1], [4.26, 0.22, 0.05], [4.14, 0.2]],
    panes: [
      [[0.64, 1.0, 0.03], [0.76, 1.25, 0.08], [1.0, 1.355, 0.14], [1.56, 1.38, 0.03], [1.56, 0.965, 0.03]],
      [[1.64, 0.965, 0.03], [1.64, 1.38, 0.03], [2.0, 1.355, 0.2], [2.3, 1.255, 0.14], [2.8, 0.945, 0.04]],
    ],
    seams: [[[1.6, 0.94], [1.6, 0.34, 0.08], [2.78, 0.29, 0.1], [2.86, 0.62, 0.2], [2.84, 0.925]], [[3.02, 0.93], [3.5, 0.865, 0.2], [3.98, 0.73]]],
    creases: [[[0.02, 0.8], [1.5, 0.83, 0.6], [3.1, 0.775, 0.5], [3.82, 0.7]]],
    details: [[[1.7, 0.83, 0.015], [1.7, 0.865, 0.015], [1.89, 0.865, 0.015], [1.89, 0.83, 0.015]], [[2.64, 0.945, 0.02], [2.62, 1.05, 0.04], [2.77, 1.05, 0.04], [2.83, 0.95, 0.02]]],
    headlight: [[3.76, 0.9, 0.02], [4.26, 0.72, 0.02], [4.26, 0.585, 0.02], [3.98, 0.625, 0.05], [3.76, 0.735, 0.06]],
    taillight: [[0, 0.75, 0.02], [0.02, 0.96, 0.02], [0.4, 0.92, 0.05], [0.34, 0.785, 0.04]],
    rim: { spokes: 5, twin: 0.17, hub: 0.17, edge: 0.13 },
  },
  // Un coupé : long capot, toit fuyant jusqu'à la malle, une seule grande vitre et une petite derrière.
  coupe: {
    length: 4.6, height: 1.3, rearAxle: 0.85, wheelbase: 2.72,
    sill: 0.18, gap: 0.045,
    over: [[0.2, 0.18], [0.05, 0.24, 0.05], [0.01, 0.54, 0.06], [0.03, 0.83, 0.06], [0.09, 0.945, 0.04], [0.5, 0.98, 0.25], [1.25, 1.265, 0.55], [1.85, 1.33, 0.5], [2.35, 1.225, 0.45], [3.0, 0.905, 0.2], [3.95, 0.8, 0.5], [4.46, 0.61, 0.2], [4.6, 0.39, 0.1], [4.55, 0.2, 0.05], [4.42, 0.18]],
    panes: [
      [[0.86, 0.93, 0.03], [1.18, 1.1, 0.12], [1.42, 1.185, 0.1], [1.46, 0.915]],
      [[1.54, 0.91], [1.5, 1.2, 0.05], [1.86, 1.24, 0.24], [2.28, 1.14, 0.18], [2.74, 0.875, 0.05]],
    ],
    seams: [[[1.5, 0.89], [1.44, 0.6, 0.2], [1.5, 0.3, 0.1], [2.76, 0.26, 0.1], [2.84, 0.58, 0.2], [2.82, 0.88]], [[3.0, 0.89], [3.6, 0.82, 0.3], [4.2, 0.7]]],
    creases: [[[0.03, 0.74], [1.1, 0.8, 0.5], [2.9, 0.7, 0.6], [4.0, 0.665]]],
    details: [[[1.6, 0.755, 0.012], [1.6, 0.785, 0.012], [1.8, 0.785, 0.012], [1.8, 0.755, 0.012]], [[2.58, 0.88, 0.03], [2.56, 0.98, 0.04], [2.71, 0.985, 0.04], [2.76, 0.89, 0.02]]],
    headlight: [[3.94, 0.86, 0.02], [4.5, 0.66, 0.02], [4.5, 0.53, 0.02], [4.22, 0.58, 0.05], [3.96, 0.7, 0.05]],
    taillight: [[0, 0.78, 0.02], [0, 0.885, 0.02], [0.4, 0.885, 0.03], [0.36, 0.79, 0.03]],
    rim: { spokes: 10, hub: 0.12, edge: 0.1 },
  },
  // Une supercar à moteur central : cabine avancée, un seul arc du nez à la poupe, prise d'air derrière la portière.
  supercar: {
    length: 4.55, height: 1.15, rearAxle: 0.95, wheelbase: 2.65,
    sill: 0.14, gap: 0.04,
    over: [[0.3, 0.18], [0.1, 0.32, 0.06], [0.03, 0.62, 0.06], [0.0, 0.85, 0.03], [0.14, 0.88, 0.08], [0.72, 0.93, 0.5], [1.5, 1.12, 0.6], [2.1, 1.17, 0.5], [2.62, 1.04, 0.45], [3.2, 0.79, 0.24], [3.66, 0.78, 0.3], [4.2, 0.6, 0.3], [4.47, 0.4, 0.16], [4.55, 0.27, 0.04], [4.5, 0.14, 0.03], [4.4, 0.14]],
    panes: [
      [[1.6, 0.85, 0.03], [1.76, 1.03, 0.12], [2.1, 1.08, 0.24], [2.5, 0.98, 0.2], [2.92, 0.785, 0.04]],
    ],
    seams: [[[1.58, 0.82], [1.68, 0.42, 0.16], [1.86, 0.22, 0.1], [2.84, 0.2, 0.1], [2.98, 0.46, 0.2], [2.98, 0.76]], [[3.12, 0.8], [3.5, 0.76, 0.2], [4.0, 0.64, 0.2], [4.34, 0.47]]],
    creases: [[[1.5, 0.66], [2.2, 0.5, 0.4], [3.0, 0.42]]],
    details: [[[1.24, 0.76, 0.03], [1.5, 0.77, 0.03], [1.6, 0.52, 0.06], [1.47, 0.5, 0.05]], [[2.72, 0.83, 0.02], [2.7, 0.92, 0.03], [2.86, 0.925, 0.03], [2.92, 0.84, 0.02]]],
    headlight: [[4.0, 0.76, 0.02], [4.44, 0.54, 0.02], [4.46, 0.4, 0.02], [4.24, 0.46, 0.04], [4.04, 0.61, 0.04]],
    taillight: [[-0.02, 0.77, 0.01], [-0.02, 0.83, 0.01], [0.32, 0.82, 0.03], [0.3, 0.76, 0.02]],
    rim: { spokes: 5, twin: 0.24, hub: 0.16, edge: 0.09 },
  },
  // Un fourgon : un nez court d'un seul élan avec le pare-brise, puis une boîte.
  van: {
    length: 4.9, height: 1.95, rearAxle: 1.0, wheelbase: 3.2,
    sill: 0.24, gap: 0.06,
    over: [[0.1, 0.24], [0.02, 0.27, 0.05], [0, 0.6, 0.05], [0.03, 1.4, 0.4], [0.07, 1.9, 0.1], [0.4, 1.95, 0.2], [3.1, 1.95, 0.45], [3.42, 1.86, 0.3], [4.12, 1.18, 0.26], [4.66, 0.98, 0.24], [4.86, 0.72, 0.16], [4.9, 0.44, 0.08], [4.85, 0.26, 0.05], [4.76, 0.24]],
    panes: [
      [[2.72, 1.14, 0.03], [2.72, 1.78, 0.04], [3.16, 1.78, 0.14], [3.36, 1.69, 0.1], [3.84, 1.22, 0.04], [3.6, 1.14, 0.08]],
    ],
    seams: [
      [[2.64, 1.86], [2.64, 0.34, 0.08], [3.72, 0.34, 0.1], [3.86, 0.7, 0.2], [3.96, 1.16]],
      [[1.44, 1.86], [1.44, 0.6]],
      [[4.0, 1.22], [4.36, 1.06, 0.2], [4.72, 0.9]],
    ],
    creases: [[[0.06, 1.02], [2.6, 1.02]], [[0.05, 0.56], [0.64, 0.56]], [[1.4, 0.56], [3.7, 0.56]]],
    details: [[[2.76, 0.96, 0.015], [2.76, 1.0, 0.015], [2.96, 1.0, 0.015], [2.96, 0.96, 0.015]], [[2.36, 0.96, 0.015], [2.36, 1.0, 0.015], [2.56, 1.0, 0.015], [2.56, 0.96, 0.015]], [[3.5, 1.12, 0.03], [3.5, 1.38, 0.05], [3.64, 1.38, 0.05], [3.66, 1.12, 0.03]]],
    headlight: [[4.4, 1.14, 0.02], [4.88, 0.96, 0.02], [4.9, 0.7, 0.02], [4.66, 0.72, 0.05], [4.42, 0.88, 0.06]],
    taillight: [[0, 0.86, 0.02], [0, 1.32, 0.02], [0.13, 1.32, 0.02], [0.13, 0.86, 0.02]],
    rim: { spokes: 8, hub: 0.3, edge: 0.34 },
  },
  // Un coupé des années 80 : trois volumes francs, une ceinture droite, des pare-chocs qui dépassent.
  retro: {
    length: 4.25, height: 1.36, rearAxle: 0.95, wheelbase: 2.5,
    sill: 0.22, gap: 0.05,
    over: [[0.16, 0.22], [0.14, 0.34, 0.02], [0.0, 0.36, 0.025], [-0.02, 0.5, 0.025], [0.05, 0.53, 0.015], [0.04, 0.9, 0.05], [0.1, 0.96, 0.03], [0.76, 0.99, 0.04], [1.2, 1.32, 0.12], [1.42, 1.36, 0.16], [2.36, 1.36, 0.16], [2.55, 1.32, 0.12], [2.98, 0.965, 0.05], [4.1, 0.88, 0.05], [4.2, 0.835, 0.03], [4.22, 0.53, 0.015], [4.27, 0.5, 0.025], [4.26, 0.36, 0.025], [4.13, 0.34, 0.02], [4.1, 0.22]],
    panes: [
      [[0.95, 0.995, 0.03], [1.28, 1.265, 0.06], [1.66, 1.285, 0.03], [1.66, 0.985, 0.02]],
      [[1.73, 0.985, 0.02], [1.73, 1.285, 0.03], [2.36, 1.285, 0.08], [2.49, 1.245, 0.05], [2.82, 0.975, 0.03]],
    ],
    seams: [[[1.695, 0.96], [1.695, 0.3, 0.05], [2.86, 0.3, 0.06], [2.92, 0.6, 0.1], [2.9, 0.945]], [[3.02, 0.935], [4.14, 0.845]], [[0.1, 0.925], [0.76, 0.955]]],
    creases: [[[0.0, 0.62], [4.24, 0.62]], [[0.0, 0.85], [2.9, 0.89], [4.24, 0.8]]],
    details: [[[1.78, 0.835, 0.01], [1.78, 0.867, 0.01], [1.97, 0.867, 0.01], [1.97, 0.835, 0.01]], [[2.66, 0.975, 0.01], [2.64, 1.08, 0.025], [2.77, 1.08, 0.025], [2.82, 0.975, 0.01]]],
    headlight: [[4.1, 0.655, 0.01], [4.09, 0.81, 0.01], [4.25, 0.8, 0.01], [4.25, 0.655, 0.01]],
    taillight: [[0, 0.66, 0.01], [0, 0.835, 0.01], [0.24, 0.84, 0.015], [0.24, 0.66, 0.015]],
    rim: { spokes: 15, hub: 0.08, edge: 0.07 },
  },
  // Une berline des années 90 : capot et pare-brise d'un trait, pavillon en arc, lunette couchée sur un coffre court, pare-chocs gris.
  sedan: {
    length: 4.444, height: 1.38, rearAxle: 0.76, wheelbase: 2.74,
    sill: 0.2, gap: 0.045,
    over: [[0.42, 0.26], [0.1, 0.38, 0.05], [0, 0.47, 0.03], [0, 0.625, 0.015], [0.04, 0.64, 0.01], [0.055, 0.93, 0.04], [0.11, 0.962, 0.03], [0.37, 0.995, 0.06], [1.02, 1.3, 0.3], [1.44, 1.365, 0.3], [1.89, 1.38, 0.4], [2.25, 1.36, 0.3], [2.5, 1.325, 0.2], [3.18, 0.925, 0.12], [3.54, 0.878, 0.4], [3.93, 0.812, 0.4], [4.2, 0.742, 0.1], [4.33, 0.69, 0.03], [4.4, 0.61, 0.01], [4.444, 0.595, 0.015], [4.44, 0.45, 0.04], [4.33, 0.31, 0.03], [4.22, 0.26]],
    panes: [
      [[0.98, 0.965, 0.02], [1.42, 1.295, 0.05], [1.845, 1.31, 0.02], [1.875, 0.925, 0.02]],
      [[2.035, 0.915, 0.02], [1.94, 1.31, 0.02], [2.38, 1.295, 0.08], [2.8, 1.05, 0.06], [3.04, 0.87, 0.02]],
    ],
    seams: [[[1.98, 0.885], [2.02, 0.6, 0.1], [2, 0.335, 0.02], [3.02, 0.335, 0.05], [3.11, 0.5, 0.08], [3.1, 0.85]], [[1.4, 1.32], [0.9, 0.98, 0.1], [0.86, 0.8, 0.06], [0.95, 0.63, 0.08], [1.13, 0.47, 0.06], [1.17, 0.335, 0.03], [2, 0.335]], [[3.17, 0.895], [3.9, 0.78, 0.3], [4.24, 0.7]], [[0.03, 0.632], [0.47, 0.632]], [[3.87, 0.602], [4.42, 0.602]]],
    creases: [[[1.07, 0.56], [3.17, 0.56]]],
    details: [[[0.93, 0.76, 0.012], [0.93, 0.8, 0.012], [1.14, 0.8, 0.012], [1.14, 0.76, 0.012]], [[2.065, 0.745, 0.012], [2.065, 0.785, 0.012], [2.28, 0.785, 0.012], [2.28, 0.745, 0.012]], [[2.8, 0.9, 0.02], [2.78, 1.05, 0.03], [2.89, 1.05, 0.03], [2.95, 0.9, 0.02]]],
    headlight: [[4.1, 0.628, 0.01], [4.12, 0.712, 0.01], [4.27, 0.7, 0.01], [4.37, 0.628, 0.01]],
    taillight: [[0.03, 0.724, 0.01], [0.045, 0.86, 0.01], [0.23, 0.86, 0.01], [0.23, 0.724, 0.01]],
    rim: { spokes: 5, hub: 0.3, edge: 0.34 },
  },
  motorcycle: {
    length: 2.07, height: 1.14, rearAxle: 0.32, wheelbase: 1.42,
    sill: 0.16, gap: 0.03,
    over: [[1.2, 0.98, 0.08], [1.42, 1.07, 0.1], [1.62, 1.0, 0.1], [1.83, 0.84, 0.03], [1.72, 0.76, 0.06], [1.5, 0.72, 0.1], [1.44, 0.52, 0.16], [1.36, 0.24, 0.12], [1.18, 0.16, 0.08], [0.74, 0.15, 0.04], [0.72, 0.21, 0.04], [0.96, 0.32, 0.12], [1.1, 0.5, 0.16], [1.12, 0.8, 0.12]],
    panes: [],
    seams: [[[1.44, 0.9], [1.24, 0.74, 0.14], [1.3, 0.4, 0.16], [1.12, 0.24]]],
    creases: [],
    details: [],
    headlight: [[1.6, 0.92, 0.02], [1.78, 0.86, 0.02], [1.8, 0.82, 0.02], [1.62, 0.84, 0.02]],
    taillight: [[0.055, 0.945, 0.01], [0.065, 0.985, 0.01], [0.13, 0.975, 0.01], [0.13, 0.945, 0.01]],
    rim: { spokes: 5, hub: 0.12, edge: 0.09 },
    open: {
      top: 1.42, sidewall: 0.015,
      helmet: [1.1, 1.25],
      rider: [
        { path: [[0.66, 0.96], [0.76, 1.1, 0.1], [0.98, 1.15]], width: 0.21 },
        { path: [[0.99, 1.15], [1.14, 0.98, 0.05], [1.42, 0.97]], width: 0.08 },
        { path: [[0.66, 0.95], [1.02, 0.84, 0.06], [0.76, 0.54]], width: 0.115 },
        { path: [[0.75, 0.5], [0.89, 0.475]], width: 0.065 },
      ],
      struts: [{ path: [[0.3, 0.93], [0.78, 0.6]], width: 0.03 }],
      arms: [
        { path: [[1.6, 0.74], [1.74, 0.32]], width: 0.05 },
        { path: [[0.8, 0.4], [0.32, 0.32]], width: 0.06 },
      ],
      panels: [
        fender(1.74, 0.32, 0.335, 0.36, 35, 150),
        [[0.05, 0.93, 0.02], [0.07, 0.99, 0.03], [0.3, 1.01, 0.1], [0.5, 0.88, 0.08], [0.86, 0.86, 0.04], [0.86, 0.74, 0.05], [0.56, 0.74, 0.1], [0.3, 0.88, 0.1]],
      ],
      front: [
        [[0.8, 0.8, 0.03], [1.2, 0.84, 0.04], [1.16, 0.62, 0.1], [0.96, 0.4, 0.06], [0.88, 0.3, 0.04], [0.74, 0.3, 0.04], [0.68, 0.44, 0.04], [0.76, 0.6, 0.08]],
        [[0.72, 0.425, 0.008], [0.72, 0.443, 0.008], [0.92, 0.443, 0.008], [0.92, 0.425, 0.008]],
        [[0.8, 0.86, 0.05], [0.88, 0.99, 0.08], [1.06, 1.06, 0.1], [1.24, 1.02, 0.08], [1.28, 0.9, 0.06], [1.1, 0.77, 0.1], [0.86, 0.75, 0.05]],
      ],
      screen: [[1.38, 1.06, 0.02], [1.47, 1.2, 0.04], [1.56, 1.18, 0.04], [1.7, 0.95, 0.03]],
      exit: [0.26, 0.42],
      engine: [1.2, 0.36],
    },
  },
  formula: {
    length: 5.5, height: 0.95, rearAxle: 0.95, wheelbase: 3.6,
    sill: 0.05, gap: 0.03,
    over: [[0.4, 0.28, 0.05], [0.52, 0.4, 0.1], [1.3, 0.56, 0.4], [1.95, 0.84, 0.3], [2.3, 0.97, 0.08], [2.5, 0.96, 0.04], [2.62, 0.72, 0.08], [2.84, 0.62, 0.08], [3.3, 0.61, 0.1], [4.3, 0.48, 0.6], [5.1, 0.28, 0.2], [5.36, 0.19, 0.03], [5.28, 0.14, 0.03], [4.6, 0.2, 0.4], [3.9, 0.12, 0.2], [3.7, 0.05, 0.05], [0.7, 0.05, 0.05], [0.5, 0.14, 0.08]],
    panes: [],
    creases: [],
    seams: [[[1.42, 0.2, 0.05], [2.0, 0.46, 0.3], [3.0, 0.5, 0.08], [3.2, 0.38, 0.08], [3.06, 0.12, 0.06]]],
    details: [],
    taillight: [[0.3, 0.27, 0.01], [0.3, 0.38, 0.01], [0.35, 0.38, 0.01], [0.35, 0.27, 0.01]],
    rim: { spokes: 0, hub: 0, edge: 0, disc: true },
    open: {
      top: 1.05, sidewall: 0.045,
      helmet: [3.0, 0.82],
      rider: [],
      struts: [
        { path: [[2.56, 0.84], [2.72, 0.97, 0.1], [3.1, 0.95, 0.12], [3.4, 0.62]], width: 0.05 },
        { path: [[0.24, 0.7], [0.36, 0.5, 0.05], [0.5, 0.34]], width: 0.04 },
      ],
      arms: [],
      exit: [0.55, 0.5],
      panels: [
        [[0.06, 0.58, 0.05], [0, 0.94, 0.03], [0.46, 0.95, 0.05], [0.5, 0.8, 0.08], [0.36, 0.58, 0.06]],
        [[4.94, 0.06, 0.02], [4.98, 0.24, 0.03], [5.36, 0.19, 0.03], [5.5, 0.1, 0.02], [5.5, 0.06, 0.01]],
      ],
      front: [],
      screen: [[3.22, 0.6, 0.01], [3.2, 0.67, 0.02], [3.3, 0.66, 0.02], [3.42, 0.59, 0.01]],
    },
  },
  // Un scooter : un tablier devant, un plancher, le moteur sous la selle avec la roue arrière. Le pilote est assis droit.
  scooter: {
    length: 1.64, height: 1.03, rearAxle: 0.27, wheelbase: 1.16,
    sill: 0.2, gap: 0.03,
    over: [[0.08, 0.56, 0.04], [0.09, 0.68, 0.04], [0.76, 0.68, 0.05], [0.76, 0.42, 0.08], [0.84, 0.3, 0.05], [1.06, 0.3, 0.06], [1.17, 0.46, 0.1], [1.2, 0.72, 0.1], [1.19, 0.94, 0.04], [1.28, 1.04, 0.04], [1.4, 0.92, 0.06], [1.42, 0.78, 0.08], [1.38, 0.62, 0.08], [1.26, 0.3, 0.1], [1.12, 0.2, 0.06], [0.8, 0.2, 0.06], [0.68, 0.36, 0.1], [0.42, 0.46, 0.1], [0.2, 0.48, 0.05]],
    panes: [],
    seams: [[[0.12, 0.6], [0.72, 0.6]], [[1.27, 0.94], [1.3, 0.66, 0.1], [1.18, 0.32]]],
    creases: [],
    details: [],
    headlight: [[1.34, 0.95, 0.02], [1.4, 0.88, 0.02], [1.41, 0.8, 0.02], [1.34, 0.84, 0.02]],
    taillight: [[0.085, 0.6, 0.01], [0.09, 0.67, 0.01], [0.16, 0.67, 0.01], [0.16, 0.6, 0.01]],
    rim: { spokes: 5, hub: 0.26, edge: 0.22 },
    open: {
      top: 1.6, sidewall: -0.031,
      helmet: [0.6, 1.45],
      rider: [
        { path: [[0.47, 0.84], [0.52, 1.04, 0.1], [0.57, 1.21]], width: 0.2 },
        { path: [[0.58, 1.2], [0.8, 0.98, 0.05], [1.17, 1.0]], width: 0.08 },
        { path: [[0.48, 0.8], [0.92, 0.75, 0.05], [0.94, 0.37]], width: 0.115 },
        { path: [[0.94, 0.345], [1.06, 0.345]], width: 0.075 },
      ],
      struts: [],
      arms: [
        { path: [[1.33, 0.6], [1.43, 0.2]], width: 0.045 },
        { path: [[0.6, 0.27], [0.27, 0.2]], width: 0.085 },
      ],
      panels: [fender(1.43, 0.22, 0.238, 0.262, 20, 145)],
      front: [[[0.14, 0.68, 0.02], [0.16, 0.745, 0.03], [0.4, 0.76, 0.06], [0.76, 0.74, 0.03], [0.77, 0.68, 0.02]]],
      screen: [[1.24, 1.0, 0.01], [1.27, 1.1, 0.02], [1.31, 1.1, 0.02], [1.38, 0.96, 0.01]],
      exit: [0.07, 0.3],
      engine: [0.68, 0.2],
    },
  },
};
