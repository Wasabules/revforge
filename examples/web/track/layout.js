// La piste d'essai : une seule définition, pour la physique (le sol du châssis de référence, Terrain) et pour le dessin (scene.js).
// Repère de la physique : x vers l'est (l'avant au départ), y vers le nord (la gauche), z vers le haut, en mètres.
// Chaque revêtement est un `Ground` de Revforge : la physique en tire l'adhérence, la résistance et le relief (vibreur, bandes), le son
// ses crissements, ses chocs, son gravier et son herbe. Le dessin ne fait que les montrer.

/** Le plateau d'enrobé ; au-delà, de l'herbe, pour la physique comme pour le dessin. */
export const PAD = { x0: -150, x1: 270, y0: -95, y1: 130 };

/** Le cercle du skidpad : 91,44 m de diamètre (300 pieds), donc 45,72 m de rayon, comme chez Car and Driver. */
export const SKIDPAD = { cx: 50, cy: 78, radius: 45.72, lane: 3.0, cones: 36 };

/** Le slalom : dix plots tous les 18 m, sur l'axe de la voie. */
export const SLALOM = { y: 0, x0: 0, pitch: 18, cones: 10, gate: -30, width: 8 };

/** La zone de freinage : une voie d'élan, une ligne de freinage, des repères tous les 10 m. */
export const BRAKING = { y: -28, x0: -140, line: 70, marks: 8, x1: 200, width: 8 };

/** La voie des revêtements : un vibreur, du gravier, de l'herbe, des bandes rugueuses, la bosse, et un bac à graviers au bout. */
export const SURFACES = {
  y: -62, width: 9, x0: -140, x1: 230,
  sections: [
    { id: 'kerb', ground: 'kerb', x0: -60, x1: -35 },
    { id: 'gravel', ground: 'gravel', x0: -10, x1: 30 },
    { id: 'grass', ground: 'grass', x0: 55, x1: 95 },
    { id: 'rumble', ground: 'rumbleStrip', x0: 120, x1: 140 },
  ],
  trap: { ground: 'gravelTrap', x0: 205, x1: 245 },
};

/** La bosse, pour le talonnement : 9 cm de haut sur 1,2 m, en travers de la voie des revêtements, sur une carte de hauteurs. */
export const BUMP = { x: 170, height: 0.09, halfLength: 0.6, cell: 0.1 };

/** La carte de hauteurs : seulement autour de la bosse ; hors d'elle, le sol est à z = 0. */
export function heightMap() {
  const halfWidth = SURFACES.width / 2;
  const originX = BUMP.x - 1.5;
  const originY = SURFACES.y - halfWidth - 1;
  const nx = Math.round(3 / BUMP.cell) + 1;
  const ny = Math.round((SURFACES.width + 2) / BUMP.cell) + 1;
  const heights = new Float64Array(nx * ny);
  for (let iy = 0; iy < ny; iy++) {
    const y = originY + iy * BUMP.cell;
    // En travers : pleine hauteur sur la voie, puis elle s'abaisse sur 50 cm de chaque côté.
    const edge = Math.min(Math.max((halfWidth + 0.5 - Math.abs(y - SURFACES.y)) / 0.5, 0), 1);
    const across = edge * edge * (3 - 2 * edge);
    for (let ix = 0; ix < nx; ix++) {
      const u = (originX + ix * BUMP.cell - BUMP.x) / BUMP.halfLength;
      const w = 1 - u * u;
      heights[iy * nx + ix] = Math.abs(u) < 1 ? BUMP.height * w * w * across : 0;
    }
  }
  return { nx, ny, cellM: BUMP.cell, originX, originY, heights };
}

/**
 * Les bandes de revêtements, dans l'ordre où elles se posent (la dernière l'emporte) : le plateau d'enrobé sur l'herbe, puis le reste.
 * `ground` : le nom d'un `GROUND` du paquet.
 */
export function patches() {
  const half = SURFACES.width / 2;
  const list = [{ ground: 'asphalt', x0: PAD.x0, x1: PAD.x1, y0: PAD.y0, y1: PAD.y1 }];
  for (const s of SURFACES.sections) list.push({ ground: s.ground, x0: s.x0, x1: s.x1, y0: SURFACES.y - half, y1: SURFACES.y + half });
  const trap = SURFACES.trap;
  list.push({ ground: trap.ground, x0: trap.x0, x1: trap.x1, y0: SURFACES.y - half - 6, y1: SURFACES.y + half + 6 });
  return list;
}

/** Les plots : où ils sont (x, y), pour le dessin seulement ; la physique ne les heurte pas. */
export function cones() {
  const list = [];
  for (let k = 0; k < SKIDPAD.cones; k++) {
    const a = (2 * Math.PI * k) / SKIDPAD.cones;
    for (const r of [SKIDPAD.radius - SKIDPAD.lane / 2, SKIDPAD.radius + SKIDPAD.lane / 2]) list.push({ x: SKIDPAD.cx + r * Math.cos(a), y: SKIDPAD.cy + r * Math.sin(a) });
  }
  for (let k = 0; k < SLALOM.cones; k++) list.push({ x: SLALOM.x0 + k * SLALOM.pitch, y: SLALOM.y });
  for (const side of [-1, 1]) list.push({ x: SLALOM.gate, y: SLALOM.y + side * SLALOM.width / 2 });
  for (const side of [-1, 1]) list.push({ x: BRAKING.line, y: BRAKING.y + side * (BRAKING.width / 2 + 0.6) });
  return list;
}

/**
 * Les départs : chacun un point (x, y) et un cap (rad, depuis +x vers +y). `start` est celui de la remise en place. Le skidpad se prend
 * sur sa voie, à gauche (sens trigonométrique).
 */
export const SPAWNS = {
  start: { x: -120, y: SLALOM.y, heading: 0 },
  slalom: { x: -80, y: SLALOM.y, heading: 0 },
  skidpad: { x: SKIDPAD.cx, y: SKIDPAD.cy - SKIDPAD.radius, heading: 0 },
  braking: { x: BRAKING.x0 + 5, y: BRAKING.y, heading: 0 },
  surfaces: { x: SURFACES.x0 + 5, y: SURFACES.y, heading: 0 },
};

/** Les caméras du bord de la piste (x, y, hauteur), à quelques mètres des voies : on y entend passer la voiture. */
export const TRACKSIDE = [
  { x: -96, y: SLALOM.y - 10, z: 1.6 },
  { x: 81, y: SLALOM.y - 9, z: 1.6 },
  { x: BRAKING.line + 8, y: BRAKING.y - 9, z: 1.6 },
  { x: SKIDPAD.cx, y: SKIDPAD.cy - SKIDPAD.radius - 10, z: 1.8 },
  { x: -47, y: SURFACES.y - 9, z: 1.6 },
  { x: 75, y: SURFACES.y - 9, z: 1.6 },
  { x: BUMP.x, y: SURFACES.y - 9, z: 1.6 },
];

/** Les panneaux des zones : leur texte (clé du dictionnaire), leur place et leur cap. */
export const SIGNS = [
  { key: 'zone.skidpad', x: SKIDPAD.cx - SKIDPAD.radius - 8, y: SKIDPAD.cy, heading: 0 },
  { key: 'zone.slalom', x: SLALOM.gate - 6, y: SLALOM.y + SLALOM.width / 2 + 3, heading: 0 },
  { key: 'zone.braking', x: BRAKING.line - 2, y: BRAKING.y + BRAKING.width / 2 + 3, heading: 0 },
  { key: 'zone.kerb', x: -62, y: SURFACES.y + SURFACES.width / 2 + 3, heading: 0 },
  { key: 'zone.gravel', x: -12, y: SURFACES.y + SURFACES.width / 2 + 3, heading: 0 },
  { key: 'zone.grass', x: 53, y: SURFACES.y + SURFACES.width / 2 + 3, heading: 0 },
  { key: 'zone.rumble', x: 118, y: SURFACES.y + SURFACES.width / 2 + 3, heading: 0 },
  { key: 'zone.bump', x: BUMP.x - 4, y: SURFACES.y + SURFACES.width / 2 + 3, heading: 0 },
  { key: 'zone.trap', x: SURFACES.trap.x0 - 2, y: SURFACES.y + SURFACES.width / 2 + 8, heading: 0 },
];
