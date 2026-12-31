<script lang="ts">
  import { onDestroy, onMount } from 'svelte';
  import { type EngineConfig, strokeMm } from '../lib/config';
  import { animate, fit, readTheme, type Theme } from '../lib/canvas';
  import type { Telemetry } from '../lib/engine';
  import { Engine2D, type Labels2D } from '../lib/engine2d';
  import { engineLayout, EnginePose, engineState, type EngineLayout, layoutKey } from '../lib/engineLayout';
  import type { ElectricScene, EngineScene } from '../lib/engineScene';
  import { engineEnvelope, RULER_MM, START_VIEW } from '../lib/engineSize';
  import { raceFrontLabels, raceSideLabels } from '../lib/raceLabels';
  import { SIZE_REFERENCE } from '../lib/machine';
  import { isRotary, rotaryKey, rotaryLayout, RotaryPose, rotaryShape, type RotaryLayout } from '../lib/rotary';
  import { Rotary2D, type RotaryLabels } from '../lib/rotary2d';
  import type { RotaryScene } from '../lib/rotaryScene';
  import { fixed, lang, speedLabel, t, type MessageKey } from '../lib/i18n.svelte';
  import { SLOW_MOTION, type Motion } from '../lib/motion';
  import { firingOrderOf } from '../lib/architecture';
  import { createStage3D, probeWebGL2, type Stage3D } from '../lib/render3d';

  interface Props {
    config: EngineConfig;
    /**
     * Le moteur dont on dessine les pièces, s'il n'est pas `config` : pendant un glissé, celui d'avant tant que le curseur bouge.
     * Refaire la 3D coûte de 50 à 180 ms, ce qui retenait chaque mouvement d'autant.
     */
    shape?: EngineConfig;
    telemetry: Telemetry;
    motion: Motion;
    /** Le ralenti des animations : la légende le suit. */
    slow?: number;
  }
  let { config, shape, telemetry, motion, slow = SLOW_MOTION }: Props = $props();
  const pieces = () => shape ?? config;

  const MODE_KEY = 'revforge.engineView';
  const rememberedMode = (): '2d' | '3d' | null => {
    try {
      const value = localStorage.getItem(MODE_KEY);
      return value === '2d' || value === '3d' ? value : null;
    } catch {
      return null;
    }
  };

  // Sans WebGL2, la vue reste en 2D et le dit. Rien de three.js n'est chargé avant la première image 3D.
  let available = $state(true);
  let mode = $state<'2d' | '3d'>('3d');
  let names = $state(false);
  /** La 3D dessine : sinon c'est le canvas 2D qu'on voit, pendant le chargement ou après une perte de contexte. */
  let live3d = $state(false);

  let box: HTMLDivElement;
  let flat: HTMLCanvasElement;
  let solid: HTMLCanvasElement | undefined = $state();
  let mounted = $state(false);
  let stage: Stage3D | null = null;
  let scene: EngineScene | ElectricScene | RotaryScene | null = null;
  let sceneKey = '';
  let creating = false;
  let scenes: typeof import('../lib/engineScene') | null = null;
  let engineScene: EngineScene | null = null;
  let electricScene: ElectricScene | null = null;
  // Le rotatif a ses propres pièces : aucun piston, aucune came.
  let rotaryScenes: typeof import('../lib/rotaryScene') | null = null;
  let rotaryPieces: RotaryScene | null = null;
  let rotaryShapeNow: RotaryLayout | null = null;
  let rotaryPose: RotaryPose | null = null;
  let rotaryFlat: Rotary2D | null = null;
  let rotaryLabels: RotaryLabels | null = null;
  let rotaryLabelsLang = '';

  let currentKey = '';
  let lastConfig: EngineConfig | null = null;
  let layout: EngineLayout | null = null;
  let pose: EnginePose | null = null;
  let flatView: Engine2D | null = null;
  let labelsCache: Labels2D | null = null;
  let labelsPipe: number | undefined;
  let labelsLayout: string | undefined;
  let labelsLang = '';
  let labelsFuel = '';
  let overlayUsed = false;
  const projected = new Float64Array(3);
  let labelX = new Float64Array(16);
  let labelY = new Float64Array(16);
  let labelOrder = new Int32Array(16);
  // Pour les tests et le coût par image.
  const debug = { frames: 0, drawn: 0, skipped: 0, lastMs: 0, avgMs: 0, renderMs: 0, sparksDrawn: 0, flamesDrawn: 0, spraysDrawn: 0, mode: () => mode, live3d: () => live3d, stage: () => stage, scene: () => scene, pose: () => pose, layout: () => layout, flat: () => flatView, rotary: () => rotaryPose, rotaryLayout: () => rotaryShapeNow };

  function ensureLayout() {
    // Le réglage ne change d'objet que s'il change vraiment : pas de texte à refaire à chaque image.
    const config = pieces();
    if (config === lastConfig) return;
    lastConfig = config;
    const rotary = !config.electric && isRotary(config);
    const key = rotary ? rotaryKey(config) : layoutKey(config);
    if (key === currentKey) return;
    currentKey = key;
    rotaryShapeNow = null;
    rotaryPose = null;
    rotaryFlat = null;
    if (config.electric || rotary) {
      layout = null;
      pose = null;
      flatView = null;
      if (rotary) {
        rotaryShapeNow = rotaryLayout(config);
        rotaryPose = new RotaryPose(rotaryShapeNow);
        rotaryFlat = new Rotary2D(rotaryShapeNow);
      }
      return;
    }
    layout = engineLayout(config);
    pose = new EnginePose(layout);
    flatView = new Engine2D(layout);
    labelsCache = null;
  }

  async function startStage() {
    if (stage || creating || !solid) return;
    creating = true;
    const canvas = solid;
    // Les pièces 3D ne se chargent, elles aussi, qu'à la première image 3D.
    const [created, built, rotaryBuilt] = await Promise.all([
      createStage3D(canvas, {
        shadows: true,
        onLost: () => { live3d = false; },
        onRestored: () => { live3d = true; },
      }),
      import('../lib/engineScene').catch(() => null),
      import('../lib/rotaryScene').catch(() => null),
    ]);
    creating = false;
    scenes = built;
    rotaryScenes = rotaryBuilt;
    if (!mounted || mode !== '3d' || solid !== canvas) {
      created?.dispose();
      return;
    }
    if (!created || !built || !rotaryBuilt) {
      created?.dispose();
      available = false;
      mode = '2d';
      return;
    }
    stage = created;
    live3d = true;
  }

  function stopStage() {
    scene?.dispose();
    scene = null;
    engineScene = null;
    electricScene = null;
    rotaryPieces = null;
    sceneKey = '';
    stage?.dispose();
    stage = null;
    live3d = false;
  }

  function setMode(next: '2d' | '3d') {
    if (next === '3d' && !available) return;
    mode = next;
    try {
      localStorage.setItem(MODE_KEY, next);
    } catch {
      // Le choix vaudra pour cette visite.
    }
    if (next === '2d') stopStage();
  }

  // Le canvas 3D n'existe qu'en mode 3D : le contexte part avec lui.
  $effect(() => {
    if (mode === '3d' && solid && mounted) void startStage();
  });

  function ensureScene(s: Stage3D) {
    if (sceneKey === currentKey && scene) return;
    if (!scenes || !rotaryScenes) return;
    scene?.dispose();
    sceneKey = currentKey;
    engineScene = null;
    electricScene = null;
    rotaryPieces = null;
    const electric = pieces().electric;
    if (rotaryShapeNow) {
      scene = rotaryPieces = new rotaryScenes.RotaryScene(s, rotaryShapeNow);
    } else if (electric || !layout) {
      scene = electricScene = new scenes.ElectricScene(s);
    } else {
      scene = engineScene = new scenes.EngineScene(s, layout);
    }
    s.frameOn(scene.center[0], scene.center[1], scene.center[2], scene.radius, { yaw: electric ? 0.8 : START_VIEW.yaw, pitch: START_VIEW.pitch });
  }

  function labels2d(): Labels2D {
    // Relu à chaque image pour suivre la langue, mais refait seulement quand quelque chose change.
    const fuel = pieces().fuel;
    if (labelsCache && labelsLang === lang() && labelsCache.parts === names && labelsFuel === fuel && !!labelsCache.compressor === !!(layout?.turbo || layout?.charger) && !!labelsCache.carburetor === !!layout?.carb && labelsPipe === layout?.turboPipeMm && labelsLayout === layout?.key) return labelsCache;
    labelsLang = lang();
    labelsPipe = layout?.turboPipeMm;
    labelsLayout = layout?.key;
    const race = layout?.race;
    labelsFuel = fuel;
    labelsCache = {
      front: t(race?.gearbox ? 'engine.view.across' : 'engine.view.front'),
      // Un V ne montre qu'une rangée dans cette coupe : on le dit sur son titre.
      side: race?.gearbox ? t('engine.view.unfolded') : layout && layout.banks > 1 && !layout.flat ? `${t('engine.view.side')} · ${t('engine.view.bank')}` : t('engine.view.side'),
      parts: names,
      scale: t('engine.scale.bar'),
      ...(layout && race ? {
        race: raceFrontLabels(race, layout).map((item) => ({ text: t(item.key as MessageKey), x: item.at[0], y: item.at[1] })),
        raceSide: raceSideLabels(race, layout).map((item) => ({ text: t(item.key as MessageKey), x: item.at[0], y: item.at[1] })),
      } : {}),
      crank: t('engine.part.crank'),
      flywheel: t('engine.part.flywheel'),
      piston: t('engine.part.piston'),
      rod: t('engine.part.rod'),
      cam: t('engine.part.cam'),
      valve: t('engine.part.valve'),
      chain: t('engine.part.chain'),
      ignition: t(fuel === 'diesel' ? 'engine.part.glow' : 'engine.part.plug'),
      ring: t('engine.part.ring'),
      pan: t('engine.part.pan'),
      head: t('engine.part.head'),
      block: t('engine.part.block'),
      ...(layout?.valve.sohc ? { rocker: t('engine.part.rocker') } : {}),
      ...(layout?.valve.pushrod ? { pushrod: t('engine.part.pushrod'), lifter: t('engine.part.lifter') } : {}),
      ...(layout?.carb ? { carburetor: t('engine.part.carburetor') } : {}),
      // Un deux-temps : des lumières et un carter fermé, à la place des soupapes et du carter d'huile.
      ...(layout?.twoStroke ? {
        exhaustPort: t('engine.part.exhaustPort'),
        transferPort: t('engine.part.transferPort'),
        inletPort: t(layout.twoStroke.reeds ? 'engine.part.reeds' : 'engine.part.inletPort'),
        crankcase: t('engine.part.crankcase'),
        transferDuct: t('engine.part.transferDuct'),
      } : {}),
      ...(layout?.turbo ? {
        compressor: t('engine.part.compressor'),
        turbine: t('engine.part.turbine'),
        shaft: t('engine.part.shaft'),
        ...(layout.intercooler !== 'none' ? { intercooler: t('engine.part.intercooler') } : {}),
        airbox: t(layout.airFilter === 'cone' ? 'engine.part.cone' : layout.airFilter === 'stacks' ? 'engine.part.stacks' : 'engine.part.airbox'),
        maf: t('engine.part.maf'),
        chargeHot: t('engine.part.chargeHot'),
        turboPipeLength: t('engine.turboPipe.length', { m: fixed(layout.turboPipeMm / 1000, 2) }),
        chargeCold: t('engine.part.chargeCold'),
        blowoff: t('engine.part.blowoff'),
        wastegate: t('engine.part.wastegate'),
      } : {}),
      ...(layout?.charger ? {
        compressor: t('engine.part.compressor'),
        belt: t('engine.part.belt'),
        airbox: t('engine.part.airbox'),
      } : {}),
    };
    return labelsCache;
  }

  function labelsRotary(): RotaryLabels {
    if (rotaryLabels && rotaryLabelsLang === lang() && rotaryLabels.parts === names) return rotaryLabels;
    rotaryLabelsLang = lang();
    rotaryLabels = {
      front: t('engine.view.front'),
      side: t('engine.view.rotaryAlong'),
      parts: names,
      rotor: t('engine.part.rotor'),
      housing: t('engine.part.housing'),
      eccentric: t('engine.part.eccentric'),
      fixedGear: t('engine.part.fixedGear'),
      rotorGear: t('engine.part.rotorGear'),
      apex: t('engine.part.apex'),
      exhaustPort: t('engine.part.exhaustPort'),
      intakePort: t('engine.part.intakePort'),
      plug: t('engine.part.plug'),
      flywheel: t('engine.part.flywheel'),
      ring: t('engine.part.ring'),
      turbine: t('engine.part.turbine'),
      compressor: t('engine.part.compressor'),
      carburetor: t('engine.part.carburetor'),
      airbox: t('engine.part.airbox'),
    };
    return rotaryLabels;
  }

  function drawElectric(ctx: CanvasRenderingContext2D, theme: Theme, cx: number, cy: number, radius: number) {
    const rotor = motion.rotorAngle;
    ctx.strokeStyle = theme.lineStrong;
    ctx.lineWidth = 2;
    ctx.beginPath();
    ctx.arc(cx, cy, radius, 0, Math.PI * 2);
    ctx.stroke();
    for (let i = 0; i < 12; i++) {
      const a = (i / 12) * Math.PI * 2;
      const lit = ((Math.floor((rotor * 12) / (Math.PI * 2)) + i) % 3 === 0) && motion.load > 0.02;
      ctx.fillStyle = lit ? theme.cool : theme.raised;
      ctx.save();
      ctx.translate(cx, cy);
      ctx.rotate(a);
      ctx.fillRect(radius * 0.72, -radius * 0.08, radius * 0.24, radius * 0.16);
      ctx.restore();
    }
    ctx.save();
    ctx.translate(cx, cy);
    ctx.rotate(rotor);
    ctx.fillStyle = theme.metal;
    ctx.beginPath();
    ctx.arc(0, 0, radius * 0.6, 0, Math.PI * 2);
    ctx.fill();
    ctx.strokeStyle = theme.accent;
    ctx.lineWidth = 3;
    for (let i = 0; i < 4; i++) {
      ctx.rotate(Math.PI / 2);
      ctx.beginPath();
      ctx.moveTo(0, 0);
      ctx.lineTo(radius * 0.55, 0);
      ctx.stroke();
    }
    ctx.restore();
  }

  /**
   * Les noms des pièces, par-dessus la 3D : rangés de chaque côté, dans l'ordre de hauteur de ce qu'ils désignent,
   * pour que les traits ne se croisent pas. Seulement si le visiteur les demande.
   */
  function drawLabels3d(s: Stage3D, ctx: CanvasRenderingContext2D, theme: Theme, width: number, height: number) {
    const list = scene?.labels ?? [];
    ctx.font = '11px "Inter Tight", system-ui, sans-serif';
    ctx.lineWidth = 1;
    ctx.textBaseline = 'middle';
    const count = list.length;
    if (labelX.length < count) {
      labelX = new Float64Array(count);
      labelY = new Float64Array(count);
      labelOrder = new Int32Array(count);
    }
    for (let k = 0; k < count; k++) {
      s.project(projected, list[k].x, list[k].y, list[k].z);
      labelX[k] = projected[0] * width;
      labelY[k] = projected[1] * height;
      labelOrder[k] = k;
    }
    // Un tri par insertion, sur place.
    for (let i = 1; i < count; i++) {
      const item = labelOrder[i];
      let j = i - 1;
      while (j >= 0 && labelY[labelOrder[j]] > labelY[item]) {
        labelOrder[j + 1] = labelOrder[j];
        j--;
      }
      labelOrder[j + 1] = item;
    }
    for (let sideIndex = 0; sideIndex < 2; sideIndex++) {
      const left = sideIndex === 0;
      let onSide = 0;
      for (let k = 0; k < count; k++) if (labelX[k] < width / 2 === left) onSide++;
      const top = 22;
      const step = onSide > 1 ? Math.min(30, (height - top - 14) / (onSide - 1)) : 0;
      let row = 0;
      for (let k = 0; k < count; k++) {
        const index = labelOrder[k];
        const px = labelX[index];
        if (px < width / 2 !== left) continue;
        const py = labelY[index];
        const y = top + (height - top - 14 - step * (onSide - 1)) / 2 + step * row;
        row++;
        const x = left ? 6 : width - 6;
        const text = t(list[index].key as MessageKey);
        const textWidth = ctx.measureText(text).width;
        const edge = left ? x + textWidth + 4 : x - textWidth - 4;
        ctx.strokeStyle = theme.dim;
        ctx.globalAlpha = 0.7;
        ctx.beginPath();
        ctx.moveTo(edge, y);
        ctx.lineTo(px, py);
        ctx.stroke();
        ctx.fillStyle = theme.surface;
        ctx.globalAlpha = 0.82;
        ctx.fillRect(left ? x - 3 : edge, y - 8, textWidth + 7, 16);
        ctx.globalAlpha = 1;
        ctx.fillStyle = theme.text;
        ctx.beginPath();
        ctx.arc(px, py, 2, 0, Math.PI * 2);
        ctx.fill();
        ctx.textAlign = left ? 'left' : 'right';
        ctx.fillText(text, x, y);
      }
    }
    ctx.textBaseline = 'alphabetic';
    ctx.textAlign = 'left';
  }

  function draw(seconds: number, now: number) {
    const theme = readTheme(box);
    motion.update(now, telemetry, config);
    // Le coût de cette vue seule : l'horloge et le gaz sont comptés à part, c'est la page qui les paie.
    const started = performance.now();
    ensureLayout();
    if (pose) pose.update(motion, telemetry, motion.gas.net, motion.gas.active, seconds);
    if (rotaryPose) rotaryPose.update(motion, telemetry, motion.gas.net, motion.gas.active, seconds);

    const showing3d = mode === '3d' && !!stage && !stage.lost;
    if (showing3d && stage && stage.busy()) {
      // Le GPU n'a pas fini : l'image précédente reste à l'écran, et la page garde son rythme.
      debug.skipped++;
    } else if (showing3d && stage) {
      debug.drawn++;
      ensureScene(stage);
      stage.setTheme(theme);
      if (rotaryPieces && rotaryPose) rotaryPieces.update(rotaryPose, motion, theme);
      else if (engineScene && pose) engineScene.update(pose, motion, theme);
      else if (electricScene) electricScene.update(motion, theme);
      const rendered = stage.render();
      // Le canvas 2D sert alors aux noms : on ne l'efface que s'il a servi.
      if (rendered && (names || overlayUsed)) {
        const { ctx, width, height } = fit(flat);
        overlayUsed = names;
        if (names) drawLabels3d(stage, ctx, theme, width, height);
      }
      if (engineScene) {
        debug.sparksDrawn = engineScene.drawnSparks;
        debug.flamesDrawn = engineScene.drawnFlames;
        debug.spraysDrawn = engineScene.drawnSprays;
      }
    } else {
      overlayUsed = true;
      const { ctx, width, height } = fit(flat);
      if (config.electric) {
        drawElectric(ctx, theme, width / 2, height / 2, Math.min(width, height) * 0.4);
      } else if (rotaryFlat && rotaryPose) {
        rotaryFlat.draw(ctx, width, height, rotaryPose, motion.painter, theme, labelsRotary());
      } else if (flatView && pose) {
        flatView.draw(ctx, width, height, pose, motion.painter, theme, labels2d());
      }
    }
    debug.lastMs = performance.now() - started;
    debug.avgMs += (debug.lastMs - debug.avgMs) * 0.05;
    debug.frames++;
  }

  let unsubscribe: (() => void) | null = null;

  onMount(() => {
    mounted = true;
    (box as unknown as { __engine: typeof debug }).__engine = debug;
    if (!probeWebGL2().available) {
      available = false;
      mode = '2d';
    } else {
      mode = rememberedMode() ?? '3d';
    }
    unsubscribe = animate(box, draw);
  });

  onDestroy(() => {
    mounted = false;
    unsubscribe?.();
    stopStage();
  });

  const order = $derived(firingOrderOf(config));
  const crankNote = $derived.by(() => {
    if (config.electric || isRotary(config)) return '';
    const shape = engineLayout(config);
    const parts = [t('engine.caption.crank', { angles: shape.throwAngles.map((value) => `${value}°`).join(' ') })];
    if (shape.splitDeg > 0) parts.push(t('engine.caption.split', { angle: shape.splitDeg }));
    if (shape.rowAngleDeg > 0) parts.push(t('engine.caption.rows', { angle: shape.rowAngleDeg, offset: fixed(shape.rowOffsetMm, 1) }));
    if (shape.strokeClamped) parts.push(t('engine.caption.clamped'));
    if (shape.valve.sohc) parts.push(t('engine.caption.sohc', { valves: shape.count * shape.valve.perCylinder }));
    if (shape.twoStroke) parts.push(t(shape.twoStroke.reeds ? 'engine.twoStroke.reedNote' : 'engine.twoStroke.note'));
    // La taille réelle, tirée des mêmes cotes que le dessin ; en 3D, ce que mesurent la règle et la canette.
    const size = engineEnvelope(shape);
    const cm = (mm: number) => Math.round(mm / 10);
    parts.push(t(shape.race?.gearbox ? 'engine.caption.sizeUnit' : 'engine.caption.size', { l: cm(size.length), w: cm(size.width), h: cm(size.height) }));
    if (mode === '3d' && live3d) parts.push(t('engine.caption.ruler', { ruler: RULER_MM / 10, can: fixed(SIZE_REFERENCE.height / 10, 1) }));
    return parts.join(' · ');
  });
  const caption = $derived(
    config.electric
      ? t('engine.caption.electric', { slow: speedLabel(slow) })
      : isRotary(config)
      ? rotaryCaption()
      : t(config.cylinders === 1 ? 'engine.caption.single' : 'engine.caption', { cylinders: config.cylinders, layout: t(`engine.layout.${config.layout}`), bore: config.boreMm, stroke: Math.round(strokeMm(config)), order: order.join('-'), slow: speedLabel(slow) }) + ` · ${crankNote}`,
  );
  function rotaryCaption(): string {
    const chamber = config.displacementCc / config.cylinders;
    const shape = rotaryShape(chamber);
    return t('engine.caption.rotary', { rotors: config.cylinders, r: Math.round(shape.radius), e: Math.round(shape.eccentricity * 10) / 10, b: Math.round(shape.width), cc: Math.round(chamber), interval: Math.round(360 / config.cylinders), slow: speedLabel(slow) });
  }
  const stateKey = $derived(`engine.state.${engineState(telemetry)}` as MessageKey);
</script>

<figure>
  <div class="tools">
    <div class="modes" role="group" aria-label={t('engine.view.mode')}>
      <button type="button" aria-pressed={mode === '3d'} disabled={!available} onclick={() => setMode('3d')} data-testid="engine-mode-3d">{t('engine.view.3d')}</button>
      <button type="button" aria-pressed={mode === '2d'} onclick={() => setMode('2d')} data-testid="engine-mode-2d">{t('engine.view.2d')}</button>
    </div>
    {#if mode === '3d' && live3d}
      <button type="button" class="icon" aria-label={t('engine.view.zoomOut')} title={t('engine.view.zoomOut')} onclick={() => stage?.zoomBy(1 / 1.25)}>−</button>
      <button type="button" class="icon" aria-label={t('engine.view.zoomIn')} title={t('engine.view.zoomIn')} onclick={() => stage?.zoomBy(1.25)}>+</button>
      <button type="button" onclick={() => stage?.resetView()} data-testid="engine-reset">{t('engine.view.reset')}</button>
    {/if}
    <button type="button" aria-pressed={names} onclick={() => { names = !names; }} data-testid="engine-names">{t('engine.view.labels')}</button>
  </div>
  <div class="stage" class:three={mode === '3d'} class:two={mode === '2d'} class:fallback={mode === '3d' && !live3d} aria-label={t('engine.aria', { caption })} role="group" data-testid="engine-view" bind:this={box}>
    {#if !config.electric}
      <span class="state" data-testid="engine-state">{t(stateKey)}</span>
    {/if}
    <canvas class="flat" class:overlay={live3d} bind:this={flat}></canvas>
    {#if mode === '3d'}
      <canvas class="solid" class:hidden={!live3d} bind:this={solid} tabindex="0" aria-label={t('engine.view.orbit')}></canvas>
    {/if}
  </div>
  {#if !available}
    <p class="note" data-testid="engine-unavailable">{t('engine.view.unavailable')}</p>
  {/if}
  <figcaption>{caption}</figcaption>
</figure>

<style>
  figure { margin: 0; container-type: inline-size; }
  /* Assez large, les deux coupes se mettent côte à côte (`engine2d.ts`) : moins de hauteur suffit. */
  .tools { display: flex; flex-wrap: wrap; align-items: center; gap: 6px; margin-bottom: 6px; }
  .tools button { min-height: 32px; padding: 0 10px; border: 0; background: var(--surface-raised); color: var(--text-dim); font: inherit; font-size: 0.8125rem; cursor: pointer; }
  .tools button:hover:not(:disabled) { background: var(--surface-high); }
  .tools button:disabled { opacity: 0.45; cursor: default; }
  .tools button[aria-pressed='true'], .tools button[aria-pressed='true']:hover:not(:disabled) { background: var(--control); color: var(--on-control); font-weight: 600; }
  .tools .icon { width: 32px; padding: 0; font-size: 0.95rem; }
  .modes { display: inline-flex; gap: 2px; }
  .state { position: absolute; top: 0; right: 2px; z-index: 2; color: var(--text-dim); font-size: 0.76rem; pointer-events: none; }
  .stage { position: relative; width: 100%; height: var(--view-h, 400px); }
  .stage.two { height: max(var(--view-h, 560px), 560px); }
  .stage.fallback { height: var(--view-h, 400px); }
  @container (min-width: 620px) { .stage.two { height: var(--view-h, 430px); } }
  canvas { display: block; width: 100%; height: 100%; }
  .flat { position: absolute; inset: 0; }
  .flat.overlay { pointer-events: none; z-index: 1; }
  .solid { position: absolute; inset: 0; cursor: grab; outline-offset: -2px; }
  .solid:active { cursor: grabbing; }
  .solid.hidden { visibility: hidden; }
  .note { margin: 4px 0 0; color: var(--text-dim); font-size: 0.78rem; }
  figcaption { margin-top: 6px; color: var(--text-dim); font-size: 0.8rem; font-variant-numeric: tabular-nums; }
</style>
