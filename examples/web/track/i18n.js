// Le texte de la piste d'essai : anglais par défaut, français au choix, comme le site (la même clé de stockage), jamais la langue du
// navigateur. Un petit dictionnaire propre à l'exemple ; `t` se relit à chaque affichage, canvas compris.

const EN = {
  title: 'Revforge test track',
  'sound.start': 'Click or press a key to start the sound',
  'sound.on': 'Sound on',
  'sound.off': 'Sound off',
  volume: 'Volume',
  car: 'Car',
  body: 'Body',
  'body.car': "The car's own",
  'body.city': 'City car',
  'body.compact': 'Compact',
  'body.coupe': 'Coupe',
  'body.supercar': 'Supercar',
  'body.van': 'Van',
  'body.retro': '80s coupe',
  'body.motorcycle': 'Motorcycle',
  'body.formula': 'Formula 1',
  'body.scooter': 'Scooter',
  'body.sedan': '90s sedan',
  tyres: 'Tyres',
  'tyre.body': 'As fitted',
  'tyre.touring': 'Touring',
  'tyre.summer': 'Summer',
  'tyre.sport': 'Sport',
  'tyre.semislick': 'Semi-slick',
  'tyre.drag': 'Drag',
  'tyre.slick': 'Slick',
  aids: 'Aids',
  'aid.abs': 'ABS',
  'aid.tcs': 'Traction control',
  'aid.esp': 'Stability control',
  'aid.steer': 'Steering assist',
  gearbox: 'Gearbox',
  'gearbox.auto': 'Automatic',
  'gearbox.manual': 'Manual',
  camera: 'Camera',
  'camera.chase': 'Chase',
  'camera.cabin': 'Cabin',
  'camera.trackside': 'Trackside',
  'camera.orbit': 'Orbit',
  physics: 'Show the physics',
  reset: 'Reset',
  goto: 'Go to',
  'zone.start': 'Start',
  'zone.skidpad': 'Skidpad 45.72 m',
  'zone.slalom': 'Slalom 18 m',
  'zone.braking': 'Braking zone',
  'zone.surfaces': 'Surfaces lane',
  'zone.kerb': 'Kerb',
  'zone.gravel': 'Gravel',
  'zone.grass': 'Grass',
  'zone.rumble': 'Rumble strips',
  'zone.bump': 'Bump',
  'zone.trap': 'Gravel trap',
  language: 'Français',
  'hud.kmh': 'km/h',
  'hud.rpm': 'rpm',
  'hud.gear': 'gear',
  'hud.neutral': 'N',
  'hud.reverse': 'R',
  'hud.surface': 'Under the wheels',
  'ground.asphalt': 'asphalt',
  'ground.rumbleStrip': 'rumble strips',
  'ground.kerb': 'kerb',
  'ground.grass': 'grass',
  'ground.gravel': 'gravel',
  'ground.gravelTrap': 'gravel trap',
  'ground.smoothFloor': 'smooth floor',
  'ov.grip': 'Grip circles: tyre force against what the tyre can give',
  'ov.bars': 'Bars: load (kN), suspension travel (mm, bump up)',
  'ov.load': 'Load',
  'ov.travel': 'Travel',
  'ov.gg': 'g-g: acceleration of the body',
  'ov.long': 'long.',
  'ov.lat': 'lat.',
  'ov.sideslip': 'Sideslip β',
  'ov.slipAngle': 'α',
  'ov.slipRatio': 'κ',
  'ov.traces': 'Last 10 s',
  'ov.steering': 'Steering wheel',
  'ov.throttle': 'Throttle',
  'ov.brake': 'Brake',
  'ov.gear': 'Gear',
  'ov.speed': 'Speed',
  'ov.aids': 'Aids at work',
  'ov.abs': 'ABS',
  'ov.tcs': 'TCS',
  'ov.esp': 'ESP',
  'ov.yaw': 'yaw rate / target',
  'ov.wheels': 'FL FR RL RR',
  'ov.note': 'Everything here is computed by the simulation.',
  'perf.physics': 'physics',
  'perf.render': 'render',
  'perf.sound': 'sound (worklet)',
  'perf.ms': 'ms per frame',
  'perf.frame60': 'ms per 60 Hz frame',
  'perf.load': '% of real time',
  'help.keys': '↑/W throttle · ↓/S brake · ←→/AD steer · Space handbrake · X forward/reverse · Q/E shift down/up (manual) · C camera · P physics · R reset',
  'help.pad': 'Gamepad: triggers throttle and brake, left stick steer, LB/RB shift, A handbrake, B forward/reverse, Y camera, X physics, Start reset',
  'gamepad.on': 'Gamepad connected',
  loading: 'Loading…',
  'error.load': 'The test track could not start',
};

const FR = {
  title: "Piste d'essai Revforge",
  'sound.start': 'Cliquez ou appuyez sur une touche pour lancer le son',
  'sound.on': 'Son',
  'sound.off': 'Son coupé',
  volume: 'Volume',
  car: 'Voiture',
  body: 'Carrosserie',
  'body.car': 'Celle de la voiture',
  'body.city': 'Citadine',
  'body.compact': 'Compacte',
  'body.coupe': 'Coupé',
  'body.supercar': 'Supercar',
  'body.van': 'Utilitaire',
  'body.retro': 'Coupé années 80',
  'body.motorcycle': 'Moto',
  'body.formula': 'Formule 1',
  'body.scooter': 'Scooter',
  'body.sedan': 'Berline années 90',
  tyres: 'Pneus',
  'tyre.body': "D'origine",
  'tyre.touring': 'Tourisme',
  'tyre.summer': 'Été',
  'tyre.sport': 'Sport',
  'tyre.semislick': 'Semi-slick',
  'tyre.drag': 'Dragster',
  'tyre.slick': 'Slick',
  aids: 'Aides',
  'aid.abs': 'ABS',
  'aid.tcs': 'Antipatinage',
  'aid.esp': 'Contrôle de stabilité',
  'aid.steer': 'Aide à la direction',
  gearbox: 'Boîte',
  'gearbox.auto': 'Automatique',
  'gearbox.manual': 'Manuelle',
  camera: 'Caméra',
  'camera.chase': 'Poursuite',
  'camera.cabin': 'Habitacle',
  'camera.trackside': 'Bord de piste',
  'camera.orbit': 'Orbite',
  physics: 'Voir la physique',
  reset: 'Remettre en place',
  goto: 'Aller à',
  'zone.start': 'Départ',
  'zone.skidpad': 'Skidpad 45,72 m',
  'zone.slalom': 'Slalom 18 m',
  'zone.braking': 'Zone de freinage',
  'zone.surfaces': 'Voie des revêtements',
  'zone.kerb': 'Vibreur',
  'zone.gravel': 'Gravier',
  'zone.grass': 'Herbe',
  'zone.rumble': 'Bandes rugueuses',
  'zone.bump': 'Bosse',
  'zone.trap': 'Bac à graviers',
  language: 'English',
  'hud.kmh': 'km/h',
  'hud.rpm': 'tr/min',
  'hud.gear': 'rapport',
  'hud.neutral': 'N',
  'hud.reverse': 'R',
  'hud.surface': 'Sous les roues',
  'ground.asphalt': 'enrobé',
  'ground.rumbleStrip': 'bandes rugueuses',
  'ground.kerb': 'vibreur',
  'ground.grass': 'herbe',
  'ground.gravel': 'gravier',
  'ground.gravelTrap': 'bac à graviers',
  'ground.smoothFloor': 'sol lisse',
  'ov.grip': "Cercles d'adhérence : la force du pneu face à ce qu'il peut donner",
  'ov.bars': 'Barres : charge (kN), débattement (mm, compression en haut)',
  'ov.load': 'Charge',
  'ov.travel': 'Débattement',
  'ov.gg': 'g-g : accélération de la caisse',
  'ov.long': 'long.',
  'ov.lat': 'lat.',
  'ov.sideslip': 'Dérive β',
  'ov.slipAngle': 'α',
  'ov.slipRatio': 'κ',
  'ov.traces': '10 dernières secondes',
  'ov.steering': 'Volant',
  'ov.throttle': 'Accélérateur',
  'ov.brake': 'Frein',
  'ov.gear': 'Rapport',
  'ov.speed': 'Vitesse',
  'ov.aids': 'Aides en action',
  'ov.abs': 'ABS',
  'ov.tcs': 'ASR',
  'ov.esp': 'ESP',
  'ov.yaw': 'lacet / consigne',
  'ov.wheels': 'AvG AvD ArG ArD',
  'ov.note': 'Tout ici est calculé par la simulation.',
  'perf.physics': 'physique',
  'perf.render': 'rendu',
  'perf.sound': 'son (worklet)',
  'perf.ms': 'ms par image',
  'perf.frame60': 'ms par image de 60 Hz',
  'perf.load': '% du temps réel',
  'help.keys': '↑/W accélérateur · ↓/S frein · ←→/AD volant · Espace frein à main · X avant/arrière · Q/E rapport −/+ (manuelle) · C caméra · P physique · R remise en place',
  'help.pad': 'Manette : gâchettes accélérateur et frein, stick gauche volant, LB/RB rapports, A frein à main, B avant/arrière, Y caméra, X physique, Start remise en place',
  'gamepad.on': 'Manette branchée',
  loading: 'Chargement…',
  'error.load': "La piste d'essai n'a pas pu démarrer",
};

/** Les noms français des voitures de la piste ; l'anglais vient de la bibliothèque (presets/presets.json). */
const FR_PRESETS = {
  city_14: 'Citadine 1.4',
  hot_hatch_turbo: 'Compacte 2.0 turbo',
  inline_six: '6 en ligne atmosphérique',
  flat_six: 'Flat-6 atmosphérique',
  v8_cross_plane: 'V8 cross-plane',
  v10_open: 'V10 ligne libre',
  diesel_four: 'Diesel 4 cylindres',
  electric: 'Électrique',
  retro_coupe: 'Coupé années 80, 2.5 six',
  twin_rotor_13: 'Birotor 1.3',
  bike_four: 'Superbike 1000, quatre en ligne',
  bike_crossplane: 'Superbike 1000, manetons croisés',
  bike_supercharged: '1000 à compresseur',
  formula_v6: 'Formule 1 V6 turbo',
  formula_v10: 'Formule 1 V10',
  scooter_50: 'Scooter 50 deux temps',
  sedan_16v: 'Berline 2.0 16V des années 90',
  sedan_record: 'Berline de record, 500 km/h',
};

const DICTS = { en: EN, fr: FR };
const KEY = 'revforge.lang';

function stored() {
  try {
    return localStorage.getItem(KEY) === 'fr' ? 'fr' : 'en';
  } catch {
    return 'en';
  }
}

let lang = stored();
const listeners = new Set();

export const i18n = {
  get lang() {
    return lang;
  },
  set(next) {
    lang = next === 'fr' ? 'fr' : 'en';
    try {
      localStorage.setItem(KEY, lang);
    } catch {
      // Un stockage refusé : la langue tient le temps de la page.
    }
    document.documentElement.lang = lang;
    for (const listener of listeners) listener(lang);
  },
  onChange(listener) {
    listeners.add(listener);
  },
};

/** Le texte de cette clé dans la langue courante ; l'anglais s'il manque, la clé sinon. */
export function t(key) {
  return DICTS[lang][key] ?? EN[key] ?? key;
}

/** Le nom d'une voiture : l'anglais de la bibliothèque, ou son français. */
export function presetName(id, english) {
  return lang === 'fr' ? (FR_PRESETS[id] ?? english) : english;
}

/** Un nombre, à `digits` décimales, avec la virgule en français. */
export function fixed(value, digits = 0) {
  // Ni « -0 » ni « -0,0 » : ce qui s'arrondit à zéro s'écrit zéro.
  const text = (Math.abs(value) < 0.5 * 10 ** -digits ? 0 : value).toFixed(digits);
  return lang === 'fr' ? text.replace('.', ',') : text;
}

/** Les éléments marqués `data-i18n` (texte), `data-i18n-title`, `data-i18n-aria` : relus à chaque changement de langue. */
export function translatePage(root = document) {
  for (const el of root.querySelectorAll('[data-i18n]')) el.textContent = t(el.dataset.i18n);
  for (const el of root.querySelectorAll('[data-i18n-title]')) el.title = t(el.dataset.i18nTitle);
  for (const el of root.querySelectorAll('[data-i18n-aria]')) el.setAttribute('aria-label', t(el.dataset.i18nAria));
  document.title = t('title');
  document.documentElement.lang = lang;
}

/** Les deux dictionnaires ont les mêmes clés (vérifié par la spécification Playwright de la piste). */
export const KEYS = { en: Object.keys(EN), fr: Object.keys(FR) };
