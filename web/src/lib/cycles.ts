/**
 * Les cycles, vus du réglage : Otto, Atkinson et Miller sont le même quatre-temps, dont l'admission ferme plus ou moins tôt. Un cycle n'est donc pas un
 * réglage de plus : son nom se lit sur le moteur, et le choisir pose la fermeture, le taux et la suralimentation qui le font. Sans import de `config.ts` à
 * l'exécution : les essais sans navigateur le chargent.
 */
import type { EngineConfig } from './config';

export type CycleChoice = 'otto' | 'atkinson' | 'miller' | 'two_stroke';
export const CYCLE_CHOICES: CycleChoice[] = ['otto', 'atkinson', 'miller', 'two_stroke'];

type CycleConfig = Pick<EngineConfig, 'cycle' | 'intakeClosingDeg' | 'aspiration' | 'compressionRatio' | 'boostBar' | 'fuel'>;
export type CyclePatch = Partial<CycleConfig>;

/** Le cycle de ce moteur : détendu plus qu'il ne comprime, c'est Atkinson sans suralimentation, Miller avec. */
export function cycleOf(c: CycleConfig): CycleChoice {
  if (c.cycle === 'two_stroke') return 'two_stroke';
  if (!c.intakeClosingDeg) return 'otto';
  return c.aspiration === 'natural' ? 'atkinson' : 'miller';
}

/** Fermer plus tard laisse repartir une part de l'air, qu'un turbo remplace sur un cycle de Miller. Fermer très tôt se règle au curseur. */
const ATKINSON_CLOSING_DEG = 45;
const MILLER_CLOSING_DEG = 30;
/** Le taux que la compression écourtée permet : 13:1 sur les moteurs d'hybrides, 12,5:1 sur un petit turbo à cycle de Miller. */
const ATKINSON_RATIO = 13;
const MILLER_RATIO = 12.5;
const MILLER_BOOST_BAR = 0.4;
const MOST_BOOST_BAR = 3.5;

/**
 * Ce qu'il faut changer pour passer à ce cycle, et de quoi en revenir : `undo` rend au moteur ce qu'il avait avant de quitter le cycle d'Otto, tant que la
 * valeur posée n'a pas été retouchée.
 */
export function chooseCycle(c: CycleConfig, choice: CycleChoice, undo: CycleUndo | null): { patch: CyclePatch; undo: CycleUndo | null } {
  if (choice === cycleOf(c)) return { patch: {}, undo };
  const back = restored(c, undo);
  const from = { ...c, ...back, cycle: 'four_stroke' as const, intakeClosingDeg: 0 };
  if (choice === 'otto' || choice === 'two_stroke') {
    return { patch: { ...back, intakeClosingDeg: 0, cycle: choice === 'otto' ? 'four_stroke' : 'two_stroke' }, undo: null };
  }
  const miller = choice === 'miller';
  const patch: CyclePatch = { ...back, cycle: 'four_stroke', intakeClosingDeg: miller ? MILLER_CLOSING_DEG : ATKINSON_CLOSING_DEG };
  // Un diesel ne cliquette pas : son taux reste le sien.
  if (from.fuel !== 'diesel') patch.compressionRatio = Math.max(from.compressionRatio, miller ? MILLER_RATIO : ATKINSON_RATIO);
  if (miller) {
    patch.aspiration = from.aspiration === 'natural' ? 'turbo' : from.aspiration;
    patch.boostBar = Math.min(Math.round((from.boostBar + MILLER_BOOST_BAR) * 10) / 10, MOST_BOOST_BAR);
  } else patch.aspiration = 'natural';
  const set: CycleUndo = { before: {}, after: {} };
  for (const key of ['compressionRatio', 'aspiration', 'boostBar'] as const) {
    if (patch[key] === undefined) continue;
    Object.assign(set.before, { [key]: from[key] });
    Object.assign(set.after, { [key]: patch[key] });
  }
  return { patch, undo: set };
}

export interface CycleUndo {
  before: CyclePatch;
  after: CyclePatch;
}

function restored(c: CycleConfig, undo: CycleUndo | null): CyclePatch {
  const back: CyclePatch = {};
  if (!undo) return back;
  for (const key of ['compressionRatio', 'aspiration', 'boostBar'] as const) {
    if (undo.after[key] !== undefined && c[key] === undo.after[key]) Object.assign(back, { [key]: undo.before[key] });
  }
  return back;
}
