// Les deux autres exemples web : la voiture entière dans le worklet (index.html) et le mode découplé (decoupled.html). Ils se chargent
// sans erreur et la voiture tourne. Navigateur muet.
import { expect, test } from '@playwright/test';

function watchErrors(page) {
  const errors = [];
  page.on('console', (message) => {
    if (message.type() === 'error') errors.push(message.text());
  });
  page.on('pageerror', (error) => errors.push(error.message));
  return errors;
}

test('l’exemple minimal démarre la voiture dans le worklet', async ({ page }) => {
  const errors = watchErrors(page);
  await page.goto('examples/web/index.html');
  await expect(page.locator('#preset option')).not.toHaveCount(0);
  await page.locator('#start').click();
  await expect(page.locator('#start')).toHaveText('Restart', { timeout: 30_000 });
  await expect.poll(async () => Number(await page.locator('#rpm').textContent()), { timeout: 30_000 }).toBeGreaterThan(400);
  expect(errors).toEqual([]);
});

test('l’exemple découplé fait rouler la physique dans la page et le son dans le worklet', async ({ page }) => {
  const errors = watchErrors(page);
  await page.goto('examples/web/decoupled.html');
  await page.locator('#start').click();
  await expect.poll(async () => (await page.locator('#readout').textContent()) ?? '', { timeout: 30_000 }).toMatch(/[1-9]\d* rpm/);
  expect(errors).toEqual([]);
});
