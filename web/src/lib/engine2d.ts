/**
 * Le moteur en écorché 2D : une coupe de face (un rang, avec l'angle des rangées, la culasse, la manivelle) et une
 * coupe le long du vilebrequin (tous les cylindres d'une rangée, l'arbre, le volant, la distribution). Même `EngineLayout`,
 * même `EnginePose` que la 3D. On dessine en millimètres, y vers le haut. Les formes sont calculées une fois, à la
 * construction ; dessiner une image n'alloue rien.
 */
import { mix, type Theme } from './canvas';
import { collectorPosition, DEG, type Cylinder, type EngineLayout, type EnginePose, lifterTop, lobeNoseDeg, lobeRadius, plenumPosition, rockerPad, stackOf, rockerOutline, hasOpenStacks, valveSide, bankToFront, plugScale } from './engineLayout';
import { chargerUnit, lobedOutline, type ChargerUnit } from './superchargerLayout';
import { turboChain, type TurboChain, type TurboUnit } from './turboChain';
import { heatColors } from './heat';
import type { GasPainter } from './fluidRender';
import { Race2D } from './race2d';
import { spreadLabels } from './raceLabels';

type P2 = [number, number];

/** La pointe d'une bougie de préchauffage, du rouge sombre à l'orange vif : une table, pas une chaîne par image. */
const GLOW_STYLES: string[] = Array.from({ length: 17 }, (_, k) => {
  const g = k / 16;
  return `rgb(${Math.round(90 + 165 * g)}, ${Math.round(40 + 130 * g * g)}, ${Math.round(20 + 40 * g * g)})`;
});
const NO_DASH: number[] = [];
/** Ce que montre de haut, au moins, la coupe de face d'une moto ou d'une monoplace (mm) : ce que prend un moteur de voiture. */
const FRONT_SPAN_MM = 660;
const SIDE_SPAN_MM = 700;
const DASH: number[] = [3, 3];

function polyPath(points: readonly P2[]): Path2D {
  const path = new Path2D();
  points.forEach((p, k) => (k === 0 ? path.moveTo(p[0], p[1]) : path.lineTo(p[0], p[1])));
  path.closePath();
  return path;
}

/** Les textes à poser sur le dessin : déjà traduits par la vue. */
export interface Labels2D {
  front: string;
  side: string;
  parts: boolean;
  /** Ce que vaut la barre d'échelle : « 100 mm ». */
  scale: string;
  /** Les pièces d'une moto ou d'une monoplace, à leur place sur la coupe de face (repère de la machine, mm). */
  race?: readonly { text: string; x: number; y: number }[];
  /** Les mêmes, le long du vilebrequin : z, et la hauteur sur la coupe. */
  raceSide?: readonly { text: string; x: number; y: number }[];
  crank: string;
  flywheel: string;
  piston: string;
  rod: string;
  cam: string;
  valve: string;
  chain: string;
  ignition: string;
  ring: string;
  pan: string;
  head: string;
  block: string;
  /** Le culbuteur d'un simple arbre ou d'un moteur à culbuteurs. */
  rocker?: string;
  /** Les tiges et les poussoirs d'un moteur à culbuteurs. */
  pushrod?: string;
  lifter?: string;
  /** Le carburateur : absent sur une injection. */
  carburetor?: string;
  /** Les pièces du turbo : absentes sur un moteur qui n'en a pas. */
  compressor?: string;
  turbine?: string;
  shaft?: string;
  intercooler?: string;
  airbox?: string;
  maf?: string;
  chargeHot?: string;
  /** Ce que mesure le tube : toujours écrit, car la coupe de côté peut le replier. */
  turboPipeLength?: string;
  chargeCold?: string;
  blowoff?: string;
  wastegate?: string;
  /** La courroie du compresseur mécanique. */
  belt?: string;
  /** Les pièces d'un deux-temps : absentes sur un quatre-temps. */
  exhaustPort?: string;
  transferPort?: string;
  inletPort?: string;
  crankcase?: string;
  transferDuct?: string;
}

/** Le linguet : l'œil de son axe à l'origine, le bras vers −x, le patin sur la queue de la soupape. Même contour qu'en 3D. */
function fingerPath(bore: number, arm: number): Path2D {
  const path = new Path2D();
  path.moveTo(0, -bore * 0.075);
  path.arc(0, -bore * 0.02, bore * 0.055, -Math.PI / 2, Math.PI / 2);
  path.lineTo(-arm * 0.45, bore * 0.018);
  path.quadraticCurveTo(-arm * 0.8, bore * 0.06, -arm, bore * 0.05);
  path.lineTo(-arm * 1.2, 0);
  path.lineTo(-arm * 0.8, -bore * 0.012);
  path.lineTo(-arm * 0.45, -bore * 0.045);
  path.closePath();
  return path;
}

/** Le conduit d'une culasse étroite, du siège à sa sortie : l'admission plonge, l'échappement descend. Dessiné du côté +x. */
function slantedPort(layout: EngineLayout, exhaust: boolean): Path2D {
  const { valve, head, deck, bore } = layout;
  const radius = (exhaust ? valve.radiusEx : valve.radiusIn) * 0.72;
  const [x, y, dir] = exhaust ? [head.exX, deck + head.exY, head.exDir] : [head.inX, deck + head.inY, head.inDir];
  const seatX = !exhaust && valve.inline ? -valve.x : valve.x;
  const seatY = deck + valve.seatRise + radius * 0.2;
  const nx = -dir[1] * radius;
  const ny = dir[0] * radius;
  const path = new Path2D();
  const pull = bore * 0.24;
  path.moveTo(x + nx, y + ny);
  path.bezierCurveTo(x + nx - dir[0] * pull, y + ny - dir[1] * pull, seatX - radius, seatY + pull * 1.15, seatX - radius, seatY);
  path.lineTo(seatX + radius, seatY);
  path.bezierCurveTo(seatX + radius, seatY + pull * 0.5, x - nx - dir[0] * pull * 0.7, y - ny - dir[1] * pull * 0.7, x - nx, y - ny);
  path.closePath();
  return path;
}

export class Engine2D {
  /** Le chemin de l'air, sur un moteur qui a un turbo : `null` sinon, et rien à dessiner. */
  readonly chain: TurboChain | null = null;
  /** Le compresseur mécanique : `null` sur un moteur qui n'en a pas. */
  readonly charger: ChargerUnit | null = null;
  private readonly web: Path2D;
  private readonly webPoints: P2[];
  private readonly rod: Path2D;
  /** Ce qu'une moto ou une monoplace a en propre : `null` sur une voiture. */
  private readonly race: Race2D | null;
  private readonly placedLabels = new WeakMap<object, { scale: number; list: { text: string; x: number; y: number }[] }>();
  /** Le linguet d'une de leurs culasses, son axe à l'origine, son patin vers −x. */
  private readonly finger: Path2D | null;
  private readonly head: Path2D;
  private readonly block: Path2D;
  private readonly pan: Path2D;
  /** L'huile au fond du carter : un deux-temps n'en a pas, elle est mélangée à l'essence. */
  private readonly oil: Path2D | null;
  /** Le carter fermé d'un deux-temps, là où tourne le vilebrequin : il se remplit du mélange qu'il pompe. */
  private readonly caseCavity: Path2D | null = null;
  /** De quoi passer d'un repère de rangée à la vue de face sans rien allouer. */
  private readonly spot = [0, 0];
  /** Les bossages de came : admission et échappement de chaque cylindre. */
  private readonly lobesIn: Path2D[] = [];
  private readonly lobesEx: Path2D[] = [];
  private readonly portIn: Path2D;
  private readonly portEx: Path2D;
  private readonly cover: Path2D;
  private hatch: CanvasPattern | null = null;
  private hatchTheme: Theme | null = null;
  private readonly frontBounds: { xMin: number; xMax: number; yMin: number; yMax: number };
  private readonly chainDash: number[];
  private readonly rockerPath: Path2D | null;
  private readonly bankList: readonly number[];
  private readonly signList: readonly number[];
  /** Les cylindres coupés de face : le premier de chaque culasse, et sur un VR celui de chaque rangée, la plus loin d'abord. */
  private readonly sections: readonly Cylinder[];
  /** De quoi placer tige et poussoir sans allouer : unités de côté (voir `rockerPad`, `lifterTop`). */
  private readonly pad = [0, 0];
  private readonly lifted = [0, 0];

  constructor(private readonly layout: EngineLayout) {
    const { bore, crank, rod, pinRadius, mainRadius, deck, valve } = layout;
    this.chainDash = [bore * 0.11, bore * 0.05];
    const sections: Cylinder[] = [];
    for (let bank = 0; bank < layout.banks; bank++) {
      const front = layout.byBank[bank];
      if (layout.banks === 1 && layout.rowAngleDeg > 0 && front.length > 1) sections.push(front[1]);
      sections.push(front[0]);
    }
    this.sections = sections;
    this.bankList = layout.flat ? [0, 1] : [0];
    this.signList = layout.flat ? [1, -1] : [1];
    // Le flasque : même contour que la 3D.
    const headR = pinRadius + bore * 0.06;
    const waist = mainRadius * 0.92;
    const weightR = layout.weightRadius;
    const web: P2[] = [];
    for (let k = 0; k <= 10; k++) {
      const a = (k / 10) * Math.PI;
      web.push([Math.cos(a) * headR, crank + Math.sin(a) * headR]);
    }
    web.push([-waist, mainRadius * 0.12]);
    const spread = 68 * DEG;
    for (let k = 0; k <= 12; k++) {
      const a = -Math.PI / 2 - spread + (2 * spread * k) / 12;
      web.push([Math.cos(a) * weightR, Math.sin(a) * weightR]);
    }
    web.push([waist, mainRadius * 0.12]);
    this.webPoints = web;
    this.web = polyPath(web);

    // La bielle : grosse tête, corps fuselé, petite tête.
    const big = pinRadius + bore * 0.07;
    const small = bore * 0.145;
    const rodPath = new Path2D();
    rodPath.arc(0, 0, big, Math.PI * 0.15, Math.PI * 0.85, true);
    rodPath.lineTo(-bore * 0.085, rod - small);
    rodPath.arc(0, rod, small, Math.PI * 1.3, Math.PI * 1.7 - Math.PI * 2, true);
    rodPath.lineTo(bore * 0.085, rod - small);
    rodPath.closePath();
    rodPath.moveTo(big, 0);
    rodPath.arc(0, 0, big, 0, Math.PI * 2);
    this.rod = rodPath;

    // Ce qui est coupé, hachuré : la culasse, et le bloc avec ses chemises.
    const ported = layout.twoStroke;
    const W = layout.head.half;
    const topY = valve.headTop;
    // Un deux-temps n'a qu'une plaque sur son cylindre : ni arbre, ni couvre-culasse.
    const headPath: P2[] = ported
      ? [[-valve.coverW, deck], [valve.coverW, deck], [valve.coverW, topY - bore * 0.1], [valve.coverW * 0.9, topY], [-valve.coverW * 0.9, topY], [-valve.coverW, topY - bore * 0.1]]
      : [[-W, deck], [W, deck], [W, deck + layout.head.shoulder], [W * 0.92, topY], [-W * 0.92, topY], [-W, deck + layout.head.shoulder]];
    this.head = polyPath(headPath);
    const coverW = valve.coverW;
    const coverTop = valve.coverTop;
    this.rockerPath = valve.rocker ? polyPath(rockerOutline(valve.rocker, bore)) : null;
    this.cover = ported ? new Path2D() : polyPath([[-coverW, topY], [coverW, topY], [coverW, coverTop - bore * 0.14], [coverW - bore * 0.18, coverTop], [-coverW + bore * 0.18, coverTop], [-coverW, coverTop - bore * 0.14]]);

    // Un VR : le bloc couvre ses deux rangées, écartées de part et d'autre de son axe.
    const half = bore * 0.66 + layout.rowSpread;
    const swing = Math.max(crank * 1.25 + bore * 0.1, mainRadius * 1.6);
    const flange = Math.max(swing + bore * 0.05, half);
    let panTop: number;
    let yBottom: number;
    let panWidth: number;
    const blockPath = new Path2D();
    const toFront = (beta: number, x: number, y: number): P2 => {
      const b = beta * DEG;
      return [x * Math.cos(b) + y * Math.sin(b), -x * Math.sin(b) + y * Math.cos(b)];
    };
    if (layout.banks === 1) {
      panTop = -swing * 0.7;
      panWidth = flange;
      const points: P2[] = [[-flange, panTop], [flange, panTop], [flange, deck * 0.08], [half, deck * 0.42], [half, deck], [-half, deck], [-half, deck * 0.42], [-flange, deck * 0.08]];
      points.forEach((p, k) => (k === 0 ? blockPath.moveTo(p[0], p[1]) : blockPath.lineTo(p[0], p[1])));
    } else if (layout.flat) {
      const cc = Math.max(swing, half);
      panTop = -cc;
      panWidth = cc * 0.8;
      const points: P2[] = [[-deck, -half], [-cc, -half], [-cc * 0.8, -cc], [cc * 0.8, -cc], [cc, -half], [deck, -half], [deck, half], [cc, half], [cc * 0.8, cc], [-cc * 0.8, cc], [-cc, half], [-deck, half]];
      points.forEach((p, k) => (k === 0 ? blockPath.moveTo(p[0], p[1]) : blockPath.lineTo(p[0], p[1])));
    } else {
      panTop = -swing * 0.72;
      panWidth = flange;
      const h = layout.halfDeg;
      const valleyY = toFront(h, -half, half / Math.tan(h * DEG))[1];
      const points: P2[] = [[-flange, panTop], [flange, panTop], [flange, swing * 0.3], toFront(h, half, deck), toFront(h, -half, deck), [0, valleyY], toFront(-h, half, deck), toFront(-h, -half, deck), [-flange, swing * 0.3]];
      points.forEach((p, k) => (k === 0 ? blockPath.moveTo(p[0], p[1]) : blockPath.lineTo(p[0], p[1])));
    }
    blockPath.closePath();
    this.block = blockPath;
    if (ported) {
      // Le carter d'un deux-temps : fermé, étanche, sa paroi au plus près du vilebrequin, sans huile au fond.
      const depth = layout.flat ? bore * 0.3 : Math.max(ported.caseRadius + panTop, bore * 0.2);
      yBottom = panTop - depth;
      const bowl: P2[] = [];
      for (let k = 0; k <= 16; k++) {
        const a = (k / 16) * Math.PI;
        bowl.push([-panWidth * Math.cos(a), panTop - depth * Math.sin(a)]);
      }
      this.pan = polyPath(bowl);
      this.oil = null;
      const cavity = new Path2D();
      cavity.arc(0, 0, swing, 0, Math.PI * 2);
      this.caseCavity = cavity;
    } else {
      const panDepth = layout.flat ? bore * 0.55 : Math.max(crank * 1.25 + bore * 0.55, bore * 1.1);
      yBottom = panTop - panDepth;
      this.pan = polyPath([[-panWidth, panTop], [-panWidth, panTop - panDepth * 0.2], [-panWidth * 0.86, yBottom], [panWidth * 0.86, yBottom], [panWidth, panTop - panDepth * 0.2], [panWidth, panTop]]);
      const oilTop = layout.flat ? panTop - bore * 0.3 : panTop - panDepth * 0.62;
      this.oil = polyPath([[-panWidth * 0.86, yBottom + 0.5], [panWidth * 0.86, yBottom + 0.5], [panWidth * 0.93, oilTop], [-panWidth * 0.93, oilTop]]);
    }

    // Les conduits, dans la culasse.
    // Sous des culbuteurs, les deux soupapes sont du côté de l'échappement : vue du côté de l'admission, la sienne est en miroir.
    const port = (radius: number, seatX: number): Path2D => {
      const path = new Path2D();
      const portY = deck + bore * 0.62;
      const seatY = deck + valve.seatRise + radius * 0.2;
      path.moveTo(W, portY + radius);
      path.bezierCurveTo(W * 0.72, portY + radius, seatX + radius * 1.1, portY + radius * 0.4, seatX + radius, seatY);
      path.lineTo(seatX - radius, seatY);
      path.bezierCurveTo(seatX - radius * 0.6, portY - radius, W * 0.7, portY - radius, W, portY - radius);
      path.closePath();
      return path;
    };
    // Un deux-temps n'a ni conduit dans sa culasse, ni came : ses conduits partent des lumières, voir `drawTwoStrokeBank`.
    const race = layout.race;
    this.race = race ? new Race2D(layout) : null;
    this.finger = valve.finger ? fingerPath(bore, valve.finger.arm) : null;
    if (race && !ported) {
      this.portIn = slantedPort(layout, false);
      this.portEx = slantedPort(layout, true);
    } else {
    this.portIn = ported ? new Path2D() : port(valve.radiusIn * 0.68, valve.inline ? -valve.x : valve.x);
    this.portEx = ported ? new Path2D() : port(valve.radiusEx * 0.68, valve.x);
    }

    // Les bossages de came, un par cylindre, tout autour de leur arbre.
    for (const cylinder of ported ? [] : layout.cylinders) {
      for (const exhaust of [false, true]) {
        const side = valveSide(valve, cylinder, exhaust);
        const open = exhaust ? layout.timing.evo : layout.timing.ivo;
        const close = exhaust ? layout.timing.evc : layout.timing.ivc;
        const nose = lobeNoseDeg(cylinder, valve.followerDeg, side, open, close);
        const points: P2[] = [];
        for (let k = 0; k < 44; k++) {
          const a = (k / 44) * 360;
          const r = lobeRadius(valve.camBase, valve.camLift * (exhaust ? 1 : layout.intakeLift), a - nose, open, close);
          points.push([Math.sin(a * DEG) * r, Math.cos(a * DEG) * r]);
        }
        (exhaust ? this.lobesEx : this.lobesIn)[cylinder.index] = polyPath(points);
      }
    }

    // Le cadre de la coupe de face. Une moto et une monoplace ont le leur.
    if (race) {
      this.frontBounds = race.front;
      return;
    }
    const ringR = layout.ring.radius + bore * 0.06;
    let xMax = ringR;
    let yMax = 0;
    for (const cylinder of layout.cylinders) {
      // La bougie d'un deux-temps et son capuchon dépassent moins qu'un couvre-culasse.
      const top = deck + bore * (ported ? 1.3 : 1.95);
      const p = toFront(cylinder.betaDeg, 0, top);
      const c = toFront(cylinder.betaDeg, coverW, top);
      const d = toFront(cylinder.betaDeg, -coverW, top);
      xMax = Math.max(xMax, Math.abs(p[0]), Math.abs(c[0]), Math.abs(d[0]));
      yMax = Math.max(yMax, p[1], c[1], d[1]);
    }
    const plenum = plenumPosition(layout);
    xMax = Math.max(xMax, Math.abs(plenum.x) + plenum.radius);
    yMax = Math.max(yMax, plenum.y + plenum.radius);
    if (layout.carb) {
      // Le carburateur dépasse du plénum : de côté en ligne si chaque cylindre a le sien, debout sinon.
      if (layout.carb.kind === 'multi' && layout.banks === 1) xMax = Math.max(xMax, bore * 2.75);
      else yMax = Math.max(yMax, plenum.y + bore * (layout.airFilter === 'cone' && !layout.turbo && !layout.charger ? 2.3 : 1.5));
    } else if (!layout.turbo && !layout.charger) {
      // Le filtre, et ses cornets : ils dépassent du moteur.
      if (layout.airFilter === 'stacks') {
        for (const cylinder of layout.cylinders) {
          const stack = stackOf(layout, cylinder);
          xMax = Math.max(xMax, Math.abs(stack.to[0]) + stack.radius * 2);
          yMax = Math.max(yMax, stack.to[1] + stack.radius * 2);
        }
      } else {
        const at = this.filterAt();
        xMax = Math.max(xMax, Math.abs(at.x) + bore * 0.72);
        yMax = Math.max(yMax, at.y + bore * 0.72);
      }
    }
    for (let b = 0; b < layout.banks; b++) {
      const collector = collectorPosition(layout, b);
      xMax = Math.max(xMax, Math.abs(collector.x) + bore * 0.45);
      // La turbine pend sous le collecteur.
      if (layout.turbo) yBottom = Math.min(yBottom, collector.y - bore * 1.0);
    }
    // Le chemin de l'air fait le tour du moteur : il lui faut sa place autour.
    if (layout.turbo) {
      const chain = turboChain(layout);
      this.chain = chain;
      xMax = Math.max(xMax, chain.xMax);
      yBottom = Math.min(yBottom, chain.yMin);
      yMax = Math.max(yMax, chain.yMax);
    }
    if (layout.charger) {
      const charger = chargerUnit(layout, layout.charger);
      this.charger = charger;
      xMax = Math.max(xMax, charger.xMax);
      // Un peu de place pour son nom, sous le titre de la vue.
      yMax = Math.max(yMax, charger.yMax + bore * 0.3);
    }
    this.frontBounds = { xMin: -xMax, xMax, yMin: Math.min(yBottom, -ringR), yMax };
  }

  private pattern(ctx: CanvasRenderingContext2D, theme: Theme): CanvasPattern | string {
    if (this.hatchTheme !== theme || !this.hatch) {
      this.hatchTheme = theme;
      const tile = document.createElement('canvas');
      tile.width = 7;
      tile.height = 7;
      const c = tile.getContext('2d');
      if (!c) return theme.raised;
      c.fillStyle = theme.raised;
      c.fillRect(0, 0, 7, 7);
      c.strokeStyle = theme.lineStrong;
      c.lineWidth = 0.8;
      c.beginPath();
      c.moveTo(-1, 8);
      c.lineTo(8, -1);
      c.moveTo(-1, 1);
      c.lineTo(1, -1);
      c.moveTo(6, 8);
      c.lineTo(8, 6);
      c.stroke();
      this.hatch = ctx.createPattern(tile, 'repeat');
    }
    return this.hatch ?? theme.raised;
  }

  draw(ctx: CanvasRenderingContext2D, width: number, height: number, pose: EnginePose, painter: GasPainter, theme: Theme, labels: Labels2D): void {
    const wide = width >= 620;
    const gap = 8;
    const titleH = 16;
    let frontX: number;
    let frontY: number;
    let frontW: number;
    let frontH: number;
    let sideX: number;
    let sideY: number;
    let sideW: number;
    let sideH: number;
    if (wide) {
      frontW = width * 0.44 - gap;
      frontH = height - titleH;
      frontX = 0;
      frontY = titleH;
      sideX = frontW + gap * 2;
      sideY = titleH;
      sideW = width - sideX;
      sideH = height - titleH;
    } else {
      // Un boxer est large et plat de face, et demande de la hauteur le long de l'arbre.
      frontW = width;
      frontH = (height - titleH * 2 - gap) * (this.layout.flat ? 0.4 : 0.62);
      frontX = 0;
      frontY = titleH;
      sideX = 0;
      sideY = frontY + frontH + gap + titleH;
      sideW = width;
      sideH = height - sideY;
    }
    ctx.font = '11px "Inter Tight", system-ui, sans-serif';
    ctx.textBaseline = 'alphabetic';
    ctx.textAlign = 'left';
    ctx.fillStyle = theme.dim;
    ctx.fillText(labels.front, frontX + 2, frontY - 5);
    ctx.fillText(labels.side, sideX + 2, sideY - 5);

    this.drawFront(ctx, frontX, frontY, frontW, frontH, pose, painter, theme, labels);
    this.drawSide(ctx, sideX, sideY, sideW, sideH, pose, painter, theme, labels);
  }

  // ── La coupe de face ──

  private drawFront(ctx: CanvasRenderingContext2D, x: number, y: number, w: number, h: number, pose: EnginePose, painter: GasPainter, theme: Theme, labels: Labels2D): void {
    const layout = this.layout;
    const b = this.frontBounds;
    // Un moteur de moto ou de monoplace n'est pas grossi pour remplir le cadre : pas plus d'échelle qu'un moteur de voiture.
    const scale = Math.min(w / (b.xMax - b.xMin), h / (b.yMax - b.yMin), this.race ? Math.min(w, h) / FRONT_SPAN_MM : Infinity);
    const ox = this.race ? x + w / 2 - ((b.xMax + b.xMin) / 2) * scale : x + w / 2;
    const oy = y + h / 2 + ((b.yMax + b.yMin) / 2) * scale;
    const { bore } = layout;
    const px = 1 / scale;

    ctx.save();
    ctx.beginPath();
    ctx.rect(x, y, w, h);
    ctx.clip();
    ctx.translate(ox, oy);
    ctx.scale(scale, -scale);

    const hatch = this.pattern(ctx, theme);
    if (this.race) {
      this.drawRaceFront(ctx, pose, painter, theme, hatch, px);
      ctx.restore();
      if (labels.parts) this.labelRace(ctx, labels.race, ox, oy, scale, theme);
      this.scaleBar(ctx, x, y, w, h, scale, theme, labels);
      return;
    }
    // ── Le volant, derrière tout : sa couronne qui tourne, et le pignon du démarreur en prise ──
    const crankRad = pose.crankDeg * DEG;
    const { ring, pinion } = layout;
    ctx.lineWidth = px;
    ctx.strokeStyle = theme.line;
    ctx.fillStyle = theme.surface;
    ctx.beginPath();
    ctx.arc(0, 0, ring.radius, 0, Math.PI * 2);
    ctx.fill();
    ctx.stroke();
    const shownTeeth = Math.min(ring.teeth, scale * ring.radius * 2 * Math.PI < ring.teeth * 3 ? ring.teeth >> 1 : ring.teeth);
    const module = (ring.radius * 2) / ring.teeth;
    ctx.strokeStyle = theme.lineStrong;
    ctx.lineWidth = 1.2 * px;
    ctx.beginPath();
    for (let k = 0; k < shownTeeth; k++) {
      const a = (k / shownTeeth) * Math.PI * 2 - crankRad;
      const c = Math.cos(a);
      const s = Math.sin(a);
      ctx.moveTo(c * (ring.radius - module * 0.6), s * (ring.radius - module * 0.6));
      ctx.lineTo(c * (ring.radius + module * 0.6), s * (ring.radius + module * 0.6));
    }
    ctx.stroke();
    // Le pignon : il n'apparaît en prise qu'au démarreur.
    if (pose.starter > 0.01) {
      ctx.globalAlpha = pose.starter;
      ctx.save();
      ctx.translate(pinion.x, pinion.y);
      ctx.fillStyle = theme.metal;
      ctx.beginPath();
      ctx.arc(0, 0, pinion.radius, 0, Math.PI * 2);
      ctx.fill();
      ctx.rotate(pose.pinionAngle);
      ctx.strokeStyle = theme.text;
      ctx.lineWidth = 1.2 * px;
      ctx.beginPath();
      for (let k = 0; k < pinion.teeth; k++) {
        const a = (k / pinion.teeth) * Math.PI * 2;
        ctx.moveTo(Math.cos(a) * pinion.radius * 0.6, Math.sin(a) * pinion.radius * 0.6);
        ctx.lineTo(Math.cos(a) * (pinion.radius + module * 0.6), Math.sin(a) * (pinion.radius + module * 0.6));
      }
      ctx.stroke();
      ctx.restore();
      ctx.globalAlpha = 1;
    }

    // ── Le bloc et le carter ──
    ctx.fillStyle = theme.surface;
    ctx.globalAlpha = 0.85;
    ctx.fill(this.block);
    ctx.globalAlpha = 1;
    ctx.strokeStyle = theme.lineStrong;
    ctx.lineWidth = 1.5 * px;
    ctx.stroke(this.block);
    ctx.fillStyle = theme.bg;
    ctx.fill(this.pan);
    if (this.oil) {
      ctx.fillStyle = '#8a5a14';
      ctx.globalAlpha = 0.55;
      ctx.fill(this.oil);
      ctx.globalAlpha = 1;
    }
    if (this.caseCavity) {
      // Le mélange frais qu'aspire et comprime le carter : la couleur de l'admission.
      ctx.fillStyle = theme.cool;
      ctx.globalAlpha = 0.14;
      ctx.fill(this.pan);
      ctx.fill(this.caseCavity);
      ctx.globalAlpha = 1;
    }
    ctx.stroke(this.pan);

    // ── Un rang : la section la plus à l'avant de chaque rangée ; sur un VR, des deux rangées de sa culasse, la plus loin d'abord ──
    const sections = this.sections;
    for (const cylinder of sections) this.drawBank(ctx, cylinder, pose, painter, theme, hatch, px);

    this.drawCrankFront(ctx, pose, theme, px);

    this.drawNaturalFilter(ctx, painter, theme, px);
    this.drawTurboFront(ctx, pose, painter, theme, px);
    this.drawChargerFront(ctx, pose, painter, theme, px);

    ctx.restore();

    if (labels.parts) {
      ctx.font = '10.5px "Inter Tight", system-ui, sans-serif';
      ctx.fillStyle = theme.dim;
      ctx.textAlign = 'center';
      const labelAt = (text: string, mx: number, my: number) => ctx.fillText(text, ox + mx * scale, oy - my * scale);
      this.labelTurboFront(ctx, labels, labelAt);
      const charger = this.charger;
      if (charger) {
        // Sous le carter : au-dessus, il y a la boîte à air.
        if (labels.compressor) labelAt(labels.compressor, charger.x, charger.y - charger.halfY - bore * 0.2);
        if (labels.belt) labelAt(labels.belt, charger.pulleyX / 2 + bore * 0.2, charger.pulleyY / 2);
        if (labels.airbox) labelAt(labels.airbox, charger.airbox[0], charger.airbox[1] + charger.airboxSize[1] + bore * 0.08);
      }
      labelAt(labels.flywheel, ring.radius * 0.72, -ring.radius * 0.72);
      const ported = layout.twoStroke;
      labelAt(ported && labels.crankcase ? labels.crankcase : labels.pan, 0, -ring.radius * 0.88);
      labelAt(labels.head, 0, layout.deck + bore * (ported ? 1.42 : 2.08));
      if (ported) {
        // Les lumières de la première rangée : l'échappement au-dessus de son conduit, l'admission sous le sien.
        const first = layout.byBank[0][0];
        const at = this.spot;
        if (labels.exhaustPort) {
          bankToFront(at, first.betaDeg, -first.intakeSide * (ported.mouthX + bore * 0.2), ported.exhaustTop + bore * 0.14);
          labelAt(labels.exhaustPort, at[0], at[1]);
        }
        if (labels.inletPort) {
          bankToFront(at, first.betaDeg, first.intakeSide * (ported.inletMouthX + bore * 0.2), ported.inletFloor - bore * 0.2);
          labelAt(labels.inletPort, at[0], at[1]);
        }
      }
      if (labels.rocker && layout.valve.rocker) {
        // Au-dessus du culbuteur d'admission de la première rangée.
        const first = layout.byBank[0][0];
        const b = first.betaDeg * DEG;
        const x = valveSide(layout.valve, first, false) * layout.valve.rocker.pivotX;
        const y = layout.valve.coverTop + bore * 0.08;
        labelAt(labels.rocker, x * Math.cos(b) + y * Math.sin(b), -x * Math.sin(b) + y * Math.cos(b));
      }
      const pushrod = layout.valve.pushrod;
      if (pushrod && labels.pushrod && labels.lifter) {
        // À côté de la tige et du poussoir de la dernière rangée dessinée, vers l'extérieur.
        const last = layout.byBank[layout.banks - 1][0];
        const b = last.betaDeg * DEG;
        const side = valveSide(layout.valve, last, false);
        const valve = layout.valve;
        const at = (along: number, out: number, text: string) => {
          const x = side * (valve.camX + pushrod.axisX * along + pushrod.axisY * out);
          const y = valve.camY + pushrod.axisY * along - pushrod.axisX * out;
          labelAt(text, x * Math.cos(b) + y * Math.sin(b), -x * Math.sin(b) + y * Math.cos(b));
        };
        at(valve.camBase + pushrod.lifterLength * 0.5, -bore * 0.42, labels.lifter);
        at(valve.camBase + pushrod.lifterLength + bore * 0.9, -bore * 0.3, labels.pushrod);
      }
      if (labels.carburetor) {
        const plenum = plenumPosition(layout);
        if (layout.carb?.kind === 'multi' && layout.banks === 1) labelAt(labels.carburetor, -bore * 2.1, plenum.y + bore * 0.95);
        else labelAt(labels.carburetor, plenum.x, plenum.y + bore * 1.45);
      }
      labelAt(labels.crank, -layout.crank * 1.8, -layout.crank * 0.1);
    }
    ctx.textAlign = 'left';
    ctx.font = '11px "Inter Tight", system-ui, sans-serif';
    this.scaleBar(ctx, x, y, w, h, scale, theme, labels);
  }

  /** L'attelage d'un rang, vu de face : les bielles des cylindres coupés, le flasque, les manetons et le tourillon. */
  private drawCrankFront(ctx: CanvasRenderingContext2D, pose: EnginePose, theme: Theme, px: number): void {
    const layout = this.layout;
    const sections = this.sections;
    // ── L'attelage : la bielle la plus loin d'abord, puis la manivelle ──
    const main = layout.mainRadius;
    const first = layout.byBank[0][0];
    const firstPin = first.pinDeg + pose.crankDeg;
    for (const cylinder of sections) {
      const i = cylinder.index;
      ctx.save();
      ctx.translate(pose.pinX[i], pose.pinY[i]);
      ctx.rotate(-pose.rodAngle[i]);
      ctx.fillStyle = theme.metal;
      ctx.strokeStyle = theme.text;
      ctx.lineWidth = 1.1 * px;
      ctx.fill(this.rod);
      ctx.stroke(this.rod);
      ctx.restore();
    }
    ctx.save();
    ctx.rotate(-firstPin * DEG);
    ctx.fillStyle = theme.raised;
    ctx.strokeStyle = theme.text;
    ctx.lineWidth = 1.2 * px;
    ctx.fill(this.web);
    ctx.stroke(this.web);
    ctx.restore();
    // Les manetons de ce rang, et le tourillon.
    ctx.fillStyle = theme.metal;
    ctx.strokeStyle = theme.text;
    ctx.lineWidth = px;
    for (const cylinder of sections) {
      const i = cylinder.index;
      ctx.beginPath();
      ctx.arc(pose.pinX[i], pose.pinY[i], layout.pinRadius, 0, Math.PI * 2);
      ctx.fill();
      ctx.stroke();
    }
    ctx.beginPath();
    ctx.arc(0, 0, main, 0, Math.PI * 2);
    ctx.fill();
    ctx.stroke();
    // Le repère de rotation.
    ctx.strokeStyle = theme.bg;
    ctx.lineWidth = 2 * px;
    ctx.beginPath();
    ctx.moveTo(0, 0);
    ctx.lineTo(Math.sin(firstPin * DEG) * main * 0.8, Math.cos(firstPin * DEG) * main * 0.8);
    ctx.stroke();
  }

  /** La coupe de face d'une moto ou d'une monoplace : la même tranche de cylindre, dans son propre carter. */
  private drawRaceFront(ctx: CanvasRenderingContext2D, pose: EnginePose, painter: GasPainter, theme: Theme, hatch: CanvasPattern | string, px: number): void {
    const parts = this.race!;
    // Le moteur d'une moto penche vers l'avant de la machine : toute la coupe tourne.
    ctx.rotate(-parts.race.leanDeg * DEG);
    parts.frontBehind(ctx, pose, theme, px);
    for (const cylinder of this.sections) this.drawBank(ctx, cylinder, pose, painter, theme, hatch, px);
    this.drawCrankFront(ctx, pose, theme, px);
    parts.frontAhead(ctx, pose, painter, theme, px);
  }

  /** Les noms des pièces d'une moto ou d'une monoplace, sur l'une ou l'autre coupe. */
  private labelRace(ctx: CanvasRenderingContext2D, list: Labels2D['race'], ox: number, oy: number, scale: number, theme: Theme): void {
    if (!list) return;
    ctx.font = '10.5px "Inter Tight", system-ui, sans-serif';
    ctx.textAlign = 'center';
    // Écartés à l'échelle du dessin, et seulement quand elle change ou que les noms changent.
    let placed = this.placedLabels.get(list);
    if (!placed || placed.scale !== scale) {
      placed = { scale, list: spreadLabels(list.map((item) => ({ ...item })), 5.6 / scale, 12.5 / scale) };
      this.placedLabels.set(list, placed);
    }
    for (let k = 0; k < placed.list.length; k++) this.haloText(ctx, placed.list[k].text, ox + placed.list[k].x * scale, oy - placed.list[k].y * scale, theme);
    ctx.textAlign = 'left';
    ctx.font = '11px "Inter Tight", system-ui, sans-serif';
  }

  /** Un texte lisible sur un dessin chargé : un liseré de la couleur du fond. */
  private haloText(ctx: CanvasRenderingContext2D, text: string, x: number, y: number, theme: Theme): void {
    ctx.lineJoin = 'round';
    ctx.lineWidth = 3;
    ctx.strokeStyle = theme.bg;
    ctx.strokeText(text, x, y);
    ctx.fillStyle = theme.text;
    ctx.fillText(text, x, y);
    ctx.lineJoin = 'miter';
  }

  /** L'échelle de la coupe : une barre de 100 mm, au bas du cadre à partir de `x`, à l'échelle du dessin. */
  private scaleBar(ctx: CanvasRenderingContext2D, x: number, y: number, w: number, h: number, scale: number, theme: Theme, labels: Labels2D): void {
    const length = 100 * scale;
    const x0 = x + 4;
    const y0 = y + h - 5;
    if (length > w * 0.45) return;
    ctx.fillStyle = theme.bg;
    ctx.globalAlpha = 0.7;
    ctx.fillRect(x0 - 3, y0 - 17, length + 6, 21);
    ctx.globalAlpha = 1;
    ctx.strokeStyle = theme.text;
    ctx.lineWidth = 1.4;
    ctx.beginPath();
    ctx.moveTo(x0, y0 - 4);
    ctx.lineTo(x0, y0);
    ctx.lineTo(x0 + length, y0);
    ctx.lineTo(x0 + length, y0 - 4);
    ctx.stroke();
    ctx.lineWidth = 1;
    ctx.beginPath();
    for (let k = 1; k < 10; k++) {
      ctx.moveTo(x0 + (length * k) / 10, y0 - (k === 5 ? 3.5 : 2));
      ctx.lineTo(x0 + (length * k) / 10, y0);
    }
    ctx.stroke();
    ctx.font = '10px "Inter Tight", system-ui, sans-serif';
    ctx.textAlign = 'center';
    ctx.fillStyle = theme.text;
    ctx.fillText(labels.scale, x0 + length / 2, y0 - 7);
    ctx.textAlign = 'left';
    ctx.font = '11px "Inter Tight", system-ui, sans-serif';
  }

  /** Un corps de carburateur, en coupe : l'étranglement du venturi, et le volet qui tourne dessous. `ux, uy` : vers où il aspire. */
  private drawVenturi(ctx: CanvasRenderingContext2D, x: number, y: number, ux: number, uy: number, open: number, theme: Theme, px: number): void {
    const carb = this.layout.carb;
    if (!carb) return;
    const { bore } = this.layout;
    const throat = (carb.throatM * 1000) / 2;
    const height = bore * 0.95;
    const outer = throat * 1.5;
    // (along, across) dans le repère du corps.
    const put = (along: number, across: number): [number, number] => [x + ux * along - uy * across, y + uy * along + ux * across];
    ctx.fillStyle = theme.raised;
    ctx.strokeStyle = theme.lineStrong;
    ctx.lineWidth = px * 1.2;
    for (const sign of [-1, 1]) {
      ctx.beginPath();
      ctx.moveTo(...put(0, sign * outer));
      ctx.lineTo(...put(height, sign * outer * 1.25));
      ctx.lineTo(...put(height, sign * throat * 1.3));
      ctx.lineTo(...put(height * 0.42, sign * throat));
      ctx.lineTo(...put(0, sign * throat * 1.2));
      ctx.closePath();
      ctx.fill();
      ctx.stroke();
    }
    // Le volet : à plat fermé, dans l'axe grand ouvert.
    const angle = 0.14 + open * 1.32;
    const along = Math.sin(angle) * throat * 1.1;
    const across = Math.cos(angle) * throat * 1.1;
    ctx.strokeStyle = theme.text;
    ctx.lineWidth = px * 1.6;
    ctx.beginPath();
    ctx.moveTo(...put(height * 0.16 - along, -across));
    ctx.lineTo(...put(height * 0.16 + along, across));
    ctx.stroke();
  }

  private drawBank(ctx: CanvasRenderingContext2D, cylinder: Cylinder, pose: EnginePose, painter: GasPainter, theme: Theme, hatch: CanvasPattern | string, px: number): void {
    if (this.layout.twoStroke) {
      this.drawTwoStrokeBank(ctx, cylinder, pose, painter, theme, hatch, px);
      if (!this.race) this.drawManifolds(ctx, cylinder, pose, theme, painter, px);
      return;
    }
    const layout = this.layout;
    const { bore, deck, valve } = layout;
    const i = cylinder.index;
    const side = cylinder.intakeSide;
    const s = pose.piston[i];
    const R = bore / 2;
    const crown = s + layout.pistonTop;
    const net = painter;

    ctx.save();
    ctx.rotate(-cylinder.betaDeg * DEG);
    // Un VR, un W : l'axe du cylindre passe à côté du vilebrequin, vers l'extérieur de sa culasse.
    if (cylinder.offset !== 0) ctx.translate(cylinder.offset, 0);

    // La culasse hachurée, le couvre-culasse en verre.
    ctx.fillStyle = theme.surface;
    ctx.globalAlpha = 0.5;
    ctx.fill(this.cover);
    ctx.globalAlpha = 1;
    ctx.strokeStyle = theme.lineStrong;
    ctx.lineWidth = px;
    ctx.stroke(this.cover);
    ctx.fillStyle = hatch;
    ctx.fill(this.head);
    ctx.strokeStyle = theme.lineStrong;
    ctx.lineWidth = 1.5 * px;
    ctx.stroke(this.head);

    // Les conduits : la couleur du gaz qu'ils contiennent.
    ctx.save();
    if (side < 0) ctx.scale(-1, 1);
    ctx.fillStyle = theme.cool;
    ctx.globalAlpha = 0.55;
    ctx.fill(this.portIn);
    ctx.restore();
    ctx.save();
    if (side > 0) ctx.scale(-1, 1);
    ctx.fillStyle = pose.gasLive ? net.gasStyle(theme, pose.gasT[i], pose.gasBurnt[i]) : theme.metal;
    ctx.globalAlpha = 0.75;
    ctx.fill(this.portEx);
    ctx.restore();

    // Le cylindre : parois coupées, chemise, gaz.
    const linerBottom = deck - layout.stroke - layout.pistonTop - layout.pistonBottom - bore * 0.02;
    const wall = bore * 0.11;
    ctx.fillStyle = hatch;
    ctx.fillRect(-R - wall, linerBottom, wall, deck - linerBottom);
    ctx.fillRect(R, linerBottom, wall, deck - linerBottom);
    // Les chambres d'eau, de chaque côté.
    ctx.fillStyle = theme.cool;
    ctx.globalAlpha = 0.22;
    ctx.fillRect(-R - wall * 0.68, deck - layout.stroke * 0.85, wall * 0.42, layout.stroke * 0.78);
    ctx.fillRect(R + wall * 0.26, deck - layout.stroke * 0.85, wall * 0.42, layout.stroke * 0.78);
    ctx.globalAlpha = 1;
    ctx.strokeStyle = theme.text;
    ctx.lineWidth = px;
    ctx.beginPath();
    ctx.moveTo(-R, linerBottom);
    ctx.lineTo(-R, deck);
    ctx.moveTo(R, linerBottom);
    ctx.lineTo(R, deck);
    ctx.stroke();

    // Le fond du cylindre, sous le piston, reste sombre.
    ctx.fillStyle = theme.bg;
    ctx.fillRect(-R, linerBottom, bore, Math.max(crown - linerBottom, 0));

    // La chambre : la bâtière, le gaz, la flamme.
    const roof = valve.roofRise;
    ctx.beginPath();
    ctx.moveTo(-R, crown);
    ctx.lineTo(-R, deck);
    ctx.lineTo(0, deck + roof);
    ctx.lineTo(R, deck);
    ctx.lineTo(R, crown);
    ctx.closePath();
    const burning = pose.flame[i] > 0;
    if (pose.gasLive) {
      const kelvin = pose.gasT[i];
      const shown = kelvin < 800 ? kelvin : 800 + (kelvin - 800) * 0.33;
      ctx.fillStyle = net.gasStyle(theme, shown, burning ? 0 : pose.gasBurnt[i]);
    } else {
      ctx.fillStyle = theme.bg;
    }
    ctx.fill();
    if (burning) {
      ctx.save();
      ctx.clip();
      // La flamme part de la bougie. La masse brûlée est calculée (Wiebe), la forme du front est une approximation.
      const radius = bore * 0.08 + bore * 0.72 * Math.sqrt(pose.flame[i]);
      ctx.beginPath();
      ctx.arc(0, deck + roof - bore * 0.03, radius, 0, Math.PI * 2);
      ctx.fillStyle = net.gasStyle(theme, 1050 + 300 * (1 - pose.flame[i]), 1);
      ctx.fill();
      ctx.strokeStyle = '#fff4dc';
      ctx.lineWidth = px;
      ctx.stroke();
      ctx.restore();
    }

    // Le carburant.
    if (pose.spray[i] > 0) {
      ctx.strokeStyle = '#bfe4ff';
      ctx.globalAlpha = pose.spray[i];
      ctx.lineWidth = 1.5 * px;
      ctx.setLineDash(DASH);
      ctx.beginPath();
      if (layout.fuel === 'diesel') {
        for (const dir of [-1, 1]) {
          ctx.moveTo(0, deck + roof - bore * 0.06);
          ctx.lineTo(dir * bore * 0.36, deck + roof - bore * 0.06 - bore * 0.14);
        }
      } else if (this.race && !this.race.race.direct) {
        // Injection indirecte : le jet descend le conduit, vers la soupape d'admission.
        const { head } = layout;
        ctx.moveTo(side * (head.inX + head.inDir[0] * bore * 0.25), deck + head.inY + head.inDir[1] * bore * 0.25);
        ctx.lineTo(side * (head.inX - head.inDir[0] * bore * 0.16), deck + head.inY - head.inDir[1] * bore * 0.16);
        ctx.lineTo(side * valve.x, deck + bore * 0.24);
      } else {
        ctx.moveTo(side * bore * 0.4, deck + bore * 0.03);
        ctx.lineTo(-side * bore * 0.1, deck - bore * 0.2);
        ctx.moveTo(side * bore * 0.4, deck + bore * 0.03);
        ctx.lineTo(-side * bore * 0.02, deck - bore * 0.08);
      }
      ctx.stroke();
      ctx.setLineDash(NO_DASH);
      ctx.globalAlpha = 1;
    }

    // Le piston : tête, gorges, jupe, axe.
    ctx.fillStyle = theme.metal;
    ctx.strokeStyle = theme.text;
    ctx.lineWidth = px;
    ctx.beginPath();
    ctx.rect(-R + 0.3, crown - bore * 0.24, bore - 0.6, bore * 0.24);
    ctx.fill();
    ctx.stroke();
    ctx.fillStyle = theme.bg;
    for (let k = 0; k < 3; k++) {
      const gy = crown - bore * (0.07 + 0.06 * k);
      ctx.fillRect(-R + 0.3, gy, bore * 0.02, bore * 0.018);
      ctx.fillRect(R - 0.3 - bore * 0.02, gy, bore * 0.02, bore * 0.018);
    }
    ctx.fillStyle = theme.metal;
    ctx.globalAlpha = 0.75;
    ctx.fillRect(-R + 0.3, s - layout.pistonBottom, bore * 0.05, crown - bore * 0.24 - (s - layout.pistonBottom));
    ctx.fillRect(R - 0.3 - bore * 0.05, s - layout.pistonBottom, bore * 0.05, crown - bore * 0.24 - (s - layout.pistonBottom));
    ctx.globalAlpha = 1;
    if (layout.fuel === 'diesel') {
      ctx.fillStyle = theme.bg;
      ctx.beginPath();
      ctx.ellipse(0, crown, bore * 0.27, bore * 0.14, 0, Math.PI, Math.PI * 2);
      ctx.fill();
    }

    // Les soupapes et leur commande : la coupe passe par une admission et un échappement.
    // Sous des culbuteurs, les deux soupapes sont l'une derrière l'autre : la coupe les montre superposées.
    this.drawValve(ctx, cylinder, valveSide(valve, cylinder, false), valve.radiusIn, pose.liftIn[i] * valve.lift, theme.metal, theme, px, false, pose);
    this.drawValve(ctx, cylinder, valveSide(valve, cylinder, true), valve.radiusEx, pose.liftEx[i] * valve.lift, theme.text, theme, px, true, pose);

    // L'allumage. Sur un simple arbre, l'arbre occupe le milieu : bougie ou injecteur entrent à côté, penchés vers l'échappement.
    const tip = deck + roof - bore * 0.03;
    if (valve.plugTiltDeg !== 0) {
      ctx.save();
      ctx.translate(0, tip);
      ctx.rotate(side * valve.plugTiltDeg * DEG);
      ctx.translate(0, -tip);
    }
    if (layout.fuel === 'diesel') {
      // Injecteur au milieu, bougie de préchauffage à côté, dont la pointe rougit.
      ctx.fillStyle = theme.metal;
      ctx.fillRect(-bore * 0.05, tip + bore * 0.02, bore * 0.1, bore * 1.26);
      ctx.fillRect(-bore * 0.03, tip, bore * 0.06, bore * 0.04);
      ctx.fillStyle = theme.dim;
      ctx.fillRect(-bore * 0.07, tip + bore * 1.28, bore * 0.14, bore * 0.18);
      ctx.save();
      ctx.translate(side * bore * 0.15, tip + bore * 0.02);
      ctx.rotate(side * 0.2);
      ctx.fillStyle = theme.dim;
      ctx.fillRect(-bore * 0.022, bore * 0.04, bore * 0.044, bore * 1.0);
      const g = pose.glow;
      ctx.fillStyle = g > 0.05 ? GLOW_STYLES[Math.round(g * 16)] : theme.lineStrong;
      ctx.fillRect(-bore * 0.018, -bore * 0.17, bore * 0.036, bore * 0.21);
      ctx.restore();
    } else {
      // Bougie : électrode, culot, isolant blanc, puis la bobine crayon.
      ctx.fillStyle = theme.metal;
      const tall = bore * plugScale(layout);
      ctx.fillRect(-bore * 0.05, tip + bore * 0.05, bore * 0.1, tall * 0.37 - bore * 0.05);
      ctx.fillStyle = '#e9e6dd';
      ctx.fillRect(-bore * 0.04, tip + tall * 0.36, bore * 0.08, tall * 0.32);
      ctx.fillStyle = theme.text;
      ctx.fillRect(-bore * 0.009, tip - bore * 0.03, bore * 0.018, bore * 0.08);
      ctx.fillStyle = theme.dim;
      ctx.fillRect(-bore * 0.08, tip + tall * 0.5, bore * 0.16, tall * 0.86);
      ctx.fillRect(-bore * 0.11, tip + tall * 1.32, bore * 0.22, tall * 0.22);
      if (pose.spark[i] > 0) {
        const size = bore * (0.05 + 0.1 * pose.spark[i]);
        ctx.fillStyle = '#ffffff';
        ctx.strokeStyle = '#a8d8ff';
        ctx.lineWidth = 1.5 * px;
        ctx.globalAlpha = 0.4 + 0.6 * pose.spark[i];
        ctx.beginPath();
        for (let k = 0; k < 4; k++) {
          const a = (k / 4) * Math.PI;
          ctx.moveTo(-Math.cos(a) * size, tip - bore * 0.035 - Math.sin(a) * size);
          ctx.lineTo(Math.cos(a) * size, tip - bore * 0.035 + Math.sin(a) * size);
        }
        ctx.stroke();
        ctx.beginPath();
        ctx.arc(0, tip - bore * 0.035, size * 0.34, 0, Math.PI * 2);
        ctx.fill();
        ctx.globalAlpha = 1;
      }
    }
    if (valve.plugTiltDeg !== 0) ctx.restore();

    // Les jets aux soupapes.
    const jetIn = pose.jetIn[i];
    const jetEx = pose.jetEx[i];
    const space = Math.max(deck - crown + roof * 0.5, 1);
    if (jetIn > 0.02 || jetIn < -0.02) this.jet(ctx, valveSide(valve, cylinder, false), deck + valve.seatRise - pose.liftIn[i] * valve.lift, Math.min(Math.abs(jetIn) * 1.8, 1) * space, jetIn > 0 ? theme.cool : theme.accent, px);
    if (jetEx > 0.02 || jetEx < -0.02) this.jet(ctx, valveSide(valve, cylinder, true), deck + valve.seatRise - pose.liftEx[i] * valve.lift, Math.min(Math.abs(jetEx) * 1.4, 1) * space, jetEx > 0 ? '#ffeed6' : theme.cool, px);

    ctx.restore();

    // Admission et échappement : le raccord, dans le plan de la coupe.
    if (!this.race) this.drawManifolds(ctx, cylinder, pose, theme, painter, px);
  }

  /**
   * Un cylindre de deux-temps, coupé par l'échappement et l'admission : la plaque de culasse et sa bougie, les lumières qui
   * percent la paroi, le carter sous le piston. Le piston, à longue jupe, découvre et recouvre les lumières en passant devant.
   */
  private drawTwoStrokeBank(ctx: CanvasRenderingContext2D, cylinder: Cylinder, pose: EnginePose, painter: GasPainter, theme: Theme, hatch: CanvasPattern | string, px: number): void {
    const layout = this.layout;
    const ported = layout.twoStroke!;
    const { bore, deck, valve } = layout;
    const i = cylinder.index;
    const side = cylinder.intakeSide;
    const out = -side;
    const s = pose.piston[i];
    const R = bore / 2;
    const crown = s + layout.pistonTop;
    const skirt = s - layout.pistonBottom;
    const roof = valve.roofRise;
    const bottom = ported.ductBottom;
    const edge = ported.mouthX;

    ctx.save();
    ctx.rotate(-cylinder.betaDeg * DEG);

    // La culasse : une plaque hachurée.
    ctx.fillStyle = hatch;
    ctx.fill(this.head);
    ctx.strokeStyle = theme.lineStrong;
    ctx.lineWidth = 1.5 * px;
    ctx.stroke(this.head);

    // Les parois coupées : l'échappement d'un côté, l'admission du carter de l'autre, plus bas. Entre les deux, les conduits.
    ctx.fillStyle = hatch;
    this.wallBand(ctx, out, R, edge, bottom, ported.exhaustFloor);
    this.wallBand(ctx, out, R, edge, ported.exhaustTop, deck);
    if (ported.reeds) {
      this.wallBand(ctx, side, R, edge, bottom, deck);
    } else {
      this.wallBand(ctx, side, R, edge, bottom, ported.inletFloor);
      this.wallBand(ctx, side, R, edge, ported.inletTop, deck);
    }
    ctx.fillStyle = pose.gasLive ? painter.gasStyle(theme, pose.gasT[i], pose.gasBurnt[i]) : theme.metal;
    ctx.globalAlpha = 0.8;
    this.wallBand(ctx, out, R, edge, ported.exhaustFloor, ported.exhaustTop);
    ctx.fillStyle = theme.cool;
    ctx.globalAlpha = 0.55;
    this.wallBand(ctx, side, R, ported.inletMouthX, ported.inletFloor, ported.inletTop);
    ctx.globalAlpha = 1;
    if (ported.reeds) this.drawReeds(ctx, side, pose.inlet[i], theme, px);

    // Sous le piston, le carter et son mélange : il monte jusqu'à la jupe.
    ctx.fillStyle = theme.bg;
    ctx.fillRect(-R, bottom, bore, Math.max(crown - bottom, 0));
    ctx.fillStyle = theme.cool;
    ctx.globalAlpha = 0.16;
    ctx.fillRect(-R, bottom, bore, Math.max(skirt - bottom, 0));
    ctx.globalAlpha = 1;

    // La chambre en dôme : le gaz, la flamme.
    ctx.beginPath();
    ctx.moveTo(-R, crown);
    ctx.lineTo(-R, deck);
    ctx.quadraticCurveTo(0, deck + 2 * roof, R, deck);
    ctx.lineTo(R, crown);
    ctx.closePath();
    const burning = pose.flame[i] > 0;
    if (pose.gasLive) {
      const kelvin = pose.gasT[i];
      const shown = kelvin < 800 ? kelvin : 800 + (kelvin - 800) * 0.33;
      ctx.fillStyle = painter.gasStyle(theme, shown, burning ? 0 : pose.gasBurnt[i]);
    } else {
      ctx.fillStyle = theme.bg;
    }
    ctx.fill();
    // Un transfert, sur la paroi du fond, tourné vers l'admission : on le voit au-dessus de la tête du piston quand il est découvert.
    const transferX = side * R * 0.15;
    const transferHalf = ported.transferWidth * 0.35;
    ctx.fillStyle = theme.cool;
    ctx.globalAlpha = 0.45;
    ctx.fillRect(transferX - transferHalf, ported.transferFloor, 2 * transferHalf, ported.transferTop - ported.transferFloor);
    ctx.globalAlpha = 1;
    ctx.strokeStyle = theme.cool;
    ctx.lineWidth = px;
    ctx.setLineDash(DASH);
    ctx.strokeRect(transferX - transferHalf, ported.transferFloor, 2 * transferHalf, ported.transferTop - ported.transferFloor);
    ctx.setLineDash(NO_DASH);
    if (burning) {
      ctx.save();
      ctx.beginPath();
      ctx.moveTo(-R, crown);
      ctx.lineTo(-R, deck);
      ctx.quadraticCurveTo(0, deck + 2 * roof, R, deck);
      ctx.lineTo(R, crown);
      ctx.closePath();
      ctx.clip();
      // La flamme part de la bougie : la masse brûlée est calculée (Wiebe), la forme du front est une approximation.
      const radius = bore * 0.08 + bore * 0.72 * Math.sqrt(pose.flame[i]);
      ctx.beginPath();
      ctx.arc(0, deck + roof - bore * 0.03, radius, 0, Math.PI * 2);
      ctx.fillStyle = painter.gasStyle(theme, 1050 + 300 * (1 - pose.flame[i]), 1);
      ctx.fill();
      ctx.strokeStyle = '#fff4dc';
      ctx.lineWidth = px;
      ctx.stroke();
      ctx.restore();
    }

    // La chemise : ses bords s'interrompent aux lumières.
    ctx.strokeStyle = theme.text;
    ctx.lineWidth = px;
    ctx.beginPath();
    this.edgeWithGap(ctx, out * R, bottom, deck, ported.exhaustFloor, ported.exhaustTop);
    if (ported.reeds) {
      ctx.moveTo(side * R, bottom);
      ctx.lineTo(side * R, deck);
    } else {
      this.edgeWithGap(ctx, side * R, bottom, deck, ported.inletFloor, ported.inletTop);
    }
    ctx.moveTo(out * R, ported.exhaustFloor);
    ctx.lineTo(out * edge, ported.exhaustFloor);
    ctx.moveTo(out * R, ported.exhaustTop);
    ctx.lineTo(out * edge, ported.exhaustTop);
    ctx.moveTo(side * R, ported.inletFloor);
    ctx.lineTo(side * ported.inletMouthX, ported.inletFloor);
    ctx.moveTo(side * R, ported.inletTop);
    ctx.lineTo(side * ported.inletMouthX, ported.inletTop);
    ctx.stroke();

    // Le piston : une longue jupe pleine, qui ferme les lumières en passant devant ; deux segments, l'axe.
    ctx.fillStyle = theme.raised;
    ctx.fillRect(-R + 0.3, skirt, bore - 0.6, crown - skirt);
    ctx.fillStyle = theme.metal;
    ctx.fillRect(-R + 0.3, crown - bore * 0.2, bore - 0.6, bore * 0.2);
    ctx.fillRect(-R + 0.3, skirt, bore * 0.05, crown - skirt);
    ctx.fillRect(R - 0.3 - bore * 0.05, skirt, bore * 0.05, crown - skirt);
    ctx.strokeStyle = theme.text;
    ctx.lineWidth = px;
    ctx.strokeRect(-R + 0.3, skirt, bore - 0.6, crown - skirt);
    ctx.fillStyle = theme.bg;
    for (let k = 0; k < 2; k++) {
      const gy = crown - bore * (0.06 + 0.06 * k);
      ctx.fillRect(-R + 0.3, gy, bore * 0.02, bore * 0.018);
      ctx.fillRect(R - 0.3 - bore * 0.02, gy, bore * 0.02, bore * 0.018);
    }
    ctx.fillStyle = theme.text;
    ctx.beginPath();
    ctx.arc(0, s, bore * 0.09, 0, Math.PI * 2);
    ctx.fill();

    // La bougie, au sommet du dôme, et son capuchon.
    const tip = deck + roof - bore * 0.03;
    ctx.fillStyle = theme.metal;
    ctx.fillRect(-bore * 0.05, tip + bore * 0.05, bore * 0.1, bore * 0.32);
    ctx.fillStyle = '#e9e6dd';
    ctx.fillRect(-bore * 0.04, tip + bore * 0.36, bore * 0.08, bore * 0.3);
    ctx.fillStyle = theme.text;
    ctx.fillRect(-bore * 0.009, tip - bore * 0.03, bore * 0.018, bore * 0.08);
    ctx.fillStyle = theme.dim;
    ctx.fillRect(-bore * 0.075, tip + bore * 0.6, bore * 0.15, bore * 0.4);
    if (pose.spark[i] > 0) {
      const size = bore * (0.05 + 0.1 * pose.spark[i]);
      ctx.fillStyle = '#ffffff';
      ctx.strokeStyle = '#a8d8ff';
      ctx.lineWidth = 1.5 * px;
      ctx.globalAlpha = 0.4 + 0.6 * pose.spark[i];
      ctx.beginPath();
      for (let k = 0; k < 4; k++) {
        const a = (k / 4) * Math.PI;
        ctx.moveTo(-Math.cos(a) * size, tip - bore * 0.035 - Math.sin(a) * size);
        ctx.lineTo(Math.cos(a) * size, tip - bore * 0.035 + Math.sin(a) * size);
      }
      ctx.stroke();
      ctx.beginPath();
      ctx.arc(0, tip - bore * 0.035, size * 0.34, 0, Math.PI * 2);
      ctx.fill();
      ctx.globalAlpha = 1;
    }

    // Ce que calcule le gaz : la bouffée qui sort, le mélange qui monte des transferts, celui qu'aspire le carter.
    const jetEx = pose.jetEx[i];
    if (pose.liftEx[i] > 0 && (jetEx > 0.02 || jetEx < -0.02)) {
      const y = (Math.max(crown, ported.exhaustFloor) + ported.exhaustTop) / 2;
      this.flowJet(ctx, out * R * 0.7, y, out, 0, Math.min(Math.abs(jetEx) * 1.4, 1) * bore * 0.6, jetEx > 0 ? '#ffeed6' : theme.cool, px);
    }
    const jetIn = pose.jetIn[i];
    if (pose.liftIn[i] > 0 && (jetIn > 0.02 || jetIn < -0.02)) {
      const length = Math.min(Math.abs(jetIn) * 1.8, 1) * Math.max(deck - crown, bore * 0.2);
      this.flowJet(ctx, transferX, Math.max(crown, ported.transferFloor), side * 0.35, 1, length, jetIn > 0 ? theme.cool : theme.accent, px);
    }
    const jetCase = pose.jetCase[i];
    if (pose.inlet[i] > 0 && (jetCase > 0.02 || jetCase < -0.02)) {
      const y = ported.reeds ? ported.inletMouthY : (ported.inletFloor + Math.min(ported.inletTop, skirt)) / 2;
      this.flowJet(ctx, side * ported.inletMouthX, y, -side, -0.25, Math.min(Math.abs(jetCase) * 1.8, 1) * bore * 0.6, jetCase > 0 ? theme.cool : theme.accent, px);
    }

    ctx.restore();
  }

  /** La boîte à clapets, vue par la tranche : deux lamelles posées en toit, la pointe vers le carter, qui s'écartent avec leur levée. */
  private drawReeds(ctx: CanvasRenderingContext2D, side: number, lift: number, theme: Theme, px: number): void {
    const { bore } = this.layout;
    const ported = this.layout.twoStroke!;
    const base = ported.inletMouthX - bore * 0.04;
    const tip = bore * 0.54;
    const half = (ported.inletTop - ported.inletFloor) / 2;
    const y = ported.inletMouthY;
    const gap = lift * half * 0.6;
    ctx.lineWidth = Math.max(2 * px, bore * 0.018);
    // Le siège, fixe : la lamelle y repose tant que le carter pousse.
    ctx.strokeStyle = theme.lineStrong;
    ctx.beginPath();
    ctx.moveTo(side * base, y + half * 0.9);
    ctx.lineTo(side * tip, y + half * 0.12);
    ctx.lineTo(side * tip, y - half * 0.12);
    ctx.lineTo(side * base, y - half * 0.9);
    ctx.stroke();
    ctx.strokeStyle = theme.text;
    ctx.beginPath();
    for (let k = -1; k <= 1; k += 2) {
      ctx.moveTo(side * base, y + k * half * 0.92);
      ctx.quadraticCurveTo(side * (base + tip) * 0.5, y + k * (half * 0.56 + gap * 0.25), side * tip, y + k * (half * 0.18 + gap));
    }
    ctx.stroke();
  }

  /** Une bande de paroi, du cylindre (`inner`) au bord du bloc (`outer`), du côté `sign`, entre deux hauteurs. */
  private wallBand(ctx: CanvasRenderingContext2D, sign: number, inner: number, outer: number, from: number, to: number): void {
    if (to <= from) return;
    ctx.fillRect(sign > 0 ? inner : -outer, from, outer - inner, to - from);
  }

  /** Un bord de chemise, de `from` à `to`, interrompu par une lumière. À ajouter au chemin en cours. */
  private edgeWithGap(ctx: CanvasRenderingContext2D, x: number, from: number, to: number, gapFrom: number, gapTo: number): void {
    ctx.moveTo(x, from);
    ctx.lineTo(x, gapFrom);
    ctx.moveTo(x, gapTo);
    ctx.lineTo(x, to);
  }

  /** Un écoulement : trois traits tiretés qui s'ouvrent dans la direction `dx, dy`, longs de `length`. */
  private flowJet(ctx: CanvasRenderingContext2D, x: number, y: number, dx: number, dy: number, length: number, color: string, px: number): void {
    const norm = Math.hypot(dx, dy) || 1;
    const ux = dx / norm;
    const uy = dy / norm;
    const spread = this.layout.bore * 0.05;
    ctx.strokeStyle = color;
    ctx.lineWidth = 1.5 * px;
    ctx.setLineDash(DASH);
    ctx.lineDashOffset = x + y;
    ctx.beginPath();
    for (let k = -1; k <= 1; k++) {
      ctx.moveTo(x - uy * k * spread, y + ux * k * spread);
      ctx.lineTo(x + ux * length - uy * k * spread * 2.2, y + uy * length + ux * k * spread * 2.2);
    }
    ctx.stroke();
    ctx.setLineDash(NO_DASH);
    ctx.lineDashOffset = 0;
  }

  private jet(ctx: CanvasRenderingContext2D, side: number, from: number, length: number, color: string, px: number): void {
    const { bore, valve } = this.layout;
    const x = side * valve.x;
    ctx.strokeStyle = color;
    ctx.lineWidth = 1.5 * px;
    ctx.setLineDash(DASH);
    ctx.lineDashOffset = from;
    ctx.beginPath();
    for (let k = -1; k <= 1; k++) {
      ctx.moveTo(x + k * bore * 0.09, from);
      ctx.lineTo(x + k * bore * 0.14, from - length);
    }
    ctx.stroke();
    ctx.setLineDash(NO_DASH);
    ctx.lineDashOffset = 0;
  }

  private drawValve(ctx: CanvasRenderingContext2D, cylinder: Cylinder, side: number, radius: number, lift: number, color: string, theme: Theme, px: number, exhaust: boolean, pose: EnginePose): void {
    const { bore, deck, valve } = this.layout;
    ctx.save();
    ctx.translate(side * valve.x, deck + valve.seatRise);
    ctx.rotate(-side * valve.tiltDeg * DEG);
    // Le ressort reste posé : il se comprime de la levée.
    const springBase = valve.stem * 0.55;
    const retainerY = valve.stem - bore * 0.08;
    const top = retainerY - lift;
    const coils = 6;
    const rad = bore * 0.085;
    if (valve.pneumatic) {
      // Un rappel pneumatique : le cylindre d'azote, posé sur la culasse, que le piston de la soupape comprime en descendant.
      const chamber = (retainerY - springBase) * 0.66;
      ctx.fillStyle = theme.cool;
      ctx.globalAlpha = 0.45;
      ctx.fillRect(-bore * 0.085, springBase, bore * 0.17, top - springBase);
      ctx.globalAlpha = 1;
      ctx.fillStyle = theme.dim;
      ctx.fillRect(-bore * 0.092, springBase, bore * 0.014, chamber);
      ctx.fillRect(bore * 0.078, springBase, bore * 0.014, chamber);
      ctx.fillStyle = theme.text;
      ctx.fillRect(-bore * 0.112, top - (retainerY - springBase) * 0.42, bore * 0.014, (retainerY - springBase) * 0.42);
      ctx.fillRect(bore * 0.098, top - (retainerY - springBase) * 0.42, bore * 0.014, (retainerY - springBase) * 0.42);
    }
    ctx.strokeStyle = theme.dim;
    ctx.lineWidth = 1.1 * px;
    ctx.beginPath();
    if (!valve.pneumatic) ctx.moveTo(-rad, springBase);
    for (let k = 1; k <= coils * 2 && !valve.pneumatic; k++) {
      ctx.lineTo(k % 2 === 0 ? -rad : rad, springBase + ((top - springBase) * k) / (coils * 2));
    }
    ctx.stroke();
    // La soupape.
    ctx.translate(0, -lift);
    ctx.fillStyle = color;
    ctx.beginPath();
    ctx.moveTo(-radius, 0);
    ctx.lineTo(radius, 0);
    ctx.lineTo(radius, bore * 0.02);
    ctx.lineTo(valve.stemRadius, bore * 0.17);
    ctx.lineTo(valve.stemRadius, valve.stem);
    ctx.lineTo(-valve.stemRadius, valve.stem);
    ctx.lineTo(-valve.stemRadius, bore * 0.17);
    ctx.lineTo(-radius, bore * 0.02);
    ctx.closePath();
    ctx.fill();
    // Coupelle et poussoir.
    ctx.fillStyle = theme.lineStrong;
    ctx.fillRect(-bore * 0.095, retainerY, bore * 0.19, bore * 0.018);
    ctx.fillStyle = theme.metal;
    ctx.strokeStyle = theme.text;
    ctx.lineWidth = px;
    if (valve.finger && this.finger) {
      // Le linguet : son axe est fixe, sur la culasse ; son patin suit la queue.
      ctx.save();
      ctx.translate(side * valve.finger.side * valve.finger.arm, valve.stem + lift + bore * 0.004);
      ctx.scale(side * valve.finger.side, 1);
      ctx.rotate(Math.asin(lift / valve.finger.arm));
      ctx.fill(this.finger);
      ctx.stroke(this.finger);
      ctx.restore();
    } else if (!valve.rocker) {
      ctx.beginPath();
      ctx.rect(-bore * 0.105, valve.stem, bore * 0.21, bore * 0.05);
      ctx.fill();
      ctx.stroke();
    }
    ctx.restore();

    const pushrod = valve.pushrod;
    if (pushrod && valve.rocker) {
      // Le poussoir, posé sur la came dans son alésage, puis la tige, jusqu'au patin du culbuteur.
      const angle = exhaust ? pose.rockerEx[cylinder.index] : pose.rockerIn[cylinder.index];
      const share = lift / valve.lift;
      lifterTop(valve, share, this.lifted);
      rockerPad(valve, angle, this.pad);
      const along = pushrod.lifterLength;
      const bottomX = this.lifted[0] - pushrod.axisX * along;
      const bottomY = this.lifted[1] - pushrod.axisY * along;
      ctx.fillStyle = theme.metal;
      ctx.strokeStyle = theme.text;
      ctx.lineWidth = px;
      ctx.beginPath();
      const nx = pushrod.axisY * pushrod.lifterRadius;
      const ny = -pushrod.axisX * pushrod.lifterRadius;
      ctx.moveTo(side * (bottomX + nx), bottomY + ny);
      ctx.lineTo(side * (this.lifted[0] + nx), this.lifted[1] + ny);
      ctx.lineTo(side * (this.lifted[0] - nx), this.lifted[1] - ny);
      ctx.lineTo(side * (bottomX - nx), bottomY - ny);
      ctx.closePath();
      ctx.fill();
      ctx.stroke();
      ctx.strokeStyle = theme.text;
      ctx.lineWidth = pushrod.rodRadius * 2;
      ctx.lineCap = 'round';
      ctx.beginPath();
      ctx.moveTo(side * this.lifted[0], this.lifted[1]);
      ctx.lineTo(side * this.pad[0], this.pad[1]);
      ctx.stroke();
      ctx.strokeStyle = theme.metal;
      ctx.lineWidth = pushrod.rodRadius;
      ctx.stroke();
      ctx.lineCap = 'butt';
    }

    if (valve.rocker && this.rockerPath) {
      // Le culbuteur : dessiné du côté +1, en miroir de l'autre. Il bascule autour de son axe.
      ctx.save();
      ctx.translate(side * valve.rocker.pivotX, valve.rocker.pivotY);
      ctx.scale(side, 1);
      ctx.rotate(-(exhaust ? pose.rockerEx[cylinder.index] : pose.rockerIn[cylinder.index]));
      ctx.fillStyle = theme.raised;
      ctx.strokeStyle = theme.text;
      ctx.lineWidth = px;
      ctx.fill(this.rockerPath);
      ctx.stroke(this.rockerPath);
      ctx.fillStyle = theme.metal;
      ctx.beginPath();
      ctx.arc(0, 0, bore * 0.04, 0, Math.PI * 2);
      ctx.fill();
      ctx.stroke();
      ctx.restore();
    }

    // La came, à sa place sur la culasse, qui tourne à demi-vitesse.
    const camX = side * valve.camX;
    const camY = valve.camY;
    ctx.save();
    ctx.translate(camX, camY);
    // Le bossage est décrit dans le repère de la vue de face : on annule l'inclinaison de la rangée, puis la came tourne.
    ctx.rotate((cylinder.betaDeg - pose.camDeg) * DEG);
    const lobe = (exhaust ? this.lobesEx : this.lobesIn)[cylinder.index];
    ctx.fillStyle = theme.metal;
    ctx.strokeStyle = theme.text;
    ctx.lineWidth = px;
    ctx.fill(lobe);
    ctx.stroke(lobe);
    ctx.fillStyle = theme.bg;
    ctx.beginPath();
    ctx.arc(0, 0, valve.camBase * 0.28, 0, Math.PI * 2);
    ctx.fill();
    ctx.restore();
  }

  private drawManifolds(ctx: CanvasRenderingContext2D, cylinder: Cylinder, pose: EnginePose, theme: Theme, painter: GasPainter, px: number): void {
    const layout = this.layout;
    const { bore, deck } = layout;
    const i = cylinder.index;
    const b = cylinder.betaDeg * DEG;
    const c = Math.cos(b);
    const s = Math.sin(b);
    // Sur un deux-temps, les conduits partent du cylindre, à la hauteur de leurs lumières : voir `portMouth`.
    const ported = layout.twoStroke;
    const W = ported ? ported.mouthX : bore * 1.04;
    const inX = ported ? ported.inletMouthX : W;
    const portY = deck + bore * 0.62;
    const inY = ported ? ported.inletMouthY : portY;
    const exY = ported ? ported.exhaustMouthY : portY;
    const side = cylinder.intakeSide;
    const plenum = plenumPosition(layout);
    const radius = bore * 0.14;
    const carb = layout.carb;
    const multi = carb?.kind === 'multi';
    if (hasOpenStacks(layout)) {
      // Le cornet : un tube droit, sans plénum, qui s'évase à sa bouche.
      this.drawStack(ctx, stackOf(layout, cylinder), theme, px);
    } else {
      // Le conduit d'admission, du plénum à la culasse ; sur un corps par cylindre, jusqu'à son carburateur.
      const ax = side * inX * c + inY * s;
      const ay = -side * inX * s + inY * c;
      const toX = multi ? (layout.banks === 1 ? -bore * 1.7 : ax * (layout.flat ? 1 : 0.72)) : plenum.x;
      const toY = multi ? (layout.banks === 1 ? inY : plenum.y - bore * 0.3) : plenum.y;
      ctx.strokeStyle = theme.cool;
      ctx.globalAlpha = 0.6;
      ctx.lineWidth = radius * 2;
      ctx.lineCap = 'round';
      ctx.beginPath();
      ctx.moveTo(ax, ay);
      ctx.quadraticCurveTo(toX * 0.5 + ax * 0.5, Math.max(ay, toY), toX, toY);
      ctx.stroke();
      ctx.globalAlpha = 1;
      ctx.lineCap = 'butt';
      ctx.fillStyle = theme.raised;
      ctx.strokeStyle = theme.lineStrong;
      ctx.lineWidth = px * 1.2;
      if (multi) {
        if (layout.banks === 1) this.drawVenturi(ctx, toX, toY, -1, 0, pose.throttle, theme, px);
        else this.drawVenturi(ctx, toX, toY, 0, 1, pose.throttle, theme, px);
      } else {
      ctx.beginPath();
      ctx.arc(plenum.x, plenum.y, plenum.radius, 0, Math.PI * 2);
      ctx.fill();
      ctx.stroke();
      if (carb) {
        this.drawVenturi(ctx, plenum.x, plenum.y + plenum.radius * 0.9, 0, 1, pose.throttle, theme, px);
        // Un cône se pose sur le venturi. Soufflé, l'air est déjà passé par le filtre du compresseur.
        if (layout.airFilter === 'cone' && !layout.turbo && !layout.charger) this.drawFilterBody(ctx, plenum.x, plenum.y + plenum.radius * 0.9 + bore * 1.2, bore * 0.55, bore * 0.32, theme, px);
      }
      }
    }
    // Le conduit d'échappement : il prend la couleur du gaz qui y passe, la pièce chauffe avec la ligne.
    const collector = collectorPosition(layout, cylinder.bank);
    const ex = -side * W * c + exY * s;
    const ey = side * W * s + exY * c;
    ctx.strokeStyle = pose.gasLive ? painter.gasStyle(theme, pose.gasT[i], pose.gasBurnt[i]) : theme.metal;
    ctx.lineWidth = bore * 0.26;
    ctx.lineCap = 'round';
    ctx.beginPath();
    ctx.moveTo(ex, ey);
    ctx.quadraticCurveTo((ex + collector.x) / 2 + Math.sign(ex || 1) * bore * 0.1, (ey + collector.y) / 2 + bore * 0.2, collector.x, collector.y);
    ctx.stroke();
    ctx.lineCap = 'butt';
    ctx.fillStyle = theme.raised;
    ctx.strokeStyle = theme.lineStrong;
    ctx.beginPath();
    ctx.arc(collector.x, collector.y, bore * 0.18, 0, Math.PI * 2);
    ctx.fill();
    ctx.stroke();
  }

  /** Un cornet : le tube, et sa bouche qui s'évase. L'air y entre : il garde la couleur de l'admission. */
  private drawStack(ctx: CanvasRenderingContext2D, stack: { from: number[]; to: number[]; radius: number }, theme: Theme, px: number): void {
    const dx = stack.to[0] - stack.from[0];
    const dy = stack.to[1] - stack.from[1];
    const length = Math.hypot(dx, dy) || 1;
    const nx = -dy / length;
    const ny = dx / length;
    const r = stack.radius;
    const flareAt = 0.74;
    const at = (share: number, across: number): [number, number] => [stack.from[0] + dx * share + nx * across, stack.from[1] + dy * share + ny * across];
    ctx.fillStyle = theme.raised;
    ctx.strokeStyle = theme.text;
    ctx.lineWidth = 1.2 * px;
    ctx.beginPath();
    ctx.moveTo(...at(0, r));
    ctx.lineTo(...at(flareAt, r));
    ctx.quadraticCurveTo(...at(0.93, r), ...at(1, r * 1.95));
    ctx.lineTo(...at(1, -r * 1.95));
    ctx.quadraticCurveTo(...at(0.93, -r), ...at(flareAt, -r));
    ctx.lineTo(...at(0, -r));
    ctx.closePath();
    ctx.fill();
    ctx.stroke();
    // L'air qui y passe, dans l'axe.
    ctx.strokeStyle = theme.cool;
    ctx.globalAlpha = 0.6;
    ctx.lineWidth = r * 1.1;
    ctx.beginPath();
    ctx.moveTo(...at(0.02, 0));
    ctx.lineTo(...at(0.98, 0));
    ctx.stroke();
    ctx.globalAlpha = 1;
  }

  /** Où est le filtre d'un moteur sans turbo, vu de face : un peu au-dessus du plénum, côté libre. */
  private filterAt(): { x: number; y: number } {
    const { bore } = this.layout;
    const plenum = plenumPosition(this.layout);
    return { x: plenum.x + (plenum.x < 0 ? -1 : 1) * bore * 0.28, y: plenum.y + bore * 1.05 };
  }

  private drawNaturalFilter(ctx: CanvasRenderingContext2D, painter: GasPainter, theme: Theme, px: number): void {
    const layout = this.layout;
    if (layout.turbo || layout.charger || layout.carb || layout.airFilter === 'stacks') return;
    const { bore } = layout;
    const plenum = plenumPosition(layout);
    const at = this.filterAt();
    ctx.strokeStyle = painter.airStyle(theme, 293, 1.2);
    ctx.lineWidth = bore * 0.2;
    ctx.beginPath();
    ctx.moveTo(plenum.x, plenum.y);
    ctx.lineTo(at.x, at.y - bore * 0.2);
    ctx.stroke();
    this.drawFilterBody(ctx, at.x, at.y, bore * 0.66, bore * 0.34, theme, px);
  }

  /** Le filtre lui-même, sa sortie en bas : la boîte et ses plis, le cône, ou la bouche nue. Même dessin avec ou sans turbo. */
  private drawFilterBody(ctx: CanvasRenderingContext2D, x: number, y: number, hx: number, hy: number, theme: Theme, px: number): void {
    const filter = this.layout.airFilter;
    const { bore } = this.layout;
    ctx.fillStyle = theme.raised;
    ctx.strokeStyle = theme.text;
    ctx.lineWidth = 1.2 * px;
    ctx.beginPath();
    if (filter === 'cone') {
      const base = y - hy;
      const top = y + hy * 1.5;
      ctx.moveTo(x - bore * 0.14, base);
      ctx.lineTo(x - hx * 0.82, base + hy * 0.32);
      ctx.lineTo(x - hx * 0.5, top);
      ctx.lineTo(x + hx * 0.5, top);
      ctx.lineTo(x + hx * 0.82, base + hy * 0.32);
      ctx.lineTo(x + bore * 0.14, base);
      ctx.closePath();
      ctx.fill();
      ctx.stroke();
      ctx.strokeStyle = theme.danger;
      ctx.lineWidth = 0.9 * px;
      ctx.beginPath();
      for (let k = 1; k < 8; k++) {
        const share = -1 + (2 * k) / 8;
        ctx.moveTo(x + share * hx * 0.76, base + hy * 0.42);
        ctx.lineTo(x + share * hx * 0.46, top - hy * 0.06);
      }
      ctx.stroke();
      return;
    }
    if (filter === 'stacks') {
      const base = y - hy;
      ctx.moveTo(x - bore * 0.13, base);
      ctx.quadraticCurveTo(x - bore * 0.14, base + hy * 0.7, x - bore * 0.36, base + hy * 0.95);
      ctx.lineTo(x + bore * 0.36, base + hy * 0.95);
      ctx.quadraticCurveTo(x + bore * 0.14, base + hy * 0.7, x + bore * 0.13, base);
      ctx.closePath();
      ctx.fill();
      ctx.stroke();
      return;
    }
    ctx.rect(x - hx, y - hy, 2 * hx, 2 * hy);
    ctx.fill();
    ctx.stroke();
    // Les plis de l'élément : ceux d'un panneau sport se voient à sa couleur.
    ctx.strokeStyle = filter === 'panel' ? theme.danger : theme.lineStrong;
    ctx.lineWidth = (filter === 'panel' ? 1.1 : 0.75) * px;
    ctx.beginPath();
    for (let k = 1; k < 8; k++) {
      const fx = x - hx + (2 * hx * k) / 8;
      ctx.moveTo(fx, y - hy * 0.7);
      ctx.lineTo(fx, y + hy * 0.7);
    }
    ctx.stroke();
    ctx.fillStyle = theme.metal;
    ctx.fillRect(x - bore * 0.14, y - hy - bore * 0.3, bore * 0.28, bore * 0.16);
  }

  /** Une roue vue de face : ses aubes qui tournent, ou un disque flou quand l'œil ne les suit plus. */
  private drawWheelFront(ctx: CanvasRenderingContext2D, x: number, y: number, r: number, angle: number, blades: number, sweep: number, blur: number, theme: Theme, px: number): void {
    if (blur > 0.02) {
      ctx.globalAlpha = 0.35 * blur;
      ctx.fillStyle = theme.metal;
      ctx.beginPath();
      ctx.arc(x, y, r, 0, Math.PI * 2);
      ctx.fill();
    }
    ctx.globalAlpha = 1 - 0.8 * blur;
    ctx.strokeStyle = theme.text;
    ctx.lineWidth = 1.1 * px;
    ctx.beginPath();
    for (let k = 0; k < blades; k++) {
      const a = angle + (k / blades) * Math.PI * 2;
      ctx.moveTo(x + Math.cos(a) * r * 0.2, y + Math.sin(a) * r * 0.2);
      ctx.lineTo(x + Math.cos(a + sweep) * r, y + Math.sin(a + sweep) * r);
    }
    ctx.stroke();
    ctx.globalAlpha = 1;
  }

  /** Un carter en colimaçon. */
  private volute(ctx: CanvasRenderingContext2D, x: number, y: number, r: number, start: number): void {
    ctx.beginPath();
    for (let k = 0; k <= 24; k++) {
      const a = start + (k / 24) * Math.PI * 2;
      const radius = r * (0.82 + 0.3 * (k / 24));
      if (k === 0) ctx.moveTo(x + Math.cos(a) * radius, y + Math.sin(a) * radius);
      else ctx.lineTo(x + Math.cos(a) * radius, y + Math.sin(a) * radius);
    }
    ctx.closePath();
  }

  /** Vu de face : tout le chemin de l'air. L'arbre, lui, est dans l'axe du regard : voir `drawTurboSide`. */
  private drawTurboFront(ctx: CanvasRenderingContext2D, pose: EnginePose, painter: GasPainter, theme: Theme, px: number): void {
    const chain = this.chain;
    if (!chain) return;
    const { bore } = this.layout;
    const hot = painter.airStyle(theme, pose.compressorOutK, 2);
    const cold = painter.airStyle(theme, pose.coolerOutK, 2);
    const stroke = (from: number[], cx: number, cy: number, to: number[], width: number, color: string) => {
      ctx.strokeStyle = theme.lineStrong;
      ctx.lineCap = 'round';
      ctx.lineWidth = width + 2 * px;
      ctx.beginPath();
      ctx.moveTo(from[0], from[1]);
      ctx.quadraticCurveTo(cx, cy, to[0], to[1]);
      ctx.stroke();
      ctx.strokeStyle = color;
      ctx.lineWidth = width;
      ctx.stroke();
      ctx.lineCap = 'butt';
    };
    // Le tube froid d'abord : il passe derrière le reste.
    const [cx, cy] = chain.cooler;
    const [chx, chy] = chain.coolerSize;
    // Sur deux rangées, il monte du milieu au milieu : la courbe fait le tour du moteur plutôt que de traverser la coupe.
    const coldMidX = chain.coldFrom[0] === 0 ? chain.units[0].side * chain.xMax * 1.85 : chain.coldFrom[0] + Math.sign(chain.coldFrom[0]) * bore * 0.5;
    stroke(chain.coldFrom, coldMidX, (chain.coldFrom[1] + chain.coldTo[1]) * 0.55, chain.coldTo, bore * 0.2, cold);
    // La soupape de décharge, sur le tube froid : un corps et un clapet qui se lève.
    const t = 0.55;
    const qx = (1 - t) * (1 - t) * chain.coldFrom[0] + 2 * t * (1 - t) * coldMidX + t * t * chain.coldTo[0];
    const qy = (1 - t) * (1 - t) * chain.coldFrom[1] + 2 * t * (1 - t) * (chain.coldFrom[1] + chain.coldTo[1]) * 0.55 + t * t * chain.coldTo[1];
    if (this.layout.releaseValve) {
      const dx = Math.sign(qx || 1);
      ctx.fillStyle = theme.raised;
      ctx.strokeStyle = theme.text;
      ctx.lineWidth = px;
      ctx.beginPath();
      ctx.rect(qx + dx * bore * 0.06 - (dx < 0 ? bore * 0.26 : 0), qy - bore * 0.12, bore * 0.26, bore * 0.24);
      ctx.fill();
      ctx.stroke();
      const lift = bore * 0.18 * pose.blowoff;
      ctx.strokeStyle = pose.blowoff > 0.05 ? theme.accent : theme.text;
      ctx.lineWidth = 2 * px;
      ctx.beginPath();
      ctx.moveTo(qx + dx * (bore * 0.34 + lift), qy - bore * 0.14);
      ctx.lineTo(qx + dx * (bore * 0.34 + lift), qy + bore * 0.14);
      ctx.stroke();
    }
    // L'échangeur, sous le moteur : ses ailettes, et la température de l'air qui le traverse, du chaud au froid. Sans lui, les tubes se rejoignent.
    const steps = chain.hasCooler ? 12 : 0;
    const firstSide = chain.units[0].side;
    for (let k = 0; k < steps; k++) {
      const share = k / (steps - 1);
      const T = pose.compressorOutK + (pose.coolerOutK - pose.compressorOutK) * share;
      ctx.fillStyle = painter.airStyle(theme, T, 2);
      const x0 = firstSide > 0 ? cx + chx - ((k + 1) / steps) * 2 * chx : cx - chx + (k / steps) * 2 * chx;
      ctx.fillRect(x0, cy - chy, (2 * chx) / steps + px, 2 * chy);
    }
    if (chain.hasCooler) {
      ctx.strokeStyle = theme.lineStrong;
      ctx.lineWidth = 0.75 * px;
      ctx.beginPath();
      for (let k = 1; k < 18; k++) {
        const fx = cx - chx + (2 * chx * k) / 18;
        ctx.moveTo(fx, cy - chy);
        ctx.lineTo(fx, cy + chy);
      }
      ctx.stroke();
      ctx.strokeStyle = theme.text;
      ctx.lineWidth = 1.2 * px;
      ctx.strokeRect(cx - chx, cy - chy, 2 * chx, 2 * chy);
    }
    for (const unit of chain.units) this.drawUnitFront(ctx, unit, pose, painter, theme, px, stroke, hot);
  }

  private drawUnitFront(ctx: CanvasRenderingContext2D, unit: TurboUnit, pose: EnginePose, painter: GasPainter, theme: Theme, px: number, stroke: (from: number[], cx: number, cy: number, to: number[], width: number, color: string) => void, hot: string): void {
    const { bore } = this.layout;
    const chain = this.chain;
    const feeder = chain && chain.charged ? this.charger : null;
    if (feeder) {
      // Twincharger : le compresseur mécanique a la boîte à air, et souffle dans l'œil du turbo.
      const toward = Math.sign(unit.x - feeder.x) || 1;
      const from = feeder.volumetric ? [feeder.x + toward * feeder.halfX, feeder.y] : feeder.outFrom;
      stroke(from, (from[0] + unit.x) / 2, Math.max(from[1], unit.y) + bore * 0.4, [unit.x, unit.y + unit.compressorHousing * 0.2], bore * 0.18, painter.airStyle(theme, pose.compressorOutK, 1.4));
    } else {
      // La boîte à air et son conduit, avec le débitmètre.
      const [ax, ay] = unit.airbox;
      const [ahx, ahy] = unit.airboxSize;
      const fresh = painter.airStyle(theme, 293, 1.2);
      stroke([ax, ay - ahy], unit.x + unit.side * bore * 0.6, unit.y + bore * 0.6, [unit.x, unit.y + unit.compressorHousing * 0.2], bore * 0.18, fresh);
      this.drawFilterBody(ctx, ax, ay, ahx, ahy, theme, px);
    }
    // Le tube chaud, jusqu'à l'échangeur.
    stroke(unit.hotFrom, unit.hotFrom[0] + unit.side * bore * 0.2, unit.hotTo[1], unit.hotTo, bore * 0.2, hot);
    // Déporté, le tube d'échappement descend du collecteur à la turbine.
    if (unit.feedRun.length > 0) {
      const from = unit.feedRun[0];
      const to = unit.feedRun[unit.feedRun.length - 1];
      stroke(from, to[0], (from[1] + to[1]) / 2, to, bore * 0.26, mix(theme.raised, heatColors(550).fill, pose.gasLive ? 0.75 : 0.4));
    }
    // Le compresseur, derrière la turbine sur le même arbre : on voit sa volute dépasser.
    const blur = pose.turbineBlur;
    ctx.fillStyle = hot;
    ctx.strokeStyle = theme.text;
    ctx.lineWidth = 1.2 * px;
    this.volute(ctx, unit.x, unit.y, unit.compressorHousing * 1.12, 1.2);
    ctx.fill();
    ctx.stroke();
    // La turbine et sa volute, qui rougit avec la ligne. Sa roue est devant dans cette vue.
    ctx.fillStyle = theme.raised;
    ctx.beginPath();
    ctx.arc(unit.x, unit.y, unit.turbineHousing * 0.96, 0, Math.PI * 2);
    ctx.fill();
    ctx.strokeStyle = theme.text;
    ctx.stroke();
    this.drawWheelFront(ctx, unit.x, unit.y, unit.turbineWheel, unit.shaft === 1 ? pose.turbine2Angle : pose.turbineAngle, 9, 0.5, blur, theme, px);
    if (chain && chain.vanes) {
      // Les aubes autour de la roue : couchées fermées, dressées vers l'axe grandes ouvertes. Pas de wastegate.
      const open = Math.min(Math.max(unit.shaft === 1 ? pose.vane2 : pose.vane, 0), 1);
      const tilt = (1 - open) * 1.35;
      const r = unit.turbineHousing * 0.8;
      const length = bore * 0.16;
      ctx.strokeStyle = theme.text;
      ctx.lineWidth = 1.6 * px;
      ctx.beginPath();
      for (let k = 0; k < 10; k++) {
        const a = (k / 10) * Math.PI * 2;
        const vx = unit.x + Math.cos(a) * r;
        const vy = unit.y + Math.sin(a) * r;
        ctx.moveTo(vx, vy);
        ctx.lineTo(vx - Math.cos(a + tilt) * length, vy - Math.sin(a + tilt) * length);
      }
      ctx.stroke();
      return;
    }
    // L'actionneur de la wastegate : sa tige sort selon l'ouverture réelle.
    const [wx, wy] = unit.actuator;
    const gate = unit.shaft === 1 ? pose.wastegate2 : pose.wastegate;
    const out = bore * 0.2 * gate;
    ctx.fillStyle = theme.metal;
    ctx.strokeStyle = theme.text;
    ctx.lineWidth = px;
    ctx.beginPath();
    ctx.arc(wx, wy, bore * 0.13, 0, Math.PI * 2);
    ctx.fill();
    ctx.stroke();
    ctx.lineWidth = 1.5 * px;
    ctx.strokeStyle = gate > 0.05 ? theme.accent : theme.text;
    ctx.beginPath();
    ctx.moveTo(wx, wy - bore * 0.13);
    ctx.lineTo(wx - unit.side * bore * 0.08, wy - bore * 0.3 - out);
    ctx.stroke();
  }

  /** Vu de côté : l'arbre et ses deux roues, l'une à côté de l'autre. */
  private drawTurboSide(ctx: CanvasRenderingContext2D, pose: EnginePose, painter: GasPainter, theme: Theme, px: number): void {
    const chain = this.chain;
    if (!chain) return;
    const { bore } = this.layout;
    const unit = chain.units[0];
    // Dans cette coupe, le turbo cacherait les cylindres : il est dessiné plus bas, dans le prolongement de l'échangeur.
    const y = chain.cooler[1];
    const hot = painter.airStyle(theme, pose.compressorOutK, 2);
    const cold = painter.airStyle(theme, pose.coolerOutK, 2);
    // Déporté, le tube d'échappement part de sous le moteur et arrive sur la volute. Replié, ses deux traits disent qu'il est plus long que dessiné.
    if (chain.extraMm > 0) {
      const high = y + unit.turbineHousing + bore * 0.3;
      const start = this.layout.rearZ + bore * 0.3;
      ctx.lineCap = 'round';
      ctx.strokeStyle = theme.lineStrong;
      ctx.lineWidth = bore * 0.26 + 2 * px;
      const feed = () => {
        ctx.beginPath();
        ctx.moveTo(start, high + bore * 0.45);
        ctx.lineTo(start, high);
        ctx.lineTo(unit.sideZ, high);
        ctx.lineTo(unit.sideZ, y + unit.turbineHousing);
        ctx.stroke();
      };
      feed();
      ctx.strokeStyle = mix(theme.raised, heatColors(550).fill, pose.gasLive ? 0.75 : 0.4);
      ctx.lineWidth = bore * 0.26;
      feed();
      ctx.lineCap = 'butt';
      if (chain.sideFolded) {
        const middle = (start + unit.sideZ) / 2;
        const half = bore * 0.26;
        ctx.fillStyle = theme.surface;
        ctx.fillRect(middle - bore * 0.07, high - half, bore * 0.14, 2 * half);
        ctx.strokeStyle = theme.text;
        ctx.lineWidth = 1.2 * px;
        ctx.beginPath();
        for (const at of [middle - bore * 0.07, middle + bore * 0.07]) {
          ctx.moveTo(at - bore * 0.06, high - half);
          ctx.lineTo(at + bore * 0.06, high + half);
        }
        ctx.stroke();
      }
    }
    // Le tube chaud longe le moteur jusqu'à l'échangeur, à l'avant.
    const [, coolerY, coolerZ] = chain.cooler;
    const [, coolerHalfY, coolerHalfZ] = chain.coolerSize;
    ctx.lineCap = 'round';
    ctx.lineWidth = bore * 0.18;
    ctx.strokeStyle = hot;
    ctx.beginPath();
    ctx.moveTo(unit.sideCompressorZ + bore * 0.24, y);
    ctx.lineTo(chain.hasCooler ? coolerZ - coolerHalfZ : coolerZ, y);
    ctx.stroke();
    ctx.lineCap = 'butt';
    // L'échangeur, vu sur la tranche, et le tube froid qui remonte. Sans échangeur, le tube chaud tourne là et remonte seul.
    if (chain.hasCooler) {
      ctx.fillStyle = cold;
      ctx.strokeStyle = theme.text;
      ctx.lineWidth = 1.2 * px;
      ctx.fillRect(coolerZ - coolerHalfZ, coolerY - coolerHalfY, 2 * coolerHalfZ, 2 * coolerHalfY);
      ctx.strokeRect(coolerZ - coolerHalfZ, coolerY - coolerHalfY, 2 * coolerHalfZ, 2 * coolerHalfY);
    }
    ctx.strokeStyle = cold;
    ctx.lineWidth = bore * 0.18;
    ctx.beginPath();
    ctx.moveTo(coolerZ, chain.hasCooler ? coolerY + coolerHalfY : coolerY);
    ctx.lineTo(coolerZ, this.layout.deck + bore * 1.2);
    ctx.stroke();
    for (let u = 0; u < chain.units.length; u++) {
      // Sur un V, le second turbo est derrière le premier dans cette coupe ; sur un collecteur coupé, il est plus en avant.
      if (u > 0 && !chain.split) break;
      this.drawShaftSide(ctx, chain.units[u], y, pose, hot, theme, px);
    }
  }

  /** Un arbre vu de côté : le palier, les deux carters en coupe, et les aubes qui passent. */
  private drawShaftSide(ctx: CanvasRenderingContext2D, unit: TurboUnit, y: number, pose: EnginePose, hot: string, theme: Theme, px: number): void {
    const { bore } = this.layout;
    // L'arbre : il traverse le palier, avec une roue à chaque bout.
    ctx.fillStyle = theme.metal;
    ctx.strokeStyle = theme.text;
    ctx.lineWidth = px;
    ctx.fillRect(unit.sideZ, y - bore * 0.04, unit.sideCompressorZ - unit.sideZ, bore * 0.08);
    ctx.strokeRect(unit.sideZ, y - bore * 0.04, unit.sideCompressorZ - unit.sideZ, bore * 0.08);
    ctx.fillStyle = theme.raised;
    ctx.fillRect(unit.sideZ + bore * 0.26, y - bore * 0.18, unit.sideCompressorZ - unit.sideZ - bore * 0.52, bore * 0.36);
    ctx.strokeRect(unit.sideZ + bore * 0.26, y - bore * 0.18, unit.sideCompressorZ - unit.sideZ - bore * 0.52, bore * 0.36);
    // Les carters, en coupe : chaud du côté turbine, de la couleur de l'air du côté compresseur.
    ctx.fillStyle = mix(theme.raised, heatColors(550).fill, Math.min(1, pose.gasLive ? 0.75 : 0.4));
    ctx.beginPath();
    ctx.rect(unit.sideZ - bore * 0.24, y - unit.turbineHousing, bore * 0.48, 2 * unit.turbineHousing);
    ctx.fill();
    ctx.stroke();
    ctx.fillStyle = hot;
    ctx.beginPath();
    ctx.rect(unit.sideCompressorZ - bore * 0.24, y - unit.compressorHousing, bore * 0.48, 2 * unit.compressorHousing);
    ctx.fill();
    ctx.stroke();
    // Vue de côté, on voit passer les aubes : leur hauteur apparente suit l'angle réel de l'arbre.
    ctx.strokeStyle = theme.text;
    ctx.globalAlpha = 1 - 0.8 * pose.turbineBlur;
    ctx.lineWidth = 1.1 * px;
    ctx.beginPath();
    const angle = unit.shaft === 1 ? pose.turbine2Angle : pose.turbineAngle;
    for (let k = 0; k < 5; k++) {
      const a = angle + (k / 5) * Math.PI;
      const h1 = Math.cos(a) * unit.turbineWheel;
      const h2 = Math.cos(a) * unit.compressorWheel;
      ctx.moveTo(unit.sideZ - bore * 0.14, y + h1);
      ctx.lineTo(unit.sideZ + bore * 0.14, y + h1 * 0.5);
      ctx.moveTo(unit.sideCompressorZ + bore * 0.14, y + h2 * 0.5);
      ctx.lineTo(unit.sideCompressorZ - bore * 0.14, y + h2);
    }
    ctx.stroke();
    ctx.globalAlpha = 1;
  }

  /** Ce que le visiteur peut lire : les noms, seulement si on les lui demande. */
  /** Vu de face : la courroie depuis le vilebrequin, le carter et ce qui tourne dedans, la boîte à air et son conduit. */
  private drawChargerFront(ctx: CanvasRenderingContext2D, pose: EnginePose, painter: GasPainter, theme: Theme, px: number): void {
    const unit = this.charger;
    if (!unit) return;
    const { bore } = this.layout;
    // La courroie : les deux tangentes extérieures aux poulies.
    const dx = unit.pulleyX;
    const dy = unit.pulleyY;
    const distance = Math.hypot(dx, dy);
    const base = Math.atan2(dy, dx);
    const open = Math.acos(Math.min(Math.max((unit.crankPulley - unit.pulleyRadius) / distance, -1), 1));
    ctx.strokeStyle = theme.text;
    ctx.lineWidth = bore * 0.05;
    ctx.beginPath();
    for (const side of [-1, 1]) {
      const a = base + side * open;
      ctx.moveTo(Math.cos(a) * unit.crankPulley, Math.sin(a) * unit.crankPulley);
      ctx.lineTo(dx + Math.cos(a) * unit.pulleyRadius, dy + Math.sin(a) * unit.pulleyRadius);
    }
    ctx.stroke();
    ctx.beginPath();
    ctx.arc(0, 0, unit.crankPulley, 0, Math.PI * 2);
    ctx.lineWidth = bore * 0.03;
    ctx.stroke();

    // La boîte à air, et son conduit.
    const fresh = painter.airStyle(theme, 293, 1.2);
    const hot = painter.airStyle(theme, pose.compressorOutK, 1.6);
    const [ax, ay] = unit.airbox;
    const [ahx, ahy] = unit.airboxSize;
    const eyeY = unit.volumetric ? unit.y + unit.halfY : unit.y;
    ctx.strokeStyle = fresh;
    ctx.lineCap = 'round';
    ctx.lineWidth = bore * 0.2;
    ctx.beginPath();
    ctx.moveTo(ax, ay - ahy);
    ctx.lineTo(unit.x, eyeY);
    ctx.stroke();
    ctx.lineCap = 'butt';
    this.drawFilterBody(ctx, ax, ay, ahx, ahy, theme, px);
    ctx.fillStyle = theme.raised;
    ctx.strokeStyle = theme.text;
    ctx.lineWidth = 1.2 * px;

    if (unit.volumetric) {
      ctx.fillStyle = hot;
      ctx.beginPath();
      ctx.roundRect(unit.x - unit.halfX, unit.y - unit.halfY, 2 * unit.halfX, 2 * unit.halfY, bore * 0.1);
      ctx.fill();
      ctx.stroke();
      const rotor = (cx: number, lobes: number, angle: number) => {
        const outline = lobes === 3 ? this.lobesThree(unit) : this.lobesFive(unit);
        ctx.save();
        ctx.translate(cx, unit.y);
        ctx.rotate(angle);
        ctx.fillStyle = theme.metal;
        ctx.fill(outline);
        ctx.strokeStyle = theme.text;
        ctx.lineWidth = px;
        ctx.stroke(outline);
        ctx.restore();
      };
      rotor(unit.x - unit.rotorSpacing, unit.lobesA, pose.chargerAngle);
      rotor(unit.x + unit.rotorSpacing, unit.lobesB, -pose.chargerAngle * (unit.lobesA / unit.lobesB));
    } else {
      // De la volute au papillon, et la roue. Sur un twincharger, l'air va au turbo : voir `drawUnitFront`.
      if (!this.layout.turbo) {
        ctx.strokeStyle = hot;
        ctx.lineCap = 'round';
        ctx.lineWidth = bore * 0.2;
        ctx.beginPath();
        ctx.moveTo(unit.outFrom[0], unit.outFrom[1]);
        ctx.lineTo(unit.outTo[0], unit.outTo[1]);
        ctx.stroke();
        ctx.lineCap = 'butt';
      }
      ctx.fillStyle = hot;
      ctx.strokeStyle = theme.text;
      ctx.lineWidth = 1.2 * px;
      ctx.beginPath();
      ctx.arc(unit.x, unit.y, unit.halfX, 0, Math.PI * 2);
      ctx.fill();
      ctx.stroke();
      this.drawWheelFront(ctx, unit.x, unit.y, unit.wheelRadius, pose.chargerAngle, 11, -0.55, pose.turbineBlur, theme, px);
    }
    // La poulie, devant.
    ctx.fillStyle = theme.raised;
    ctx.strokeStyle = theme.text;
    ctx.lineWidth = 1.2 * px;
    ctx.beginPath();
    ctx.arc(unit.pulleyX, unit.pulleyY, unit.pulleyRadius, 0, Math.PI * 2);
    ctx.fill();
    ctx.stroke();
    ctx.beginPath();
    for (let k = 0; k < 3; k++) {
      const a = pose.chargerAngle + (k / 3) * Math.PI * 2;
      ctx.moveTo(unit.pulleyX, unit.pulleyY);
      ctx.lineTo(unit.pulleyX + Math.cos(a) * unit.pulleyRadius, unit.pulleyY + Math.sin(a) * unit.pulleyRadius);
    }
    ctx.stroke();
    // L'embrayage électromagnétique d'un twincharger : sa bobine, en couleur quand elle tient les rotors.
    if (this.layout.twincharger) {
      ctx.strokeStyle = pose.chargerClutch ? theme.accent : theme.text;
      ctx.lineWidth = (pose.chargerClutch ? 2.5 : 1.2) * px;
      ctx.beginPath();
      ctx.arc(unit.pulleyX, unit.pulleyY, unit.pulleyRadius * 0.6, 0, Math.PI * 2);
      ctx.stroke();
    }
  }

  private lobeCache: { three: Path2D | null; five: Path2D | null } = { three: null, five: null };

  private lobesThree(unit: ChargerUnit): Path2D {
    return (this.lobeCache.three ??= this.lobePath(3, unit.rotorRadius));
  }

  private lobesFive(unit: ChargerUnit): Path2D {
    return (this.lobeCache.five ??= this.lobePath(5, unit.rotorRadius * 0.92));
  }

  private lobePath(lobes: number, radius: number): Path2D {
    const path = new Path2D();
    lobedOutline(lobes, radius).forEach(([x, y], k) => (k === 0 ? path.moveTo(x, y) : path.lineTo(x, y)));
    path.closePath();
    return path;
  }

  /** Dans cette coupe, le carter cacherait la culasse : il est dessiné au-dessus d'elle. */
  private chargerSideY(unit: ChargerUnit): number {
    return this.layout.deck + this.layout.bore * 2.08 + unit.halfY;
  }

  /** Vu de côté : le carter, et sa poulie devant le moteur, reliée à celle du vilebrequin. */
  private drawChargerSide(ctx: CanvasRenderingContext2D, pose: EnginePose, painter: GasPainter, theme: Theme, px: number): void {
    const placed = this.charger;
    if (!placed) return;
    const { bore } = this.layout;
    const hot = painter.airStyle(theme, pose.compressorOutK, 1.6);
    const y = this.chargerSideY(placed);
    const unit = { ...placed, y, pulleyY: y };
    // La courroie, et l'arbre jusqu'à sa poulie.
    ctx.strokeStyle = theme.text;
    ctx.lineWidth = bore * 0.05;
    ctx.beginPath();
    ctx.moveTo(unit.beltZ, unit.pulleyY);
    ctx.lineTo(unit.beltZ, 0);
    ctx.moveTo(unit.z + unit.halfZ, unit.pulleyY);
    ctx.lineTo(unit.beltZ, unit.pulleyY);
    ctx.stroke();
    ctx.fillStyle = theme.raised;
    ctx.strokeStyle = theme.text;
    ctx.lineWidth = 1.2 * px;
    ctx.fillRect(unit.beltZ - bore * 0.08, unit.pulleyY - unit.pulleyRadius, bore * 0.16, 2 * unit.pulleyRadius);
    ctx.strokeRect(unit.beltZ - bore * 0.08, unit.pulleyY - unit.pulleyRadius, bore * 0.16, 2 * unit.pulleyRadius);
    ctx.fillStyle = hot;
    ctx.fillRect(unit.z - unit.halfZ, unit.y - unit.halfY, 2 * unit.halfZ, 2 * unit.halfY);
    ctx.strokeRect(unit.z - unit.halfZ, unit.y - unit.halfY, 2 * unit.halfZ, 2 * unit.halfY);
    if (unit.volumetric) {
      // L'hélice qui défile : ce qu'on voit de rotors qui tournent, le long de leur axe.
      ctx.strokeStyle = theme.text;
      ctx.lineWidth = px;
      const pitch = (2 * unit.halfZ) / 5;
      const shift = (((pose.chargerAngle / (Math.PI * 2)) % 1) + 1) % 1;
      ctx.beginPath();
      for (let k = -1; k < 5; k++) {
        const from = unit.z - unit.halfZ + (k + shift) * pitch;
        const a = Math.max(from, unit.z - unit.halfZ);
        const b = Math.min(from + pitch * 0.8, unit.z + unit.halfZ);
        if (b <= a) continue;
        ctx.moveTo(a, unit.y - unit.halfY * 0.75);
        ctx.lineTo(b, unit.y + unit.halfY * 0.75);
      }
      ctx.stroke();
    }
  }

  private labelTurboFront(ctx: CanvasRenderingContext2D, labels: Labels2D, at: (text: string, x: number, y: number) => void): void {
    const chain = this.chain;
    if (!chain) return;
    const { bore } = this.layout;
    const unit = chain.units[0];
    ctx.textAlign = 'center';
    if (labels.intercooler && chain.hasCooler) at(labels.intercooler, chain.cooler[0], chain.cooler[1] - chain.coolerSize[1] - bore * 0.02);
    if (labels.airbox) at(labels.airbox, unit.airbox[0], unit.airbox[1] + unit.airboxSize[1] + bore * 0.08);
    if (labels.turbine) at(labels.turbine, unit.x, unit.y + bore * 0.02);
    if (labels.chargeHot) at(labels.chargeHot, unit.hotTo[0] + unit.side * bore * 0.2, unit.hotTo[1] + bore * 1.1);
    if (labels.chargeCold) at(labels.chargeCold, (chain.coldFrom[0] + chain.coldTo[0]) * 0.28, (chain.coldFrom[1] + chain.coldTo[1]) * 0.28);
  }

  private labelTurboSide(ctx: CanvasRenderingContext2D, labels: Labels2D, at: (text: string, z: number, y: number) => void): void {
    const chain = this.chain;
    if (!chain) return;
    const { bore } = this.layout;
    const unit = chain.units[0];
    const y = chain.cooler[1];
    ctx.textAlign = 'center';
    if (labels.shaft) at(labels.shaft, (unit.sideZ + unit.sideCompressorZ) / 2, y + bore * 0.26);
    if (labels.compressor) at(labels.compressor, unit.sideCompressorZ + bore * 0.3, y - unit.compressorHousing - bore * 0.22);
    if (labels.turbine) at(labels.turbine, unit.sideZ, y - unit.turbineHousing - bore * 0.22);
    ctx.textAlign = 'right';
    if (labels.intercooler && chain.hasCooler) at(labels.intercooler, chain.cooler[2] - chain.coolerSize[2] - bore * 0.08, chain.cooler[1] + chain.coolerSize[1] * 0.6);
    ctx.textAlign = 'center';
  }

  // ── La coupe le long du vilebrequin ──

  private drawSide(ctx: CanvasRenderingContext2D, x: number, y: number, w: number, h: number, pose: EnginePose, painter: GasPainter, theme: Theme, labels: Labels2D): void {
    const layout = this.layout;
    const { bore, deck, valve, ring } = layout;
    const flat = layout.flat;
    const parts = this.race;
    const race = parts ? parts.sideBounds() : null;
    const zMin = race ? race.zMin : Math.min(ring.z - bore * 0.5, this.chain ? this.chain.sideZMin : Infinity);
    // L'échangeur est devant la poulie : la coupe s'allonge pour lui.
    const zMax = race ? race.zMax : this.chain ? this.chain.zMax : this.charger ? this.charger.zMax : layout.pulleyZ + bore * 0.2;
    const ported = layout.twoStroke;
    // Un deux-temps n'a que sa plaque de culasse et sa bougie au-dessus du cylindre.
    const top = race ? race.top : this.charger ? this.chargerSideY(this.charger) + this.charger.halfY + bore * 0.3 : deck + bore * (ported ? 1.35 : 2.0);
    const bottom = race ? race.bottom : Math.min(flat ? -top : Math.min(-ring.radius, -(layout.crank * 1.25 + bore * 1.0)), this.chain ? this.chain.yMin : 0);
    const scale = Math.min(w / (zMax - zMin), h / (top - bottom), race ? Math.min(w / SIDE_SPAN_MM, h / FRONT_SPAN_MM) : Infinity);
    // Sur un turbo, la coupe n'est plus symétrique : le zéro se place depuis l'arrière.
    const ox = this.chain || this.charger ? x + (w - (zMax - zMin) * scale) / 2 - zMin * scale : x + (w - (zMax - zMin) * scale) / 2 + zMax * scale;
    const oy = y + (h - (top - bottom) * scale) / 2 + top * scale;
    const px = 1 / scale;
    // L'avant à droite, côté distribution : u = z.
    ctx.save();
    ctx.beginPath();
    ctx.rect(x, y, w, h);
    ctx.clip();
    ctx.translate(ox, oy);
    ctx.scale(scale, -scale);
    const hatch = this.pattern(ctx, theme);

    const uBlockFront = parts ? parts.race.block.z1 : layout.frontZ + bore * 0.06;
    const uBlockRear = parts ? parts.race.block.z0 : layout.rearZ - bore * 0.04;
    if (parts) parts.sideBehind(ctx, theme, px, hatch);
    for (const bank of this.bankList) {
      const sign = flat && bank === 1 ? -1 : 1;
      const cylinders = layout.byBank[bank];
      ctx.save();
      ctx.scale(1, sign);
      // Le bloc et la culasse, coupés dans le plan de la rangée.
      const headHeight = ported || parts ? valve.headTop - deck : bore * 1.0;
      const coverHeight = parts ? valve.coverTop - valve.headTop : bore * 0.75;
      ctx.fillStyle = hatch;
      ctx.fillRect(uBlockRear, deck, uBlockFront - uBlockRear, headHeight);
      ctx.strokeStyle = theme.lineStrong;
      ctx.lineWidth = 1.5 * px;
      ctx.strokeRect(uBlockRear, deck, uBlockFront - uBlockRear, headHeight);
      const linerBottom = deck - layout.stroke - layout.pistonTop - layout.pistonBottom - bore * 0.02;
      ctx.fillStyle = theme.surface;
      ctx.fillRect(uBlockRear, linerBottom, uBlockFront - uBlockRear, deck - linerBottom);
      ctx.strokeRect(uBlockRear, linerBottom, uBlockFront - uBlockRear, deck - linerBottom);
      if (ported) {
        for (const cylinder of cylinders) this.drawSideTwoStroke(ctx, cylinder, pose, painter, theme, hatch, px, linerBottom);
        ctx.restore();
        continue;
      }
      // Le couvre-culasse.
      ctx.fillStyle = theme.surface;
      ctx.globalAlpha = 0.5;
      ctx.fillRect(uBlockRear, deck + headHeight, uBlockFront - uBlockRear, coverHeight);
      ctx.globalAlpha = 1;
      ctx.lineWidth = px;
      ctx.strokeRect(uBlockRear, deck + headHeight, uBlockFront - uBlockRear, coverHeight);
      // L'arbre à cames : un trait, ses bossages.
      ctx.fillStyle = theme.metal;
      ctx.fillRect(uBlockRear, valve.camY - valve.camBase * 0.35, uBlockFront + bore * 0.22 - uBlockRear, valve.camBase * 0.7);
      for (const cylinder of cylinders) this.drawSideCylinder(ctx, cylinder, pose, painter, theme, hatch, px, linerBottom);
      ctx.restore();
    }

    // ── Le vilebrequin vu de côté ──
    const r = layout.crank;
    const axisRef = flat ? 90 : layout.byBank[0][0].betaDeg;
    const crankAngle = pose.crankDeg - axisRef;
    const points = this.webPoints;
    ctx.fillStyle = theme.metal;
    ctx.strokeStyle = theme.text;
    ctx.lineWidth = px;
    for (const main of layout.mains) {
      ctx.fillRect(main.z - main.width / 2 - 1, -layout.mainRadius, main.width + 2, layout.mainRadius * 2);
      ctx.strokeRect(main.z - main.width / 2 - 1, -layout.mainRadius, main.width + 2, layout.mainRadius * 2);
    }
    const webFill = theme.raised;
    for (const item of layout.throws) {
      const front = item.pins[0];
      const rear = item.pins[item.pins.length - 1];
      for (let k = 0; k < 2; k++) {
        const deg = (k === 0 ? front.deg : rear.deg) + crankAngle;
        const u = k === 0 ? item.zFront - layout.webWidth : item.zRear;
        const a = deg * DEG;
        const cos = Math.cos(a);
        const sin = Math.sin(a);
        let lo = Infinity;
        let hi = -Infinity;
        // La hauteur vue de côté : le contour tourné, projeté sur l'axe de la rangée.
        for (let p = 0; p < points.length; p++) {
          const v = points[p][1] * cos - points[p][0] * sin;
          if (v < lo) lo = v;
          if (v > hi) hi = v;
        }
        ctx.fillStyle = webFill;
        ctx.fillRect(u, lo, layout.webWidth, hi - lo);
        ctx.strokeRect(u, lo, layout.webWidth, hi - lo);
      }
      for (const pin of item.pins) {
        const v = r * Math.cos((pin.deg + crankAngle) * DEG);
        ctx.fillStyle = theme.metal;
        ctx.fillRect(pin.z - pin.width / 2, v - layout.pinRadius, pin.width, layout.pinRadius * 2);
        ctx.strokeRect(pin.z - pin.width / 2, v - layout.pinRadius, pin.width, layout.pinRadius * 2);
      }
    }
    // Le nez, le pignon, le damper.
    if (parts) parts.sideAhead(ctx, pose, painter, theme, px);
    ctx.fillStyle = theme.metal;
    if (!parts) ctx.fillRect(layout.frontZ, -bore * 0.17, layout.pulleyZ + bore * 0.1 - layout.frontZ, bore * 0.34);
    if (!parts || (parts.race.timing.length === 0 && !ported)) for (const z of layout.sprocket.z) ctx.fillRect(z - bore * 0.045, -layout.sprocket.crankRadius, bore * 0.09, layout.sprocket.crankRadius * 2);
    if (!parts) {
      ctx.fillStyle = theme.raised;
      ctx.fillRect(layout.pulleyZ - bore * 0.13, -bore * 0.72, bore * 0.26, bore * 1.44);
      ctx.strokeRect(layout.pulleyZ - bore * 0.13, -bore * 0.72, bore * 0.26, bore * 1.44);
    }
    // La chaîne, du pignon de vilebrequin à celui de la came. Ses maillons avancent avec le moteur. Un deux-temps n'en a pas, ni une monoplace.
    if (!ported && !(parts && parts.race.timing.length > 0)) {
      const sprocketZ = layout.sprocket.z[0];
      ctx.strokeStyle = theme.text;
      ctx.lineWidth = bore * 0.03;
      ctx.setLineDash(this.chainDash);
      ctx.lineDashOffset = (pose.chainTurns * Math.PI * 2 * layout.sprocket.crankRadius) % (bore * 0.16);
      const signs = this.signList;
      for (const s of signs) {
        ctx.beginPath();
        ctx.moveTo(sprocketZ, s * layout.sprocket.crankRadius);
        ctx.lineTo(sprocketZ, s * (valve.camY + layout.sprocket.camRadius));
        ctx.stroke();
        ctx.beginPath();
        ctx.moveTo(sprocketZ, s * -layout.sprocket.crankRadius);
        ctx.lineTo(sprocketZ, s * (valve.camY - layout.sprocket.camRadius));
        ctx.stroke();
      }
      ctx.setLineDash(NO_DASH);
      ctx.lineDashOffset = 0;
      ctx.fillStyle = theme.metal;
      for (const s of signs) {
        const cy = s * valve.camY;
        ctx.fillRect(sprocketZ - bore * 0.045, cy - layout.sprocket.camRadius, bore * 0.09, layout.sprocket.camRadius * 2);
      }
    }

    if (parts) {
      ctx.restore();
      if (labels.parts) this.labelRace(ctx, labels.raceSide, ox, oy, scale, theme);
      this.scaleBar(ctx, x + w - 100 * scale - 8, y, w, h, scale, theme, labels);
      return;
    }

    // ── Le volant et le démarreur ──
    const thick = bore * 0.32;
    const face = ring.z - ring.width / 2;
    ctx.fillStyle = theme.metal;
    ctx.fillRect(face - thick + ring.width, -ring.radius + 2, thick, ring.radius * 2 - 4);
    ctx.fillStyle = theme.lineStrong;
    ctx.fillRect(face, -ring.radius - 2, ring.width, ring.radius * 2 + 4);
    // Les dents qui défilent, sur la tranche.
    const module = (ring.radius * 2) / ring.teeth;
    ctx.strokeStyle = theme.bg;
    ctx.lineWidth = px;
    ctx.beginPath();
    const shift = (pose.crankDeg * DEG * ring.radius) % module;
    const shownStep = module < 3 * px ? module * 2 : module;
    for (let v = -ring.radius + (shift % shownStep); v < ring.radius; v += shownStep) {
      ctx.moveTo(face, v);
      ctx.lineTo(face + ring.width, v);
    }
    ctx.stroke();
    ctx.fillStyle = theme.metal;
    ctx.fillRect(layout.rearZ - 1, -layout.mainRadius * 1.25, face + ring.width - layout.rearZ + 1, layout.mainRadius * 2.5);
    if (layout.dualMass) {
      const z2 = face - thick - bore * 0.26;
      ctx.fillStyle = theme.raised;
      ctx.fillRect(z2 - bore * 0.11, -ring.radius * 0.85, bore * 0.22, ring.radius * 1.7);
      ctx.strokeStyle = theme.lineStrong;
      ctx.strokeRect(z2 - bore * 0.11, -ring.radius * 0.85, bore * 0.22, ring.radius * 1.7);
      // Les ressorts en arc entre les deux masses.
      ctx.strokeStyle = theme.accent;
      ctx.lineWidth = 1.5 * px;
      ctx.beginPath();
      for (let k = 0; k <= 8; k++) {
        const u = z2 + bore * 0.11 + (k % 2) * bore * 0.1;
        const v = ring.radius * 0.72 - k * bore * 0.04;
        if (k === 0) ctx.moveTo(u, v);
        else ctx.lineTo(u, v);
      }
      ctx.stroke();
    }
    // Le pignon, qui entre dans la couronne, et le corps du démarreur devant lui.
    const starterV = -ring.radius - layout.pinion.radius;
    const pinionZ = ring.z + bore * 0.22 * (1 - pose.starter);
    ctx.fillStyle = theme.raised;
    ctx.fillRect(ring.z + bore * 0.34, starterV - bore * 0.32, bore * 1.4, bore * 0.64);
    ctx.strokeStyle = theme.lineStrong;
    ctx.lineWidth = px;
    ctx.strokeRect(ring.z + bore * 0.34, starterV - bore * 0.32, bore * 1.4, bore * 0.64);
    ctx.fillStyle = pose.starter > 0.5 ? theme.accent : theme.metal;
    ctx.fillRect(pinionZ - ring.width * 0.55, starterV - layout.pinion.radius, ring.width * 1.1, layout.pinion.radius * 2);

    if (ported && !flat) {
      // Le carter d'un deux-temps : fermé, sans huile, une chambre par cylindre, que séparent les paliers. Il est plein du mélange qu'il pompe.
      const caseBottom = -ported.caseRadius;
      const caseTop = ported.ductBottom;
      ctx.fillStyle = theme.bg;
      ctx.fillRect(uBlockRear, caseBottom, uBlockFront - uBlockRear, caseTop - caseBottom);
      ctx.fillStyle = theme.cool;
      ctx.globalAlpha = 0.14;
      ctx.fillRect(uBlockRear, caseBottom, uBlockFront - uBlockRear, caseTop - caseBottom);
      ctx.globalAlpha = 1;
      ctx.fillStyle = hatch;
      for (let k = 1; k < layout.mains.length - 1; k++) {
        const main = layout.mains[k];
        ctx.fillRect(main.z - main.width / 2, caseBottom, main.width, caseTop - caseBottom);
      }
      ctx.strokeStyle = theme.lineStrong;
      ctx.lineWidth = 1.2 * px;
      ctx.strokeRect(uBlockRear, caseBottom, uBlockFront - uBlockRear, caseTop - caseBottom);
      ctx.restore();
      ctx.save();
      ctx.beginPath();
      ctx.rect(x, y, w, h);
      ctx.clip();
      ctx.translate(ox, oy);
      ctx.scale(scale, -scale);
      this.redrawCrankOverPan(ctx, crankAngle, theme, px);
    } else if (!flat) {
      // Le carter d'huile, à l'échelle.
      const panTop = -Math.max(layout.crank * 1.25 + bore * 0.1, layout.mainRadius * 1.6) * 0.72;
      const depth = Math.max(layout.crank * 1.25 + bore * 0.55, bore * 1.1);
      ctx.fillStyle = theme.bg;
      ctx.fillRect(uBlockRear, panTop - depth, uBlockFront - uBlockRear, depth);
      ctx.fillStyle = '#8a5a14';
      ctx.globalAlpha = 0.55;
      ctx.fillRect(uBlockRear, panTop - depth, uBlockFront - uBlockRear, depth * 0.38);
      ctx.globalAlpha = 1;
      ctx.strokeStyle = theme.lineStrong;
      ctx.lineWidth = 1.2 * px;
      ctx.strokeRect(uBlockRear, panTop - depth, uBlockFront - uBlockRear, depth);
      // L'attelage repasse devant le carter.
      ctx.restore();
      ctx.save();
      ctx.beginPath();
      ctx.rect(x, y, w, h);
      ctx.clip();
      ctx.translate(ox, oy);
      ctx.scale(scale, -scale);
      this.redrawCrankOverPan(ctx, crankAngle, theme, px);
    }
    this.drawTurboSide(ctx, pose, painter, theme, px);
    this.drawChargerSide(ctx, pose, painter, theme, px);
    ctx.restore();
    this.scaleBar(ctx, x + w - 100 * scale - 8, y, w, h, scale, theme, labels);

    // La longueur du tube se lit sans demander les noms : c'est elle que le dessin peut replier.
    if (labels.turboPipeLength && this.chain && this.chain.extraMm > 0) {
      const unit = this.chain.units[0];
      ctx.font = '10.5px "Inter Tight", system-ui, sans-serif';
      ctx.fillStyle = theme.text;
      ctx.textAlign = 'center';
      const feedY = this.chain.cooler[1] + unit.turbineHousing + bore * 0.3 + bore * 0.26;
      ctx.fillText(labels.turboPipeLength, ox + ((layout.rearZ + bore * 0.3 + unit.sideZ) / 2) * scale, oy - feedY * scale);
      ctx.textAlign = 'left';
      ctx.font = '11px "Inter Tight", system-ui, sans-serif';
    }

    if (labels.parts) {
      ctx.font = '10.5px "Inter Tight", system-ui, sans-serif';
      ctx.fillStyle = theme.dim;
      ctx.textAlign = 'center';
      const labelAt = (text: string, u: number, v: number) => ctx.fillText(text, ox + u * scale, oy - v * scale);
      this.labelTurboSide(ctx, labels, labelAt);
      const charger = this.charger;
      if (charger && labels.compressor) labelAt(labels.compressor, charger.z, this.chargerSideY(charger) + charger.halfY + bore * 0.08);
      const mid = (layout.frontZ + layout.rearZ) / 2;
      if (ported) {
        // Le premier cylindre, côté avant : sa lumière de transfert et son conduit.
        const first = layout.byBank[0][0];
        const wallMid = first.z + bore / 2 + ported.ductWall / 2;
        if (labels.transferPort) labelAt(labels.transferPort, wallMid, ported.transferTop + bore * 0.12);
        if (labels.transferDuct) labelAt(labels.transferDuct, wallMid, ported.ductBottom - bore * 0.16);
        if (labels.crankcase && !flat) labelAt(labels.crankcase, mid, -ported.caseRadius - bore * 0.14);
      } else {
        labelAt(labels.cam, mid, valve.camY + bore * 0.3);
        labelAt(labels.chain, layout.sprocket.z[0], deck + bore * 2);
      }
      labelAt(labels.flywheel, ring.z, ring.radius + bore * 0.1);
      labelAt(labels.block, mid, deck - layout.stroke * 0.4);
      ctx.textAlign = 'left';
      ctx.font = '11px "Inter Tight", system-ui, sans-serif';
    }
  }

  private redrawCrankOverPan(ctx: CanvasRenderingContext2D, crankAngle: number, theme: Theme, px: number): void {
    const layout = this.layout;
    const points = this.webPoints;
    ctx.fillStyle = theme.metal;
    ctx.strokeStyle = theme.text;
    ctx.lineWidth = px;
    for (const main of layout.mains) {
      ctx.fillRect(main.z - main.width / 2 - 1, -layout.mainRadius, main.width + 2, layout.mainRadius * 2);
      ctx.strokeRect(main.z - main.width / 2 - 1, -layout.mainRadius, main.width + 2, layout.mainRadius * 2);
    }
    for (const item of layout.throws) {
      const front = item.pins[0];
      const rear = item.pins[item.pins.length - 1];
      for (let k = 0; k < 2; k++) {
        const a = ((k === 0 ? front.deg : rear.deg) + crankAngle) * DEG;
        const u = k === 0 ? item.zFront - layout.webWidth : item.zRear;
        const cos = Math.cos(a);
        const sin = Math.sin(a);
        let lo = Infinity;
        let hi = -Infinity;
        for (let p = 0; p < points.length; p++) {
          const v = points[p][1] * cos - points[p][0] * sin;
          if (v < lo) lo = v;
          if (v > hi) hi = v;
        }
        ctx.fillStyle = theme.raised;
        ctx.fillRect(u, lo, layout.webWidth, hi - lo);
        ctx.strokeRect(u, lo, layout.webWidth, hi - lo);
      }
      for (const pin of item.pins) {
        const v = layout.crank * Math.cos((pin.deg + crankAngle) * DEG);
        ctx.fillStyle = theme.metal;
        ctx.fillRect(pin.z - pin.width / 2, v - layout.pinRadius, pin.width, layout.pinRadius * 2);
        ctx.strokeRect(pin.z - pin.width / 2, v - layout.pinRadius, pin.width, layout.pinRadius * 2);
      }
    }
  }

  /**
   * Un cylindre de deux-temps, vu le long du vilebrequin : de part et d'autre, la paroi loge un conduit de transfert, qui monte
   * du carter et s'ouvre dans le cylindre à sa lumière ; au fond, la fenêtre de l'échappement. Le piston passe devant les deux.
   */
  private drawSideTwoStroke(ctx: CanvasRenderingContext2D, cylinder: Cylinder, pose: EnginePose, painter: GasPainter, theme: Theme, hatch: CanvasPattern | string, px: number, linerBottom: number): void {
    const layout = this.layout;
    const ported = layout.twoStroke!;
    const { bore, deck, valve } = layout;
    const i = cylinder.index;
    const u = cylinder.z;
    const R = bore / 2;
    const s = pose.piston[i];
    const crown = s + layout.pistonTop;
    const skirt = s - layout.pistonBottom;
    const wall = ported.ductWall;
    // La chemise, mince, entre le conduit et le cylindre ; le conduit, au milieu de la paroi.
    const liner = wall * 0.18;
    const duct = wall * 0.5;
    for (let k = 0; k < 2; k++) {
      const sign = k === 0 ? -1 : 1;
      const inner = u + sign * R;
      ctx.fillStyle = hatch;
      ctx.fillRect(sign < 0 ? inner - wall : inner, linerBottom, wall, deck - linerBottom);
      ctx.fillStyle = theme.cool;
      ctx.globalAlpha = 0.5;
      ctx.fillRect(sign < 0 ? inner - liner - duct : inner + liner, linerBottom, duct, ported.transferTop - linerBottom);
      // La lumière : la chemise s'interrompt, le conduit débouche dans le cylindre.
      ctx.fillRect(sign < 0 ? inner - liner : inner, ported.transferFloor, liner, ported.transferTop - ported.transferFloor);
      ctx.globalAlpha = 1;
    }
    ctx.strokeStyle = theme.text;
    ctx.lineWidth = px;
    ctx.beginPath();
    this.edgeWithGap(ctx, u - R, linerBottom, deck, ported.transferFloor, ported.transferTop);
    this.edgeWithGap(ctx, u + R, linerBottom, deck, ported.transferFloor, ported.transferTop);
    ctx.stroke();

    // Sous le piston, le mélange du carter ; au-dessus, la chambre.
    ctx.fillStyle = theme.bg;
    ctx.fillRect(u - R, linerBottom, bore, Math.max(crown - linerBottom, 0));
    ctx.fillStyle = theme.cool;
    ctx.globalAlpha = 0.16;
    ctx.fillRect(u - R, linerBottom, bore, Math.max(skirt - linerBottom, 0));
    ctx.globalAlpha = 1;
    const burning = pose.flame[i] > 0;
    if (pose.gasLive) {
      const kelvin = pose.gasT[i];
      const shown = kelvin < 800 ? kelvin : 800 + (kelvin - 800) * 0.33;
      ctx.fillStyle = painter.gasStyle(theme, shown, burning ? 0 : pose.gasBurnt[i]);
    } else {
      ctx.fillStyle = theme.bg;
    }
    const top = deck + valve.roofRise * 0.55;
    ctx.fillRect(u - R, crown, bore, top - crown);
    // La lumière d'échappement, sur la paroi du fond : découverte, on la voit au-dessus de la tête du piston.
    const half = ported.exhaustWidth / 2;
    ctx.fillStyle = pose.gasLive ? painter.gasStyle(theme, pose.gasT[i], pose.gasBurnt[i]) : theme.metal;
    ctx.globalAlpha = 0.7;
    ctx.fillRect(u - half, ported.exhaustFloor, 2 * half, ported.exhaustTop - ported.exhaustFloor);
    ctx.globalAlpha = 1;
    ctx.strokeStyle = theme.lineStrong;
    ctx.setLineDash(DASH);
    ctx.strokeRect(u - half, ported.exhaustFloor, 2 * half, ported.exhaustTop - ported.exhaustFloor);
    ctx.setLineDash(NO_DASH);
    if (burning) {
      const radius = Math.min(bore * 0.08 + bore * 0.72 * Math.sqrt(pose.flame[i]), R);
      ctx.fillStyle = painter.gasStyle(theme, 1050 + 300 * (1 - pose.flame[i]), 1);
      ctx.beginPath();
      ctx.ellipse(u, top, radius, Math.min(radius, Math.max(top - crown, 1)), 0, Math.PI, Math.PI * 2);
      ctx.fill();
    }

    // La bielle, puis le piston : sa longue jupe ferme les lumières en passant devant.
    const pinV = layout.crank * Math.cos(pose.alpha[i] * DEG);
    ctx.fillStyle = theme.metal;
    ctx.strokeStyle = theme.text;
    ctx.lineWidth = px;
    ctx.fillRect(u - layout.rodWidth / 2, pinV, layout.rodWidth, s - pinV);
    ctx.strokeRect(u - layout.rodWidth / 2, pinV, layout.rodWidth, s - pinV);
    ctx.fillStyle = theme.raised;
    ctx.fillRect(u - R + 0.3, skirt, bore - 0.6, crown - skirt);
    ctx.strokeRect(u - R + 0.3, skirt, bore - 0.6, crown - skirt);
    ctx.fillStyle = theme.lineStrong;
    for (let k = 0; k < 2; k++) ctx.fillRect(u - R + 0.3, crown - bore * (0.06 + 0.06 * k), bore - 0.6, bore * 0.018);
    ctx.fillStyle = theme.text;
    ctx.beginPath();
    ctx.arc(u, s, bore * 0.09, 0, Math.PI * 2);
    ctx.fill();

    // La bougie, au milieu de la plaque.
    const tip = deck + valve.roofRise - bore * 0.03;
    ctx.fillStyle = theme.dim;
    ctx.fillRect(u - bore * 0.075, tip + bore * 0.6, bore * 0.15, bore * 0.4);
    ctx.fillStyle = '#e9e6dd';
    ctx.fillRect(u - bore * 0.04, tip + bore * 0.3, bore * 0.08, bore * 0.3);
    if (pose.spark[i] > 0) {
      ctx.fillStyle = '#ffffff';
      ctx.globalAlpha = 0.4 + 0.6 * pose.spark[i];
      ctx.beginPath();
      ctx.arc(u, tip - bore * 0.03, bore * (0.04 + 0.06 * pose.spark[i]), 0, Math.PI * 2);
      ctx.fill();
      ctx.globalAlpha = 1;
    }

    // Le mélange qui monte des transferts, l'un vers l'autre puis vers le haut : le balayage en boucle.
    const jetIn = pose.jetIn[i];
    if (pose.liftIn[i] > 0 && (jetIn > 0.02 || jetIn < -0.02)) {
      const from = Math.max(crown, ported.transferFloor);
      const length = Math.min(Math.abs(jetIn) * 1.8, 1) * Math.max(deck - from, bore * 0.2);
      const color = jetIn > 0 ? theme.cool : theme.accent;
      this.flowJet(ctx, u - R, from, 0.6, 1, length, color, px);
      this.flowJet(ctx, u + R, from, -0.6, 1, length, color, px);
    }
  }

  private drawSideCylinder(ctx: CanvasRenderingContext2D, cylinder: Cylinder, pose: EnginePose, painter: GasPainter, theme: Theme, hatch: CanvasPattern | string, px: number, linerBottom: number): void {
    const layout = this.layout;
    const { bore, deck, valve } = layout;
    const i = cylinder.index;
    const u = cylinder.z;
    const R = bore / 2;
    const s = pose.piston[i];
    const crown = s + layout.pistonTop;
    // Les parois entre les cylindres.
    const wall = bore * 0.08;
    ctx.fillStyle = hatch;
    ctx.fillRect(u - R - wall, linerBottom, wall, deck - linerBottom);
    ctx.fillRect(u + R, linerBottom, wall, deck - linerBottom);
    ctx.fillStyle = theme.bg;
    ctx.fillRect(u - R, linerBottom, bore, crown - linerBottom);
    const burning = pose.flame[i] > 0;
    if (pose.gasLive) {
      const kelvin = pose.gasT[i];
      const shown = kelvin < 800 ? kelvin : 800 + (kelvin - 800) * 0.33;
      ctx.fillStyle = painter.gasStyle(theme, shown, burning ? 0 : pose.gasBurnt[i]);
    } else {
      ctx.fillStyle = theme.bg;
    }
    const top = deck + valve.roofRise * 0.55;
    ctx.fillRect(u - R, crown, bore, top - crown);
    if (burning) {
      const radius = Math.min(bore * 0.08 + bore * 0.72 * Math.sqrt(pose.flame[i]), R);
      ctx.fillStyle = painter.gasStyle(theme, 1050 + 300 * (1 - pose.flame[i]), 1);
      ctx.beginPath();
      ctx.ellipse(u, top, radius, Math.min(radius, Math.max(top - crown, 1)), 0, Math.PI, Math.PI * 2);
      ctx.fill();
    }
    // La bielle, de l'axe au maneton projeté : elle raccourcit à l'œil quand elle s'incline.
    const pinV = layout.crank * Math.cos(pose.alpha[i] * DEG);
    ctx.fillStyle = theme.metal;
    ctx.strokeStyle = theme.text;
    ctx.lineWidth = px;
    ctx.fillRect(u - layout.rodWidth / 2, pinV, layout.rodWidth, s - pinV);
    ctx.strokeRect(u - layout.rodWidth / 2, pinV, layout.rodWidth, s - pinV);
    // Le piston.
    ctx.fillStyle = theme.raised;
    ctx.fillRect(u - R + 0.3, s - layout.pistonBottom, bore - 0.6, layout.pistonBottom + layout.pistonTop);
    ctx.strokeRect(u - R + 0.3, s - layout.pistonBottom, bore - 0.6, layout.pistonBottom + layout.pistonTop);
    ctx.fillStyle = theme.lineStrong;
    for (let k = 0; k < 3; k++) ctx.fillRect(u - R + 0.3, crown - bore * (0.07 + 0.06 * k), bore - 0.6, bore * 0.018);
    ctx.fillStyle = theme.text;
    ctx.beginPath();
    ctx.arc(u, s, bore * 0.1, 0, Math.PI * 2);
    ctx.fill();
    // Double arbre : une paire de soupapes d'admission, vues dans le plan. La coupe les montre devant le conduit.
    // Simple arbre : l'admission et l'échappement, côte à côte, chacune sous son bossage et son culbuteur.
    for (let v = 0; v < valve.perCylinder; v++) {
      const slot = valve.slots[v];
      if (!valve.sohc && slot.exhaust) continue;
      const exhaust = slot.exhaust;
      const side = exhaust ? -cylinder.intakeSide : cylinder.intakeSide;
      const dz = valve.sohc ? side * valve.zOffset : slot.zSign * valve.zOffset;
      const radius = exhaust ? valve.radiusEx : valve.radiusIn;
      const open = exhaust ? layout.timing.evo : layout.timing.ivo;
      const close = exhaust ? layout.timing.evc : layout.timing.ivc;
      const share = exhaust ? pose.liftEx[i] : pose.liftIn[i];
      const lift = share * valve.lift;
      const stemTop = deck + valve.seatRise + Math.cos(valve.tiltDeg * DEG) * valve.stem;
      const seat = deck + valve.seatRise - lift;
      ctx.fillStyle = theme.metal;
      // Sur un simple arbre, les têtes se chevauchent vues de côté : chacune est décalée, on n'en montre que la moitié de la coupe.
      const shownRadius = valve.sohc ? Math.min(radius, bore * 0.17) : radius;
      ctx.fillRect(u + dz - shownRadius, seat, shownRadius * 2, bore * 0.03);
      ctx.fillRect(u + dz - valve.stemRadius, seat, valve.stemRadius * 2, stemTop - lift - seat);
      ctx.fillStyle = theme.raised;
      const cap = valve.sohc ? bore * 0.05 : bore * 0.105;
      ctx.fillRect(u + dz - cap, stemTop - lift, cap * 2, bore * 0.05);
      ctx.strokeRect(u + dz - cap, stemTop - lift, cap * 2, bore * 0.05);
      // La came : la hauteur vue de côté suit le bossage, vers la soupape et à l'opposé.
      const fromNose = ((open + close) / 2 - pose.theta[i]) / 2;
      const down = valve.camBase + share * valve.camLift;
      const up = lobeRadius(valve.camBase, valve.camLift * (exhaust ? 1 : layout.intakeLift), fromNose + 180, open, close);
      ctx.fillStyle = theme.text;
      const lobeHalf = valve.sohc ? bore * 0.065 : bore * 0.075;
      const pushrod = valve.pushrod;
      if (pushrod) {
        // Culbuteurs : la came est en bas, le poussoir monte d'elle, la tige monte au culbuteur. Leur hauteur se lit sur l'axe du cylindre.
        ctx.fillRect(u + dz - lobeHalf, valve.camY - up, lobeHalf * 2, down + up);
        lifterTop(valve, share, this.lifted);
        rockerPad(valve, exhaust ? pose.rockerEx[i] : pose.rockerIn[i], this.pad);
        const lifterBottom = this.lifted[1] - pushrod.axisY * pushrod.lifterLength;
        ctx.fillStyle = theme.metal;
        ctx.fillRect(u + dz - pushrod.lifterRadius, lifterBottom, pushrod.lifterRadius * 2, this.lifted[1] - lifterBottom);
        ctx.strokeRect(u + dz - pushrod.lifterRadius, lifterBottom, pushrod.lifterRadius * 2, this.lifted[1] - lifterBottom);
        ctx.fillStyle = theme.text;
        ctx.fillRect(u + dz - pushrod.rodRadius, this.lifted[1], pushrod.rodRadius * 2, this.pad[1] - this.lifted[1]);
        // Le culbuteur, vu de côté : un bras au-dessus de la queue.
        ctx.fillStyle = theme.raised;
        const rockerY = Math.min(this.pad[1], stemTop - lift) + bore * 0.02;
        ctx.fillRect(u + dz - valve.rocker!.width / 2, rockerY, valve.rocker!.width, bore * 0.08);
        ctx.strokeRect(u + dz - valve.rocker!.width / 2, rockerY, valve.rocker!.width, bore * 0.08);
        continue;
      }
      ctx.fillRect(u + dz - lobeHalf, valve.camY - down, lobeHalf * 2, down + up);
    }
    // L'allumage, au milieu ; à côté de l'arbre sur un simple arbre.
    const plugU = u + valve.plugZ;
    const tip = deck + valve.roofRise - bore * 0.03;
    if (layout.fuel === 'diesel') {
      ctx.fillStyle = theme.dim;
      ctx.fillRect(plugU - bore * 0.05, tip, bore * 0.1, bore * 1.3);
      const g = pose.glow;
      if (g > 0.05) {
        ctx.fillStyle = GLOW_STYLES[Math.round(g * 16)];
        ctx.fillRect(plugU + bore * 0.1, tip - bore * 0.14, bore * 0.04, bore * 0.2);
      }
    } else {
      ctx.fillStyle = theme.dim;
      const tall = bore * plugScale(layout);
      ctx.fillRect(plugU - bore * 0.08, tip + tall * 0.5, bore * 0.16, tall);
      ctx.fillStyle = '#e9e6dd';
      ctx.fillRect(plugU - bore * 0.04, tip + tall * 0.2, bore * 0.08, tall * 0.3);
      if (pose.spark[i] > 0) {
        ctx.fillStyle = '#ffffff';
        ctx.globalAlpha = 0.4 + 0.6 * pose.spark[i];
        ctx.beginPath();
        ctx.arc(plugU, tip - bore * 0.03, bore * (0.04 + 0.06 * pose.spark[i]), 0, Math.PI * 2);
        ctx.fill();
        ctx.globalAlpha = 1;
      }
    }
  }
}
