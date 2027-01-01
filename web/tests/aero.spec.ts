import { expect, test, type Page } from '@playwright/test';
import { ouvrir } from './aide';

/* eslint-disable @typescript-eslint/no-explicit-any */

/** La traînée et l'appui de la voiture, réglables : 0 garde ceux de la carrosserie, et le lien d'avant ne change pas. */
const BASE = '4.inline.2000.84.6800.stock.natural.petrol.0.off.dump_valve~compact.1350.18.front.1';

async function open(page: Page, hash = BASE) {
  const errors: string[] = [];
  page.on('pageerror', (error) => errors.push(error.message));
  page.on('console', (message) => message.type() === 'error' && errors.push(message.text()));
  await page.goto('about:blank');
  await page.goto(`./?test#m=${hash}`);
  await expect(page.getByTestId('start')).toHaveText('Démarrer le moteur');
  return errors;
}
const link = (page: Page) => page.evaluate(() => decodeURIComponent(location.hash.replace(/^#m=/, '')));

test('une traînée réglée change la fiche, le résumé et le lien, et se relit', async ({ page }) => {
  const errors = await open(page);
  const summary = page.getByTestId('open-car-summary');
  await expect(summary).not.toContainText('aérodynamique');
  await ouvrir(page, 'car');
  await page.getByTestId('panel-car').getByTestId('drag-area').getByRole('button', { name: 'Réglé' }).click();
  await expect(summary).toContainText('aérodynamique revue');
  const shared = await link(page);
  expect(shared.split('~')[1]).toMatch(/_touring_0\.5_0$/);

  await open(page, shared);
  await expect(page.getByTestId('open-car-summary')).toContainText('aérodynamique revue');
  expect(await link(page)).toBe(shared);
  expect(errors).toEqual([]);
});

test('le lien garde les deux réglages, ramène dans les bornes ce qui en sort, et ne grandit pas sans eux', async ({ page }) => {
  await open(page);
  const result = await page.evaluate(() => {
    const { encodeConfig, decodeConfig, config } = (window as any).__revforge;
    const start = config(), plain = encodeConfig(start), tuned = encodeConfig({ ...start, dragArea: 0.46, downforceArea: 0.3, tyre: 'semislick' });
    const wild = decodeConfig(tuned.replace('_0.46_0.3', '_99_-3'));
    const back = decodeConfig(tuned);
    return { plain, back: [back.dragArea, back.downforceArea, back.tyre], wild: [wild.dragArea, wild.downforceArea], bare: [decodeConfig(plain).dragArea, decodeConfig(plain).downforceArea] };
  });
  expect(result.back).toEqual([0.46, 0.3, 'semislick']);
  expect(result.wild).toEqual([2, 0]);
  expect(result.bare).toEqual([0, 0]);
  expect(result.plain).not.toContain('touring');
});
