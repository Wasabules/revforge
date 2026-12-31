// Une moto ou un scooter et son pilote, une monoplace : des formes simples, posées sur les cotes du montage (essieux, roues, siège). La caisse porte le
// tout ; seuls la fourche, les triangles et le buste du pilote bougent, menés par les sorties de la brique.
import * as THREE from 'three';

const UP = new THREE.Vector3(0, 1, 0);

/** Une barre de rayon 1 et de longueur 1, qu'on tend entre deux points. */
function rod(material, radius) {
  const mesh = new THREE.Mesh(new THREE.CylinderGeometry(1, 1, 1, 12), material);
  mesh.castShadow = true;
  mesh.userData.radius = radius;
  return mesh;
}

const span = new THREE.Vector3();
function stretch(mesh, a, b) {
  span.subVectors(b, a);
  const length = Math.max(span.length(), 1e-4);
  mesh.position.addVectors(a, b).multiplyScalar(0.5);
  mesh.scale.set(mesh.userData.radius, length, mesh.userData.radius);
  mesh.quaternion.setFromUnitVectors(UP, span.divideScalar(length));
}

function ball(material, x, y, z) {
  const mesh = new THREE.Mesh(new THREE.SphereGeometry(1, 20, 14), material);
  mesh.scale.set(x, y, z);
  mesh.castShadow = true;
  return mesh;
}

function box(material, x, y, z) {
  const mesh = new THREE.Mesh(new THREE.BoxGeometry(x, y, z), material);
  mesh.castShadow = true;
  return mesh;
}

const material = (color, roughness = 0.5, metalness = 0) => new THREE.MeshStandardMaterial({ color, roughness, metalness });

/**
 * La moto. `at(x, y, z)` : du repère de la voiture (au sol, au milieu de sa longueur) au groupe ; `centre(i)` : le centre de la roue i.
 * Rend `{ group, update(out) }`.
 */
export function buildMotorcycle(mount, at) {
  const group = new THREE.Group();
  const paint = material(0xb3202c, 0.35, 0.2), dark = material(0x1f2124, 0.8), metal = material(0x8f959c, 0.35, 0.7);
  const visor = material(0x101418, 0.1, 0.4);
  const front = mount.axleXM[0] + mount.acousticOffset[0], rear = mount.axleXM[1] + mount.acousticOffset[0];
  const L = front - rear, rF = mount.tyreRadiusM[0], rR = mount.tyreRadiusM[1];
  const x = (share) => rear + share * L;

  const add = (mesh, position) => {
    mesh.position.copy(position);
    group.add(mesh);
    return mesh;
  };
  const fixed = (mat, radius, a, b) => {
    const mesh = rod(mat, radius);
    stretch(mesh, a, b);
    group.add(mesh);
    return mesh;
  };
  // Le moteur, le cadre, le réservoir, la selle et sa coque, la tête de fourche.
  add(box(metal, 0.36 * L, 0.3, 0.34), at(x(0.52), 0, 0.42));
  add(box(dark, 0.3 * L, 0.12, 0.26), at(x(0.5), 0, 0.22));
  const head = at(x(0.8), 0, 0.86), pivot = at(x(0.33), 0, 0.42);
  for (const side of [-1, 1]) fixed(dark, 0.028, at(x(0.8), 0.06 * side, 0.84), at(x(0.35), 0.13 * side, 0.46));
  add(ball(paint, 0.2 * L, 0.15, 0.16), at(x(0.6), 0, 0.8));
  add(box(dark, 0.26 * L, 0.06, 0.22), at(x(0.36), 0, 0.79));
  const tail = add(box(paint, 0.26 * L, 0.09, 0.17), at(x(0.14), 0, 0.88));
  tail.rotation.z = -0.18;
  add(box(material(0xd11a2a, 0.3), 0.03, 0.04, 0.12), at(x(0.0), 0, 0.9)).material.emissive.setHex(0x5a0a10);
  add(ball(paint, 0.13 * L, 0.17, 0.17), at(x(0.87), 0, 0.92));
  add(ball(material(0xfff6d8, 0.2), 0.04, 0.05, 0.1), at(x(0.965), 0, 0.92)).material.emissive.setHex(0x6b6040);
  add(ball(visor, 0.09 * L, 0.11, 0.12), at(x(0.86), 0, 1.03));
  fixed(metal, 0.05, at(x(0.45), -0.15, 0.24), at(x(0.02), -0.2, 0.46));

  // Le pilote : le bassin sur la selle, le buste penché vers le guidon ; il se décale de ce que dit la brique.
  return rideable(group, at, x, head, pivot, { hips: [0.36, 0.9], shoulders: [0.66, 1.33], grip: 0.05, foot: [0.36, 0.19, 0.36], knee: [0.2, 0.12, 0.06], down: [0.42, 0.36] });
}

/**
 * Le scooter : une coque sous la selle, un plancher plat où se posent les pieds, un tablier devant les jambes, et le bloc moteur qui bat
 * avec la roue arrière. Même contrat que la moto.
 */
export function buildScooter(mount, at) {
  const group = new THREE.Group();
  const paint = material(0x3d8f86, 0.35, 0.15), dark = material(0x1f2124, 0.8), metal = material(0x8f959c, 0.35, 0.7);
  const front = mount.axleXM[0] + mount.acousticOffset[0], rear = mount.axleXM[1] + mount.acousticOffset[0];
  const L = front - rear, r = mount.tyreRadiusM[1];
  const x = (share) => rear + share * L;
  const add = (mesh, position, tilt = 0) => {
    mesh.position.copy(position);
    mesh.rotation.z = tilt;
    group.add(mesh);
    return mesh;
  };
  // La coque, la selle, le plancher, le tablier, le tour de guidon et ses feux.
  add(ball(paint, 0.33 * L, 0.16, 0.16), at(x(0.14), 0, 0.53), -0.08);
  add(box(dark, 0.5 * L, 0.08, 0.24), at(x(0.16), 0, 0.68));
  add(box(paint, 0.36 * L, 0.07, 0.3), at(x(0.55), 0, 0.24));
  add(box(paint, 0.05, 0.62, 0.36), at(x(0.78), 0, 0.54), 0.3);
  add(ball(paint, 0.13, 0.09, 0.15), at(x(0.72), 0, 0.93));
  add(ball(paint, 0.2, 0.07, 0.07), at(x(1), 0, 0.21 + r));
  add(ball(material(0xfff6d8, 0.2), 0.03, 0.05, 0.07), at(x(0.83), 0, 0.92)).material.emissive.setHex(0x6b6040);
  add(box(material(0xd11a2a, 0.3), 0.03, 0.05, 0.12), at(x(-0.2), 0, 0.56)).material.emissive.setHex(0x5a0a10);
  // Le bloc du moteur et de sa transmission, à gauche de la roue, et le pot, à droite.
  add(box(metal, 0.4 * L, 0.13, 0.1), at(x(0.16), 0.12, 0.26));
  const muffler = rod(dark, 0.05);
  stretch(muffler, at(x(0.18), -0.14, 0.2), at(x(-0.2), -0.15, 0.3));
  group.add(muffler);
  // Assis droit, les pieds à plat devant lui.
  return rideable(group, at, x, at(x(0.75), 0, 0.88), at(x(0.3), 0, 0.3), { hips: [0.2, 0.8], shoulders: [0.28, 1.27], grip: 0.09, foot: [0.6, 0.1, 0.31], knee: [0.12, 0.03, 0.2], down: [0.5, 0.32] });
}

/**
 * Ce qui bouge sur un deux-roues : la fourche et le bras oscillant, que mènent les roues, et le pilote, que mène la brique. `head` et
 * `pivot` : la colonne de direction et l'axe du bras, dans le groupe ; `pose` : où il s'assoit, en part de l'empattement et en mètres.
 */
function rideable(group, at, x, head, pivot, pose) {
  const metal = material(0x8f959c, 0.35, 0.7), dark = material(0x1f2124, 0.8);
  const suit = material(0x2d3640, 0.75), glove = material(0x15171a, 0.8), helmet = material(0xe9e9e4, 0.3), visor = material(0x101418, 0.1, 0.4);
  // Ce qui suit les roues : la fourche et le bras oscillant.
  const forks = [-1, 1].map((side) => ({ side, mesh: rod(metal, 0.026) }));
  const arms = [-1, 1].map((side) => ({ side, mesh: rod(dark, 0.03) }));
  for (const { mesh } of [...forks, ...arms]) group.add(mesh);
  const bar = rod(dark, 0.014);
  group.add(bar);

  const rider = { torso: rod(suit, 0.15), head: ball(helmet, 0.145, 0.15, 0.125), visor: ball(visor, 0.07, 0.05, 0.1), limbs: [] };
  group.add(rider.torso, rider.head, rider.visor);
  for (const side of [-1, 1]) {
    const limb = { side, thigh: rod(suit, 0.075), shin: rod(suit, 0.055), upper: rod(suit, 0.05), fore: rod(suit, 0.042), hand: ball(glove, 0.05, 0.045, 0.045), foot: box(glove, 0.24, 0.07, 0.09) };
    group.add(limb.thigh, limb.shin, limb.upper, limb.fore, limb.hand, limb.foot);
    rider.limbs.push(limb);
  }

  const joint = (a, b, out, side) => a.clone().add(b).multiplyScalar(0.5).add(at(out[0], out[1] * side, out[2]).sub(at(0, 0, 0)));
  return {
    group,
    update(out) {
      const state = out.rider;
      const wheel = (i) => new THREE.Vector3(out.wheels[i].center[0], out.wheels[i].center[2], -out.wheels[i].center[1]);
      const f = wheel(0), r = wheel(2), steer = out.wheels[0].steer;
      const turned = (v) => v.applyAxisAngle(UP, steer);
      for (const { side, mesh } of forks) stretch(mesh, turned(new THREE.Vector3(0, 0, -0.1 * side)).add(head), turned(new THREE.Vector3(0, 0, -0.1 * side)).add(f));
      for (const { side, mesh } of arms) stretch(mesh, pivot.clone().add(new THREE.Vector3(0, 0, -0.1 * side)), r.clone().add(new THREE.Vector3(0, 0, -0.12 * side)));
      const grip = (side) => turned(new THREE.Vector3(-0.02, pose.grip, -0.32 * side)).add(head);
      stretch(bar, grip(-1), grip(1));

      const across = state?.lateralM ?? 0, ahead = state?.forwardM ?? 0, tuck = state?.tuck ?? 0;
      const hips = at(x(pose.hips[0]) + 0.5 * ahead, 0.7 * across, pose.hips[1]);
      const shoulders = at(x(pose.shoulders[0]) + ahead + 0.06 * tuck, 1.3 * across, pose.shoulders[1] - 0.17 * tuck);
      stretch(rider.torso, hips, shoulders);
      rider.head.position.copy(shoulders).add(at(0.13 + 0.05 * tuck, 0.2 * across, 0.19 - 0.05 * tuck).sub(at(0, 0, 0)));
      rider.visor.position.copy(rider.head.position).add(new THREE.Vector3(0.09, 0.01, 0));
      for (const limb of rider.limbs) {
        const { side } = limb;
        const s = -side; // three regarde la gauche vers −z ; `at` attend y vers la gauche
        const down = state?.foot === s;
        const hip = hips.clone().add(new THREE.Vector3(0, -0.02, 0.1 * side));
        const foot = down ? at(x(pose.down[0]), pose.down[1] * s, 0.05) : at(x(pose.foot[0]), pose.foot[1] * s, pose.foot[2]);
        const knee = joint(hip, foot, [pose.knee[0], down ? 0.1 : pose.knee[1], pose.knee[2]], s);
        stretch(limb.thigh, hip, knee);
        stretch(limb.shin, knee, foot);
        limb.foot.position.copy(foot).add(new THREE.Vector3(0.06, 0, 0));
        const shoulder = shoulders.clone().add(new THREE.Vector3(0, -0.02, 0.19 * side));
        const hand = grip(s);
        const elbow = joint(shoulder, hand, [0, 0.09, -0.07], s);
        stretch(limb.upper, shoulder, elbow);
        stretch(limb.fore, elbow, hand);
        limb.hand.position.copy(hand);
      }
    },
  };
}

/** La monoplace : une coque étroite, ses pontons, ses deux ailerons, et des triangles qui suivent les roues. */
export function buildFormula(mount, at) {
  const group = new THREE.Group();
  const paint = material(0x1f4fa3, 0.35, 0.2), dark = material(0x17181b, 0.75), helmet = material(0xf2c230, 0.3);
  const front = mount.axleXM[0] + mount.acousticOffset[0], rear = mount.axleXM[1] + mount.acousticOffset[0];
  const L = mount.bodyLengthM, W = mount.bodyWidthM, H = mount.bodyHeightM;
  const add = (mesh, position) => {
    mesh.position.copy(position);
    group.add(mesh);
    return mesh;
  };
  /** Un tronçon de coque, d'une section (largeur, bas, haut) à l'autre. */
  const hull = (mat, a, b) => {
    const p = [];
    const corners = (s) => [at(s.x, -s.w, s.lo), at(s.x, s.w, s.lo), at(s.x, s.w, s.hi), at(s.x, -s.w, s.hi)];
    const A = corners(a), B = corners(b);
    const quad = (k, l, m, n) => p.push(...[k, l, m, k, m, n].flatMap((v) => [v.x, v.y, v.z]));
    for (let i = 0; i < 4; i++) quad(A[i], A[(i + 1) % 4], B[(i + 1) % 4], B[i]);
    quad(A[3], A[2], A[1], A[0]);
    quad(B[0], B[1], B[2], B[3]);
    const geometry = new THREE.BufferGeometry();
    geometry.setAttribute('position', new THREE.Float32BufferAttribute(p, 3));
    geometry.computeVertexNormals();
    const mesh = new THREE.Mesh(geometry, mat);
    mat.side = THREE.DoubleSide;
    mesh.castShadow = true;
    group.add(mesh);
  };
  const seat = mount.seat[0];
  hull(paint, { x: L / 2 - 0.15, w: 0.07, lo: 0.14, hi: 0.26 }, { x: front - 0.35, w: 0.2, lo: 0.1, hi: 0.52 });
  hull(paint, { x: front - 0.35, w: 0.2, lo: 0.1, hi: 0.52 }, { x: seat + 0.35, w: 0.32, lo: 0.06, hi: 0.62 });
  hull(paint, { x: seat + 0.35, w: 0.32, lo: 0.06, hi: 0.52 }, { x: seat - 0.3, w: 0.34, lo: 0.06, hi: 0.52 });
  hull(paint, { x: seat - 0.3, w: 0.24, lo: 0.06, hi: H - 0.02 }, { x: rear - 0.25, w: 0.1, lo: 0.16, hi: 0.44 });
  for (const side of [-1, 1]) {
    const pod = (s) => ({ ...s, side });
    const a = pod({ x: seat + 0.15, w: 0.24, lo: 0.08, hi: 0.5 }), b = pod({ x: rear + 0.35, w: 0.12, lo: 0.08, hi: 0.3 });
    const shifted = new THREE.Group();
    const from = group.children.length;
    hull(paint, a, b);
    shifted.add(group.children[from]);
    shifted.position.z = -side * 0.54;
    group.add(shifted);
  }
  add(box(dark, seat - rear + 1.2, 0.03, 0.72 * W), at((seat + rear) / 2 + 0.3, 0, 0.06));
  add(box(paint, 0.42, 0.025, 0.96 * W), at(L / 2 - 0.2, 0, 0.13));
  add(box(paint, 0.3, 0.025, 0.5 * W), at(-L / 2 + 0.18, 0, H - 0.12));
  for (const side of [-1, 1]) {
    add(box(dark, 0.45, 0.2, 0.02), at(L / 2 - 0.2, side * 0.48 * W, 0.18));
    add(box(dark, 0.45, 0.6, 0.02), at(-L / 2 + 0.2, side * 0.25 * W, H - 0.36));
  }
  add(ball(helmet, 0.14, 0.14, 0.125), at(seat, 0, 0.74));
  const halo = new THREE.Mesh(new THREE.TorusGeometry(0.3, 0.022, 8, 28, Math.PI), dark);
  halo.rotation.set(-Math.PI / 2, 0, -Math.PI / 2);
  add(halo, at(seat + 0.1, 0, 0.84));
  const post = rod(dark, 0.02);
  stretch(post, at(seat + 0.4, 0, 0.84), at(seat + 0.55, 0, 0.56));
  group.add(post);

  const arms = [];
  for (let i = 0; i < 4; i++) for (const [dx, z] of [[0.28, 0.16], [-0.28, 0.16], [0.2, 0.36], [-0.2, 0.36]]) {
    const mesh = rod(dark, 0.014);
    group.add(mesh);
    const side = i % 2 === 0 ? 1 : -1;
    arms.push({ i, mesh, inner: at((i < 2 ? front : rear) + dx, 0.16 * side, z), lift: z > 0.3 ? 0.1 : -0.1 });
  }
  return {
    group,
    update(out) {
      for (const { i, mesh, inner, lift } of arms) {
        const c = out.wheels[i].center;
        const inward = i % 2 === 0 ? -0.12 : 0.12;
        stretch(mesh, inner, span.clone().set(c[0], c[2] + lift, -(c[1] + inward)));
      }
    },
  };
}
