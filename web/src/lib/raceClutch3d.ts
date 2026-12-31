/**
 * Le modèle 3D de l'embrayage d'une moto ou d'une monoplace. Les profils viennent de `raceClutch.ts` : la 3D tourne ce que la
 * 2D coupe. Comme sur celui d'une voiture, le quart retiré l'est dans le monde : les pièces tournent, la découpe reste.
 * `update` n'alloue rien.
 */
import type * as ThreeNamespace from 'three';
import type { ClutchLive } from './clutchDraw2d';
import { hatchInterior, LOOK, revolve } from './clutchScene3d';
import { SIZE_REFERENCE } from './machine';
import { RACE_LIFT_SCALE, raceAngle, raceDiaphragmX, raceOffset, type RaceClutchFrame, type RaceClutchLayout, type RaceClutchPart, type RaceMaterial } from './raceClutch';
import { m34, type MeshData, MeshBuilder, type Stage3D, toGeometry } from './render3d';

const TAU = Math.PI * 2;
type Material = ThreeNamespace.MeshStandardMaterial | ThreeNamespace.MeshLambertMaterial;
type P2 = [number, number];
type P3 = [number, number, number];

/** Y d'un `MeshBuilder` devient l'axe de l'embrayage, X ; Z d'une roue dentée aussi. */
const yToX = m34.rotationZ(m34.create(), -Math.PI / 2);
const zToX = m34.rotationY(m34.create(), Math.PI / 2);
const at = (x: number, y: number, z: number) => m34.translation(m34.create(), x, y, z);
const onAxis = (x: number, y: number, z: number, turn = yToX) => m34.multiply(m34.create(), at(x, y, z), turn);

const RACE_LOOK: Record<'carbon' | 'alloy', (typeof LOOK)['cast']> = {
  carbon: { base: 'casting', color: 0x33353a, roughness: 0.6, metalness: 0.15, cap: 0x54575e },
  alloy: { base: 'forged', color: 0xa9aeb3, roughness: 0.42, metalness: 0.7, cap: 0x8b9197 },
};
/** Ce qui enferme l'embrayage ne se montre que derrière lui. */
const ENCLOSING = new Set(['cover', 'bell', 'caseWall', 'leftWall', 'boxWall']);

interface Node {
  node: ThreeNamespace.Object3D;
  part: Pick<RaceClutchPart, 'group' | 'rank' | 'drive'>;
}

export class RaceClutchScene {
  private readonly stage: Stage3D;
  private readonly layout: RaceClutchLayout;
  readonly root: ThreeNamespace.Group;
  private readonly nodes = new Map<string, Node>();
  private readonly list: Node[] = [];
  private readonly materials = new Map<RaceMaterial, Material>();
  private readonly owned: ThreeNamespace.Material[] = [];
  private readonly geometries: ThreeNamespace.BufferGeometry[] = [];
  private readonly clip: ThreeNamespace.Plane[];
  private readonly lining: Material;
  private readonly plain: Material;
  private readonly hot: ThreeNamespace.Color;
  private pinion: ThreeNamespace.Object3D | null = null;
  private springs: ThreeNamespace.InstancedMesh | null = null;
  private readonly matrix: ThreeNamespace.Matrix4;
  private readonly diaphragm: { mesh: ThreeNamespace.Mesh; radii: Float32Array; sides: Float32Array } | null = null;
  private readonly fluid: ThreeNamespace.Mesh;
  private command: ThreeNamespace.Object3D | null = null;
  private spool: ThreeNamespace.Object3D | null = null;
  triangles = 0;

  constructor(stage: Stage3D, layout: RaceClutchLayout) {
    this.stage = stage;
    this.layout = layout;
    const { THREE } = stage;
    this.root = new THREE.Group();
    this.matrix = new THREE.Matrix4();
    this.hot = new THREE.Color();
    stage.scene.add(this.root);
    stage.renderer.localClippingEnabled = true;
    this.clip = [new THREE.Plane(new THREE.Vector3(0, -1, 0), 0), new THREE.Plane(new THREE.Vector3(0, 0, -1), 0)];
    this.lining = this.make(layout.wet ? 'friction' : 'carbon');
    this.plain = layout.wet ? this.make('steel') : this.lining;
    this.build();
    if (layout.springs) this.buildSprings();
    if (layout.primary) this.buildPinion();
    if (layout.diaphragm) this.diaphragm = this.buildDiaphragm();
    this.buildBolts();
    this.fluid = this.buildCommand();
    this.buildReference();
    this.frameWhole();
  }

  frameWhole(): void {
    const l = this.layout;
    const element = this.stage.renderer.domElement;
    const narrow = element.clientWidth < 1.2 * element.clientHeight;
    const wide = l.xMax - l.xMin;
    this.stage.frameOn((l.xMax + l.xMin) / 2, (l.rMax + l.rMin) / 2 - 4, 0, narrow ? wide * 0.56 : Math.max((l.rMax - l.rMin) * 0.56, wide * 0.36), { yaw: 0.42, pitch: 0.2 });
    this.stage.resetView();
  }

  /** L'empilage de près, par la découpe. */
  frameBearing(): void {
    const l = this.layout;
    this.stage.frameOn((l.x0 + l.xe) / 2 + 4, (l.ro + l.ri) / 2, 0, l.stack * 0.85, { yaw: 0.3, pitch: 0.14 });
    this.stage.resetView();
  }

  private basic(key: RaceMaterial): Material {
    const { THREE } = this.stage;
    const look = key === 'carbon' || key === 'alloy' ? RACE_LOOK[key] : LOOK[key];
    const base = this.stage.materials[look.base];
    if (this.stage.software) return new THREE.MeshLambertMaterial({ color: look.color ?? base.color.getHex() });
    const material = (base as ThreeNamespace.MeshStandardMaterial).clone();
    if (look.color !== undefined) material.color.setHex(look.color);
    if (look.roughness !== undefined) material.roughness = look.roughness;
    if (look.metalness !== undefined) material.metalness = look.metalness;
    return material;
  }

  private make(key: RaceMaterial): Material {
    const { THREE } = this.stage;
    const material = this.basic(key);
    material.side = THREE.DoubleSide;
    material.clippingPlanes = this.clip;
    material.clipIntersection = true;
    hatchInterior(material, (key === 'carbon' || key === 'alloy' ? RACE_LOOK[key] : LOOK[key]).cap, THREE);
    this.owned.push(material);
    return material;
  }

  private material(key: RaceMaterial): Material {
    let material = this.materials.get(key);
    if (!material) {
      material = this.make(key);
      this.materials.set(key, material);
    }
    return material;
  }

  private whole(key: RaceMaterial): Material {
    const material = this.basic(key);
    this.owned.push(material);
    return material;
  }

  private node(part: Pick<RaceClutchPart, 'group' | 'rank' | 'drive'>): ThreeNamespace.Object3D {
    const key = `${part.group}/${part.rank}/${part.drive}`;
    let entry = this.nodes.get(key);
    if (!entry) {
      entry = { node: new this.stage.THREE.Group(), part: { group: part.group, rank: part.rank, drive: part.drive } };
      this.root.add(entry.node);
      this.nodes.set(key, entry);
      this.list.push(entry);
    }
    return entry.node;
  }

  private mesh(parent: ThreeNamespace.Object3D, data: MeshData, material: ThreeNamespace.Material): ThreeNamespace.Mesh {
    const geometry = toGeometry(this.stage.THREE, data);
    this.geometries.push(geometry);
    this.triangles += data.indices.length / 3;
    const mesh = new this.stage.THREE.Mesh(geometry, material);
    mesh.frustumCulled = false;
    parent.add(mesh);
    return mesh;
  }

  /** Un secteur du même profil, répété : les doigts de la cloche, les languettes d'un disque. */
  private sectors(builder: MeshBuilder, points: number[], count: number, share: number, shift: number): void {
    for (let k = 0; k < count; k++) {
      const middle = ((k + shift) / count) * TAU;
      const half = (TAU / count) * share * 0.5;
      builder.add(revolve(points, middle - half, middle + half, 5));
    }
  }

  private build(): void {
    const l = this.layout;
    const fine = this.stage.software ? 48 : 84;
    const groups = new Map<string, { builder: MeshBuilder; part: RaceClutchPart; material: ThreeNamespace.Material }>();
    const take = (part: RaceClutchPart, material: ThreeNamespace.Material) => {
      const key = `${part.group}/${part.rank}/${part.drive}/${material.uuid}`;
      let entry = groups.get(key);
      if (!entry) {
        entry = { builder: new MeshBuilder(), part, material };
        groups.set(key, entry);
      }
      return entry.builder;
    };
    for (const part of l.parts) {
      const pack = part.group === 'pack';
      const material = pack ? (part.material === 'steel' ? this.plain : this.lining) : part.material === 'carbon' ? this.lining : this.material(part.material);
      const builder = take(part, material);
      if (part.id === 'basketFingers' || part.id === 'cageLegs') {
        // Entre les doigts, la place des languettes.
        this.sectors(builder, part.points, l.fingers, 0.68, 0.5);
        continue;
      }
      if (ENCLOSING.has(part.id)) {
        builder.add(revolve(part.points, Math.PI, TAU, 40));
        continue;
      }
      if (part.id === 'primaryGear' && l.primary) {
        const { wheel, wheelTeeth, x0, x1 } = l.primary;
        builder.transform(onAxis((x0 + x1) / 2, 0, 0, zToX)).gear(wheelTeeth, wheel - 2, wheel + 1.6, x1 - x0, wheel * 0.84).transform(null);
        builder.add(revolve([-4, wheel * 0.85, -4, 24, -9, 24, -9, wheel * 0.85], 0, TAU, fine));
        continue;
      }
      if (part.id === 'needles' || part.id === 'raceBalls') {
        const [x0, r0, , r1, x1] = part.points;
        const r = (r1 - r0) / 2;
        const count = part.id === 'needles' ? 22 : 16;
        for (let k = 0; k < count; k++) {
          const a = (k / count) * TAU;
          const matrix = onAxis((x0 + x1) / 2, Math.cos(a) * (r0 + r), Math.sin(a) * (r0 + r));
          if (part.id === 'needles') builder.transform(matrix).cylinder(r, x1 - x0, 8);
          else builder.transform(matrix).sphere(Math.min(r, (x1 - x0) / 2), 12, 8);
        }
        builder.transform(null);
        continue;
      }
      builder.add(revolve(part.points, 0, TAU, part.points.length > 20 ? 56 : fine));
      if (pack && part.drive === 'basket') {
        // Les languettes, dans les créneaux de la cloche ou de la cage.
        const x0 = part.points[0];
        const x1 = part.points[4];
        const outer = part.points[3];
        this.sectors(builder, [x0, outer - 1, x0, l.R - 0.6, x1, l.R - 0.6, x1, outer - 1], l.fingers, 0.26, 0);
      }
    }
    for (const entry of groups.values()) this.mesh(this.node(entry.part), entry.builder.build(), entry.material);

    // Les cannelures : de la noix ou du moyeu, et de l'arbre au-delà de la boîte.
    const teeth = l.wet ? 40 : 30;
    const outer = l.wet ? l.ri - 3 : (24 * l.size.outer) / 97;
    const splines = new MeshBuilder();
    for (let k = 0; k < teeth; k++) {
      const a = (k / teeth) * TAU;
      const turn = m34.multiply(m34.create(), m34.rotationX(m34.create(), a), at((l.x0 + l.xe) / 2, outer + 0.3, 0));
      splines.transform(turn).box(l.stack, 1.8, ((TAU * outer) / teeth) * 0.45);
    }
    this.mesh(this.node({ group: 'hub', rank: -1, drive: null }), splines.build(), this.material(l.wet ? 'alloy' : 'steel'));
  }

  /** Les ressorts d'une moto, leurs godets dans le plateau, et les plots de la noix qui portent leurs vis. */
  private buildSprings(): void {
    const l = this.layout;
    const s = l.springs!;
    const hub = this.node({ group: 'hub', rank: -1, drive: null });
    const plate = this.node({ group: 'plate', rank: -1, drive: null });
    const cups = new MeshBuilder();
    const posts = new MeshBuilder();
    const bolts = new MeshBuilder();
    const wide = s.coil + s.wire;
    for (let k = 0; k < s.count; k++) {
      const a = (k / s.count) * TAU + TAU / 4 / s.count;
      const y = Math.cos(a) * s.at;
      const z = Math.sin(a) * s.at;
      cups.transform(onAxis(s.from, y, z)).lathe([[5, 0], [5, -2.4], [wide + 2.6, -2.4], [wide + 2.6, l.xe + 6.6 - s.from], [wide + 0.6, l.xe + 6.6 - s.from], [wide + 0.6, 0], [5, 0]], 24);
      posts.transform(onAxis((17 + s.to) / 2, y, z)).cylinder(4.4, s.to - 17, 12);
      bolts.transform(onAxis(s.to + 1, y, z)).cylinder(wide, 2, 20);
      bolts.transform(onAxis(s.to + 4.5, y, z)).cylinder(5, 5, 6);
    }
    this.mesh(plate, cups.build(), this.material('alloy'));
    this.mesh(hub, posts.build(), this.material('alloy'));
    this.mesh(hub, bolts.build(), this.material('steel'));

    // Le ressort à sa longueur embrayée, raccourci le long de l'axe à chaque image.
    const path: P3[] = [];
    const turns = 6;
    const samples = turns * (this.stage.software ? 8 : 14);
    for (let k = 0; k <= samples; k++) {
      const u = k / samples;
      path.push([u * (s.to - s.from), Math.cos(u * turns * TAU) * s.coil, Math.sin(u * turns * TAU) * s.coil]);
    }
    const geometry = toGeometry(this.stage.THREE, new MeshBuilder().tube(path, s.wire * 0.5, 6).build());
    this.geometries.push(geometry);
    this.triangles += (geometry.index!.count / 3) * s.count;
    this.springs = new this.stage.THREE.InstancedMesh(geometry, this.material('race'), s.count);
    this.springs.frustumCulled = false;
    hub.add(this.springs);
  }

  /** Le vilebrequin et son pignon primaire. */
  private buildPinion(): void {
    const { centre, pinion, pinionTeeth, x0, x1 } = this.layout.primary!;
    const node = new this.stage.THREE.Group();
    node.position.y = centre;
    this.root.add(node);
    this.pinion = node;
    const gear = new MeshBuilder().transform(onAxis((x0 + x1) / 2, 0, 0, zToX)).gear(pinionTeeth, pinion - 2, pinion + 1.6, x1 - x0 + 1, 16);
    this.mesh(node, gear.build(), this.material('ring'));
    const shaft = new MeshBuilder();
    shaft.add(revolve([-64, 0, -64, 17, 14, 17, 14, 0], 0, TAU, 40));
    // Le dernier flasque : une masse d'un côté, le bras de l'autre.
    const web: P2[] = [];
    for (let k = 0; k <= 12; k++) {
      const a = Math.PI + (k / 12 - 0.5) * 2.2;
      web.push([Math.cos(a) * 42, Math.sin(a) * 42]);
    }
    for (let k = 0; k <= 6; k++) {
      const a = (k / 6 - 0.5) * 2.2;
      web.push([20 + Math.cos(a) * 20, Math.sin(a) * 20]);
    }
    shaft.transform(onAxis(-46, 0, 0, zToX)).extrude(web, 16, 30);
    this.mesh(node, shaft.build(), this.material('crank'));
  }

  /** Le diaphragme : ses sommets glissent le long de l'axe, selon leur rayon. */
  private buildDiaphragm(): { mesh: ThreeNamespace.Mesh; radii: Float32Array; sides: Float32Array } {
    const { fulcrumR, tipR, fingers } = this.layout.diaphragm!;
    const builder = new MeshBuilder();
    const ring = fulcrumR * 0.84;
    const steps = 5;
    for (let k = 0; k < fingers; k++) {
      const a = (k / fingers) * TAU;
      const left: P2[] = [];
      const right: P2[] = [];
      for (let s = 0; s <= steps; s++) {
        const r = tipR + ((ring - tipR) * s) / steps;
        const half = (TAU / fingers) * (0.34 + (0.08 * s) / steps);
        left.push([Math.cos(a - half) * r, Math.sin(a - half) * r]);
        right.push([Math.cos(a + half) * r, Math.sin(a + half) * r]);
      }
      builder.transform(zToX).extrude([...left, ...right.reverse()], 2, 5);
    }
    builder.transform(null).add(revolve([-1, ring - 0.4, -1, fulcrumR + 1.5, 1, fulcrumR + 1.5, 1, ring - 0.4], 0, TAU, 72));
    const data = builder.build();
    const mesh = this.mesh(this.node({ group: 'basket', rank: -1, drive: null }), data, this.material('race'));
    const count = data.positions.length / 3;
    const radii = new Float32Array(count);
    const sides = new Float32Array(count);
    for (let k = 0; k < count; k++) {
      radii[k] = Math.hypot(data.positions[k * 3 + 1], data.positions[k * 3 + 2]);
      sides[k] = data.positions[k * 3];
    }
    return { mesh, radii, sides };
  }

  /** Les vis : de la cage sur le vilebrequin, ou les ressorts d'amortisseur entre la roue primaire et la cloche. */
  private buildBolts(): void {
    const l = this.layout;
    const s = l.size.outer / 97;
    if (!l.primary) {
      const heads = new MeshBuilder();
      for (let k = 0; k < 8; k++) {
        const a = (k / 8) * TAU;
        heads.transform(onAxis(4.6, Math.cos(a) * 26 * s, Math.sin(a) * 26 * s)).cylinder(3.4 * s, 4, 6);
      }
      this.mesh(this.node({ group: 'basket', rank: -1, drive: null }), heads.build(), this.material('steel'));
      const nuts = new MeshBuilder();
      for (let k = 0; k < l.fingers; k++) {
        const a = ((k + 0.5) / l.fingers) * TAU;
        nuts.transform(onAxis(l.xe + 18.6, Math.cos(a) * (l.R - 4), Math.sin(a) * (l.R - 4))).cylinder(3 * s, 3.4, 6);
      }
      this.mesh(this.node({ group: 'basket', rank: -1, drive: null }), nuts.build(), this.material('steel'));
      return;
    }
    const cush = new MeshBuilder();
    const r = l.primary.wheel * 0.62;
    for (let k = 0; k < 6; k++) {
      const a = (k / 6) * TAU;
      const turn = m34.multiply(m34.create(), m34.rotationX(m34.create(), a), at(-6, r, 0));
      const path: P3[] = [];
      for (let i = 0; i <= 40; i++) {
        const u = i / 40;
        path.push([Math.cos(u * 5 * TAU) * 4.6, Math.sin(u * 5 * TAU) * 4.6, (u - 0.5) * 24]);
      }
      cush.transform(turn).tube(path, 1.1, 5);
    }
    this.mesh(this.node({ group: 'basket', rank: -1, drive: null }), cush.build(), this.material('steel'));
  }

  /** Le récepteur et ce qui le commande : le levier d'une moto, la palette et l'électrovanne d'une monoplace. */
  private buildCommand(): ThreeNamespace.Mesh {
    const l = this.layout;
    const { THREE } = this.stage;
    const fluid = new THREE.MeshLambertMaterial({ color: 0xc99a3c, emissive: 0x4a3510, side: THREE.DoubleSide, clippingPlanes: this.clip, clipIntersection: true });
    this.owned.push(fluid);
    const s = l.slave;
    // Une colonne d'un millimètre, étirée à chaque image entre le piston et le fond.
    const column = this.mesh(this.root, revolve([0, s.inner, 0, s.outer, 1, s.outer, 1, s.inner], 0, TAU, 40), fluid);
    const y0 = l.rMax - 18;
    const hose: P3[] = l.primary
      ? [[-134, 17, 0], [-134, y0 - 46, 0], [-134, y0 - 20, 0], [-128, y0 - 6, 0]]
      : [[s.end - 6, s.outer + 4, 0], [s.end - 6, y0 - 8, 0], [s.end - 2, y0 - 1, 0], [s.end + 12, y0, 0]];
    this.mesh(this.root, new MeshBuilder().tube(hose, 2.4, 10).build(), this.whole('rubber'));
    const node = new THREE.Group();
    this.root.add(node);
    this.command = node;
    if (l.primary) {
      this.mesh(this.root, new MeshBuilder().transform(onAxis(-156, y0, 0)).lathe([[0, -20], [6, -20], [7.4, -18], [7.4, 18], [6, 20], [0, 20]], 24).build(), this.whole('rubber'));
      this.mesh(this.root, new MeshBuilder().transform(onAxis(-117, y0, 0)).cylinder(8, 34, 24).build(), this.whole('housing'));
      node.position.set(-101, y0 - 13, 0);
      const lever: P2[] = [[4, 14], [-4, 3], [-32, 1], [-73, -8], [-72, -13], [-30, -6], [6, -4], [9, 13]];
      this.mesh(node, new MeshBuilder().extrude(lever, 8, 40).build(), this.whole('lever'));
    } else {
      const x = s.end + 12;
      const glass = this.stage.materials.ghost.clone();
      glass.opacity = 0.35;
      this.owned.push(glass);
      const box = this.mesh(this.root, new MeshBuilder().transform(at(x + 17, y0, 0)).box(34, 18, 18).build(), glass);
      box.renderOrder = 11;
      const spool = new MeshBuilder();
      for (const from of [7.5, 16.5]) spool.transform(onAxis(x + from, y0, 0)).cylinder(3.8, 5, 18);
      spool.transform(onAxis(x + 12, y0, 0)).cylinder(1.2, 13, 10);
      this.spool = new THREE.Group();
      this.root.add(this.spool);
      this.mesh(this.spool, spool.build(), this.whole('steel'));
      const px = l.xMax - 9;
      this.mesh(this.root, new MeshBuilder().tube([[x + 17, y0 - 9, 0], [x + 17, y0 - 18, 0], [px - 3, y0 - 18, 0]], 0.9, 6).build(), this.whole('lever'));
      const rim: P3[] = [];
      for (let k = 0; k <= 10; k++) {
        const a = (k / 10 - 0.5) * 1.1;
        rim.push([px + 6, y0 - 2 + Math.sin(a) * 40, 34 - Math.cos(a) * 34]);
      }
      this.mesh(this.root, new MeshBuilder().tube(rim, 5, 14).build(), this.whole('rubber'));
      node.position.set(px - 3, y0 - 18, 0);
      this.mesh(node, new MeshBuilder().transform(at(0, 12, 0)).box(2.6, 26, 18).build(), this.whole('lever'));
    }
    return column;
  }

  /** La canette de 33 cl de la vue du moteur, au même endroit de l'image : la taille se lit d'un coup d'œil. */
  private buildReference(): void {
    const l = this.layout;
    const { diameter, height } = SIZE_REFERENCE;
    const r = diameter / 2;
    const can = new MeshBuilder().transform(at(l.xMax - 10, l.rMin, -r - 24)).lathe([
      [0, 5], [r * 0.76, 0], [r * 0.82, 0], [r, 9], [r, height - 13], [r * 0.82, height - 1.5], [r * 0.82, height], [r * 0.77, height], [r * 0.75, height - 5], [0, height - 5],
    ], 32, 40);
    this.mesh(this.root, can.build(), this.whole('alloy'));
  }

  update(frame: RaceClutchFrame, live: ClutchLive): void {
    const l = this.layout;
    for (let k = 0; k < this.list.length; k++) {
      const { node, part } = this.list[k];
      node.position.x = raceOffset(l, part, frame);
      node.rotation.x = raceAngle(part, frame);
    }
    if (this.pinion) this.pinion.rotation.x = frame.crankAngle;
    if (this.springs) {
      const s = l.springs!;
      const from = s.from + frame.lift * RACE_LIFT_SCALE;
      for (let k = 0; k < s.count; k++) {
        const a = (k / s.count) * TAU + TAU / 4 / s.count;
        this.matrix.makeScale((s.to - from) / (s.to - s.from), 1, 1);
        this.matrix.setPosition(from, Math.cos(a) * s.at, Math.sin(a) * s.at);
        this.springs.setMatrixAt(k, this.matrix);
      }
      this.springs.instanceMatrix.needsUpdate = true;
    }
    if (this.diaphragm) {
      const { mesh, radii, sides } = this.diaphragm;
      const position = mesh.geometry.attributes.position as ThreeNamespace.BufferAttribute;
      const data = position.array as Float32Array;
      for (let k = 0; k < radii.length; k++) data[k * 3] = raceDiaphragmX(l, frame, radii[k]) + sides[k];
      position.needsUpdate = true;
    }
    const s = l.slave;
    const piston = s.rest + (s.way * frame.rod * (l.lever > 1 ? 1 : RACE_LIFT_SCALE));
    this.fluid.position.x = Math.min(piston, s.end);
    this.fluid.scale.x = Math.abs(s.end - piston);
    if (this.command) this.command.rotation.z = l.primary ? -frame.command * 0.2 : -frame.command * 0.32;
    if (this.spool) this.spool.position.x = frame.command * 7;
    this.heat(live.heat);
  }

  /** Les disques prennent la température calculée, avec les mêmes seuils qu'en 2D : une garniture brunit, le carbone rougit bien plus tard. */
  private heat(celsius: number): void {
    const wet = this.layout.wet;
    const from = wet ? 120 : 480;
    const glow = Math.min(Math.max((celsius - from) / 400, 0), 1);
    if (wet) {
      const brown = Math.min(Math.max((celsius - 150) / 150, 0), 1);
      this.lining.color.setRGB(0.165 + 0.2 * brown, 0.09 - 0.05 * brown, 0.043 - 0.03 * brown);
    }
    this.hot.setRGB(glow, glow * 0.25, glow * 0.04);
    this.lining.emissive.copy(this.hot);
    this.lining.emissiveIntensity = glow * 1.4;
    this.plain.emissive.copy(this.hot);
    this.plain.emissiveIntensity = glow * (wet ? 0.7 : 1.4);
  }

  dispose(): void {
    this.stage.scene.remove(this.root);
    for (const geometry of this.geometries) geometry.dispose();
    for (const material of this.owned) material.dispose();
    this.springs?.dispose();
  }
}
