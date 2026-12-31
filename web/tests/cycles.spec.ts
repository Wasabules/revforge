import { expect, test } from '@playwright/test';
import { camKey, camProfileOf, camShift, stockCamProfile } from '../src/lib/cam';
import { CYCLE_CHOICES, chooseCycle, cycleOf, type CycleUndo } from '../src/lib/cycles';
import { ouvrir } from './aide';

// Les cycles d'Atkinson et de Miller : des réglages du même quatre-temps, qu'un bouton pose et reprend.

const natural = { cycle: 'four_stroke', intakeClosingDeg: 0, aspiration: 'natural', compressionRatio: 0, boostBar: 1, fuel: 'petrol' } as const;
const turbo = { ...natural, aspiration: 'turbo', compressionRatio: 10, boostBar: 0.9 } as const;
// eslint-disable-next-line @typescript-eslint/no-explicit-any
type Any = any;

test.describe('le choix du cycle, sans navigateur', () => {
  test('le nom se lit sur le moteur, et chaque bouton donne le cycle demandé', () => {
    for (const start of [natural, turbo, { ...turbo, fuel: 'diesel' }, { ...natural, aspiration: 'supercharger' }] as Any[]) {
      expect(cycleOf(start)).toBe('otto');
      for (const first of CYCLE_CHOICES) {
        for (const second of CYCLE_CHOICES) {
          let undo: CycleUndo | null = null;
          let c: Any = start;
          for (const choice of [first, second]) {
            const change = chooseCycle(c, choice, undo);
            c = { ...c, ...change.patch };
            undo = change.undo;
            expect(cycleOf(c)).toBe(choice);
          }
          // Revenu au cycle d'Otto, le moteur est celui d'où l'on est parti.
          const back = chooseCycle(c, 'otto', undo);
          expect({ ...c, ...back.patch }).toEqual(start);
        }
      }
    }
  });

  test('un réglage retouché entre-temps est gardé, et un diesel garde son taux', () => {
    const change = chooseCycle(turbo, 'miller', null);
    const touched: Any = { ...turbo, ...change.patch, compressionRatio: 11.4 };
    const back = { ...touched, ...chooseCycle(touched, 'otto', change.undo).patch };
    expect(back.compressionRatio).toBe(11.4);
    expect(back.boostBar).toBe(0.9);
    expect(chooseCycle({ ...turbo, fuel: 'diesel' }, 'miller', null).patch.compressionRatio).toBeUndefined();
    // Un taux déjà plus haut ne baisse pas.
    expect(chooseCycle({ ...natural, compressionRatio: 14 }, 'atkinson', null).patch.compressionRatio).toBe(14);
  });

  test("le dessin suit : l'admission ferme plus tard ou plus tôt, l'échappement ne bouge pas", () => {
    const config: Any = { ...natural, layout: 'inline', boreMm: 86, camDurationDeg: 0, camLiftMm: 0, lobeSeparationDeg: 0, valveTiming: 'fixed' };
    const stock = stockCamProfile(config);
    const late = { ...config, intakeClosingDeg: 45 };
    const early = { ...config, intakeClosingDeg: -70 };
    expect(camShift(late)).toMatchObject({ evo: 0, evc: 0, lift: 1, intakeLift: 1 });
    expect(camShift(late).ivc).toBeCloseTo(45, 6);
    expect(camShift(late).ivo).toBeCloseTo(0, 6);
    expect(camShift(early).ivc).toBeCloseTo(-70, 6);
    // Une came plus courte lève moins, dans le rapport des durées.
    expect(camShift(early).intakeLift).toBeCloseTo(170 / 240, 6);
    expect(camProfileOf(early).evo).toBe(stock.evo);
    expect(new Set([camKey(config), camKey(late), camKey(early)]).size).toBe(3);
  });
});

test('dans la page : Atkinson fait tomber le couple et monter la détente, Otto rend le moteur', async ({ page }) => {
  await page.goto('./?test');
  await expect(page.getByTestId('start')).toHaveText('Démarrer le moteur');
  await ouvrir(page, 'engine');
  const cycle = page.getByTestId('cycle');
  const spec = () => page.evaluate(() => { const s = (window as Any).__revforge.spec(); return { torque: s.peakTorque, atkinson: s.cam.atkinson, ivc: s.cam.ivcAbdc }; });
  const before = await spec();
  await cycle.getByText('Atkinson', { exact: true }).click();
  await expect(page.getByTestId('cam-expansion')).toBeVisible();
  await expect.poll(async () => (await spec()).atkinson).toBeGreaterThan(1.3);
  expect((await spec()).torque).toBeLessThan(0.92 * before.torque);
  await cycle.getByText('Otto', { exact: true }).click();
  await expect.poll(async () => (await spec()).torque).toBeCloseTo(before.torque, 6);
  expect((await spec()).ivc).toBeCloseTo(before.ivc, 6);
  await expect(page.getByTestId('cam-expansion')).toHaveCount(0);
});
