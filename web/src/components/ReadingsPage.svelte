<script lang="ts">
  import { onMount } from 'svelte';
  import BatteryGauge from './BatteryGauge.svelte';
  import ChartsPanel from './ChartsPanel.svelte';
  import ConsumptionPanel from './ConsumptionPanel.svelte';
  import Dynamics from './Dynamics.svelte';
  import GaugeBank from './GaugeBank.svelte';
  import LevelMeter from './LevelMeter.svelte';
  import PowerCurves from './PowerCurves.svelte';
  import ReadingsTable from './ReadingsTable.svelte';
  import SpecSheet from './SpecSheet.svelte';
  import Spectrum from './Spectrum.svelte';
  import Trends from './Trends.svelte';
  import type { EngineConfig } from '../lib/config';
  import type { Engine, Spec, Telemetry } from '../lib/engine';
  import { heated } from '../lib/heat';
  import type { TelemetryHistory } from '../lib/history';
  import { t, type MessageKey } from '../lib/i18n.svelte';
  import type { Readings } from '../lib/instruments';
  import type { Motion } from '../lib/motion';

  /**
   * Tout ce que mesure la simulation, rangé par sujet, à la place du tableau de bord ; le poste de conduite reste à gauche, pour
   * donner des gaz en lisant. La page n'est montée qu'affichée : fermée, elle ne coûte rien.
   */
  interface Props {
    config: EngineConfig;
    spec: Spec;
    engine: Engine;
    motion: Motion;
    readings: Readings;
    history: TelemetryHistory;
    telemetry: () => Telemetry;
    rpm: number;
    liveHp: number;
    liveTorque: number;
    running: boolean;
    sample: (now: number, gas?: boolean) => void;
  }
  let { config, spec, engine, motion, readings, history, telemetry, rpm, liveHp, liveTorque, running, sample }: Props = $props();

  const isRunning = () => running;
  const SECTIONS = [
    { id: 'engine', label: 'panel.engine' },
    { id: 'driveline', label: 'readings.driveline' },
    { id: 'use', label: 'readings.use' },
    { id: 'sound', label: 'readings.sound' },
    { id: 'time', label: 'readings.time' },
    { id: 'sheet', label: 'readings.sheet' },
    { id: 'values', label: 'table.title' },
  ] as const satisfies { id: string; label: MessageKey }[];
  type SectionId = (typeof SECTIONS)[number]['id'];

  let root: HTMLElement;
  let here = $state<SectionId>('engine');
  const sectionOf = (id: SectionId) => root.querySelector<HTMLElement>(`#readings-${id}`);

  function go(id: SectionId) {
    // Pas d'ancre dans l'adresse : elle porte déjà le moteur.
    sectionOf(id)?.scrollIntoView({ behavior: motion.reduced ? 'auto' : 'smooth', block: 'start' });
    here = id;
  }

  // Le sujet qu'on lit : le dernier dont le haut est passé sous le sommaire.
  onMount(() => {
    const find = () => {
      const line = root.getBoundingClientRect().top + window.scrollY > window.scrollY ? 0 : window.innerHeight * 0.4;
      const passed = SECTIONS.filter(({ id }) => (sectionOf(id)?.getBoundingClientRect().top ?? Infinity) <= line);
      const bottom = window.innerHeight + window.scrollY >= document.documentElement.scrollHeight - 2;
      here = bottom && window.scrollY > 0 ? SECTIONS[SECTIONS.length - 1].id : (passed[passed.length - 1]?.id ?? 'engine');
    };
    window.addEventListener('scroll', find, { passive: true });
    return () => window.removeEventListener('scroll', find);
  });
</script>

<div class="readings-page" bind:this={root} data-testid="readings-page">
  <nav class="toc" aria-label={t('readings.toc')} data-testid="readings-toc" use:heated>
    {#each SECTIONS as item (item.id)}
      <button type="button" aria-current={here === item.id ? 'true' : undefined} onclick={() => go(item.id)} data-testid="toc-{item.id}">{t(item.label)}</button>
    {/each}
  </nav>

  <section class="card wide" id="readings-engine" aria-labelledby="readings-engine-title">
    <h2 id="readings-engine-title">{t('panel.engine')}</h2>
    <div class="engine">
      <GaugeBank {config} {spec} {motion} {readings} {telemetry} running={isRunning} {sample} onrefill={() => engine.refillNitrous()} />
      <div class="beside">
        <PowerCurves {spec} {rpm} {liveHp} {liveTorque} {running} />
        {#if !config.electric}<BatteryGauge {readings} {telemetry} running={isRunning} sample={(now) => sample(now)} />{/if}
      </div>
    </div>
  </section>

  <section class="card" id="readings-driveline" aria-label={t('section.dynamics')}>
    <h2>{t('section.dynamics')}</h2>
    <Dynamics {config} {motion} {readings} {telemetry} running={isRunning} sample={(now) => sample(now)} />
  </section>

  <section class="card" id="readings-use" aria-label={t('conso.title')}>
    <ConsumptionPanel {config} {telemetry} running={isRunning} onreset={() => engine.resetTrip()} />
  </section>

  <section class="card" id="readings-sound" aria-labelledby="readings-sound-title">
    <h2 id="readings-sound-title">{t('readings.sound')}</h2>
    <LevelMeter {telemetry} running={isRunning} sample={(now) => sample(now)} />
    <h3>{t('section.spectrum')}</h3>
    <Spectrum analyser={engine.analyser} {running} />
  </section>

  <section class="card" id="readings-time" aria-label={t('section.trends')}>
    <h2>{t('section.trends')}</h2>
    <Trends {history} redline={spec.redline} peakTorque={spec.peakTorque} topSpeed={spec.topSpeed} />
  </section>

  <div class="wide"><ChartsPanel {history} {engine} {config} {spec} {rpm} {running} /></div>

  <section class="card wide" id="readings-sheet" aria-labelledby="readings-sheet-title">
    <h2 id="readings-sheet-title">{t('readings.sheet')}</h2>
    <SpecSheet {config} {spec} />
  </section>

  <section class="card wide" id="readings-values" aria-labelledby="readings-values-title">
    <h2 id="readings-values-title">{t('table.title')}</h2>
    <ReadingsTable {config} {motion} {readings} {telemetry} running={isRunning} {sample} />
  </section>
</div>

<style>
  .readings-page { display: grid; grid-template-columns: repeat(2, minmax(0, 1fr)); gap: 8px; min-width: 0; align-items: stretch; }
  .wide { grid-column: 1 / -1; min-width: 0; }
  /* Le sommaire reste sous la barre : d'un sujet à l'autre sans remonter. */
  .toc { grid-column: 1 / -1; position: sticky; top: calc(var(--panel-top, 0px) - 8px); z-index: 5; display: flex; flex-wrap: wrap; gap: 2px 22px; margin: 0; padding: 6px 14px 8px; background: var(--bg); }
  .toc button { min-height: 32px; padding: 0 2px; border: 0; background: transparent; color: var(--text-quiet); font-family: var(--display); font-size: 1.25rem; font-weight: 700; line-height: 1; text-transform: uppercase; cursor: pointer; }
  .toc button:hover { color: var(--text); }
  .toc button[aria-current] { color: var(--text); box-shadow: inset 0 -3px 0 var(--heat-text); }
  .card { display: flex; flex-direction: column; gap: 10px; min-width: 0; padding: 12px 14px 14px; background: var(--surface); scroll-margin-top: calc(var(--panel-top, 0px) + 44px); }
  h2, h3 { margin: 0; color: var(--text-dim); font-family: var(--display); font-size: 1.125rem; font-weight: 700; line-height: 1.1; text-transform: uppercase; letter-spacing: 0.01em; }
  .engine { display: grid; grid-template-columns: minmax(0, 1fr) clamp(280px, 32%, 460px); gap: 8px 28px; }
  .beside { display: flex; flex-direction: column; gap: 14px; min-width: 0; }
  @media (max-width: 1180px) {
    .readings-page { grid-template-columns: minmax(0, 1fr); }
    .engine { grid-template-columns: minmax(0, 1fr); }
  }
  @media (max-width: 860px) {
    /* Sur un téléphone, la barre n'est plus collée en haut : le sommaire défile de côté, sur une ligne. */
    .toc { top: 4px; flex-wrap: nowrap; margin: 0 -12px; padding: 4px 12px 6px; overflow-x: auto; scrollbar-width: none; }
    .toc button { flex: none; min-height: 44px; }
    .card { scroll-margin-top: 64px; }
  }
</style>
