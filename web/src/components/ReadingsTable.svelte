<script lang="ts">
  import { onMount } from 'svelte';
  import { animate } from '../lib/canvas';
  import type { EngineConfig } from '../lib/config';
  import { KW_TO_HP, gearLabel, type Telemetry } from '../lib/engine';
  import { ATMOSPHERE_BAR } from '../lib/history';
  import { fixed, t, whole } from '../lib/i18n.svelte';
  import type { Readings } from '../lib/instruments';
  import { knockModelled } from '../lib/knock';
  import type { Motion } from '../lib/motion';

  /** Toutes les valeurs, en texte, rangées par sujet, chacune avec son origine : le jumeau des jauges, et ce qu'aucune ne montre. */
  interface Props {
    config: EngineConfig;
    motion: Motion;
    readings: Readings;
    telemetry: () => Telemetry;
    running: () => boolean;
    /** Lit la simulation pour cette image. `gas` : la moitié de ces lignes vient du modèle du gaz, il doit avancer. */
    sample: (now: number, gas: boolean) => void;
  }
  let { config, motion, readings, telemetry, running, sample }: Props = $props();

  /** Quatre lectures par seconde : le temps de lire un chiffre. */
  const REFRESH_MS = 250;

  interface Row { label: string; value: () => string; source: () => string }
  interface Group { title: string; rows: Row[] }
  const sim = () => t('source.sim');
  const gasModel = () => t('source.gas');
  const calculated = () => t('source.derived');
  const estimate = () => t('source.estimate');
  const percent = (value: number) => t('unit.percent', { value: whole(value) });
  const rpm = (value: number) => `${whole(value)} ${t('unit.rpm')}`;
  /** Une valeur qui n'existe que moteur lancé : un tiret avant, pas le zéro de la télémétrie au repos. */
  const live = (value: (now: Telemetry) => string) => () => (running() ? value(telemetry()) : '—');
  const row = (label: string, value: () => string, source: () => string = sim): Row => ({ label, value, source });
  const yesNo = (value: number) => t(value > 0 ? 'readings.on' : 'readings.off');

  /** L'étape d'un séquentiel, dans l'ordre de `TwinTurboState::stage`. */
  const STAGE_KEYS = ['twinStage.0', 'twinStage.1', 'twinStage.2'] as const;

  const combustion = $derived(!config.electric);
  const spark = $derived(combustion && (config.layout === 'rotary' || config.fuel !== 'diesel'));
  const turbo = $derived(combustion && config.aspiration === 'turbo');
  const charger = $derived(combustion && config.aspiration === 'supercharger');
  const twin = $derived(turbo && (config.turboLayout === 'twin_parallel' || config.turboLayout === 'twin_sequential'));
  const filtered = $derived(combustion && config.particulateFilter && (config.fuel === 'diesel' || config.fuelSystem === 'direct') && config.layout !== 'rotary');
  const knocks = $derived(knockModelled(config));

  const groups = $derived.by((): Group[] => [
    { title: t('readings.driving'), rows: [
      row(t('tacho.label'), () => rpm(telemetry().rpm)),
      row(t('common.speed'), () => `${whole(telemetry().speed)} km/h`),
      row(t('common.gear'), () => gearLabel(telemetry())),
      row(t('common.power'), () => `${whole(Math.max(telemetry().power, 0) * KW_TO_HP)} ${t('unit.hp')}`),
      row(t('common.torque'), () => `${whole(telemetry().torque)} Nm`),
      row(t('meter.throttle'), () => percent(telemetry().throttle * 100)),
      row(t('meter.load'), () => percent(telemetry().load * 100)),
      row(t('meter.accel'), () => `${fixed(readings.accelG, 2)} g`, calculated),
    ] },
    ...(combustion ? [{ title: t('readings.gas'), rows: [
      row(t('gauge.manifold'), () => `${fixed(readings.manifoldBar, 2)} bar`, gasModel),
      row(t('gauge.collector'), () => `${whole(readings.collectorC)} °C`, gasModel),
      row(t('gauge.tailpipeName'), () => `${whole(readings.tailpipeC)} °C`, gasModel),
      row(t('gauge.back'), () => `${fixed(readings.backBar, 2)} bar`, gasModel),
      row(t('readings.intakeAir'), live((now) => `${whole(now.intakeAirC)} °C`)),
      ...(config.egr && config.layout !== 'rotary' ? [row(t('readings.egr'), live((now) => percent(now.egrShare * 100)))] : []),
      ...(filtered ? [
        row(t('gauge.dpf'), live((now) => percent(now.dpfLoad * 100))),
        row(t('readings.dpfDrop'), live((now) => `${whole(now.dpfKpa)} kPa`)),
      ] : []),
    ] }] : []),
    ...(turbo || charger || (spark && (config.waterInjection || config.nitrousKw > 0)) ? [{ title: t('readings.charging'), rows: [
      ...(turbo ? [
        row(t('live.turbo'), () => `${fixed(telemetry().boost * config.boostBar, 2)} bar`),
        row(t('readings.boostTarget'), live((now) => `${fixed(Math.max(now.boostTargetBar - ATMOSPHERE_BAR, 0), 2)} bar`)),
        row(t('gauge.turbineName'), () => rpm((telemetry() as Telemetry & { turbineRpm?: number }).turbineRpm ?? motion.turbineRpm(config)), calculated),
        row(t('gauge.turbineInlet'), () => `${whole(telemetry().turboGasC)} °C`),
        row(t('readings.wastegate'), live((now) => percent(now.turboWastegate * 100))),
      ] : []),
      // Deux turbos, twincharger, aubes : ce que `twin_turbo.cpp` calcule.
      ...(twin ? [row(t('live.turbo2'), () => rpm(telemetry().turbo2Rpm))] : []),
      ...(turbo && config.turboLayout === 'twin_sequential' ? [row(t('live.twinStage'), () => t(STAGE_KEYS[Math.min(Math.max(Math.round(telemetry().twinStage), 0), 2)]))] : []),
      ...(turbo && config.turboLayout === 'twincharger' ? [
        row(t('live.chargerClutch'), () => t(telemetry().chargerClutch > 0 ? 'live.clutchEngaged' : 'live.clutchOpen')),
        row(t('gauge.chargerName'), () => rpm(telemetry().chargerRpm)),
      ] : []),
      ...(turbo && config.variableGeometry ? [row(t('live.vanes'), () => t('live.vanesValue', { open: whole(telemetry().turboVane * 100) }))] : []),
      ...(turbo && config.fuel === 'petrol' && config.antiLag !== 'off' ? [
        row(t('gauge.antiLagHeat'), () => `${fixed(telemetry().antiLagHeatKw, 1)} kW`),
        row(t('gauge.antiLagLost'), () => `${whole(telemetry().antiLagLostNm)} Nm`),
      ] : []),
      ...(charger ? [
        row(t('live.charger'), () => `${fixed(telemetry().boost * config.boostBar, 2)} bar`),
        row(t('gauge.chargerName'), () => rpm(telemetry().chargerRpm)),
        row(t('gauge.chargerKw'), () => `${fixed(telemetry().chargerKw, 1)} kW`),
      ] : []),
      row(t('readings.chargeAir'), live((now) => `${whole(now.chargeC)} °C`)),
      ...(spark && config.waterInjection ? [row(t('readings.water'), live((now) => `${fixed(now.waterGps, 1)} g/s`))] : []),
      ...(spark && config.nitrousKw > 0 ? [
        row(t('gauge.nitrous'), live((now) => `${whole(now.nitrousBar)} bar`)),
        row(t('readings.nitrousLeft'), live((now) => `${fixed(now.nitrousKg, 2)} kg`)),
      ] : []),
    ] }] : []),
    // Le calculateur : ce qu'il demande et ce qu'il coupe, lu de la simulation. Avance et richesse sur un moteur à étincelle.
    ...(combustion || config.tractionControl !== 'off' ? [{ title: t('readings.ecu'), rows: [
      ...(spark ? [
        row(t('gauge.ecuAdvance'), () => `${telemetry().ecuAdvance > 0 ? '+' : ''}${fixed(telemetry().ecuAdvance, 1)}°`),
        row(t('gauge.ecuLambda'), () => (telemetry().ecuLambda > 0 ? fixed(telemetry().ecuLambda, 2) : '—')),
      ] : []),
      ...(knocks ? [
        row(t('table.sparkAdvance'), () => `${fixed(telemetry().sparkAdvance, 1)}°`),
        row(t('table.knockLimit'), () => `${fixed(telemetry().knockLimit, 1)}°`),
        row(t('meter.knock'), () => `${fixed(telemetry().knockRetard, 1)}°`),
        row(t('table.knockShare'), () => percent(telemetry().knockShare * 100)),
      ] : []),
      ...(combustion ? [row(t('gauge.ecuFired'), () => percent(telemetry().ecuFired * 100))] : []),
      ...(config.tractionControl !== 'off' ? [row(t('gauge.ecuTraction'), () => percent(telemetry().ecuTraction * 100))] : []),
    ] }] : []),
    ...(combustion ? [{ title: t('readings.thermal'), rows: [
      row(t('gauge.coolant'), () => `${whole(readings.coolantC)} °C`),
      row(t('gauge.oil'), () => `${whole(readings.oilC)} °C`),
      row(t('readings.metal'), live((now) => `${whole(now.metalC)} °C`)),
      row(t('readings.thermostat'), live((now) => percent(now.thermostat * 100))),
      row(t('readings.fan'), live((now) => yesNo(now.fan))),
      row(t('readings.viscosity'), live((now) => `${whole(now.oilViscosity)} mPa·s`)),
      row(t('readings.friction'), live((now) => `${whole(now.warmFrictionNm + now.coldFrictionNm)} Nm`)),
      row(t('gauge.battery'), () => `${fixed(readings.batteryV, 1)} V`),
      row(t('readings.batteryCharge'), live((now) => percent(now.batteryCharge * 100))),
    ] }] : []),
    { title: t('readings.driveline'), rows: [
      row(t('stat.input'), () => rpm(telemetry().clutchInputRpm)),
      row(t('stat.output'), () => rpm(telemetry().outputRpm)),
      row(t('stat.wheels'), () => rpm(telemetry().wheelRpm)),
      row(t('meter.slip'), () => `${fixed(telemetry().slip, 1)} m/s`),
      ...(combustion ? [
        row(t('readings.clutchTorque'), live((now) => `${whole(now.clutchTorque)} Nm`)),
        row(t('meter.clutchKw'), () => `${fixed(telemetry().clutchSlipKw, 1)} kW`),
        row(t('meter.clutchC'), () => `${whole(motion.clutchSurface)} °C`, calculated),
        row(t('meter.wear'), () => percent(telemetry().boxWear * 100)),
      ] : []),
      ...(combustion && config.boxKind === 'cvt' ? [
        row(t('readings.cvtRatio'), live((now) => fixed(now.cvtRatio, 2))),
        row(t('readings.cvtClamp'), live((now) => `${whole(now.cvtClampBar)} bar`)),
      ] : []),
    ] },
    { title: t('readings.use'), rows: [
      ...(combustion ? [
        row(t('table.fuel'), () => `${fixed(running() ? telemetry().fuelLph : 0, 1)} L/h`, estimate),
        row(t('table.oil'), () => `${fixed(running() ? telemetry().oilGph : 0, 1)} g/h`, estimate),
      ] : [row(t('conso.energyNow'), live((now) => `${fixed(now.energyKwhPer100km, 1)} kWh/100 km`), estimate)]),
    ] },
    { title: t('readings.sound'), rows: [
      row(t('level.title'), () => `${whole(telemetry().levelDbA)} dB(A)`),
      row(t('stat.peak'), () => (readings.peakDb <= -60 ? '—' : `${whole(readings.peakDb)} dBFS`)),
    ] },
  ]);

  let root: HTMLElement;
  /** Un texte par ligne, dans l'ordre des groupes : seul lui change quatre fois par seconde. */
  let cells = $state.raw<string[]>([]);
  const starts = $derived(groups.map((_, i) => groups.slice(0, i).reduce((sum, group) => sum + group.rows.length, 0)));

  onMount(() => {
    let last = -REFRESH_MS;
    return animate(root, (_seconds, now) => {
      motion.meterWanted = true;
      sample(now, true);
      if (now - last < REFRESH_MS) return;
      last = now;
      cells = groups.flatMap((group) => group.rows.map((item) => item.value()));
    }, false);
  });
</script>

<div class="readings" data-testid="readings-table" bind:this={root}>
  {#each groups as group, g (group.title)}
    <table>
      <caption>{group.title}</caption>
      <thead><tr><th scope="col">{t('table.reading')}</th><th scope="col">{t('table.value')}</th><th scope="col">{t('table.source')}</th></tr></thead>
      <tbody>
        {#each group.rows as item, i (item.label)}
          <tr><th scope="row">{item.label}</th><td>{cells[starts[g] + i] ?? '—'}</td><td>{item.source()}</td></tr>
        {/each}
      </tbody>
    </table>
  {/each}
</div>

<style>
  .readings { columns: 380px; column-gap: 28px; }
  table { width: 100%; margin: 0 0 18px; border-collapse: collapse; break-inside: avoid; font-size: var(--type-body); font-variant-numeric: tabular-nums; }
  caption { padding: 0 0 4px; color: var(--text); font-weight: 600; text-align: left; }
  /* Les en-têtes se répètent à chaque sujet : dits aux aides techniques, pas écrits sept fois. */
  thead { position: absolute; width: 1px; height: 1px; overflow: hidden; clip-path: inset(50%); }
  th, td { padding: 4px 8px 4px 0; border-top: 1px solid var(--line); font-weight: 400; text-align: right; vertical-align: baseline; }
  th[scope='row'] { color: var(--text-dim); text-align: left; }
  td { color: var(--text); white-space: nowrap; }
  td:last-child { padding-right: 0; width: 34%; color: var(--text-quiet); font-size: var(--type-small); }
  @media (max-width: 860px) {
    td:last-child { white-space: normal; }
  }
</style>
