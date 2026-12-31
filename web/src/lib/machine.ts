/**
 * Quelle machine porte ce moteur : une voiture, une moto ou une monoplace. C'est la carrosserie qui le dit, jamais un
 * préréglage : un bicylindre en V dans une moto ou un V8 dans une monoplace en tirent les mêmes règles de dessin.
 *
 * Ce qui suit dimensionne des pièces que la simulation ne connaît pas (embrayage multidisque, réduction primaire, pignon de
 * chaîne). Rien n'en revient au calcul. Les cotes viennent de pièces publiées, citées dans `docs/modele.md` (« Les moteurs de
 * moto et de monoplace à l'écran ») ; « supposé » dit celles qui n'ont pas de source.
 */
import type { EngineConfig } from './config';

export type EngineFamily = 'car' | 'motorcycle' | 'formula';

export function familyOf(config: Pick<EngineConfig, 'body'>): EngineFamily {
  return config.body === 'motorcycle' ? 'motorcycle' : config.body === 'formula' ? 'formula' : 'car';
}

/** Le moteur respire l'air du dehors : ni capot ni compartiment autour (`BodySpec::open` en C++). */
export const breathesOutside = (config: Pick<EngineConfig, 'body'>): boolean => config.body === 'scooter' || familyOf(config) !== 'car';

/** Une canette de 33 cl (mm) : le repère de taille posé à côté du moteur, le même partout. */
export const SIZE_REFERENCE = { diameter: 66, height: 115 };

/**
 * La bielle d'un moteur de moto ou de monoplace, plus longue pour sa course que celle d'une voiture : course + 0,65 × alésage.
 * Un quatre cylindres de 80 × 49,7 mm en a une de 103 mm, et cette règle en donne 102.
 */
export function raceRodMm(boreMm: number, strokeMm: number): number {
  return strokeMm + 0.65 * boreMm;
}

/**
 * Ce que passe l'embrayage, à la louche, d'après la cylindrée et la suralimentation : 110 N·m par litre. Il ne sert qu'à la
 * taille des pièces dessinées, qui en dépend par une racine cubique, et vaut la même chose pour toutes les vues.
 */
export function sizingTorqueNm(config: Pick<EngineConfig, 'displacementCc' | 'aspiration' | 'boostBar'>): number {
  const boost = config.aspiration === 'natural' ? 0 : Math.max(config.boostBar ?? 0, 0);
  return (config.displacementCc / 1000) * 110 * (1 + 0.55 * boost);
}

export interface RaceClutchSize {
  /** Diamètres extérieur et intérieur des disques (mm). */
  outer: number;
  inner: number;
  /** Disques garnis, liés à la cloche, et disques lisses, liés à la noix. */
  friction: number;
  plain: number;
  /** Leurs épaisseurs (mm). */
  frictionThick: number;
  plainThick: number;
  /** Les ressorts hélicoïdaux d'une moto ; 0 avec un diaphragme. */
  springs: number;
}

const clamp = (value: number, low: number, high: number) => Math.min(Math.max(value, low), high);

/**
 * Les disques d'un embrayage de course.
 *
 * Une moto : multidisque humide. Un empilage de 138 mm en 9 disques garnis passe un moteur d'un litre ; les disques lisses font 1,5 à 2 mm. La taille suit la racine cubique du couple.
 * Une monoplace : tout carbone, à sec, quatre disques de 97 mm passent 900 ch à 18 000 tr/min ; au-delà, les tailles
 * suivantes des catalogues, 115 et 140 mm.
 */
export function raceClutchSize(family: EngineFamily, torqueNm: number): RaceClutchSize {
  if (family === 'formula') {
    const outer = torqueNm <= 520 ? 97 : torqueNm <= 850 ? 115 : 140;
    return { outer, inner: outer * 0.62, friction: 4, plain: 3, frictionThick: 3.4, plainThick: 3.4, springs: 0 };
  }
  const size = Math.cbrt(Math.max(torqueNm, 5) / 115);
  const outer = Math.round(clamp(138 * size, 104, 166));
  const friction = Math.round(clamp(9 * size, 5, 11));
  return { outer, inner: outer * 0.79, friction, plain: friction - 1, frictionThick: 3, plainThick: 2, springs: friction >= 8 ? 6 : 5 };
}

/** L'épaisseur de l'empilage, disques serrés (mm). */
export const clutchStackMm = (size: RaceClutchSize): number => size.friction * size.frictionThick + size.plain * size.plainThick;

/**
 * La réduction primaire d'une moto, du vilebrequin à la cloche : 46 et 76 dents, 1,652, celle de plusieurs quatre cylindres
 * d'un litre. La simulation n'a qu'un rapport final, qui la contient : le reste va à la chaîne (`chainTeeth`).
 */
export const PRIMARY_TEETH = { crank: 46, clutch: 76 };
export const PRIMARY_RATIO = PRIMARY_TEETH.clutch / PRIMARY_TEETH.crank;

/** Le pas d'une chaîne de moto 520, 525 ou 530 : cinq huitièmes de pouce (mm). */
export const CHAIN_PITCH_MM = 15.875;

/** Les dents des deux pignons de la chaîne : 17 en sortie de boîte (supposé), et ce qu'il faut à la roue pour le rapport final. */
export function chainTeeth(finalRatio: number): { front: number; rear: number } {
  const front = 17;
  return { front, rear: Math.max(front + 4, Math.round((front * finalRatio) / PRIMARY_RATIO)) };
}

/** Le rayon primitif d'un pignon de chaîne (mm). */
export const sprocketRadiusMm = (teeth: number): number => CHAIN_PITCH_MM / (2 * Math.sin(Math.PI / teeth));

/** L'entraxe des deux arbres d'une boîte de moto (mm) : 62 pour un litre, à la racine cubique du couple (supposé). */
export const cassetteCentreMm = (torqueNm: number): number => clamp(62 * Math.cbrt(torqueNm / 115), 46, 78);

/** Les rapports d'une boîte pour la vue du moteur : ceux du réglage s'il en a, sinon une suite plausible (supposé). */
export function cassetteRatios(config: Pick<EngineConfig, 'boxGears'> & { boxRatios?: string }): number[] {
  const given = (config.boxRatios ?? '').split(',').map(Number).filter((value) => value > 0.2 && value < 8);
  const count = clamp(Math.round(config.boxGears ?? 6), 3, 8);
  if (given.length >= count) return given.slice(0, count);
  return Array.from({ length: count }, (_, k) => 2.6 * Math.pow(1.2 / 2.6, k / (count - 1)));
}

/**
 * Les dents d'une paire pour un rapport donné, entre un arbre primaire et un arbre secondaire qui se suffisent : la somme
 * reste près de `sum`, celle que l'entraxe et le module permettent, et le rapport tombe au plus près.
 */
export function pairTeeth(ratio: number, sum = 49, low = 11): { driver: number; driven: number } {
  let best = { driver: low, driven: Math.max(Math.round(low * ratio), low) };
  let error = Infinity;
  for (let total = sum - 3; total <= sum + 3; total++) {
    const driver = Math.max(low, Math.round(total / (1 + ratio)));
    const driven = Math.max(total - driver, 1);
    const off = Math.abs(driven / driver / ratio - 1) + 0.0015 * Math.abs(total - sum);
    if (off < error) {
      error = off;
      best = { driver, driven };
    }
  }
  return best;
}

/** L'ordre des rapports dans une boîte à cassette, de l'embrayage vers la chaîne : six rapports, trois fourchettes, comme on les range. */
export const cassetteOrder = (count: number): number[] => (count === 6 ? [1, 5, 4, 3, 6, 2] : Array.from({ length: count }, (_, k) => k + 1));

/**
 * Le pont d'une monoplace en deux temps : un couple conique qui tourne le mouvement d'équerre, puis un couple droit jusqu'au
 * différentiel. La simulation n'en donne que le produit ; le partage est supposé.
 */
export function formulaFinalTeeth(finalRatio: number): { bevel: { driver: number; driven: number }; cross: { driver: number; driven: number } } {
  const ratio = clamp(finalRatio, 1.2, 14);
  // Le couple droit ne dépasse guère 4 : au-delà, le conique prend sa part.
  const bevel = pairTeeth(clamp(Math.max(Math.sqrt(ratio) * 0.62, ratio / 4.1), 1.05, 3.4), 40, 11);
  const cross = pairTeeth((ratio * bevel.driver) / bevel.driven, 62, 12);
  return { bevel, cross };
}

/**
 * La hauteur du vilebrequin d'une monoplace au-dessus du plan de référence (mm) : 58 au moins sur un V8 atmosphérique
 * (règlement de 2006), 90 sur un V6 turbo (règlement de 2014). On étend chaque règle à sa suralimentation.
 */
export const formulaCrankHeightMm = (boosted: boolean): number => (boosted ? 90 : 58);
