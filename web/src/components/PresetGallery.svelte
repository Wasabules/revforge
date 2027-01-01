<script lang="ts">
  import CarGlyph from './CarGlyph.svelte';
  import { blockText, sizeText } from '../lib/carText';
  import { ASPIRATIONS, PRESET_CATEGORIES, PRESETS, type Preset } from '../lib/config';
  import { heated } from '../lib/heat';
  import { t, whole } from '../lib/i18n.svelte';

  /** Toutes les voitures, en cartes, rangées par famille : on clique, elle est montée, et la galerie reste ouverte pour en essayer une autre. */
  interface Props {
    /** Le préréglage monté, `undefined` sur une configuration à soi. */
    chosen: string | undefined;
    onchoose: (id: string) => void;
  }
  let { chosen, onchoose }: Props = $props();

  const groups = PRESET_CATEGORIES.map((category) => ({ category, presets: PRESETS.filter((preset) => preset.category === category) })).filter((group) => group.presets.length > 0);

  /** « V8 · 6,2 L · compresseur · 1 850 kg » : de quoi la situer sans l'ouvrir. */
  function figures({ config }: Preset): string {
    const mass = `${whole(config.massKg)} kg`;
    if (config.electric) return `${blockText(config)} · ${mass}`;
    const air = config.aspiration === 'natural' ? '' : ` · ${ASPIRATIONS.find((item) => item.value === config.aspiration)!.label.toLowerCase()}`;
    return `${blockText(config)} · ${sizeText(config)}${air} · ${mass}`;
  }
</script>

<div class="gallery" data-testid="presets" use:heated>
  {#each groups as group (group.category)}
    <section aria-labelledby="presets-{group.category}">
      <h3 id="presets-{group.category}">{t(`gallery.${group.category}`)}</h3>
      <ul>
        {#each group.presets as item (item.id)}
          <li>
            <button type="button" class="plate" aria-pressed={chosen === item.id} onclick={() => onchoose(item.id)} data-testid="preset-{item.id}">
              <span class="car"><CarGlyph config={item.config} /></span>
              <strong>{item.name}</strong>
              {#if item.inspiredBy}<span class="like">{t('gallery.inspiredBy', { car: item.inspiredBy })}</span>{/if}
              <span class="figures">{figures(item)}</span>
            </button>
          </li>
        {/each}
      </ul>
    </section>
  {/each}
</div>

<style>
  .gallery { display: flex; flex-direction: column; gap: 22px; }
  h3 { margin: 0 0 8px; color: var(--text-dim); font-family: var(--display); font-size: 1.25rem; font-weight: 700; line-height: 1; text-transform: uppercase; }
  ul { display: grid; grid-template-columns: repeat(auto-fill, minmax(min(100%, 250px), 1fr)); gap: 8px; margin: 0; padding: 0; list-style: none; }
  li { display: flex; }
  button { display: flex; flex-direction: column; flex: 1; min-width: 0; padding: 10px 14px 12px; color: var(--text); text-align: left; cursor: pointer; }
  button:hover { --plate: var(--surface-high); }
  button[aria-pressed='true'], button[aria-pressed='true']:hover { --plate: var(--heat); color: var(--on-heat); }
  .car { display: block; margin-bottom: 8px; color: var(--metal); }
  button:hover .car { color: var(--text-dim); }
  button[aria-pressed='true'] .car { color: inherit; }
  strong { font-family: var(--display); font-size: 1.3125rem; font-weight: 700; line-height: 1.05; }
  .like { margin-top: 4px; font-size: var(--type-body); line-height: 1.3; }
  .figures { margin-top: auto; padding-top: 6px; color: var(--text-dim); font-size: var(--type-small); font-variant-numeric: tabular-nums; }
  button[aria-pressed='true'] .figures { color: inherit; }
  @media (max-width: 860px) {
    ul { grid-template-columns: repeat(auto-fill, minmax(min(100%, 158px), 1fr)); }
    button { padding: 8px 10px 10px; }
    strong { font-size: 1.1875rem; }
  }
</style>
