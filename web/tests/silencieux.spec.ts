import { expect, test } from '@playwright/test';
import { readFileSync } from 'node:fs';
import { ouvrir } from './aide';
import type { EngineConfig, Exhaust } from '../src/lib/config';
import { GasFlow } from '../src/lib/fluid';
import { LINE_SECTIONS, lineSections } from '../src/lib/fluidGas';
import { EXHAUST_LINES, hasMuffler, lengthensMuffler } from '../src/lib/exhaustLines';

/* eslint-disable @typescript-eslint/no-explicit-any */
const LINES = Object.keys(EXHAUST_LINES) as Exhaust[];
const SPORT4 = '4.inline.1998.82.7300.sport.natural.petrol.0.light.dump_valve~compact.1250.17.front.1';

test.describe('la taille du silencieux, sans navigateur', () => {
  test.skip(({ browserName }) => browserName !== 'chromium');

  test('seules les lignes qui ont un silencieux se règlent, et lui seul change', () => {
    expect(LINES.filter(hasMuffler).sort()).toEqual(['no_resonator', 'quiet', 'sport', 'stock', 'valved']);
    for (const exhaust of LINES) {
      const whole = LINE_SECTIONS[exhaust];
      expect(lineSections({ exhaust, mufflerPercent: 100 })).toBe(whole);
      if (!hasMuffler(exhaust)) continue;
      const large = lineSections({ exhaust, mufflerPercent: 200 });
      expect(large.length).toBe(whole.length);
      whole.forEach((section, i) => {
        const volume = section.length * section.area;
        expect(large[i].length * large[i].area, `${exhaust}, tronçon ${i}`).toBeCloseTo(section.kind === 'muffler' ? volume * 2 : volume, 9);
        // Une garniture s'allonge, des chambres s'élargissent.
        if (section.kind === 'muffler') expect(large[i].length > section.length).toBe(lengthensMuffler(exhaust));
      });
    }
  });

  test('ce qui s\'allonge à l\'écran s\'allonge dans le son', () => {
    // `withMuffler` allonge un tronçon garni ou dans sa boîte, élargit les autres : les lignes d'exhaust_line.cpp, tronçon par tronçon.
    const source = readFileSync(new URL('../../core/src/exhaust_line.cpp', import.meta.url), 'utf-8');
    expect(/if \(s\.scatter > 0\.0\) \(s\.fibre > 0\.0 \|\| s\.can > 0\.0 \? s\.length : s\.area\) \*= size;/.test(source)).toBe(true);
  });

  test('un gros silencieux ne ralentit pas le gaz à l\'écran', () => {
    const config = {
      cylinders: 4, layout: 'inline', displacementCc: 2000, boreMm: 84, redlineRpm: 6800, exhaust: 'sport', aspiration: 'natural', fuel: 'petrol', multiplier: 0, pops: 'off',
      turboRelease: 'dump_valve', boostBar: 1, turboSize: 'medium', turboPipeMm: 400, electric: false, body: 'compact', massKg: 1350, rimInch: 18, drive: 'front', mufflerPercent: 200,
    } as EngineConfig;
    const gas = new GasFlow();
    gas.configure(config, [1, 3, 4, 2]);
    let cycle = 0;
    let cost = Infinity;
    for (let f = 0; f < 900; f++) {
      const turns = (5500 / 120) * (1 / 720);
      gas.wantChambers = true;
      gas.advance(1 / 720, cycle, turns, { rpm: 5500, load: 1, boost: 0, release: 0, burning: true, heat: 0.7, compressorRatio: 1, compressorOutK: 293, wastegate: 0 });
      cycle = (cycle + turns) % 1;
      cost = Math.min(cost, gas.costMs);
    }
    expect(cost).toBeLessThan(12);
  });
});

test.describe('la taille du silencieux, sur la page', () => {
  test.skip(({ browserName }) => browserName !== 'chromium');

  test('le curseur se résume sur le bouton, tient dans le lien, change la ligne et disparaît sans silencieux', async ({ page }) => {
    await page.goto(`./?test#m=${SPORT4}`);
    await expect(page.getByTestId('start')).toHaveText('Démarrer le moteur');
    const summary = page.getByTestId('open-exhaust-summary');
    await expect(summary).not.toContainText('silencieux');
    /** Ce que la ligne laisse passer, somme des carrés de sa réponse : un silencieux plus gros en retient plus. */
    const through = () => page.evaluate(() => {
      const r = (window as any).__revforge;
      return (r.engine.lineImpulse(r.config()) as Float32Array).reduce((sum, x) => sum + x * x, 0);
    });
    const whole = await through();
    await ouvrir(page, 'exhaust');
    const slider = page.getByRole('slider', { name: 'Taille du silencieux' });
    await expect(slider).toHaveValue('100');
    await slider.fill('180');
    await slider.dispatchEvent('change');
    await expect(summary).toContainText('silencieux 180 %');
    await expect.poll(() => page.url()).toContain('muf=180');
    expect(await through()).toBeLessThan(whole * 0.9);
    const other = await page.context().newPage();
    await other.goto(page.url());
    await expect(other.getByTestId('open-exhaust-summary')).toContainText('silencieux 180 %');
    await other.close();

    const panel = page.getByTestId('panel-exhaust');
    await panel.getByRole('button', { name: 'Ligne directe', exact: true }).click();
    await expect(slider).toHaveCount(0);
    await expect(summary).not.toContainText('silencieux');
    await panel.getByRole('button', { name: 'D\'origine', exact: true }).first().click();
    await expect(slider).toHaveValue('180');
  });
});
