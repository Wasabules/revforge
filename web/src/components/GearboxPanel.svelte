<script lang="ts">
  import Choices from './Choices.svelte';
  import GearsChart from './GearsChart.svelte';
  import Slider from './Slider.svelte';
  import TunedSlider from './TunedSlider.svelte';
  import { BOX_FAMILIES, BOX_FLYWHEELS, BOX_KINDS, BOX_MODELS, BOX_TEETH, LIMITS, finalLimits, gearRatios, torqueLimits, type BoxFamily, type EngineConfig } from '../lib/config';
  import type { Spec } from '../lib/engine';
  import { fixed, t, whole } from '../lib/i18n.svelte';

  interface Props {
    config: EngineConfig;
    shown: EngineConfig;
    spec: Spec;
    rpm: number;
    speed: number;
    gear: number;
    /** Une CVT : le rapport qu'elle simule, 0 en D. */
    step?: number;
    running: boolean;
    onapply: (next: Partial<EngineConfig>) => void;
    onlive: (next: Partial<EngineConfig>) => void;
  }
  let { config, shown, spec, rpm, speed, gear, step = 0, running, onapply, onlive }: Props = $props();

  const AUTO = 'auto';
  const CHOSEN = 'chosen';
  const CHOICE_FINAL = [
    { value: AUTO, get label() { return t('box.final.auto'); } },
    { value: CHOSEN, get label() { return t('box.final.chosen'); } },
  ];
  const CHOICE_LIMIT = [
    { value: AUTO, get label() { return t('box.limit.auto'); } },
    { value: CHOSEN, get label() { return t('box.limit.chosen'); } },
  ];
  const CHOICE_MODULE = [
    { value: AUTO, get label() { return t('box.module.auto'); } },
    { value: CHOSEN, get label() { return t('box.module.chosen'); } },
  ];
  const GEAR_COUNTS = [
    { value: 0, get label() { return t('box.gears.auto'); } },
    ...[4, 5, 6, 7, 8].map((value) => ({ value, get label() { return t('spec.gears.many', { gears: value }); } })),
  ];

  const box = $derived(spec.box);
  const kindHelp = $derived(BOX_KINDS.find((item) => item.value === config.boxKind)?.help ?? '');
  const familyHelp = $derived(BOX_FAMILIES.find((item) => item.value === config.boxFamily)?.help ?? '');
  const decimal = (value: number, digits = 2) => fixed(value, digits);

  /** Une boîte du catalogue reste choisie tant que ses réglages n'ont pas bougé. */
  const modelId = $derived(BOX_MODELS.find((model) => Object.entries(model.settings).every(([key, value]) => config[key as keyof EngineConfig] === value))?.id ?? '');
  const modelNote = $derived(BOX_MODELS.find((model) => model.id === modelId)?.note ?? t('box.model.tuned'));

  /** Passer en sur mesure part des rapports actuels : rien ne saute. */
  function chooseFamily(value: BoxFamily) {
    if (value === 'custom' && config.boxFamily !== 'custom') {
      const ratios = box.gears.map((g) => g.ratio.toFixed(3)).join(',');
      onapply({ boxFamily: value, boxRatios: ratios, boxGears: box.gears.length });
    } else {
      onapply({ boxFamily: value, boxRatios: value === 'custom' ? config.boxRatios : '' });
    }
  }

  function chooseGears(value: number) {
    // Sur mesure, le nombre de rapports et leurs valeurs vont ensemble.
    if (config.boxFamily === 'custom' && value > 0) {
      const ratios = gearRatios(config);
      const next = Array.from({ length: value }, (_, i) => ratios[i] ?? (ratios[ratios.length - 1] ?? 1) * 0.85 ** (i - ratios.length + 1));
      onapply({ boxGears: value, boxRatios: next.map((ratio) => ratio.toFixed(3)).join(',') });
    } else {
      onapply({ boxGears: value, ...(config.boxFamily === 'custom' ? { boxFamily: 'matched' as BoxFamily, boxRatios: '' } : {}) });
    }
  }

  function ratioChange(index: number, value: number): Partial<EngineConfig> {
    const ratios = gearRatios(shown);
    ratios[index] = value;
    return { boxRatios: ratios.map((ratio) => ratio.toFixed(3)).join(',') };
  }

  // Une courroie est dimensionnée pour le couple que le convertisseur multiplie au départ, par deux ou presque.
  const rollers = $derived(config.boxKind === 'rollers');
  const cvt = $derived(config.boxKind === 'cvt');
  /** Ni pignons ni synchros : une courroie entre deux poulies, d'acier ou de caoutchouc. */
  const pulleyBox = $derived(cvt || rollers);
  const variator = $derived(box.cvt ?? box.roller);
  const tooWeak = $derived(box.limit > 0 && spec.peakTorque * (box.cvt ? 2 : 1) > box.limit);

  /** D'un variateur à des pignons, ou l'inverse, les rapports sur mesure ne veulent plus dire la même chose ; ni le pont, d'un scooter à une voiture. */
  function chooseKind(boxKind: EngineConfig['boxKind']) {
    const same = (kind: EngineConfig['boxKind']) => (kind === 'cvt' || kind === 'rollers' ? kind : 'gears');
    if (same(boxKind) === same(config.boxKind)) return onapply({ boxKind });
    const scooter = boxKind === 'rollers' || config.boxKind === 'rollers';
    onapply({ boxKind, boxFamily: 'matched', boxRatios: '', boxGears: 0, ...(scooter ? { boxFinal: 0, boxLimit: 0, boxRollerG: 0, boxClutchIn: 0, boxContraSpring: 0 } : {}) });
  }
  const pulleys = $derived(gearRatios(config));
  const pulleyChange = (index: 0 | 1, value: number): Partial<EngineConfig> => ({ boxRatios: [index === 0 ? value : pulleys[0], index === 1 ? value : pulleys[pulleys.length - 1]].map((ratio) => ratio.toFixed(3)).join(',') });
  const CHOICE_PULLEYS = [
    { value: AUTO, get label() { return t('cvt.ratios.auto'); } },
    { value: CHOSEN, get label() { return t('cvt.ratios.chosen'); } },
  ];
</script>

<div class="box" data-testid="gearbox-panel">
  {#if config.electric}
    <p class="help">{t('box.electricHelp')}</p>
    <p class="summary" data-testid="box-summary">
      {#if box.gears[0]}{t('box.stages', { a: box.gears[0].driver, b: box.gears[0].driven, c: box.finalPinion, d: box.finalRing, overall: decimal(box.gears[0].overall) })}{/if}
    </p>
  {:else}
    <label class="pick">
      <span>{t('box.model')}</span>
      <select value={modelId} data-testid="box-model" onchange={(event) => {
        const chosen = BOX_MODELS.find((model) => model.id === event.currentTarget.value);
        if (chosen) onapply(chosen.settings);
        else onapply({ boxKind: 'synchro', boxGears: 0, boxFamily: 'matched', boxRatios: '', boxFinal: 0, boxTeeth: 'helical', boxHelix: 0, boxModule: 0, boxLimit: 0, boxFlywheel: 'single', boxRollerG: 0, boxClutchIn: 0, boxContraSpring: 0 });
      }}>
        <option value="">{t('box.model.built')}</option>
        {#each BOX_MODELS as model (model.id)}
          <option value={model.id}>{model.label}</option>
        {/each}
      </select>
      <small>{modelNote}</small>
    </label>

    <div class="columns">
      <div class="column">
        <div>
          <Choices label={t('box.type')} options={BOX_KINDS} value={config.boxKind} onchange={chooseKind} />
          <p class="help">{kindHelp}</p>
          {#if pulleyBox}<p class="help">{t(rollers ? 'rollers.help' : 'cvt.help')}</p>{/if}
        </div>
        {#if pulleyBox}
          {#if cvt}
            <Choices label={t('cvt.steps')} options={GEAR_COUNTS} value={config.boxGears} onchange={(boxGears) => onapply({ boxGears })} />
          {/if}
          <div>
            <Choices label={t('cvt.ratios')} options={CHOICE_PULLEYS} value={config.boxFamily === 'custom' ? CHOSEN : AUTO}
              onchange={(value) => onapply(value === CHOSEN && variator ? { boxFamily: 'custom', boxRatios: `${variator.low.toFixed(3)},${variator.high.toFixed(3)}` } : { boxFamily: 'matched', boxRatios: '' })} />
            {#if config.boxFamily === 'custom' && pulleys.length > 1}
              <div class="ratios" data-testid="cvt-ratios">
                <Slider label={t('cvt.low')} value={pulleys[0]} {...LIMITS.cvtLow} format={(value) => decimal(value)}
                  oninput={(value) => onlive(pulleyChange(0, value))} onchange={(value) => onapply(pulleyChange(0, value))} />
                <Slider label={t('cvt.high')} value={pulleys[pulleys.length - 1]} {...(rollers ? LIMITS.rollerHigh : LIMITS.cvtHigh)} format={(value) => decimal(value)}
                  oninput={(value) => onlive(pulleyChange(1, value))} onchange={(value) => onapply(pulleyChange(1, value))} />
              </div>
            {/if}
          </div>
        {:else}
        <Choices label={t('box.gears')} options={GEAR_COUNTS} value={config.boxGears} onchange={chooseGears} />
        <div>
          <Choices label={t('box.family')} options={BOX_FAMILIES} value={config.boxFamily} onchange={chooseFamily} />
          <p class="help">{familyHelp}</p>
        </div>
        {#if config.boxFamily === 'custom'}
          <div class="ratios" data-testid="box-ratios">
            {#each gearRatios(config) as ratio, i (i)}
              <Slider label={t('box.ratio', { gear: i + 1 })} value={ratio} {...LIMITS.boxRatio} format={(value) => decimal(value, 3)}
                oninput={(value) => onlive(ratioChange(i, value))} onchange={(value) => onapply(ratioChange(i, value))} />
            {/each}
          </div>
        {/if}
        {/if}
        <div>
          <Choices label={t('box.final')} options={CHOICE_FINAL} value={config.boxFinal > 0 ? CHOSEN : AUTO} onchange={(value) => onapply({ boxFinal: value === CHOSEN ? Math.round(box.finalDrive * 100) / 100 : 0 })} />
          {#if config.boxFinal > 0}
            <Slider label={t('box.final.ratio')} value={config.boxFinal} {...finalLimits(config.boxKind)} format={(value) => decimal(value)}
              oninput={(boxFinal) => onlive({ boxFinal })} onchange={(boxFinal) => onapply({ boxFinal })} />
          {/if}
        </div>
      </div>
      <div class="column">
        {#if rollers && box.roller}
          <TunedSlider label={t('rollers.mass')} value={shown.boxRollerG} {...LIMITS.boxRollerG} start={Math.round(box.roller.stockRollerG * 10) / 10} testid="roller-mass"
            format={(value) => `${decimal(value, 1)} g`} help={t('rollers.mass.help', { grams: decimal(box.roller.stockRollerG, 1), rpm: whole(box.roller.heldRpm) })}
            onlive={(boxRollerG) => onlive({ boxRollerG })} onapply={(boxRollerG) => onapply({ boxRollerG })} />
          <TunedSlider label={t('rollers.clutchIn')} value={shown.boxClutchIn} {...LIMITS.boxClutchIn} start={Math.round(box.roller.stockClutchInRpm / 50) * 50} testid="clutch-in"
            format={(value) => `${whole(value)} ${t('unit.rpm')}`} help={t('rollers.clutchIn.help', { rpm: whole(box.roller.clutchInRpm) })}
            onlive={(boxClutchIn) => onlive({ boxClutchIn })} onapply={(boxClutchIn) => onapply({ boxClutchIn })} />
          <TunedSlider label={t('rollers.spring')} value={shown.boxContraSpring} {...LIMITS.boxContraSpring} start={100} testid="contra-spring"
            format={(percent) => t('unit.percent', { value: percent })} help={t('rollers.spring.help')}
            onlive={(boxContraSpring) => onlive({ boxContraSpring })} onapply={(boxContraSpring) => onapply({ boxContraSpring })} />
        {/if}
        {#if !pulleyBox}
        <Choices label={t('box.teeth')} options={BOX_TEETH} value={config.boxTeeth} onchange={(boxTeeth) => onapply({ boxTeeth })} />
        {#if config.boxTeeth === 'helical'}
          <Slider label={t('box.helixAngle')} value={config.boxHelix > 0 ? config.boxHelix : box.helix || 28} {...LIMITS.boxHelix} format={(value) => `${Math.round(value)}°`}
            oninput={(boxHelix) => onlive({ boxHelix })} onchange={(boxHelix) => onapply({ boxHelix })} />
        {/if}
        <div>
          <Choices label={t('box.module')} options={CHOICE_MODULE} value={config.boxModule > 0 ? CHOSEN : AUTO} onchange={(value) => onapply({ boxModule: value === CHOSEN ? Math.round(box.moduleMm * 20) / 20 : 0 })} />
          {#if config.boxModule > 0}
            <Slider label={t('box.module')} value={config.boxModule} {...LIMITS.boxModule} format={(value) => `${decimal(value)} mm`}
              oninput={(boxModule) => onlive({ boxModule })} onchange={(boxModule) => onapply({ boxModule })} />
            <p class="help">{t('box.module.help')}</p>
          {/if}
        </div>
        {/if}
        <div>
          <Choices label={t('box.limit')} options={CHOICE_LIMIT} value={config.boxLimit > 0 ? CHOSEN : AUTO} onchange={(value) => onapply({ boxLimit: value === CHOSEN ? (rollers ? Math.round(box.limit * 2) / 2 : Math.round(box.limit / 10) * 10) : 0 })} />
          {#if config.boxLimit > 0}
            <Slider label={t('box.limit')} value={config.boxLimit} {...torqueLimits(config.boxKind)} format={(value) => `${value} Nm`}
              oninput={(boxLimit) => onlive({ boxLimit })} onchange={(boxLimit) => onapply({ boxLimit })} />
          {/if}
        </div>
        {#if !pulleyBox}
          <Choices label={t('box.flywheel')} options={BOX_FLYWHEELS} value={config.boxFlywheel} onchange={(boxFlywheel) => onapply({ boxFlywheel })} />
        {/if}
      </div>
    </div>

    <p class="summary" data-testid="box-summary">
      {#if box.cvt}
        {t('cvt.summary', { low: decimal(box.cvt.low), high: decimal(box.cvt.high), spread: decimal(box.cvt.low / box.cvt.high, 1), center: whole(box.cvt.centerMm), belt: whole(box.cvt.beltMm), elements: box.cvt.elements, element: decimal(box.cvt.elementMm, 1), a: box.gears[0].driver, b: box.gears[0].driven, pinion: box.finalPinion, ring: box.finalRing, limit: whole(box.limit) })}
      {:else if box.roller}
        {t('rollers.summary', { low: decimal(box.roller.low), high: decimal(box.roller.high), center: whole(box.roller.centerMm), width: decimal(box.roller.widthMm, 1), belt: whole(box.roller.beltMm), count: box.roller.rollers, grams: decimal(box.roller.rollerG, 1), held: whole(box.roller.heldRpm), clutchIn: whole(box.roller.clutchInRpm), a: box.gears[0].driver, b: box.gears[0].driven, pinion: box.finalPinion, ring: box.finalRing, limit: decimal(box.limit, 1) })}
      {:else}
      {t('box.summary', { pinion: box.finalPinion, ring: box.finalRing, final: decimal(box.finalDrive), center: whole(box.center), module: decimal(box.moduleMm), teeth: box.helix > 0 ? t('box.helix', { angle: whole(box.helix) }) : t('box.straightTeeth'), limit: whole(box.limit), efficiency: whole(box.efficiency * 100) })}{box.inputDriver > 0 ? ` · ${t('box.constantMesh', { a: box.inputDriver, b: box.inputDriven })}` : ''}
      {/if}
    </p>
    {#if tooWeak}
      <p class="warning" role="status" data-testid="box-too-weak">{t(box.roller ? 'rollers.tooWeak' : box.cvt ? 'cvt.tooWeak' : 'box.tooWeak', { torque: box.roller ? decimal(spec.peakTorque, 1) : whole(spec.peakTorque) })}</p>
    {/if}

    <div class="wide">
      <table data-testid="box-table">
        <caption>{t(box.roller ? 'rollers.table.caption' : box.cvt ? 'cvt.table.caption' : 'box.table.caption', { rpm: whole(spec.redline) })}</caption>
        <thead>
          <tr>
            <th scope="col">{t(box.roller ? 'cvt.table.pulleys' : 'common.gear')}</th>
            {#if !variator}<th scope="col">{t('box.table.teeth')}</th>{/if}
            <th scope="col">{t(box.roller ? 'box.table.ratio' : box.cvt ? 'cvt.table.pulleys' : 'box.table.ratio')}</th>
            <th scope="col">{t('box.table.overall')}</th>
            <th scope="col">{t('common.speed')}</th>
            {#if !box.roller}<th scope="col">{t('box.table.drop')}</th>{/if}
            {#if !variator}
              <th scope="col">{t('box.table.whine')}</th>
              <th scope="col">{t('box.table.contact')}</th>
            {/if}
          </tr>
        </thead>
        <tbody>
          {#each box.gears as g, i (g.gear)}
            {@const next = box.gears[i + 1]}
            <tr>
              <th scope="row">{box.roller ? t(i === 0 ? 'cvt.view.short' : 'cvt.view.long') : g.gear}</th>
              {#if !variator}<td>{g.direct ? t('box.direct') : `${g.driver}/${g.driven}`}</td>{/if}
              <td>{decimal(g.ratio, 3)}</td>
              <td>{decimal(g.overall)}</td>
              <td data-testid="box-top-{g.gear}">{whole(g.topKmh)} km/h</td>
              {#if !box.roller}<td>{next ? `${whole(spec.redline - (spec.redline * next.overall) / g.overall)} ${t('unit.rpm')}` : '—'}</td>{/if}
              {#if !variator}
                <td>{g.direct ? '—' : `${whole(g.meshHz)} Hz`}</td>
                <td>{g.direct ? '—' : decimal(g.contact, 1)}</td>
              {/if}
            </tr>
          {/each}
          {#if box.reverseOverall > 0 && !variator}
            <tr>
              <th scope="row">R</th>
              <td colspan="2">{t('box.reverseRow')}</td>
              <td>{decimal(box.reverseOverall)}</td>
              <td colspan="4">{whole((box.gears[0].topKmh * box.gears[0].overall) / box.reverseOverall)} km/h</td>
            </tr>
          {/if}
        </tbody>
      </table>
    </div>
    <div class="saw">
      <GearsChart {box} redline={spec.redline} {rpm} {speed} gear={box.cvt ? step : gear} free={variator !== null && gear !== 0} {running} />
    </div>
  {/if}
</div>

<style>
  .box { display: flex; flex-direction: column; gap: 16px; }
  .help { margin: 6px 0 0; color: var(--text-dim); font-size: 0.82rem; }
  .pick { display: flex; flex-direction: column; gap: 6px; }
  .pick span, .pick small { color: var(--text-dim); font-size: 0.85rem; }
  select {
    min-height: 44px;
    padding: 0 12px;
    border: 0;
    background: var(--surface-raised);
    color: var(--text);
    font-size: 1rem;
  }
  .columns, .column { display: flex; flex-direction: column; gap: 16px; min-width: 0; }
  .ratios { display: flex; flex-direction: column; gap: 10px; }
  .summary { margin: 0; color: var(--text); font-weight: 500; font-size: var(--type-body); font-variant-numeric: tabular-nums; }
  .warning { margin: 0; padding: 10px 12px; color: var(--text); background: color-mix(in srgb, var(--danger) 26%, var(--surface)); font-size: 0.9rem; }
  .wide { overflow-x: auto; }
  table { width: 100%; border-collapse: collapse; font-size: 0.85rem; font-variant-numeric: tabular-nums; }
  caption { margin-bottom: 6px; color: var(--text-dim); text-align: left; font-size: 0.82rem; }
  th, td { padding: 4px 8px; text-align: right; border-bottom: 1px solid var(--line); font-weight: 400; white-space: nowrap; }
  thead th { color: var(--text-dim); }
  tbody th { color: var(--text); font-weight: 600; }
</style>
