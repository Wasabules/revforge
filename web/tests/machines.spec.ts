import { readFileSync } from 'node:fs';
import { expect, test } from '@playwright/test';
import type { EngineConfig } from '../src/lib/config';
import type { BoxGear, BoxSpec } from '../src/lib/engine';
import { engineLayout } from '../src/lib/engineLayout';
import { buildParts } from '../src/lib/gearboxGeometry';
import { buildGearbox, drumIndex, GearboxMotion, meshError, newFrame, type GearboxLayout } from '../src/lib/gearboxModel';
import { cassetteCentreMm, chainTeeth, formulaFinalTeeth, pairTeeth, PRIMARY_RATIO, sizingTorqueNm } from '../src/lib/machine';
import { raceBox } from '../src/lib/raceBox';

/** `config.ts` importe les préréglages : node ne le charge pas. On relit donc son objet par défaut, qui n'est fait que de valeurs. */
const DEFAULTS = (() => {
  const source = readFileSync(new URL('../src/lib/config.ts', import.meta.url), 'utf8');
  const literal = /const DEFAULTS: EngineConfig = (\{[\s\S]*?\n\});/.exec(source)![1];
  return new Function(`return ${literal}`)() as EngineConfig;
})();

/** Les cinq machines du site, telles que les donnent les préréglages. */
const PRESETS = JSON.parse(readFileSync(new URL('../../presets/presets.json', import.meta.url), 'utf8')) as Record<string, unknown>[] | { presets: Record<string, unknown>[] };
const LIST = (Array.isArray(PRESETS) ? PRESETS : PRESETS.presets) as { id: string }[];
const preset = (id: string): EngineConfig => {
  const found = LIST.find((p) => p.id === id);
  if (!found) throw new Error(`préréglage absent : ${id}`);
  return { ...DEFAULTS, ...found } as unknown as EngineConfig;
};
const BIKES = ['bike_four', 'bike_crossplane', 'bike_supercharged'];
const FORMULAS = ['formula_v6', 'formula_v10'];

/** Une boîte comme le C++ la dimensionne pour elles : trois arbres, un pont conique. */
function cppBox(ratios: number[], finalRatio: number, center: number, kind = 2): BoxSpec {
  const gears = ratios.map((ratio, i): BoxGear => {
    const driver = Math.max(12, Math.round(47 / (1 + ratio / 1.45)));
    return { gear: i + 1, driver, driven: Math.round((driver * ratio) / 1.45), ratio, overall: ratio * finalRatio, contact: 1.5, topKmh: 100, meshHz: 100, direct: false };
  });
  return {
    kind, gears, finalDrive: finalRatio, finalPinion: 9, finalRing: Math.round(9 * finalRatio), inputDriver: 20, inputDriven: 29, reverseOverall: 12, limit: 300, moduleMm: center / 28, helix: 28, center,
    inertia: 0.01, efficiency: 0.95, threeShafts: true, hypoid: true, faceMm: center * 0.27, dogTeeth: 6, coneRadiusMm: center * 0.45, reverseTeeth: [13, 22, 31],
  };
}
const BIKE_BOX = cppBox([2.6, 2.05, 1.72, 1.5, 1.36, 1.25], 4.37, 60.7);
const FORMULA_BOX = cppBox([3.0, 2.4, 2.0, 1.72, 1.5, 1.33, 1.2], 6.6, 88);

const primaryCentre = (config: EngineConfig): number => {
  const primary = engineLayout(config).race?.primary;
  return primary ? Math.round((primary[0].radius + primary[1].radius) * 10) / 10 : 0;
};
function boxOf(id: string): { layout: GearboxLayout; spec: BoxSpec; race: NonNullable<ReturnType<typeof raceBox>> } {
  const config = preset(id);
  const spec = id.startsWith('bike') ? BIKE_BOX : FORMULA_BOX;
  const race = raceBox(spec, config, primaryCentre(config))!;
  return { layout: buildGearbox(spec, { flywheel: 'single', drive: 'rear', starterRing: 0, race }), spec, race };
}

test.describe('la boîte d\'une moto et d\'une monoplace', () => {
  test('deux arbres, les rapports de la simulation aux dents près, et des paires au même entraxe', () => {
    for (const id of [...BIKES, ...FORMULAS]) {
      const { layout, spec, race } = boxOf(id);
      expect(layout.shafts.some((s) => s.role === 'lay'), `${id} : pas d'arbre intermédiaire`).toBe(false);
      expect(layout.pairs).toHaveLength(spec.gears.length);
      for (const pair of layout.pairs) {
        const wanted = (spec.gears[pair.gear - 1].driven / spec.gears[pair.gear - 1].driver) * (29 / 20);
        expect(Math.abs(pair.drawnRatio / wanted - 1), `${id}, rapport ${pair.gear}`).toBeLessThan(0.035);
        const a = layout.wheels[pair.driver];
        const b = layout.wheels[pair.driven];
        expect(a.radius + b.radius).toBeCloseTo(race.box.center, 6);
        expect(a.moduleT).toBeCloseTo(b.moduleT, 6);
      }
    }
  });

  test('une moto : vilebrequin, roue primaire sur la cloche, barillet sans marche arrière, pignon de chaîne au bout de la sortie', () => {
    for (const id of BIKES) {
      const { layout, race } = boxOf(id);
      const drive = layout.race!;
      expect(layout.final).toBeNull();
      expect(layout.reverse).toBeNull();
      // L'entraxe des deux roues est la distance entre leurs axes, et il est celui de la vue du moteur.
      const small = layout.wheels[drive.primary!.pinion];
      const large = layout.wheels[drive.primary!.wheel];
      expect(Math.hypot(small.y - large.y, small.z - large.z)).toBeCloseTo(small.radius + large.radius, 6);
      expect(small.radius + large.radius).toBeCloseTo(primaryCentre(preset(id)), 1);
      expect(large.teeth / small.teeth).toBeCloseTo(PRIMARY_RATIO, 9);
      // Le point mort est entre la première et la deuxième.
      expect(layout.drum!.positions.slice(0, 3)).toEqual([1, 0, 2]);
      expect(drumIndex(layout.drum!, 0)).toBe(1);
      expect(layout.drum!.positions[drumIndex(layout.drum!, 6)]).toBe(6);
      // Le pignon est du côté opposé à l'embrayage, sur l'arbre de sortie.
      expect(drive.sprocket!.x).toBeGreaterThan(layout.bounds.x1);
      expect(layout.clutchX).toBeLessThan(layout.bounds.x0);
      expect(drive.sprocket!.teeth).toBeGreaterThanOrEqual(15);
      expect(drive.sprocket!.teeth).toBeLessThanOrEqual(18);
      // Primaire et chaîne refont le pont de la simulation.
      expect(Math.abs((PRIMARY_RATIO * race.chain!.rear) / race.chain!.front / BIKE_BOX.finalDrive - 1)).toBeLessThan(0.03);
    }
  });

  test('une monoplace : couple conique puis couple droit jusqu\'au différentiel, sans volant ni couronne de démarreur', () => {
    for (const id of FORMULAS) {
      const { layout, race } = boxOf(id);
      const final = layout.final!;
      expect(final.kind).toBe('bevel');
      expect(layout.race!.primary).toBeNull();
      expect(layout.race!.sprocket).toBeNull();
      expect(layout.flywheelGeom.ringTeeth).toBe(0);
      const total = (layout.wheels[final.ring].teeth / layout.wheels[final.pinion].teeth) * (race.cross!.driven / race.cross!.driver);
      expect(Math.abs(total / FORMULA_BOX.finalDrive - 1)).toBeLessThan(0.05);
      const cross = final.cross!;
      expect(Math.hypot(cross.x - final.x, cross.y - final.y)).toBeCloseTo(layout.wheels[cross.pinion].radius + layout.wheels[cross.wheel].radius, 6);
      // L'embrayage tient dans moins de 12 cm.
      expect(2 * layout.flywheelGeom.radius).toBeLessThan(125);
    }
  });

  test('toutes les dents restent en prise en tournant, primaire et pont compris', () => {
    for (const id of [...BIKES, ...FORMULAS]) {
      const { layout } = boxOf(id);
      const kin = new GearboxMotion(layout);
      const frame = newFrame();
      frame.meshed = true;
      frame.gear = 3;
      const ratio = layout.pairs.find((p) => p.gear === 3)!.drawnRatio;
      for (let i = 1; i < 60; i++) {
        frame.inputTotal = -i * 0.41;
        frame.outputTotal = frame.inputTotal / ratio;
        frame.flywheelTotal = -i * 0.43;
        frame.inputRpm = frame.rpm = 5000;
        frame.outputRpm = 5000 / ratio;
        kin.update(frame, 1 / 60);
        // Le pignon intermédiaire de marche arrière, hors de prise, attend à côté.
        for (const mesh of layout.meshes) if (!layout.wheels[mesh.a].role.startsWith('reverse') && !layout.wheels[mesh.b].role.startsWith('reverse')) expect(Math.abs(meshError(layout, mesh, kin.angles)), `${id}, ${layout.wheels[mesh.a].role}`).toBeLessThan(0.02);
      }
      if (layout.race!.primary) {
        const primary = layout.race!.primary;
        expect(kin.angles[primary.crankBody] / kin.angles[layout.flywheelBody]).toBeCloseTo(-PRIMARY_RATIO, 6);
      }
    }
  });

  test('aucun sommet perdu dans les pièces, et l\'embrayage dessiné à ses vraies cotes', () => {
    for (const id of [...BIKES, ...FORMULAS]) {
      const { layout, race } = boxOf(id);
      const parts = buildParts(layout);
      expect(parts.some((p) => p.name === 'volant' || p.name === 'masse-secondaire')).toBe(false);
      expect(parts.some((p) => p.kind === 'chain')).toBe(id.startsWith('bike'));
      for (const part of parts) for (let v = 0; v < part.data.positions.length; v++) if (!Number.isFinite(part.data.positions[v])) throw new Error(`${id}, ${part.name} : un sommet n'est pas un nombre`);
      const basket = parts.filter((p) => p.name.startsWith('embrayage-basket') && p.data.positions.length > 0);
      let radius = 0;
      for (const part of basket) for (let v = 0; v < part.data.positions.length; v += 3) radius = Math.max(radius, Math.hypot(part.data.positions[v + 1], part.data.positions[v + 2]));
      expect(radius).toBeGreaterThan(race.clutch.ro);
      expect(radius).toBeLessThan(race.clutch.R * 1.35);
    }
  });

  test('une voiture garde sa boîte : ni arbre, ni roue, ni barillet de moto', () => {
    const car = { ...DEFAULTS, body: 'compact' } as EngineConfig;
    expect(raceBox(BIKE_BOX, car, 0)).toBeNull();
    // Un double embrayage ou un convertisseur, sur une moto, reste celui de la vue commune.
    expect(raceBox({ ...BIKE_BOX, kind: 3 }, preset('bike_four'), 100)).toBeNull();
    const layout = buildGearbox(BIKE_BOX, { flywheel: 'single', drive: 'rear', starterRing: 132 });
    expect(layout.race).toBeNull();
    expect(layout.before).toHaveLength(0);
    expect(layout.drum!.positions.slice(0, 3)).toEqual([-1, 0, 1]);
    expect(layout.flywheelGeom.ringTeeth).toBe(132);
  });

  test('les dents : au plus près du rapport, sans pignon trop petit', () => {
    for (let ratio = 1; ratio < 3.4; ratio += 0.07) {
      const { driver, driven } = pairTeeth(ratio);
      expect(driver).toBeGreaterThanOrEqual(11);
      expect(Math.abs(driver + driven - 49)).toBeLessThanOrEqual(4);
      expect(Math.abs(driven / driver / ratio - 1)).toBeLessThan(0.03);
    }
    for (const total of [3.5, 5, 6.6, 9]) {
      const { bevel, cross } = formulaFinalTeeth(total);
      expect(Math.abs((bevel.driven / bevel.driver) * (cross.driven / cross.driver) / total - 1)).toBeLessThan(0.06);
    }
    expect(chainTeeth(4.37).front).toBe(17);
    expect(cassetteCentreMm(sizingTorqueNm(preset('bike_four')))).toBeGreaterThan(55);
    expect(cassetteCentreMm(sizingTorqueNm(preset('bike_four')))).toBeLessThan(72);
  });
});
