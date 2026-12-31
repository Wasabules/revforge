<script lang="ts">
  import { onMount } from 'svelte';
  import { animate, fit, readTheme, type Theme } from '../lib/canvas';
  import type { EngineConfig } from '../lib/config';
  import type { BoxSpec, Telemetry } from '../lib/engine';
  import { fixed, speedLabel, t, whole } from '../lib/i18n.svelte';
  import { SLOW_MOTION, type Motion } from '../lib/motion';
  import { drawShoes } from '../lib/rollerPaint2d';
  import { variatorDrawing, shoeState } from '../lib/variatorDrawing';
  import type { RollerLayout, RollerMotion } from '../lib/rollerModel';
  import { FONT } from '../lib/variatorPaint';

  interface Props {
    config: EngineConfig;
    telemetry: Telemetry;
    motion: Motion;
    /** Le ralenti des animations : la légende le suit. */
    slow?: number;
    box: BoxSpec;
  }
  let { config, telemetry, motion, box, slow = SLOW_MOTION }: Props = $props();

  let canvas: HTMLCanvasElement;
  // Le même mouvement que la vue du variateur : la poulie menée porte les masselottes, la cloche suit la roue.
  const drawing = $derived(box.roller ? variatorDrawing(box) : null);

  function draw(seconds: number, now: number) {
    motion.update(now, telemetry, config);
    const theme = readTheme(canvas);
    const { ctx, width, height } = fit(canvas);
    if (width === 0 || height === 0 || !drawing) return;
    drawing.feed(telemetry, motion, seconds);
    const layout = drawing.layout as RollerLayout;
    const kin = drawing.kin as RollerMotion;
    const narrow = width < 560;
    const chart = narrow ? 170 : 0;
    const reach = layout.drum.inner + layout.drum.wall + 6;
    const across = narrow ? width : width * 0.56;
    const scale = Math.min((across - 24) / (2 * reach), (height - chart - 24) / (2 * reach));
    drawShoes(ctx, theme, layout, kin, { x: across / 2, y: (height - chart) / 2, scale });
    if (narrow) drawGrip(ctx, theme, 34, height - chart + 6, width - 50, chart - 40);
    else drawGrip(ctx, theme, across + 40, 34, width - across - 60, Math.min(height - 90, 300));
  }

  /** Ce que tient l'embrayage selon le régime du moteur au démarrage : rien, puis le carré de la vitesse. */
  function drawGrip(ctx: CanvasRenderingContext2D, theme: Theme, x: number, y: number, w: number, h: number) {
    const roller = box.roller;
    if (!roller || w < 60 || h < 40) return;
    const top = Math.max(roller.heldRpm * 1.15, roller.clutchInRpm * 1.4);
    // Les masselottes ne portent qu'au-delà de leurs ressorts : (ω/ω₀)² − 1.
    const grip = (rpm: number) => Math.max((rpm / roller.clutchInRpm) ** 2 - 1, 0);
    const most = grip(top);
    const xOf = (rpm: number) => x + (Math.min(Math.max(rpm, 0), top) / top) * w;
    const yOf = (value: number) => y + h - (Math.min(value, most) / most) * h;
    ctx.font = FONT;
    ctx.lineWidth = 1;
    ctx.strokeStyle = theme.lineStrong;
    ctx.beginPath();
    ctx.moveTo(x, y);
    ctx.lineTo(x, y + h);
    ctx.lineTo(x + w, y + h);
    ctx.stroke();
    ctx.fillStyle = theme.dim;
    ctx.textAlign = 'left';
    ctx.fillText(t('shoes.chart'), x, y - 10, w);
    ctx.strokeStyle = theme.text;
    ctx.lineWidth = 2;
    ctx.beginPath();
    for (let i = 0; i <= 60; i++) {
      const rpm = (i / 60) * top;
      if (i === 0) ctx.moveTo(xOf(rpm), yOf(grip(rpm)));
      else ctx.lineTo(xOf(rpm), yOf(grip(rpm)));
    }
    ctx.stroke();
    ctx.fillStyle = theme.dim;
    ctx.fillRect(xOf(roller.clutchInRpm), y + h - 5, 1, 10);
    ctx.textAlign = 'center';
    ctx.fillText(`${whole(roller.clutchInRpm)} ${t('unit.rpm')}`, xOf(roller.clutchInRpm), y + h + 18);
    // Le régime de la poulie menée, ramené au moteur par le rapport le plus court : c'est lui qui écarte les masselottes.
    const now = telemetry.secondaryRpm * roller.low;
    ctx.fillStyle = theme.accent;
    ctx.beginPath();
    ctx.arc(xOf(now), yOf(grip(now)), 5, 0, Math.PI * 2);
    ctx.fill();
  }

  onMount(() => animate(canvas, draw));

  const caption = $derived.by(() => {
    if (!box.roller) return '';
    return [
      shoeState(telemetry, box.roller), t('shoes.caption.weights', { rpm: whole(telemetry.secondaryRpm) }), t('rollers.caption.drum', { rpm: whole(telemetry.outputRpm) }),
      t('shoes.caption.slip', { kw: fixed(telemetry.clutchSlipKw, 1) }), speedLabel(slow),
    ].join(' · ');
  });
</script>

<figure>
  <canvas bind:this={canvas} role="img" aria-label={`${t('clutch.aria.centrifugal')}. ${caption}`} data-testid="shoe-clutch"></canvas>
  <figcaption data-testid="shoe-clutch-caption">{caption}</figcaption>
</figure>

<style>
  figure { margin: 0; }
  canvas { display: block; width: 100%; height: var(--view-h, 430px); }
  figcaption { margin-top: 6px; color: var(--text-dim); font-size: 0.8rem; font-variant-numeric: tabular-nums; }
  @media (max-width: 620px) { canvas { height: 480px; } }
</style>
