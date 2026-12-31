import { readFileSync } from 'node:fs';
import { expect, test } from '@playwright/test';
import type { EngineConfig } from '../src/lib/config';
import type { BoxGear, BoxSpec } from '../src/lib/engine';
import { engineLayout } from '../src/lib/engineLayout';
import { engineEnvelope } from '../src/lib/engineSize';
import { buildParts } from '../src/lib/gearboxGeometry';
import { buildGearbox, drumIndex, GearboxMotion, meshError, newFrame, type GearboxLayout } from '../src/lib/gearboxModel';
import { cassetteCentreMm, chainTeeth, formulaFinalTeeth, pairTeeth, PRIMARY_RATIO, raceClutchSize, sizingTorqueNm } from '../src/lib/machine';
import { gasKey } from '../src/lib/fluid';
import { GasNetwork, separateLines, type GasInputs } from '../src/lib/fluidGas';
import { firingOrderOf } from '../src/lib/architecture';
import { raceBox } from '../src/lib/raceBox';
import { raceClutchLayout, raceLiftFromShare, raceShareFromLift } from '../src/lib/raceClutch';
import type { RaceGear } from '../src/lib/raceLayout';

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

test.describe('le gaz d\'une moto et d\'une monoplace', () => {
  const WIDE: GasInputs = { rpm: 9000, load: 1, boost: 0, release: 0, burning: true, heat: 0.8 };
  const networkOf = (config: EngineConfig): GasNetwork => {
    const net = new GasNetwork();
    net.build(config, firingOrderOf(config));
    return net;
  };

  test('un V à deux sorties a une ligne par rangée, de sa moitié de débit, et une voiture garde sa ligne commune', () => {
    const v10 = preset('formula_v10');
    expect(separateLines(v10)).toBe(true);
    const net = networkOf(v10);
    expect(net.split).toBe(true);
    expect(net.bankCells).toBe(0);
    const joined = networkOf({ ...v10, routing: 'single' });
    expect(joined.split).toBe(false);
    expect(joined.bankCells).toBeGreaterThan(0);
    // Chacune plus fine que la ligne commune, et les deux ensemble plus larges.
    expect(net.pipeDiameter).toBeLessThan(joined.pipeDiameter);
    expect(2 * net.pipeDiameter ** 2).toBeGreaterThan(joined.pipeDiameter ** 2);
    // Changer de sorties reconstruit le réseau d'une monoplace, pas celui d'une voiture.
    expect(gasKey(v10)).not.toBe(gasKey({ ...v10, routing: 'single' }));
    const car = { ...v10, body: 'supercar' } as EngineConfig;
    expect(separateLines(car)).toBe(false);
    expect(gasKey(car)).toBe(gasKey({ ...car, routing: 'single' }));
    // Un turbo, un silencieux ou un quatre en ligne n'en ont pas.
    expect(separateLines({ ...v10, aspiration: 'turbo' })).toBe(false);
    expect(separateLines({ ...v10, exhaust: 'sport' })).toBe(false);
    expect(separateLines({ ...preset('bike_four'), routing: 'dual', exhaust: 'short' })).toBe(false);
  });

  test('à collecteurs égaux, les deux lignes d\'un V10 font la même chose, à 72° l\'une de l\'autre', () => {
    // Les collecteurs d'origine d'un V n'ont pas la même longueur d'une rangée à l'autre, dans le son comme ici : l'essai les égalise.
    const net = networkOf({ ...preset('formula_v10'), headers: 'equal' });
    net.prefill(0.8);
    const perCycle = 200;
    const dt = 120 / WIDE.rpm / perCycle;
    const front: number[] = [];
    const rear: number[] = [];
    let flowFront = 0;
    let flowRear = 0;
    for (let i = 0; i < perCycle * 30; i++) {
      net.advance(dt, (i / perCycle) % 1, 1 / perCycle, WIDE);
      if (i < perCycle * 26) continue;
      const at = net.lineFirst + 3;
      front.push(net.p[at]);
      rear.push(net.p[at + net.lineCount]);
      flowFront += net.rho[at] * net.u[at];
      flowRear += net.rho[at + net.lineCount] * net.u[at + net.lineCount];
    }
    expect(flowFront).toBeGreaterThan(0);
    expect(Math.abs(flowFront / flowRear - 1)).toBeLessThan(0.02);
    const mean = (values: number[]) => values.reduce((sum, value) => sum + value, 0) / values.length;
    const [mf, mr] = [mean(front), mean(rear)];
    const together = (shift: number) => {
      let [fr, ff, rr] = [0, 0, 0];
      for (let i = 0; i < front.length; i++) {
        const x = front[i] - mf;
        const y = rear[(i + shift) % rear.length] - mr;
        fr += x * y;
        ff += x * x;
        rr += y * y;
      }
      return fr / Math.sqrt(ff * rr);
    };
    // 72° de vilebrequin, un dixième de cycle : décalées d'autant, les deux courbes se superposent ; telles quelles, non.
    expect(together(perCycle / 10)).toBeGreaterThan(0.98);
    expect(together(0)).toBeLessThan(0.8);
  });

  test('la ligne d\'une moto n\'est jamais plus longue que celle d\'une voiture, et la bielle du gaz est celle du dessin', () => {
    for (const id of [...BIKES, ...FORMULAS]) {
      const config = preset(id);
      const net = networkOf(config);
      expect(net.lineLength, id).toBeLessThan(networkOf({ ...config, body: 'compact' }).lineLength + 1e-9);
      expect(net.lineLength, id).toBeLessThan(2.6);
      expect((net as unknown as { rod: number }).rod * 1000, id).toBeCloseTo(engineLayout(config).rod, 3);
    }
  });
});

test.describe('le moteur et l\'embrayage d\'une moto et d\'une monoplace', () => {
  const CAR_V8 = 'v8_cross_plane';
  const volume = (config: EngineConfig) => {
    const size = engineEnvelope(engineLayout(config));
    return (size.length * size.width * size.height) / 1e6;
  };

  test('tous plus petits qu\'un V8 de voiture, et une voiture n\'a rien de ces pièces', () => {
    const v8 = volume(preset(CAR_V8));
    for (const id of [...BIKES, ...FORMULAS]) {
      const config = preset(id);
      const size = engineEnvelope(engineLayout(config));
      expect(volume(config), id).toBeLessThan(v8 * 0.62);
      // En vraie grandeur, entre 25 et 65 cm.
      for (const side of [size.length, size.width, size.height]) {
        expect(side, id).toBeGreaterThan(250);
        expect(side, id).toBeLessThan(650);
      }
    }
    for (const { id } of LIST) {
      if (BIKES.includes(id) || FORMULAS.includes(id)) continue;
      const config = preset(id);
      if (config.electric || config.layout === 'rotary') continue;
      expect(engineLayout(config).race, id).toBeNull();
    }
  });

  test('une moto : penchée, primaire à pignons, démarreur, chaîne ; une monoplace : vilebrequin bas, carter sec, distribution par pignons', () => {
    for (const id of BIKES) {
      const race = engineLayout(preset(id)).race!;
      expect(race.family).toBe('motorcycle');
      expect(race.leanDeg).toBeGreaterThanOrEqual(20);
      expect(race.leanDeg).toBeLessThanOrEqual(35);
      expect(race.sump.dry).toBe(false);
      expect(race.starter).not.toBeNull();
      expect(race.alternator).not.toBeNull();
      expect(race.gearbox!.sprocket.teeth).toBe(17);
      expect(race.timing).toHaveLength(0);
      expect(race.trumpets.filter((t) => t.cylinder >= 0)).toHaveLength(4);
      expect(race.headers).toHaveLength(1);
      expect(race.headers[0].primaries).toHaveLength(4);
      expect(race.cooler).toBeNull();
      expect(race.charger !== null).toBe(id === 'bike_supercharged');
    }
    for (const id of FORMULAS) {
      const race = engineLayout(preset(id)).race!;
      expect(race.family).toBe('formula');
      expect(race.sump.dry).toBe(true);
      expect(race.starter).toBeNull();
      expect(race.primary).toBeNull();
      expect(race.crankHeight).toBeLessThan(110);
      expect(race.timing).toHaveLength(2);
      expect(race.pumps.length).toBeGreaterThan(0);
      expect(race.headers).toHaveLength(2);
      expect(race.headers[0].primaries).toHaveLength(preset(id).cylinders / 2);
    }
    const turbos = engineLayout(preset('formula_v6')).race!.turbos;
    expect(turbos).toHaveLength(1);
    expect(turbos[0].motor).not.toBeNull();
    expect(engineLayout(preset('formula_v10')).race!.turbos).toHaveLength(0);
    // Le moteur électrique et le turbo restent au milieu du V.
    expect(Math.abs(turbos[0].x)).toBeLessThan(1);
  });

  test('les pignons du moteur se touchent sans se chevaucher, et leurs dents ont le même pas', () => {
    let pairs = 0;
    const follows = (a: RaceGear, b: RaceGear, name: string) => {
      pairs++;
      expect(Math.hypot(a.x - b.x, a.y - b.y), name).toBeCloseTo(a.radius + b.radius, 1);
      expect(a.radius / a.teeth, name).toBeCloseTo(b.radius / b.teeth, 1);
    };
    for (const id of [...BIKES, ...FORMULAS]) {
      const race = engineLayout(preset(id)).race!;
      if (race.primary) follows(race.primary[0], race.primary[1], `${id} primaire`);
      if (race.gearbox) {
        for (const pair of race.gearbox.pairs) expect(pair.inRadius + pair.outRadius, id).toBeCloseTo(race.gearbox.centre, 1);
      }
      if (race.charger) for (let k = 1; k < race.charger.drive.length; k++) follows(race.charger.drive[k - 1], race.charger.drive[k], `${id} compresseur ${k}`);
    }
    expect(pairs).toBeGreaterThan(3);
  });

  test('les tubes sont continus : aucun saut dans les collecteurs, la sortie du turbo ni le refoulement', () => {
    const smooth = (path: readonly (readonly number[])[], name: string) => {
      expect(path.length, name).toBeGreaterThan(1);
      const total = path.reduce((sum, point, i) => (i === 0 ? 0 : sum + Math.hypot(point[0] - path[i - 1][0], point[1] - path[i - 1][1], point[2] - path[i - 1][2])), 0);
      for (let i = 1; i < path.length; i++) {
        const step = point3(path[i], path[i - 1]);
        expect(Number.isFinite(step), name).toBe(true);
        if (path.length > 8) expect(step, name).toBeLessThan(total * 0.45);
      }
    };
    const point3 = (a: readonly number[], b: readonly number[]) => Math.hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]);
    for (const id of [...BIKES, ...FORMULAS]) {
      const race = engineLayout(preset(id)).race!;
      for (const header of race.headers) {
        for (const path of header.primaries) {
          smooth(path, `${id} primaire`);
          // Chaque tube finit au collecteur, à moins d'un diamètre de tube et demi du premier point commun.
          expect(point3(path[path.length - 1], header.collector[0]), id).toBeLessThan(header.radius * 5);
        }
        smooth(header.collector, `${id} collecteur`);
      }
      for (const turbo of race.turbos) for (const path of [turbo.outlet, turbo.inlet, turbo.delivery]) smooth(path, `${id} turbo`);
      if (race.charger) for (const path of [race.charger.inlet, race.charger.delivery]) smooth(path, `${id} compresseur`);
    }
  });

  test('les disques : humides et nombreux sur une moto, quatre de 97 mm en carbone sur une monoplace', () => {
    for (const id of BIKES) {
      const size = raceClutchSize('motorcycle', sizingTorqueNm(preset(id)));
      expect(size.outer, id).toBeGreaterThanOrEqual(120);
      expect(size.outer, id).toBeLessThanOrEqual(166);
      expect(size.friction, id).toBeGreaterThanOrEqual(8);
      expect(size.plain, id).toBe(size.friction - 1);
    }
    for (const id of FORMULAS) expect(raceClutchSize('formula', sizingTorqueNm(preset(id))), id).toMatchObject({ outer: 97, friction: 4, plain: 3, springs: 0 });
  });

  test('la course du plateau et le couple transmis se répondent, embrayé à fond comme débrayé', () => {
    for (const id of [...BIKES, ...FORMULAS]) {
      const family = id.startsWith('bike') ? 'motorcycle' : 'formula';
      const layout = raceClutchLayout(family, sizingTorqueNm(preset(id)));
      expect(raceShareFromLift(layout, 0), id).toBeCloseTo(1, 6);
      expect(raceShareFromLift(layout, layout.lift), id).toBeCloseTo(0, 6);
      for (const share of [0.1, 0.35, 0.6, 0.9]) expect(raceShareFromLift(layout, raceLiftFromShare(layout, share)), id).toBeCloseTo(share, 4);
    }
  });
});
