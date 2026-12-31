import { REFERENCE_C } from './atmosphere';
import { camIsStock } from './cam';
import { leanCapable, type EngineConfig } from './config';

/**
 * Le cliquetis n'est calculé qu'une fois changé ce que lit sa carte (`combustionStock` et `knockConditionsStock`, combustion.cpp) :
 * la combustion, l'air du jour, la came, l'avance du calculateur, l'injection directe ou l'air de charge, sur un moteur à étincelle.
 * Avant, la carte d'origine reste sous sa limite, et il n'y a rien à montrer.
 */
export function knockModelled(config: EngineConfig): boolean {
  if (config.electric || !(config.fuel === 'petrol' || config.layout === 'rotary')) return false;
  const boosted = config.aspiration !== 'natural';
  const chargeAir = (boosted && config.intercooler !== 'air_to_air') || config.waterInjection || config.nitrousKw > 0;
  return config.compressionRatio !== 0 || config.fuelGrade !== 'ron95' || config.ambientC !== REFERENCE_C || config.altitudeM !== 0
    || !camIsStock(config) || config.ignitionOffsetDeg !== 0 || config.fuelSystem === 'direct' || chargeAir
    || (leanCapable(config) && (config.prechamber !== 'none' || config.leanLambda > 1 || config.fullLoadLambda > 1));
}
