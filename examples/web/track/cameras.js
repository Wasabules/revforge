// Les caméras de la piste d'essai : poursuite, habitacle, bord de piste fixe (la plus proche de la voiture), orbite libre. Chacune dit
// quand elle saute (un changement de caméra, de poteau) : l'écoute fait alors un fondu au lieu de traverser l'espace.
import * as THREE from 'three';

import { TRACKSIDE } from './layout.js';

export const CAMERA_MODES = ['chase', 'cabin', 'trackside', 'orbit'];

const up = new THREE.Vector3(0, 1, 0);

export class CameraRig {
  constructor(camera, dom) {
    this.camera = camera;
    this.mode = 'chase';
    this.cut = true;
    this.chasePosition = new THREE.Vector3();
    this.chaseTarget = new THREE.Vector3();
    this.post = -1;
    this.orbit = { azimuth: Math.PI * 0.85, elevation: 0.32, distance: 9, target: new THREE.Vector3() };
    this.tmp = new THREE.Vector3();
    this.forward = new THREE.Vector3();
    this.bindOrbit(dom);
  }

  setMode(mode) {
    if (mode === this.mode) return;
    this.mode = mode;
    this.cut = true;
    this.post = -1;
  }

  next() {
    this.setMode(CAMERA_MODES[(CAMERA_MODES.indexOf(this.mode) + 1) % CAMERA_MODES.length]);
  }

  /** Une remise en place : la poursuite repart derrière la voiture, sans glisser depuis l'ancien endroit. */
  jump() {
    this.cut = true;
    this.post = -1;
  }

  bindOrbit(dom) {
    let dragging = null;
    dom.addEventListener('pointerdown', (e) => {
      if (this.mode !== 'orbit') return;
      dragging = { x: e.clientX, y: e.clientY };
      dom.setPointerCapture(e.pointerId);
    });
    dom.addEventListener('pointermove', (e) => {
      if (!dragging) return;
      this.orbit.azimuth -= (e.clientX - dragging.x) * 0.006;
      this.orbit.elevation = Math.min(Math.max(this.orbit.elevation + (e.clientY - dragging.y) * 0.004, 0.03), 1.45);
      dragging = { x: e.clientX, y: e.clientY };
    });
    const stop = () => (dragging = null);
    dom.addEventListener('pointerup', stop);
    dom.addEventListener('pointercancel', stop);
    dom.addEventListener(
      'wheel',
      (e) => {
        if (this.mode !== 'orbit') return;
        e.preventDefault();
        this.orbit.distance = Math.min(Math.max(this.orbit.distance * Math.exp(e.deltaY * 0.001), 3), 120);
      },
      { passive: false },
    );
  }

  /**
   * Place la caméra pour cette image. `car` : position (three.js), quaternion (three.js), la tête du conducteur dans le repère du groupe
   * de la caisse (`seat`), sa longueur. Rend vrai si la caméra a sauté.
   */
  update(dt, car) {
    const cam = this.camera;
    const jumped = this.cut;
    this.cut = false;
    // L'avant de la voiture, à plat : la poursuite et l'orbite ne prennent ni le roulis ni la plongée.
    this.forward.set(1, 0, 0).applyQuaternion(car.quaternion);
    this.forward.y = 0;
    if (this.forward.lengthSq() < 1e-6) this.forward.set(1, 0, 0);
    this.forward.normalize();
    if (this.mode === 'chase') {
      const back = car.length * 0.9 + 3.8;
      const desired = this.tmp.copy(car.position).addScaledVector(this.forward, -back).addScaledVector(up, 2.2);
      const target = new THREE.Vector3().copy(car.position).addScaledVector(this.forward, 6).addScaledVector(up, 0.5);
      if (jumped) {
        this.chasePosition.copy(desired);
        this.chaseTarget.copy(target);
      } else {
        const k = 1 - Math.exp(-dt / 0.18);
        this.chasePosition.lerp(desired, k);
        this.chaseTarget.lerp(target, 1 - Math.exp(-dt / 0.08));
      }
      cam.fov = 60;
      cam.position.copy(this.chasePosition);
      cam.up.copy(up);
      cam.lookAt(this.chaseTarget);
    } else if (this.mode === 'cabin') {
      // La tête du conducteur, liée à la caisse : elle prend le roulis, la plongée et le cabrage.
      cam.position.copy(car.seat).applyQuaternion(car.quaternion).add(car.position);
      cam.quaternion.copy(car.quaternion);
      // La caméra de three.js regarde vers −z : un quart de tour pour regarder vers l'avant de la caisse (+x), et un peu vers le bas.
      cam.rotateY(-Math.PI / 2);
      cam.rotateX(-0.07);
      cam.fov = 72;
    } else if (this.mode === 'trackside') {
      // Le poteau le plus proche ; on n'en change que si un autre est nettement plus près, pour ne pas sauter sans cesse.
      let best = 0, bestDistance = Infinity;
      TRACKSIDE.forEach((p, i) => {
        const d = Math.hypot(p.x - car.position.x, -p.y - car.position.z);
        if (d < bestDistance) {
          best = i;
          bestDistance = d;
        }
      });
      if (this.post < 0) this.post = best;
      else if (best !== this.post) {
        const p = TRACKSIDE[this.post];
        const current = Math.hypot(p.x - car.position.x, -p.y - car.position.z);
        if (current > 1.4 * bestDistance && current > 40) {
          this.post = best;
          this.cut = false;
          cam.userData.switched = true;
        }
      }
      const p = TRACKSIDE[this.post];
      cam.position.set(p.x, p.z, -p.y);
      cam.up.copy(up);
      const target = this.tmp.copy(car.position).addScaledVector(up, 0.6);
      cam.lookAt(target);
      // Un cadrage de télévision : la voiture garde à peu près sa taille à l'image.
      const distance = cam.position.distanceTo(target);
      cam.fov = THREE.MathUtils.clamp((2 * Math.atan(7 / Math.max(distance, 1)) * 180) / Math.PI, 8, 70);
      if (cam.userData.switched) {
        cam.userData.switched = false;
        cam.updateProjectionMatrix();
        return true;
      }
    } else {
      // L'orbite est libre : son angle est celui du monde, pris derrière la voiture quand on y entre.
      const o = this.orbit;
      if (jumped) o.azimuth = Math.atan2(-this.forward.z, this.forward.x) + Math.PI * 0.85;
      o.target.lerp(this.tmp.copy(car.position).addScaledVector(up, 0.6), jumped ? 1 : 1 - Math.exp(-dt / 0.1));
      const a = o.azimuth;
      cam.position.set(o.target.x + o.distance * Math.cos(o.elevation) * Math.cos(a), o.target.y + o.distance * Math.sin(o.elevation), o.target.z - o.distance * Math.cos(o.elevation) * Math.sin(a));
      cam.up.copy(up);
      cam.lookAt(o.target);
      cam.fov = 55;
    }
    cam.updateProjectionMatrix();
    return jumped;
  }
}
