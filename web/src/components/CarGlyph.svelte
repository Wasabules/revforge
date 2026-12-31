<script lang="ts">
  import { SHAPES, outlineOf, smooth, spokesOf, wheelRadii, type Vertex } from '../lib/carShapes';
  import type { EngineConfig } from '../lib/config';

  /**
   * La silhouette d'une voiture, à l'arrêt et sans mécanique, pour une carte : les tracés de la voiture animée (`carShapes.ts`). Une petite
   * machine est grossie un peu, sans rattraper les autres : un scooter reste plus court qu'un fourgon.
   */
  interface Props {
    config: Pick<EngineConfig, 'body' | 'rimInch'>;
  }
  let { config }: Props = $props();

  /** Le cadre commun (m) : la longueur de la plus longue, et une hauteur où seul un fourgon se réduit pour tenir. */
  const LENGTH = Math.max(...Object.values(SHAPES).map((shape) => shape.length));
  const HEIGHT = 1.75;
  const MARGIN = 0.06;
  const WIDTH = LENGTH + 2 * MARGIN;
  const TALL = HEIGHT + 2 * MARGIN;

  const shape = $derived(SHAPES[config.body]);
  const open = $derived(shape.open);
  const zoom = $derived(Math.min(1.45, Math.sqrt(LENGTH / shape.length), HEIGHT / (shape.open?.top ?? shape.height)));
  const size = $derived(wheelRadii(shape, config.rimInch));
  const closed = (parts: Vertex[][]) => parts.map((part) => smooth(part)).join('');
  const lines = (parts: Vertex[][]) => parts.map((part) => smooth(part, 0.1, false)).join('');
  const wheels = $derived([shape.rearAxle, shape.rearAxle + shape.wheelbase]);
  const place = $derived(`translate(${(WIDTH / 2 - (shape.length / 2) * zoom).toFixed(3)} ${(TALL - MARGIN).toFixed(3)}) scale(${zoom.toFixed(3)} ${(-zoom).toFixed(3)})`);
</script>

<svg viewBox="0 0 {WIDTH.toFixed(3)} {TALL.toFixed(3)}" aria-hidden="true">
  <g transform={place}>
    {#if open}
      {#each open.struts as strut}<path class="limb" d={lines([strut.path])} stroke-width={strut.width} />{/each}
      <path class="body" d={closed(open.panels)} />
      <path class="body faint" d={closed([open.screen])} />
    {/if}
    <path class="body" d={outlineOf(shape, size.tyre)} />
    <path class="hole" d={closed(shape.panes)} />
    <path class="seam" d={lines(shape.seams)} />
    <path class="hole faint" d={closed([...(shape.headlight ? [shape.headlight] : []), ...(open ? [] : [shape.taillight])])} />
    {#if open}
      {#each open.front as part}<path class="body edged" d={closed([part])} />{/each}
      {#each open.rider as limb}<path class="limb around" d={lines([limb.path])} stroke-width={limb.width + 0.05} />{/each}
      {#each open.rider as limb}<path class="limb" d={lines([limb.path])} stroke-width={limb.width} />{/each}
      <circle class="body edged" cx={open.helmet[0]} cy={open.helmet[1]} r="0.14" />
    {/if}
    {#each wheels as x}
      <g transform="translate({x} {size.tyre.toFixed(4)})">
        {#if open}<circle class="hole" r={size.tyre + 0.03} />{/if}
        <circle class="body" r={size.tyre} />
        <circle class="hole" r={size.rim * 0.92} />
        {#if shape.rim.disc}
          <circle class="body" r={size.rim * 0.72} />
        {:else}
          <path class="body" transform="scale({size.rim.toFixed(4)})" d={spokesOf(shape.rim)} />
          <circle class="body" r={size.rim * 0.22} />
        {/if}
      </g>
    {/each}
    {#if open}
      {#each open.arms as arm}<path class="limb" d={lines([arm.path])} stroke-width={arm.width} />{/each}
    {/if}
  </g>
</svg>

<style>
  /* Une ombre chinoise d'une seule teinte, celle du texte de la carte : les vitres, les jours et le tour des roues sont le fond qui paraît. */
  svg { display: block; width: 100%; height: auto; }
  .body { fill: currentColor; }
  .edged { stroke: var(--plate); stroke-width: 0.025; }
  .limb { fill: none; stroke: currentColor; stroke-linecap: round; stroke-linejoin: round; }
  .around { stroke: var(--plate); }
  .hole { fill: var(--plate); }
  .faint { opacity: 0.55; }
  .seam { fill: none; stroke: var(--plate); stroke-width: 0.016; stroke-linecap: round; opacity: 0.7; }
</style>
