import { expect, test, type Page } from '@playwright/test';
import { ExhaustFlames, FLAME_SLOW } from '../src/lib/exhaustFlames';
import { MAX_PUFFS, TyreSmoke } from '../src/lib/tyreSmoke';

/* eslint-disable @typescript-eslint/no-explicit-any */

/** La fumée des pneus qui patinent et les flammes d'une détonation : leur calcul, sans navigateur, puis dans la page. */

const FRAME = 1 / 60;

function smokeAfter(seconds: number, slipMs: number, speedMs = 0, smoke = new TyreSmoke()): TyreSmoke {
  smoke.slipMs = slipMs;
  smoke.speedMs = speedMs;
  for (let t = 0; t < seconds; t += FRAME) smoke.advance(FRAME);
  return smoke;
}
const total = (smoke: TyreSmoke) => {
  let sum = 0;
  for (let k = 0; k < smoke.alive; k++) sum += smoke.mass[k];
  return sum;
};

test.describe('la fumée des pneus', () => {
  test('pas de fumée sans patinage, ni sur le petit glissement d’un pneu qui tire', () => {
    expect(smokeAfter(5, 0, 20).alive).toBe(0);
    expect(smokeAfter(5, 1.2, 20).alive).toBe(0);
  });

  test('la gomme chauffe d’abord, et plus elle glisse, plus elle fume', () => {
    expect(smokeAfter(0.1, 12).alive).toBe(0);
    const little = total(smokeAfter(1.5, 4));
    const much = total(smokeAfter(1.5, 14));
    expect(little).toBeGreaterThan(0);
    expect(much).toBeGreaterThan(little * 2);
  });

  test('une roue bloquée fume comme une roue qui patine', () => {
    expect(smokeAfter(1, -10, 12).alive).toBeGreaterThan(5);
  });

  test('l’adhérence retrouvée, la gomme refroidit et le nuage se dissipe', () => {
    const smoke = smokeAfter(2, 12);
    const hot = smoke.riseK;
    smokeAfter(0.3, 0, 0, smoke);
    expect(smoke.riseK).toBeLessThan(hot);
    smokeAfter(6, 0, 0, smoke);
    expect(smoke.alive).toBe(0);
  });

  test('la fumée reste dans l’air : à l’arrêt elle s’attarde derrière le pneu, en roulant la voiture la laisse', () => {
    const farthest = (smoke: TyreSmoke) => Math.min(...smoke.x.subarray(0, smoke.alive));
    const still = smokeAfter(1.5, 12);
    const rolling = smokeAfter(1.5, 12, 15);
    expect(farthest(still)).toBeGreaterThan(-4);
    expect(farthest(rolling)).toBeLessThan(-8);
    // Derrière la roue, jamais devant, et jamais sous le sol.
    for (let k = 0; k < still.alive; k++) {
      expect(still.x[k]).toBeLessThan(0.05);
      expect(still.y[k]).toBeGreaterThan(0);
    }
  });

  test('elle sort de l’essieu qui entraîne, des deux sur une quatre roues motrices', () => {
    const axles = (rear: boolean, front: boolean) => {
      const smoke = new TyreSmoke();
      smoke.rear = rear;
      smoke.front = front;
      smokeAfter(1.5, 12, 0, smoke);
      return [...new Set(smoke.front01.subarray(0, smoke.alive))].sort();
    };
    expect(axles(true, false)).toEqual([0]);
    expect(axles(false, true)).toEqual([1]);
    expect(axles(true, true)).toEqual([0, 1]);
  });

  test('un patinage sans fin tient dans sa mémoire', () => {
    const smoke = smokeAfter(20, 25);
    expect(smoke.alive).toBeLessThanOrEqual(MAX_PUFFS);
    for (let k = 0; k < smoke.alive; k++) expect(Number.isFinite(smoke.x[k] + smoke.y[k] + smoke.r[k])).toBe(true);
  });
});

test.describe('les flammes', () => {
  /** La plus longue flamme d'une détonation (m), et le temps qu'elle met à s'éteindre, à l'écran (s). */
  function burn(joules: number, speedMs = 0) {
    let length = 0;
    let lasted = 0;
    const flames = new ExhaustFlames();
    // Plusieurs détonations : leur taille varie un peu de l'une à l'autre.
    for (let n = 0; n < 12; n++) {
      flames.speedMs = speedMs;
      flames.burst(joules);
      let t = 0;
      do {
        flames.advance(FRAME);
        t += FRAME;
        for (let k = 0; k < flames.alive; k++) length = Math.max(length, flames.x[k]);
      } while (flames.alive > 0 && t < 5);
      lasted = Math.max(lasted, t);
    }
    return { length, lasted };
  }

  test('sans détonation, pas de flamme', () => {
    const flames = new ExhaustFlames();
    for (let i = 0; i < 60; i++) flames.advance(FRAME);
    expect(flames.alive).toBe(0);
    expect(flames.jet).toBe(0);
  });

  test('brève, longue d’un demi-mètre à un mètre, plus courte sur une ligne feutrée', () => {
    const open = burn(130);
    const quiet = burn(25);
    expect(open.length).toBeGreaterThan(0.5);
    expect(open.length).toBeLessThan(1.4);
    expect(quiet.length).toBeLessThan(open.length * 0.75);
    // Un dixième de seconde environ en vrai, `FLAME_SLOW` fois plus à l'écran.
    expect(open.lasted / FLAME_SLOW).toBeLessThan(0.2);
  });
});

const rf = (page: Page) => page.evaluate(() => {
  const { motion, telemetry } = (window as any).__revforge;
  return { puffs: motion.tyreSmoke.alive as number, bursts: motion.flames.bursts as number, slip: telemetry().slip as number, pops: telemetry().pops as number };
});

test('dans la page : un départ qui patine fume, et chaque détonation a sa flamme', async ({ page }) => {
  const errors: string[] = [];
  page.on('pageerror', (error) => errors.push(error.message));
  await page.goto('./?test');
  await expect(page.getByTestId('start')).toHaveText('Démarrer le moteur');
  // Une propulsion de cinq litres, sans antipatinage, ligne directe et détonations franches.
  const hash = await page.evaluate(() => {
    const { encodeConfig, config } = (window as any).__revforge;
    return encodeConfig({ ...config(), cylinders: 8, layout: 'v', displacementCc: 5000, boreMm: 92, exhaust: 'straight', pops: 'strong', drive: 'rear', startTemp: 'warm', tractionControl: 'off' });
  });
  await page.goto('about:blank');
  await page.goto(`./?test#m=${hash}`);
  await page.getByTestId('start').click();
  await expect.poll(() => page.evaluate(() => (window as any).__revforge.telemetry().rpm), { timeout: 10_000 }).toBeGreaterThan(500);
  expect((await rf(page)).puffs).toBe(0);
  await page.getByRole('button', { name: 'Conduite', exact: true }).click();
  await page.evaluate(() => (document.activeElement as HTMLElement | null)?.blur());
  await page.keyboard.down('Space');
  await expect.poll(() => rf(page).then((t) => t.puffs), { timeout: 8_000 }).toBeGreaterThan(5);
  await page.waitForTimeout(2500);
  const before = await rf(page);
  await page.keyboard.up('Space');
  await expect.poll(() => rf(page).then((t) => t.bursts), { timeout: 8_000 }).toBeGreaterThan(before.bursts);
  expect(errors).toEqual([]);
});

test('animations réduites : ni fumée ni flamme', async ({ page }) => {
  await page.emulateMedia({ reducedMotion: 'reduce' });
  await page.goto('./?test');
  await page.getByTestId('start').click();
  await expect.poll(() => page.evaluate(() => (window as any).__revforge.telemetry().rpm), { timeout: 10_000 }).toBeGreaterThan(500);
  const alive = await page.evaluate(async () => {
    const { motion } = (window as any).__revforge;
    motion.flames.burst(130);
    await new Promise((resolve) => setTimeout(resolve, 200));
    return motion.flames.alive + motion.tyreSmoke.alive;
  });
  expect(alive).toBe(0);
});
