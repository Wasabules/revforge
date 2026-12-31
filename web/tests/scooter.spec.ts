import { readFileSync } from 'node:fs';
import { expect, test, type Page } from '@playwright/test';
import type { EngineConfig } from '../src/lib/config';
import { beltLength } from '../src/lib/cvtModel';
import type { BoxSpec, RollerBox } from '../src/lib/engine';
import { engineLayout, EnginePose } from '../src/lib/engineLayout';
import { GasNetwork, type GasInputs } from '../src/lib/fluidGas';
import { firingOrder } from '../src/lib/motion';
import { drivingRadius, newRollerFrame, rollerLayout, RollerMotion } from '../src/lib/rollerModel';
import { ouvrir, voir } from './aide';

/* eslint-disable @typescript-eslint/no-explicit-any */

const RATIOS = [2.49, 2.2, 1.8, 1.4, 1, 0.9, 0.79];

/** Le C++ compilé en WebAssembly : le 50 cm³ du préréglage, sur son variateur. */
function wasm(): any {
  const { exports } = new WebAssembly.Instance(new WebAssembly.Module(readFileSync(new URL('../public/revforge.wasm', import.meta.url))), {});
  const rf = exports as any;
  rf._initialize?.();
  rf.rf_init(48000);
  rf.rf_set_car(8, 150, 10, 1, 2, 2, 0);
  [2.493, 0.789].forEach((ratio, i) => rf.rf_set_gear_ratio(i + 1, ratio));
  rf.rf_set_gearbox(6, 0, 11.93, 0, 0, 0, 0, 0, 0, 0, 0, 0);
  rf.rf_set_config(1, 0, 49, 40, 8000, 4, 0, 0, 0, 0, 0, 1, 0, 1, 0, 0, 400, 0, 0, 2);
  return rf;
}

/** Ce que lit `rollerBox` (engine.ts), dans l'ordre de `rf_roller_spec`. */
const FIGURES = ['low', 'high', 'centerMm', 'beltMm', 'widthMm', 'cogs', 'rollers', 'rollerG', 'stockRollerG', 'travelMm', 'clutchInRpm', 'stockClutchInRpm', 'springN', 'heldRpm'];

function boxOf(rf: any): BoxSpec {
  return {
    kind: 6, finalDrive: 11.93, finalPinion: rf.rf_box_final_pinion(), finalRing: rf.rf_box_final_ring(), inputDriver: 0, inputDriven: 0, reverseOverall: 0, limit: 0,
    moduleMm: rf.rf_box_module(), helix: rf.rf_box_helix(), center: 0, inertia: 0, efficiency: 0, threeShafts: false, hypoid: false, faceMm: rf.rf_box_face(), dogTeeth: 0, coneRadiusMm: 0,
    reverseTeeth: [0, 0, 0], gears: [{ gear: 1, driver: rf.rf_box_driver(1), driven: rf.rf_box_driven(1), ratio: 2.493, overall: 29.7, contact: 2, topKmh: 20, meshHz: 0, direct: false }],
    cvt: null, roller: Object.fromEntries(FIGURES.map((name, which) => [name, rf.rf_roller_spec(which)])) as unknown as RollerBox,
  };
}

test.describe('le variateur à galets, sans navigateur', () => {
  test('les rayons dessinés sont ceux du C++, et la courroie garde sa longueur', () => {
    const rf = wasm();
    const roller = boxOf(rf).roller!;
    expect(roller.low).toBeCloseTo(2.493, 3);
    expect(roller.centerMm).toBeGreaterThan(200);
    for (const ratio of RATIOS) {
      const radius = drivingRadius(roller, ratio);
      expect(radius).toBeCloseTo(rf.rf_roller_radius(0, ratio), 3);
      expect(radius * ratio).toBeCloseTo(rf.rf_roller_radius(1, ratio), 3);
      expect(Math.abs(beltLength(roller.centerMm, radius, radius * ratio) / roller.beltMm - 1)).toBeLessThan(1e-3);
    }
  });

  test('les galets s\'écartent quand le rapport s\'allonge ; la cloche tourne avec la roue, la poulie avec le moteur', () => {
    const layout = rollerLayout(boxOf(wasm()))!;
    const kin = new RollerMotion(layout);
    const travel = layout.roller.travelMm;
    const frame = { ...newRollerFrame(), engineRpm: 1700, secondaryRpm: 680, drumRpm: 0, ratio: 2.49, travelMm: 0 };
    for (let i = 0; i < 90; i++) kin.update(frame, 1 / 60);
    // Au ralenti : les masselottes sont rentrées, la poulie tourne, la cloche non.
    expect(kin.shoes).toBeLessThan(0.05);
    expect(kin.share).toBeLessThan(0.01);
    expect(kin.drumAngle).toBe(0);
    Object.assign(frame, { engineRpm: 7000, secondaryRpm: 7000, drumRpm: 7000, ratio: 1, travelMm: travel / 2 });
    for (let i = 0; i < 90; i++) kin.update(frame, 1 / 60);
    expect(kin.shoes).toBeGreaterThan(0.99);
    expect(kin.share).toBeCloseTo(0.5, 2);
    expect(kin.sliding).toBe(false);
    frame.slipMs = 0.5 * kin.beltMs;
    kin.update(frame, 1 / 60);
    expect(kin.sliding).toBe(true);
  });

  test('un petit moteur a un petit volant, sans courroie d\'accessoires ; au-dessus d\'un demi-litre, rien ne change', () => {
    const small = engineLayout(CONFIG);
    expect(small.belted).toBe(false);
    expect(small.ring.radius).toBeLessThan(70);
    // Les mêmes dents : la démultiplication du démarreur reste celle du C++.
    const large = engineLayout({ ...CONFIG, displacementCc: 500, boreMm: 86 });
    expect(large.belted).toBe(true);
    expect(large.ring.radius / large.ring.teeth).toBeCloseTo(2.117 / 2, 9);
    expect(small.ring.teeth).toBe(110);
  });
});

const CONFIG = {
  cylinders: 1, layout: 'inline', displacementCc: 49, boreMm: 40, redlineRpm: 8000, exhaust: 'expansion', aspiration: 'natural', fuel: 'petrol', multiplier: 0, pops: 'off',
  turboRelease: 'dump_valve', boostBar: 1, electric: false, body: 'scooter', massKg: 150, rimInch: 10, drive: 'rear', placement: 'mid', insulation: 'light', boxFlywheel: 'single',
  turboSize: 'medium', fuelSystem: 'multi', cycle: 'two_stroke', reedValves: true, compressionRatio: 7.2, airFilter: 'stock', camshaft: 'dohc', antiLag: 'off', superchargerKind: 'roots',
  intercooler: 'air_to_air', turboLayout: 'single', ambientC: 20, altitudeM: 0, mufflerPercent: 100, routing: 'single', headers: 'tubular', turboPipeMm: 400,
} as unknown as EngineConfig;

test('des clapets : la dépression du carter les lève, sa pression les referme, et presque rien ne repart', () => {
  const inputs: GasInputs = { rpm: 6000, load: 1, boost: 0, release: 0, burning: true, heat: 0.6, turnsTotal: 0 };
  const run = (config: EngineConfig) => {
    const net = new GasNetwork();
    net.build(config, firingOrder(1));
    let cycle = 0;
    let forward = 0;
    let back = 0;
    let highest = 0;
    let shut = 0;
    let samples = 0;
    const step = 1 / 600;
    for (let k = 0; k < 600 * 16; k++) {
      net.advance((step * 120) / inputs.rpm, cycle, step, inputs);
      cycle = (cycle + step) % 1;
      if (k < 600 * 8) continue;
      const flow = net.caseInlet[0];
      if (flow > 0) forward += flow;
      else back -= flow;
      highest = Math.max(highest, net.reedLift[0]);
      if (net.reedLift[0] < 0.02) shut++;
      samples++;
    }
    return { net, forward, back, highest, shut: shut / samples };
  };
  const reeds = run(CONFIG);
  const skirt = run({ ...CONFIG, reedValves: false } as EngineConfig);
  expect(reeds.highest).toBeGreaterThan(0.3);
  expect(reeds.shut).toBeGreaterThan(0.2);
  expect(reeds.forward).toBeGreaterThan(0);
  expect(reeds.back / reeds.forward).toBeLessThan(0.08);
  expect(skirt.highest).toBe(0);
  // La vue du moteur lit cette levée-là.
  const pose = new EnginePose(engineLayout(CONFIG));
  expect(pose.layout.twoStroke!.reeds).toBe(true);
  expect(engineLayout({ ...CONFIG, reedValves: false } as EngineConfig).twoStroke!.reeds).toBe(false);
});

const live = (page: Page) => page.evaluate(() => (window as any).__revforge.telemetry());

async function open(page: Page) {
  const errors: string[] = [];
  page.on('pageerror', (error) => errors.push(error.message));
  page.on('console', (message) => message.type() === 'error' && errors.push(message.text()));
  await page.goto('./?test');
  await ouvrir(page, 'share');
  await page.getByTestId('preset').selectOption('scooter_50');
  await expect.poll(() => page.evaluate(() => (window as any).__revforge.config().body)).toBe('scooter');
  return errors;
}

test('le scooter part d\'une nuit dehors, tient sa note, et ses vues suivent', async ({ page }) => {
  const errors = await open(page);
  await voir(page, 'gearbox');
  await expect(page.getByTestId('cvt-view')).toHaveAttribute('data-kind', 'rollers');
  await page.getByTestId('start').click();
  await expect.poll(() => live(page).then((t) => t.rpm), { timeout: 12000 }).toBeGreaterThan(1500);
  await page.getByRole('button', { name: 'Conduite', exact: true }).click();
  // Au ralenti, les masselottes ne touchent pas la cloche : il ne part pas tout seul.
  expect((await live(page)).speed).toBeLessThan(1);
  await page.keyboard.down('Space');
  await expect.poll(() => live(page).then((t) => t.speed), { timeout: 20000 }).toBeGreaterThan(25);
  const early = await live(page);
  await expect.poll(() => live(page).then((t) => t.speed), { timeout: 20000 }).toBeGreaterThan(38);
  const later = await live(page);
  // La vitesse a pris la moitié en plus, le régime presque rien.
  expect(Math.abs(later.rpm / early.rpm - 1)).toBeLessThan(0.12);
  expect(later.rollerTravel).toBeGreaterThan(early.rollerTravel);
  await expect(page.getByTestId('gear')).toHaveText('D');
  await expect.poll(() => page.evaluate(() => {
    const view = (window as any).__revforgeCvt;
    const now = (window as any).__revforge.telemetry();
    return view.kind === 'rollers' && Math.abs(view.kin.secondaryRpm - now.secondaryRpm) < 0.05 * now.secondaryRpm + 20;
  }), { timeout: 5000 }).toBe(true);
  await page.getByTestId('gearbox-mode-2d').click();
  await expect(page.getByTestId('gearbox-caption')).toContainText('galets');
  await voir(page, 'clutch');
  await expect(page.getByTestId('shoe-clutch')).toBeVisible();
  await expect(page.getByTestId('shoe-clutch-caption')).toContainText('masselottes');
  await voir(page, 'engine');
  await expect(page.getByText(/^Monocylindre/)).toBeVisible();
  await page.keyboard.up('Space');
  expect(errors).toEqual([]);
});

test('ses réglages passent dans le lien et reviennent ; des galets plus légers montent le régime', async ({ page }) => {
  const errors = await open(page);
  await ouvrir(page, 'gearbox');
  const held = () => page.evaluate(() => (window as any).__revforge.spec().box.roller.heldRpm);
  const before = await held();
  const mass = page.getByTestId('roller-mass');
  await mass.getByRole('button').last().click();
  await mass.getByRole('slider').fill('4.5');
  await expect.poll(held).toBeGreaterThan(before + 400);
  const round = await page.evaluate(() => {
    const { encodeConfig, decodeConfig, config } = (window as any).__revforge;
    const next = { ...config(), boxClutchIn: 4100, boxContraSpring: 140, reedValves: false };
    const back = decodeConfig(encodeConfig(next));
    return ['body', 'cycle', 'displacementCc', 'boreMm', 'boxKind', 'boxRollerG', 'boxClutchIn', 'boxContraSpring', 'reedValves', 'boxRatios', 'boxFinal'].filter((key) => back?.[key] !== next[key]).map((key) => `${key} : ${back?.[key]} au lieu de ${next[key]}`);
  });
  expect(round).toEqual([]);
  await ouvrir(page, 'engine');
  await expect(page.getByTestId('reed-valves')).toBeVisible();
  expect(errors).toEqual([]);
});

test('à la largeur d\'un téléphone, rien ne déborde', async ({ page }) => {
  await page.setViewportSize({ width: 390, height: 844 });
  const errors = await open(page);
  for (const view of ['gearbox', 'clutch', 'engine'] as const) {
    await voir(page, view);
    expect(await page.evaluate(() => document.documentElement.scrollWidth - document.documentElement.clientWidth)).toBeLessThanOrEqual(0);
  }
  expect(errors).toEqual([]);
});
