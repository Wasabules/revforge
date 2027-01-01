import { readFileSync } from 'node:fs';
import { expect, test, type Page } from '@playwright/test';
import { frPresets } from '../src/lib/locales/fr';
import { choisir, mesures, ouvrir } from './aide';

/* eslint-disable @typescript-eslint/no-explicit-any */

/** Les deux pages (le tableau de bord et les mesures), la galerie des préréglages et le lien vers le dépôt. */

const PRESETS: { id: string; inspiredBy?: string; category: string }[] = JSON.parse(readFileSync(new URL('../../presets/presets.json', import.meta.url), 'utf-8'));
const PRESET_CATEGORIES = [...readFileSync(new URL('../src/lib/config.ts', import.meta.url), 'utf-8').match(/PRESET_CATEGORIES = \[([^\]]*)\]/)![1].matchAll(/'(\w+)'/g)].map((found) => found[1]);
const REPOSITORY = 'https://github.com/Wasabules/revforge';
const telemetry = (page: Page) => page.evaluate(() => (window as any).__revforge.telemetry());

async function open(page: Page, query = '') {
  const errors: string[] = [];
  page.on('pageerror', (error) => errors.push(error.message));
  await page.goto(`./?test${query}`);
  await expect(page.getByTestId('start')).toHaveText('Démarrer le moteur');
  return errors;
}
const overflow = (page: Page) => page.evaluate(() => document.documentElement.scrollWidth - document.documentElement.clientWidth);

test('le tableau de bord ne garde que l’essentiel, et tient sur un écran d’ordinateur', async ({ page }) => {
  await page.setViewportSize({ width: 1440, height: 900 });
  await open(page);
  for (const id of ['gauge-speed', 'gauge-manifold', 'gauge-coolant', 'gauge-oil', 'power-curves', 'all-readings']) await expect(page.getByTestId(id)).toBeVisible();
  for (const id of ['gauge-collector', 'gauge-back', 'meter-level', 'conso', 'trends', 'charts-toggle', 'spec-sheet', 'readings-table']) await expect(page.getByTestId(id)).toHaveCount(0);
  for (const id of ['gauge-rpm', 'start', 'gauge-coolant', 'all-readings', 'engine-view']) {
    const box = (await page.getByTestId(id).boundingBox())!;
    expect(box.y + box.height, id).toBeLessThanOrEqual(900);
  }
});

test('la page des mesures montre tout, moteur en marche, et le bouton Précédent en revient sans changer de moteur', async ({ page }) => {
  const errors = await open(page);
  await page.getByTestId('start').click();
  await expect.poll(() => telemetry(page).then((t) => t.rpm), { timeout: 10_000 }).toBeGreaterThan(500);
  await page.getByTestId('all-readings').click();
  await expect(page.getByTestId('readings-page')).toBeVisible();
  expect(new URL(page.url()).searchParams.get('page')).toBe('readings');
  await expect(page.getByTestId('page-readings')).toHaveAttribute('aria-current', 'page');
  for (const id of ['gauge-collector', 'gauge-back', 'gauge-battery-sub', 'dynamics', 'conso', 'meter-level', 'trends', 'spec-sheet', 'readings-table']) await expect(page.getByTestId(id)).toHaveCount(1);
  // La voiture et le moteur ne se dessinent plus : cachés, et le poste de conduite reste.
  await expect(page.getByTestId('car-stage')).toBeHidden();
  await expect(page.getByTestId('gauge-rpm')).toBeVisible();
  // Le sommaire mène à chaque sujet, sans toucher à l'adresse qui porte le moteur.
  const before = await page.evaluate(() => location.href);
  await page.getByTestId('toc-values').click();
  await expect(page.getByTestId('readings-table')).toBeInViewport();
  await expect(page.getByTestId('toc-values')).toHaveAttribute('aria-current', 'true');
  expect(await page.evaluate(() => location.href)).toBe(before);
  // Un réglage changé ici est gardé en revenant : l'adresse d'avant ne ramène pas l'ancien moteur.
  await ouvrir(page, 'exhaust');
  await page.getByRole('button', { name: 'Ligne directe' }).click();
  await page.goBack();
  await expect(page.getByTestId('readings-page')).toHaveCount(0);
  await expect(page.getByTestId('car-stage')).toBeVisible();
  expect(await page.evaluate(() => (window as any).__revforge.config().exhaust)).toBe('straight');
  expect(await page.evaluate(() => location.hash)).toContain('.straight.');
  expect((await telemetry(page)).rpm).toBeGreaterThan(300);
  expect(errors).toEqual([]);
});

test('la page des mesures s’ouvre par son adresse, et la voiture se dessine quand on revient au tableau de bord', async ({ page }) => {
  const errors = await open(page, '&page=readings');
  await expect(page.getByTestId('readings-page')).toBeVisible();
  await expect(page.getByTestId('car-stage')).toHaveCount(0);
  await page.getByTestId('page-dashboard').click();
  await expect(page.getByTestId('car-stage')).toBeVisible();
  expect(page.url()).not.toContain('page=');
  expect(errors).toEqual([]);
});

test('la fiche technique dit le moteur monté, et ne montre que ce qu’il a', async ({ page }) => {
  await open(page, '&page=readings');
  const sheet = page.getByTestId('spec-sheet');
  await expect(sheet).toContainText('1-3-4-2');
  await expect(sheet).not.toContainText('Roue du turbo');
  await expect(sheet).not.toContainText('compresseur');
  await ouvrir(page, 'share');
  await page.getByTestId('preset-hot_hatch_turbo').click();
  await expect(sheet).toContainText('Roue du turbo');
  await page.getByTestId('preset-electric').click();
  await expect(sheet).not.toContainText('Ordre d’allumage');
  await expect(sheet).not.toContainText('Cylindrée');
  await expect(sheet).not.toContainText(/NaN|undefined|Infinity/);
});

test('la galerie : une carte par préréglage, rangée, avec la voiture connue dont il s’inspire s’il en cite une', async ({ page }) => {
  for (const preset of PRESETS) {
    if (preset.inspiredBy !== undefined) expect(preset.inspiredBy, preset.id).toBeTruthy();
    expect(PRESET_CATEGORIES, preset.id).toContain(preset.category);
  }
  await open(page);
  await ouvrir(page, 'share');
  const cards = page.getByTestId('presets').locator('button[data-testid^="preset-"]');
  await expect(cards).toHaveCount(PRESETS.length);
  await expect(page.getByTestId('presets').getByRole('heading')).toHaveCount(PRESET_CATEGORIES.length);
  for (const preset of PRESETS) {
    const card = page.getByTestId(`preset-${preset.id}`);
    await expect(card).toContainText(frPresets[preset.id].name);
    if (preset.inspiredBy) await expect(card).toContainText(`Inspiré de : ${preset.inspiredBy}`);
    else await expect(card).not.toContainText('Inspiré de');
  }
  // Un clic monte la voiture ; le volet reste ouvert, pour en écouter une autre.
  await page.getByTestId('preset-v12').click();
  await expect(page.getByTestId('preset-v12')).toHaveAttribute('aria-pressed', 'true');
  await expect(page.getByTestId('open-share-summary')).toHaveText(frPresets.v12.name);
  await expect(cards.and(page.locator('[aria-pressed="true"]'))).toHaveCount(1);
  await expect(page.getByTestId('panel-share')).toBeVisible();
  await expect(page.getByTestId('panel-share')).toContainText('aucun constructeur');
});

test('le dépôt est à un clic, en haut et en bas de page, sans rien dire d’où l’on vient', async ({ page }) => {
  await open(page);
  for (const id of ['source-link', 'source-footer']) {
    const link = page.getByTestId(id);
    await expect(link).toBeVisible();
    await expect(link).toHaveAttribute('href', REPOSITORY);
    await expect(link).toHaveAttribute('target', '_blank');
    await expect(link).toHaveAttribute('rel', /noopener/);
  }
});

test('le jeu en 3D est à un clic, en haut et en bas de page, dans la langue de la page', async ({ page }) => {
  await open(page);
  for (const id of ['game-link', 'game-footer']) {
    const link = page.getByTestId(id);
    await expect(link).toBeVisible();
    await expect(link).toHaveAttribute('href', 'https://wasabules.github.io/revforge-circuit/?lang=fr');
    await expect(link).toHaveAttribute('target', '_blank');
    await expect(link).toHaveAttribute('rel', /noopener/);
  }
});

test('la voiture montée se conduit dans le jeu en 3D, par son lien de partage, qui la rend telle quelle', async ({ page }) => {
  await open(page);
  await ouvrir(page, 'share');
  const play = page.getByTestId('play-car'), link = async () => new URL((await play.getAttribute('href'))!);
  for (const id of ['v12', 'iron_six_warhorse']) {
    await page.getByTestId(`preset-${id}`).click();
    await expect(page.getByTestId('preset')).toHaveAttribute('data-preset', id);
    const { origin, pathname, search, hash } = await link();
    expect(origin + pathname + search).toBe('https://wasabules.github.io/revforge-circuit/?lang=fr');
    expect(hash).toBe(new URL(page.url()).hash);
    expect(hash).toMatch(/^#m=\d+\./);
  }
  await expect(play).toHaveAttribute('target', '_blank');
  await expect(play).toHaveAttribute('rel', /noopener/);
  // Le jeu n'a pas de voiture électrique.
  await page.getByTestId('preset-electric').click();
  await expect(play).toHaveCount(0);
});

test('la page rechargée reconnaît son préréglage, et son lien garde tout ce qu’il écrit', async ({ page }) => {
  await open(page);
  await choisir(page, 'iron_six_warhorse');
  await page.reload();
  await expect(page.getByTestId('preset')).toHaveAttribute('data-preset', 'iron_six_warhorse');
  // Un préréglage qui dépasse les bornes des curseurs y serait ramené à la relecture : il ne se reconnaîtrait plus.
  const lost = await page.evaluate((presets) => {
    const { encodeConfig, decodeConfig } = (window as any).__revforge;
    const base = decodeConfig('4.inline.2000.84.6800.stock.natural.petrol.0.off.dump_valve');
    return presets.flatMap(({ id, name, description, inspiredBy, category, frontDiff, rearDiff, centerDiff, ...car }: any) => {
      void [name, description, inspiredBy, category, frontDiff, rearDiff, centerDiff];
      const back = decodeConfig(encodeConfig({ ...base, ...car }));
      // « 1.0 » et « 1 » sont le même rapport.
      if (car.boxRatios) car.boxRatios = car.boxRatios.split(',').map(Number).join(',');
      return Object.keys(car).filter((key) => back[key] !== car[key]).map((key) => `${id}.${key} : ${car[key]} → ${back[key]}`);
    });
  }, PRESETS as any[]);
  expect(lost).toEqual([]);
});

test('à la largeur d’un téléphone, ni les mesures ni la galerie ne débordent', async ({ page }) => {
  await page.setViewportSize({ width: 360, height: 780 });
  await open(page);
  await mesures(page);
  expect(await overflow(page)).toBeLessThanOrEqual(0);
  await ouvrir(page, 'share');
  const panel = await page.getByTestId('panel-share').evaluate((node) => node.scrollWidth - node.clientWidth);
  expect(panel).toBeLessThanOrEqual(0);
  const card = (await page.getByTestId('preset-city_14').boundingBox())!;
  expect(card.x + card.width).toBeLessThanOrEqual(360);
});

test('l’interrupteur de la vue de la voiture enlève le moteur et les fluides, et s’en souvient', async ({ page }) => {
  const errors = await open(page);
  const stage = page.getByTestId('car-stage');
  const button = page.getByTestId('car-inside');
  // Les noms sous la route : une pièce dessinée, un nom.
  const names = () => stage.locator('canvas').evaluate((canvas) => (canvas as unknown as { __labels: string[] }).__labels);
  await expect(button).toHaveAttribute('aria-pressed', 'true');
  await expect.poll(names).toContain('Silencieux');
  await button.click();
  await expect(button).toHaveAttribute('aria-pressed', 'false');
  await expect.poll(names).toEqual([]);
  // La voiture reste dessinée, et le choix tient au chargement suivant.
  const painted = () => stage.locator('canvas').evaluate((canvas: HTMLCanvasElement) => {
    const { data } = canvas.getContext('2d')!.getImageData(0, 0, canvas.width, canvas.height);
    let count = 0;
    for (let i = 3; i < data.length; i += 4) if (data[i] > 0) count++;
    return count;
  });
  expect(await painted()).toBeGreaterThan(5000);
  await page.reload();
  await expect(page.getByTestId('car-inside')).toHaveAttribute('aria-pressed', 'false');
  // Une moto, une électrique : rien ne manque, rien ne casse.
  for (const id of ['bike_four', 'electric', 'formula_v6']) {
    await choisir(page, id);
    await expect.poll(painted).toBeGreaterThan(5000);
    await expect.poll(names).toEqual([]);
  }
  await page.getByTestId('car-inside').click();
  await expect.poll(names).not.toEqual([]);
  expect(errors).toEqual([]);
});
