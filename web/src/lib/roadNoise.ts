/** Ce qu'on choisit d'entendre de la route : le vent, le roulement des pneus. Un choix d'écoute, gardé d'une visite à l'autre ; la voiture roule pareil. */
export interface RoadNoise {
  wind: boolean;
  tyres: boolean;
}

const KEY = 'revforge.roadNoise';

/** Le dernier choix ; les deux, à la première visite. */
export function storedRoadNoise(): RoadNoise {
  let off: string[] = [];
  try {
    off = (localStorage.getItem(KEY) ?? '').split(',');
  } catch {
    // Stockage refusé : le choix ne vaut que pour cette visite.
  }
  return { wind: !off.includes('wind'), tyres: !off.includes('tyres') };
}

export function storeRoadNoise(noise: RoadNoise): void {
  try {
    localStorage.setItem(KEY, [noise.wind ? '' : 'wind', noise.tyres ? '' : 'tyres'].filter(Boolean).join(','));
  } catch {
    // Stockage refusé : le choix ne vaut que pour cette visite.
  }
}
