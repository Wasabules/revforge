import { isRotary, type EngineConfig } from './config';
import { fixed, t, whole } from './i18n.svelte';

/** Le moteur en un mot, comme on le dit : « V8 », « 4 en ligne », « Flat-6 ». */
export function blockText(config: EngineConfig): string {
  if (config.electric) return t('gallery.electric');
  const n = config.cylinders;
  if (isRotary(config)) return t('gallery.rotary', { n });
  if (n === 1) return t('gallery.single');
  if (config.layout === 'inline') return t('gallery.inline', { n });
  if (config.layout === 'boxer') return t('gallery.boxer', { n });
  return `${config.layout === 'vr' ? 'VR' : config.layout === 'w' ? 'W' : 'V'}${n}`;
}

/** La cylindrée : en cm³ sur un petit moteur, sinon en litres. */
export const sizeText = (config: EngineConfig): string => (config.displacementCc < 300 ? `${whole(config.displacementCc)} ${t('unit.cc')}` : `${fixed(config.displacementCc / 1000, 1)} L`);
