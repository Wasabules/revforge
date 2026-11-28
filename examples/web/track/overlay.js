// « Voir la physique » : ce que la brique calcule, dessiné par-dessus la scène, rien d'inventé. Pour chaque pneu, son cercle
// d'adhérence (la force du pneu rapportée à ce qu'il peut donner, en long et en travers, à sa charge et sur son sol), sa charge et
// son débattement, α et κ ; le diagramme g-g de la caisse ; la dérive et le lacet face à la consigne de l'ESP ; ce que font les aides ;
// les dix dernières secondes du volant, des pédales et du rapport.
import { fixed, t } from './i18n.js';

// Une surface sombre, toujours : le panneau se lit par-dessus le ciel comme par-dessus l'enrobé. Les séries suivent l'ordre
// catégoriel validé sur cette surface (validate_palette.js du skill dataviz : bleu, aqua, orange, violet) ; le texte garde ses encres.
const SURFACE = 'rgba(22, 24, 28, 0.86)';
const TEXT = '#efefef';
const TEXT_DIM = '#9c9c9c';
const GRID = 'rgba(239, 239, 239, 0.16)';
const SERIES = { steering: '#338ced', throttle: '#00a888', brake: '#e76624', gear: '#9887ef' };
const WARNING = '#d28e05';
const HISTORY_S = 10;
const TRAIL_S = 3;

const font = (px, weight = 400) => `${weight} ${px}px system-ui, -apple-system, "Segoe UI", sans-serif`;
const deg = (rad) => (rad * 180) / Math.PI;

export class PhysicsOverlay {
  constructor(canvas) {
    this.canvas = canvas;
    this.ctx = canvas.getContext('2d');
    this.visible = false;
    // Les traces : un anneau de mémoire fixe, à 60 points par seconde.
    this.capacity = HISTORY_S * 60;
    this.trace = { time: new Float64Array(this.capacity), steering: new Float32Array(this.capacity), throttle: new Float32Array(this.capacity), brake: new Float32Array(this.capacity), gear: new Float32Array(this.capacity), along: new Float32Array(this.capacity), across: new Float32Array(this.capacity) };
    this.head = 0;
    this.count = 0;
    this.lastSample = -1;
  }

  /** Un point des traces, au plus 60 par seconde de physique. */
  record(time, sample) {
    if (time - this.lastSample < 1 / 60 - 1e-9) return;
    this.lastSample = time;
    const tr = this.trace;
    const i = this.head;
    tr.time[i] = time;
    tr.steering[i] = sample.steering;
    tr.throttle[i] = sample.throttle;
    tr.brake[i] = sample.brake;
    tr.gear[i] = sample.gear;
    tr.along[i] = sample.along;
    tr.across[i] = sample.across;
    this.head = (i + 1) % this.capacity;
    this.count = Math.min(this.count + 1, this.capacity);
  }

  clear() {
    this.count = 0;
    this.head = 0;
    this.lastSample = -1;
  }

  resize(width, height, dpr) {
    this.canvas.width = Math.round(width * dpr);
    this.canvas.height = Math.round(height * dpr);
    this.canvas.style.width = `${width}px`;
    this.canvas.style.height = `${height}px`;
    this.dpr = dpr;
    this.width = width;
    this.height = height;
  }

  /** `view` : la sortie du pas, l'état du moteur, le montage, les commandes, l'accélération dans le plan (g). */
  draw(view) {
    const ctx = this.ctx;
    ctx.setTransform(1, 0, 0, 1, 0, 0);
    ctx.clearRect(0, 0, this.canvas.width, this.canvas.height);
    if (!this.visible || !view) return;
    const panelW = 372, panelH = 742;
    const scale = Math.min(1, (this.width * 0.48) / panelW, (this.height - 24) / panelH);
    const x0 = this.width - panelW * scale - 12;
    const y0 = Math.max(12, Math.min(76, this.height - panelH * scale - 12));
    ctx.setTransform(this.dpr * scale, 0, 0, this.dpr * scale, this.dpr * x0, this.dpr * y0);
    ctx.fillStyle = SURFACE;
    roundRect(ctx, 0, 0, panelW, panelH, 10);
    ctx.fill();
    ctx.fillStyle = TEXT;
    ctx.font = font(15, 600);
    ctx.textBaseline = 'alphabetic';
    ctx.fillText(t('physics'), 14, 24);
    ctx.fillStyle = TEXT_DIM;
    ctx.font = font(11);
    ctx.fillText(t('ov.note'), 14, 40);
    this.drawGrip(ctx, view, 14, 52);
    this.drawGg(ctx, view, 14, 374);
    this.drawAids(ctx, view, 200, 374);
    this.drawTraces(ctx, view, 14, 562);
  }

  drawGrip(ctx, view, x0, y0) {
    ctx.fillStyle = TEXT_DIM;
    ctx.font = font(11);
    wrapText(ctx, t('ov.grip'), x0, y0 + 10, 340, 13);
    wrapText(ctx, t('ov.bars'), x0, y0 + 24, 340, 13);
    const { out, mount } = view;
    // L'échelle des charges : deux fois la part d'un quart de la voiture.
    const loadScale = (2 * mount.massKg * 9.81) / 4;
    for (let i = 0; i < 4; i++) {
      const w = out.wheels[i];
      const cx = x0 + (i % 2) * 176 + 60;
      const cy = y0 + 46 + Math.floor(i / 2) * 138 + 52;
      const R = 44;
      const sliding = w.contact && w.gripUsed >= 1;
      ctx.strokeStyle = GRID;
      ctx.lineWidth = 1;
      ctx.beginPath();
      ctx.moveTo(cx - R - 4, cy);
      ctx.lineTo(cx + R + 4, cy);
      ctx.moveTo(cx, cy - R - 4);
      ctx.lineTo(cx, cy + R + 4);
      ctx.stroke();
      ctx.strokeStyle = sliding ? WARNING : TEXT_DIM;
      ctx.lineWidth = sliding ? 2.5 : 1.5;
      ctx.beginPath();
      ctx.arc(cx, cy, R, 0, 2 * Math.PI);
      ctx.stroke();
      // La force du pneu rapportée à son sommet : vers le haut en avant, vers la gauche à gauche (vue de dessus).
      if (w.contact && w.peakForceX > 0 && w.peakForceY > 0) {
        const fx = w.tyreForceX / w.peakForceX, fy = w.tyreForceY / w.peakForceY;
        const k = Math.min(1, 1.25 / Math.max(Math.hypot(fx, fy), 1e-9));
        const px = cx - fy * R * k, py = cy - fx * R * k;
        ctx.strokeStyle = SERIES.steering;
        ctx.lineWidth = 2;
        ctx.beginPath();
        ctx.moveTo(cx, cy);
        ctx.lineTo(px, py);
        ctx.stroke();
        ctx.fillStyle = SERIES.steering;
        ctx.strokeStyle = '#16181c';
        ctx.lineWidth = 2;
        ctx.beginPath();
        ctx.arc(px, py, 4.5, 0, 2 * Math.PI);
        ctx.fill();
        ctx.stroke();
      }
      ctx.fillStyle = TEXT;
      ctx.font = font(12, 600);
      ctx.textAlign = 'center';
      ctx.fillText(t('ov.wheels').split(' ')[i], cx, cy - R - 8);
      ctx.font = font(11);
      ctx.fillStyle = sliding ? WARNING : TEXT;
      ctx.fillText(`${fixed(Math.min(w.gripUsed, 9.99) * 100, 0)} %`, cx, cy + R + 15);
      ctx.fillStyle = TEXT_DIM;
      ctx.fillText(`${t('ov.slipAngle')} ${fixed(deg(w.slipAngle), 1)}°  ${t('ov.slipRatio')} ${fixed(w.slipRatio, 2)}`, cx, cy + R + 29);
      ctx.textAlign = 'left';
      // La charge (N) et le débattement (m), en barres, avec leur valeur.
      const bx = cx + R + 14, top = cy - R, height = 2 * R;
      bar(ctx, bx, top, 10, height, w.loadN / loadScale, TEXT_DIM, 0);
      const axle = i < 2 ? 0 : 1;
      const bump = mount.bumpTravelM[axle], rebound = mount.reboundTravelM[axle];
      const zero = top + height * (bump / (bump + rebound));
      bar(ctx, bx + 30, top, 10, height, (w.travelM + rebound) / (bump + rebound), w.bumpStopN > 0 ? WARNING : TEXT_DIM, zero);
      ctx.fillStyle = TEXT_DIM;
      ctx.font = font(9.5);
      ctx.textAlign = 'center';
      ctx.fillText('kN', bx + 5, top - 4);
      ctx.fillText('mm', bx + 35, top - 4);
      ctx.fillStyle = TEXT;
      ctx.fillText(`${fixed(w.loadN / 1000, 1)}`, bx + 5, top + height + 12);
      ctx.fillText(`${fixed(w.travelM * 1000, 0)}`, bx + 35, top + height + 12);
      ctx.textAlign = 'left';
    }
  }

  drawGg(ctx, view, x0, y0) {
    const size = 140, cx = x0 + size / 2, cy = y0 + 22 + size / 2, gMax = 1.5;
    const k = size / 2 / gMax;
    ctx.fillStyle = TEXT_DIM;
    ctx.font = font(11);
    ctx.fillText(t('ov.gg'), x0, y0 + 10);
    ctx.strokeStyle = GRID;
    ctx.lineWidth = 1;
    for (const g of [0.5, 1.0]) {
      ctx.beginPath();
      ctx.arc(cx, cy, g * k, 0, 2 * Math.PI);
      ctx.stroke();
    }
    ctx.beginPath();
    ctx.moveTo(cx - size / 2, cy);
    ctx.lineTo(cx + size / 2, cy);
    ctx.moveTo(cx, cy - size / 2);
    ctx.lineTo(cx, cy + size / 2);
    ctx.stroke();
    ctx.fillStyle = TEXT_DIM;
    ctx.font = font(9.5);
    ctx.fillText('1 g', cx + k * 0.72, cy - k * 0.72);
    ctx.fillText(t('ov.long'), cx + 3, cy - size / 2 + 9);
    ctx.fillText(t('ov.lat'), cx - size / 2, cy - 4);
    // La traînée des trois dernières secondes : en avant vers le haut, à gauche vers la gauche.
    const tr = this.trace;
    const now = view.time;
    for (let n = 0; n < this.count; n++) {
      const i = (this.head - 1 - n + this.capacity) % this.capacity;
      const age = now - tr.time[i];
      if (age > TRAIL_S) break;
      ctx.globalAlpha = 0.85 * (1 - age / TRAIL_S);
      ctx.fillStyle = SERIES.steering;
      ctx.fillRect(cx - tr.across[i] * k - 1.5, cy - tr.along[i] * k - 1.5, 3, 3);
    }
    ctx.globalAlpha = 1;
    const ax = view.along, ay = view.across;
    ctx.fillStyle = TEXT;
    ctx.strokeStyle = '#16181c';
    ctx.lineWidth = 2;
    ctx.beginPath();
    ctx.arc(cx - Math.max(-gMax, Math.min(gMax, ay)) * k, cy - Math.max(-gMax, Math.min(gMax, ax)) * k, 5, 0, 2 * Math.PI);
    ctx.fill();
    ctx.stroke();
    ctx.fillStyle = TEXT;
    ctx.font = font(11);
    ctx.fillText(`${t('ov.long')} ${fixed(ax, 2)} g   ${t('ov.lat')} ${fixed(ay, 2)} g`, x0, y0 + size + 36);
  }

  drawAids(ctx, view, x0, y0) {
    const { out } = view;
    ctx.fillStyle = TEXT_DIM;
    ctx.font = font(11);
    ctx.fillText(t('ov.sideslip'), x0, y0 + 10);
    ctx.fillStyle = TEXT;
    ctx.font = font(22, 600);
    ctx.fillText(`${fixed(deg(out.sideslip), 1)}°`, x0, y0 + 36);
    // Le lacet face à la consigne de l'ESP.
    ctx.fillStyle = TEXT_DIM;
    ctx.font = font(11);
    ctx.fillText(t('ov.yaw'), x0, y0 + 60);
    ctx.fillStyle = TEXT;
    ctx.font = font(13, 600);
    ctx.fillText(`${fixed(deg(view.yawRate), 0)} / ${fixed(deg(out.yawTarget), 0)} °/s`, x0, y0 + 78);
    ctx.fillStyle = TEXT_DIM;
    ctx.font = font(11);
    ctx.fillText(t('ov.aids'), x0, y0 + 104);
    const aids = [
      ['ov.abs', out.abs, view.aids.abs],
      ['ov.tcs', out.traction, view.aids.traction],
      ['ov.esp', out.stability, view.aids.stability],
    ];
    aids.forEach(([key, active, enabled], k) => {
      const x = x0 + k * 54, y = y0 + 112;
      ctx.fillStyle = active ? WARNING : 'rgba(239,239,239,0.08)';
      roundRect(ctx, x, y, 48, 24, 5);
      ctx.fill();
      ctx.fillStyle = active ? '#16181c' : enabled ? TEXT : 'rgba(239,239,239,0.35)';
      ctx.font = font(12, 700);
      ctx.textAlign = 'center';
      ctx.fillText(t(key), x + 24, y + 16.5);
      ctx.textAlign = 'left';
      if (!enabled) {
        ctx.strokeStyle = 'rgba(239,239,239,0.35)';
        ctx.lineWidth = 1.5;
        ctx.beginPath();
        ctx.moveTo(x + 6, y + 12);
        ctx.lineTo(x + 42, y + 12);
        ctx.stroke();
      }
    });
    ctx.fillStyle = TEXT_DIM;
    ctx.font = font(11);
    ctx.fillText(`${t('ov.speed')} ${fixed(view.speedKmh, 0)} ${t('hud.kmh')} · ${fixed(view.rpm, 0)} ${t('hud.rpm')}`, x0, y0 + 160);
  }

  drawTraces(ctx, view, x0, y0) {
    const w = 344, laneH = 34, gap = 4;
    ctx.fillStyle = TEXT_DIM;
    ctx.font = font(11);
    ctx.fillText(t('ov.traces'), x0, y0 + 10);
    const lanes = [
      ['steering', 'ov.steering', -1, 1, (v) => `${fixed(v * view.lockDeg, 0)}°`],
      ['throttle', 'ov.throttle', 0, 1, (v) => `${fixed(v * 100, 0)} %`],
      ['brake', 'ov.brake', 0, 1, (v) => `${fixed(v * 100, 0)} %`],
      ['gear', 'ov.gear', -1, Math.max(view.gears, 1), (v) => (v < 0 ? t('hud.reverse') : v === 0 ? t('hud.neutral') : String(v))],
    ];
    const tr = this.trace;
    const now = view.time;
    lanes.forEach(([name, key, lo, hi, label], k) => {
      const top = y0 + 18 + k * (laneH + gap);
      ctx.fillStyle = 'rgba(239,239,239,0.05)';
      ctx.fillRect(x0, top, w, laneH);
      if (lo < 0 && hi > 0) {
        ctx.strokeStyle = GRID;
        ctx.lineWidth = 1;
        const zy = top + laneH * (hi / (hi - lo));
        ctx.beginPath();
        ctx.moveTo(x0, zy);
        ctx.lineTo(x0 + w, zy);
        ctx.stroke();
      }
      ctx.strokeStyle = SERIES[name];
      ctx.lineWidth = 2;
      ctx.lineJoin = 'round';
      ctx.beginPath();
      let started = false;
      let last = 0;
      let lastY = 0;
      for (let n = this.count - 1; n >= 0; n--) {
        const i = (this.head - 1 - n + this.capacity) % this.capacity;
        const age = now - tr.time[i];
        if (age > HISTORY_S) continue;
        const v = tr[name][i];
        last = v;
        const x = x0 + w * (1 - age / HISTORY_S);
        const y = top + laneH * (1 - (Math.max(lo, Math.min(hi, v)) - lo) / (hi - lo));
        if (!started) {
          ctx.moveTo(x, y);
          started = true;
        } else if (name === 'gear') {
          // Le rapport change d'un coup : des marches, pas des pentes.
          ctx.lineTo(x, lastY);
          ctx.lineTo(x, y);
        } else ctx.lineTo(x, y);
        lastY = y;
      }
      ctx.stroke();
      // L'étiquette directe : le nom et la valeur actuelle, à l'encre du texte, la pastille à la couleur de la série, sur un fond qui
      // la garde lisible quand la courbe passe dessous.
      const text = `${t(key)}  ${label(name === 'gear' ? Math.round(last) : last)}`;
      ctx.font = font(10.5, 600);
      ctx.fillStyle = 'rgba(22, 24, 28, 0.82)';
      roundRect(ctx, x0 + 3, top + 3, ctx.measureText(text).width + 22, 15, 3);
      ctx.fill();
      ctx.fillStyle = SERIES[name];
      ctx.fillRect(x0 + 7, top + 6.5, 8, 8);
      ctx.fillStyle = TEXT;
      ctx.fillText(text, x0 + 19, top + 14.5);
    });
  }
}

function roundRect(ctx, x, y, w, h, r) {
  ctx.beginPath();
  ctx.moveTo(x + r, y);
  ctx.arcTo(x + w, y, x + w, y + h, r);
  ctx.arcTo(x + w, y + h, x, y + h, r);
  ctx.arcTo(x, y + h, x, y, r);
  ctx.arcTo(x, y, x + w, y, r);
  ctx.closePath();
}

/** Une barre verticale remplie de bas en haut (`share` de 0 à 1), ou depuis `zero` si on le donne. */
function bar(ctx, x, top, w, h, share, color, zero) {
  ctx.fillStyle = 'rgba(239,239,239,0.08)';
  ctx.fillRect(x, top, w, h);
  const s = Math.max(0, Math.min(1, share));
  const y = top + h * (1 - s);
  ctx.fillStyle = color;
  if (zero) {
    ctx.fillRect(x, Math.min(y, zero), w, Math.max(Math.abs(zero - y), 1.5));
    ctx.fillStyle = TEXT;
    ctx.fillRect(x - 2, zero - 0.5, w + 4, 1);
  } else {
    ctx.fillRect(x, y, w, top + h - y);
  }
}

function wrapText(ctx, text, x, y, width, lineHeight) {
  const words = text.split(' ');
  let line = '';
  for (const word of words) {
    const next = line ? `${line} ${word}` : word;
    if (ctx.measureText(next).width > width && line) {
      ctx.fillText(line, x, y);
      line = word;
      y += lineHeight;
    } else line = next;
  }
  if (line) ctx.fillText(line, x, y);
}
