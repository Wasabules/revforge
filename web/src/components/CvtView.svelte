<script lang="ts">
  import { onMount, tick } from 'svelte';
  import { animate, fit, readTheme, type Theme } from '../lib/canvas';
  import { cvtAnchors, CvtMotion, cvtLayout, newCvtFrame, primaryRadius, type CvtAnchor, type CvtLayout } from '../lib/cvtModel';
  import { CvtPainter, drawRatioGauge } from '../lib/cvtPaint2d';
  import type { CvtScene } from '../lib/cvtScene';
  import { gearLabel, type BoxSpec, type Telemetry } from '../lib/engine';
  import { fixed, speedLabel, t, whole } from '../lib/i18n.svelte';
  import { SLOW_MOTION, type Motion } from '../lib/motion';
  import type { EngineConfig } from '../lib/config';
  import { createStage3D, probeWebGL2, type Stage3D } from '../lib/render3d';

  interface Props {
    config: EngineConfig;
    telemetry: Telemetry;
    motion: Motion;
    /** Le ralenti des animations : la légende le suit. */
    slow?: number;
    box: BoxSpec;
  }
  let { config, telemetry, motion, box, slow = SLOW_MOTION }: Props = $props();

  /** Le même choix que la vue des autres boîtes. */
  const STORED_MODE = 'revforge.boxView';
  const REBUILD_EVERY_MS = 120;
  const SOFTWARE_RATIO = 0.7;

  let overlay: HTMLCanvasElement;
  let glCanvas = $state() as HTMLCanvasElement;

  function storedMode(): string | null {
    try {
      return localStorage.getItem(STORED_MODE);
    } catch {
      return null;
    }
  }

  const has3d = probeWebGL2().available;
  let mode = $state<'2d' | '3d'>(has3d && storedMode() !== '2d' ? '3d' : '2d');
  let labels = $state(false);
  let lost = $state(false);
  let glGeneration = $state(0);
  let hover = -1;

  // La vue n'est montée que pour une CVT ; le temps qu'une autre boîte la remplace, elle garde la dernière.
  let layout: CvtLayout = cvtLayout(box)!;
  let kin = new CvtMotion(layout);
  let painter = new CvtPainter(layout);
  let anchors: CvtAnchor[] = cvtAnchors(layout, kin.path, []);
  const frame = newCvtFrame();
  let builtBox = box;
  let builtKey = JSON.stringify(box);
  let lastBuild = 0;

  let stage: Stage3D | null = null;
  let scene: CvtScene | null = null;
  let SceneClass: typeof CvtScene | null = null;
  let starting = false;
  let destroyed = false;
  let skipped = false;
  const projected = new Float64Array(3);
  const point = { x: 0, y: 0 };

  function rebuild() {
    const next = cvtLayout(box);
    if (!next) return;
    const ratio = kin.ratio;
    layout = next;
    kin = new CvtMotion(layout);
    kin.ratio = Math.min(Math.max(ratio, layout.cvt.high), layout.cvt.low);
    painter = new CvtPainter(layout);
    anchors = cvtAnchors(layout, kin.path, []);
    buildScene();
  }

  function buildScene() {
    if (!stage || !SceneClass) return;
    scene?.dispose();
    scene = new SceneClass(stage, layout, kin);
  }

  async function start3d() {
    if (starting || stage || destroyed) return;
    starting = true;
    await tick();
    const [created, module] = await Promise.all([
      createStage3D(glCanvas, { maxRatio: probeWebGL2().software ? SOFTWARE_RATIO : 2, onLost: () => (lost = true), onRestored: () => (lost = false) }),
      import('../lib/cvtScene').catch(() => null),
    ]);
    starting = false;
    if (destroyed || mode !== '3d') {
      created?.dispose();
      return;
    }
    if (!created || !module) {
      created?.dispose();
      mode = '2d';
      return;
    }
    stage = created;
    SceneClass = module.CvtScene;
    buildScene();
  }

  function stop3d() {
    scene?.dispose();
    scene = null;
    if (stage) {
      stage.dispose();
      // Un canvas dont on a rendu le contexte n'en obtient plus : il en faut un neuf pour revenir à la 3D.
      glGeneration++;
    }
    stage = null;
    lost = false;
  }

  function choose(next: '2d' | '3d') {
    if (next === mode) return;
    mode = next;
    try {
      localStorage.setItem(STORED_MODE, next);
    } catch {
      // Le choix vaudra pour cette visite.
    }
    if (next === '3d') void start3d();
    else stop3d();
  }

  /** Les essais lisent la vue par ici. */
  function publish() {
    if (typeof location === 'undefined' || !location.search.includes('test')) return;
    (window as unknown as Record<string, unknown>).__revforgeCvt = {
      get layout() { return layout; },
      get kin() { return kin; },
      get mode() { return mode; },
      get stage() { return stage; },
      get scene() { return scene; },
      get triangles() { return scene?.triangles ?? 0; },
    };
  }

  const simulated = $derived(box.gears.map((g) => g.ratio));
  const text = $derived({ section: t('cvt.view.section'), face: t('cvt.view.face'), high: t('cvt.view.long'), low: t('cvt.view.short') });

  function draw(seconds: number, now: number) {
    motion.update(now, telemetry, config);
    if (box !== builtBox && now - lastBuild > REBUILD_EVERY_MS) {
      lastBuild = now;
      builtBox = box;
      const key = JSON.stringify(box);
      if (key !== builtKey) {
        builtKey = key;
        rebuild();
      }
    }
    // En marche arrière, un train épicycloïdal inverse la poulie primaire : tout le variateur tourne à l'envers.
    frame.inputRpm = telemetry.gear < 0 ? -motion.inputRpm : motion.inputRpm;
    frame.ratio = telemetry.cvtRatio;
    frame.step = telemetry.cvtStep;
    frame.clampBar = telemetry.cvtClampBar;
    frame.slipMs = telemetry.cvtSlipMs;
    frame.torqueNm = motion.clutchTorque;
    frame.slow = motion.slow;
    frame.frozen = motion.reduced;
    kin.update(frame, seconds);
    cvtAnchors(layout, kin.path, anchors);
    const theme = readTheme(overlay);
    const { ctx, width, height } = fit(overlay);
    if (width === 0 || height === 0) return;
    if (mode === '3d' && stage && scene && !stage.lost) {
      stage.setTheme(theme);
      // Rendu logiciel : une image sur deux, et la page respire.
      skipped = stage.software && !skipped;
      if (!skipped) {
        scene.setTheme(theme);
        scene.update(motion.flywheelTotal);
        stage.render();
      }
      drawRatioGauge(ctx, theme, layout, kin.ratio, telemetry.cvtStep, simulated, width, height, text);
    } else {
      painter.draw(ctx, theme, kin, telemetry.cvtStep, simulated, width, height, text);
    }
    drawNames(ctx, theme, width, height);
    drawStatus(ctx, theme, width);
  }

  /** La courroie qui glisse, ou cassée : ce qu'on ne voit pas d'un coup d'œil sur les pièces. */
  function drawStatus(ctx: CanvasRenderingContext2D, theme: Theme, width: number) {
    const slipping = telemetry.cvtSlipMs > 0.3;
    if (!slipping && !telemetry.boxBroken) return;
    ctx.font = '12px "Inter Tight", system-ui, sans-serif';
    ctx.textAlign = 'left';
    ctx.fillStyle = theme.danger;
    ctx.fillText(telemetry.boxBroken ? t('cvt.view.broken') : t('cvt.view.slipping', { speed: fixed(telemetry.cvtSlipMs, 1) }), 10, mode === '3d' ? 18 : 30, width - 20);
  }

  function anchorAt(anchor: CvtAnchor): boolean {
    if (mode === '3d' && stage && !stage.lost) {
      stage.project(projected, anchor.x, anchor.v, -anchor.u);
      point.x = projected[0] * overlay.clientWidth;
      point.y = projected[1] * overlay.clientHeight;
      return projected[2] >= 1;
    }
    return painter.anchorAt(anchor, point);
  }

  /** Les noms : ceux qu'on a demandés, ou celui que touche le pointeur. Aucun ne cache le précédent. */
  const placed = new Float64Array(36);
  function drawNames(ctx: CanvasRenderingContext2D, theme: Theme, width: number, height: number) {
    ctx.font = '11px "Inter Tight", system-ui, sans-serif';
    let count = 0;
    for (let i = 0; i < anchors.length; i++) {
      if (!labels && i !== hover) continue;
      if (!anchorAt(anchors[i])) continue;
      const name = t(anchors[i].key);
      const w = ctx.measureText(name).width + 10;
      const lx = Math.max(4, Math.min(point.x + 10, width - w - 4));
      let ly = Math.max(20, Math.min(point.y - 24, height - 60));
      for (let attempt = 0; attempt < 6; attempt++) {
        let hit = false;
        for (let k = 0; k < count && !hit; k++) hit = lx < placed[k * 3] + placed[k * 3 + 2] && placed[k * 3] < lx + w && Math.abs(ly - placed[k * 3 + 1]) < 19;
        if (!hit) break;
        ly += 20;
      }
      placed[count * 3] = lx;
      placed[count * 3 + 1] = ly;
      placed[count * 3 + 2] = w;
      count++;
      ctx.strokeStyle = theme.lineStrong;
      ctx.lineWidth = 1;
      ctx.beginPath();
      ctx.moveTo(point.x, point.y);
      ctx.lineTo(lx, ly + 16);
      ctx.stroke();
      ctx.fillStyle = theme.surface;
      ctx.beginPath();
      ctx.roundRect(lx, ly, w, 17, 4);
      ctx.fill();
      ctx.stroke();
      ctx.fillStyle = theme.text;
      ctx.textAlign = 'left';
      ctx.fillText(name, lx + 5, ly + 12);
      ctx.fillStyle = theme.accent;
      ctx.beginPath();
      ctx.arc(point.x, point.y, 2.5, 0, Math.PI * 2);
      ctx.fill();
    }
  }

  function onPointerMove(event: PointerEvent) {
    const rect = overlay.getBoundingClientRect();
    let best = -1;
    let nearest = 26;
    for (let i = 0; i < anchors.length; i++) {
      if (!anchorAt(anchors[i])) continue;
      const d = Math.hypot(point.x - (event.clientX - rect.left), point.y - (event.clientY - rect.top));
      if (d < nearest) {
        nearest = d;
        best = i;
      }
    }
    hover = best;
  }

  /** Le canvas focalisé garde ses touches : les flèches tournent la vue au lieu de passer un rapport. */
  function keepKeys(event: KeyboardEvent) {
    if (event.key.startsWith('Arrow') || event.key === '+' || event.key === '=' || event.key === '-' || event.key === '0' || event.key === 'Home') event.stopPropagation();
  }

  onMount(() => {
    if (mode === '3d') void start3d();
    publish();
    const stopLoop = animate(overlay, draw);
    return () => {
      destroyed = true;
      stopLoop();
      stop3d();
    };
  });

  const caption = $derived.by(() => {
    const parts = [telemetry.gear === 0 ? t('box.caption.neutral') : telemetry.gear < 0 ? t('box.caption.reverse') : telemetry.cvtStep > 0 ? t('cvt.caption.step', { gear: telemetry.cvtStep }) : gearLabel(telemetry)];
    parts.push(t('cvt.caption.ratio', { ratio: fixed(telemetry.cvtRatio, 2) }));
    parts.push(t('box.caption.input', { rpm: whole(telemetry.clutchInputRpm) }), t('cvt.caption.secondary', { rpm: whole(telemetry.outputRpm) }));
    // Tirée de la télémétrie et non du dessin, qui s'arrête hors de l'écran.
    const beltMs = layout && telemetry.cvtRatio > 0 ? (telemetry.clutchInputRpm * Math.PI * primaryRadius(layout.cvt, telemetry.cvtRatio)) / 30000 : 0;
    parts.push(t('cvt.caption.belt', { speed: fixed(Math.abs(beltMs), 1) }), t('cvt.caption.clamp', { bar: whole(telemetry.cvtClampBar) }));
    parts.push(speedLabel(slow));
    return parts.join(' · ');
  });
</script>

<figure>
  <div class="tools" role="group" aria-label={t('box.view.toolbar')}>
    <div class="switch">
      <button type="button" class:on={mode === '3d'} aria-pressed={mode === '3d'} disabled={!has3d} onclick={() => choose('3d')} data-testid="gearbox-mode-3d">{t('box.view.mode3d')}</button>
      <button type="button" class:on={mode === '2d'} aria-pressed={mode === '2d'} onclick={() => choose('2d')} data-testid="gearbox-mode-2d">{t('box.view.mode2d')}</button>
    </div>
    <button type="button" class:on={labels} aria-pressed={labels} onclick={() => (labels = !labels)} data-testid="gearbox-labels">{t('box.view.labels')}</button>
    {#if mode === '3d'}
      <button type="button" onclick={() => stage?.resetView()} data-testid="gearbox-reset">{t('box.view.reset')}</button>
    {/if}
    {#if !has3d}<small data-testid="gearbox-no3d">{t('box.view.no3d')}</small>{/if}
  </div>
  <!-- svelte-ignore a11y_no_static_element_interactions -->
  <div class="stack" role="group" aria-label={t('box.aria', { caption })} data-testid="cvt-view" data-mode={mode} data-lost={lost} onpointermove={onPointerMove} onpointerleave={() => (hover = -1)}>
    <canvas class="overlay" bind:this={overlay}></canvas>
    {#key glGeneration}
      <canvas class="gl" class:hidden={mode !== '3d' || lost} bind:this={glCanvas} tabindex={mode === '3d' ? 0 : -1} aria-label={t('box.view.canvas')} onkeydown={keepKeys}></canvas>
    {/key}
  </div>
  <figcaption data-testid="gearbox-caption">{caption}</figcaption>
</figure>

<style>
  figure { margin: 0; }
  .tools { display: flex; flex-wrap: wrap; gap: 6px; align-items: center; margin-bottom: 8px; }
  .switch { display: inline-flex; gap: 2px; }
  button {
    min-height: 34px;
    padding: 0 10px;
    border: 0;
    background: var(--surface-raised);
    color: var(--text);
    font: inherit;
    font-size: 0.82rem;
    cursor: pointer;
  }
  button:hover:not(:disabled):not(.on) { background: var(--surface-high); }
  button:disabled { opacity: 0.45; cursor: not-allowed; }
  button.on { background: var(--control); color: var(--on-control); font-weight: 600; }
  small { color: var(--text-dim); font-size: 0.78rem; }
  .stack { position: relative; width: 100%; height: var(--view-h, 430px); touch-action: pan-y pinch-zoom; }
  canvas { position: absolute; inset: 0; display: block; width: 100%; height: 100%; }
  .gl { z-index: 0; }
  .gl:focus-visible { outline: 3px solid var(--text); outline-offset: 2px; }
  .gl.hidden { visibility: hidden; }
  .overlay { z-index: 1; pointer-events: none; }
  figcaption { margin-top: 6px; color: var(--text-dim); font-size: 0.8rem; font-variant-numeric: tabular-nums; }
  @media (max-width: 620px) { .stack { height: 480px; } }
</style>
