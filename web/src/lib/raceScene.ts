/**
 * En 3D, les pièces d'une moto ou d'une monoplace que place `raceLayout.ts` : elles prennent la place du volant, de la poulie, de
 * la courroie, du carter d'huile et du collecteur d'une voiture. `EngineScene` garde l'attelage, les soupapes, les cames et le gaz.
 * Ce qui tourne suit la même horloge que le vilebrequin, au rapport de ses dents.
 */
import type * as T from 'three';
import { CHAIN_PITCH_MM } from './machine';
import type { EngineLayout, EnginePose } from './engineLayout';
import type { Motion } from './motion';
import { SCROLL_SECTION, SCROLL_TURN, smoothPath, type P2R, type P3R, type RaceGear, type RaceGeometry, type Scroll } from './raceLayout';
import { m34, type Mat34, MeshBuilder, type Stage3D } from './render3d';
import { lobedOutline } from './superchargerLayout';

const TAU = Math.PI * 2;
const tr = (x: number, y: number, z: number) => m34.translation(m34.create(), x, y, z);
const rx = (a: number) => m34.rotationX(m34.create(), a);
const ry = (a: number) => m34.rotationY(m34.create(), a);
const rz = (a: number) => m34.rotationZ(m34.create(), a);
function join(...items: Mat34[]): Mat34 {
  const out = m34.create();
  m34.identity(out);
  for (const item of items) m34.multiply(out, out, item);
  return out;
}
/** L'axe Y d'un tour devient l'axe Z du moteur. */
const onZ = (x: number, y: number, z: number) => join(tr(x, y, z), rx(Math.PI / 2));

/** Les tas de triangles de `EngineScene`, un par matière. */
export interface RaceBuilders {
  /** En verre, avec leurs arêtes : bloc et culasses, puis carters et couvercles. */
  heads: MeshBuilder;
  covers: MeshBuilder;
  castings: MeshBuilder;
  alloys: MeshBuilder;
  blacks: MeshBuilder;
  steels: MeshBuilder;
  brasses: MeshBuilder;
  elements: MeshBuilder;
  headers: MeshBuilder;
  hot: MeshBuilder;
  cold: MeshBuilder;
}

/** Ce qui fait tourner une pièce. */
type Source = 'crank' | 'input' | 'output' | 'turbine' | 'turbine2' | 'charger' | 'starter';

interface Spinner {
  mesh: T.Object3D;
  source: Source;
  /** Sa vitesse sur celle de la source, et son angle de départ. */
  ratio: number;
  phase: number;
}

const circle = (radius: number, points: number, cx = 0, cy = 0): P2R[] => Array.from({ length: points }, (_, k) => [cx + Math.cos((k / points) * TAU) * radius, cy + Math.sin((k / points) * TAU) * radius]);

export class RaceParts {
  readonly butterflies: T.Group[] = [];
  private readonly spinners: Spinner[] = [];
  private readonly stage: Stage3D;
  private readonly layout: EngineLayout;
  private readonly race: RaceGeometry;
  private readonly root: T.Group;
  private readonly crankGroup: T.Group;
  private readonly fine: boolean;
  /** L'angle du lanceur : il n'avance que démarreur tourné, puis la roue libre le laisse là. */
  private starterAngle = 0;
  private lastTurns = 0;

  constructor(stage: Stage3D, layout: EngineLayout, root: T.Group, crankGroup: T.Group, private readonly geo: (builder: MeshBuilder) => T.BufferGeometry) {
    this.stage = stage;
    this.layout = layout;
    this.race = layout.race!;
    this.root = root;
    this.crankGroup = crankGroup;
    this.fine = !stage.software;
  }

  private seg(full: number, least = 8): number {
    return this.fine ? full : Math.max(least, full >> 1);
  }

  private spin(builder: MeshBuilder, material: T.Material, x: number, y: number, z: number, source: Source, ratio: number, phase = 0): T.Mesh {
    const mesh = new this.stage.THREE.Mesh(this.geo(builder), material);
    mesh.position.set(x, y, z);
    mesh.rotation.z = phase;
    mesh.castShadow = true;
    this.root.add(mesh);
    this.spinners.push({ mesh, source, ratio, phase });
    return mesh;
  }

  private onCrank(builder: MeshBuilder, material: T.Material): void {
    const mesh = new this.stage.THREE.Mesh(this.geo(builder), material);
    mesh.matrixAutoUpdate = false;
    mesh.castShadow = true;
    this.crankGroup.add(mesh);
  }

  /** Une roue dentée ajourée, axe sur Z, centrée sur l'origine. */
  private gear(teeth: number, radius: number, width: number, bore: number): MeshBuilder {
    const module = (radius * 2) / teeth;
    const root = radius - module * 1.1;
    const tip = radius + module * 0.92;
    const b = new MeshBuilder();
    if (radius > 26 && root - bore > 18) {
      // La jante et sa denture, un voile mince percé, le moyeu.
      const rim = root - Math.max(radius * 0.1, 3.5);
      const hub = Math.min(bore + Math.max(radius * 0.1, 4), rim - 4);
      b.gear(teeth, root, tip, width, rim);
      b.extrudeRing(circle(hub, 24), circle(bore, 24), width, 40);
      const holes = 6;
      const mid = (rim + hub) / 2;
      const size = Math.min((rim - hub) * 0.36, (mid * Math.PI) / holes * 0.62);
      // Un voile percé se construit en bras : `holes` rayons entre les perçages.
      for (let k = 0; k < holes; k++) {
        const a = (k / holes) * TAU;
        b.transform(rz(a)).extrude([[hub - 1, -size], [rim + 1, -size * 1.1], [rim + 1, size * 1.1], [hub - 1, size]], width * 0.42, 5);
      }
      b.transform(null);
    } else b.gear(teeth, root, tip, width, bore);
    return b;
  }

  private gearAt(gear: RaceGear, bore: number, material: T.Material, source: Source = 'crank'): void {
    this.spin(this.gear(gear.teeth, gear.radius, gear.width, bore), material, gear.x, gear.y, gear.z, source, gear.ratio, gear.phase);
  }

  /** Toutes les pièces. Les fixes vont aux tas de l'appelant ; les mobiles se posent dans la scène. */
  build(b: RaceBuilders): void {
    const { race, layout } = this;
    const { bore } = layout;
    // Le bloc et les carters en verre : leurs arêtes tracent le moteur.
    b.heads.transform(tr(0, 0, (race.block.z0 + race.block.z1) / 2)).extrude(race.block.outline, race.block.z1 - race.block.z0, 12);
    for (const item of race.cases) b.covers.transform(tr(0, 0, (item.z0 + item.z1) / 2)).extrude(item.outline, item.z1 - item.z0, 25);
    const sumpZ = (race.sump.z0 + race.sump.z1) / 2;
    const sumpLength = race.sump.z1 - race.sump.z0;
    b.covers.transform(tr(0, 0, sumpZ)).extrude(race.sump.outline, sumpLength, 12);

    if (race.family === 'motorcycle') this.motorcycle(b);
    else this.formula(b);
    this.intake(b);
    this.exhaust(b);
    for (const turbo of race.turbos) this.turbo(b, turbo);
    if (race.charger) this.charger(b);
    if (race.cooler) {
      const c = race.cooler;
      b.alloys.transform(tr(c.x, c.y, c.z)).box(2 * c.hx * 0.9, 2 * c.hy * 0.8, 2 * c.hz);
      for (const side of [-1, 1]) b.alloys.transform(tr(c.x, c.y + side * c.hy * 0.9, c.z)).box(2 * c.hx, c.hy * 0.22, 2 * c.hz * 1.04);
      const fins = this.fine ? 13 : 6;
      for (let k = 0; k < fins; k++) b.blacks.transform(tr(c.x, c.y - c.hy * 0.76 + (1.52 * c.hy * (k + 0.5)) / fins, c.z)).box(2 * c.hx * 0.94, 1.6, 2 * c.hz * 0.985);
      b.cold.transform(null).tube(c.out, bore * 0.24, this.seg(14));
    }
  }

  private motorcycle(b: RaceBuilders): void {
    const { race, layout } = this;
    const { materials } = this.stage;
    const primary = race.primary!;
    const box = race.gearbox!;
    const { clutch } = race;

    // ── La réduction primaire, du vilebrequin à la cloche ──
    this.onCrank(new MeshBuilder().transform(tr(0, 0, primary[0].z)).gear(primary[0].teeth, primary[0].radius - 2.2, primary[0].radius + 1.9, primary[0].width, layout.mainRadius * 0.9), materials.steel);
    this.gearAt(primary[1], race.clutchSize.inner * 0.28, materials.steel);
    this.clutch(primary[1].ratio, clutch.x, clutch.y, clutch.z0, clutch.z1, true);

    // ── La boîte : l'arbre primaire et ses pignons d'un bloc, l'arbre secondaire, une roue par rapport ──
    const shaftIn = new MeshBuilder();
    const zFront = clutch.z1 - 6;
    shaftIn.transform(onZ(0, 0, (zFront + box.zRear) / 2)).cylinder(box.centre * 0.17, zFront - box.zRear, this.seg(16));
    for (const pair of box.pairs) shaftIn.transform(tr(0, 0, pair.z)).gear(pair.inTeeth, pair.inRadius - 2, pair.inRadius + 1.9, pair.width, box.centre * 0.12);
    this.spin(shaftIn, materials.steel, box.input[0], box.input[1], 0, 'input', 1);
    const shaftOut = new MeshBuilder();
    shaftOut.transform(onZ(0, 0, (box.zFront + box.sprocket.z - 14) / 2)).cylinder(box.centre * 0.18, box.zFront - box.sprocket.z + 14, this.seg(16));
    // Les baladeurs : des crabots entre deux roues, sans anneau de synchro.
    for (let k = 0; k < box.pairs.length - 1; k += 2) {
      const z = (box.pairs[k].z + box.pairs[k + 1].z) / 2;
      const gap = Math.max(Math.abs(box.pairs[k].z - box.pairs[k + 1].z) - box.pairs[k].width - 1.5, 2);
      for (let d = 0; d < 6; d++) {
        const a = (d / 6) * TAU;
        shaftOut.transform(join(tr(Math.cos(a) * box.centre * 0.27, Math.sin(a) * box.centre * 0.27, z), rz(a))).box(box.centre * 0.1, box.centre * 0.1, gap);
      }
    }
    shaftOut.transform(null);
    // Le pignon de chaîne, et la chaîne qui part vers la roue.
    const { sprocket } = box;
    const plate = new MeshBuilder();
    const tooth = CHAIN_PITCH_MM * 0.28;
    plate.gear(sprocket.teeth, sprocket.radius - tooth * 0.75, sprocket.radius + tooth, 7, box.centre * 0.16);
    this.spin(shaftOut, materials.steel, box.output[0], box.output[1], 0, 'output', 1);
    this.spin(plate, materials.forged, box.output[0], box.output[1], sprocket.z, 'output', 1);
    for (const pair of box.pairs) {
      const wheel = this.gear(pair.outTeeth, pair.outRadius, pair.width * 0.96, box.centre * 0.19);
      const line = Math.atan2(box.output[1] - box.input[1], box.output[0] - box.input[0]);
      const step = TAU / pair.outTeeth;
      const share = ((line * pair.inTeeth) / TAU) % 1;
      this.spin(wheel, materials.forged, box.output[0], box.output[1], pair.z, 'input', -pair.inTeeth / pair.outTeeth, line + Math.PI + (share + 0.5) * step);
    }
    // Les deux brins de chaîne, tendus vers l'arrière de la moto, coupés où sort le moteur.
    const lean = (race.leanDeg * Math.PI) / 180;
    const back: P2R = [-Math.cos(lean), -Math.sin(lean)];
    const up: P2R = [-Math.sin(lean), Math.cos(lean)];
    const long = sprocket.radius * 2.3;
    for (const side of [-1, 1]) {
      const links = Math.floor(long / CHAIN_PITCH_MM);
      for (let k = 0; k < links; k++) {
        const along = CHAIN_PITCH_MM * (k + 0.5);
        const x = box.output[0] + up[0] * side * sprocket.radius + back[0] * along;
        const y = box.output[1] + up[1] * side * sprocket.radius + back[1] * along;
        const angle = Math.atan2(back[1], back[0]);
        for (const edge of [-1, 1]) b.steels.transform(join(tr(x, y, sprocket.z + edge * 6), rz(angle))).box(CHAIN_PITCH_MM * 1.12, 9, 1.8);
        b.blacks.transform(join(tr(x - back[0] * CHAIN_PITCH_MM * 0.5, y - back[1] * CHAIN_PITCH_MM * 0.5, sprocket.z), rx(Math.PI / 2))).cylinder(4.6, 11, 8);
      }
    }
    // Les paliers de la boîte.
    for (const [x, y] of [box.input, box.output]) for (const z of [box.zFront - 5, box.zRear + 5]) b.castings.transform(tr(x, y, z)).extrudeRing(circle(box.centre * 0.34, 24), circle(box.centre * 0.2, 24), 9, 40);

    // ── L'alternateur : un rotor à aimants en cloche, autour d'un stator bobiné ──
    const alternator = race.alternator!;
    const length = alternator.z1 - alternator.z0;
    const rotor = new MeshBuilder().transform(onZ(0, 0, alternator.z0)).lathe([
      [layout.mainRadius * 0.55, length * 0.72], [alternator.radius * 0.94, length * 0.72], [alternator.radius * 0.94, 0], [alternator.radius, 0], [alternator.radius, length], [layout.mainRadius * 0.55, length],
    ], this.seg(40));
    for (let k = 0; k < 6; k++) {
      const a = (k / 6) * TAU;
      rotor.transform(onZ(Math.cos(a) * alternator.radius * 0.52, Math.sin(a) * alternator.radius * 0.52, alternator.z1 + 1)).cylinder(4, 3, 6);
    }
    this.onCrank(rotor, materials.forged);
    const poles = 12;
    for (let k = 0; k < poles; k++) {
      const a = (k / poles) * TAU;
      b.brasses.transform(join(rz(a), tr(alternator.radius * 0.66, 0, alternator.z0 + length * 0.3))).box(alternator.radius * 0.34, alternator.radius * 0.2, length * 0.56);
      b.steels.transform(join(rz(a), tr(alternator.radius * 0.87, 0, alternator.z0 + length * 0.3))).box(alternator.radius * 0.09, alternator.radius * 0.34, length * 0.6);
    }
    b.castings.transform(tr(0, 0, alternator.z0 + length * 0.3)).extrudeRing(circle(alternator.radius * 0.5, 24), circle(alternator.radius * 0.3, 24), length * 0.6, 40);
    const cover = { z0: alternator.z0 - 9, z1: alternator.z1 + 14, r: Math.max(alternator.radius, layout.ring.radius) + 7 };
    b.covers.transform(tr(0, 0, (cover.z0 + cover.z1) / 2)).extrude(circle(cover.r, 32), cover.z1 - cover.z0, 40);

    // ── Le démarreur, son train, et la roue libre derrière l'alternateur ──
    const starter = race.starter!;
    b.castings.transform(onZ(starter.x, starter.y, (starter.z0 + starter.z1) / 2)).lathe([
      [0, -(starter.z1 - starter.z0) / 2], [starter.radius, -(starter.z1 - starter.z0) / 2], [starter.radius, (starter.z1 - starter.z0) / 2 - 8], [starter.radius * 0.8, (starter.z1 - starter.z0) / 2], [0, (starter.z1 - starter.z0) / 2],
    ], this.seg(24));
    starter.gears.forEach((gear, k) => this.gearAt(gear, k === 0 ? layout.mainRadius * 0.8 : 3.5, k === 0 ? materials.forged : materials.steel, 'starter'));
    b.steels.transform(onZ(starter.x, starter.y, layout.ring.z + 6)).cylinder(4, 14, 10);

    // ── L'huile, au fond d'un petit carter ──
    this.oil(tr(0, 0, (race.sump.z0 + race.sump.z1) / 2), race.sump.oil, (race.sump.z1 - race.sump.z0) * 0.97);
  }

  private formula(b: RaceBuilders): void {
    const { race, layout } = this;
    const { materials } = this.stage;
    // ── La cascade de pignons, à la place d'une chaîne ──
    for (const train of race.timing) {
      train.forEach((gear, k) => {
        if (k === 0) this.onCrank(new MeshBuilder().transform(join(tr(0, 0, gear.z), rz(gear.phase))).gear(gear.teeth, gear.radius - 2, gear.radius + 1.8, gear.width, Math.min(gear.radius * 0.6, layout.bore * 0.14)), materials.steel);
        else this.gearAt(gear, k >= train.length - (layout.valve.sohc ? 1 : 2) ? layout.valve.camBase * 0.55 : gear.radius * 0.3, materials.forged);
        if (k > 0) b.steels.transform(onZ(gear.x, gear.y, gear.z)).cylinder(Math.min(gear.radius * 0.24, 9), gear.width + 5, 12);
      });
      // Son carter, mince, qui suit les pignons.
      const points: P2R[] = [];
      for (const gear of train) for (const p of circle(gear.radius + 6, 20, gear.x, gear.y)) points.push(p);
      b.covers.transform(tr(0, 0, train[0].z)).extrude(outlineOf(points), train[0].width + 9, 25);
    }

    // ── Les pompes du carter sec, et les tubes qui y remontent l'huile ──
    for (const pump of race.pumps) {
      const long = pump.z1 - pump.z0;
      const stages = 4;
      for (let k = 0; k < stages; k++) {
        b.castings.transform(onZ(pump.x, pump.y, pump.z0 + (long * (k + 0.5)) / stages)).cylinder(pump.radius * (k % 2 ? 0.94 : 1), long / stages - 2.5, this.seg(22));
      }
      b.steels.transform(onZ(pump.x, pump.y, (pump.z0 + pump.z1) / 2)).cylinder(5, long + 16, 10);
    }
    // Un doigt d'huile : elle repart aussitôt vers son réservoir.
    this.oil(tr(0, 0, (race.sump.z0 + race.sump.z1) / 2), race.sump.oil, (race.sump.z1 - race.sump.z0) * 0.96);
    // Les goujons qui tiennent la boîte : le moteur est porteur.
    for (const [x, y, z] of race.studs) {
      b.steels.transform(onZ(x, y, z - 9)).cylinder(5, 24, 10);
      b.castings.transform(onZ(x, y, z + 5)).cylinder(11, 12, 14);
    }

    // ── Un petit embrayage en bout de vilebrequin ──
    const { clutch } = race;
    const flange = new MeshBuilder().transform(onZ(0, 0, clutch.z1 + 3)).lathe([[0, -3], [clutch.radius * 0.96, -3], [clutch.radius * 0.96, 3], [layout.mainRadius * 1.05, 4], [layout.mainRadius * 1.05, 10], [0, 10]], this.seg(32));
    this.onCrank(flange, materials.steel);
    this.clutch(1, clutch.x, clutch.y, clutch.z1, clutch.z0, false);
  }

  private oil(at: Mat34, outline: readonly P2R[], length: number): void {
    const material = this.stage.surface({ color: 0x5a3a0c, metalness: 0.1, roughness: 0.3, transparent: true, opacity: 0.55, depthWrite: false });
    const mesh = new this.stage.THREE.Mesh(this.geo(new MeshBuilder().transform(at).extrude(outline, length, 5)), material);
    mesh.matrixAutoUpdate = false;
    mesh.renderOrder = 1;
    this.root.add(mesh);
  }

  /**
   * L'embrayage multidisque : la cloche fendue tourne avec le vilebrequin, la noix avec la boîte. Entre les deux, l'empilage, vu
   * par les fentes. Humide et tenu par des ressorts sur une moto ; en carbone, fermé par un diaphragme, sur une monoplace.
   */
  private clutch(ratio: number, x: number, y: number, from: number, to: number, wet: boolean): void {
    const { race } = this;
    const { materials } = this.stage;
    const size = race.clutchSize;
    const way = Math.sign(to - from);
    const outer = race.clutch.radius;
    const stack = size.friction * size.frictionThick + size.plain * size.plainThick;
    const cage = new MeshBuilder();
    const fingers = wet ? 12 : 9;
    const base = 5;
    cage.transform(onZ(0, 0, way * base * 0.5)).lathe([[size.inner * 0.3, -base / 2], [outer, -base / 2], [outer, base / 2], [size.inner * 0.3, base / 2]], this.seg(36));
    const reach = stack + base + (wet ? 5 : 3);
    for (let k = 0; k < fingers; k++) {
      const a = (k / fingers) * TAU;
      const span = (TAU / fingers) * (wet ? 0.62 : 0.4);
      const outline: P2R[] = [];
      for (let s = 0; s <= 4; s++) outline.push([Math.cos(a + span * (s / 4 - 0.5)) * outer, Math.sin(a + span * (s / 4 - 0.5)) * outer]);
      for (let s = 4; s >= 0; s--) outline.push([Math.cos(a + span * (s / 4 - 0.5)) * (outer - 4), Math.sin(a + span * (s / 4 - 0.5)) * (outer - 4)]);
      cage.transform(tr(0, 0, (way * reach) / 2)).extrude(outline, reach, 40);
    }
    if (!wet) cage.transform(tr(0, 0, way * (reach + 2))).extrudeRing(circle(outer, this.seg(36)), circle(outer - 11, this.seg(36)), 4, 40);
    this.spin(cage, wet ? materials.alloy : materials.forged, x, y, from, 'crank', ratio);

    // Les disques garnis, liés à la cloche par leurs languettes ; les disques lisses, liés à la noix.
    const lined = new MeshBuilder();
    const plain = new MeshBuilder();
    let at = base + size.frictionThick / 2;
    for (let k = 0; k < size.friction; k++) {
      lined.transform(tr(0, 0, way * at)).extrudeRing(circle(size.outer / 2, this.seg(40)), circle(size.inner / 2 + 1, this.seg(40)), size.frictionThick * 0.86, 40);
      at += size.frictionThick / 2 + size.plainThick / 2;
      if (k < size.plain) plain.transform(tr(0, 0, way * at)).extrudeRing(circle(size.outer / 2 - 2.5, this.seg(40)), circle(size.inner / 2 - 4, this.seg(40)), size.plainThick * 0.9, 40);
      at += size.frictionThick / 2 + size.plainThick / 2;
    }
    const carbon = this.stage.surface({ color: wet ? 0x5b4a35 : 0x2c2d30, metalness: wet ? 0 : 0.25, roughness: wet ? 0.95 : 0.6 });
    this.spin(lined, carbon, x, y, from, 'crank', ratio);
    const hub = new MeshBuilder();
    hub.transform(onZ(0, 0, way * (base + stack / 2 + 1))).lathe([[size.inner * 0.2, -stack / 2 - 3], [size.inner / 2 - 2, -stack / 2 - 3], [size.inner / 2 - 2, stack / 2 + 2], [size.inner / 2 - 8, stack / 2 + 2], [size.inner / 2 - 8, -stack / 2 + 2], [size.inner * 0.2, -stack / 2 + 2]] as P2R[], this.seg(32));
    const turn: Source = 'input';
    if (wet) this.spin(plain, materials.steel, x, y, from, turn, 1);
    else this.spin(plain, carbon, x, y, from, 'crank', ratio);
    this.spin(hub, materials.alloy, x, y, from, turn, 1);

    // Le plateau : cinq ou six ressorts et leurs vis sur une moto, un diaphragme sur une monoplace.
    const plate = new MeshBuilder();
    const top = base + stack + 1;
    if (wet) {
      plate.transform(tr(0, 0, way * (top + 3))).extrudeRing(circle(size.outer / 2 - 3, this.seg(40)), circle(size.inner * 0.16, this.seg(40)), 5, 40);
      const bolt = new MeshBuilder();
      const coil = size.inner * 0.09;
      for (let k = 0; k < size.springs; k++) {
        const a = (k / size.springs) * TAU;
        const cx = Math.cos(a) * size.inner * 0.32;
        const cy = Math.sin(a) * size.inner * 0.32;
        const path: P3R[] = [];
        const turns = 4;
        const samples = turns * (this.fine ? 12 : 6);
        for (let s = 0; s <= samples; s++) {
          const u = s / samples;
          path.push([cx + Math.cos(u * turns * TAU) * coil, cy + Math.sin(u * turns * TAU) * coil, way * (top + 6 + u * 12)]);
        }
        bolt.transform(null).tube(path, 1.3, 5);
        bolt.transform(onZ(cx, cy, way * (top + 19.5))).cylinder(coil * 1.12, 3, 14);
        bolt.transform(onZ(cx, cy, way * (top + 22))).cylinder(4.2, 4, 6);
      }
      this.spin(bolt, materials.steel, x, y, from, turn, 1);
      this.spin(plate, materials.alloy, x, y, from, turn, 1);
    } else {
      const leaves = 18;
      for (let k = 0; k < leaves; k++) {
        const a = (k / leaves) * TAU;
        const w = (TAU / leaves) * 0.4;
        const r1 = outer - 10;
        const r0 = outer * 0.3;
        plate.transform(tr(0, 0, way * (top + 3))).extrude([[Math.cos(a - w) * r0, Math.sin(a - w) * r0], [Math.cos(a - w) * r1, Math.sin(a - w) * r1], [Math.cos(a + w) * r1, Math.sin(a + w) * r1], [Math.cos(a + w) * r0, Math.sin(a + w) * r0]], 1.8, 5);
      }
      this.spin(plate, materials.steel, x, y, from, 'crank', ratio);
    }
  }

  private intake(b: RaceBuilders): void {
    const { race, layout } = this;
    const { bore } = layout;
    const { THREE, materials } = this.stage;
    const carb = layout.carb !== null;
    for (const item of race.trumpets) {
      const [tx, ty] = item.throttle;
      const angle = Math.atan2(item.dir[1], item.dir[0]);
      const frame = join(tr(tx, ty, item.z), rz(angle - Math.PI / 2));
      const r = item.radius;
      const from: P2R = item.path[item.path.length - 3];
      // Du conduit de la culasse au corps : un tube qui part à la taille du port.
      const [first] = item.path;
      const low = -bore * 0.13;
      const entry: P2R = [tx + item.dir[0] * low, ty + item.dir[1] * low];
      const path = smoothPath([[first[0], first[1], item.z], [from[0], from[1], item.z], [entry[0], entry[1], item.z]], 6);
      b.alloys.transform(null).tube(path, path.map((_, k) => r * (0.88 + (0.12 * k) / (path.length - 1))), this.seg(18));
      // Le corps de papillon, une bague plus épaisse, puis le cornet : une vraie bouche ouverte, à lèvre roulée.
      b.castings.transform(frame).lathe([[r * 0.98, low], [r * 1.2, low], [r * 1.2, -low], [r * 0.98, -low]], this.seg(22));
      const top = Math.hypot(item.mouth[0] - tx, item.mouth[1] - ty);
      const wall = Math.max(r * 0.07, 1.4);
      const lip: P2R[] = [];
      const inside: P2R[] = [];
      for (let k = 0; k <= 8; k++) {
        const u = k / 8;
        const y = -low + (top + low) * u;
        const flare = Math.max(u - 0.45, 0) / 0.55;
        const radius = r * (1 + 0.42 * flare ** 2.6);
        lip.push([radius + wall, y]);
        inside.unshift([radius, y]);
      }
      b.alloys.transform(frame).lathe([...lip, [r * 1.5 + wall, top - wall * 0.4], [r * 1.5 + wall, top + wall * 0.5], [r * 1.44, top + wall], ...inside], this.seg(26), 50);
      if (carb) {
        // La cuve de niveau constant, sous le col.
        b.brasses.transform(join(frame, tr(-item.radius * 1.65, -bore * 0.05, 0))).box(item.radius * 0.95, bore * 0.34, item.radius * 1.5);
      } else if (!race.direct && !layout.twoStroke) {
        // L'injecteur, sur le corps, en biais vers le conduit.
        b.steels.transform(join(frame, tr(item.radius * 1.2, -bore * 0.18, 0), rz(-0.5))).lathe([[2.5, 0], [4.5, bore * 0.08], [5.5, bore * 0.3], [0, bore * 0.34]], 8);
      }
      const axis = new THREE.Group();
      axis.position.set(tx, ty, item.z);
      axis.rotation.order = 'ZYX';
      axis.rotation.set(0, Math.PI / 2, angle);
      const lever = new THREE.Group();
      const flat = new THREE.Mesh(this.geo(new MeshBuilder().cylinder(item.radius * 0.95, 1.4, this.seg(20))), materials.steel);
      flat.rotation.x = Math.PI / 2;
      flat.updateMatrix();
      flat.matrixAutoUpdate = false;
      lever.add(flat);
      axis.add(lever);
      this.root.add(axis);
      this.butterflies.push(lever);
      if (!race.airbox) {
        // Des cônes à l'air libre : un par corps.
        const [mx, my] = item.mouth;
        b.elements.transform(join(tr(mx, my, item.z), rz(angle - Math.PI / 2))).lathe([[item.radius, 0], [item.radius * 1.5, bore * 0.1], [item.radius * 1.25, bore * 0.9], [item.radius * 0.7, bore * 0.98], [0, bore]], this.seg(22));
      }
    }
    for (const runner of race.runners) b.alloys.transform(null).tube(runner.path, runner.radius, this.seg(14));
    // L'axe commun des papillons d'une rangée.
    const rows = new Map<string, number[]>();
    for (const item of race.trumpets) {
      const key = `${Math.round(item.throttle[0])}|${Math.round(item.throttle[1])}`;
      const row = rows.get(key) ?? [];
      row.push(item.z);
      rows.set(key, row);
    }
    for (const [key, zs] of rows) {
      if (zs.length < 2) continue;
      const [x, y] = key.split('|').map(Number);
      const z0 = Math.min(...zs) - bore * 0.5;
      const z1 = Math.max(...zs) + bore * 0.5;
      b.steels.transform(onZ(x, y, (z0 + z1) / 2)).cylinder(4, z1 - z0, 8);
    }
    if (race.airbox) {
      const box = race.airbox;
      b.covers.transform(tr(0, 0, (box.z0 + box.z1) / 2)).extrude(box.outline, box.z1 - box.z0, 12);
      if (!box.pressurised && layout.airFilter !== 'stacks') {
        // L'élément filtrant, à plat dans la boîte, au-dessus des bouches.
        const [a, c] = [box.outline[2], box.outline[5]];
        const up: P2R = [(box.outline[3][0] + box.outline[4][0] - a[0] - c[0]) / 2, (box.outline[3][1] + box.outline[4][1] - a[1] - c[1]) / 2];
        const at = (p: P2R, k: number): P2R => [p[0] + up[0] * k, p[1] + up[1] * k];
        b.elements.transform(tr(0, 0, (box.z0 + box.z1) / 2)).extrude([at(c, 0.28), at(a, 0.28), at(a, 0.5), at(c, 0.5)], (box.z1 - box.z0) * 0.92, 5);
      }
    }
  }

  private exhaust(b: RaceBuilders): void {
    const { race } = this;
    const sides = this.seg(16);
    for (const header of race.headers) {
      const chamber = this.layout.twoStroke !== null && !this.layout.turbo;
      for (const path of header.primaries) {
        const n = path.length - 1;
        // Un deux-temps : le tube s'ouvre en chambre de détente sous le moteur, puis se referme.
        const radii = path.map((_, k) => header.radius * (chamber ? 1 + 1.15 * Math.max(Math.sin(Math.min(Math.max(k / n - 0.3, 0) / 0.62, 1) * Math.PI), 0) : 1));
        b.headers.transform(null).tube(path, radii, sides);
      }
      b.headers.transform(null).tube(header.collector, header.collectorRadii, this.seg(20));
      if (this.race.turbos.length === 0) this.openEnd(b, header.collector, header.collectorRadii[header.collectorRadii.length - 1]);
      // La bride de chaque tube sur la culasse.
      for (const path of header.primaries) {
        const [p, q] = [path[0], path[1]];
        const angle = Math.atan2(q[1] - p[1], q[0] - p[0]);
        b.steels.transform(join(tr(p[0], p[1], p[2]), rz(angle - Math.PI / 2))).lathe([[header.radius, -3], [header.radius * 1.35, -3], [header.radius * 1.35, 3], [header.radius, 3]], sides);
      }
    }
  }

  /** Un tube ouvert à l'air libre : le noir de l'intérieur à sa sortie. */
  private openEnd(b: RaceBuilders, path: readonly P3R[], radius: number): void {
    const p = path[path.length - 1];
    const q = path[path.length - 2];
    const d = [p[0] - q[0], p[1] - q[1], p[2] - q[2]];
    const long = Math.hypot(d[0], d[1], d[2]);
    b.blacks.transform(null).tube([p, [p[0] + (d[0] / long) * 0.8, p[1] + (d[1] / long) * 0.8, p[2] + (d[2] / long) * 0.8]], radius * 0.9, this.seg(20));
  }

  /** Une volute : un escargot dont la section grandit jusqu'à sa sortie. */
  private volute(b: MeshBuilder, x: number, y: number, z: number, radius: number, scroll: Scroll): void {
    const width = radius * SCROLL_SECTION;
    const path: P3R[] = [];
    const radii: number[] = [];
    const steps = this.seg(30);
    for (let k = 0; k <= steps; k++) {
      const u = k / steps;
      const a = scroll.angle - scroll.sign * (1 - u) * SCROLL_TURN;
      const section = width * (0.32 + 0.68 * u);
      path.push([x + Math.cos(a) * (radius - width + section * 0.9), y + Math.sin(a) * (radius - width + section * 0.9), z]);
      radii.push(section);
    }
    b.transform(null).tube(path, radii, this.seg(12));
  }

  private wheel(radius: number, blades: number, sweep: number, depth: number): MeshBuilder {
    const w = new MeshBuilder();
    w.transform(onZ(0, 0, 0)).lathe([[0, -depth * 0.5], [radius * 0.94, -depth * 0.5], [radius * 0.94, -depth * 0.38], [radius * 0.42, -depth * 0.05], [radius * 0.24, depth * 0.55], [0, depth * 0.62]], this.seg(22));
    for (let k = 0; k < blades; k++) {
      w.transform(join(rz((k / blades) * TAU), rx(Math.PI / 2), ry(sweep))).extrude([[radius * 0.2, -depth * 0.42], [radius, -depth * 0.42], [radius, -depth * 0.12], [radius * 0.66, depth * 0.5], [radius * 0.22, depth * 0.55]], 1.3, 5);
    }
    return w.transform(null);
  }

  private turbo(b: RaceBuilders, turbo: RaceGeometry['turbos'][number]): void {
    const { materials } = this.stage;
    const source: Source = turbo.shaft === 1 ? 'turbine2' : 'turbine';
    const way = Math.sign(turbo.compressorZ - turbo.turbineZ);
    // La turbine, dans sa volute de fonte ; le compresseur, dans la sienne d'aluminium. En verre pour voir les roues.
    this.volute(b.hot, turbo.x, turbo.y, turbo.turbineZ, turbo.turbineHousing, { angle: 0.4, sign: 1 });
    this.volute(b.cold, turbo.x, turbo.y, turbo.compressorZ, turbo.compressorHousing, turbo.scroll);
    const turbine = this.wheel(turbo.turbineWheel, 9, -0.5, turbo.turbineWheel * 0.95);
    const compressor = this.wheel(turbo.compressorWheel, 10, 0.55, turbo.compressorWheel * 0.85);
    this.spin(turbine, materials.forged, turbo.x, turbo.y, turbo.turbineZ, source, 1).scale.z = -way;
    this.spin(compressor, materials.alloy, turbo.x, turbo.y, turbo.compressorZ, source, 1).scale.z = way;
    const shaft = new MeshBuilder();
    const long = Math.abs(turbo.compressorZ - turbo.turbineZ);
    shaft.transform(onZ(0, 0, 0)).cylinder(6.5, long, 14);
    this.spin(shaft, materials.steel, turbo.x, turbo.y, (turbo.compressorZ + turbo.turbineZ) / 2, source, 1);
    // Les paliers, à côté de chaque roue.
    for (const z of [turbo.turbineZ + way * turbo.turbineHousing * 0.42, turbo.compressorZ - way * turbo.compressorHousing * 0.42]) b.castings.transform(onZ(turbo.x, turbo.y, z)).lathe([[8, -9], [21, -9], [25, 0], [21, 9], [8, 9]], this.seg(22));
    if (turbo.motor) {
      // Le moteur électrique : un rotor à aimants sur l'arbre, son stator bobiné, son carter.
      const { z, radius, length } = turbo.motor;
      const rotor = new MeshBuilder().transform(onZ(0, 0, 0)).cylinder(radius * 0.44, length * 0.82, this.seg(22));
      for (let k = 0; k < 4; k++) rotor.transform(rz((k / 4) * TAU + 0.4)).box(radius * 0.92, 3, length * 0.7);
      rotor.transform(null);
      this.spin(rotor, materials.forged, turbo.x, turbo.y, z, source, 1);
      const slots = 12;
      for (let k = 0; k < slots; k++) b.brasses.transform(join(tr(turbo.x, turbo.y, z), rz((k / slots) * TAU), tr(radius * 0.72, 0, 0))).box(radius * 0.3, radius * 0.2, length * 0.92);
      b.covers.transform(tr(turbo.x, turbo.y, z)).extrudeRing(circle(radius, 32), circle(radius * 0.93, 32), length, 40);
      for (const side of [-1, 1]) b.castings.transform(onZ(turbo.x, turbo.y, z + (side * length) / 2)).lathe([[8, -3], [radius, -3], [radius, 3], [8, 3]], this.seg(28));
    }
    b.headers.transform(null).tube(turbo.outlet, turbo.outlet.map((_, k) => turbo.outletRadius * (0.82 + 0.18 * Math.min(k / 5, 1))), this.seg(20));
    b.headers.transform(null).tube(turbo.wastegate, 13, this.seg(12));
    this.openEnd(b, turbo.outlet, turbo.outletRadius);
    this.openEnd(b, turbo.wastegate, 13);
    // La soupape de décharge, sur son tube.
    const w = turbo.wastegate[2];
    b.castings.transform(tr(w[0], w[1] + 10, w[2])).lathe([[0, -14], [15, -14], [17, 2], [17, 14], [0, 18]], this.seg(18), 40);
    // L'entrée d'air du compresseur, évasée vers l'avant.
    const [i0, i1] = turbo.inlet;
    const eye = turbo.compressorWheel;
    const deep = Math.hypot(i1[0] - i0[0], i1[1] - i0[1], i1[2] - i0[2]);
    b.cold.transform(way > 0 ? onZ(i0[0], i0[1], i0[2]) : join(onZ(i0[0], i0[1], i0[2]), rx(Math.PI))).lathe([[eye * 1.03, -deep * 0.3], [eye * 1.09, -deep * 0.3], [eye * 0.98, deep * 0.35], [eye * 1.24, deep], [eye * 1.17, deep], [eye * 0.92, deep * 0.35]], this.seg(28), 50);
    if (turbo.delivery.length > 0) b.hot.transform(null).tube(turbo.delivery, turbo.compressorHousing * SCROLL_SECTION, this.seg(14));
  }

  private charger(b: RaceBuilders): void {
    const c = this.race.charger!;
    const { bore } = this.layout;
    const { materials } = this.stage;
    c.drive.forEach((gear, k) => {
      if (k === 0) this.onCrank(new MeshBuilder().transform(tr(0, 0, gear.z)).gear(gear.teeth, gear.radius - 2, gear.radius + 1.8, gear.width, bore * 0.14), materials.steel);
      else this.gearAt(gear, Math.min(gear.radius * 0.35, 7), k === c.drive.length - 1 ? materials.steel : materials.forged);
    });
    // De son pignon à la roue : l'arbre, et le train épicycloïdal qui le multiplie encore, dans son nez.
    const zg = c.drive[0].z;
    const near = c.z + c.halfZ;
    b.steels.transform(onZ(c.x, c.y, (zg + near) / 2)).cylinder(6, Math.abs(zg - near) + 10, 12);
    const points: P2R[] = [];
    for (const gear of c.drive) for (const p of circle(gear.radius + 6, 20, gear.x, gear.y)) points.push(p);
    b.covers.transform(tr(0, 0, zg)).extrude(outlineOf(points), c.drive[0].width + 8, 25);
    if (c.volumetric) {
      b.covers.transform(tr(c.x, c.y, c.z)).box(2 * c.housing, 1.4 * c.housing, 2 * c.halfZ);
      const lobes = this.layout.charger === 'twin_screw' ? [3, 5] : [3, 3];
      lobes.forEach((count, k) => {
        const rotor = new MeshBuilder();
        const outline = lobedOutline(count, c.housing * 0.5);
        const slices = 10;
        for (let s = 0; s < slices; s++) rotor.transform(join(tr(0, 0, -c.halfZ * 0.95 + ((s + 0.5) * c.halfZ * 1.9) / slices), rz((k === 0 ? 1 : -1) * 1.05 * ((s + 0.5) / slices)))).extrude(outline, (c.halfZ * 1.9) / slices + 0.2, 25);
        this.spin(rotor.transform(null), materials.alloy, c.x + (k === 0 ? -1 : 1) * c.housing * 0.45, c.y, c.z, 'charger', k === 0 ? 1 : -lobes[0] / lobes[1]);
      });
    } else {
      this.volute(b.cold, c.x, c.y, c.z, c.housing, c.scroll);
      const wheel = this.wheel(c.wheel, 12, 0.55, c.wheel * 0.85);
      this.spin(wheel, materials.alloy, c.x, c.y, c.z, 'charger', 1).scale.z = -1;
      b.castings.transform(onZ(c.x, c.y, c.z + c.halfZ + 12)).lathe([[7, -12], [c.housing * 0.62, -12], [c.housing * 0.5, 10], [18, 14], [7, 14]], this.seg(28));
    }
    b.blacks.transform(null).tube(c.inlet, c.wheel * 0.74, this.seg(16));
    b.hot.transform(null).tube(c.delivery, c.volumetric ? bore * 0.24 : c.housing * SCROLL_SECTION, this.seg(16));
  }

  /** Une image : chaque pièce à l'angle de sa source. Rien n'alloue. */
  update(pose: EnginePose, motion: Motion): void {
    const turns = pose.chainTurns;
    // La roue libre : le lanceur ne tourne que démarreur engagé.
    const step = turns - this.lastTurns;
    this.lastTurns = turns;
    if (pose.starter > 0.5 && step > 0 && step < 2) this.starterAngle += step * TAU;
    // La boîte tourne plus lentement que le vilebrequin, de la réduction primaire ; la simulation la compte sans elle.
    const primary = this.race.primary ? this.race.primary[1].ratio : 1;
    for (let k = 0; k < this.spinners.length; k++) {
      const item = this.spinners[k];
      let angle = 0;
      if (item.source === 'crank') angle = -turns * TAU;
      else if (item.source === 'input') angle = -motion.boxInputTotal * primary;
      else if (item.source === 'output') angle = motion.boxOutputTotal * primary;
      else if (item.source === 'turbine') angle = motion.turbineAngle;
      else if (item.source === 'turbine2') angle = motion.turbine2Angle;
      else if (item.source === 'charger') angle = motion.chargerAngle;
      else angle = -this.starterAngle;
      item.mesh.rotation.z = item.phase + (angle * item.ratio) % TAU;
    }
  }
}

/** Le contour d'un carter mince autour d'un nuage de points : son enveloppe convexe. */
function outlineOf(points: readonly P2R[]): P2R[] {
  const sorted = [...points].sort((p, q) => p[0] - q[0] || p[1] - q[1]);
  const cross = (o: P2R, a: P2R, c: P2R) => (a[0] - o[0]) * (c[1] - o[1]) - (a[1] - o[1]) * (c[0] - o[0]);
  const lower: P2R[] = [];
  for (const p of sorted) {
    while (lower.length >= 2 && cross(lower[lower.length - 2], lower[lower.length - 1], p) <= 1e-6) lower.pop();
    lower.push(p);
  }
  const upper: P2R[] = [];
  for (const p of [...sorted].reverse()) {
    while (upper.length >= 2 && cross(upper[upper.length - 2], upper[upper.length - 1], p) <= 1e-6) upper.pop();
    upper.push(p);
  }
  lower.pop();
  upper.pop();
  return [...lower, ...upper];
}
