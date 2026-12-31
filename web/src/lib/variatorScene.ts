/** Le socle des scènes 3D d'un variateur (`cvtScene.ts`, `rollerScene.ts`) : ses matières, ses pièces de révolution, ses pignons et sa courroie. */
import type * as ThreeNamespace from 'three';
import { hatchInterior } from './clutchScene3d';
import type { CvtGear } from './cvtModel';
import { extrudeOutline, helixTwist, toothOutline } from './gearboxGeometry';
import { revolve } from './mesh3d';
import { disposeObject, toGeometry, type MeshData, type Stage3D } from './render3d';

export type Material = ThreeNamespace.MeshStandardMaterial | ThreeNamespace.MeshLambertMaterial;
export type Mesh = ThreeNamespace.Mesh;

/** Une roue dentée posée le long de son arbre, de `x0` à `x0 + face`. */
export function gearMesh(gear: CvtGear, helix: number, hand: number, x0: number, face: number): MeshData {
  const outline = toothOutline(gear.teeth, gear.module, gear.module * Math.cos(helix), helix);
  return extrudeOutline(outline, x0, x0 + face, hand * helixTwist(helix, face, gear.radius), gear.radius * 0.35, gear.phase);
}

export abstract class VariatorScene {
  readonly root: ThreeNamespace.Group;
  triangles = 0;
  protected readonly owned: ThreeNamespace.Material[] = [];
  protected readonly matrix: ThreeNamespace.Matrix4;
  private readonly segments: number;

  constructor(protected readonly stage: Stage3D) {
    this.root = new stage.THREE.Group();
    this.matrix = new stage.THREE.Matrix4();
    this.segments = stage.software ? 48 : 96;
    stage.renderer.localClippingEnabled = true;
  }

  /** Une pièce, son axe en (u, v). `list` : celles qui tournent ensemble. */
  protected readonly add = (data: MeshData, material: ThreeNamespace.Material, u: number, v: number, list: ThreeNamespace.Object3D[] | null): Mesh => {
    const mesh = new this.stage.THREE.Mesh(toGeometry(this.stage.THREE, data), material);
    mesh.position.set(0, v, -u);
    mesh.frustumCulled = false;
    this.root.add(mesh);
    list?.push(mesh);
    this.triangles += data.indices.length / 3;
    return mesh;
  };

  protected readonly round = (points: number[]): MeshData => revolve(points, 0, Math.PI * 2, this.segments);

  protected make(color: number, metalness: number, roughness: number): Material {
    const { THREE, software } = this.stage;
    const material = software ? new THREE.MeshLambertMaterial({ color }) : new THREE.MeshStandardMaterial({ color, metalness, roughness });
    this.owned.push(material);
    return material;
  }

  /** Une matière coupée par ces plans, l'intérieur de la pièce teinté comme une coupe. */
  protected cut(color: number, metalness: number, roughness: number, cap: number, planes: ThreeNamespace.Plane[]): Material {
    const material = this.make(color, metalness, roughness);
    material.side = this.stage.THREE.DoubleSide;
    material.clippingPlanes = planes;
    hatchInterior(material, cap, this.stage.THREE);
    return material;
  }

  /** Pose dans `matrix` l'élément de courroie écrit en `at`, dont le milieu passe de `from` à `to` le long des arbres. */
  protected placeElement(e: Float64Array, at: number, from: number, to: number): void {
    const m = this.matrix.elements;
    const c = Math.cos(e[at + 2]);
    const s = Math.sin(e[at + 2]);
    m[0] = 1; m[1] = 0; m[2] = 0;
    m[4] = 0; m[5] = s; m[6] = -c;
    m[8] = 0; m[9] = c; m[10] = s;
    m[12] = from + (to - from) * e[at + 3];
    m[13] = e[at + 1];
    m[14] = -e[at];
  }

  dispose(): void {
    this.stage.scene.remove(this.root);
    disposeObject(this.root);
    for (const material of this.owned) material.dispose();
  }
}
