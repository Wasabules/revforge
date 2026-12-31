<script lang="ts">
  import Choices from './Choices.svelte';
  import SettingsSection from './SettingsSection.svelte';
  import Slider from './Slider.svelte';
  import { CYLINDERS, LAYOUTS, LIMITS, ON_OFF, ROTOR_COUNTS, coherentConfig, isRotary, strokeMm, withCylinders, type EngineConfig, isTwoStroke } from '../lib/config';
  import { crossInline, oddFire } from '../lib/architecture';
  import { TWO_STROKE_MAX_CYLINDERS } from '../lib/twoStroke';
  import { CYCLE_CHOICES, chooseCycle as cycleChange, cycleOf, type CycleChoice, type CycleUndo } from '../lib/cycles';
  import { fixed, t } from '../lib/i18n.svelte';
  import { PISTON_SPEED_LIMIT, boreLimits, displacementLimits, moveStroke, pistonSpeed, strokeLimits, strokeOutside, strokeRange, strokeShape, strokeThumb, type StrokeAnchor } from '../lib/stroke';

  /** Architecture et cycle : le nombre de cylindres, leur disposition, leurs dimensions, le régime maximal, le cycle. */
  interface Props {
    config: EngineConfig;
    shown: EngineConfig;
    onapply: (next: Partial<EngineConfig>) => void;
    onlive: (next: Partial<EngineConfig>) => void;
  }
  let { config, shown, onapply, onlive }: Props = $props();

  // Le curseur de course n'écrit que la cylindrée, et se souvient d'où il est parti le temps qu'on revienne.
  let strokeAnchor: StrokeAnchor | null = null;
  function strokeMoved(target: number, send: (next: Partial<EngineConfig>) => void) {
    const moved = moveStroke(shown, target, strokeAnchor);
    strokeAnchor = moved.anchor;
    send({ displacementCc: moved.displacementCc });
  }
  const stroke = $derived(strokeMm(shown));
  const redlineSpeed = $derived(pistonSpeed(stroke, shown.redlineRpm));

  const rotary = $derived(isRotary(config));
  /** Passer à un rotatif garde ce qui a un sens, et ramène le reste à ce qui existe : 2 rotors, essence. */
  function chooseLayout(layout: EngineConfig['layout']) {
    const next = coherentConfig({ ...config, layout });
    onapply({ layout: next.layout, cylinders: next.cylinders, displacementCc: next.displacementCc, boreMm: next.boreMm, fuel: next.fuel, aspiration: next.aspiration });
  }
  /** Un nombre de cylindres que la disposition n'a pas (un VR à 8, un six en ligne à 16) : elle devient un V. */
  const chooseCylinders = (cylinders: number) => onapply(withCylinders(config, cylinders));
  // Un seul cylindre n'a pas de disposition à choisir ; il peut encore devenir un rotatif.
  const layoutChoices = $derived(config.cylinders === 1 ? LAYOUTS.filter((item) => item.value === 'inline' || item.value === 'rotary') : LAYOUTS);
  /** Otto, Atkinson et Miller posent la fermeture de l'admission, le taux et la suralimentation. Un deux-temps : essence, sans suralimentation, au plus 6 cylindres. */
  let cycleUndo: CycleUndo | null = null;
  function chooseCycle(choice: CycleChoice) {
    const change = cycleChange(config, choice, cycleUndo);
    cycleUndo = change.undo;
    const next = coherentConfig({ ...config, ...change.patch });
    onapply({ ...change.patch, layout: next.layout, cylinders: next.cylinders, fuel: next.fuel, aspiration: next.aspiration });
  }
  const cycle = $derived(cycleOf(config));
  const cylinderChoices = $derived(isTwoStroke(config) ? CYLINDERS.filter((value) => value <= TWO_STROKE_MAX_CYLINDERS) : CYLINDERS);
</script>

<SettingsSection id="block" title={t('builder.section.block')}>
  {#if rotary}
    <Choices label={t('builder.rotors')} options={ROTOR_COUNTS.map((value) => ({ value, label: String(value) }))} value={config.cylinders} onchange={(cylinders) => onapply({ cylinders })} />
  {:else}
    <Choices label={t('builder.cylinders')} options={cylinderChoices.map((value) => ({ value, label: String(value) }))} value={config.cylinders} onchange={chooseCylinders} />
  {/if}
  <Choices label={t('builder.layout')} options={layoutChoices} value={config.layout} onchange={chooseLayout} />
  {#if config.layout === 'vr' || config.layout === 'w'}
    <p class="help" data-testid="layout-help">{t(config.layout === 'vr' ? 'layout.vr.help' : 'layout.w.help')}</p>
  {/if}
  {#if oddFire({ ...config, sharedPins: true })}
    <div data-testid="shared-pins">
      <Choices label={t('builder.sharedPins')} options={ON_OFF} value={config.sharedPins ? 'on' : 'off'} onchange={(value) => onapply({ sharedPins: value === 'on' })} />
      <p class="help">{t('builder.sharedPins.help')}</p>
    </div>
  {/if}
  {#if crossInline({ ...config, crossPins: true })}
    <div data-testid="cross-pins">
      <Choices label={t('builder.crossPins')} options={ON_OFF} value={config.crossPins ? 'on' : 'off'} onchange={(value) => onapply({ crossPins: value === 'on' })} />
      <p class="help">{t('builder.crossPins.help')}</p>
    </div>
  {/if}
  <Slider label={t('builder.displacement')} value={shown.displacementCc} {...displacementLimits(shown.cylinders)} format={(value) => `${value} ${t('unit.cc')}`}
    oninput={(displacementCc) => onlive({ displacementCc })} onchange={(displacementCc) => onapply({ displacementCc })} />
  {#if rotary}
    <p class="help" data-testid="rotary-help">{t('builder.rotary.help')}</p>
  {:else}
    <Slider label={t('builder.bore')} value={shown.boreMm} {...boreLimits(shown.cylinders)} format={(value) => `${value} mm`}
      oninput={(boreMm) => onlive({ boreMm })} onchange={(boreMm) => onapply({ boreMm })} />
    <div>
      <!-- Le curseur va de cran en cran, le texte dit la course réelle, même hors plage. -->
      <Slider label={t('builder.stroke')} value={strokeThumb(shown)} {...strokeRange(shown.boreMm, shown.cylinders)} format={() => `${fixed(stroke, 1)} mm`}
        oninput={(target) => strokeMoved(target, onlive)} onchange={(target) => strokeMoved(target, onapply)} />
      <p class="help">{t('builder.stroke.help')}</p>
      <p class="help" data-testid="stroke-derived">{t('builder.stroke.derived', { ratio: fixed(shown.boreMm / stroke, 2), shape: t(`builder.stroke.shape.${strokeShape(shown.boreMm, stroke)}`), speed: fixed(redlineSpeed, 1) })}</p>
      {#if redlineSpeed > PISTON_SPEED_LIMIT}
        <p class="help" data-testid="stroke-fast">{t('builder.stroke.fast', { limit: PISTON_SPEED_LIMIT })}</p>
      {/if}
      {#if strokeOutside(shown)}
        <p class="help" data-testid="stroke-outside">{t('builder.stroke.outside', { min: strokeLimits(shown.cylinders).min, max: strokeLimits(shown.cylinders).max })}</p>
      {/if}
    </div>
  {/if}
  <Slider label={t('builder.redline')} value={config.redlineRpm} {...LIMITS.redlineRpm} format={(value) => `${value} ${t('unit.rpm')}`}
    oninput={(redlineRpm) => onlive({ redlineRpm })} onchange={(redlineRpm) => onapply({ redlineRpm })} />
  <div data-testid="flywheel-mass">
    <Slider label={t('builder.flywheel')} value={shown.flywheelPercent} {...LIMITS.flywheelPercent} format={(percent) => t('builder.flywheel.value', { percent })}
      oninput={(flywheelPercent) => onlive({ flywheelPercent })} onchange={(flywheelPercent) => onapply({ flywheelPercent })} />
    <p class="help">{t('builder.flywheel.help')}</p>
  </div>
  <!-- Un rotatif a son propre cycle : ni deux ni quatre temps à choisir. -->
  {#if !rotary}
    <div data-testid="cycle">
      <Choices label={t('builder.cycle')} options={CYCLE_CHOICES.map((value) => ({ value, label: t(`cycle.${value}`) }))} value={cycle} onchange={chooseCycle} />
      <p class="help">{t(`cycle.${cycle}.help`)}</p>
    </div>
    {#if isTwoStroke(config)}
      <div data-testid="reed-valves">
        <Choices label={t('builder.reed')} options={ON_OFF} value={config.reedValves ? 'on' : 'off'} onchange={(value) => onapply({ reedValves: value === 'on' })} />
        <p class="help">{t('builder.reed.help')}</p>
      </div>
    {/if}
  {/if}
</SettingsSection>

<style>
  .help { margin: 0; color: var(--text-dim); font-size: var(--type-small); }
</style>
