// La piste d'essai (examples/web/track.html) : elle se charge sans erreur, la voiture avance et tourne sous une commande imposée, du
// son sort (navigateur muet : on le mesure avant la sortie), les surcouches de la physique s'affichent, les revêtements de la scène sont
// ceux de la physique, et ses textes existent dans les deux langues. Ce que coûte chaque image est écrit dans le rapport.
import { expect, test } from '@playwright/test';

/** Les erreurs de la page : la console et les exceptions. */
function watchErrors(page) {
  const errors = [];
  page.on('console', (message) => {
    if (message.type() === 'error') errors.push(message.text());
  });
  page.on('pageerror', (error) => errors.push(error.message));
  return errors;
}

async function openTrack(page, lang = 'en') {
  await page.addInitScript((l) => localStorage.setItem('revforge.lang', l), lang);
  await page.goto('examples/web/track.html');
  await page.waitForFunction(() => window.__track !== undefined, null, { timeout: 60_000 });
  await expect(page.locator('#loading')).toBeHidden();
}

/** Une commande imposée, en fonction du temps depuis qu'on la pose (s). */
async function script(page, steps) {
  await page.evaluate((list) => {
    const start = performance.now();
    window.__track.setScript(() => {
      const t = (performance.now() - start) / 1000;
      const step = list.find((s) => t < s.until) ?? list[list.length - 1];
      return step;
    });
  }, steps);
}

test('la piste se charge, la voiture avance et tourne sous une commande, le son sort, la physique s’affiche', async ({ page }, info) => {
  const errors = watchErrors(page);
  await openTrack(page);
  // Le premier geste lance le son.
  await page.locator('#start-sound').click();
  await expect(page.locator('#start-sound')).toBeHidden({ timeout: 20_000 });

  const before = await page.evaluate(() => window.__track.state());
  await script(page, [{ until: 1e9, throttle: 0.8, steer: 0 }]);
  await page.waitForFunction(() => window.__track.state().speedKmh > 25, null, { timeout: 60_000 });
  const straight = await page.evaluate(() => window.__track.state());
  expect(straight.position[0] - before.position[0]).toBeGreaterThan(5);
  expect(straight.gear).toBeGreaterThanOrEqual(1);
  expect(straight.rpm).toBeGreaterThan(1000);

  // À gauche : le volant, puis le cap.
  await script(page, [{ until: 1e9, throttle: 0.4, steer: 0.8 }]);
  await page.waitForFunction((h) => window.__track.state().heading - h > 0.4, straight.heading, { timeout: 60_000 });
  expect((await page.evaluate(() => window.__track.state())).steeringWheelRad).toBeGreaterThan(0.2);

  // Du son, avant la sortie (le navigateur est muet).
  await page.waitForFunction(() => window.__track.soundRms() > 1e-3, null, { timeout: 30_000 });

  // « Voir la physique » : le panneau se dessine sur la surcouche.
  await page.locator('#physics').check();
  expect(await page.evaluate(() => window.__track.overlayVisible())).toBe(true);
  await page.waitForTimeout(500);
  const painted = await page.evaluate(() => {
    const canvas = document.getElementById('overlay');
    const ctx = canvas.getContext('2d');
    const { data } = ctx.getImageData(Math.round(canvas.width * 0.85), Math.round(canvas.height * 0.3), 20, 20);
    let opaque = 0;
    for (let i = 3; i < data.length; i += 4) if (data[i] > 100) opaque++;
    return opaque;
  });
  expect(painted).toBeGreaterThan(300);

  // Les caméras : chacune se pose, la physique continue.
  for (const mode of ['cabin', 'trackside', 'orbit', 'chase']) {
    await page.locator(`[data-camera=${mode}]`).click();
    await expect(page.locator(`[data-camera=${mode}]`)).toHaveAttribute('aria-pressed', 'true');
  }

  // Ce que coûte une image : la physique par image de 60 Hz, le rendu, le son dans le worklet.
  await page.waitForTimeout(2500);
  const perf = await page.evaluate(() => window.__track.perf());
  info.annotations.push({ type: 'coût', description: JSON.stringify(perf) });
  console.log(`[${info.project.name}] coût : ${JSON.stringify(perf)}`);
  expect(perf.physicsMs).toBeLessThan(4);
  expect(perf.sound).not.toBeNull();
  expect(errors).toEqual([]);
});

test('les revêtements sous les roues sont ceux de la scène : vibreur, gravier, herbe', async ({ page }) => {
  const errors = watchErrors(page);
  await openTrack(page);
  await page.evaluate(() => window.__track.goto('surfaces'));
  await script(page, [{ until: 1e9, throttle: 0.55, steer: 0 }]);
  const seen = await page.evaluate(
    () =>
      new Promise((resolve) => {
        const seen = new Set();
        const timer = setInterval(() => {
          for (const s of window.__track.state().surfaces) seen.add(s);
          if (['kerb', 'gravel', 'grass'].every((g) => seen.has(g)) || window.__track.state().position[0] > 100) {
            clearInterval(timer);
            resolve([...seen]);
          }
        }, 50);
      }),
  );
  expect(seen).toEqual(expect.arrayContaining(['asphalt', 'kerb', 'gravel', 'grass']));
  await expect(page.locator('#surface')).not.toBeEmpty();
  expect(errors).toEqual([]);
});

test('la manette : la gâchette accélère, le stick braque, RB et LB passent les rapports en manuelle', async ({ page }) => {
  const errors = watchErrors(page);
  // Une manette de la disposition standard, simulée : l'API Gamepad est lue à chaque image.
  await page.addInitScript(() => {
    const pad = { index: 0, id: 'essai', connected: true, mapping: 'standard', axes: [0, 0, 0, 0], buttons: Array.from({ length: 17 }, () => ({ value: 0, pressed: false })) };
    window.__pad = pad;
    navigator.getGamepads = () => [pad];
  });
  await openTrack(page);
  await page.evaluate(() => {
    window.__pad.buttons[7] = { value: 0.7, pressed: true };
  });
  await page.waitForFunction(() => window.__track.state().speedKmh > 20, null, { timeout: 60_000 });
  const before = await page.evaluate(() => window.__track.state().heading);
  await page.evaluate(() => {
    window.__pad.axes[0] = -0.8;
  });
  await page.waitForFunction((h) => window.__track.state().heading - h > 0.3, before, { timeout: 60_000 });
  // La boîte manuelle : RB monte d'un rapport.
  await page.locator('#gearbox').selectOption('manual');
  const gear = await page.evaluate(() => window.__track.state().gear);
  await page.evaluate(() => {
    window.__pad.buttons[5] = { value: 1, pressed: true };
  });
  await page.waitForTimeout(300);
  await page.evaluate(() => {
    window.__pad.buttons[5] = { value: 0, pressed: false };
  });
  await page.waitForFunction((g) => window.__track.state().gear === g + 1, gear, { timeout: 20_000 });
  await expect(page.locator('#pad')).toBeVisible();
  expect(errors).toEqual([]);
});

test('les textes sont en anglais par défaut, en français au choix, avec les mêmes clés', async ({ page }) => {
  await openTrack(page);
  await expect(page.locator('#panel h1')).toHaveText('Revforge test track');
  const keys = await page.evaluate(async () => (await import('./track/i18n.js')).KEYS);
  expect(keys.fr.toSorted()).toEqual(keys.en.toSorted());
  await page.locator('#lang').click();
  await expect(page.locator('#panel h1')).toHaveText('Piste d’essai Revforge'.replace('’', "'"));
  await expect(page.locator('[data-camera=cabin]')).toHaveText('Habitacle');
  await expect(page.locator('#preset option[value=city_14]')).toHaveText('Citadine 1.4');
  expect(await page.evaluate(() => localStorage.getItem('revforge.lang'))).toBe('fr');
});

test('le clavier : une touche tenue braque de plus en plus, le volant revient au centre une fois lâchée', async ({ page }) => {
  const errors = watchErrors(page);
  await openTrack(page);
  await page.keyboard.down('ArrowUp');
  await page.waitForFunction(() => window.__track.state().speedKmh > 35, null, { timeout: 60_000 });
  await page.keyboard.down('ArrowLeft');
  // La touche brute va aux aides : le volant braque à gauche et continue, loin de la butée (un peu plus de 500°, 8,9 rad).
  await page.waitForFunction(() => window.__track.state().steeringWheelRad > 0.3, null, { timeout: 20_000 });
  await page.waitForFunction(() => window.__track.state().steeringWheelRad > 0.9, null, { timeout: 20_000 });
  const held = await page.evaluate(() => window.__track.state());
  expect(held.steeringWheelRad).toBeLessThan(6);
  await page.keyboard.up('ArrowLeft');
  await page.waitForFunction(() => Math.abs(window.__track.state().steeringWheelRad) < 0.02, null, { timeout: 20_000 });
  await page.keyboard.up('ArrowUp');
  expect(errors).toEqual([]);
});

test('le scooter : il part sans qu\'on passe un rapport, et penche', async ({ page }, info) => {
  const errors = watchErrors(page);
  await openTrack(page);
  await page.locator('#preset').selectOption('scooter_50');
  await page.keyboard.down('ArrowUp');
  await page.waitForFunction(() => window.__track.state().speedKmh > 25, null, { timeout: 60_000 });
  await page.keyboard.down('ArrowLeft');
  await page.waitForFunction(() => window.__track.state().lean > 0.15, null, { timeout: 30_000 });
  await page.screenshot({ path: info.outputPath('scooter.png') });
  const riding = await page.evaluate(() => window.__track.state());
  expect(riding.loads[1]).toBe(0);
  expect(riding.loads[3]).toBe(0);
  await page.keyboard.up('ArrowLeft');
  await page.keyboard.up('ArrowUp');
  expect(errors).toEqual([]);
});

test('la moto et la monoplace : leurs formes à elles, et la moto penche', async ({ page }, info) => {
  const errors = watchErrors(page);
  await openTrack(page);
  await page.locator('#preset').selectOption('bike_four');
  await page.keyboard.down('ArrowUp');
  await page.waitForFunction(() => window.__track.state().speedKmh > 40, null, { timeout: 60_000 });
  await page.keyboard.down('ArrowLeft');
  // Elle se couche à gauche, et les contacts droits n'existent pas.
  await page.waitForFunction(() => window.__track.state().lean > 0.25, null, { timeout: 30_000 });
  await page.screenshot({ path: info.outputPath('moto.png') });
  const riding = await page.evaluate(() => window.__track.state());
  expect(riding.loads[1]).toBe(0);
  expect(riding.loads[3]).toBe(0);
  await page.keyboard.up('ArrowLeft');
  await page.keyboard.up('ArrowUp');
  await page.locator('#preset').selectOption('formula_v6');
  await page.waitForFunction(() => window.__track.state().loads.every((n) => n > 500), null, { timeout: 30_000 });
  await page.waitForTimeout(500);
  await page.screenshot({ path: info.outputPath('monoplace.png') });
  expect(await page.evaluate(() => window.__track.state().lean)).toBeNull();
  expect(errors).toEqual([]);
});
