// La voiture de la piste d'essai : une caisse simple aux dimensions de la carrosserie (BodySpec, par `mount`), et quatre roues placées
// par les sorties de la brique : centre (débattement compris), braquage, rotation. La caisse prend la pose de la physique : roulis,
// plongée, cabrage. Le volant tourne de l'angle que la brique a reçu.
import * as THREE from 'three';
import { buildFormula, buildMotorcycle, buildScooter } from './open.js';

const PAINT = { 0: 0x2f7dd1, 1: 0xd94f2b, 2: 0xc9a227, 3: 0xe0e0e0, 4: 0xf2f2ee, 5: 0x8c2f39, 9: 0x3f6f5c };
/**
 * Les silhouettes, en part de la longueur depuis le milieu (avant positif) : pied du pare-brise, haut du pare-brise, arrière du toit, pied
 * de la lunette ; `nose` : de combien l'avant descend sous la ligne de caisse (m). Du dessin seulement : la physique n'en sait rien.
 */
const PROFILES = {
  0: { windshield: 0.17, roofFront: 0.02, roofRear: -0.34, backlight: -0.47, nose: 0.1 },
  1: { windshield: 0.15, roofFront: -0.02, roofRear: -0.31, backlight: -0.46, nose: 0.1 },
  2: { windshield: 0.12, roofFront: -0.07, roofRear: -0.27, backlight: -0.39, nose: 0.12 },
  3: { windshield: 0.1, roofFront: -0.1, roofRear: -0.24, backlight: -0.43, nose: 0.14 },
  4: { windshield: 0.36, roofFront: 0.29, roofRear: -0.48, backlight: -0.5, nose: 0.08 },
  5: { windshield: 0.13, roofFront: -0.03, roofRear: -0.22, backlight: -0.3, nose: 0.06 },
  9: { windshield: 0.17, roofFront: 0.02, roofRear: -0.25, backlight: -0.38, nose: 0.14 },
};

/** Du repère de la caisse (x avant, y gauche, z haut) à celui du groupe three.js qui la porte. */
const local = (x, y, z) => new THREE.Vector3(x, z, -y);

export class CarModel {
  constructor(scene, mount) {
    this.scene = scene;
    this.group = new THREE.Group();
    this.wheels = [];
    this.build(mount);
    scene.add(this.group);
    this.q = new THREE.Quaternion();
  }

  build(mount) {
    this.mount = mount;
    const g = this.group;
    g.clear();
    const L = mount.bodyLengthM, W = mount.bodyWidthM, H = mount.bodyHeightM;
    const off = mount.acousticOffset;
    // Du repère de la voiture (au sol, au milieu de sa longueur) à celui de la caisse : on retranche le décalage.
    const at = (x, y, z) => local(x - off[0], y - off[1], z - off[2]);
    const r = Math.min(mount.tyreRadiusM[0], mount.tyreRadiusM[1]);
    const sill = 0.5 * r;
    const shoulder = sill + 0.5 * (H - sill);
    const paint = new THREE.MeshStandardMaterial({ color: PAINT[mount.body] ?? 0x2f7dd1, roughness: 0.35, metalness: 0.3 });
    const glass = new THREE.MeshStandardMaterial({ color: 0x4a5d72, roughness: 0.12, metalness: 0.25 });
    const dark = new THREE.MeshStandardMaterial({ color: 0x1c1d1f, roughness: 0.8 });

    // La caisse : un profil de côté extrudé sur la largeur, ses passages de roues découpés aux essieux ; au-dessus, l'habitacle vitré,
    // plus étroit, et son toit. Les proportions du profil sont celles d'une silhouette de chaque carrosserie (pour le dessin seulement).
    const P = PROFILES[mount.body] ?? PROFILES[0];
    const front = L / 2, rear = -L / 2;
    const frontAxle = mount.axleXM[0] + off[0], rearAxle = mount.axleXM[1] + off[0];
    const arch = r + 0.05;
    const lowerShape = new THREE.Shape();
    // Chaque passage de roue : un arc au-dessus du centre de la roue, d'un point du seuil à l'autre.
    const alpha = Math.asin(Math.min((r - sill) / arch, 1));
    lowerShape.moveTo(rear + 0.12, sill);
    lowerShape.absarc(rearAxle, r, arch, Math.PI + alpha, -alpha, true);
    lowerShape.absarc(frontAxle, r, arch, Math.PI + alpha, -alpha, true);
    lowerShape.lineTo(front - 0.1, sill);
    lowerShape.lineTo(front, sill + 0.12);
    lowerShape.lineTo(front, shoulder - P.nose);
    lowerShape.lineTo(front - 0.12, shoulder);
    lowerShape.lineTo(P.windshield * L, shoulder + 0.03);
    lowerShape.lineTo(P.backlight * L, shoulder + 0.03);
    lowerShape.lineTo(rear + 0.05, shoulder - 0.01);
    lowerShape.lineTo(rear, shoulder - 0.1);
    lowerShape.lineTo(rear, sill + 0.1);
    lowerShape.closePath();
    const extrude = (shape, width, bevel) => {
      const geometry = new THREE.ExtrudeGeometry(shape, { depth: width - 2 * bevel, bevelEnabled: bevel > 0, bevelSize: bevel, bevelThickness: bevel, bevelSegments: 2, steps: 1, curveSegments: 16 });
      geometry.translate(0, 0, -(width - 2 * bevel) / 2);
      return geometry;
    };
    // Le profil est dans le plan (x, z) de la voiture : x vers l'avant, z vers le haut ; l'extrusion va sur sa largeur.
    const shift = local(-off[0], -off[1], -off[2]);
    const bevel = 0.03;
    const lower = new THREE.Mesh(extrude(lowerShape, W, bevel), paint);
    lower.position.copy(shift);
    const glassShape = new THREE.Shape();
    glassShape.moveTo(P.windshield * L, shoulder);
    glassShape.lineTo(P.roofFront * L, H - 0.04);
    glassShape.lineTo(P.roofRear * L, H - 0.04);
    glassShape.lineTo(P.backlight * L, shoulder);
    glassShape.closePath();
    const cabin = new THREE.Mesh(extrude(glassShape, 0.86 * W, 0.03), glass);
    cabin.position.copy(shift);
    const roofShape = new THREE.Shape();
    roofShape.moveTo(P.roofFront * L - 0.04, H - 0.05);
    roofShape.lineTo(P.roofFront * L + 0.02, H);
    roofShape.lineTo(P.roofRear * L - 0.02, H);
    roofShape.lineTo(P.roofRear * L + 0.04, H - 0.05);
    roofShape.closePath();
    const roof = new THREE.Mesh(extrude(roofShape, 0.86 * W + 0.02, 0.02), paint);
    roof.position.copy(shift);
    // Des phares devant, des feux derrière : on voit d'un coup d'œil où va la voiture.
    const lamps = new THREE.Group();
    const lampFront = new THREE.MeshStandardMaterial({ color: 0xfff6d8, emissive: 0x6b6040, roughness: 0.2 });
    const lampRear = new THREE.MeshStandardMaterial({ color: 0xd11a2a, emissive: 0x5a0a10, roughness: 0.3 });
    const grille = new THREE.Mesh(new THREE.BoxGeometry(0.03, 0.1, 0.5 * W), dark);
    grille.position.copy(at(front + bevel + 0.004, 0, sill + 0.22));
    lamps.add(grille);
    for (const side of [-1, 1]) {
      const head = new THREE.Mesh(new THREE.BoxGeometry(0.04, 0.09, 0.3), lampFront);
      head.position.copy(at(front + bevel + 0.004, side * (W / 2 - 0.27), shoulder - P.nose - 0.05));
      const tail = new THREE.Mesh(new THREE.BoxGeometry(0.04, 0.1, 0.34), lampRear);
      tail.position.copy(at(rear - bevel - 0.004, side * (W / 2 - 0.26), shoulder - 0.17));
      lamps.add(head, tail);
    }
    for (const m of [lower, cabin, roof]) {
      m.castShadow = true;
      m.receiveShadow = true;
    }
    this.bodyParts = new THREE.Group();
    // Sans carrosserie (BODY : 6 la moto, 7 la monoplace, 8 le scooter), rien de tout cela : ses propres formes, menées par les sorties de la brique.
    this.open = mount.body === 6 ? buildMotorcycle(mount, at) : mount.body === 7 ? buildFormula(mount, at) : mount.body === 8 ? buildScooter(mount, at) : null;
    this.bodyParts.add(...(this.open ? [this.open.group] : [lower, cabin, roof, lamps]));
    g.add(this.bodyParts);

    // L'intérieur, pour la vue d'habitacle : la planche de bord et le volant, devant la tête du conducteur.
    const seat = mount.seat;
    this.interior = new THREE.Group();
    const dash = new THREE.Mesh(new THREE.BoxGeometry(0.35, 0.18, W * 0.82), dark);
    dash.position.copy(at(seat[0] + 0.75, 0, shoulder + 0.02));
    this.steeringWheel = new THREE.Group();
    const rim = new THREE.Mesh(new THREE.TorusGeometry(0.18, 0.018, 10, 40), new THREE.MeshStandardMaterial({ color: 0x151515, roughness: 0.6 }));
    const spoke = new THREE.Mesh(new THREE.BoxGeometry(0.33, 0.03, 0.02), new THREE.MeshStandardMaterial({ color: 0x2a2a2a, roughness: 0.5 }));
    const mark = new THREE.Mesh(new THREE.BoxGeometry(0.035, 0.03, 0.025), new THREE.MeshStandardMaterial({ color: 0xf2c230, roughness: 0.5 }));
    mark.position.set(0, 0.18, 0.005);
    const hub = new THREE.Mesh(new THREE.CylinderGeometry(0.05, 0.05, 0.03, 16), spoke.material);
    hub.rotation.x = Math.PI / 2;
    const wheelFace = new THREE.Group();
    wheelFace.add(rim, spoke, hub, mark);
    this.steeringFace = wheelFace;
    // Le volant regarde le conducteur, incliné de 25° : son plan est celui de y et z de la caisse.
    this.steeringWheel.add(wheelFace);
    this.steeringWheel.position.copy(at(seat[0] + 0.5, seat[1], seat[2] - 0.38));
    this.steeringWheel.rotation.set(0, -Math.PI / 2, 0);
    this.steeringWheel.rotateX(-0.45);
    this.interior.add(dash, this.steeringWheel);
    this.interior.visible = false;
    g.add(this.interior);

    // Les roues : pneu, jante, rayons (pour voir la rotation), et un disque flou qui prend le relais à grande vitesse.
    this.wheels = [];
    const tyreMaterial = new THREE.MeshStandardMaterial({ color: 0x1a1a1a, roughness: 0.9 });
    const rimMaterial = new THREE.MeshStandardMaterial({ color: 0xb9bec4, roughness: 0.35, metalness: 0.7 });
    const spokeMaterial = new THREE.MeshStandardMaterial({ color: 0x5a6068, roughness: 0.4, metalness: 0.6, transparent: true });
    const blurMaterial = new THREE.MeshStandardMaterial({ color: 0x8d939a, roughness: 0.5, metalness: 0.5, transparent: true, opacity: 0 });
    for (let i = 0; i < 4; i++) {
      const radius = mount.tyreRadiusM[i < 2 ? 0 : 1];
      const width = mount.body === 6 ? (i < 2 ? 0.12 : 0.18) : mount.body === 8 ? 0.08 : 0.5 * radius + 0.06;
      const left = i % 2 === 0 ? 1 : -1;
      const steer = new THREE.Group();
      const spin = new THREE.Group();
      const tyre = new THREE.Mesh(new THREE.CylinderGeometry(radius, radius, width, 32, 1, false), tyreMaterial);
      tyre.rotation.x = Math.PI / 2;
      tyre.castShadow = true;
      const rimDisc = new THREE.Mesh(new THREE.CylinderGeometry(radius * 0.64, radius * 0.64, width + 0.004, 24), rimMaterial);
      rimDisc.rotation.x = Math.PI / 2;
      const face = new THREE.Group();
      // La face extérieure : vers la gauche pour les roues gauches (−z de three), vers la droite sinon.
      face.position.z = -left * (width / 2 + 0.004);
      const spokes = [];
      const ownSpokes = spokeMaterial.clone();
      for (let k = 0; k < 5; k++) {
        const s = new THREE.Mesh(new THREE.BoxGeometry(radius * 1.2, 0.045, 0.012), ownSpokes);
        s.rotation.z = (k * 2 * Math.PI) / 5;
        face.add(s);
        spokes.push(s);
      }
      // Un rayon marqué : sans lui, la rotation des cinq se lit mal.
      const marker = new THREE.Mesh(new THREE.BoxGeometry(radius * 0.55, 0.05, 0.016), new THREE.MeshStandardMaterial({ color: 0xf2c230, roughness: 0.5, transparent: true }));
      marker.position.x = radius * 0.3;
      face.add(marker);
      const blur = new THREE.Mesh(new THREE.CircleGeometry(radius * 0.63, 24), blurMaterial.clone());
      blur.position.z = -left * 0.006;
      if (left < 0) blur.rotation.y = Math.PI;
      face.add(blur);
      spin.add(tyre, rimDisc, face);
      steer.add(spin);
      g.add(steer);
      // Les contacts 1 et 3 d'une moto n'existent pas.
      steer.visible = mount.body !== 6 || left > 0;
      this.wheels.push({ steer, spin, spokes, marker, blur, radius });
    }
  }

  /** La pose de la caisse (repère de la physique : position du centre de gravité suspendu, quaternion w, x, y, z), et les roues. */
  update(position, orientation, out, cabinView) {
    this.group.position.set(position[0], position[2], -position[1]);
    const [w, x, y, z] = orientation;
    this.group.quaternion.set(x, z, -y, w);
    for (let i = 0; i < 4; i++) {
      const s = out.wheels[i];
      const v = this.wheels[i];
      v.steer.position.set(s.center[0], s.center[2], -s.center[1]);
      v.steer.rotation.set(0, s.steer, 0);
      // En marche avant, la roue tourne autour de +y de la caisse, soit −z de three.
      v.spin.rotation.z = -s.spinAngle;
      // Au-delà de quelques tours par image, les rayons ne se lisent plus : un disque les remplace, comme un flou de mouvement.
      const perFrame = Math.abs(s.omega) / 60;
      const blur = Math.min(Math.max((perFrame - 0.35) / 0.5, 0), 1);
      v.blur.material.opacity = 0.85 * blur;
      for (const spoke of v.spokes) spoke.material.opacity = 1 - 0.8 * blur;
      v.marker.material.opacity = 1 - blur;
    }
    // Le volant : l'angle que la brique a reçu, autour de sa colonne.
    this.steeringFace.rotation.z = out.steeringWheelRad;
    this.interior.visible = cabinView && !this.open;
    this.open?.update(out);
  }

  dispose() {
    this.scene.remove(this.group);
  }
}
