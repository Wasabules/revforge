import { readFileSync } from 'node:fs';
import { expect, test, type Page } from '@playwright/test';
import type { BoxSpec, CvtBox } from '../src/lib/engine';
import { beltAt, beltLength, beltX, chamber, CvtMotion, cvtLayout, HALF_ANGLE, movingFlank, newCvtFrame, primaryRadius, traceBelt, type CvtLayout } from '../src/lib/cvtModel';
import { ouvrir, voir } from './aide';

/* eslint-disable @typescript-eslint/no-explicit-any */

/** Le C++ compilé en WebAssembly : une compacte de 2 litres, avec une CVT. */
function wasm(ratios?: [number, number]): any {
  const { exports } = new WebAssembly.Instance(new WebAssembly.Module(readFileSync(new URL('../public/revforge.wasm', import.meta.url))), {});
  const rf = exports as any;
  rf._initialize?.();
  rf.rf_init(44100);
  rf.rf_set_car(1, 1300, 17, 0, 0, 0, 0);
  if (ratios) ratios.forEach((ratio, i) => rf.rf_set_gear_ratio(i + 1, ratio));
  rf.rf_set_gearbox(5, 0, ratios ? 4 : 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
  rf.rf_set_config(4, 0, 2000, 86, 7200, 1, 0, 0, 0, 0, 0, 1, 0, 1, 0, 0, 400, 0, 0, 0);
  return rf;
}

function boxOf(rf: any, over: Partial<BoxSpec> = {}): BoxSpec {
  const cvt: CvtBox = { low: rf.rf_cvt_spec(0), high: rf.rf_cvt_spec(1), centerMm: rf.rf_cvt_spec(2), beltMm: rf.rf_cvt_spec(3), elementMm: rf.rf_cvt_spec(4), elements: rf.rf_cvt_spec(5) };
  return {
    kind: 5, finalDrive: 4, finalPinion: rf.rf_box_final_pinion(), finalRing: rf.rf_box_final_ring(), inputDriver: 0, inputDriven: 0, reverseOverall: 10, limit: 400,
    moduleMm: rf.rf_box_module(), helix: rf.rf_box_helix(), center: cvt.centerMm, inertia: 0.01, efficiency: 0.9, threeShafts: false, hypoid: false, faceMm: rf.rf_box_face(), dogTeeth: 0, coneRadiusMm: 0,
    reverseTeeth: [0, 0, 0], gears: [{ gear: 1, driver: rf.rf_box_driver(1), driven: rf.rf_box_driven(1), ratio: cvt.low, overall: 12, contact: 2, topKmh: 60, meshHz: 0, direct: false }], cvt, ...over,
  };
}

const RATIOS = [2.65, 2, 1.5, 1, 0.8, 0.6, 0.45, 0.38];
const pathOf = (layout: CvtLayout, ratio: number) => traceBelt(layout, ratio, { primary: 0, secondary: 0, tilt: 0, arcPrimary: 0, strand: 0, length: 0 });

test.describe('le variateur, sans navigateur', () => {
  test('les rayons dessinés sont ceux du C++, à tous les rapports', () => {
    for (const rf of [wasm(), wasm([2.2, 0.5])]) {
      const cvt = boxOf(rf).cvt!;
      expect(cvt.centerMm).toBeGreaterThan(100);
      for (const ratio of RATIOS) {
        expect(primaryRadius(cvt, ratio)).toBeCloseTo(rf.rf_cvt_radius(0, ratio), 3);
        expect(primaryRadius(cvt, ratio) * ratio).toBeCloseTo(rf.rf_cvt_radius(1, ratio), 3);
      }
    }
  });

  test('une boîte à pignons n\'a pas de variateur', () => {
    const rf = wasm();
    rf.rf_set_gearbox(0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
    rf.rf_set_config(4, 0, 2000, 86, 7200, 1, 0, 0, 0, 0, 0, 1, 0, 1, 0, 0, 400, 0, 0, 0);
    expect(rf.rf_cvt_spec(0)).toBe(0);
    expect(rf.rf_cvt_ratio()).toBe(0);
    expect(cvtLayout(boxOf(rf, { cvt: null }))).toBeNull();
  });

  test('la courroie ne change pas de longueur : l\'une des poulies descend quand l\'autre monte', () => {
    const layout = cvtLayout(boxOf(wasm()))!;
    const { centerMm, beltMm } = layout.cvt;
    let previous = 0;
    for (const ratio of RATIOS) {
      const path = pathOf(layout, ratio);
      expect(Math.abs(beltLength(centerMm, path.primary, path.secondary) / beltMm - 1)).toBeLessThan(1e-4);
      // Le tracé exact, ses deux arcs et ses deux brins, à 0,2 % près de la formule du C++.
      expect(Math.abs(path.length / beltMm - 1)).toBeLessThan(2e-3);
      expect(path.primary).toBeGreaterThan(previous);
      previous = path.primary;
    }
  });

  test('la courroie tient dans la gorge, et reste droite d\'une poulie à l\'autre', () => {
    const layout = cvtLayout(boxOf(wasm()))!;
    for (const ratio of RATIOS) {
      const path = pathOf(layout, ratio);
      for (const [pulley, radius] of [[layout.primary, path.primary], [layout.secondary, path.secondary]] as const) {
        // L'écart entre les deux flancs, au rayon de la courroie, est exactement sa largeur.
        const open = 2 * Math.tan(HALF_ANGLE) * (radius - pulley.least);
        expect(Math.abs(movingFlank(layout, pulley, radius) - pulley.flank) + open).toBeCloseTo(layout.beltWidth, 6);
        expect(radius + layout.above).toBeLessThan(pulley.rim);
        expect(radius - layout.below).toBeGreaterThan(pulley.shaft);
        const oil = chamber(layout, pulley, radius);
        expect((oil.x1 - oil.x0) * -pulley.fixed).toBeGreaterThan(0);
      }
      // Le désalignement d'une vraie CVT : un ou deux millimètres, jamais plus.
      expect(Math.abs(beltX(layout, layout.primary, path.primary) - beltX(layout, layout.secondary, path.secondary))).toBeLessThan(3);
    }
  });

  test('les éléments se suivent sans trou, tout le tour', () => {
    const layout = cvtLayout(boxOf(wasm()))!;
    for (const ratio of RATIOS) {
      const path = pathOf(layout, ratio);
      const at = new Float64Array(4);
      const steps = 2000;
      let u = 0;
      let v = 0;
      for (let i = 0; i <= steps; i++) {
        at[0] = ((i % steps) / steps) * path.length;
        beltAt(layout, path, at, 0);
        if (i > 0) expect(Math.hypot(at[0] - u, at[1] - v)).toBeLessThan((path.length / steps) * 1.001);
        u = at[0];
        v = at[1];
      }
    }
  });

  test('les poulies tournent dans le rapport, et la courroie avance du même pas sur les deux', () => {
    const layout = cvtLayout(boxOf(wasm()))!;
    const kin = new CvtMotion(layout);
    const frame = { ...newCvtFrame(), inputRpm: 1200, ratio: 0.6, slow: 12 };
    for (let i = 0; i < 120; i++) kin.update(frame, 1 / 60);
    expect(kin.ratio).toBeCloseTo(0.6, 3);
    expect(kin.secondaryRpm).toBeCloseTo(1200 / kin.ratio, 3);
    const before = { p: kin.primaryAngle, s: kin.secondaryAngle, d: kin.drivenAngle, t: kin.turn };
    kin.update(frame, 1 / 60);
    const wrap = (a: number, size: number) => ((a % size) + size) % size;
    const primary = wrap(kin.primaryAngle - before.p, 2 * Math.PI) * kin.path.primary;
    const secondary = wrap(kin.secondaryAngle - before.s, 2 * Math.PI) * kin.path.secondary;
    expect(secondary).toBeCloseTo(primary, 6);
    expect(wrap(kin.turn - before.t, 1) * kin.path.length).toBeCloseTo(primary, 6);
    // Le réducteur : à l'envers, dans le rapport de ses dents.
    const { driver, driven } = layout.gears;
    expect(wrap(before.d - kin.drivenAngle, 2 * Math.PI) * driven.teeth).toBeCloseTo(wrap(kin.secondaryAngle - before.s, 2 * Math.PI) * driver.teeth, 6);
    // Une courroie qui glisse : la secondaire prend du retard, pas la primaire.
    frame.slipMs = 2;
    kin.update(frame, 1 / 60);
    expect(kin.secondaryRpm).toBeLessThan(1200 / kin.ratio - 50);
  });

  test('les roues du réducteur et du pont s\'engrènent : une dent en face d\'un creux', () => {
    const layout = cvtLayout(boxOf(wasm()))!;
    const { driver, driven, pinion, ring } = layout.gears;
    for (const [a, b, phaseA] of [[driver, driven, 0], [pinion!, ring!, 0]] as const) {
      expect(Math.hypot(b.u - a.u, b.v - a.v)).toBeCloseTo(a.radius + b.radius, 6);
      const toward = Math.atan2(b.v - a.v, b.u - a.u);
      const share = (angle: number, teeth: number) => ((((angle * teeth) / (2 * Math.PI)) % 1) + 1) % 1;
      // Où tombe la ligne des centres dans le pas de chaque roue ; les deux tournent en sens contraires.
      const onA = share(toward - Math.PI / 2 - phaseA, a.teeth);
      const onB = share(toward + Math.PI - Math.PI / 2 - b.phase, b.teeth);
      const gap = Math.abs(share((onA + onB - 0.5) * 2 * Math.PI, 1));
      expect(Math.min(gap, 1 - gap)).toBeLessThan(1e-6);
    }
    // Rien ne passe à travers rien : la couronne laisse la place à l'arbre primaire, comme la roue du réducteur.
    expect(Math.hypot(ring!.u, ring!.v)).toBeGreaterThan(ring!.radius + layout.primary.shaft);
    expect(Math.hypot(driven.u, driven.v)).toBeGreaterThan(driven.radius + layout.primary.shaft);
  });
});

const CAR = 'compact.1300.17.front.1_front_standard_single_medium_roots_off_400_dohc_stock_injection';
const LINK = `#m=4.inline.2000.86.7200.sport.natural.petrol.0.light.dump_valve~${CAR}~cvt,0,matched,0,helical,0,0,0,single,`;
const live = (page: Page) => page.evaluate(() => (window as any).__revforge.telemetry());

async function open(page: Page, link = LINK) {
  const errors: string[] = [];
  page.on('pageerror', (error) => errors.push(error.message));
  page.on('console', (message) => message.type() === 'error' && errors.push(message.text()));
  await page.goto(`./?test${link}`);
  await expect(page.getByTestId('start')).toHaveText('Démarrer le moteur');
  await voir(page, 'gearbox');
  await expect(page.getByTestId('cvt-view')).toBeVisible();
  return errors;
}

test('la CVT roule en D : le rapport glisse, le régime retombe, et la vue suit', async ({ page }) => {
  const errors = await open(page);
  await page.getByTestId('start').click();
  await expect.poll(() => live(page).then((t) => t.rpm), { timeout: 10000 }).toBeGreaterThan(500);
  await page.getByRole('button', { name: 'Conduite', exact: true }).click();
  await page.keyboard.down('Space');
  await expect.poll(() => live(page).then((t) => t.speed), { timeout: 12000 }).toBeGreaterThan(50);
  await page.keyboard.up('Space');
  await expect(page.getByTestId('gear')).toHaveText('D');
  await expect.poll(() => live(page).then((t) => t.cvtRatio), { timeout: 8000 }).toBeLessThan(0.8);
  const t = await live(page);
  expect(t.gear).toBe(1);
  expect(t.cvtStep).toBe(0);
  expect(t.rpm).toBeLessThan(2500);
  expect(t.cvtClampBar).toBeGreaterThan(1);
  // Hors de l'écran, le dessin s'arrête, pas la légende.
  await page.getByTestId('gearbox-mode-2d').click();
  await page.evaluate(() => window.scrollTo(0, document.body.scrollHeight));
  await expect(page.getByTestId('gearbox-caption')).toContainText(/courroie [1-9]/);
  await page.getByTestId('cvt-view').scrollIntoViewIfNeeded();
  // Le dessin tourne au même rapport que la simulation.
  await expect.poll(() => page.evaluate(() => {
    const view = (window as any).__revforgeCvt;
    const now = (window as any).__revforge.telemetry();
    return Math.abs(view.kin.ratio - now.cvtRatio) < 0.05 && Math.abs(view.kin.secondaryRpm - now.outputRpm) < 0.04 * now.outputRpm + 20;
  }), { timeout: 5000 }).toBe(true);
  expect(errors).toEqual([]);
});

test('en Sport, elle imite des rapports ; la fiche et le volet parlent de poulies', async ({ page }) => {
  const errors = await open(page);
  await ouvrir(page, 'gearbox');
  await expect(page.getByTestId('box-summary')).toContainText('éléments');
  await expect(page.getByTestId('box-table')).not.toContainText('Hz');
  const panel = page.getByTestId('gearbox-panel');
  await panel.getByRole('button', { name: 'Choisies', exact: true }).click();
  await panel.getByRole('slider', { name: 'Rapport le plus long' }).fill('0.5');
  await expect.poll(() => page.evaluate(() => (window as any).__revforge.spec().box.cvt.high)).toBeCloseTo(0.5, 2);
  await page.getByTestId('start').click();
  await expect.poll(() => live(page).then((t) => t.rpm), { timeout: 10000 }).toBeGreaterThan(500);
  await page.getByRole('button', { name: 'Conduite', exact: true }).click();
  await page.getByTestId('shift-mode').selectOption('sport');
  await page.keyboard.down('Space');
  await expect.poll(() => live(page).then((t) => t.cvtStep), { timeout: 12000 }).toBeGreaterThan(1);
  await page.keyboard.up('Space');
  expect(errors).toEqual([]);
});

test('d\'une CVT à une boîte à pignons et retour, la vue change et les rapports sur mesure ne passent pas de l\'une à l\'autre', async ({ page }) => {
  const errors = await open(page);
  await ouvrir(page, 'gearbox');
  const panel = page.getByTestId('gearbox-panel');
  await page.getByTestId('box-model').selectOption('jatco_cvt8');
  await expect.poll(() => page.evaluate(() => (window as any).__revforge.spec().box.finalDrive)).toBeCloseTo(4.83, 0);
  await panel.getByRole('button', { name: 'À synchros', exact: true }).click();
  await expect(page.getByTestId('gearbox-view')).toBeVisible();
  await expect(page.getByTestId('cvt-view')).toHaveCount(0);
  expect(await page.evaluate(() => (window as any).__revforge.config().boxFamily)).toBe('matched');
  expect(await page.evaluate(() => (window as any).__revforge.spec().box.gears.length)).toBeGreaterThanOrEqual(5);
  await panel.getByRole('button', { name: 'CVT (variateur)', exact: true }).click();
  await expect(page.getByTestId('cvt-view')).toBeVisible();
  expect(errors).toEqual([]);
});
