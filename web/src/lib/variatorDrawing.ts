/**
 * Les variateurs que sait montrer `VariatorView` : celui d'une CVT (courroie d'acier serrée par l'huile) et celui d'un scooter (galets, courroie de
 * caoutchouc, embrayage centrifuge). Chacun apporte son mouvement, sa coupe 2D, sa scène 3D, ses noms et sa légende ; la vue n'en sait pas plus.
 */
import type { Theme } from './canvas';
import { cvtAnchors, cvtLayout, CvtMotion, newCvtFrame, primaryRadius, type CvtAnchor, type CvtLayout } from './cvtModel';
import { CvtPainter } from './cvtPaint2d';
import { gearLabel, type BoxSpec, type Telemetry } from './engine';
import { fixed, t, whole } from './i18n.svelte';
import type { Motion } from './motion';
import type { Stage3D } from './render3d';
import { newRollerFrame, rollerAnchors, rollerLayout, RollerMotion, type RollerAnchor, type RollerLayout } from './rollerModel';
import { RollerPainter } from './rollerPaint2d';
import { drawRatioGauge } from './variatorPaint';

export interface VariatorScene3D {
  readonly triangles: number;
  setTheme(theme: Theme): void;
  update(engineAngle: number): void;
  dispose(): void;
}
export interface VariatorAnchor {
  key: CvtAnchor['key'] | RollerAnchor['key'];
  x: number;
  u: number;
  v: number;
}
export interface VariatorDrawing {
  readonly kind: 'cvt' | 'rollers';
  readonly layout: CvtLayout | RollerLayout;
  readonly kin: CvtMotion | RollerMotion;
  readonly anchors: readonly VariatorAnchor[];
  feed(telemetry: Telemetry, motion: Motion, seconds: number): void;
  draw2d(ctx: CanvasRenderingContext2D, theme: Theme, width: number, height: number): void;
  /** La jauge du rapport, par-dessus la 3D. */
  gauge(ctx: CanvasRenderingContext2D, theme: Theme, width: number, height: number): void;
  anchorAt(index: number, out: { x: number; y: number }): boolean;
  /** La classe de la scène, chargée à la demande. */
  scene3d(): Promise<(stage: Stage3D) => VariatorScene3D>;
  /** Ce qui ne va pas et qu'on ne voit pas d'un coup d'œil : la courroie glisse, ou a cassé. */
  trouble(telemetry: Telemetry): string | null;
  caption(telemetry: Telemetry): string[];
}

/** Le dessin de cette boîte, `null` si elle n'a pas de variateur. `ratio` : celui où en était le précédent. */
export function variatorDrawing(box: BoxSpec, ratio = 0): VariatorDrawing | null {
  if (box.roller) return rollerDrawing(box, ratio);
  return box.cvt ? cvtDrawing(box, ratio) : null;
}

const within = (ratio: number, ends: { low: number; high: number }) => (ratio > 0 ? Math.min(Math.max(ratio, ends.high), ends.low) : ends.low);

function cvtDrawing(box: BoxSpec, ratio: number): VariatorDrawing | null {
  const layout = cvtLayout(box);
  if (!layout) return null;
  const kin = new CvtMotion(layout);
  kin.ratio = within(ratio, layout.cvt);
  const painter = new CvtPainter(layout);
  const anchors: CvtAnchor[] = cvtAnchors(layout, kin.path, []);
  const frame = newCvtFrame();
  const simulated = box.gears.map((g) => g.ratio);
  const text = () => ({ section: t('cvt.view.section'), face: t('cvt.view.face'), high: t('cvt.view.long'), low: t('cvt.view.short') });
  let step = 0;
  return {
    kind: 'cvt', layout, kin, anchors,
    feed(telemetry, motion, seconds) {
      // En marche arrière, un train épicycloïdal inverse la poulie primaire : tout le variateur tourne à l'envers.
      frame.inputRpm = telemetry.gear < 0 ? -motion.inputRpm : motion.inputRpm;
      frame.ratio = telemetry.cvtRatio;
      frame.step = telemetry.cvtStep;
      frame.clampBar = telemetry.cvtClampBar;
      frame.slipMs = telemetry.cvtSlipMs;
      frame.torqueNm = motion.clutchTorque;
      frame.slow = motion.slow;
      frame.frozen = motion.reduced;
      step = telemetry.cvtStep;
      kin.update(frame, seconds);
      cvtAnchors(layout, kin.path, anchors);
    },
    draw2d: (ctx, theme, width, height) => painter.draw(ctx, theme, kin, step, simulated, width, height, text()),
    gauge: (ctx, theme, width, height) => drawRatioGauge(ctx, theme, layout.cvt, kin.ratio, step, simulated, width, height, text()),
    anchorAt: (index, out) => painter.anchorAt(anchors[index], out),
    scene3d: async () => {
      const { CvtScene } = await import('./cvtScene');
      return (stage) => new CvtScene(stage, layout, kin);
    },
    trouble: (telemetry) => (telemetry.boxBroken ? t('cvt.view.broken') : telemetry.cvtSlipMs > 0.3 ? t('cvt.view.slipping', { speed: fixed(telemetry.cvtSlipMs, 1) }) : null),
    caption(telemetry) {
      // Tirée de la télémétrie et non du dessin, qui s'arrête hors de l'écran.
      const beltMs = telemetry.cvtRatio > 0 ? (telemetry.clutchInputRpm * Math.PI * primaryRadius(layout.cvt, telemetry.cvtRatio)) / 30000 : 0;
      return [
        telemetry.gear === 0 ? t('box.caption.neutral') : telemetry.gear < 0 ? t('box.caption.reverse') : telemetry.cvtStep > 0 ? t('cvt.caption.step', { gear: telemetry.cvtStep }) : gearLabel(telemetry),
        t('cvt.caption.ratio', { ratio: fixed(telemetry.cvtRatio, 2) }),
        t('box.caption.input', { rpm: whole(telemetry.clutchInputRpm) }), t('cvt.caption.secondary', { rpm: whole(telemetry.outputRpm) }),
        t('cvt.caption.belt', { speed: fixed(Math.abs(beltMs), 1) }), t('cvt.caption.clamp', { bar: whole(telemetry.cvtClampBar) }),
      ];
    },
  };
}

function rollerDrawing(box: BoxSpec, ratio: number): VariatorDrawing | null {
  const layout = rollerLayout(box);
  if (!layout) return null;
  const kin = new RollerMotion(layout);
  kin.ratio = within(ratio, layout.roller);
  const painter = new RollerPainter(layout);
  const anchors: RollerAnchor[] = rollerAnchors(layout, kin, []);
  const frame = newRollerFrame();
  const text = () => ({ section: t('rollers.view.section'), face: t('rollers.view.face'), high: t('cvt.view.long'), low: t('cvt.view.short') });
  return {
    kind: 'rollers', layout, kin, anchors,
    feed(telemetry, motion, seconds) {
      frame.engineRpm = motion.rpm;
      frame.secondaryRpm = telemetry.secondaryRpm;
      frame.drumRpm = telemetry.outputRpm;
      frame.ratio = telemetry.cvtRatio;
      frame.travelMm = telemetry.rollerTravel;
      frame.slipMs = telemetry.cvtSlipMs;
      frame.slipKw = motion.clutchSlipKw;
      frame.slow = motion.slow;
      frame.frozen = motion.reduced;
      kin.update(frame, seconds);
      rollerAnchors(layout, kin, anchors);
    },
    draw2d: (ctx, theme, width, height) => painter.draw(ctx, theme, kin, width, height, text()),
    gauge: (ctx, theme, width, height) => drawRatioGauge(ctx, theme, layout.roller, kin.ratio, 0, [], width, height, text()),
    anchorAt: (index, out) => painter.anchorAt(anchors[index], out),
    scene3d: async () => {
      const { RollerScene } = await import('./rollerScene');
      return (stage) => new RollerScene(stage, layout, kin);
    },
    trouble: (telemetry) => (telemetry.boxBroken ? t('cvt.view.broken') : kin.sliding ? t('cvt.view.slipping', { speed: fixed(telemetry.cvtSlipMs, 1) }) : null),
    caption(telemetry) {
      const share = layout.roller.travelMm > 0 ? telemetry.rollerTravel / layout.roller.travelMm : 0;
      return [
        shoeState(telemetry, layout.roller),
        t('cvt.caption.ratio', { ratio: fixed(telemetry.cvtRatio, 2) }), t('rollers.caption.rollers', { percent: whole(share * 100) }),
        t('rollers.caption.engine', { rpm: whole(telemetry.rpm) }), t('cvt.caption.secondary', { rpm: whole(telemetry.secondaryRpm) }), t('rollers.caption.drum', { rpm: whole(telemetry.outputRpm) }),
      ];
    },
  };
}

/** L'embrayage centrifuge, en un mot : les masselottes ne touchent pas, glissent, ou tiennent. */
export function shoeState(telemetry: Telemetry, roller: { clutchInRpm: number; low: number }): string {
  if (telemetry.secondaryRpm < roller.clutchInRpm / roller.low) return t('rollers.caption.open');
  return Math.abs(telemetry.secondaryRpm - telemetry.outputRpm) > 0.02 * telemetry.secondaryRpm ? t('rollers.caption.clutch') : t('rollers.caption.locked');
}
