<script lang="ts">
  import { onMount, tick, untrack } from 'svelte';
  import CarSettings from './components/CarSettings.svelte';
  import CarStage from './components/CarStage.svelte';
  import Choices from './components/Choices.svelte';
  import DrivingChoices from './components/DrivingChoices.svelte';
  import EngineSettings from './components/EngineSettings.svelte';
  import EngineView from './components/EngineView.svelte';
  import ExhaustSettings from './components/ExhaustSettings.svelte';
  import ExhaustView from './components/ExhaustView.svelte';
  import GaugeBank from './components/GaugeBank.svelte';
  import GearboxPanel from './components/GearboxPanel.svelte';
  import ListenerPanel, { type Place } from './components/ListenerPanel.svelte';
  import Panel from './components/Panel.svelte';
  import Pedal from './components/Pedal.svelte';
  import PowerCurves from './components/PowerCurves.svelte';
  import PresetGallery from './components/PresetGallery.svelte';
  import ReadingsPage from './components/ReadingsPage.svelte';
  import Slider from './components/Slider.svelte';
  import Tachometer from './components/Tachometer.svelte';
  import { crossInline, oddFire } from './lib/architecture';
  import { AIR_FILTERS, BODIES, BOX_KINDS, CUSTOM_ID, DRIVES, EXHAUSTS, HEADERS, PRESETS, ROUTINGS, decodeConfig, encodeConfig, findPreset, strokeMm, type EngineConfig, type ShiftModeId, ANTI_LAGS, CAMSHAFTS, SUPERCHARGER_KINDS, FUEL_SYSTEMS, TYRES, isOpenBody, isRotary, usesTwinTurbo } from './lib/config';
  import { cycleOf } from './lib/cycles';
  import { BOOST_CONTROLS, DIESEL_INJECTIONS, FUEL_GRADES, INTERCOOLERS, REV_LIMITERS, TRACTION_CONTROLS, TUNING_FIELDS, TURBO_LAYOUTS, VALVE_TIMINGS, tuningArgs } from './lib/config';
  import { SITE_START_TEMP, START_TEMPS } from './lib/config';
  import { OIL_GRADES, hasMuffler, launchRpmFor, leanCapable } from './lib/config';
  import { heated, updateHeat, wallCelsius } from './lib/heat';
  import { TelemetryHistory } from './lib/history';
  import { Readings } from './lib/instruments';
  import { storedRoadNoise, storeRoadNoise, type RoadNoise } from './lib/roadNoise';
  import { Motion, rememberAnimations, rememberSpeed, SPEEDS, systemReducesMotion } from './lib/motion';
  import { EMPTY_SPEC, Engine, gearLabel, IDLE_TELEMETRY, KW_TO_HP, Listener, Mode, NoAudioOutput, type ModeValue, type Spec, type Telemetry } from './lib/engine';
  import { fixed, lang, setLang, t, whole, type MessageKey } from './lib/i18n.svelte';

  /** Le dépôt d'origine : le code du simulateur, sa bibliothèque et ses documents. */
  const REPOSITORY = 'https://github.com/Wasabules/revforge';
  /** Le jeu construit sur ce simulateur, dans la langue de la page ; `VITE_GAME_URL` en montre un autre, pour l'essayer chez soi. */
  const GAME = $derived(`${import.meta.env.VITE_GAME_URL ?? 'https://wasabules.github.io/revforge-circuit/'}?lang=${lang()}`);

  /** Pendant un glissé, ce qui coûte attend que le curseur reste immobile ce temps-là : la fiche, le son, les pièces de la vue du moteur. */
  const PAUSE_MS = 150;

  type DriveMode = 'neutral' | 'drive' | 'lap';
  const DRIVE_MODES: { value: DriveMode; label: string; help: string; mode: ModeValue }[] = [
    { value: 'neutral', get label() { return t('mode.neutral'); }, get help() { return t('mode.neutral.help'); }, mode: Mode.Neutral },
    { value: 'drive', get label() { return t('mode.drive'); }, get help() { return t('mode.drive.help'); }, mode: Mode.Drive },
    { value: 'lap', get label() { return t('mode.lap'); }, get help() { return t('mode.lap.help'); }, mode: Mode.Lap },
  ];
  type Gearbox = 'auto' | 'manual';
  const GEARBOXES: { value: Gearbox; label: string }[] = [
    { value: 'auto', get label() { return t('gearboxMode.auto'); } },
    { value: 'manual', get label() { return t('gearboxMode.manual'); } },
  ];
  const CLUTCH_MODES = [
    { value: 'assist', get label() { return t('clutchMode.assist'); } },
    { value: 'foot', get label() { return t('clutchMode.foot'); } },
  ];

  // Remplacée trente fois par seconde : un simple objet, sans proxy par champ.
  let telemetry = $state.raw<Telemetry>(IDLE_TELEMETRY);
  // Des fonctions plutôt que du texte : un message déjà affiché suit lui aussi la langue.
  let failure = $state<(() => string) | null>(null);
  let notice = $state<(() => string) | null>(null);
  // Toutes les vues partagent la même horloge : pistons, bouffées et turbine restent en phase.
  const motion = new Motion();
  let animated = $state(!motion.reduced);
  let speed = $state(motion.slow);

  function setSpeed(slow: number) {
    speed = slow;
    motion.slow = slow;
    rememberSpeed(slow);
  }

  function setAnimated(on: boolean) {
    animated = on;
    motion.reduced = !on;
    rememberAnimations(on);
  }
  const readings = new Readings(motion);
  // Les dernières minutes, pour les graphiques à la demande : mémoire fixe, rien n'est dessiné panneau fermé.
  const telemetryLog = new TelemetryHistory(motion);
  // Le rupteur coupe par à-coups trop brefs pour être lus : le voyant reste allumé un instant.
  let limiter = $state(false);
  let limiterUntil = 0;
  const engine = new Engine(
    (next) => {
      telemetry = next;
      const now = performance.now();
      telemetryLog.push(next, now);
      // Le rupteur progressif ne coupe pas tout : il se lit à part. Le launch control et le passage à fond ont leur voyant.
      if ((next.cut || next.ecuLimiter) && !next.cranking && !next.ecuLaunch && !next.ecuFlat) limiterUntil = now + 400;
      limiter = now < limiterUntil;
      stepLaunch(next, now);
    },
    (message) => (failure = () => message),
  );

  const fromLink = decodeConfig(decodeURIComponent(location.hash.replace(/^#m=/, '')));
  let config = $state<EngineConfig>(fromLink ?? PRESETS[1].config);
  /** Le moteur de l'arrivée : tant qu'il tourne, l'adresse n'a pas besoin de le dire. */
  const startedAs = encodeConfig(fromLink ?? PRESETS[1].config);
  let loaded = $state(false);
  let running = $state(false);
  let starting = $state(false);
  let driveMode = $state<DriveMode>('neutral');
  let gearbox = $state<Gearbox>('auto');
  let shiftMode = $state<ShiftModeId>('normal');
  let listener = $state<Place>(Listener.Outside);
  let roadNoise = $state<RoadNoise>(storedRoadNoise());
  $effect(() => {
    storeRoadNoise(roadNoise);
    engine.setRoadNoise(roadNoise);
  });
  let volume = $state(0.7);
  let pedal = $state(0);
  let brake = $state(0);
  let clutch = $state(0);
  // Assisté : le levier actionne aussi l'embrayage. Au pied : passer sans débrayer gratte.
  let footClutch = $state(false);
  let gamepad = $state<string | null>(null);
  // Le départ au launch control : la voiture s'arrête, le moteur tient son régime contre le frein, puis elle est partie, pied au plancher.
  let launch = $state<'off' | 'stopping' | 'holding' | 'gone'>('off');
  let launchSince = 0;
  // Pendant le glissé d'un curseur : l'aperçu suit chaque mouvement, le son et la fiche l'arrêt du curseur, le lien le relâchement.
  let draft = $state<Partial<EngineConfig>>({});

  const shown = $derived({ ...config, ...draft });
  const preset = $derived(findPreset(config));
  const current = $derived(DRIVE_MODES.find((mode) => mode.value === driveMode)!);
  // La fiche se calcule sur ce thread, de 20 à 120 ms par réglage : posé, tout de suite ; pendant le glissé d'un curseur, une fois
  // qu'il s'arrête, sans quoi chaque mouvement figeait la page autant. Le 0 à 100, jusqu'à 0,6 s, se calcule dans un worker, une
  // fois le réglage posé : « … » en attendant.
  const settledSpec = $derived(loaded ? engine.spec(config) : EMPTY_SPEC);
  let draftSpec = $state<Spec | null>(null);
  // Le réglage glissé, une fois le curseur immobile : le son le reçoit alors, et la vue du moteur en refait ses pièces.
  let paused = $state<EngineConfig | null>(null);
  let draftTimer: ReturnType<typeof setTimeout> | undefined;
  $effect(() => {
    const next = shown;
    const dragging = Object.keys(draft).length > 0;
    clearTimeout(draftTimer);
    if (!dragging) {
      draftSpec = null;
      paused = null;
      return;
    }
    draftTimer = setTimeout(() => {
      paused = next;
      // Le son d'abord. Le worklet y reconstruit le modèle de conduite (jusqu'à 28 ms sur son thread, pour 2,7 ms par bloc) : à
      // chaque mouvement, le son décrochait.
      engine.setConfig(next);
      if (loaded) draftSpec = engine.spec(next);
    }, PAUSE_MS);
  });
  /** Ce que montrent les pièces de la vue du moteur : refaire sa 3D coûte de 50 à 180 ms, une fois le curseur arrêté seulement. */
  const posed = $derived(Object.keys(draft).length > 0 ? (paused ?? config) : config);
  let sprint = $state<{ config: EngineConfig; seconds: number } | null>(null);
  $effect(() => {
    const next = config;
    if (!loaded) return;
    void engine.sprint(next).then((seconds) => {
      if (seconds !== null) sprint = { config: next, seconds };
    });
  });
  const spec = $derived.by<Spec>(() => {
    const dragging = Object.keys(draft).length > 0;
    const base = dragging && draftSpec ? draftSpec : settledSpec;
    return { ...base, zeroTo100: !dragging && sprint?.config === config ? sprint.seconds : Number.NaN };
  });
  // Un scooter n'a ni levier ni palettes : le choix d'une autre voiture attend qu'elle revienne.
  const rollers = $derived(!config.electric && config.boxKind === 'rollers');
  const manual = $derived(driveMode === 'drive' && gearbox === 'manual' && !config.electric && !rollers);
  // Aux palettes, c'est aussi le conducteur qui passe les rapports, sans pédale d'embrayage.
  const paddles = $derived(driveMode === 'drive' && gearbox === 'auto' && shiftMode === 'paddles' && !config.electric && !rollers);
  const liveHp = $derived(running ? Math.max(telemetry.power, 0) * KW_TO_HP : 0);
  const liveTorque = $derived(running ? telemetry.torque : 0);
  const weightRatio = $derived(spec.peakHp > 0 ? Math.round((spec.peakHp / shown.massKg) * 1000) : 0);

  $effect(() => {
    engine.setControls(pedal, brake, clutch);
  });

  $effect(() => {
    engine.setManual(gearbox === 'manual' && !rollers);
  });

  $effect(() => {
    engine.setClutchAssist(!footClutch);
  });

  onMount(() => {
    engine.load().then(() => (loaded = true)).catch((error) => (failure = () => t('error.load', { error })));
    if (import.meta.env.DEV || location.search.includes('test')) {
      (window as unknown as Record<string, unknown>).__revforge = { engine, telemetry: () => telemetry, spec: () => spec, motion, telemetryLog, readings, encodeConfig, decodeConfig, config: () => config, tuningFields: TUNING_FIELDS, tuningArgs };
    }
    const stopGamepad = pollGamepad();
    const stopHeat = followHeat();
    return () => {
      stopGamepad();
      stopHeat();
    };
  });

  function apply(next: Partial<EngineConfig>) {
    config = { ...config, ...next };
    draft = {};
    engine.setConfig(config);
    history.replaceState(null, '', `#m=${encodeConfig(config)}`);
  }

  /** Au glissé : l'aperçu suit chaque mouvement ; le son et la fiche, l'arrêt du curseur (`paused`) ; le lien, le relâchement (`apply`). */
  function live(next: Partial<EngineConfig>) {
    draft = next;
  }

  function choosePreset(id: string) {
    const chosen = PRESETS.find((item) => item.id === id);
    if (!chosen) return;
    config = chosen.config;
    draft = {};
    engine.setConfig(config);
    history.replaceState(null, '', `#m=${encodeConfig(config)}`);
  }

  async function toggleEngine() {
    if (running) {
      running = false;
      releaseAll();
      engine.stop();
      return;
    }
    starting = true;
    failure = null;
    try {
      await engine.start(config, current.mode, volume);
      running = true;
    } catch (error) {
      failure = error instanceof NoAudioOutput ? () => t('error.noAudio') : () => t('error.start', { error: String(error) });
    } finally {
      starting = false;
    }
  }

  function chooseDriveMode(value: DriveMode) {
    driveMode = value;
    releaseAll();
    if (running) engine.setMode(current.mode);
  }

  const typing = (event: KeyboardEvent) => {
    const target = event.target as HTMLElement;
    return target.tagName === 'SELECT' || (target.tagName === 'INPUT' && event.code !== 'Space');
  };

  /** La clé tenue au doigt : elle revient quand on le lève, où qu'il soit. */
  let keyHeld = $state(false);
  /** Calé, ou la clé tenue : le bouton du démarreur est là. */
  const restarting = $derived(running && (telemetry.stalled || keyHeld));
  function turnKey(event: PointerEvent) {
    if (event.button !== 0) return;
    engine.crank();
    keyHeld = true;
    const release = () => {
      keyHeld = false;
      engine.releaseKey();
      window.removeEventListener('pointerup', release);
      window.removeEventListener('pointercancel', release);
    };
    window.addEventListener('pointerup', release);
    window.addEventListener('pointercancel', release);
  }

  function onKey(event: KeyboardEvent, down: boolean) {
    // Échap ferme le volet, même si une touche de conduite ne fait rien à cet instant.
    if (down && event.key === 'Escape' && panel) {
      event.preventDefault();
      closePanel();
      return;
    }
    if (!running || typing(event)) return;
    // D tourne la clé, tant qu'on la tient : relâchée avant que le moteur ait pris, le calculateur la tient encore un temps.
    if (down && !event.repeat && event.code === 'KeyD' && telemetry.stalled) engine.crank();
    if (!down && event.code === 'KeyD') engine.releaseKey();
    if (event.code === 'KeyL' && !config.electric && !event.ctrlKey && !event.metaKey && !event.altKey) {
      event.preventDefault();
      if (!down) releaseLaunch();
      else if (!event.repeat) armLaunch();
      return;
    }
    if (driveMode === 'lap') {
      // Pas de pédale en balade : Espace ne fait pas défiler, mais active encore un bouton sélectionné.
      if (event.code === 'Space' && (event.target as HTMLElement).tagName !== 'BUTTON') event.preventDefault();
      return;
    }
    const drive = driveMode === 'drive';
    let action: (() => void) | null = null;
    if (event.code === 'Space' || event.code === 'ArrowUp') {
      // Maj : à mi-course, pour doser au clavier.
      action = () => takeOver() && (pedal = down ? (event.shiftKey ? 0.45 : 1) : 0);
    } else if (drive && (event.code === 'KeyB' || event.code === 'ArrowDown')) {
      action = () => takeOver() && (brake = down ? 1 : 0);
    } else if (manual && event.code === 'KeyC') {
      action = () => takeOver() && (clutch = down ? 1 : 0);
    } else if ((manual || paddles) && event.code === 'ArrowRight') {
      action = () => down && engine.shift(1);
    } else if ((manual || paddles) && event.code === 'ArrowLeft') {
      action = () => down && engine.shift(-1);
    }
    if (!action) return;
    // Une touche maintenue se répète : chaque répétition ferait défiler la page si on ne la retenait pas.
    event.preventDefault();
    if (!event.repeat) action();
  }

  function releaseAll() {
    launch = 'off';
    pedal = 0;
    brake = 0;
    clutch = 0;
  }

  /**
   * Le bouton du launch control, tenu : de n'importe quel mode et à n'importe quelle vitesse, la voiture passe en conduite et freine
   * jusqu'à l'arrêt ; `stepLaunch` met alors le pied au plancher contre le frein. Un moteur sans launch control en reçoit un.
   */
  function armLaunch() {
    if (!running || telemetry.stalled || telemetry.cranking || config.electric || launch === 'stopping' || launch === 'holding') return;
    if (driveMode !== 'drive') chooseDriveMode('drive');
    if (config.launchRpm === 0) apply({ launchRpm: launchRpmFor(config) });
    launch = 'stopping';
    launchSince = performance.now();
    pedal = 0;
    brake = 1;
    clutch = manual ? 1 : 0;
  }

  /** Lâché : la voiture part, pied au plancher, jusqu'à ce que le conducteur touche une pédale. */
  function releaseLaunch() {
    if (launch === 'stopping') releaseAll();
    if (launch !== 'holding') return;
    launch = 'gone';
    brake = 0;
    clutch = 0;
  }

  function stepLaunch(next: Telemetry, now: number) {
    if (launch === 'off') return;
    if (next.stalled) {
      releaseAll();
      return;
    }
    // Un temps mort : la télémétrie doit venir du mode et du moteur demandés, et un passage ne se demande pas trente fois par seconde.
    if (launch !== 'stopping' || now - launchSince < 250 || next.speed > 1) return;
    if ((manual || paddles) && next.gear !== 1) {
      launchSince = now;
      if (!next.shifting) engine.shift(next.gear < 1 ? 1 : -1);
      return;
    }
    launch = 'holding';
    pedal = 1;
  }

  /** Vrai si les pédales sont au conducteur : le launch control les tient tant qu'on l'appuie, et la première pédale touchée ensuite les reprend. */
  function takeOver(): boolean {
    if (launch === 'stopping' || launch === 'holding') return false;
    if (launch === 'gone') releaseAll();
    return true;
  }

  /** Manette : gâchettes analogiques pour l'accélérateur et le frein, boutons d'épaule pour la boîte. */
  function pollGamepad() {
    let frame = 0;
    let wasUp = false;
    let wasDown = false;
    let wasActive = false;
    const poll = () => {
      frame = requestAnimationFrame(poll);
      const pad = [...(navigator.getGamepads?.() ?? [])].find((item) => item);
      gamepad = pad ? pad.id : null;
      if (!pad || !running || driveMode === 'lap') return;
      const throttle = pad.buttons[7]?.value ?? 0;
      const stop = pad.buttons[6]?.value ?? 0;
      const clutchHeld = pad.buttons[0]?.pressed ? 1 : 0;
      const active = throttle > 0.02 || stop > 0.02 || clutchHeld > 0;
      if ((active || wasActive) && takeOver()) {
        pedal = throttle;
        brake = driveMode === 'drive' ? stop : 0;
        if (manual) clutch = clutchHeld;
      }
      wasActive = active;
      const up = pad.buttons[5]?.pressed ?? false;
      const down = pad.buttons[4]?.pressed ?? false;
      if ((manual || paddles) && up && !wasUp) engine.shift(1);
      if ((manual || paddles) && down && !wasDown) engine.shift(-1);
      wasUp = up;
      wasDown = down;
    };
    poll();
    return () => cancelAnimationFrame(frame);
  }

  /**
   * Le thème suit la température de la ligne, que telle ou telle vue soit à l'écran ou non : `Motion` ne compte qu'une fois
   * par image, et ne calcule pas le gaz pour autant. Une voiture électrique n'a pas de ligne : pas de température à montrer.
   */
  function followHeat() {
    let frame = 0;
    const tick = (now: number) => {
      frame = requestAnimationFrame(tick);
      motion.update(now, telemetry, shown, false);
      updateHeat(now, shown.electric ? null : wallCelsius(motion.heat), motion.reduced);
    };
    frame = requestAnimationFrame(tick);
    return () => cancelAnimationFrame(frame);
  }

  async function copyLink() {
    history.replaceState(null, '', `#m=${encodeConfig(config)}`);
    // Le lien ne porte ni la langue ni la page : celui qui l'ouvre garde la sienne, et arrive sur le tableau de bord.
    const link = new URL(location.href);
    link.searchParams.delete('lang');
    link.searchParams.delete('page');
    try {
      await navigator.clipboard.writeText(link.href);
      notice = () => t('notice.copied');
    } catch {
      history.replaceState(null, '', link);
      notice = () => t('notice.copyRefused');
    }
    setTimeout(() => (notice = null), 2500);
  }

  function exportWav(scenario: 'lap' | 'blips') {
    const url = URL.createObjectURL(engine.renderWav(config, scenario, listener));
    const link = document.createElement('a');
    link.href = url;
    link.download = `revforge-${preset?.id ?? CUSTOM_ID}-${t(scenario === 'lap' ? 'file.lap' : 'file.blips')}.wav`;
    link.click();
    setTimeout(() => URL.revokeObjectURL(url), 10_000);
  }

  const decimal = (value: number, digits = 1) => fixed(value, digits);

  // ── Les jauges lisent la simulation une fois par image, hors du cycle de rendu de la page. ──

  /** `gas` : seules les jauges qui en dépendent font avancer le modèle du gaz. Le reste ne le demande pas. */
  function sample(now: number, gas = false) {
    motion.update(now, telemetry, shown, gas);
    // Le son ne dit les températures qu'une fois sa première télémétrie reçue ; avant, et moteur coupé, le C++ de la page.
    const live = running && telemetry !== IDLE_TELEMETRY;
    const resting = live ? null : engine.restingThermal(now);
    readings.update(now, telemetry, shown, live, resting ?? { coolantC: spec.startCoolantC, oilC: spec.startOilC, batteryC: spec.startBatteryC, batteryV: spec.startBatteryV });
  }

  // ── Deux pages, le même poste de conduite : le tableau de bord, et toutes les mesures. ──

  type PageId = 'dashboard' | 'readings';
  const PAGES: { id: PageId; label: MessageKey }[] = [
    { id: 'dashboard', label: 'page.dashboard' },
    { id: 'readings', label: 'page.readings' },
  ];
  const pageInAddress = (): PageId => (new URLSearchParams(location.search).get('page') === 'readings' ? 'readings' : 'dashboard');
  let page = $state<PageId>(pageInAddress());
  // Les vues en 3D coûtent cher à refaire : montées la première fois que le tableau de bord paraît, puis cachées et en pause.
  let dashboardSeen = $state(pageInAddress() === 'dashboard');
  /** L'adresse d'une page, pour l'ouvrir dans un autre onglet : la même voiture, sans le reste. */
  const pageLink = (id: PageId) => `${id === 'readings' ? '?page=readings' : './'}#m=${encodeConfig(config)}`;

  function showPage(id: PageId) {
    page = id;
    if (id === 'dashboard') dashboardSeen = true;
    void tick().then(() => window.scrollTo(0, 0));
  }

  function openPage(event: MouseEvent, id: PageId) {
    // Un clic qui demande un autre onglet garde son sens.
    if (event.ctrlKey || event.metaKey || event.shiftKey || event.altKey) return;
    event.preventDefault();
    if (id === page) return;
    const address = new URL(location.href);
    if (id === 'readings') address.searchParams.set('page', id);
    else address.searchParams.delete('page');
    history.pushState(null, '', address);
    showPage(id);
  }

  /** Le bouton Précédent du navigateur change de page, jamais de moteur : l'adresse retrouvée reprend celui qui tourne. */
  function onPopState() {
    const id = pageInAddress();
    if (id === page) return;
    showPage(id);
    if (location.hash || encodeConfig(config) !== startedAs) history.replaceState(null, '', `#m=${encodeConfig(config)}`);
  }

  // ── Les vues : une à la fois, montée la première fois qu'on la demande, puis en pause cachée. ──

  type ViewId = 'engine' | 'clutch' | 'gearbox' | 'gas';
  const VIEW_KEY = 'revforge.view';
  const VIEWS: { id: ViewId; label: MessageKey }[] = [
    { id: 'engine', label: 'view.engine' },
    { id: 'clutch', label: 'view.clutch' },
    { id: 'gearbox', label: 'view.gearbox' },
    { id: 'gas', label: 'view.gas' },
  ];
  function storedView(): ViewId {
    try {
      const stored = localStorage.getItem(VIEW_KEY);
      if (VIEWS.some((item) => item.id === stored)) return stored as ViewId;
    } catch {
      // Rien de retenu.
    }
    return 'engine';
  }
  let view = $state<ViewId>(storedView());
  let mounted = $state<Record<ViewId, boolean>>({ engine: false, clutch: false, gearbox: false, gas: false, [storedView()]: true });

  // L'embrayage et la boîte se téléchargent la première fois qu'on les demande, comme three.js : à elles deux, un cinquième du
  // paquet principal. Un échec (le réseau) se dit à leur place, et se retente au clic suivant.
  let ClutchView = $state.raw<typeof import('./components/ClutchView.svelte').default | null>(null);
  let GearboxView = $state.raw<typeof import('./components/GearboxView.svelte').default | null>(null);
  let VariatorView = $state.raw<typeof import('./components/VariatorView.svelte').default | null>(null);
  let ShoeClutchView = $state.raw<typeof import('./components/ShoeClutchView.svelte').default | null>(null);
  let missing = $state<Partial<Record<ViewId, boolean>>>({});
  const variatorBox = () => spec.box.cvt !== null || spec.box.roller !== null;
  function fetchView(id: ViewId) {
    missing[id] = false;
    const failed = () => (missing[id] = true);
    // Un embrayage centrifuge n'a ni disque ni pédale : il a sa vue.
    if (id === 'clutch' && spec.box.roller && !ShoeClutchView) import('./components/ShoeClutchView.svelte').then((module) => (ShoeClutchView = module.default), failed);
    if (id === 'clutch' && !spec.box.roller && !ClutchView) import('./components/ClutchView.svelte').then((module) => (ClutchView = module.default), failed);
    // Un variateur n'a ni pignons ni baladeurs : sa vue est la sienne, chargée la première fois qu'on en monte un.
    if (id === 'gearbox' && variatorBox() && !VariatorView) import('./components/VariatorView.svelte').then((module) => (VariatorView = module.default), failed);
    if (id === 'gearbox' && !variatorBox() && !GearboxView) import('./components/GearboxView.svelte').then((module) => (GearboxView = module.default), failed);
  }
  fetchView(storedView());
  // Un variateur monté à la place de pignons, ou l'inverse : l'autre vue arrive.
  const variator = $derived(variatorBox());
  const centrifugal = $derived(spec.box.roller !== null);
  $effect(() => {
    if (mounted.gearbox && (variator ? !VariatorView : !GearboxView)) untrack(() => fetchView('gearbox'));
    if (mounted.clutch && (centrifugal ? !ShoeClutchView : !ClutchView)) untrack(() => fetchView('clutch'));
  });

  function chooseView(next: ViewId) {
    fetchView(next);
    mounted[next] = true;
    view = next;
    try {
      localStorage.setItem(VIEW_KEY, next);
    } catch {
      // Le choix vaudra pour cette visite.
    }
  }
  /** Une vue cachée ne reçoit plus la télémétrie : son texte ne se recalcule pas pour rien. */
  const feed = (id: ViewId) => (page === 'dashboard' && view === id ? telemetry : IDLE_TELEMETRY);

  // ── Les volets de réglage ──

  type PanelId = 'engine' | 'exhaust' | 'gearbox' | 'car' | 'listener' | 'share' | 'display';
  const PANEL_IDS: PanelId[] = ['engine', 'exhaust', 'gearbox', 'car', 'listener', 'share', 'display'];
  const PANEL_LABEL: Record<PanelId, MessageKey> = { engine: 'panel.engine', exhaust: 'panel.exhaust', gearbox: 'panel.gearbox', car: 'panel.car', listener: 'panel.listener', share: 'panel.share', display: 'panel.display' };
  const openers: Partial<Record<PanelId, HTMLButtonElement>> = {};
  let panel = $state<PanelId | null>(null);

  function openerAction(node: HTMLButtonElement, id: PanelId) {
    openers[id] = node;
    return { destroy() { delete openers[id]; } };
  }

  function togglePanel(id: PanelId) {
    if (panel === id) closePanel();
    else panel = id;
  }

  /** Le focus revient au bouton qui a ouvert le volet. */
  function closePanel() {
    const from = panel;
    panel = null;
    if (from) openers[from]?.focus();
  }

  const POSITION_LABEL: Record<number, MessageKey> = {
    [Listener.Outside]: 'listener.pos.behind',
    [Listener.Front]: 'listener.pos.front',
    [Listener.Side]: 'listener.pos.side',
    [Listener.Far]: 'listener.pos.far',
    [Listener.Pipe]: 'listener.pos.pipe',
    [Listener.Microphone]: 'listener.pos.mic',
    [Listener.Cabin]: 'listener.pos.cabin',
    [Listener.EngineBay]: 'listener.pos.bay',
  };

  /** Ce qui est réglé, écrit sur chaque bouton : rien n'est caché derrière un volet fermé. */
  // Un turbo à essence et un système choisi : sinon, le réglage n'agit pas, et rien ne doit le laisser croire.
  const antiLagFitted = $derived(!shown.electric && shown.aspiration === 'turbo' && shown.fuel === 'petrol' && shown.antiLag !== 'off');
  const summaries = $derived.by((): Record<PanelId, string> => {
    const c = shown;
    const hp = Math.round(spec.peakHp);
    const label = <T extends string>(list: { value: T; label: string }[], value: T) => list.find((item) => item.value === value)?.label ?? '';
    /** Un morceau du résumé, précédé de son séparateur ; rien quand le réglage est au défaut ou n'a pas de sens ici. */
    const part = (text: string | false) => (text ? ` · ${text}` : '');
    const rotary = isRotary(c);
    const diesel = c.fuel === 'diesel' && !rotary;
    const valves = !rotary && c.cycle !== 'two_stroke';
    const turbo = c.aspiration === 'turbo';
    return {
      // Une ligne par réglage, comme les sections du volet : chaque sujet ajoute la sienne sans toucher aux autres.
      engine: c.electric ? t('summary.electric', { hp }) : [
        rotary ? t('summary.rotary', { litres: decimal(c.displacementCc / 1000), cylinders: c.cylinders, hp }) : t(c.displacementCc < 300 ? 'summary.engineCc' : 'summary.engine', { cc: c.displacementCc, litres: decimal(c.displacementCc / 1000), cylinders: c.cylinders, hp, bore: c.boreMm, stroke: Math.round(strokeMm(c)) }),
        part(c.aspiration === 'supercharger' && label(SUPERCHARGER_KINDS, c.superchargerKind)),
        part(c.airFilter !== 'stock' && label(AIR_FILTERS, c.airFilter)),
        turbo && c.turboPipeMm !== 400 ? t('summary.turboPipe', { m: decimal(c.turboPipeMm / 1000) }) : '',
        part(valves && c.camshaft !== 'dohc' && label(CAMSHAFTS, c.camshaft)),
        part(c.fuel !== 'diesel' && c.fuelSystem !== 'injection' && (c.fuelSystem === 'multi' && rotary ? t('fuelSystem.multi.rotary') : label(FUEL_SYSTEMS, c.fuelSystem))),
        part(antiLagFitted && label(ANTI_LAGS, c.antiLag)),
        // Le socle moteur : architecture et cycle, combustion, distribution, alimentation, suralimentation, calculateur.
        part(!rotary && c.cycle !== 'four_stroke' && t('summary.twoStroke')),
        part(!rotary && c.cycle === 'two_stroke' && c.reedValves && t('summary.reed')),
        part(valves && c.intakeClosingDeg !== 0 && t(cycleOf(c) === 'miller' ? 'summary.miller' : 'summary.atkinson')),
        part(oddFire(c) && t('summary.sharedPins')),
        part(crossInline(c) && t('summary.crossPins')),
        part(c.flywheelPercent !== 100 && t('summary.flywheel', { percent: c.flywheelPercent })),
        part(c.compressionRatio !== 0 && t('summary.compression', { ratio: decimal(c.compressionRatio) })),
        part(!diesel && c.fuelGrade !== 'ron95' && label(FUEL_GRADES, c.fuelGrade)),
        part(!rotary && leanCapable(c) && c.prechamber !== 'none' && t(c.prechamber === 'active' ? 'summary.prechamber.active' : 'summary.prechamber')),
        part(valves && c.camDurationDeg !== 0 && t('summary.camDuration', { deg: c.camDurationDeg })),
        part(valves && c.camLiftMm !== 0 && t('summary.camLift', { mm: decimal(c.camLiftMm) })),
        part(valves && c.lobeSeparationDeg !== 0 && t('summary.lsa', { deg: c.lobeSeparationDeg })),
        part(valves && c.valveTiming !== 'fixed' && label(VALVE_TIMINGS, c.valveTiming)),
        part(valves && c.valveSprings !== 'stock' && t(c.valveSprings === 'pneumatic' ? 'summary.pneumaticSprings' : 'summary.stiffSprings')),
        part(diesel && c.dieselInjection !== 'mechanical' && label(DIESEL_INJECTIONS, c.dieselInjection)),
        part(!rotary && c.egr && t('summary.egr')),
        part((diesel || c.fuelSystem === 'direct') && c.particulateFilter && t('summary.dpf')),
        part(turbo && c.turboLayout !== 'single' && label(TURBO_LAYOUTS, c.turboLayout)),
        part(turbo && !usesTwinTurbo(c) && c.electricTurboKw !== 0 && t('summary.electricTurbo', { kw: c.electricTurboKw })),
        part(turbo && c.twinScroll && t('summary.twinScroll')),
        part(turbo && c.variableGeometry && t('summary.vgt')),
        part(turbo && !c.variableGeometry && c.openWastegate && t('summary.openWastegate')),
        part(turbo && c.boostControl !== 'spring' && t('summary.boostControl', { kind: label(BOOST_CONTROLS, c.boostControl) })),
        part(c.aspiration !== 'natural' && c.intercooler !== 'air_to_air' && t('summary.intercooler', { kind: label(INTERCOOLERS, c.intercooler) })),
        part(!diesel && c.waterInjection && t('summary.water')),
        part(!diesel && c.nitrousKw !== 0 && t('summary.nitrous', { kw: c.nitrousKw })),
        part(!diesel && c.ignitionOffsetDeg !== 0 && t('summary.advance', { deg: c.ignitionOffsetDeg > 0 ? `+${c.ignitionOffsetDeg}` : c.ignitionOffsetDeg })),
        part(!diesel && c.fullLoadLambda !== 0 && t('summary.lambda', { lambda: fixed(c.fullLoadLambda, 2) })),
        part(leanCapable(c) && c.leanLambda !== 0 && t('summary.lean', { lambda: fixed(c.leanLambda, 2) })),
        part(c.fuelFlowKgH !== 0 && c.cycle !== 'two_stroke' && c.fuelSystem !== 'single' && c.fuelSystem !== 'multi' && t('summary.fuelFlow', { flow: c.fuelFlowKgH })),
        part(c.idleRpm !== 0 && t('summary.idle', { rpm: c.idleRpm })),
        part(c.revLimiter !== 'stock' && t('summary.limiter', { kind: label(REV_LIMITERS, c.revLimiter) })),
        part(c.launchRpm !== 0 && t('summary.launch', { rpm: c.launchRpm })),
        part(c.flatShift && t('summary.flatShift')),
        part(c.tractionControl !== 'off' && t('summary.traction', { kind: label(TRACTION_CONTROLS, c.tractionControl) })),
      ].join(''),
      exhaust: c.electric ? t('summary.noExhaust') : t('summary.exhaust', { line: label(EXHAUSTS, c.exhaust), outlets: label(ROUTINGS, c.routing) }) + part(!rotary && c.cycle !== 'two_stroke' && c.headers !== 'stock' && label(HEADERS, c.headers)) + part(hasMuffler(c.exhaust) && c.mufflerPercent !== 100 && t('summary.muffler', { percent: c.mufflerPercent })),
      gearbox: spec.gears === 1 ? t('spec.gears.one') : c.boxKind === 'rollers' ? t('summary.rollers') + part(c.boxRollerG !== 0 && t('summary.rollers.mass', { g: decimal(c.boxRollerG) })) + part(c.boxClutchIn !== 0 && t('summary.rollers.clutch', { rpm: whole(c.boxClutchIn) })) + part(c.boxContraSpring !== 0 && t('summary.rollers.spring', { percent: c.boxContraSpring })) : c.boxKind === 'cvt' ? t('summary.cvt') : t('summary.gearbox', { gears: t('spec.gears.many', { gears: spec.gears }), kind: label(BOX_KINDS, c.boxKind) }),
      // Les conditions, rangées dans le volet de la voiture : l'air, l'altitude, le moteur au démarrage.
      car: [
        isOpenBody(c) ? t('summary.openCar', { body: label(BODIES, c.body), mass: c.massKg }) : t('summary.car', { body: label(BODIES, c.body), mass: c.massKg, drive: label(DRIVES, c.drive) }),
        part(c.tyre !== 'touring' && t('summary.tyre', { tyre: label(TYRES, c.tyre) })),
        part((c.dragArea > 0 || c.downforceArea > 0) && t('summary.aero')),
        part(c.ambientC !== 20 && t('summary.ambient', { c: c.ambientC })),
        part(c.altitudeM !== 0 && t('summary.altitude', { m: whole(c.altitudeM) })),
        // Ce qui diffère du défaut du site, une nuit dehors (le C++ et la CLI, eux, partent chauds).
        part(!c.electric && c.startTemp !== SITE_START_TEMP && t('summary.startTemp', { state: label(START_TEMPS, c.startTemp) })),
        part(!c.electric && c.oilGrade !== '5w30' && t('summary.oil', { oil: label(OIL_GRADES, c.oilGrade) })),
      ].join(''),
      listener: [typeof listener === 'number' ? t(isOpenBody(c) && listener === Listener.Cabin ? 'listener.pos.rider' : isOpenBody(c) && listener === Listener.EngineBay ? 'listener.pos.engine' : POSITION_LABEL[listener]) : t('listener.free'), roadNoise.wind ? '' : t('listener.noWind'), roadNoise.tyres ? '' : t('listener.noTyres')].filter(Boolean).join(' · '),
      share: preset?.name ?? t('builder.custom'),
      display: animated ? t('summary.display', { lang: t('display.languageName'), speed: t(`speed.${speed}` as MessageKey) }) : t('summary.displayOff', { lang: t('display.languageName') }),
    };
  });

  // Les dimensions de la barre et du poste de conduite collé en bas du téléphone : le volet se cale dessus.
  let barHeight = $state(0);
  let dockHeight = $state(0);
</script>

<svelte:window onkeydown={(event) => onKey(event, true)} onkeyup={(event) => onKey(event, false)} onblur={releaseAll} onpopstate={onPopState} />

<div class="page" style:--panel-top="{barHeight + 8}px" style:--dock-h="{dockHeight}px">
  <div class="bar" data-sticky-bar bind:clientHeight={barHeight} use:heated>
    <div class="heat-bar" aria-hidden="true"></div>
    <div class="bar-row">
      <header class="top">
        <h1>Rev<span>forge</span></h1>
        <p>{t('header.tagline')}</p>
        <nav class="pages" aria-label={t('page.nav')}>
          {#each PAGES as item (item.id)}
            <a href={pageLink(item.id)} aria-current={page === item.id ? 'page' : undefined} onclick={(event) => openPage(event, item.id)} data-testid="page-{item.id}">{t(item.label)}</a>
          {/each}
          <a href={GAME} target="_blank" rel="noopener" title={t('page.game.title')} data-testid="game-link">{t('page.game')}</a>
          <a href={REPOSITORY} target="_blank" rel="noopener" title={t('page.source.title')} data-testid="source-link">GitHub</a>
        </nav>
      </header>
      <nav class="config" aria-label={t('panel.nav')}>
        {#each PANEL_IDS as id (id)}
          <button type="button" use:openerAction={id} class="plate" class:open={panel === id} aria-haspopup="dialog" aria-expanded={panel === id} aria-controls="panel-{id}" aria-labelledby="config-{id}" aria-describedby="config-{id}-summary" onclick={() => togglePanel(id)} data-testid="open-{id}">
            <span class="name" id="config-{id}">{t(PANEL_LABEL[id])}</span>
            <span class="value" id="config-{id}-summary" title={summaries[id]} data-testid="open-{id}-summary">{summaries[id]}</span>
          </button>
        {/each}
      </nav>
    </div>
  </div>

  {#if !animated && systemReducesMotion()}
    <p class="motion-note" data-testid="animations-note">
      {t('animations.system')}
      <button type="button" onclick={() => setAnimated(true)}>{t('animations.enable')}</button>
    </p>
  {/if}

  {#if failure}
    <p class="failure" role="alert">{failure()}</p>
  {/if}

  <main class:with-panel={panel !== null && panel !== 'share'}>
    <section class="card cockpit" aria-label={t('section.cockpit')}>
      <div class="dial">
        <Tachometer rpm={() => motion.rpm} speed={() => motion.speed} gear={() => gearLabel(telemetry)} redline={spec.redline} idle={spec.idle} {running} showRoad={driveMode !== 'neutral'} sample={(now) => sample(now)} />
      </div>

      <div class="live" aria-live="off">
        <div><span>{t('common.power')}</span><strong data-testid="live-hp">{Math.round(liveHp)} {t('unit.hp')}</strong></div>
        <div><span>{t('common.torque')}</span><strong data-testid="live-torque">{Math.round(liveTorque)} Nm</strong></div>
        <div><span>{t('common.level')}</span><strong data-testid="live-dba">{running && telemetry.levelDbA > 5 ? `${Math.round(telemetry.levelDbA)} dB(A)` : '—'}</strong></div>
        {#if shown.aspiration === 'turbo' && !shown.electric}
          <div><span>{t('live.turbo')}</span><strong data-testid="live-boost">{decimal(telemetry.boost * shown.boostBar)} bar</strong></div>
        {:else if shown.aspiration === 'supercharger' && !shown.electric}
          <div><span>{t('live.charger')}</span><strong data-testid="live-boost">{decimal(telemetry.boost * shown.boostBar)} bar</strong></div>
        {/if}
      </div>

      <!-- Une place réservée : le voyant qui s'allume ne déplace pas la pédale sous le doigt. -->
      <div class="flags">
        {#if running && telemetry.startFailed && telemetry.stalled}
          <p class="flag danger"><span>{t('common.state')}</span><strong data-testid="start-failed">{t('state.startFailed')} · {decimal(telemetry.batteryV)} V</strong></p>
        {:else if running && telemetry.stalled}
          <p class="flag danger"><span>{t('common.state')}</span><strong data-testid="stalled">{t('state.stalled')}</strong></p>
        {:else if running && telemetry.preheat > 0}
          <p class="flag info"><span>{t('common.state')}</span><strong data-testid="preheat">{t('state.preheat')}</strong></p>
        {:else if running && telemetry.boxBroken}
          <p class="flag danger"><span>{t('common.state')}</span><strong data-testid="box-broken">{t('state.boxBroken')}</strong></p>
        {:else if running && telemetry.grinding > 5}
          <p class="flag"><span>{t('common.state')}</span><strong data-testid="box-grinding">{t('state.grinding')}</strong></p>
        {:else if running && telemetry.overload > 1}
          <p class="flag"><span>{t('common.state')}</span><strong data-testid="box-overload">{t('state.overload')}</strong></p>
        {:else if running && telemetry.lugging}
          <p class="flag"><span>{t('common.state')}</span><strong>{t('state.lugging')}</strong></p>
        {:else if running && telemetry.ecuLaunch}
          <p class="flag info"><span>{t('common.state')}</span><strong data-testid="live-launch">{t('state.launch')}</strong></p>
        {:else if limiter && running && !telemetry.cranking}
          <p class="flag danger"><span>{t('common.state')}</span><strong>{t('state.limiter')}</strong></p>
        {:else if running && telemetry.ecuFlat}
          <p class="flag info"><span>{t('common.state')}</span><strong data-testid="live-flat">{t('state.flatShift')}</strong></p>
        {:else if running && telemetry.ecuTraction > 0.02}
          <p class="flag"><span>{t('common.state')}</span><strong data-testid="live-traction">{t('state.traction')}</strong></p>
        {:else if telemetry.cranking}
          <!-- La batterie se lit ici quand elle compte : sous le démarreur. Le reste du temps, elle est sur la page des mesures. -->
          <p class="flag info"><span>{t('common.state')}</span><strong data-testid="live-cranking">{t('state.cranking')} · {decimal(telemetry.batteryV)} V</strong></p>
        {:else if Math.abs(telemetry.slip) > 4}
          <p class="flag"><span>{t('common.state')}</span><strong>{t('state.slip')}</strong></p>
        {:else if running && telemetry.antiLag}
          <p class="flag info"><span>{t('common.state')}</span><strong data-testid="live-antilag">{t('state.antiLag')}</strong></p>
        {/if}
      </div>

      <div class="dock" class:manual bind:clientHeight={dockHeight}>
        <div class="dock-actions" use:heated>
          <button type="button" class="start plate" class:on={running} disabled={!loaded || starting} onclick={toggleEngine} data-testid="start">
            {#if !loaded}{t('start.loading')}{:else if starting}{t('start.starting')}{:else if running}{t('start.stop')}{:else}{t('start.start')}{/if}
          </button>
          {#if restarting}
            <!-- La clé : le démarreur tourne tant qu'on appuie ; un clic court laisse le calculateur le tenir jusqu'à la prise. -->
            <button type="button" class="restart plate" onpointerdown={turnKey} onclick={(event) => { if (event.detail === 0) engine.crank(); }} data-testid="restart">{t('start.restart')}</button>
          {/if}
          {#if running && telemetry.boxBroken}
            <button type="button" class="restart plate" onclick={() => engine.repairGearbox()} data-testid="box-repair">{t('start.repair')}</button>
          {/if}
        </div>

        {#if manual || paddles}
          <div class="shifter">
            <button type="button" disabled={!running} onclick={() => engine.shift(-1)} data-testid="shift-down" aria-label={t('shift.down.aria')}>{t('shift.down')}</button>
            <output data-testid="manual-gear">{gearLabel(telemetry)}</output>
            <button type="button" disabled={!running} onclick={() => engine.shift(1)} data-testid="shift-up" aria-label={t('shift.up.aria')}>{t('shift.up')}</button>
          </div>
        {/if}

        {#if driveMode !== 'lap'}
          <div class="pedals">
            {#if manual}
              <Pedal label={t('common.clutch')} hint={t('pedal.clutch.hint')} pressure={clutch} disabled={!running} onchange={(value) => takeOver() && (clutch = value)} />
            {/if}
            {#if driveMode === 'drive'}
              <Pedal label={t('pedal.brake')} hint={t('pedal.brake.hint')} tone="danger" pressure={brake} disabled={!running} onchange={(value) => takeOver() && (brake = value)} />
            {/if}
            <Pedal label={t('pedal.throttle')} hint={t('pedal.throttle.hint')} pressure={pedal} disabled={!running} variable onchange={(value) => takeOver() && (pedal = value)} />
          </div>
        {/if}

        {#if !config.electric && !restarting}
          <!-- Tenu, la jauge du bouton monte avec la pression du turbo : c'est elle qu'on attend pour lâcher. Moteur calé, « Relancer » prend sa place :
               ce qui est dessous ne descend pas. -->
          <div class="launch" data-testid="launch-control" data-launch={launch}>
            <Pedal label={t('launch.label')} hint={t(`launch.${launch}`)} pressure={launch === 'off' ? 0 : launch !== 'holding' ? 0.15 : config.aspiration === 'turbo' ? Math.min(Math.max(telemetry.boost, 0.15), 1) : 1}
              disabled={!running} onchange={(value) => (value > 0 ? armLaunch() : releaseLaunch())} />
          </div>
        {/if}
      </div>

      <div class="modes">
        <Choices label={t('mode.label')} options={DRIVE_MODES} value={driveMode} onchange={chooseDriveMode} />
        <p class="help">{current.help}</p>
        {#if driveMode === 'drive' && !config.electric && !rollers}
          <Choices label={t('common.gearbox')} options={GEARBOXES} value={gearbox} onchange={(value) => (gearbox = value)} />
        {/if}
        <DrivingChoices {engine} {driveMode} {gearbox} electric={config.electric} {rollers} {running} {telemetry} bind:shiftMode />
        {#if manual}
          <p class="help">{t('shift.help')}</p>
          <Choices label={t('common.clutch')} options={CLUTCH_MODES} value={footClutch ? 'foot' : 'assist'} onchange={(value) => (footClutch = value === 'foot')} />
        {/if}
        <Slider label={t('volume')} value={volume} min={0} max={1} step={0.01} format={(value) => t('unit.percent', { value: Math.round(value * 100) })}
          oninput={(value) => engine.setVolume(value)}
          onchange={(value) => { volume = value; engine.setVolume(value); }} />
        {#if gamepad}
          <p class="help" data-testid="gamepad">{t('gamepad')}</p>
        {/if}
      </div>
    </section>

    {#if dashboardSeen}
    <div class="center" hidden={page !== 'dashboard'}>
      <section class="card stage" aria-label={t('section.car')}>
        <CarStage config={shown} {telemetry} {motion} {brake} />
        <dl class="figures" data-testid="spec">
          {#if spec.peakHp > 0}
            <div><dt>{t('common.power')}</dt><dd data-testid="spec-hp">{Math.round(spec.peakHp)} {t('unit.hp')}</dd></div>
            <div><dt>{t('common.torque')}</dt><dd data-testid="spec-torque">{Math.round(spec.peakTorque)} Nm</dd></div>
            <div><dt>{t('spec.weightRatio')}</dt><dd>{weightRatio} {t('unit.hpPerTon')}</dd></div>
            <div><dt>{t('spec.zeroTo100')}</dt><dd data-testid="spec-100" aria-busy={Number.isNaN(spec.zeroTo100)}>{Number.isNaN(spec.zeroTo100) ? '…' : spec.zeroTo100 > 0 ? `${decimal(spec.zeroTo100)} s` : '—'}</dd></div>
            <div><dt>{t('spec.topSpeed')}</dt><dd data-testid="spec-top">{Math.round(spec.topSpeed)} km/h</dd></div>
            <div><dt>{t('common.gearbox')}</dt><dd>{spec.gears === 1 ? t('spec.gears.one') : spec.box.roller ? t('spec.rollers') : spec.box.cvt ? 'CVT' : t('spec.gears.many', { gears: spec.gears })}</dd></div>
          {/if}
        </dl>
      </section>

      <section class="card views">
        <div class="tabs" role="group" aria-label={t('view.group')} use:heated>
          {#each VIEWS as item (item.id)}
            <button type="button" aria-pressed={view === item.id} onclick={() => chooseView(item.id)} data-testid="view-{item.id}">{t(item.label)}</button>
          {/each}
        </div>
        {#if mounted.engine}
          <section class="pane" hidden={view !== 'engine'} aria-label={t('section.engine')}>
            <EngineView config={shown} shape={posed} telemetry={feed('engine')} {motion} slow={speed} />
          </section>
        {/if}
        {#if mounted.clutch}
          <section class="pane" hidden={view !== 'clutch'} aria-label={t('section.clutch')}>
            {#if centrifugal && spec.box.roller && ShoeClutchView}
              <ShoeClutchView config={shown} telemetry={feed('clutch')} {motion} slow={speed} box={spec.box} />
            {:else if ClutchView && !centrifugal}
              <ClutchView config={shown} telemetry={feed('clutch')} {motion} peakTorque={spec.peakTorque} ratios={spec.ratios} />
            {:else}
              <p class="fetching" role="status">{t(missing.clutch ? 'view.missing' : 'view.fetching')}</p>
            {/if}
          </section>
        {/if}
        {#if mounted.gearbox}
          <section class="pane" hidden={view !== 'gearbox'} aria-label={t('section.gearbox.aria')}>
            {#if variator && VariatorView}
              <VariatorView config={shown} telemetry={feed('gearbox')} {motion} slow={speed} box={spec.box} />
            {:else if GearboxView && !variator}
              <GearboxView config={shown} telemetry={feed('gearbox')} {motion} slow={speed} box={spec.box} starterRing={spec.starter.ring} />
            {:else}
              <p class="fetching" role="status">{t(missing.gearbox ? 'view.missing' : 'view.fetching')}</p>
            {/if}
          </section>
        {/if}
        {#if mounted.gas}
          <section class="pane" hidden={view !== 'gas'} aria-label={t('section.gas.aria')}>
            <ExhaustView config={shown} telemetry={feed('gas')} {motion} slow={speed} />
          </section>
        {/if}
      </section>
    </div>
    {/if}

    {#if page === 'dashboard'}
      <!-- Ce qu'on surveille en roulant. Tout le reste a sa page. -->
      <aside class="rail" aria-label={t('section.instruments')}>
        <section class="card">
          <GaugeBank brief config={shown} {spec} {motion} {readings} telemetry={() => telemetry} running={() => running} {sample} onrefill={() => engine.refillNitrous()} />
        </section>
        <section class="card" aria-label={t('section.curves.aria')}>
          <PowerCurves {spec} rpm={telemetry.rpm} {liveHp} {liveTorque} {running} />
        </section>
        <a class="more plate" href={pageLink('readings')} onclick={(event) => openPage(event, 'readings')} data-testid="all-readings">
          <strong>{t('page.all')}</strong>
          <span>{t('page.all.what')}</span>
        </a>
      </aside>
    {:else}
      <ReadingsPage config={shown} {spec} {engine} {motion} {readings} history={telemetryLog} telemetry={() => telemetry} rpm={telemetry.rpm} {liveHp} {liveTorque} {running} {sample} />
    {/if}
  </main>

  <footer>
    <p aria-hidden="true">{t('header.tagline')}</p>
    <p>{t('footer.note')} <a href={REPOSITORY} target="_blank" rel="noopener" data-testid="source-footer">{t('footer.source')}</a> · <a href={GAME} target="_blank" rel="noopener" data-testid="game-footer">{t('footer.game')}</a></p>
  </footer>

  <!-- Les volets restent montés, cachés : leur état survit, et le lien, la position d'écoute et la fiche continuent de vivre. -->
  <Panel id="engine" title={t('panel.engine')} open={panel === 'engine'} onclose={closePanel}>
    <EngineSettings {config} {shown} {spec} onapply={apply} onlive={live} />
  </Panel>
  <Panel id="exhaust" title={t('panel.exhaust')} open={panel === 'exhaust'} onclose={closePanel}>
    <ExhaustSettings {config} {shown} onapply={apply} onlive={live} />
  </Panel>
  <Panel id="gearbox" title={t('panel.gearbox')} open={panel === 'gearbox'} onclose={closePanel}>
    <GearboxPanel {config} {shown} {spec} rpm={panel === 'gearbox' ? telemetry.rpm : 0} speed={panel === 'gearbox' ? telemetry.speed : 0} gear={panel === 'gearbox' ? telemetry.gear : 0} step={panel === 'gearbox' ? telemetry.cvtStep : 0} {running} onapply={apply} onlive={live} />
  </Panel>
  <Panel id="car" title={t('panel.car')} open={panel === 'car'} onclose={closePanel}>
    <CarSettings {config} {shown} {spec} onapply={apply} onlive={live} />
  </Panel>
  <Panel id="listener" title={t('section.listener')} open={panel === 'listener'} onclose={closePanel}>
    <ListenerPanel config={shown} settled={config} telemetry={panel === 'listener' ? telemetry : IDLE_TELEMETRY} {motion} {engine} {loaded} {running} bind:place={listener} bind:roadNoise />
  </Panel>
  <Panel id="share" title={t('panel.share')} wide open={panel === 'share'} onclose={closePanel}>
    <!-- Ce qui est monté, et ce qu'on en fait ; dessous, tout ce qu'on peut monter à la place. -->
    <div class="mounted">
      <div class="preset">
        <strong data-testid="preset" data-preset={preset?.id ?? CUSTOM_ID}>{preset?.name ?? t('builder.custom')}</strong>
        <small>{preset?.description ?? t('builder.customHelp')}</small>
      </div>
      <div class="actions">
        <!-- Le jeu lit ce lien de partage (`src/cars/link.ts` de son dépôt) ; il n'a pas de voiture électrique. -->
        {#if !config.electric}
          <a href={`${GAME}#m=${encodeConfig(config)}`} target="_blank" rel="noopener" title={t('builder.playCar.title')} data-testid="play-car">{t('builder.playCar')}</a>
        {/if}
        <button type="button" onclick={copyLink} data-testid="share">{t('builder.copyLink')}</button>
        <button type="button" disabled={!loaded} onclick={() => exportWav('blips')} data-testid="export-blips">{t('builder.wavBlips')}</button>
        <button type="button" disabled={!loaded} onclick={() => exportWav('lap')} data-testid="export-lap">{t('builder.wavLap')}</button>
      </div>
    </div>
    {#if notice}
      <p class="help" role="status">{notice()}</p>
    {/if}
    <PresetGallery chosen={preset?.id} onchoose={choosePreset} />
    <p class="help">{t('gallery.note')}</p>
  </Panel>
  <Panel id="display" title={t('panel.display')} open={panel === 'display'} onclose={closePanel}>
    <fieldset class="group">
      <legend>{t('display.language')}</legend>
      <div class="lang" role="group" aria-label={t('lang.group')}>
        <button type="button" lang="en" aria-label="English" aria-pressed={lang() === 'en'} onclick={() => setLang('en')} data-testid="lang-en">EN</button>
        <button type="button" lang="fr" aria-label="Français" aria-pressed={lang() === 'fr'} onclick={() => setLang('fr')} data-testid="lang-fr">FR</button>
      </div>
    </fieldset>
    <fieldset class="group">
      <legend>{t('display.animations')}</legend>
      <button type="button" class="animations" aria-pressed={animated} onclick={() => setAnimated(!animated)} data-testid="animations">{t(animated ? 'animations.on' : 'animations.off')}</button>
    </fieldset>
    <div>
      <Choices label={t('speed.label')} options={SPEEDS.map((value) => ({ value, label: t(`speed.${value}`) }))} value={speed} onchange={setSpeed} />
      {#if speed === 1}<p class="help" data-testid="speed-help">{t('speed.help')}</p>{/if}
    </div>
  </Panel>
</div>

<style>
  /* Le volet a la largeur du rail, qu'il recouvre sur un écran moyen : il laisse la vue et le poste de conduite. */
  .page { --panel-w: clamp(320px, 25vw, 460px); --cockpit-w: clamp(290px, 21vw, 460px); padding: 0 12px 24px; }
  /* Les boutons de réglage restent à portée : le volet s'accroche sous cette barre. */
  .bar { position: sticky; top: 0; z-index: 10; margin: 0 -12px 8px; background: var(--bg); }
  .heat-bar { height: 4px; background: var(--heat); }
  .bar-row { display: flex; align-items: stretch; gap: 16px; padding: 10px 12px 8px; }
  .top { flex: none; display: flex; flex-direction: column; justify-content: center; }
  h1 { margin: 0; font-family: var(--display); font-size: clamp(2rem, 3vw, 2.75rem); font-weight: 800; line-height: 1; letter-spacing: 0.01em; text-transform: uppercase; }
  h1 span { color: var(--heat-text); }
  /* L'accroche se lit au pied de la page : la barre garde sa hauteur pour les plaques. */
  .top p { position: absolute; width: 1px; height: 1px; margin: -1px; overflow: hidden; clip-path: inset(50%); white-space: nowrap; }
  .pages { display: flex; flex-wrap: wrap; gap: 0 14px; margin-top: 6px; }
  .pages a { padding: 2px 0 4px; color: var(--text-quiet); font-size: var(--type-body); font-weight: 600; line-height: 1.2; text-decoration: none; white-space: nowrap; }
  .pages a:hover { color: var(--text); }
  .pages a[aria-current] { color: var(--text); box-shadow: inset 0 -2px 0 var(--heat-text); }
  .config { flex: 1; min-width: 0; display: grid; grid-template-columns: repeat(7, minmax(0, 1fr)); gap: 8px; }
  .config button { display: flex; flex-direction: column; justify-content: space-between; gap: 4px; min-width: 0; min-height: clamp(72px, 9.5vh, 92px); padding: 10px clamp(10px, 0.97vw, 14px); color: var(--text); text-align: left; cursor: pointer; --cut: 16px; }
  .config button:hover { --plate: var(--surface-high); }
  .config button.open, .config button.open:hover { --plate: var(--heat); color: var(--on-heat); }
  .name { font-family: var(--display); font-size: clamp(1.25rem, 1.65vw, 1.875rem); font-weight: 800; line-height: 1; text-transform: uppercase; }
  /* Deux lignes, l'essentiel d'abord : un moteur très modifié en remplirait dix, et la barre mangeait le haut de l'écran. Le reste est au survol et dans le volet. */
  .value { display: -webkit-box; -webkit-box-orient: vertical; -webkit-line-clamp: 2; line-clamp: 2; overflow: hidden; color: var(--text-dim); font-size: clamp(0.75rem, 0.95vw, 0.9375rem); line-height: 1.2; font-variant-numeric: tabular-nums; overflow-wrap: anywhere; }
  .open .value { color: inherit; font-weight: 600; }

  .motion-note { margin: 0 0 8px; padding: 8px 12px; background: var(--surface); color: var(--text-dim); font-size: var(--type-body); }
  .motion-note button { margin-left: 8px; min-height: 30px; padding: 0 10px; border: 0; background: var(--control); color: var(--on-control); font-size: var(--type-body); font-weight: 600; cursor: pointer; }
  .failure { margin: 0 0 8px; padding: 10px 14px; color: var(--text); background: color-mix(in srgb, var(--danger) 26%, var(--surface)); }

  main {
    --rail-w: clamp(310px, 25vw, 640px);
    display: grid;
    grid-template-columns: var(--cockpit-w) minmax(0, 1fr) var(--rail-w);
    gap: 8px;
    align-items: start;
  }
  .card { display: flex; flex-direction: column; gap: 8px; min-width: 0; padding: 12px 14px; background: var(--surface); }

  /* Le poste de conduite reste sous la main : ce qu'il montre ne demande pas le gaz, il ne coûte rien de plus. */
  .cockpit { position: sticky; top: calc(var(--panel-top, 0px)); gap: 8px; max-height: calc(100vh - var(--panel-top, 0px) - 8px); overflow-y: auto; scrollbar-width: thin; scrollbar-color: var(--line-strong) transparent; --pedal-h: 92px; }
  .center { display: flex; flex-direction: column; gap: 8px; min-width: 0; }
  .center[hidden] { display: none; }
  main > :global(.readings-page) { grid-column: 2 / -1; }
  .rail { display: flex; flex-direction: column; gap: 8px; min-width: 0; }
  .more { display: flex; flex-direction: column; gap: 2px; padding: 12px 14px; color: var(--text); text-decoration: none; }
  .more:hover { --plate: var(--surface-high); }
  .more strong { font-family: var(--display); font-size: 1.375rem; font-weight: 800; line-height: 1; text-transform: uppercase; }
  .more span { color: var(--text-dim); font-size: var(--type-small); }
  .stage { gap: 4px; padding: 6px 14px 10px; }
  .views { gap: 8px; }
  .pane { min-width: 0; }
  .pane[hidden] { display: none; }
  /* La place d'une vue qui arrive : la page ne saute pas quand elle se pose. */
  .fetching { display: grid; place-items: center; min-height: 22rem; margin: 0; color: var(--text-quiet); }
  .tabs { display: flex; flex-wrap: wrap; gap: 4px 20px; }
  .tabs button { min-height: 36px; padding: 0 2px; border: 0; background: transparent; color: var(--text-quiet); font-family: var(--display); font-size: 1.375rem; font-weight: 700; text-transform: uppercase; line-height: 1; cursor: pointer; }
  .tabs button:hover { color: var(--text); }
  .tabs button[aria-pressed='true'] { color: var(--text); box-shadow: inset 0 -3px 0 var(--heat-text); }

  .figures { display: flex; flex-wrap: wrap; justify-content: space-between; gap: 2px 16px; margin: 0; min-height: 44px; }
  dt { color: var(--text-dim); font-size: var(--type-label); }
  dd { margin: 0; font-family: var(--display); font-size: 1.5rem; font-weight: 700; line-height: 1.1; white-space: nowrap; }

  .live { display: grid; grid-auto-flow: column; grid-auto-columns: minmax(0, 1fr); gap: 2px 6px; }
  .live div { display: flex; flex-direction: column; align-items: center; min-width: 0; text-align: center; }
  .live span { color: var(--text-dim); font-size: var(--type-small); line-height: 1.2; }
  /* Ces chiffres changent sans cesse : Big Shoulders n'a pas de chiffres de largeur fixe, Inter Tight si. */
  .live strong { font-size: clamp(0.9375rem, 1.15vw, 1.25rem); font-weight: 600; font-variant-numeric: tabular-nums; white-space: nowrap; }
  .flags { min-height: 24px; }
  .flag { display: flex; justify-content: center; align-items: baseline; gap: 6px; margin: 0; padding: 1px 8px; background: color-mix(in srgb, var(--warn) 22%, var(--surface)); }
  .flag span { color: var(--text-dim); font-size: var(--type-small); }
  .flag strong { font-size: var(--type-body); font-weight: 600; }
  .flag.danger { background: color-mix(in srgb, var(--danger) 30%, var(--surface)); }
  .flag.info { background: var(--surface-raised); }

  .dock { display: flex; flex-direction: column; gap: 8px; }
  .dock-actions { display: flex; flex-wrap: wrap; gap: 8px; }
  .dock-actions > * { flex: 1 1 auto; }
  .start { min-height: 48px; padding: 0 16px; color: var(--on-control); font-family: var(--display); font-size: 1.5rem; font-weight: 800; line-height: 1; text-transform: uppercase; cursor: pointer; --plate: var(--control); --cut: 10px; }
  .start.on { color: var(--text); --plate: var(--surface-high); }
  .start:disabled { opacity: 0.6; cursor: wait; }
  .restart { min-height: 48px; padding: 0 12px; color: var(--on-heat); font-family: var(--display); font-size: 1.25rem; font-weight: 800; line-height: 1; text-transform: uppercase; cursor: pointer; --plate: var(--heat); --cut: 10px; }
  .pedals { display: flex; gap: 8px; }
  .launch { display: flex; --pedal-h: 56px; }
  .shifter { display: grid; grid-template-columns: 1fr auto 1fr; align-items: center; gap: 8px; }
  .shifter button { min-height: 40px; border: 0; background: var(--surface-raised); color: var(--text); font-size: var(--type-body); cursor: pointer; }
  .shifter button:hover:not(:disabled) { background: var(--surface-high); }
  .shifter button:disabled { opacity: 0.45; cursor: not-allowed; }
  .shifter output { min-width: 2ch; font-family: var(--display); font-size: 2rem; font-weight: 800; line-height: 1; text-align: center; }
  .modes { display: flex; flex-direction: column; gap: 10px; padding-top: 4px; }
  .help { margin: 0; color: var(--text-dim); font-size: var(--type-small); }

  footer { display: flex; flex-direction: column; gap: 2px; margin-top: 12px; color: var(--text-dim); font-size: var(--type-small); }
  footer p { margin: 0; }
  footer a { color: var(--text); }

  .mounted { display: flex; flex-wrap: wrap; justify-content: space-between; align-items: center; gap: 10px 24px; }
  .preset { display: flex; flex: 1 1 260px; flex-direction: column; gap: 4px; }
  .preset strong { font-family: var(--display); font-size: 1.5rem; font-weight: 700; line-height: 1.05; }
  .preset small { color: var(--text-dim); font-size: var(--type-body); }
  .actions { display: flex; flex-wrap: wrap; gap: 8px; }
  .actions button, .actions a { min-height: 44px; padding: 0 14px; border: 0; background: var(--surface-raised); color: var(--text); font-size: var(--type-body); cursor: pointer; }
  .actions a { display: inline-flex; align-items: center; text-decoration: none; }
  .actions button:hover:not(:disabled), .actions a:hover { background: var(--surface-high); }
  .actions button:disabled { opacity: 0.45; cursor: not-allowed; }
  .group { margin: 0; padding: 0; border: 0; min-width: 0; }
  legend { padding: 0; margin-bottom: 8px; color: var(--text-dim); font-size: 0.85rem; }
  .lang { display: inline-flex; gap: 2px; }
  .lang button { min-width: 48px; min-height: 44px; padding: 0 8px; border: 0; background: var(--surface-raised); color: var(--text-dim); font-size: var(--type-body); cursor: pointer; }
  .lang button:hover:not([aria-pressed='true']) { background: var(--surface-high); }
  .lang button[aria-pressed='true'] { background: var(--control); color: var(--on-control); font-weight: 600; }
  .animations { min-height: 44px; padding: 0 14px; border: 0; background: var(--surface-raised); color: var(--text); font-size: var(--type-body); cursor: pointer; }
  .animations:hover { background: var(--surface-high); }

  /* Assez large pour un volet en plus : la page se resserre, rien de ce qu'elle montre n'est couvert. */
  @media (min-width: 1800px) {
    main.with-panel { padding-right: calc(var(--panel-w) + 8px); --rail-w: clamp(310px, 20vw, 460px); }
  }
  @media (min-width: 1181px) {
    main {
      --car-h: clamp(170px, 25vh, 360px);
      --view-h: clamp(340px, calc(100vh - 25vh - 370px), 900px);
      --view-aspect: auto;
      --view-max: none;
    }
  }
  @media (max-width: 1180px) {
    .page { --cockpit-w: 300px; }
    main { grid-template-columns: var(--cockpit-w) minmax(0, 1fr); }
    .rail { grid-column: 1 / -1; display: grid; grid-template-columns: repeat(auto-fit, minmax(300px, 1fr)); align-items: start; }
    .config { grid-template-columns: repeat(4, minmax(0, 1fr)); }
    .config button { min-height: 60px; padding: 8px 12px; --cut: 12px; }
    /* Sept plaques sur quatre colonnes : la dernière ferme la rangée. */
    .config button:last-child { grid-column: span 2; }
  }
  @media (max-width: 860px) {
    /* Sur un téléphone, ce qu'on regarde d'abord : le compte-tours, puis la voiture, puis les réglages. */
    .page { display: flex; flex-direction: column; gap: 8px; padding-bottom: calc(var(--dock-h, 0px) + 16px); }
    .bar, .bar-row, main, .center, .cockpit { display: contents; }
    .heat-bar { order: -1; position: sticky; top: 0; z-index: 10; margin: 0 -12px; }
    .top { order: 0; margin: 6px 0 0; }
    h1 { font-size: 2.25rem; }
    .motion-note, .failure { order: 0; }
    .dial { order: 1; --tach-max: 300px; }
    .live { order: 1; }
    .flags { order: 1; }
    .stage { order: 2; }
    main > :global(.readings-page) { order: 2; }
    .config { order: 3; flex: none; grid-template-columns: repeat(2, minmax(0, 1fr)); }
    .config button { min-height: 68px; }
    .name { font-size: 1.5rem; }
    .value { font-size: 0.8125rem; }
    .modes { order: 4; padding: 0; }
    .rail { order: 5; }
    .views { order: 6; }
    footer { order: 9; margin: 0; }
    /* Le démarrage et les pédales se collent au bas de l'écran : toujours sous le pouce. */
    .dock { position: fixed; left: 0; right: 0; bottom: 0; z-index: 30; flex-direction: row; flex-wrap: wrap; padding: 8px 8px calc(8px + env(safe-area-inset-bottom)); background: var(--surface); box-shadow: 0 -12px 28px rgb(0 0 0 / 0.55); --pedal-h: 72px; }
    .dock-actions { flex: 0 0 96px; flex-direction: column; }
    .dock-actions > * { flex: 1 1 auto; font-size: 1.125rem; }
    .pedals { flex: 1 1 200px; }
    .dock.manual .pedals { flex-basis: 100%; }
    .launch { flex: 1 1 100%; --pedal-h: 48px; }
    .shifter { flex: 1 1 200px; }
    .shifter button { min-height: 44px; padding: 0 4px; font-size: var(--type-small); }
    .tabs button { flex: 1 1 auto; min-height: 44px; }
  }
</style>
