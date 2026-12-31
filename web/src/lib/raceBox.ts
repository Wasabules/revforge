/**
 * La boîte d'une moto ou d'une monoplace, tirée de la fiche du C++. Celui-ci dimensionne toujours une boîte de voiture : trois
 * arbres, et un pont conique d'un seul étage. Ici, les mêmes rapports se taillent sur deux arbres, avec la réduction primaire
 * et la chaîne d'une moto, ou le pont en deux étages d'une monoplace. Les rapports sont ceux de la simulation, à l'arrondi des
 * dents près ; les nombres de dents, eux, ne sont que du dessin.
 */
import type { EngineConfig } from './config';
import type { BoxSpec } from './engine';
import { cassetteCentreMm, cassetteOrder, chainTeeth, familyOf, formulaFinalTeeth, pairTeeth, PRIMARY_RATIO, PRIMARY_TEETH, sizingTorqueNm, sprocketRadiusMm } from './machine';
import { raceClutchLayout, type RaceClutchLayout } from './raceClutch';

export interface RaceBox {
  family: 'motorcycle' | 'formula';
  box: BoxSpec;
  /** L'ordre des rapports le long des arbres, s'il est propre à la machine. */
  order: number[] | null;
  clutch: RaceClutchLayout;
  primary: { crank: number; clutch: number } | null;
  chain: { front: number; rear: number; radius: number } | null;
  cross: { driver: number; driven: number } | null;
  /** Les arbres de la boîte tournent d'autant moins vite que ce que dit la télémétrie, ramenée au vilebrequin. */
  reduction: number;
}

/** `null` pour une voiture, et pour ce qui n'existe que sur une voiture : double embrayage, convertisseur, électrique. */
export function raceBox(box: BoxSpec, config: EngineConfig, primaryCentre: number): RaceBox | null {
  const family = familyOf(config);
  if (family === 'car' || config.electric || box.kind > 2 || box.gears.length === 0) return null;
  const bike = family === 'motorcycle';
  const torque = sizingTorqueNm(config);
  const stage = box.threeShafts ? box.inputDriven / Math.max(box.inputDriver, 1) : 1;
  const gears = box.gears.map((gear) => {
    const ratio = gear.direct ? 1 : (stage * gear.driven) / Math.max(gear.driver, 1);
    return { ...gear, ...pairTeeth(ratio), direct: false };
  });
  const finalRatio = box.finalDrive > 0 ? box.finalDrive : box.finalRing / Math.max(box.finalPinion, 1);
  const chain = bike ? chainTeeth(finalRatio) : null;
  const final = bike ? null : formulaFinalTeeth(finalRatio);
  const centre = bike ? cassetteCentreMm(torque) : box.center;
  const spec: BoxSpec = {
    ...box,
    gears,
    threeShafts: false,
    hypoid: !bike,
    center: centre,
    // Des dents larges de moins d'un quart de l'entraxe, comme on les voit dans une cassette de moto.
    faceMm: bike ? centre * 0.235 : box.faceMm,
    moduleMm: ((2 * centre) / 49) * Math.cos((box.helix * Math.PI) / 180),
    coneRadiusMm: centre * 0.45,
    inputDriver: 0,
    inputDriven: 0,
    finalPinion: final ? final.bevel.driver : 0,
    finalRing: final ? final.bevel.driven : 0,
    reverseTeeth: bike ? [0, 0, 0] : box.reverseTeeth,
  };
  return {
    family,
    box: spec,
    order: bike ? cassetteOrder(gears.length) : null,
    clutch: raceClutchLayout(family, torque, primaryCentre),
    primary: bike ? { crank: PRIMARY_TEETH.crank, clutch: PRIMARY_TEETH.clutch } : null,
    chain: chain && { ...chain, radius: sprocketRadiusMm(chain.front) },
    cross: final ? final.cross : null,
    reduction: bike ? PRIMARY_RATIO : 1,
  };
}
