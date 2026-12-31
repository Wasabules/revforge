/**
 * Le variateur à galets en trois.js : ce que `rollerPaint2d.ts` coupe, tourné. Tout ce qui cache les galets, le ressort et les masselottes est coupé par le
 * plan des deux arbres, dans le monde : les pièces tournent, la découpe reste. `update` n'alloue rien.
 */
import type * as ThreeNamespace from 'three';
import type { Theme } from './canvas';
import { MeshBuilder, m34, parseColor, toGeometry, type Stage3D } from './render3d';
import {
  BELT_MARKS, beltOutline, drumPoints, PER_COG, plainSheave, platePoints, rampSheave, rollerBeltX, rollerDistance, ROLLER_HALF_ANGLE, SHOES, shoeArc, slidingFlank,
  type RollerLayout, type RollerMotion,
} from './rollerModel';
import { gearMesh, VariatorScene, type Material, type Mesh } from './variatorScene';

const TAU = Math.PI * 2;
const YAW = 0.9;
const PITCH = 0.55;
const RUBBER = 0x3a3d42;

export class RollerScene extends VariatorScene {
  private readonly onCrank: ThreeNamespace.Object3D[] = [];
  private readonly onSecondary: ThreeNamespace.Object3D[] = [];
  private readonly onDrum: ThreeNamespace.Object3D[] = [];
  private readonly onDriven: ThreeNamespace.Object3D[] = [];
  private readonly onRing: ThreeNamespace.Object3D[] = [];
  private readonly ramp: Mesh;
  private readonly sliding: Mesh;
  private readonly rollers: ThreeNamespace.Object3D[] = [];
  private readonly shoes: ThreeNamespace.Object3D[] = [];
  private readonly spring: Mesh;
  private readonly beltBack: ThreeNamespace.InstancedMesh;
  private readonly beltCogs: ThreeNamespace.InstancedMesh;
  private readonly rubber: Material;
  private readonly rollerMaterial: Material;
  private readonly liningMaterial: Material;
  private readonly cogs: number;
  private readonly plain: ThreeNamespace.Color;
  private readonly hot: ThreeNamespace.Color;
  private readonly tint: ThreeNamespace.Color;
  private accent = '';

  constructor(stage: Stage3D, private readonly layout: RollerLayout, private readonly kin: RollerMotion) {
    super(stage);
    const { THREE } = stage;
    this.plain = new THREE.Color(RUBBER);
    this.hot = new THREE.Color(0xd77a35);
    this.tint = new THREE.Color();
    const { add, round } = this;
    const { primary, secondary, gears, gearFace, helix, size, bounds, plate, rollerRadius, sleeve, spring, carrier, shoe, drum, back } = layout;
    const slope = Math.tan(ROLLER_HALF_ANGLE);
    const front = primary.flank + slope * (primary.rim - primary.least) + back;
    const inner = secondary.flank - slope * (secondary.rim - secondary.least) - back;
    const clip = [new THREE.Plane(new THREE.Vector3(0, -Math.cos(layout.lead), -Math.sin(layout.lead)), 0)];
    const shaft = this.make(0xaab2ba, 0.85, 0.28);
    const cast = this.make(0x9aa0a6, 0.55, 0.6);
    const forged = this.make(0x8b9299, 0.8, 0.4);
    const alloy = this.cut(0xa9b0b6, 0.7, 0.4, 0x6c7379, clip);
    const steel = this.cut(0x82888e, 0.75, 0.42, 0x555a5f, clip);

    // Le vilebrequin et la poulie menante.
    add(round([bounds.x0, 0, bounds.x0, primary.shaft, front + 9 * size, primary.shaft, front + 9 * size, 0]), shaft, 0, 0, this.onCrank);
    add(round(platePoints(layout)), steel, 0, 0, this.onCrank);
    this.ramp = add(round(rampSheave(layout)), alloy, 0, 0, this.onCrank);
    add(round(plainSheave(layout, primary, 1, primary.shaft, 6 * size)), alloy, 0, 0, this.onCrank).position.x = primary.flank;
    // Les ailettes : la joue sert de ventilateur, elle refroidit la courroie.
    const blades = new MeshBuilder();
    for (let k = 0; k < 12; k++) {
      blades.transform(m34.multiply(m34.create(), m34.rotationX(m34.create(), (k * TAU) / 12), m34.translation(m34.create(), front + 3 * size, primary.rim * 0.73, 0))).box(8 * size, primary.rim * 0.44, 1.8 * size);
    }
    add(blades.build(), this.cut(0xa9b0b6, 0.7, 0.4, 0x6c7379, clip), 0, 0, this.onCrank);
    const nut = new MeshBuilder().transform(m34.translation(m34.create(), front + 11 * size, 0, 0)).box(7 * size, primary.shaft * 2.1, primary.shaft * 2.1).build();
    add(nut, cast, 0, 0, this.onCrank);

    // Les galets : couchés en travers, entre la contre-rampe et la rampe.
    this.rollerMaterial = this.make(0xd77a35, 0.1, 0.55);
    const roller = round([-rollerRadius * 1.1, rollerRadius * 0.45, -rollerRadius * 1.1, rollerRadius, rollerRadius * 1.1, rollerRadius, rollerRadius * 1.1, rollerRadius * 0.45]);
    const core = round([-rollerRadius * 1.02, 0, -rollerRadius * 1.02, rollerRadius * 0.45, rollerRadius * 1.02, rollerRadius * 0.45, rollerRadius * 1.02, 0]);
    const rollerGeometry = toGeometry(THREE, roller);
    const coreGeometry = toGeometry(THREE, core);
    const count = Math.max(Math.round(layout.roller.rollers), 1);
    for (let k = 0; k < count; k++) {
      const turn = new THREE.Group();
      turn.rotation.x = (k * TAU) / count;
      const place = new THREE.Group();
      place.rotation.y = Math.PI / 2;
      place.position.set(plate + rollerRadius, layout.rollerInner, 0);
      place.add(new THREE.Mesh(rollerGeometry, this.rollerMaterial), new THREE.Mesh(coreGeometry, forged));
      turn.add(place);
      this.rollers.push(place);
      const holder = new THREE.Group();
      holder.add(turn);
      this.root.add(holder);
      this.onCrank.push(holder);
      this.triangles += (roller.indices.length + core.indices.length) / 3;
    }

    // La poulie menée, sur son manchon, et le ressort qui la referme.
    add(round([inner, secondary.shaft + 2 * size, inner, sleeve - 4 * size, carrier + 2 * size, sleeve - 4 * size, carrier + 2 * size, secondary.shaft + 2 * size]), steel, secondary.u, secondary.v, this.onSecondary);
    add(round(plainSheave(layout, secondary, -1, secondary.shaft + 2 * size, 0)), alloy, secondary.u, secondary.v, this.onSecondary).position.x = secondary.flank;
    this.sliding = add(round(plainSheave(layout, secondary, 1, sleeve - 4 * size, 10 * size)), alloy, secondary.u, secondary.v, this.onSecondary);
    // D'une longueur de 1 : `update` l'étire entre la joue et le porte-masselottes.
    const coil: [number, number, number][] = [];
    const turns = spring.coils * 16;
    for (let i = 0; i <= turns; i++) {
      const a = (i / 16) * TAU;
      coil.push([i / turns, spring.radius * Math.cos(a), spring.radius * Math.sin(a)]);
    }
    const free = 24 * size;
    const path = coil.map(([x, y, z]) => [x * free, y, z] as [number, number, number]);
    this.spring = add(new MeshBuilder().tube(path, spring.wire, stage.software ? 6 : 10).build(), forged, secondary.u, secondary.v, this.onSecondary);

    // Le porte-masselottes, ses trois masselottes et leur garniture.
    add(round([carrier, sleeve - 4 * size, carrier, shoe.outer - 5 * size, carrier + 4 * size, shoe.outer - 5 * size, carrier + 4 * size, sleeve - 4 * size]), steel, secondary.u, secondary.v, this.onSecondary);
    this.liningMaterial = this.make(0x5c4a3c, 0, 0.9);
    const { from, to } = shoeArc();
    const ring = (r0: number, r1: number): [number, number][] => {
      const steps = 14;
      const points: [number, number][] = [];
      for (let i = 0; i <= steps; i++) points.push([r1 * Math.cos(from + ((to - from) * i) / steps), r1 * Math.sin(from + ((to - from) * i) / steps)]);
      for (let i = steps; i >= 0; i--) points.push([r0 * Math.cos(from + ((to - from) * i) / steps), r0 * Math.sin(from + ((to - from) * i) / steps)]);
      return points;
    };
    // Du plan du contour à celui de l'arbre : x vers le haut, y vers l'arrière, l'épaisseur le long de l'arbre.
    const upright = (x: number) => {
      const m = m34.create();
      m.fill(0);
      m[2] = 1;
      m[3] = x;
      m[4] = 1;
      m[9] = 1;
      return m;
    };
    const shoeX = carrier + 6 * size + shoe.width / 2;
    const block = new MeshBuilder().transform(upright(shoeX)).extrude(ring(shoe.inner, shoe.outer - 4 * size), shoe.width).build();
    const lining = new MeshBuilder().transform(upright(shoeX)).extrude(ring(shoe.outer - 4 * size, shoe.outer), shoe.width).build();
    const blockGeometry = toGeometry(THREE, block);
    const liningGeometry = toGeometry(THREE, lining);
    for (let k = 0; k < SHOES; k++) {
      const turn = new THREE.Group();
      turn.rotation.x = (k * TAU) / SHOES;
      const place = new THREE.Group();
      place.add(new THREE.Mesh(blockGeometry, cast), new THREE.Mesh(liningGeometry, this.liningMaterial));
      turn.add(place);
      this.shoes.push(place);
      const holder = new THREE.Group();
      holder.position.set(0, secondary.v, -secondary.u);
      holder.add(turn);
      this.root.add(holder);
      this.onSecondary.push(holder);
      this.triangles += (block.indices.length + lining.indices.length) / 3;
    }

    // La cloche, son arbre qui traverse la poulie, puis le réducteur jusqu'à la roue.
    add(round(drumPoints(layout)), steel, secondary.u, secondary.v, this.onDrum);
    const start = inner - gearFace - 14 * size;
    add(round([start, 0, start, secondary.shaft, drum.back + drum.wall + 6 * size, secondary.shaft, drum.back + drum.wall + 6 * size, 0]), shaft, secondary.u, secondary.v, this.onDrum);
    const x0 = inner - gearFace - 8 * size;
    add(gearMesh(gears.driver, helix, 1, x0, gearFace), forged, gears.driver.u, gears.driver.v, this.onDrum);
    add(gearMesh(gears.driven, helix, -1, x0, gearFace), forged, gears.driven.u, gears.driven.v, this.onDriven);
    const second = gearFace * 1.2;
    const x1 = x0 - second - 3 * size;
    const lay = gears.pinion.radius * 0.5;
    add(round([x1 - 6 * size, 0, x1 - 6 * size, lay, x0 + gearFace + 6 * size, lay, x0 + gearFace + 6 * size, 0]), shaft, gears.driven.u, gears.driven.v, this.onDriven);
    add(gearMesh(gears.pinion, helix, -1, x1, second), forged, gears.pinion.u, gears.pinion.v, this.onDriven);
    add(gearMesh(gears.ring, helix, 1, x1, second), forged, gears.ring.u, gears.ring.v, this.onRing);
    const axle = 8 * size;
    add(round([bounds.x0 - 10 * size, 0, bounds.x0 - 10 * size, axle, x1 + second + 8 * size, axle, x1 + second + 8 * size, 0]), shaft, gears.ring.u, gears.ring.v, this.onRing);

    // La courroie : un dos continu, et un cran tous les `PER_COG` morceaux.
    this.rubber = this.make(0xffffff, 0, 0.85);
    this.cogs = Math.floor(kin.count / PER_COG);
    const pitch = kin.path.length / kin.count;
    const strap = new MeshBuilder().extrude(beltOutline(layout, false), pitch * 1.25).build();
    const tooth = new MeshBuilder().extrude(beltOutline(layout, true), pitch * PER_COG * 0.55).build();
    this.beltBack = new THREE.InstancedMesh(toGeometry(THREE, strap), this.rubber, kin.count);
    this.beltCogs = new THREE.InstancedMesh(toGeometry(THREE, tooth), this.rubber, this.cogs);
    for (const mesh of [this.beltBack, this.beltCogs]) {
      mesh.frustumCulled = false;
      mesh.instanceMatrix.setUsage(THREE.DynamicDrawUsage);
      this.root.add(mesh);
    }
    this.triangles += (strap.indices.length * kin.count + tooth.indices.length * this.cogs) / 3;
    this.paintMarks();
    stage.scene.add(this.root);
    const b = bounds;
    const radius = Math.hypot(b.x1 - b.x0, b.v1 - b.v0, b.u1 - b.u0) * 0.33;
    stage.frameOn((b.x0 + b.x1) / 2, (b.v0 + b.v1) / 2, -(b.u0 + b.u1) / 2, radius, { yaw: YAW, pitch: PITCH });
  }

  /** Quelques crans marqués : on voit la courroie avancer. */
  private paintMarks(): void {
    const every = this.cogs / BELT_MARKS;
    for (let i = 0; i < this.kin.count; i++) this.beltBack.setColorAt(i, this.plain);
    for (let i = 0; i < this.cogs; i++) this.beltCogs.setColorAt(i, this.plain);
    for (let k = 0; k < BELT_MARKS; k++) {
      const cog = Math.floor(k * every);
      this.beltCogs.setColorAt(cog, this.hot);
      for (let j = -1; j <= 1; j++) this.beltBack.setColorAt((cog * PER_COG + j + this.kin.count) % this.kin.count, this.hot);
    }
    if (this.beltBack.instanceColor) this.beltBack.instanceColor.needsUpdate = true;
    if (this.beltCogs.instanceColor) this.beltCogs.instanceColor.needsUpdate = true;
  }

  setTheme(theme: Theme): void {
    if (theme.accent === this.accent) return;
    this.accent = theme.accent;
    const [r, g, b] = parseColor(theme.accent);
    this.hot.setRGB(r, g, b, this.stage.THREE.SRGBColorSpace);
    this.rollerMaterial.color.copy(this.hot);
    this.paintMarks();
  }

  update(): void {
    const { kin, layout } = this;
    const { primary, secondary, spring, carrier, shoe, drum, size, back } = layout;
    for (const node of this.onCrank) node.rotation.x = kin.primaryAngle;
    for (const node of this.onSecondary) node.rotation.x = kin.secondaryAngle;
    for (const node of this.onDrum) node.rotation.x = kin.drumAngle;
    for (const node of this.onDriven) node.rotation.x = kin.drivenAngle;
    for (const node of this.onRing) node.rotation.x = kin.ringAngle;
    this.ramp.position.x = slidingFlank(layout, primary, kin.path.primary) - slidingFlank(layout, primary, primary.least);
    const distance = rollerDistance(layout, kin.share);
    for (const node of this.rollers) node.position.y = distance;
    const moved = slidingFlank(layout, secondary, kin.path.secondary);
    this.sliding.position.x = moved;
    const seat = moved + Math.tan(ROLLER_HALF_ANGLE) * (spring.radius - secondary.least) + back * 1.4 + spring.wire;
    this.spring.position.x = seat;
    this.spring.scale.x = Math.max((carrier - spring.wire - seat) / (24 * size), 0.1);
    const out = kin.shoes * (drum.inner - shoe.outer);
    for (const node of this.shoes) node.position.y = out;
    // La garniture rougit de ce qu'elle dissipe.
    this.liningMaterial.color.setHex(0x5c4a3c).lerp(this.hot, kin.heat);
    this.rubber.color.setHex(0xffffff);
    if (kin.sliding) this.rubber.color.copy(this.tint.setHex(0xff7a66));
    const from = rollerBeltX(layout, primary, kin.path.primary);
    const to = rollerBeltX(layout, secondary, kin.path.secondary);
    for (let i = 0; i < kin.count; i++) {
      this.placeElement(kin.elements, i * 4, from, to);
      this.beltBack.setMatrixAt(i, this.matrix);
      if (i % PER_COG === 0 && i / PER_COG < this.cogs) this.beltCogs.setMatrixAt(i / PER_COG, this.matrix);
    }
    this.beltBack.instanceMatrix.needsUpdate = true;
    this.beltCogs.instanceMatrix.needsUpdate = true;
  }
}
