// La scène de la piste d'essai, en three.js : le sol de layout.js, ses revêtements, ses marquages, ses plots et ses panneaux, une
// lumière et des ombres simples. Rien n'y est calculé : tout vient de la même définition que le sol de la physique.
import * as THREE from 'three';

import { BRAKING, BUMP, PAD, SIGNS, SKIDPAD, SLALOM, SURFACES, TRACKSIDE, cones, heightMap } from './layout.js';
import { t } from './i18n.js';

/** Du repère de la physique (x, y, z vers le haut) à celui de three.js (y vers le haut). */
export const toThree = (x, y, z = 0) => new THREE.Vector3(x, z, -y);

const SKY = 0xbcd4ec;

/** Une texture dessinée, répétée. */
function canvasTexture(size, draw, repeatX = 1, repeatY = 1) {
  const canvas = document.createElement('canvas');
  canvas.width = canvas.height = size;
  draw(canvas.getContext('2d'), size);
  const texture = new THREE.CanvasTexture(canvas);
  texture.wrapS = texture.wrapT = THREE.RepeatWrapping;
  texture.repeat.set(repeatX, repeatY);
  texture.colorSpace = THREE.SRGBColorSpace;
  texture.anisotropy = 8;
  return texture;
}

/** Du bruit déterministe : la scène est la même à chaque chargement (et sur les captures). */
function noise(seed) {
  let s = seed >>> 0;
  return () => {
    s = (Math.imul(s, 1664525) + 1013904223) >>> 0;
    return s / 4294967296;
  };
}

function speckle(base, dots, count, sizeMin, sizeMax, seed) {
  return (ctx, size) => {
    ctx.fillStyle = base;
    ctx.fillRect(0, 0, size, size);
    const r = noise(seed);
    for (let i = 0; i < count; i++) {
      ctx.fillStyle = dots[Math.floor(r() * dots.length)];
      const d = sizeMin + r() * (sizeMax - sizeMin);
      ctx.fillRect(r() * size, r() * size, d, d);
    }
  };
}

const TEXTURES = {
  asphalt: () => canvasTexture(256, speckle('#4a4d52', ['#3f4246', '#55585d', '#5d6065', '#45484c'], 5000, 1, 2.5, 1)),
  grass: () => canvasTexture(256, speckle('#5b8a3c', ['#527f35', '#64944a', '#4c7631', '#6a9b4d'], 6000, 1, 3, 2)),
  gravel: () => canvasTexture(256, speckle('#b8a487', ['#a8957a', '#c9b79a', '#9d8a70', '#d5c4a6', '#8c7a62'], 7000, 1.5, 4, 3)),
  gravelTrap: () => canvasTexture(256, speckle('#cdbd9c', ['#bfae8d', '#ddd0b3', '#b19f80', '#e6dbc2', '#a39274'], 3500, 3, 7, 4)),
};

/** Un rectangle du sol (repère de la physique), posé à `lift` au-dessus pour ne pas scintiller avec ce qui est dessous. */
function patch(x0, x1, y0, y1, material, lift) {
  const mesh = new THREE.Mesh(new THREE.PlaneGeometry(x1 - x0, y1 - y0), material);
  mesh.rotation.x = -Math.PI / 2;
  mesh.position.copy(toThree((x0 + x1) / 2, (y0 + y1) / 2, lift));
  mesh.receiveShadow = true;
  return mesh;
}

function groundMaterial(texture, repeatX, repeatY, extra = {}) {
  const map = texture.clone();
  map.needsUpdate = true;
  map.repeat.set(repeatX, repeatY);
  return new THREE.MeshStandardMaterial({ map, roughness: 0.95, metalness: 0, ...extra });
}

/** Une ligne blanche peinte, d'un point à l'autre (repère de la physique). */
function line(group, material, x0, y0, x1, y1, width = 0.15) {
  const length = Math.hypot(x1 - x0, y1 - y0);
  const mesh = new THREE.Mesh(new THREE.PlaneGeometry(length, width), material);
  mesh.rotation.x = -Math.PI / 2;
  mesh.rotation.z = Math.atan2(y1 - y0, x1 - x0);
  mesh.position.copy(toThree((x0 + x1) / 2, (y0 + y1) / 2, 0.012));
  mesh.receiveShadow = true;
  group.add(mesh);
}

function ring(group, material, cx, cy, radius, width = 0.15) {
  const mesh = new THREE.Mesh(new THREE.RingGeometry(radius - width / 2, radius + width / 2, 256), material);
  mesh.rotation.x = -Math.PI / 2;
  mesh.position.copy(toThree(cx, cy, 0.012));
  mesh.receiveShadow = true;
  group.add(mesh);
}

/** Un texte sur un canvas : panneaux et marquages, redessinés quand la langue change. */
function drawLabel(canvas, text, { background = '#1d3557', color = '#ffffff', font = 'bold 64px system-ui, sans-serif', border = '#f1faee' } = {}) {
  const ctx = canvas.getContext('2d');
  ctx.clearRect(0, 0, canvas.width, canvas.height);
  if (background) {
    ctx.fillStyle = background;
    ctx.fillRect(0, 0, canvas.width, canvas.height);
    ctx.strokeStyle = border;
    ctx.lineWidth = 10;
    ctx.strokeRect(10, 10, canvas.width - 20, canvas.height - 20);
  }
  ctx.fillStyle = color;
  ctx.font = font;
  ctx.textAlign = 'center';
  ctx.textBaseline = 'middle';
  let size = parseInt(/(\d+)px/.exec(font)[1], 10);
  while (ctx.measureText(text).width > canvas.width - 60 && size > 20) {
    size -= 4;
    ctx.font = font.replace(/\d+px/, `${size}px`);
  }
  ctx.fillText(text, canvas.width / 2, canvas.height / 2 + 2);
}

export class TrackScene {
  constructor() {
    this.scene = new THREE.Scene();
    this.scene.background = new THREE.Color(SKY);
    this.scene.fog = new THREE.Fog(SKY, 260, 1100);
    this.labels = [];
    this.buildLights();
    this.buildGround();
    this.buildMarkings();
    this.buildCones();
    this.buildSigns();
    this.buildCameraPoles();
  }

  buildLights() {
    this.scene.add(new THREE.HemisphereLight(0xdfeaff, 0x55603f, 1.1));
    const sun = new THREE.DirectionalLight(0xffffff, 2.4);
    sun.castShadow = true;
    sun.shadow.mapSize.set(2048, 2048);
    const c = sun.shadow.camera;
    c.left = -30;
    c.right = 30;
    c.top = 30;
    c.bottom = -30;
    c.near = 1;
    c.far = 200;
    sun.shadow.bias = -0.0004;
    sun.shadow.normalBias = 0.02;
    this.sun = sun;
    this.sunOffset = new THREE.Vector3(-35, 70, 25);
    this.scene.add(sun, sun.target);
  }

  /** Le soleil suit la voiture : une petite ombre nette là où l'on regarde. */
  follow(position) {
    this.sun.position.copy(position).add(this.sunOffset);
    this.sun.target.position.copy(position);
  }

  buildGround() {
    const g = new THREE.Group();
    const grass = TEXTURES.grass();
    // L'herbe, à perte de vue, autour du plateau : le sol par défaut de la physique. Quatre bandes plutôt qu'un plan sous le plateau,
    // pour que rien ne se recouvre.
    const far = 1500;
    const grassAround = (x0, x1, y0, y1) => g.add(patch(x0, x1, y0, y1, groundMaterial(grass, (x1 - x0) / 4, (y1 - y0) / 4), 0));
    grassAround(-far, far, PAD.y1, far);
    grassAround(-far, far, -far, PAD.y0);
    grassAround(-far, PAD.x0, PAD.y0, PAD.y1);
    grassAround(PAD.x1, far, PAD.y0, PAD.y1);
    // Le plateau d'enrobé.
    const asphalt = TEXTURES.asphalt();
    g.add(patch(PAD.x0, PAD.x1, PAD.y0, PAD.y1, groundMaterial(asphalt, (PAD.x1 - PAD.x0) / 4, (PAD.y1 - PAD.y0) / 4), 0));
    // La voie des revêtements.
    const half = SURFACES.width / 2;
    const sy0 = SURFACES.y - half, sy1 = SURFACES.y + half;
    const gravel = TEXTURES.gravel();
    for (const s of SURFACES.sections) {
      const len = s.x1 - s.x0;
      if (s.ground === 'kerb') g.add(patch(s.x0, s.x1, sy0, sy1, this.kerbMaterial(len), 0.006));
      else if (s.ground === 'gravel') g.add(patch(s.x0, s.x1, sy0, sy1, groundMaterial(gravel, len / 3, SURFACES.width / 3), 0.006));
      else if (s.ground === 'grass') g.add(patch(s.x0, s.x1, sy0, sy1, groundMaterial(grass, len / 2, SURFACES.width / 2), 0.006));
      else if (s.ground === 'rumbleStrip') g.add(patch(s.x0, s.x1, sy0, sy1, this.rumbleMaterial(len), 0.006));
    }
    const trap = SURFACES.trap;
    g.add(patch(trap.x0, trap.x1, sy0 - 6, sy1 + 6, groundMaterial(TEXTURES.gravelTrap(), (trap.x1 - trap.x0) / 4, (SURFACES.width + 12) / 4), 0.006));
    g.add(this.bumpMesh());
    this.scene.add(g);
  }

  /** Le vibreur : rouge et blanc par blocs de 1 m (son relief, 13 mm au pas de 0,30 m, ne se voit pas à cette échelle). */
  kerbMaterial(length) {
    const map = canvasTexture(128, (ctx, size) => {
      ctx.fillStyle = '#d62828';
      ctx.fillRect(0, 0, size / 2, size);
      ctx.fillStyle = '#f4f1ea';
      ctx.fillRect(size / 2, 0, size / 2, size);
    }, length / 2, 1);
    return new THREE.MeshStandardMaterial({ map, roughness: 0.7 });
  }

  /** Les bandes rugueuses : des rainures de 178 mm au pas de 305 mm (NCHRP 641), comme leur relief dans la physique. */
  rumbleMaterial(length) {
    const map = canvasTexture(128, (ctx, size) => {
      speckle('#4a4d52', ['#3f4246', '#55585d'], 800, 1, 2, 5)(ctx, size);
      ctx.fillStyle = 'rgba(20, 20, 22, 0.75)';
      ctx.fillRect(0, 0, size * (178 / 305), size);
    }, length / 0.305, 1);
    return new THREE.MeshStandardMaterial({ map, roughness: 0.95 });
  }

  /** La bosse : la carte de hauteurs de la physique, telle quelle, peinte en chevrons. */
  bumpMesh() {
    const map = heightMap();
    const w = (map.nx - 1) * map.cellM, h = (map.ny - 1) * map.cellM;
    const geometry = new THREE.PlaneGeometry(w, h, map.nx - 1, map.ny - 1);
    const positions = geometry.attributes.position;
    // PlaneGeometry : les rangées vont de +y à −y, les colonnes de −x à +x.
    for (let row = 0; row < map.ny; row++) {
      for (let col = 0; col < map.nx; col++) {
        const iy = map.ny - 1 - row;
        positions.setZ(row * map.nx + col, map.heights[iy * map.nx + col]);
      }
    }
    geometry.computeVertexNormals();
    const texture = canvasTexture(256, (ctx, size) => {
      ctx.fillStyle = '#4a4d52';
      ctx.fillRect(0, 0, size, size);
      ctx.save();
      ctx.beginPath();
      ctx.rect(size * 0.3, 0, size * 0.4, size);
      ctx.clip();
      for (let k = -4; k < 8; k++) {
        ctx.fillStyle = k % 2 === 0 ? '#f2c230' : '#1e1e1e';
        ctx.beginPath();
        ctx.moveTo(0, k * 64);
        ctx.lineTo(size, k * 64 + 128);
        ctx.lineTo(size, k * 64 + 192);
        ctx.lineTo(0, k * 64 + 64);
        ctx.fill();
      }
      ctx.restore();
    }, 1, 4);
    const mesh = new THREE.Mesh(geometry, new THREE.MeshStandardMaterial({ map: texture, roughness: 0.8 }));
    mesh.rotation.x = -Math.PI / 2;
    mesh.position.copy(toThree(map.originX + w / 2, map.originY + h / 2, 0.01));
    mesh.receiveShadow = true;
    mesh.castShadow = true;
    return mesh;
  }

  buildMarkings() {
    const white = new THREE.MeshStandardMaterial({ color: 0xf3f3f0, roughness: 0.6 });
    const yellow = new THREE.MeshStandardMaterial({ color: 0xf2c230, roughness: 0.6 });
    const g = new THREE.Group();
    // Le skidpad : les deux bords de sa voie, et son centre.
    ring(g, white, SKIDPAD.cx, SKIDPAD.cy, SKIDPAD.radius - SKIDPAD.lane / 2);
    ring(g, white, SKIDPAD.cx, SKIDPAD.cy, SKIDPAD.radius + SKIDPAD.lane / 2);
    ring(g, yellow, SKIDPAD.cx, SKIDPAD.cy, 1.0, 0.3);
    // Le slalom : sa porte, ses bords.
    const sh = SLALOM.width / 2;
    const slalomEnd = SLALOM.x0 + (SLALOM.cones - 1) * SLALOM.pitch + 30;
    line(g, white, SLALOM.gate, SLALOM.y - sh, SLALOM.gate, SLALOM.y + sh, 0.4);
    for (const side of [-1, 1]) line(g, white, -110, SLALOM.y + side * sh, slalomEnd, SLALOM.y + side * sh);
    // La zone de freinage : la voie, la ligne de freinage, les repères tous les 10 m et leurs chiffres.
    const bh = BRAKING.width / 2;
    for (const side of [-1, 1]) line(g, white, BRAKING.x0, BRAKING.y + side * bh, BRAKING.x1, BRAKING.y + side * bh);
    line(g, white, BRAKING.line, BRAKING.y - bh, BRAKING.line, BRAKING.y + bh, 0.6);
    for (let k = 1; k <= BRAKING.marks; k++) {
      const x = BRAKING.line + 10 * k;
      for (const side of [-1, 1]) line(g, yellow, x, BRAKING.y + side * bh, x, BRAKING.y + side * (bh - 1.2), 0.25);
      g.add(this.paintedText(String(10 * k), x - 1.5, BRAKING.y - bh + 1.6, 2.2, 1.1, null));
    }
    this.brakeText = this.paintedText('zone.braking', BRAKING.line - 4.5, BRAKING.y, 7, 2.2, 'key');
    g.add(this.brakeText);
    // La voie des revêtements : ses bords.
    const half = SURFACES.width / 2;
    for (const side of [-1, 1]) line(g, white, SURFACES.x0, SURFACES.y + side * half, SURFACES.x1, SURFACES.y + side * half);
    this.scene.add(g);
  }

  /** Un texte peint au sol, lisible en arrivant (vers +x). `mode` 'key' : une clé du dictionnaire, redessinée avec la langue. */
  paintedText(text, x, y, w, h, mode) {
    const canvas = document.createElement('canvas');
    canvas.width = 512;
    canvas.height = Math.round((512 * h) / w);
    const texture = new THREE.CanvasTexture(canvas);
    texture.colorSpace = THREE.SRGBColorSpace;
    const draw = () => {
      drawLabel(canvas, mode === 'key' ? t(text).toUpperCase() : text, { background: null, color: '#f3f3f0', font: `bold ${Math.round(canvas.height * 0.7)}px system-ui, sans-serif` });
      texture.needsUpdate = true;
    };
    draw();
    if (mode === 'key') this.labels.push(draw);
    const mesh = new THREE.Mesh(new THREE.PlaneGeometry(w, h), new THREE.MeshStandardMaterial({ map: texture, transparent: true, roughness: 0.6, depthWrite: false }));
    mesh.rotation.x = -Math.PI / 2;
    // Lisible depuis la voiture qui arrive vers +x : le haut du texte vers l'avant.
    mesh.rotation.z = -Math.PI / 2;
    mesh.position.copy(toThree(x, y, 0.014));
    return mesh;
  }

  buildCones() {
    const list = cones();
    const body = new THREE.ConeGeometry(0.16, 0.5, 18);
    body.translate(0, 0.27, 0);
    const base = new THREE.BoxGeometry(0.38, 0.035, 0.38);
    base.translate(0, 0.018, 0);
    const band = new THREE.CylinderGeometry(0.085, 0.105, 0.09, 18);
    band.translate(0, 0.3, 0);
    const parts = [
      new THREE.InstancedMesh(body, new THREE.MeshStandardMaterial({ color: 0xff6b1a, roughness: 0.55 }), list.length),
      new THREE.InstancedMesh(base, new THREE.MeshStandardMaterial({ color: 0x2b2b2b, roughness: 0.8 }), list.length),
      new THREE.InstancedMesh(band, new THREE.MeshStandardMaterial({ color: 0xf5f5f5, roughness: 0.5 }), list.length),
    ];
    const m = new THREE.Matrix4();
    list.forEach((c, i) => {
      m.makeTranslation(c.x, 0, -c.y);
      for (const p of parts) p.setMatrixAt(i, m);
    });
    for (const p of parts) {
      p.castShadow = true;
      p.receiveShadow = true;
      this.scene.add(p);
    }
  }

  /** Les panneaux des zones, sur deux poteaux, face à la voiture qui arrive. */
  buildSigns() {
    const post = new THREE.CylinderGeometry(0.05, 0.05, 2.4, 8);
    const postMaterial = new THREE.MeshStandardMaterial({ color: 0x9aa0a6, roughness: 0.5, metalness: 0.4 });
    for (const sign of SIGNS) {
      const group = new THREE.Group();
      const canvas = document.createElement('canvas');
      canvas.width = 768;
      canvas.height = 192;
      const texture = new THREE.CanvasTexture(canvas);
      texture.colorSpace = THREE.SRGBColorSpace;
      texture.anisotropy = 8;
      const draw = () => {
        drawLabel(canvas, t(sign.key), { font: 'bold 92px system-ui, sans-serif' });
        texture.needsUpdate = true;
      };
      draw();
      this.labels.push(draw);
      const board = new THREE.Mesh(new THREE.PlaneGeometry(4, 1), new THREE.MeshStandardMaterial({ map: texture, roughness: 0.6 }));
      board.position.set(0, 2.0, 0);
      // Face à −x (la voiture arrive vers +x) : le plan regarde +z de three par défaut.
      board.rotation.y = -Math.PI / 2;
      const back = new THREE.Mesh(new THREE.PlaneGeometry(4, 1), new THREE.MeshStandardMaterial({ color: 0x7a8088, roughness: 0.7 }));
      back.position.set(0.01, 2.0, 0);
      back.rotation.y = Math.PI / 2;
      group.add(board, back);
      for (const side of [-1.6, 1.6]) {
        const p = new THREE.Mesh(post, postMaterial);
        p.position.set(0.03, 1.2, side);
        p.castShadow = true;
        group.add(p);
      }
      board.castShadow = true;
      group.position.copy(toThree(sign.x, sign.y, 0));
      this.scene.add(group);
    }
  }

  /** Les pieds des caméras du bord de la piste : là où l'on écoute passer la voiture. */
  buildCameraPoles() {
    const legMaterial = new THREE.MeshStandardMaterial({ color: 0x30343a, roughness: 0.6, metalness: 0.3 });
    const headMaterial = new THREE.MeshStandardMaterial({ color: 0x111214, roughness: 0.4 });
    const leg = new THREE.CylinderGeometry(0.02, 0.02, 1.7, 6);
    for (const cam of TRACKSIDE) {
      const group = new THREE.Group();
      for (let k = 0; k < 3; k++) {
        const l = new THREE.Mesh(leg, legMaterial);
        const a = (2 * Math.PI * k) / 3;
        l.position.set(0.25 * Math.cos(a), 0.8, 0.25 * Math.sin(a));
        l.rotation.set(0.25 * Math.sin(a), 0, -0.25 * Math.cos(a));
        group.add(l);
      }
      const head = new THREE.Mesh(new THREE.BoxGeometry(0.35, 0.22, 0.22), headMaterial);
      head.position.set(0, cam.z, 0);
      head.castShadow = true;
      group.add(head);
      group.position.copy(toThree(cam.x, cam.y, 0));
      this.scene.add(group);
    }
  }

  /** La langue a changé : panneaux et marquages redessinés. */
  relabel() {
    for (const draw of this.labels) draw();
  }
}
