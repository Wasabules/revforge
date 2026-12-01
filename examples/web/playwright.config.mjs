// Les essais des exemples web (examples/web/tests), à part de ceux du site : ils servent le dépôt tel quel, comme en local, et
// chargent le paquet et three.js depuis packages/revforge et web/node_modules. Le son est toujours muet.
// Depuis web/ (où est installé Playwright) : npx playwright test -c ../examples/web/playwright.config.mjs
// Le port : REVFORGE_PW_PORT (4175 par défaut), un serveur déjà lancé dessus est réutilisé.
import { Module } from 'node:module';
import { delimiter } from 'node:path';
import { fileURLToPath } from 'node:url';

const PORT = process.env.REVFORGE_PW_PORT ?? '4175';
const root = fileURLToPath(new URL('../..', import.meta.url));
// Les spécifications importent @playwright/test, installé dans web/ : ce processus et ceux qui exécutent les essais le trouvent par
// NODE_PATH (les seconds en héritent ; le premier relit ses chemins).
process.env.NODE_PATH = [fileURLToPath(new URL('../../web/node_modules', import.meta.url)), process.env.NODE_PATH].filter(Boolean).join(delimiter);
Module._initPaths?.();

export default {
  testDir: 'tests',
  timeout: 120_000,
  fullyParallel: false,
  workers: 1,
  use: { baseURL: `http://127.0.0.1:${PORT}/` },
  projects: [
    { name: 'chromium', use: { browserName: 'chromium', viewport: { width: 1280, height: 800 }, launchOptions: { args: ['--autoplay-policy=no-user-gesture-required', '--mute-audio', '--enable-unsafe-swiftshader'] } } },
    // Une fenêtre sur un écran virtuel en CI, comme pour le site (web/playwright.config.ts) : sans elle, pas de WebGL sans carte graphique.
    { name: 'firefox', use: { browserName: 'firefox', headless: process.env.REVFORGE_FIREFOX_WINDOW !== '1', viewport: { width: 1280, height: 800 }, launchOptions: { firefoxUserPrefs: { 'media.volume_scale': '0.0', 'media.autoplay.default': 0 } } } },
  ],
  webServer: {
    command: `python3 -m http.server ${PORT} --bind 127.0.0.1 --directory "${root}"`,
    url: `http://127.0.0.1:${PORT}/examples/web/track.html`,
    reuseExistingServer: true,
  },
};
