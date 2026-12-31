/**
 * Les noms des pièces d'une moto et d'une monoplace, et où les accrocher : en 3D, sur la coupe de face, et le long du
 * vilebrequin. Du calcul seul : les textes viennent de la vue.
 */
import type { EngineLayout } from './engineLayout';
import type { P3R, RaceGeometry } from './raceLayout';

/** Où accrocher le nom de chaque pièce propre à une moto ou à une monoplace, en repère du moteur. */
export function raceLabels(race: RaceGeometry, layout: EngineLayout): { key: string; at: P3R }[] {
  const out: { key: string; at: P3R }[] = [];
  const mid = (item: { z0: number; z1: number }) => (item.z0 + item.z1) / 2;
  const { bore } = layout;
  out.push({ key: 'engine.part.raceClutch', at: [race.clutch.x, race.clutch.y + race.clutch.radius * 0.8, race.clutch.z1] });
  if (race.primary) out.push({ key: 'engine.part.primary', at: [race.primary[1].x * 0.42, race.primary[1].y * 0.42, race.primary[0].z] });
  if (race.gearbox) {
    out.push({ key: 'engine.part.gearbox', at: [race.gearbox.output[0], race.gearbox.output[1], race.gearbox.pairs[race.gearbox.pairs.length >> 1].z] });
    out.push({ key: 'engine.part.sprocket', at: [race.gearbox.output[0], race.gearbox.output[1] - race.gearbox.sprocket.radius, race.gearbox.sprocket.z] });
  }
  if (race.alternator) out.push({ key: 'engine.part.alternator', at: [0, race.alternator.radius, mid(race.alternator)] });
  if (race.starter) out.push({ key: 'engine.part.starter', at: [race.starter.x, race.starter.y + race.starter.radius, mid(race.starter)] });
  if (race.timing.length > 0) {
    const gear = race.timing[0][Math.min(2, race.timing[0].length - 1)];
    out.push({ key: 'engine.part.gearTrain', at: [gear.x, gear.y, gear.z + gear.width / 2] });
  }
  const floor = race.sump.outline.reduce((low, p) => (p[1] < low[1] ? p : low), race.sump.outline[0]);
  out.push({ key: race.sump.dry ? 'engine.part.drySump' : 'engine.part.pan', at: [floor[0], floor[1], mid(race.sump)] });
  if (race.pumps.length > 0) out.push({ key: 'engine.part.scavenge', at: [race.pumps[1].x, race.pumps[1].y, race.pumps[1].z1] });
  const trumpet = race.trumpets[0];
  out.push({ key: layout.carb ? 'engine.part.carburetor' : 'engine.part.throttle', at: [trumpet.throttle[0], trumpet.throttle[1], trumpet.z] });
  if (race.trumpets.length > 1) out.push({ key: 'engine.part.stacks', at: [trumpet.mouth[0], trumpet.mouth[1], trumpet.z] });
  if (race.airbox) out.push({ key: race.airbox.pressurised ? 'engine.part.plenum' : 'engine.part.airbox', at: [(race.airbox.outline[3][0] + race.airbox.outline[4][0]) / 2, (race.airbox.outline[3][1] + race.airbox.outline[4][1]) / 2, mid(race.airbox)] });
  const header = race.headers[race.headers.length - 1];
  const pipe = header.primaries[0];
  out.push({ key: 'engine.part.exhaust', at: pipe[Math.floor(pipe.length * 0.4)] });
  const turbo = race.turbos[0];
  if (turbo) {
    out.push({ key: 'engine.part.turbine', at: [turbo.x, turbo.y + turbo.turbineHousing, turbo.turbineZ] });
    out.push({ key: 'engine.part.compressor', at: [turbo.x, turbo.y + turbo.compressorHousing, turbo.compressorZ] });
    if (turbo.motor) out.push({ key: 'engine.part.turboMotor', at: [turbo.x, turbo.y + turbo.motor.radius, turbo.motor.z] });
    else out.push({ key: 'engine.part.shaft', at: [turbo.x, turbo.y, (turbo.turbineZ + turbo.compressorZ) / 2] });
    out.push({ key: 'engine.part.wastegate', at: turbo.wastegate[2] });
  }
  if (race.turbos.length > 1) out.push({ key: 'engine.part.turbine2', at: [race.turbos[1].x, race.turbos[1].y + race.turbos[1].turbineHousing, race.turbos[1].turbineZ] });
  if (race.cooler) out.push({ key: 'engine.part.intercooler', at: [race.cooler.x, race.cooler.y, race.cooler.z + race.cooler.hz] });
  if (race.charger) {
    out.push({ key: 'engine.part.compressor', at: [race.charger.x, race.charger.y + race.charger.housing, race.charger.z] });
    const idler = race.charger.drive[1];
    out.push({ key: 'engine.part.chargerDrive', at: [idler.x, idler.y, idler.z + bore * 0.08] });
  }
  if (layout.valve.finger) {
    const first = layout.byBank[0][0];
    const beta = layout.banks === 1 ? 0 : -layout.halfDeg;
    const x = first.intakeSide * (layout.valve.x + Math.sin(layout.valve.tiltDeg * (Math.PI / 180)) * layout.valve.stem);
    const y = layout.deck + layout.valve.seatRise + layout.valve.stem;
    const c = Math.cos(beta * (Math.PI / 180));
    const s = Math.sin(beta * (Math.PI / 180));
    out.push({ key: layout.valve.pneumatic ? 'engine.part.airSpring' : 'engine.part.finger', at: [x * c + y * s, y * c - x * s, first.z + layout.valve.zOffset] });
  }
  return out;
}

/** L'entraxe du vilebrequin et de l'embrayage d'une moto : ce qui les sépare sur la coupe développée. 0 sur une monoplace. */
export function inputDrop(race: RaceGeometry): number {
  return race.primary ? race.primary[0].radius + race.primary[1].radius : 0;
}

/** Où la coupe de côté montre l'arbre du turbo d'une monoplace : au-dessus des culasses, alors qu'il est couché entre elles. */
export function turboShelf(race: RaceGeometry, layout: EngineLayout): number {
  const turbo = race.turbos[0];
  return layout.valve.coverTop + layout.bore * 0.34 + Math.max(turbo.turbineHousing, turbo.compressorHousing) + 8;
}

/** Ce que la coupe le long du vilebrequin nomme déjà, et qu'on ne répète pas sur celle de face. */
const NAMED_ALONGSIDE = new Set(['engine.part.primary', 'engine.part.gearbox', 'engine.part.alternator', 'engine.part.gearTrain', 'engine.part.turboMotor', 'engine.part.shaft', 'engine.part.turbine', 'engine.part.chargerDrive']);

/** Les noms à poser sur la coupe de face, dans le repère de la machine : le moteur penché, comme il est dessiné. */
export function raceFrontLabels(race: RaceGeometry, layout: EngineLayout): { key: string; at: [number, number] }[] {
  const lean = race.leanDeg * (Math.PI / 180);
  const c = Math.cos(lean);
  const s = Math.sin(lean);
  const turn = (x: number, y: number): [number, number] => [x * c + y * s, y * c - x * s];
  return raceLabels(race, layout)
    .filter((item) => !NAMED_ALONGSIDE.has(item.key) && !(item.key === 'engine.part.raceClutch' && !race.gearbox))
    .map((item) => {
      if (item.key !== 'engine.part.pan') return { key: item.key, at: turn(item.at[0], item.at[1]) };
      // Le collecteur passe sous le carter d'huile d'une moto, et son nom au point le plus bas tomberait sur le tube.
      const points = race.sump.outline.map(([x, y]) => turn(x, y));
      const [xs, ys] = [points.map((p) => p[0]), points.map((p) => p[1])];
      return { key: item.key, at: [Math.min(...xs) * 0.36 + Math.max(...xs) * 0.64, (Math.min(...ys) + Math.max(...ys)) / 2] };
    });
}

/** Les noms à poser sur la coupe le long du vilebrequin : la place le long de l'arbre, et la hauteur sur la coupe. */
export function raceSideLabels(race: RaceGeometry, layout: EngineLayout): { key: string; at: [number, number] }[] {
  const { deck, valve } = layout;
  const mid = (race.block.z0 + race.block.z1) / 2;
  const out: { key: string; at: [number, number] }[] = [
    { key: 'engine.part.crank', at: [mid, 0] },
    { key: 'engine.part.block', at: [mid, deck - layout.stroke * 0.4] },
  ];
  if (!layout.twoStroke) out.push({ key: 'engine.part.cam', at: [mid, valve.camY] });
  if (race.gearbox && race.primary) {
    const drop = inputDrop(race);
    out.push({ key: 'engine.part.primary', at: [race.primary[0].z, -race.primary[0].radius] });
    out.push({ key: 'engine.part.raceClutch', at: [(race.clutch.z0 + race.clutch.z1) / 2 - 20, -drop - race.clutch.radius - 16] });
    out.push({ key: 'engine.part.gearbox', at: [race.gearbox.pairs[race.gearbox.pairs.length >> 1].z, -drop - race.gearbox.centre * 0.5] });
    out.push({ key: 'engine.part.sprocket', at: [race.gearbox.sprocket.z + 34, -drop - race.gearbox.centre - race.gearbox.sprocket.radius - 4] });
  } else {
    out.push({ key: 'engine.part.raceClutch', at: [(race.clutch.z0 + race.clutch.z1) / 2, race.clutch.radius + 14] });
    if (race.sump.dry) out.push({ key: 'engine.part.drySump', at: [mid, -race.crankHeight + 14] });
  }
  if (race.alternator) out.push({ key: 'engine.part.alternator', at: [race.alternator.z0 + 24, race.alternator.radius + 18] });
  if (race.timing.length > 0) out.push({ key: 'engine.part.gearTrain', at: [race.timing[0][0].z - 20, valve.coverTop + 10] });
  else if (!layout.twoStroke) out.push({ key: 'engine.part.chain', at: [layout.sprocket.z[0], deck * 0.72] });
  if (race.family === 'formula' && race.turbos.length > 0) {
    const turbo = race.turbos[0];
    const y = turboShelf(race, layout);
    out.push({ key: 'engine.part.turbine', at: [turbo.turbineZ, y + turbo.turbineHousing * 0.72] }, { key: 'engine.part.compressor', at: [turbo.compressorZ - 14, y + turbo.compressorHousing * 0.72] });
    out.push(turbo.motor ? { key: 'engine.part.turboMotor', at: [turbo.motor.z, y + turbo.motor.radius + 12] } : { key: 'engine.part.shaft', at: [(turbo.turbineZ + turbo.compressorZ) / 2, y + 16] });
  }
  if (race.charger) out.push({ key: 'engine.part.chargerDrive', at: [race.charger.drive[0].z - 30, race.charger.drive[0].radius + 10] });
  return out;
}

/** Écarte en hauteur les noms qui se couvriraient : `perLetter` et `tall`, ce que prend un nom, dans l'unité des places. */
export function spreadLabels<L extends { text: string; x: number; y: number }>(list: L[], perLetter: number, tall: number): L[] {
  const placed: L[] = [];
  for (const item of [...list].sort((a, b) => b.y - a.y)) {
    for (let guard = 0; guard < 12; guard++) {
      const hit = placed.find((other) => Math.abs(other.x - item.x) < ((other.text.length + item.text.length) * perLetter) / 2 && Math.abs(other.y - item.y) < tall);
      if (!hit) break;
      item.y = hit.y - tall;
    }
    placed.push(item);
  }
  return placed;
}
