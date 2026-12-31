import { readFileSync } from 'node:fs';
import { expect, test, type Page } from '@playwright/test';
import { engineLayout } from '../src/lib/engineLayout';
import type { EngineConfig } from '../src/lib/config';
import { ouvrir } from './aide';

/* eslint-disable @typescript-eslint/no-explicit-any */

// Le mélange pauvre, la préchambre et le débit d'essence limité (« Le mélange pauvre et la préchambre » dans docs/modele.md).

const NA = '4.inline.2000.84.6800.stock.natural.petrol.0.off.dump_valve~compact.1350.18.front.1';
const DIESEL = '4.inline.2000.85.4500.stock.turbo.diesel.0.off.dump_valve~compact.1350.18.front.1';
const ROTARY = '2.rotary.1308.84.9000.stock.natural.petrol.0.off.dump_valve~coupe.1300.18.rear.1';

async function open(page: Page, hash: string) {
  const errors: string[] = [];
  page.on('pageerror', (error) => errors.push(error.message));
  page.on('console', (message) => message.type() === 'error' && errors.push(message.text()));
  await page.goto('about:blank');
  await page.goto(`./?test#m=${hash}`);
  await expect(page.getByTestId('start')).toHaveText('Démarrer le moteur');
  return errors;
}

const config = (page: Page): Promise<EngineConfig> => page.evaluate(() => (window as any).__revforge.config());

test('les limites d’allumage du site sont celles du C++', async ({ page }) => {
  const source = readFileSync(new URL('../../core/src/lean_burn.cpp', import.meta.url), 'utf-8');
  const constant = (name: string) => Number(new RegExp(`constexpr double ${name} = ([\\d.]+)`).exec(source)![1]);
  await open(page, NA);
  // Un mélange plus pauvre que ce que l'allumage enflamme revient à sa limite.
  const limits = await page.evaluate(() => {
    const { config, decodeConfig, encodeConfig } = (window as any).__revforge;
    return ['none', 'passive', 'active'].map((prechamber) => decodeConfig(encodeConfig({ ...config(), prechamber, leanLambda: 2.3 })).leanLambda);
  });
  expect(limits).toEqual([constant('kPlugLimit'), constant('kPassiveLimit'), constant('kActiveLimit')]);
});

test('à 19 000 tr/min, les cornets dessinés passent à la première demi-période, comme ceux du son', () => {
  const source = readFileSync(new URL('../../core/src/air_filter.cpp', import.meta.url), 'utf-8');
  const constant = (name: string) => Number(new RegExp(`constexpr double ${name} = ([\\d.]+)`).exec(source)![1]);
  const stack = (redlineRpm: number) => {
    const c = { cylinders: 10, layout: 'v', displacementCc: 3000, boreMm: 95, redlineRpm, aspiration: 'natural', fuel: 'petrol', airFilter: 'stacks', body: 'formula', exhaust: 'open' } as unknown as EngineConfig;
    return engineLayout(c).stackMm;
  };
  const tuned = (peak: number, redline: number) => 1000 * ((343 * 25) / (4 * peak * 0.72 * redline) - 0.61 * 0.25 * 0.095);
  expect(stack(9000)).toBeCloseTo(tuned(constant('kFirstPeak'), 9000), 3);
  expect(stack(19000)).toBeCloseTo(tuned(constant('kEarlyPeak'), 19000), 3);
  expect(stack(19000)).toBeGreaterThan(1000 * constant('kShortestStackM'));
});

test('la préchambre ouvre le curseur du mélange pauvre, et la bougie l’y ramène', async ({ page }) => {
  const errors = await open(page, NA);
  await ouvrir(page, 'engine');
  const panel = page.getByTestId('panel-engine');
  await panel.getByTestId('lean').getByText('Monté', { exact: true }).click();
  const slider = panel.getByTestId('lean').locator('input[type="range"]');
  await expect(slider).toHaveAttribute('max', '1.4');
  await panel.getByTestId('prechamber').getByText('Préchambre alimentée').click();
  await expect(slider).toHaveAttribute('max', '2.3');
  await slider.fill('2.2');
  await expect.poll(async () => (await config(page)).leanLambda).toBe(2.2);
  await expect(page.getByTestId('open-engine')).toContainText('préchambre alimentée');
  await expect(page.getByTestId('open-engine')).toContainText('mélange pauvre λ 2,20');
  await panel.getByTestId('prechamber').getByText('Bougie', { exact: true }).click();
  await expect.poll(async () => (await config(page)).leanLambda).toBe(1.4);
  // Le débit limité, puis le régime où il s'ouvre en entier.
  await expect(panel.getByTestId('fuel-flow-rpm')).toHaveCount(0);
  await panel.getByTestId('fuel-flow').getByText('Monté', { exact: true }).click();
  await expect(panel.getByTestId('fuel-flow-rpm')).toBeVisible();
  await expect(page.getByTestId('open-engine')).toContainText('100 kg/h au plus');
  expect(errors).toEqual([]);
});

test('ni diesel, ni carburateur ; un rotatif n’a pas de préchambre', async ({ page }) => {
  for (const [hash, prechamber, lean, flow] of [
    [NA, 1, 1, 1],
    [DIESEL, 0, 0, 1],
    [ROTARY, 0, 1, 1],
    [`${NA}_front_standard_single_medium_roots_off_400_dohc_stock_single`, 0, 0, 0],
  ] as const) {
    await open(page, hash);
    await ouvrir(page, 'engine');
    const panel = page.getByTestId('panel-engine');
    await expect(panel.getByTestId('prechamber'), hash).toHaveCount(prechamber);
    await expect(panel.getByTestId('lean'), hash).toHaveCount(lean);
    await expect(panel.getByTestId('fuel-flow'), hash).toHaveCount(flow);
  }
});

test('la Formule 1 V6 annonce son mélange pauvre et ses 100 kg/h', async ({ page }) => {
  const errors = await open(page, NA);
  await ouvrir(page, 'share');
  await page.getByTestId('preset').selectOption('formula_v6');
  await expect.poll(async () => (await config(page)).fuelFlowKgH).toBe(100);
  const button = page.getByTestId('open-engine');
  for (const part of ['préchambre', 'mélange pauvre λ 1,40', '100 kg/h au plus']) await expect(button).toContainText(part);
  expect(errors).toEqual([]);
});
