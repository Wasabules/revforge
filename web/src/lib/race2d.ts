/**
 * En coupe 2D, les pièces d'une moto ou d'une monoplace que place `raceLayout.ts`. `Engine2D` garde les cylindres, l'attelage et
 * la distribution au-dessus d'eux ; il appelle ceci derrière, puis devant. On dessine en millimètres, y vers le haut, dans le
 * repère du moteur. Les formes sont calculées une fois : dessiner une image n'alloue rien.
 */
import type { Theme } from './canvas';
import { DEG, type EngineLayout, type EnginePose } from './engineLayout';
import type { GasPainter } from './fluidRender';
import { inputDrop, turboShelf } from './raceLabels';
import { SCROLL_SECTION, SCROLL_TURN, type P2R, type P3R, type RaceGear, type RaceGeometry, type Scroll } from './raceLayout';

const TAU = Math.PI * 2;
const NO_DASH: number[] = [];
const DASH: number[] = [4, 4];
/** Les brins d'une chaîne : un rouleau tous les 15,875 mm. */
const CHAIN: number[] = [9, 6.875];
const OIL = '#8a5a14';

function poly(points: readonly P2R[]): Path2D {
  const path = new Path2D();
  points.forEach((p, k) => (k === 0 ? path.moveTo(p[0], p[1]) : path.lineTo(p[0], p[1])));
  path.closePath();
  return path;
}

/** Le trait d'un tube vu de face : le chemin, aplati sur la coupe. */
function flat(path: readonly P3R[]): Path2D {
  const out = new Path2D();
  path.forEach((p, k) => (k === 0 ? out.moveTo(p[0], p[1]) : out.lineTo(p[0], p[1])));
  return out;
}

/** Une roue dentée vue de face, axe à l'origine, une dent vers +x, avec son alésage et ses perçages. */
function wheel(teeth: number, radius: number, bore: number): Path2D {
  const path = new Path2D();
  const module = (radius * 2) / teeth;
  const root = radius - module * 1.05;
  const tip = radius + module * 0.9;
  const step = TAU / teeth;
  for (let k = 0; k < teeth; k++) {
    const a = k * step;
    for (const [da, r] of [[-0.3, root], [-0.14, tip], [0.14, tip], [0.3, root]] as const) {
      const x = Math.cos(a + da * step) * r;
      const y = Math.sin(a + da * step) * r;
      if (k === 0 && da === -0.3) path.moveTo(x, y);
      else path.lineTo(x, y);
    }
  }
  path.closePath();
  path.moveTo(bore, 0);
  path.arc(0, 0, bore, 0, TAU, true);
  if (radius > 26) {
    const mid = (root * 0.88 + bore) / 2;
    const hole = Math.min((root * 0.88 - bore) * 0.34, mid * 0.36);
    if (hole > 3) {
      for (let k = 0; k < 6; k++) {
        const a = ((k + 0.5) / 6) * TAU;
        path.moveTo(Math.cos(a) * mid + hole, Math.sin(a) * mid);
        path.arc(Math.cos(a) * mid, Math.sin(a) * mid, hole, 0, TAU, true);
      }
    }
  }
  return path;
}

/** Une volute vue de face : sa section grandit jusqu'à sa sortie. */
function scrollPath(x: number, y: number, radius: number, scroll: Scroll): Path2D {
  const path = new Path2D();
  const width = radius * SCROLL_SECTION;
  const steps = 40;
  for (let k = 0; k <= steps; k++) {
    const u = k / steps;
    const a = scroll.angle - scroll.sign * (1 - u) * SCROLL_TURN;
    const r = radius - width + width * (0.32 + 0.68 * u) * 1.9;
    if (k === 0) path.moveTo(x + Math.cos(a) * r, y + Math.sin(a) * r);
    else path.lineTo(x + Math.cos(a) * r, y + Math.sin(a) * r);
  }
  for (let k = steps; k >= 0; k--) {
    const a = scroll.angle - scroll.sign * (1 - k / steps) * SCROLL_TURN;
    path.lineTo(x + Math.cos(a) * (radius - width * 1.1), y + Math.sin(a) * (radius - width * 1.1));
  }
  path.closePath();
  return path;
}

interface FlatGear {
  gear: RaceGear;
  path: Path2D;
  /** Entraînée par le vilebrequin, ou par le démarreur seulement. */
  starter: boolean;
}

export class Race2D {
  readonly race: RaceGeometry;
  private readonly layout: EngineLayout;
  private readonly cases: Path2D[];
  private readonly block: Path2D;
  private readonly sump: Path2D;
  private readonly oil: Path2D;
  private readonly gears: FlatGear[] = [];
  /** La distribution par pignons, tracée par-dessus les cylindres, en filigrane. */
  private readonly timing: FlatGear[] = [];
  private readonly boxIn: Path2D | null = null;
  private readonly boxOut: Path2D | null = null;
  private readonly sprocket: Path2D | null = null;
  private readonly basket: Path2D;
  private readonly hub: Path2D;
  /** Le premier cornet de chaque rangée, en coupe : ses deux parois. */
  private readonly horns: { wall: Path2D; air: Path2D; radius: number; x: number; y: number; angle: number }[] = [];
  private readonly runners: Path2D | null = null;
  private readonly airbox: Path2D | null;
  private readonly pipes: { path: Path2D; cylinder: number; width: number }[] = [];
  private readonly collectors: { path: Path2D; width: number; x: number; y: number; cylinder: number; bundle: { x: number; y: number; radius: number; cylinder: number }[] }[] = [];
  private readonly turbos: { scroll: Path2D; delivery: Path2D | null; tail: Path2D }[] = [];
  private readonly chargerPaths: { scroll: Path2D; delivery: Path2D; inlet: Path2D } | null = null;
  private readonly coolerOut: Path2D | null = null;

  constructor(layout: EngineLayout) {
    this.layout = layout;
    const race = layout.race!;
    this.race = race;
    this.cases = race.cases.map((item) => poly(item.outline));
    this.block = poly(race.block.outline);
    this.sump = poly(race.sump.outline);
    this.oil = poly(race.sump.oil);
    const add = (list: FlatGear[], gear: RaceGear, bore: number, starter = false) => list.push({ gear, path: wheel(gear.teeth, gear.radius, bore), starter });
    race.starter?.gears.forEach((gear, k) => add(this.gears, gear, k === 0 ? layout.mainRadius * 0.8 : 3.5, true));
    race.primary?.forEach((gear, k) => add(this.gears, gear, k === 0 ? layout.mainRadius * 0.6 : race.clutchSize.inner * 0.28));
    for (const train of race.timing) train.forEach((gear) => add(this.timing, gear, gear.radius * 0.3));
    race.charger?.drive.forEach((gear) => add(this.timing, gear, Math.min(gear.radius * 0.35, 7)));
    if (race.gearbox) {
      // La paire de la première, qui se voit le mieux : le petit pignon sur le primaire, la grande roue sur le secondaire.
      const first = race.gearbox.pairs.reduce((best, pair) => (pair.outRadius > best.outRadius ? pair : best));
      this.boxIn = wheel(first.inTeeth, first.inRadius, race.gearbox.centre * 0.12);
      this.boxOut = wheel(first.outTeeth, first.outRadius, race.gearbox.centre * 0.18);
      this.sprocket = wheel(race.gearbox.sprocket.teeth, race.gearbox.sprocket.radius, race.gearbox.centre * 0.16);
    }

    // La cloche et ses créneaux ; la noix et ses cannelures.
    const outer = race.clutch.radius;
    const basket = new Path2D();
    const fingers = race.family === 'motorcycle' ? 12 : 9;
    for (let k = 0; k < fingers; k++) {
      const a = (k / fingers) * TAU;
      const half = (TAU / fingers) * 0.31;
      basket.moveTo(Math.cos(a - half) * outer, Math.sin(a - half) * outer);
      basket.arc(0, 0, outer, a - half, a + half);
      basket.arc(0, 0, outer - 4.5, a + half, a - half, true);
      basket.closePath();
    }
    this.basket = basket;
    const hub = new Path2D();
    const inner = race.clutchSize.inner / 2 - 2;
    for (let k = 0; k < 36; k++) {
      const a = (k / 36) * TAU;
      const r = k % 2 ? inner : inner - 3;
      if (k === 0) hub.moveTo(Math.cos(a) * r, Math.sin(a) * r);
      else hub.lineTo(Math.cos(a) * r, Math.sin(a) * r);
    }
    hub.closePath();
    this.hub = hub;

    // Les cornets : un par rangée, celui du cylindre coupé.
    const shown = race.trumpets.filter((item) => item.cylinder < 0 || layout.byBank.some((bank) => bank[0].index === item.cylinder));
    for (const item of shown) {
      const angle = Math.atan2(item.dir[1], item.dir[0]);
      const top = Math.hypot(item.mouth[0] - item.throttle[0], item.mouth[1] - item.throttle[1]);
      const r = item.radius;
      const wall = new Path2D();
      const air = new Path2D();
      const low = -layout.bore * 0.13;
      const at = (along: number, across: number): P2R => [item.throttle[0] + item.dir[0] * along - item.dir[1] * across, item.throttle[1] + item.dir[1] * along + item.dir[0] * across];
      const first = item.path[0];
      const knee = item.path[item.path.length - 3];
      for (const side of [-1, 1]) {
        const outer: P2R[] = [];
        const innerSide: P2R[] = [];
        for (let k = 0; k <= 8; k++) {
          const u = k / 8;
          const along = low + (top - low) * u;
          const flare = Math.max(u - 0.5, 0) / 0.5;
          const radius = r * (1 + 0.42 * flare ** 2.6);
          innerSide.push(at(along, side * radius));
          outer.push(at(along, side * (radius + r * 0.12)));
        }
        wall.addPath(poly([...innerSide, ...outer.reverse()]));
      }
      const [ax, ay] = at(low, 0);
      const [bx, by] = at(top, 0);
      air.moveTo(first[0], first[1]);
      air.quadraticCurveTo(knee[0], knee[1], ax, ay);
      air.lineTo(bx, by);
      this.horns.push({ wall, air, radius: r, x: item.throttle[0], y: item.throttle[1], angle });
    }
    if (race.runners.length > 0) {
      const all = new Path2D();
      race.runners.forEach((item) => all.addPath(flat(item.path)));
      this.runners = all;
    }
    this.airbox = race.airbox ? poly(race.airbox.outline) : null;

    for (const header of race.headers) {
      // Du plus loin au plus près : le tube du cylindre coupé passe devant.
      for (let k = header.primaries.length - 1; k >= 0; k--) this.pipes.push({ path: flat(header.primaries[k]), cylinder: header.cylinders[k], width: header.radius * 2 });
      const start = header.collector[0];
      const longways = Math.hypot(header.collector[header.collector.length - 1][0] - start[0], header.collector[header.collector.length - 1][1] - start[1]) > 60;
      // Les tubes qui s'y rejoignent, à l'endroit où ils arrivent, rangés sans se couvrir.
      const count = header.primaries.length;
      const wide = header.collectorRadii[0];
      const r = count > 1 ? Math.min(header.radius, (wide * Math.sin(Math.PI / count)) / (1 + Math.sin(Math.PI / count))) * 0.96 : header.radius;
      const bundle = header.cylinders.map((cylinder, k) => {
        const a = Math.PI / 2 + (k / count) * TAU;
        const at = count > 1 ? wide - r - 1 : 0;
        return { x: start[0] + Math.cos(a) * at, y: start[1] + Math.sin(a) * at, radius: r, cylinder };
      });
      this.collectors.push({ path: flat(longways ? header.collector : [start, start]), width: header.collectorRadii[longways ? header.collectorRadii.length - 1 : 0] * 2, x: start[0], y: start[1], cylinder: header.cylinders[0], bundle });
    }
    for (const turbo of race.turbos) this.turbos.push({ scroll: scrollPath(turbo.x, turbo.y, turbo.compressorHousing, turbo.scroll), delivery: turbo.delivery.length > 0 ? flat(turbo.delivery) : null, tail: flat(turbo.outlet) });
    if (race.charger) this.chargerPaths = { scroll: scrollPath(race.charger.x, race.charger.y, race.charger.housing, race.charger.scroll), delivery: flat(race.charger.delivery), inlet: flat(race.charger.inlet) };
    if (race.cooler) this.coolerOut = flat(race.cooler.out);
  }

  /** L'angle d'une roue, de la même horloge que le vilebrequin. */
  private angleOf(item: FlatGear, pose: EnginePose): number {
    if (item.starter) return item.gear.phase - (pose.starter > 0.5 ? pose.chainTurns * TAU * item.gear.ratio : 0);
    return item.gear.phase - ((pose.chainTurns * item.gear.ratio) % 1) * TAU;
  }

  private drawGear(ctx: CanvasRenderingContext2D, path: Path2D, x: number, y: number, angle: number): void {
    ctx.save();
    ctx.translate(x, y);
    ctx.rotate(angle);
    ctx.fill(path, 'evenodd');
    ctx.stroke(path);
    ctx.restore();
  }

  /** Un tube, en deux traits : son bord, puis ce qu'il contient. */
  private tube(ctx: CanvasRenderingContext2D, path: Path2D, width: number, edge: string, fill: string, px: number): void {
    ctx.lineJoin = 'round';
    ctx.strokeStyle = edge;
    ctx.lineWidth = width;
    ctx.stroke(path);
    ctx.strokeStyle = fill;
    ctx.lineWidth = Math.max(width - 3 * px, width * 0.7);
    ctx.stroke(path);
    ctx.lineJoin = 'miter';
  }

  // ── La coupe de face ──

  /** Derrière les cylindres : carters, boîte, embrayage, démarreur, huile, bloc. */
  frontBehind(ctx: CanvasRenderingContext2D, pose: EnginePose, theme: Theme, px: number): void {
    const { race } = this;
    ctx.strokeStyle = theme.lineStrong;
    // Les deux brins de la chaîne, derrière la boîte, et son pignon.
    if (race.gearbox && this.sprocket) {
      const { output, sprocket } = race.gearbox;
      const lean = race.leanDeg * DEG;
      const bx = -Math.cos(lean);
      const by = -Math.sin(lean);
      const long = sprocket.radius * 2.2;
      ctx.lineWidth = 7;
      ctx.strokeStyle = theme.dim;
      ctx.setLineDash(CHAIN);
      const primary = race.primary ? race.primary[1].ratio : 1;
      const travel = (pose.boxOutput * -primary * sprocket.radius) % (CHAIN[0] + CHAIN[1]);
      for (let side = -1; side <= 1; side += 2) {
        const x = output[0] - Math.sin(lean) * side * sprocket.radius;
        const y = output[1] + Math.cos(lean) * side * sprocket.radius;
        ctx.lineDashOffset = side * travel;
        ctx.beginPath();
        ctx.moveTo(x, y);
        ctx.lineTo(x + bx * long, y + by * long);
        ctx.stroke();
      }
      ctx.setLineDash(NO_DASH);
      ctx.lineDashOffset = 0;
    }
    ctx.lineWidth = 1.5 * px;
    for (let k = 0; k < this.cases.length; k++) {
      ctx.fillStyle = theme.surface;
      ctx.globalAlpha = 0.85;
      ctx.fill(this.cases[k]);
      ctx.globalAlpha = 1;
      ctx.strokeStyle = theme.lineStrong;
      ctx.stroke(this.cases[k]);
    }
    ctx.fillStyle = theme.bg;
    ctx.fill(this.sump);
    ctx.fillStyle = OIL;
    ctx.globalAlpha = 0.6;
    ctx.fill(this.oil);
    ctx.globalAlpha = 1;
    ctx.stroke(this.sump);
    ctx.lineWidth = px;
    if (race.gearbox && this.boxIn && this.boxOut && this.sprocket) {
      const { input, output } = race.gearbox;
      const primary = race.primary ? race.primary[1].ratio : 1;
      // Le secondaire : le pignon de chaîne derrière, la roue de première devant.
      ctx.fillStyle = theme.dim;
      ctx.strokeStyle = theme.text;
      this.drawGear(ctx, this.boxOut, output[0], output[1], pose.boxOutput * primary);
      ctx.fillStyle = theme.metal;
      this.drawGear(ctx, this.sprocket, output[0], output[1], pose.boxOutput * primary);
      this.drawGear(ctx, this.boxIn, input[0], input[1], -pose.boxInput * primary);
    }
    ctx.fillStyle = theme.metal;
    ctx.strokeStyle = theme.text;
    for (let k = 0; k < this.gears.length; k++) {
      const item = this.gears[k];
      ctx.fillStyle = item.starter ? theme.raised : theme.metal;
      this.drawGear(ctx, item.path, item.gear.x, item.gear.y, this.angleOf(item, pose));
    }
    if (race.starter) {
      ctx.fillStyle = theme.raised;
      ctx.strokeStyle = pose.starter > 0.5 ? theme.accent : theme.text;
      ctx.lineWidth = 1.4 * px;
      ctx.beginPath();
      ctx.arc(race.starter.x, race.starter.y, race.starter.radius, 0, TAU);
      ctx.fill();
      ctx.stroke();
      ctx.beginPath();
      ctx.arc(race.starter.x, race.starter.y, 5, 0, TAU);
      ctx.stroke();
    }
    // L'embrayage, devant la boîte : la cloche avec le vilebrequin, la noix avec la boîte.
    const { clutch } = race;
    const ratio = race.primary ? race.primary[1].ratio : 1;
    if (race.family === 'motorcycle') {
      ctx.save();
      ctx.translate(clutch.x, clutch.y);
      ctx.save();
      ctx.rotate(-((pose.chainTurns * ratio) % 1) * TAU);
      ctx.fillStyle = theme.raised;
      ctx.strokeStyle = theme.text;
      ctx.lineWidth = px;
      ctx.beginPath();
      ctx.arc(0, 0, clutch.radius - 5, 0, TAU);
      ctx.fill();
      ctx.fill(this.basket);
      ctx.stroke(this.basket);
      ctx.restore();
      ctx.rotate(-pose.boxInput * ratio);
      ctx.fillStyle = theme.metal;
      ctx.fill(this.hub);
      ctx.stroke(this.hub);
      ctx.fillStyle = theme.raised;
      const at = race.clutchSize.inner * 0.32;
      for (let k = 0; k < race.clutchSize.springs; k++) {
        const a = (k / race.clutchSize.springs) * TAU;
        ctx.beginPath();
        ctx.arc(Math.cos(a) * at, Math.sin(a) * at, race.clutchSize.inner * 0.095, 0, TAU);
        ctx.fill();
        ctx.stroke();
        ctx.beginPath();
        ctx.arc(Math.cos(a) * at, Math.sin(a) * at, 3.4, 0, TAU);
        ctx.stroke();
      }
      ctx.restore();
    }
    for (let k = 0; k < race.pumps.length; k++) {
      const pump = race.pumps[k];
      ctx.fillStyle = theme.raised;
      ctx.strokeStyle = theme.text;
      ctx.lineWidth = px;
      ctx.beginPath();
      ctx.arc(pump.x, pump.y, pump.radius, 0, TAU);
      ctx.fill();
      ctx.stroke();
      // Ses deux engrenages, dans l'axe du bloc.
      for (let side = -1; side <= 1; side += 2) {
        ctx.beginPath();
        ctx.arc(pump.x + side * pump.radius * 0.36, pump.y, pump.radius * 0.4, 0, TAU);
        ctx.stroke();
      }
    }
    ctx.fillStyle = theme.surface;
    ctx.globalAlpha = 0.85;
    ctx.fill(this.block);
    ctx.globalAlpha = 1;
    ctx.strokeStyle = theme.lineStrong;
    ctx.lineWidth = 1.5 * px;
    ctx.stroke(this.block);
    // La paroi du carter, autour des contrepoids.
    ctx.fillStyle = theme.bg;
    ctx.beginPath();
    ctx.arc(0, 0, Math.max(this.layout.crank + this.layout.pinRadius, this.layout.weightRadius) + this.layout.bore * 0.06, 0, TAU);
    ctx.fill();
    ctx.stroke();
    // Les tubes des autres cylindres, derrière la coupe.
    this.drawPipes(ctx, pose, theme, px, null);
  }

  private drawPipes(ctx: CanvasRenderingContext2D, pose: EnginePose, theme: Theme, px: number, painter: GasPainter | null): void {
    for (let k = 0; k < this.pipes.length; k++) {
      const pipe = this.pipes[k];
      const cut = this.isCut(pipe.cylinder);
      if (cut !== (painter !== null)) continue;
      const fill = painter && pose.gasLive ? painter.gasStyle(theme, pose.gasT[pipe.cylinder], pose.gasBurnt[pipe.cylinder]) : theme.metal;
      if (!cut) ctx.globalAlpha = 0.55;
      this.tube(ctx, pipe.path, pipe.width, theme.lineStrong, fill, px);
      ctx.globalAlpha = 1;
    }
  }

  private isCut(cylinder: number): boolean {
    for (let bank = 0; bank < this.layout.banks; bank++) if (this.layout.byBank[bank][0].index === cylinder) return true;
    return false;
  }

  /** Devant les cylindres : l'admission et sa boîte, l'échappement du cylindre coupé, la suralimentation, la cascade de pignons. */
  frontAhead(ctx: CanvasRenderingContext2D, pose: EnginePose, painter: GasPainter, theme: Theme, px: number): void {
    const { race, layout } = this;
    const { bore } = layout;
    if (this.airbox && race.airbox) {
      ctx.fillStyle = race.airbox.pressurised ? theme.cool : theme.surface;
      ctx.globalAlpha = race.airbox.pressurised ? 0.16 : 0.45;
      ctx.fill(this.airbox);
      ctx.globalAlpha = 1;
      ctx.strokeStyle = theme.lineStrong;
      ctx.lineWidth = 1.4 * px;
      ctx.stroke(this.airbox);
    }
    if (this.runners) this.tube(ctx, this.runners, race.runners[0].radius * 2, theme.lineStrong, theme.cool, px);
    const angle = 0.14 + pose.throttle * 1.32;
    for (let k = 0; k < this.horns.length; k++) {
      const horn = this.horns[k];
      ctx.strokeStyle = theme.cool;
      ctx.globalAlpha = 0.55;
      ctx.lineWidth = horn.radius * 1.7;
      ctx.stroke(horn.air);
      ctx.globalAlpha = 1;
      ctx.fillStyle = theme.metal;
      ctx.strokeStyle = theme.text;
      ctx.lineWidth = px;
      ctx.fill(horn.wall);
      ctx.stroke(horn.wall);
      // Le papillon, fermé en travers, grand ouvert dans l'axe.
      ctx.save();
      ctx.translate(horn.x, horn.y);
      ctx.rotate(horn.angle + Math.PI / 2 - angle);
      ctx.strokeStyle = theme.text;
      ctx.lineWidth = 2 * px;
      ctx.beginPath();
      ctx.moveTo(-horn.radius * 0.96, 0);
      ctx.lineTo(horn.radius * 0.96, 0);
      ctx.stroke();
      ctx.fillStyle = theme.text;
      ctx.beginPath();
      ctx.arc(0, 0, 3, 0, TAU);
      ctx.fill();
      ctx.restore();
    }

    // La cascade de pignons, devant le bloc : en filigrane, pour laisser voir les cylindres.
    ctx.lineWidth = px;
    ctx.strokeStyle = theme.text;
    ctx.fillStyle = theme.dim;
    for (let k = 0; k < this.timing.length; k++) {
      const item = this.timing[k];
      ctx.save();
      ctx.translate(item.gear.x, item.gear.y);
      ctx.rotate(this.angleOf(item, pose));
      ctx.globalAlpha = 0.12;
      ctx.fill(item.path, 'evenodd');
      ctx.globalAlpha = 0.5;
      ctx.stroke(item.path);
      ctx.restore();
    }
    ctx.globalAlpha = 1;

    this.drawPipes(ctx, pose, theme, px, painter);
    for (let k = 0; k < this.collectors.length; k++) {
      const item = this.collectors[k];
      const fill = pose.gasLive ? painter.gasStyle(theme, pose.gasT[item.cylinder], pose.gasBurnt[item.cylinder]) : theme.metal;
      if (race.family === 'motorcycle' && race.turbos.length === 0) {
        ctx.globalAlpha = 0.92;
        this.tube(ctx, item.path, item.width, theme.lineStrong, fill, px);
        ctx.globalAlpha = 1;
      } else {
        // Vu de face, le collecteur part vers l'arrière : son entrée seule se voit.
        ctx.fillStyle = theme.raised;
        ctx.strokeStyle = theme.text;
        ctx.lineWidth = 1.2 * px;
        ctx.beginPath();
        ctx.arc(item.x, item.y, item.width / 2, 0, TAU);
        ctx.fill();
        ctx.stroke();
        // Le faisceau : un tube par cylindre, chacun à la couleur du gaz qu'il porte.
        for (let i = 0; i < item.bundle.length; i++) {
          const tube = item.bundle[i];
          ctx.fillStyle = pose.gasLive ? painter.gasStyle(theme, pose.gasT[tube.cylinder], pose.gasBurnt[tube.cylinder]) : theme.metal;
          ctx.beginPath();
          ctx.arc(tube.x, tube.y, tube.radius, 0, TAU);
          ctx.fill();
          ctx.stroke();
        }
      }
    }

    for (let k = 0; k < this.turbos.length; k++) {
      const turbo = race.turbos[k];
      const paths = this.turbos[k];
      const spin = turbo.shaft === 1 ? pose.turbine2Angle : pose.turbineAngle;
      if (paths.delivery) this.tube(ctx, paths.delivery, turbo.compressorHousing * SCROLL_SECTION * 1.8, theme.lineStrong, theme.accent, px);
      // La turbine, derrière ; la volute du compresseur et sa roue, devant.
      ctx.fillStyle = theme.raised;
      ctx.strokeStyle = theme.text;
      ctx.lineWidth = 1.2 * px;
      ctx.beginPath();
      ctx.arc(turbo.x, turbo.y, turbo.turbineHousing, 0, TAU);
      ctx.stroke();
      ctx.fill(paths.scroll);
      ctx.stroke(paths.scroll);
      this.impeller(ctx, turbo.x, turbo.y, turbo.compressorWheel, 10, spin, theme, px);
    }
    if (race.cooler && this.coolerOut) {
      const c = race.cooler;
      // Devant une rangée de cylindres : translucide, pour la laisser voir.
      ctx.globalAlpha = 0.5;
      this.tube(ctx, this.coolerOut, bore * 0.42, theme.lineStrong, theme.cool, px);
      ctx.fillStyle = theme.raised;
      ctx.strokeStyle = theme.text;
      ctx.lineWidth = 1.2 * px;
      ctx.beginPath();
      ctx.rect(c.x - c.hx, c.y - c.hy, 2 * c.hx, 2 * c.hy);
      ctx.fill();
      ctx.globalAlpha = 1;
      ctx.stroke();
      ctx.strokeStyle = theme.lineStrong;
      ctx.lineWidth = px;
      ctx.beginPath();
      for (let k = 1; k < 12; k++) {
        ctx.moveTo(c.x - c.hx * 0.9, c.y - c.hy + (k * c.hy) / 6);
        ctx.lineTo(c.x + c.hx * 0.9, c.y - c.hy + (k * c.hy) / 6);
      }
      ctx.stroke();
    }
    if (race.charger && this.chargerPaths) {
      const c = race.charger;
      this.tube(ctx, this.chargerPaths.delivery, c.volumetric ? bore * 0.45 : c.housing * SCROLL_SECTION * 1.8, theme.lineStrong, theme.accent, px);
      ctx.fillStyle = theme.raised;
      ctx.strokeStyle = theme.text;
      ctx.lineWidth = 1.2 * px;
      if (c.volumetric) {
        ctx.beginPath();
        ctx.rect(c.x - c.housing, c.y - c.housing * 0.7, 2 * c.housing, 1.4 * c.housing);
        ctx.fill();
        ctx.stroke();
        for (let side = -1; side <= 1; side += 2) this.impeller(ctx, c.x + side * c.housing * 0.45, c.y, c.housing * 0.5, 3, -side * pose.chargerAngle, theme, px);
      } else {
        ctx.fill(this.chargerPaths.scroll);
        ctx.stroke(this.chargerPaths.scroll);
        this.impeller(ctx, c.x, c.y, c.wheel, 12, pose.chargerAngle, theme, px);
      }
    }
  }

  private impeller(ctx: CanvasRenderingContext2D, x: number, y: number, radius: number, blades: number, angle: number, theme: Theme, px: number): void {
    ctx.save();
    ctx.translate(x, y);
    ctx.fillStyle = theme.bg;
    ctx.beginPath();
    ctx.arc(0, 0, radius * 1.05, 0, TAU);
    ctx.fill();
    ctx.rotate(angle);
    ctx.strokeStyle = theme.text;
    ctx.lineWidth = 1.6 * px;
    ctx.beginPath();
    for (let k = 0; k < blades; k++) {
      const a = (k / blades) * TAU;
      ctx.moveTo(Math.cos(a) * radius * 0.2, Math.sin(a) * radius * 0.2);
      ctx.quadraticCurveTo(Math.cos(a) * radius * 0.65, Math.sin(a) * radius * 0.65, Math.cos(a - 0.42) * radius, Math.sin(a - 0.42) * radius);
    }
    ctx.stroke();
    ctx.fillStyle = theme.metal;
    ctx.beginPath();
    ctx.arc(0, 0, radius * 0.22, 0, TAU);
    ctx.fill();
    ctx.restore();
  }

  // ── La coupe le long du vilebrequin ──

  /** Ce que montre la coupe de côté, en hauteur, sous et sur l'axe du vilebrequin (mm). */
  sideBounds(): { zMin: number; zMax: number; top: number; bottom: number } {
    const { race, layout } = this;
    const { bore, valve } = layout;
    const up = valve.coverTop + bore * (layout.twoStroke ? 1.0 : 0.34);
    let top = up;
    let bottom = -race.crankHeight - 6;
    if (race.gearbox) {
      // Coupe développée : le primaire puis le secondaire sous le vilebrequin, à leur vrai entraxe.
      const biggest = Math.max(race.gearbox.sprocket.radius, ...race.gearbox.pairs.map((pair) => pair.outRadius));
      bottom = -(inputDrop(race) + race.gearbox.centre + biggest + 14);
    } else if (layout.flat) {
      bottom = -up;
    }
    if (race.family === 'formula' && race.turbos.length > 0) top = turboShelf(race, layout) + Math.max(race.turbos[0].turbineHousing, race.turbos[0].compressorHousing) + 8;
    return { zMin: race.side.zMin, zMax: race.side.zMax, top, bottom };
  }

  /** La tranche d'une roue : son rectangle, et ses dents qui défilent. `angle` : le sien, dans le sens du dessin. */
  private edge(ctx: CanvasRenderingContext2D, z: number, width: number, y: number, radius: number, teeth: number, angle: number, theme: Theme, px: number, fill: string): void {
    ctx.fillStyle = fill;
    ctx.strokeStyle = theme.text;
    ctx.lineWidth = px;
    ctx.fillRect(z - width / 2, y - radius, width, 2 * radius);
    ctx.strokeRect(z - width / 2, y - radius, width, 2 * radius);
    // Une dent sur deux quand elles seraient trop serrées pour l'œil.
    const every = (TAU * radius) / teeth < 3.2 * px ? 2 : 1;
    const step = (TAU / teeth) * every;
    ctx.strokeStyle = theme.bg;
    ctx.beginPath();
    const start = ((angle % step) + step) % step;
    for (let a = -Math.PI / 2 + start; a < Math.PI / 2; a += step) {
      const v = y + Math.sin(a) * radius;
      ctx.moveTo(z - width / 2 + px, v);
      ctx.lineTo(z + width / 2 - px, v);
    }
    ctx.stroke();
  }

  private bar(ctx: CanvasRenderingContext2D, z0: number, z1: number, y: number, radius: number, theme: Theme, px: number, fill: string): void {
    ctx.fillStyle = fill;
    ctx.strokeStyle = theme.text;
    ctx.lineWidth = px;
    ctx.fillRect(Math.min(z0, z1), y - radius, Math.abs(z1 - z0), 2 * radius);
    ctx.strokeRect(Math.min(z0, z1), y - radius, Math.abs(z1 - z0), 2 * radius);
  }

  /** L'empilage de l'embrayage, en coupe : garnis et lisses alternés, le plateau, ses ressorts ou son diaphragme. `way` : vers où il s'empile. */
  private clutchSection(ctx: CanvasRenderingContext2D, from: number, way: number, y: number, theme: Theme, px: number): void {
    const size = this.race.clutchSize;
    const wet = this.race.family === 'motorcycle';
    const outer = this.race.clutch.radius;
    const rect = (a: number, b: number, r0: number, r1: number) => {
      const z0 = from + way * a;
      const z1 = from + way * b;
      ctx.fillRect(Math.min(z0, z1), y + r0, Math.abs(z1 - z0), r1 - r0);
      ctx.fillRect(Math.min(z0, z1), y - r1, Math.abs(z1 - z0), r1 - r0);
    };
    const stack = size.friction * size.frictionThick + size.plain * size.plainThick;
    const base = 5;
    ctx.fillStyle = theme.raised;
    rect(0, base, size.inner * 0.3, outer);
    rect(0, base + stack + 5, outer - 4, outer);
    ctx.fillStyle = theme.metal;
    rect(base, base + stack + 3, size.inner / 2 - 8, size.inner / 2 - 2);
    rect(base, base + 5, size.inner * 0.12, size.inner / 2 - 2);
    let at = base;
    for (let k = 0; k < size.friction; k++) {
      ctx.fillStyle = wet ? '#8a6b45' : theme.text;
      rect(at + 0.2, at + size.frictionThick - 0.2, size.inner / 2 + 1, size.outer / 2 + (wet ? 1 : 0));
      at += size.frictionThick;
      if (k < size.plain) {
        ctx.fillStyle = wet ? theme.metal : theme.dim;
        rect(at + 0.2, at + size.plainThick - 0.2, size.inner / 2 - 3, size.outer / 2 - 3);
        at += size.plainThick;
      }
    }
    // Le plateau, et ce qui le serre.
    ctx.fillStyle = theme.raised;
    rect(at + 0.6, at + 5.6, wet ? size.inner * 0.16 : outer * 0.55, size.outer / 2 - 2);
    ctx.strokeStyle = theme.text;
    ctx.lineWidth = 1.2 * px;
    ctx.beginPath();
    if (wet) {
      for (let side = -1; side <= 1; side += 2) {
        const c = y + side * size.inner * 0.32;
        const r = size.inner * 0.09;
        for (let k = 0; k <= 8; k++) {
          const z = from + way * (at + 6 + k * 1.7);
          if (k === 0) ctx.moveTo(z, c - r);
          else ctx.lineTo(z, c + (k % 2 ? r : -r));
        }
        ctx.moveTo(from + way * (at + 21), c - r * 1.2);
        ctx.lineTo(from + way * (at + 21), c + r * 1.2);
      }
    } else {
      for (let side = -1; side <= 1; side += 2) {
        ctx.moveTo(from + way * (at + 6), y + side * (outer - 8));
        ctx.lineTo(from + way * (at + 12), y + side * outer * 0.3);
      }
    }
    ctx.stroke();
    ctx.lineWidth = px;
    ctx.beginPath();
    ctx.rect(Math.min(from, from + way * (base + stack + 5)), y - outer, base + stack + 5, 2 * outer);
    ctx.stroke();
  }

  /** Sous les cylindres : les carters, coupés. */
  sideBehind(ctx: CanvasRenderingContext2D, theme: Theme, px: number, hatch: CanvasPattern | string): void {
    const { race, layout } = this;
    ctx.strokeStyle = theme.lineStrong;
    ctx.lineWidth = 1.5 * px;
    const wall = 6;
    const box = (z0: number, z1: number, y0: number, y1: number) => {
      ctx.fillStyle = hatch;
      ctx.fillRect(z0, y0, z1 - z0, y1 - y0);
      ctx.fillStyle = theme.bg;
      ctx.fillRect(z0 + wall, y0 + wall, z1 - z0 - 2 * wall, y1 - y0 - 2 * wall);
      ctx.strokeRect(z0, y0, z1 - z0, y1 - y0);
    };
    const reach = Math.max(layout.crank + layout.pinRadius, layout.weightRadius) + 12;
    if (race.gearbox && race.primary) {
      const drop = inputDrop(race);
      const bottom = this.sideBounds().bottom + 8;
      box(race.gearbox.zRear, race.primary[0].z + race.primary[0].width / 2 + 9, bottom, -reach * 0.5);
      box(race.primary[1].z - race.primary[1].width, race.clutch.z1 + 5, -(drop + race.primary[1].radius + 9), Math.min(-drop + race.primary[1].radius + 9, 0));
    }
    const floor = race.family === 'formula' && !layout.flat ? -race.crankHeight : -reach;
    if (race.alternator) box(race.alternator.z0 - 9, layout.rearZ + 4, -Math.max(race.alternator.radius, layout.ring.radius) - 9, Math.max(race.alternator.radius, layout.ring.radius) + 9);
    box(race.block.z0, race.block.z1, floor, layout.flat ? reach : Math.max(reach * 0.9, layout.deck - layout.stroke - layout.pistonTop - layout.pistonBottom));
    if (race.sump.dry && !layout.flat) {
      ctx.fillStyle = OIL;
      ctx.globalAlpha = 0.6;
      ctx.fillRect(race.block.z0 + wall, floor + wall, race.block.z1 - race.block.z0 - 2 * wall, 3);
      ctx.globalAlpha = 1;
    }
  }

  /** Aux deux bouts du vilebrequin : la distribution, l'embrayage et la boîte, l'alternateur ; le turbo au-dessus. */
  sideAhead(ctx: CanvasRenderingContext2D, pose: EnginePose, painter: GasPainter, theme: Theme, px: number): void {
    const { race, layout } = this;
    const { bore, valve } = layout;
    const turns = (pose.chainTurns % 1) * TAU;
    const ends = [layout.frontZ, ...layout.sprocket.z, race.primary ? race.primary[0].z : 0, race.charger ? race.charger.drive[0].z : 0];
    let nose = layout.frontZ;
    for (let k = 0; k < ends.length; k++) nose = Math.max(nose, ends[k]);
    const shaft = Math.min(bore * 0.15, layout.mainRadius * 0.72);
    this.bar(ctx, layout.frontZ, nose + 9, 0, shaft, theme, px, theme.metal);

    // La distribution : une cascade de pignons, ou une chaîne.
    if (race.timing.length > 0) {
      const banks = layout.flat ? 2 : 1;
      for (let bank = 0; bank < Math.min(banks, race.timing.length); bank++) {
        const train = race.timing[bank];
        const beta = (layout.banks === 1 ? 0 : bank === 0 ? -layout.halfDeg : layout.halfDeg) * DEG;
        const sign = layout.flat && bank === 1 ? -1 : 1;
        for (let k = 0; k < train.length; k++) {
          const gear = train[k];
          const v = sign * (gear.x * Math.sin(beta) + gear.y * Math.cos(beta));
          this.edge(ctx, gear.z, gear.width, v, gear.radius, gear.teeth, -turns * gear.ratio, theme, px, theme.metal);
        }
      }
    }

    if (race.gearbox && race.primary) {
      const { gearbox } = race;
      const [small, big] = race.primary;
      const yIn = -inputDrop(race);
      const yOut = yIn - gearbox.centre;
      const input = pose.boxInput * -big.ratio;
      const output = pose.boxOutput * -big.ratio;
      this.edge(ctx, small.z, small.width, 0, small.radius, small.teeth, -turns, theme, px, theme.metal);
      this.bar(ctx, gearbox.zRear, race.clutch.z1 - 6, yIn, gearbox.centre * 0.17, theme, px, theme.metal);
      this.edge(ctx, big.z, big.width, yIn, big.radius, big.teeth, -turns * big.ratio, theme, px, theme.dim);
      this.bar(ctx, gearbox.sprocket.z - 14, gearbox.zFront, yOut, gearbox.centre * 0.18, theme, px, theme.metal);
      for (let k = 0; k < gearbox.pairs.length; k++) {
        const pair = gearbox.pairs[k];
        this.edge(ctx, pair.z, pair.width, yIn, pair.inRadius, pair.inTeeth, input, theme, px, theme.metal);
        this.edge(ctx, pair.z, pair.width, yOut, pair.outRadius, pair.outTeeth, (-input * pair.inTeeth) / pair.outTeeth, theme, px, theme.raised);
      }
      // La tige de débrayage, au cœur du primaire.
      ctx.strokeStyle = theme.accent;
      ctx.lineWidth = 2.4 * px;
      ctx.beginPath();
      ctx.moveTo(gearbox.zRear, yIn);
      ctx.lineTo(race.clutch.z1 - 4, yIn);
      ctx.stroke();
      this.clutchSection(ctx, race.clutch.z0, 1, yIn, theme, px);
      // Le pignon de chaîne, hors du carter, et la chaîne sur lui.
      const { sprocket } = gearbox;
      this.edge(ctx, sprocket.z, 7, yOut, sprocket.radius, sprocket.teeth, output, theme, px, theme.metal);
      ctx.strokeStyle = theme.dim;
      ctx.lineWidth = 1.4 * px;
      for (let side = -1; side <= 1; side += 2) ctx.strokeRect(sprocket.z - 8.5, yOut + side * sprocket.radius - 4.5, 17, 9);
    } else {
      // L'embrayage d'une monoplace, en bout d'arbre, puis l'arbre qui part vers la boîte.
      this.bar(ctx, race.clutch.z1, layout.rearZ, 0, layout.mainRadius * 0.95, theme, px, theme.metal);
      this.bar(ctx, race.clutch.z1 + 1, race.clutch.z1 + 7, 0, race.clutch.radius * 0.96, theme, px, theme.metal);
      this.bar(ctx, race.clutch.z0 - 4, race.clutch.z1 - 6, 0, 9, theme, px, theme.metal);
      this.clutchSection(ctx, race.clutch.z1, -1, 0, theme, px);
    }

    if (race.alternator) {
      const { z0, z1, radius } = race.alternator;
      this.bar(ctx, z0 - 4, layout.rearZ, 0, layout.mainRadius * 0.6, theme, px, theme.metal);
      this.edge(ctx, layout.ring.z, layout.ring.width, 0, layout.ring.radius, layout.ring.teeth, -turns, theme, px, theme.dim);
      ctx.fillStyle = theme.metal;
      ctx.strokeStyle = theme.text;
      ctx.lineWidth = px;
      // La cloche du rotor : son fond, et sa jupe des deux côtés du stator.
      ctx.fillRect(z1 - (z1 - z0) * 0.28, -radius, (z1 - z0) * 0.28, 2 * radius);
      for (let side = -1; side <= 1; side += 2) {
        const y = side * radius;
        ctx.fillRect(z0, Math.min(y, y - side * 6), z1 - z0, 6);
        ctx.fillStyle = '#b87333';
        ctx.fillRect(z0 + 3, side > 0 ? radius * 0.48 : -radius * 0.82, (z1 - z0) * 0.62, radius * 0.34);
        ctx.fillStyle = theme.metal;
      }
      ctx.strokeRect(z0, -radius, z1 - z0, 2 * radius);
    }

    if (race.family === 'formula' && race.turbos.length > 0) {
      const turbo = race.turbos[0];
      const y = turboShelf(race, layout);
      const spin = pose.turbineAngle;
      // Le renvoi à sa vraie place : au creux du V.
      this.bar(ctx, turbo.turbineZ, turbo.compressorZ, y, 6, theme, px, theme.metal);
      const way = Math.sign(turbo.compressorZ - turbo.turbineZ);
      const house = (z: number, housing: number, wheel: number, dir: number, hot: boolean) => {
        ctx.fillStyle = hot && pose.gasLive ? painter.gasStyle(theme, 900, 1) : theme.raised;
        ctx.strokeStyle = theme.text;
        ctx.lineWidth = 1.2 * px;
        const r = housing * SCROLL_SECTION;
        for (let side = -1; side <= 1; side += 2) {
          ctx.beginPath();
          ctx.arc(z, y + side * (housing - r), side > 0 ? r : r * 0.62, 0, TAU);
          ctx.fill();
          ctx.stroke();
        }
        // La roue : ses pales, qui passent.
        ctx.fillStyle = theme.metal;
        ctx.beginPath();
        ctx.moveTo(z - dir * wheel * 0.42, y - wheel);
        ctx.lineTo(z - dir * wheel * 0.42, y + wheel);
        ctx.lineTo(z - dir * wheel * 0.1, y + wheel);
        ctx.lineTo(z + dir * wheel * 0.5, y + wheel * 0.62);
        ctx.lineTo(z + dir * wheel * 0.5, y - wheel * 0.62);
        ctx.lineTo(z - dir * wheel * 0.1, y - wheel);
        ctx.closePath();
        ctx.fill();
        ctx.stroke();
        ctx.beginPath();
        const start = ((spin % (TAU / 10)) + TAU / 10) % (TAU / 10);
        for (let a = -Math.PI / 2 + start; a < Math.PI / 2; a += TAU / 10) {
          ctx.moveTo(z - dir * wheel * 0.42, y + Math.sin(a) * wheel);
          ctx.lineTo(z + dir * wheel * 0.5, y + Math.sin(a) * wheel * 0.62);
        }
        ctx.stroke();
      };
      // Du collecteur au tube de sortie, puis l'entrée d'air devant.
      ctx.fillStyle = pose.gasLive ? painter.gasStyle(theme, 800, 1) : theme.metal;
      ctx.fillRect(race.side.zMin, y - turbo.outletRadius * 0.85, turbo.turbineZ - turbo.turbineWheel * 0.5 - race.side.zMin, turbo.outletRadius * 1.7);
      house(turbo.turbineZ, turbo.turbineHousing, turbo.turbineWheel, -way, true);
      house(turbo.compressorZ, turbo.compressorHousing, turbo.compressorWheel, way, false);
      if (turbo.motor) {
        const { z, radius, length } = turbo.motor;
        this.bar(ctx, z - length / 2, z + length / 2, y, radius, theme, px, theme.surface);
        ctx.fillStyle = '#b87333';
        ctx.fillRect(z - length * 0.44, y + radius * 0.55, length * 0.88, radius * 0.34);
        ctx.fillRect(z - length * 0.44, y - radius * 0.89, length * 0.88, radius * 0.34);
        this.bar(ctx, z - length * 0.41, z + length * 0.41, y, radius * 0.44, theme, px, theme.metal);
        // Les aimants du rotor qui passent.
        ctx.fillStyle = theme.dim;
        const c = Math.cos(spin * 2);
        ctx.fillRect(z - length * 0.36, y - radius * 0.4 * Math.abs(c), length * 0.72, radius * 0.8 * Math.abs(c));
      }
      ctx.strokeStyle = theme.line;
      ctx.setLineDash(DASH);
      ctx.lineWidth = px;
      ctx.beginPath();
      const middle = (turbo.turbineZ + turbo.compressorZ) / 2;
      ctx.moveTo(middle, y - (turbo.motor ? turbo.motor.radius : 7));
      ctx.lineTo(middle, valve.coverTop);
      ctx.stroke();
      ctx.setLineDash(NO_DASH);
    }
    if (race.charger) {
      const gear = race.charger.drive[0];
      this.edge(ctx, gear.z, gear.width, 0, gear.radius, gear.teeth, -turns, theme, px, theme.metal);
    }
  }
}
