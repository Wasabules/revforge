/**
 * Le variateur en trois.js, sur la scène partagée de `render3d.ts`. Les profils viennent de `cvtModel.ts` : la 3D tourne ce que la 2D
 * coupe. Les pièces avant sont coupées par le plan des deux arbres, dans le monde et non sur la pièce : elles tournent, la découpe reste,
 * et l'on voit la courroie courir dans les deux gorges. Chaque élément de la courroie est une instance ; `update` n'alloue rien.
 */
import type * as ThreeNamespace from 'three';
import type { Theme } from './canvas';
import { hatchInterior } from './clutchScene3d';
import { beltX, chamber, cylinderProfile, elementOutline, MARKS, movingFlank, sheaveProfile, type CvtGear, type CvtLayout, type CvtMotion, type Pulley } from './cvtModel';
import { extrudeOutline, helixTwist, toothOutline } from './gearboxGeometry';
import { revolve } from './mesh3d';
import { disposeObject, MeshBuilder, m34, parseColor, toGeometry, type MeshData, type Stage3D } from './render3d';

const TAU = Math.PI * 2;
type Material = ThreeNamespace.MeshStandardMaterial | ThreeNamespace.MeshLambertMaterial;
type Mesh = ThreeNamespace.Mesh;

const YAW = 0.95;
const PITCH = 0.52;
/** Pression où l'huile est à sa pleine teinte (bar). */
const FULL_BAR = 40;

interface Moving {
  pulley: Pulley;
  sheave: Mesh;
  oil: Mesh;
  oilMaterial: ThreeNamespace.MeshBasicMaterial;
}

export class CvtScene {
  readonly root: ThreeNamespace.Group;
  readonly triangles: number;
  private readonly owned: ThreeNamespace.Material[] = [];
  private readonly turningPrimary: ThreeNamespace.Object3D[] = [];
  private readonly turningSecondary: ThreeNamespace.Object3D[] = [];
  private readonly driven: ThreeNamespace.Object3D[] = [];
  private readonly ring: ThreeNamespace.Object3D[] = [];
  private readonly converter: ThreeNamespace.Object3D;
  private readonly moving: Moving[] = [];
  private readonly elements: ThreeNamespace.InstancedMesh;
  private readonly bands: ThreeNamespace.InstancedMesh;
  private readonly elementMaterial: Material;
  private readonly bandMaterial: Material;
  private readonly matrix: ThreeNamespace.Matrix4;
  private readonly cold: ThreeNamespace.Color;
  private readonly hot: ThreeNamespace.Color;
  private readonly steel: ThreeNamespace.Color;
  private readonly danger: ThreeNamespace.Color;
  /** Un élément dessiné sur combien : un rendu logiciel en saute la moitié, deux fois plus épais. */
  private readonly stride: number;
  private readonly drawn: number;
  private accent = '';

  constructor(private readonly stage: Stage3D, private readonly layout: CvtLayout, private readonly kin: CvtMotion) {
    const { THREE } = stage;
    this.root = new THREE.Group();
    this.matrix = new THREE.Matrix4();
    this.cold = new THREE.Color(0x2c3034);
    this.hot = new THREE.Color(0xd77a35);
    this.steel = new THREE.Color(0xffffff);
    this.danger = new THREE.Color(0xe0604f);
    stage.renderer.localClippingEnabled = true;
    const { primary, secondary, gears, size, gearFace, bounds, converter } = layout;
    const segments = stage.software ? 48 : 96;
    let triangles = 0;
    const add = (data: MeshData, material: ThreeNamespace.Material, u: number, v: number, list: ThreeNamespace.Object3D[] | null): Mesh => {
      const mesh = new THREE.Mesh(toGeometry(THREE, data), material);
      mesh.position.set(0, v, -u);
      mesh.frustumCulled = false;
      this.root.add(mesh);
      list?.push(mesh);
      triangles += data.indices.length / 3;
      return mesh;
    };
    const shaft = this.make(0xaab2ba, 0.85, 0.28);
    const forged = this.make(0x8b9299, 0.8, 0.4);
    const cast = this.make(0x9aa0a6, 0.55, 0.6);
    const round = (points: number[]) => revolve(points, 0, TAU, segments);

    // Le plan des deux arbres : au-dessus de lui, les pièces avant sont ôtées.
    const clip = [new THREE.Plane(new THREE.Vector3(0, -Math.cos(layout.lead), -Math.sin(layout.lead)), 0)];
    for (const pulley of [primary, secondary]) {
      const first = pulley === primary;
      const list = first ? this.turningPrimary : this.turningSecondary;
      const cutSheave = this.cut(0x9aa2a9, 0.8, 0.36, 0x6c7379, clip);
      const cutCylinder = this.cut(0x7b8187, 0.6, 0.55, 0x4e5358, clip);
      const front = pulley.fixed > 0;
      const start = first ? converter.x1 - 6 * size : -gearFace - 14 * size;
      add(round([start, 0, start, pulley.shaft, bounds.x1 - 6 * size, pulley.shaft, bounds.x1 - 6 * size, 0]), shaft, pulley.u, pulley.v, list);
      // Une cannelure sur l'arbre : c'est à elle qu'on le voit tourner, au bout.
      const key = new MeshBuilder().transform(m34.translation(m34.create(), bounds.x1 - 5 * size, pulley.shaft * 0.6, 0)).box(4 * size, pulley.shaft * 0.5, pulley.shaft * 0.35).build();
      add(key, cast, pulley.u, pulley.v, list);
      const fixed = add(round(sheaveProfile(layout, pulley, pulley.fixed, false)), front ? cutSheave : forged, pulley.u, pulley.v, list);
      fixed.position.x = pulley.flank;
      const sheave = add(round(sheaveProfile(layout, pulley, -pulley.fixed as -1 | 1, true)), front ? forged : cutSheave, pulley.u, pulley.v, list);
      add(round(cylinderProfile(layout, pulley)), front ? forged : cutCylinder, pulley.u, pulley.v, list);
      const oilMaterial = new THREE.MeshBasicMaterial({ color: 0x222222, side: THREE.DoubleSide, clippingPlanes: front ? [] : clip });
      this.owned.push(oilMaterial);
      const room = chamber(layout, pulley, pulley.least);
      const oil = add(round([0, room.r0, 0, room.r1 - 0.4, 1, room.r1 - 0.4, 1, room.r0]), oilMaterial, pulley.u, pulley.v, null);
      this.moving.push({ pulley, sheave, oil, oilMaterial });
      // Trois bossages au dos de la joue : ils tournent avec elle.
      const lugs = new MeshBuilder();
      const m = m34.create();
      const turn = m34.create();
      const side = pulley.fixed;
      const rear = side * (Math.tan((11 * Math.PI) / 180) * (pulley.rim - pulley.least) + layout.back + 1.5 * size);
      for (let k = 0; k < 3; k++) {
        m34.rotationX(turn, (k * TAU) / 3);
        lugs.transform(m34.multiply(m34.create(), turn, m34.translation(m, rear, pulley.rim * 0.68, 0))).box(4 * size, 14 * size, 9 * size);
      }
      const marks = add(lugs.build(), cast, pulley.u, pulley.v, list);
      marks.position.x = pulley.flank;
    }

    // Le réducteur et le pont, du côté du moteur.
    const teeth = (gear: CvtGear, hand: number, x0: number, face: number): MeshData => {
      const moduleN = gear.module * Math.cos(layout.helix);
      const outline = toothOutline(gear.teeth, gear.module, moduleN, layout.helix);
      return extrudeOutline(outline, x0, x0 + face, hand * helixTwist(layout.helix, face, gear.radius), gear.radius * 0.35, gear.phase);
    };
    add(teeth(gears.driver, 1, -gearFace, gearFace), forged, gears.driver.u, gears.driver.v, this.turningSecondary);
    add(teeth(gears.driven, -1, -gearFace, gearFace), forged, gears.driven.u, gears.driven.v, this.driven);
    const second = gearFace * 1.3;
    const back = -gearFace - second - 4 * size;
    const lay = gears.driven.radius * 0.36;
    const layEnd = gears.ring ? 16 * size : bounds.x1;
    add(round([back - 14 * size, 0, back - 14 * size, lay, layEnd, lay, layEnd, 0]), shaft, gears.driven.u, gears.driven.v, this.driven);
    if (gears.pinion && gears.ring) {
      add(teeth(gears.pinion, -1, back, second), forged, gears.pinion.u, gears.pinion.v, this.driven);
      add(teeth(gears.ring, 1, back, second), forged, gears.ring.u, gears.ring.v, this.ring);
      const half = gears.ring.radius * 0.2;
      add(round([converter.x0, 0, converter.x0, half, bounds.x1, half, bounds.x1, 0]), shaft, gears.ring.u, gears.ring.v, this.ring);
      const cage = gears.ring.radius * 0.5;
      add(round([back + second, half, back + second, cage, back + second + 34 * size, cage * 0.8, back + second + 34 * size, half]), cast, gears.ring.u, gears.ring.v, this.ring);
    } else {
      // Vers l'essieu arrière : une bride au bout de l'arbre.
      add(round([layEnd, 0, layEnd, lay * 2.2, layEnd + 8 * size, lay * 2.2, layEnd + 8 * size, 0]), cast, gears.driven.u, gears.driven.v, this.driven);
    }

    // Le convertisseur, fermé : sa coque tourne avec le moteur.
    const R = converter.radius;
    const { x0, x1 } = converter;
    const wide = x1 - x0;
    const shell = [x0, 0, x0, R * 0.55, x0 + wide * 0.14, R * 0.86, x0 + wide * 0.34, R, x0 + wide * 0.62, R, x0 + wide * 0.84, R * 0.84, x1 - wide * 0.05, R * 0.55, x1 - wide * 0.02, R * 0.3, x1, R * 0.3, x1, 0];
    this.converter = add(round(shell), cast, 0, 0, null);
    const lugs = new MeshBuilder();
    for (let k = 0; k < 6; k++) {
      const place = m34.multiply(m34.create(), m34.rotationX(m34.create(), (k * TAU) / 6), m34.translation(m34.create(), x0 + wide * 0.48, R, 0));
      lugs.transform(place).box(wide * 0.2, 7 * size, 20 * size);
    }
    const lugMesh = new THREE.Mesh(toGeometry(THREE, lugs.build()), forged);
    this.converter.add(lugMesh);

    // La courroie : un élément et ses deux jeux d'anneaux, répétés.
    this.stride = stage.software ? 2 : 1;
    this.drawn = Math.floor(kin.count / this.stride);
    const pitch = (kin.path.length / kin.count) * this.stride;
    this.elementMaterial = this.make(0xc4cad0, 0.75, 0.34);
    this.bandMaterial = this.make(0xf0dca8, 0.85, 0.24);
    const element = new MeshBuilder().extrude(elementOutline(layout), pitch * 0.82).build();
    const band = new MeshBuilder();
    for (const side of [1, -1]) {
      band.transform(m34.translation(m34.create(), side * (layout.beltWidth * 0.22 + 1.8 * size), 1.2 * size, 0)).box(layout.beltWidth * 0.44 - 3.6 * size, 1.8 * size, pitch * 1.06);
    }
    const bandData = band.build();
    this.elements = new THREE.InstancedMesh(toGeometry(THREE, element), this.elementMaterial, this.drawn);
    this.bands = new THREE.InstancedMesh(toGeometry(THREE, bandData), this.bandMaterial, this.drawn);
    for (const mesh of [this.elements, this.bands]) {
      mesh.frustumCulled = false;
      mesh.instanceMatrix.setUsage(THREE.DynamicDrawUsage);
      this.root.add(mesh);
    }
    this.paintMarks();
    triangles += ((element.indices.length + bandData.indices.length) / 3) * this.drawn;
    this.triangles = triangles;
    stage.scene.add(this.root);
    this.frameWhole();
  }

  frameWhole(): void {
    const b = this.layout.bounds;
    const radius = Math.hypot(b.x1 - b.x0, b.v1 - b.v0, b.u1 - b.u0) * 0.36;
    this.stage.frameOn((b.x0 + b.x1) / 2 + 20 * this.layout.size, (b.v0 + b.v1) / 2, -(b.u0 + b.u1) / 2, radius, { yaw: YAW, pitch: PITCH });
  }

  private make(color: number, metalness: number, roughness: number): Material {
    const { THREE, software } = this.stage;
    const material = software ? new THREE.MeshLambertMaterial({ color }) : new THREE.MeshStandardMaterial({ color, metalness, roughness });
    this.owned.push(material);
    return material;
  }

  private cut(color: number, metalness: number, roughness: number, cap: number, planes: ThreeNamespace.Plane[]): Material {
    const material = this.make(color, metalness, roughness);
    material.side = this.stage.THREE.DoubleSide;
    material.clippingPlanes = planes;
    hatchInterior(material, cap, this.stage.THREE);
    return material;
  }

  private paintMarks(): void {
    const every = this.drawn / MARKS;
    for (let i = 0; i < this.drawn; i++) this.elements.setColorAt(i, this.steel);
    for (let k = 0; k < MARKS; k++) {
      for (let j = 0; j < Math.max(4 / this.stride, 1); j++) this.elements.setColorAt((Math.floor(k * every) + j) % this.drawn, this.hot);
    }
    if (this.elements.instanceColor) this.elements.instanceColor.needsUpdate = true;
  }

  setTheme(theme: Theme): void {
    if (theme.accent === this.accent) return;
    this.accent = theme.accent;
    const [r, g, b] = parseColor(theme.accent);
    this.hot.setRGB(r, g, b, this.stage.THREE.SRGBColorSpace);
    this.paintMarks();
  }

  update(engineAngle: number): void {
    const { kin, layout } = this;
    for (const node of this.turningPrimary) node.rotation.x = kin.primaryAngle;
    for (const node of this.turningSecondary) node.rotation.x = kin.secondaryAngle;
    for (const node of this.driven) node.rotation.x = kin.drivenAngle;
    for (const node of this.ring) node.rotation.x = kin.ringAngle;
    this.converter.rotation.x = engineAngle;
    const press = Math.min(kin.clampBar / FULL_BAR, 1);
    for (const { pulley, sheave, oil, oilMaterial } of this.moving) {
      const radius = pulley === layout.primary ? kin.path.primary : kin.path.secondary;
      sheave.position.x = movingFlank(layout, pulley, radius);
      const room = chamber(layout, pulley, radius);
      oil.position.x = room.x0;
      oil.scale.x = room.x1 - room.x0;
      oilMaterial.color.copy(this.cold).lerp(this.hot, 0.15 + 0.75 * press);
    }
    this.elementMaterial.color.setHex(0xc4cad0);
    if (kin.slipMs > 0.3) this.elementMaterial.color.copy(this.danger);
    const from = beltX(layout, layout.primary, kin.path.primary);
    const to = beltX(layout, layout.secondary, kin.path.secondary);
    const e = kin.elements;
    const m = this.matrix.elements;
    for (let i = 0; i < this.drawn; i++) {
      const at = i * this.stride * 4;
      const c = Math.cos(e[at + 2]);
      const s = Math.sin(e[at + 2]);
      m[0] = 1; m[1] = 0; m[2] = 0;
      m[4] = 0; m[5] = s; m[6] = -c;
      m[8] = 0; m[9] = c; m[10] = s;
      m[12] = from + (to - from) * e[at + 3];
      m[13] = e[at + 1];
      m[14] = -e[at];
      this.elements.setMatrixAt(i, this.matrix);
      this.bands.setMatrixAt(i, this.matrix);
    }
    this.elements.instanceMatrix.needsUpdate = true;
    this.bands.instanceMatrix.needsUpdate = true;
  }

  dispose(): void {
    this.stage.scene.remove(this.root);
    disposeObject(this.root);
    for (const material of this.owned) material.dispose();
  }
}
