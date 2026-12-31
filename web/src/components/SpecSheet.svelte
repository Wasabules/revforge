<script lang="ts">
  import { firingOrderOf } from '../lib/architecture';
  import { blockText } from '../lib/carText';
  import { ASPIRATIONS, BODIES, BOX_KINDS, DRIVES, FUELS, TYRES, isOpenBody, isRotary, strokeMm, type EngineConfig } from '../lib/config';
  import type { Spec } from '../lib/engine';
  import { fixed, t, whole } from '../lib/i18n.svelte';

  /** La fiche technique : ce que le C++ calcule de ce réglage, moteur arrêté. Rien n'y bouge en roulant. */
  interface Props {
    config: EngineConfig;
    spec: Spec;
  }
  let { config, spec }: Props = $props();

  type Row = [label: string, value: string];
  const label = <T extends string>(list: { value: T; label: string }[], value: T) => list.find((item) => item.value === value)?.label ?? '';
  const rpm = (value: number) => `${whole(value)} ${t('unit.rpm')}`;
  const at = (value: string, atRpm: number) => `${value} ${t('curves.atRpm', { rpm: whole(atRpm) })}`;

  const groups = $derived.by((): { title: string; rows: Row[] }[] => {
    if (spec.peakHp <= 0) return [];
    const c = config;
    const combustion = !c.electric;
    const rotary = isRotary(c);
    const valves = combustion && !rotary && spec.valves.floatRpm > 0;
    const { box, cam } = spec;
    const performance: Row[] = [
      [t('common.power'), combustion ? at(`${whole(spec.peakHp)} ${t('unit.hp')}`, spec.peakHpRpm) : `${whole(spec.peakHp)} ${t('unit.hp')}`],
      [t('common.torque'), combustion ? at(`${whole(spec.peakTorque)} Nm`, spec.peakTorqueRpm) : `${whole(spec.peakTorque)} Nm`],
      ...(combustion ? [[t('sheet.specific'), `${whole(spec.peakHp / (c.displacementCc / 1000))} ${t('unit.hpPerL')}`] as Row] : []),
      [t('spec.weightRatio'), `${whole((spec.peakHp / c.massKg) * 1000)} ${t('unit.hpPerTon')}`],
      [t('spec.zeroTo100'), Number.isNaN(spec.zeroTo100) ? '…' : spec.zeroTo100 > 0 ? `${fixed(spec.zeroTo100, 1)} s` : '—'],
      [t('spec.topSpeed'), `${whole(spec.topSpeed)} km/h`],
    ];
    const engine: Row[] = !combustion ? [] : [
      [t('builder.layout'), blockText(c)],
      ...(c.cylinders > 1 && !rotary ? [[t('sheet.firing'), firingOrderOf(c).join('-')] as Row] : []),
      [t('builder.displacement'), `${whole(c.displacementCc)} ${t('unit.cc')}`],
      ...(rotary ? [] : [[t('sheet.boreStroke'), `${fixed(c.boreMm, 1)} × ${fixed(strokeMm(c), 1)} mm`] as Row]),
      ...(spec.combustion.ratio > 0 ? [[t('builder.compression'), t('builder.compression.value', { ratio: fixed(spec.combustion.ratio, 1) })] as Row] : []),
      [t('builder.idle'), rpm(spec.idle)],
      [t('builder.redline'), rpm(spec.redline)],
      ...(rotary ? [] : [[t('sheet.pistonSpeed'), `${fixed((2 * strokeMm(c) * spec.redline) / 60_000, 1)} m/s`] as Row]),
      ...(spec.ecu.exhaustC > 0 ? [[t('sheet.exhaust'), `${whole(spec.ecu.exhaustC)} °C`] as Row] : []),
    ];
    const breathing: Row[] = !combustion ? [] : [
      [t('sheet.fuel'), label(FUELS, c.fuel)],
      [t('sheet.aspiration'), label(ASPIRATIONS, c.aspiration)],
      ...(c.aspiration !== 'natural' ? [[t('sheet.boost'), `${fixed(c.boostBar, 1)} bar`] as Row] : []),
      ...(c.aspiration === 'turbo' && spec.turboWheelMm > 0 ? [[t('sheet.wheel'), `${spec.turboUnits > 1 ? `${spec.turboUnits} × ` : ''}${whole(spec.turboWheelMm)} mm`] as Row] : []),
      ...(spec.chargerRatio > 0 && (c.aspiration === 'supercharger' || (c.aspiration === 'turbo' && c.turboLayout === 'twincharger')) ? [[t('sheet.chargerRatio'), `${fixed(spec.chargerRatio, 2)}:1`] as Row] : []),
      ...(spec.nitrousRpm > 0 ? [[t('sheet.nitrous'), rpm(spec.nitrousRpm)] as Row] : []),
      ...(spec.carb.throats > 0 ? [[t('sheet.carb'), `${spec.carb.throats} × ${whole(spec.carb.throatMm)} mm`] as Row] : []),
      ...(spec.injection.railBar > 0 ? [[t('sheet.rail'), `${whole(spec.injection.railBar)} bar`] as Row] : []),
      [t('sheet.intakeDrop'), `${fixed(spec.intakeDropKpa, 1)} kPa`],
      ...(valves ? [
        [t('sheet.lift'), `${fixed(cam.liftMm, 1)} mm`] as Row,
        [t('sheet.overlap'), `${whole(cam.overlap)}°`] as Row,
        [t('sheet.float'), rpm(spec.valves.floatRpm)] as Row,
      ] : []),
    ];
    const driveline: Row[] = [
      ...(combustion ? [[t('common.gearbox'), label(BOX_KINDS, c.boxKind)] as Row] : []),
      ...(box.cvt || box.roller ? [[t('sheet.span'), `${fixed((box.cvt ?? box.roller)!.low, 2)} – ${fixed((box.cvt ?? box.roller)!.high, 2)}`] as Row] : []),
      ...(box.finalDrive > 0 ? [[t('box.final.ratio'), `${fixed(box.finalDrive, 2)}:1`] as Row] : []),
      ...(box.limit > 0 ? [[t('sheet.limit'), `${whole(box.limit)} Nm`] as Row] : []),
      ...(box.cvt || box.roller ? [] : box.gears.map((g): Row => [t('sheet.gear', { gear: g.gear }), t('sheet.gear.value', { ratio: fixed(g.overall, 2), kmh: whole(g.topKmh) })])),
    ];
    const car: Row[] = [
      [t('builder.body'), label(BODIES, c.body)],
      [t('builder.mass'), `${whole(c.massKg)} kg`],
      ...(isOpenBody(c) ? [] : [[t('builder.drive'), label(DRIVES, c.drive)] as Row]),
      [t('builder.tyre'), `${label(TYRES, c.tyre)} · ${whole(c.rimInch)} ${t('unit.inches')}`],
    ];
    return [
      { title: t('sheet.performance'), rows: performance },
      { title: t('panel.engine'), rows: engine },
      { title: t('sheet.breathing'), rows: breathing },
      { title: t('panel.gearbox'), rows: driveline },
      { title: t('panel.car'), rows: car },
    ].filter((group) => group.rows.length > 0);
  });
</script>

<div class="sheet" data-testid="spec-sheet">
  {#each groups as group (group.title)}
    <section>
      <h3>{group.title}</h3>
      <dl>
        {#each group.rows as [name, value] (name)}
          <div><dt>{name}</dt><dd>{value}</dd></div>
        {/each}
      </dl>
    </section>
  {/each}
</div>

<style>
  .sheet { columns: 300px; column-gap: 28px; }
  section { margin-bottom: 18px; break-inside: avoid; }
  h3 { margin: 0 0 4px; font-size: var(--type-body); font-weight: 600; }
  dl { margin: 0; }
  dl div { display: flex; justify-content: space-between; align-items: baseline; gap: 12px; padding: 4px 0; border-top: 1px solid var(--line); font-size: var(--type-body); }
  dt { color: var(--text-dim); }
  dd { margin: 0; text-align: right; font-variant-numeric: tabular-nums; }
</style>
