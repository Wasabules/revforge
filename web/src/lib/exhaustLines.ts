import type { EngineConfig, Exhaust } from './config';
import { isRotary, sweptCc } from './rotary';
import { baseLineArea, expansionLine, isTwoStroke } from './twoStroke';

/**
 * Ce qui compose chaque ligne, pour la dessiner : longueur (m, à l'échelle d'une compacte), section par rapport au tube d'entrée, et nature.
 * Les tubes sont ceux de core/src/exhaust_line.cpp, où ils font le son (`moteur.spec.ts` les compare) ; une caisse y est dessinée à sa taille
 * extérieure, replis compris, quand le son ne connaît que ce que l'onde traverse.
 */
export type LinePart = 'pipe' | 'cat' | 'resonator' | 'muffler' | 'diffuser' | 'belly' | 'baffle' | 'stinger';

/**
 * La chambre de détente se calcule sur chaque moteur (`expansionLine`, recopie d'`expansionChamberFor`) : celle-ci est celle du
 * préréglage deux-temps (trois cylindres, 841 cm³, alésage 70, 5000 tr/min), pour qui n'a pas de moteur sous la main.
 */
const REFERENCE_CHAMBER = { layout: 'inline' as const, cycle: 'two_stroke' as const, cylinders: 3, displacementCc: 841, boreMm: 70, redlineRpm: 5000 };
export const EXHAUST_LINES: Record<Exhaust, { length: number; area: number; part: LinePart }[]> = {
  stock: [
    { length: 0.4, area: 1, part: 'pipe' },
    { length: 0.26, area: 4, part: 'cat' },
    { length: 1.15, area: 1, part: 'pipe' },
    { length: 0.34, area: 5, part: 'resonator' },
    { length: 0.9, area: 1, part: 'pipe' },
    { length: 0.46, area: 9, part: 'muffler' },
    { length: 0.45, area: 1, part: 'pipe' },
  ],
  sport: [
    { length: 0.4, area: 1, part: 'pipe' },
    { length: 0.2, area: 3, part: 'cat' },
    { length: 2.65, area: 1.2, part: 'pipe' },
    { length: 0.4, area: 8, part: 'muffler' },
    { length: 0.35, area: 1.2, part: 'pipe' },
  ],
  straight: [
    { length: 0.4, area: 1, part: 'pipe' },
    { length: 3.55, area: 1.3, part: 'pipe' },
  ],
  // Un mètre de tube nu : il ne suit pas la longueur de la voiture.
  short: [
    { length: 0.4, area: 1, part: 'pipe' },
    { length: 0.6, area: 1.3, part: 'pipe' },
  ],
  // Clapets ouverts : un catalyseur métallique, un gros tube, et un silencieux traversé par un tube perforé.
  valved: [
    { length: 0.4, area: 1, part: 'pipe' },
    { length: 0.12, area: 3, part: 'cat' },
    { length: 2.65, area: 1.3, part: 'pipe' },
    { length: 0.3, area: 8, part: 'muffler' },
    { length: 0.35, area: 1.3, part: 'pipe' },
  ],
  no_muffler: [
    { length: 0.4, area: 1, part: 'pipe' },
    { length: 0.26, area: 4, part: 'cat' },
    { length: 1.15, area: 1, part: 'pipe' },
    { length: 0.34, area: 5, part: 'resonator' },
    { length: 1.9, area: 1, part: 'pipe' },
  ],
  no_resonator: [
    { length: 0.4, area: 1, part: 'pipe' },
    { length: 0.26, area: 4, part: 'cat' },
    { length: 2.35, area: 1, part: 'pipe' },
    { length: 0.46, area: 9, part: 'muffler' },
    { length: 0.45, area: 1, part: 'pipe' },
  ],
  quiet: [
    { length: 0.4, area: 1, part: 'pipe' },
    { length: 0.28, area: 4, part: 'cat' },
    { length: 0.9, area: 1, part: 'pipe' },
    { length: 0.34, area: 6, part: 'resonator' },
    { length: 0.95, area: 1, part: 'pipe' },
    { length: 0.4, area: 9, part: 'muffler' },
    { length: 0.4, area: 1, part: 'pipe' },
    { length: 0.5, area: 13, part: 'muffler' },
    { length: 0.5, area: 1, part: 'pipe' },
  ],
  // La chambre de détente : collecteur, diffuseur, ventre, cône de retour, pointe, silencieux garni, sortie.
  expansion: expansionLine(REFERENCE_CHAMBER, baseLineArea(2 * REFERENCE_CHAMBER.displacementCc / 1000)),
};

/** Une ligne dont la taille du silencieux se règle. Celui d'une chambre de détente fait partie de son accord : il ne bouge pas. */
export const hasMuffler = (exhaust: Exhaust): boolean => exhaust !== 'expansion' && EXHAUST_LINES[exhaust].some((item) => item.part === 'muffler');
/** Plus de volume allonge un silencieux que le gaz traverse tout droit, et élargit des chambres : `withMuffler` (`exhaust_line.cpp`). */
export const lengthensMuffler = (exhaust: Exhaust): boolean => exhaust === 'sport' || exhaust === 'valved';

/**
 * Le diamètre du tube de la ligne (m) : recopie d'`exhaustPipeM` (`exhaust_line.cpp`), toute la cylindrée dans une seule ligne, comme le gaz à l'écran.
 * Il suit la pleine charge : la cylindrée, le régime maximal et trois quarts de la pression de suralimentation.
 */
export function exhaustPipeM(config: Pick<EngineConfig, 'layout' | 'cycle' | 'displacementCc' | 'aspiration' | 'boostBar' | 'redlineRpm'>): number {
  const litres = sweptCc(config) / 1000;
  if (isRotary(config) || isTwoStroke(config)) return Math.min(Math.max(0.05 * Math.sqrt(litres / 2), 0.032), 0.09);
  const charge = config.aspiration === 'natural' ? 1 : 1 + 0.75 * Math.max(config.boostBar, 0);
  const asked = 0.05 * Math.sqrt(((litres / 2) * charge * config.redlineRpm) / 6500);
  const eased = asked > 0.075 ? 0.075 * (asked / 0.075) ** 0.75 : asked;
  return Math.min(Math.max(eased, 0.032), 0.14);
}

/** Le diamètre des roues, rapporté au turbo moyen : recopie de `kSizeSmall` et `kSizeLarge` en C++. Il dimensionne le gaz et les dessins. */
export const TURBO_SCALE: Record<'small' | 'medium' | 'large', number> = { small: 0.85, medium: 1, large: 1.2 };
