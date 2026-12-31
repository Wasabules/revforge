<script lang="ts">
  import { onMount } from 'svelte';
  import Meter from './Meter.svelte';
  import { animate } from '../lib/canvas';
  import { CLUTCH_SMOKE_C } from '../lib/clutchMechanism';
  import type { EngineConfig } from '../lib/config';
  import type { Telemetry } from '../lib/engine';
  import { fixed, t, whole } from '../lib/i18n.svelte';
  import { InstrumentClock, type Readings } from '../lib/instruments';
  import { knockModelled } from '../lib/knock';
  import type { Motion } from '../lib/motion';

  interface Props {
    config: EngineConfig;
    motion: Motion;
    readings: Readings;
    telemetry: () => Telemetry;
    running: () => boolean;
    sample: (now: number) => void;
  }
  let { config, motion, readings, telemetry, running, sample }: Props = $props();

  /** Le voyant de patinage du poste de conduite s'allume ici. */
  const SLIP_WARN = 4;

  const clock = new InstrumentClock();
  let root: HTMLElement;
  let inputNode: HTMLElement;
  let outputNode: HTMLElement;
  let wheelsNode: HTMLElement;
  let peakNode: HTMLElement;

  const knocks = $derived(knockModelled(config));
  const on = (value: () => number) => () => (running() ? value() : 0);

  onMount(() => {
    const stop = animate(root, (_seconds, now) => {
      sample(now);
      clock.run(now);
    }, false);
    const rpm = (value: number) => `${whole(value)} ${t('unit.rpm')}`;
    const stops = [
      clock.number(inputNode, on(() => telemetry().clutchInputRpm), rpm, 10),
      clock.number(outputNode, on(() => telemetry().outputRpm), rpm, 10),
      clock.number(wheelsNode, on(() => telemetry().wheelRpm), rpm),
      clock.number(peakNode, () => readings.peakDb, (value) => (value <= -60 ? '—' : `${whole(value)} dBFS`)),
    ];
    return () => {
      stop();
      stops.forEach((item) => item());
    };
  });
</script>

<div class="dynamics" bind:this={root} data-testid="dynamics">
  <div class="meters">
    <Meter id="throttle" label={t('meter.throttle')} note={t('meter.throttle.note')} unit="%" min={0} max={100} {clock} read={on(() => telemetry().throttle * 100)} format={(value) => whole(value)} />
    <Meter id="load" label={t('meter.load')} note={t('meter.load.note')} unit="%" min={0} max={100} {clock} read={on(() => telemetry().load * 100)} format={(value) => whole(value)} />
    <Meter id="accel" label={t('meter.accel')} note={t('meter.accel.note')} unit="g" min={-1.5} max={1.5} zero={0} ticks={[-1.5, 0, 1.5]} digits={2} signed {clock} read={() => readings.accelG} format={(value) => fixed(value, Math.abs(value) === 1.5 ? 1 : 2)} />
    <Meter id="slip" label={t('meter.slip')} note={t('meter.slip.note')} unit="m/s" min={-2} max={8} zero={0} ticks={[-2, 0, 8]} warnAt={SLIP_WARN} digits={1} signed {clock} read={on(() => telemetry().slip)} format={(value) => fixed(value, 1)} />
    {#if !config.electric}
      <Meter id="clutch-kw" label={t('meter.clutchKw')} note={t('meter.clutchKw.note')} unit="kW" min={0} max={30} digits={1} {clock} read={on(() => telemetry().clutchSlipKw)} format={(value) => fixed(value, 1)} />
      <Meter id="clutch-c" label={t('meter.clutchC')} note={t('meter.clutchC.note')} unit="°C" min={0} max={400} warnAt={CLUTCH_SMOKE_C} {clock} read={() => motion.clutchSurface} format={(value) => whole(value)} />
      {#if knocks}
        <Meter id="knock" label={t('meter.knock')} note={t('meter.knock.note')} unit="°" min={0} max={20} digits={1} {clock} read={on(() => telemetry().knockRetard)} format={(value) => fixed(value, 1)} />
      {/if}
      <Meter id="wear" label={t('meter.wear')} note={t('meter.wear.note')} unit="%" min={0} max={100} dangerAt={100} {clock} read={() => telemetry().boxWear * 100} format={(value) => whole(value)} />
    {/if}
  </div>
  <dl class="shafts">
    <div><dt>{t('stat.input')}</dt><dd data-testid="stat-input" bind:this={inputNode}>—</dd></div>
    <div><dt>{t('stat.output')}</dt><dd data-testid="stat-output" bind:this={outputNode}>—</dd></div>
    <div><dt>{t('stat.wheels')}</dt><dd data-testid="stat-wheels" bind:this={wheelsNode}>—</dd></div>
    <div><dt>{t('stat.peak')}</dt><dd data-testid="stat-peak" bind:this={peakNode}>—</dd></div>
  </dl>
</div>

<style>
  .dynamics { display: flex; flex-direction: column; gap: 10px; flex: 1; }
  .meters { display: grid; grid-template-columns: repeat(auto-fit, minmax(165px, 1fr)); gap: 8px 16px; }
  .shafts { display: grid; grid-template-columns: repeat(auto-fit, minmax(84px, 1fr)); gap: 4px 12px; margin: 0; padding-top: 4px; }
  dt { color: var(--text-dim); font-size: var(--type-label); letter-spacing: 0.02em; }
  dd { margin: 0; font-size: var(--type-body); font-weight: 600; font-variant-numeric: tabular-nums; white-space: nowrap; }
</style>
