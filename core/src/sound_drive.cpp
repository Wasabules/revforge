#include "revforge/sound_drive.hpp"

namespace revforge {

namespace {

float mix(float a, float b, float t) { return a + (b - a) * t; }

TurboDrive mixTurbo(const TurboDrive& a, const TurboDrive& b, float t) {
    TurboDrive out = b;
    out.shaftHz = mix(a.shaftHz, b.shaftHz, t);
    out.shaftShare = mix(a.shaftShare, b.shaftShare, t);
    out.flowShare = mix(a.flowShare, b.flowShare, t);
    out.blowOffShare = mix(a.blowOffShare, b.blowOffShare, t);
    out.backflowShare = mix(a.backflowShare, b.backflowShare, t);
    out.wastegate = mix(a.wastegate, b.wastegate, t);
    out.wastegateFlowShare = mix(a.wastegateFlowShare, b.wastegateFlowShare, t);
    out.levelShare = mix(a.levelShare, b.levelShare, t);
    out.passage = mix(a.passage, b.passage, t);
    // L'anti-lag : qui bascule, entier ; sinon ses débits et sa chaleur suivent.
    if (a.antiLag.active == b.antiLag.active && a.antiLag.kind == b.antiLag.kind) {
        out.antiLag.evoRatio = mix(a.antiLag.evoRatio, b.antiLag.evoRatio, t);
        out.antiLag.heatShare = mix(a.antiLag.heatShare, b.antiLag.heatShare, t);
        out.antiLag.heatW = mix(a.antiLag.heatW, b.antiLag.heatW, t);
        out.antiLag.ignition = mix(a.antiLag.ignition, b.antiLag.ignition, t);
        out.antiLag.exhaustM3s = mix(a.antiLag.exhaustM3s, b.antiLag.exhaustM3s, t);
    }
    return out;
}

SuperchargerDrive mixCharger(const SuperchargerDrive& a, const SuperchargerDrive& b, float t) {
    SuperchargerDrive out;
    out.ratio = mix(a.ratio, b.ratio, t);
    out.liftPa = mix(a.liftPa, b.liftPa, t);
    out.inletPa = mix(a.inletPa, b.inletPa, t);
    out.flowShare = mix(a.flowShare, b.flowShare, t);
    out.speedShare = mix(a.speedShare, b.speedShare, t);
    return out;
}

EcuDrive mixEcu(const EcuDrive& a, const EcuDrive& b, float t) {
    if (a.active != b.active || a.fuelOnCut != b.fuelOnCut) return b;
    EcuDrive out = b;
    out.evoRatio = mix(a.evoRatio, b.evoRatio, t);
    out.firedShare = mix(a.firedShare, b.firedShare, t);
    out.unburntJoules = mix(a.unburntJoules, b.unburntJoules, t);
    out.ignition = mix(a.ignition, b.ignition, t);
    return out;
}

StartDrive mixStart(const StartDrive& a, const StartDrive& b, float t) {
    if (a.active != b.active) return b;
    StartDrive out = b;
    out.firing = mix(a.firing, b.firing, t);
    out.fill = mix(a.fill, b.fill, t);
    return out;
}

KnockDrive mixKnock(const KnockDrive& a, const KnockDrive& b, float t) {
    if (a.active != b.active) return b;
    KnockDrive out = b;
    out.excessDeg = mix(a.excessDeg, b.excessDeg, t);
    out.spreadDeg = mix(a.spreadDeg, b.spreadDeg, t);
    out.gasK = mix(a.gasK, b.gasK, t);
    out.share = mix(a.share, b.share, t);
    return out;
}

GearboxDrive mixGearbox(const GearboxDrive& a, const GearboxDrive& b, float t) {
    // Les chocs et les mouvements du baladeur se cumulent : le son réagit à leur accroissement, donc ils restent ceux de `b`.
    GearboxDrive out = b;
    out.inputOmega = mix(a.inputOmega, b.inputOmega, t);
    out.outputOmega = mix(a.outputOmega, b.outputOmega, t);
    out.torqueNm = mix(a.torqueNm, b.torqueNm, t);
    out.acyclism = mix(a.acyclism, b.acyclism, t);
    out.coneSlip = mix(a.coneSlip, b.coneSlip, t);
    out.coneTorque = mix(a.coneTorque, b.coneTorque, t);
    out.grind = mix(a.grind, b.grind, t);
    out.clutchSlip = mix(a.clutchSlip, b.clutchSlip, t);
    out.pedal = mix(a.pedal, b.pedal, t);
    out.variatorRatio = mix(a.variatorRatio, b.variatorRatio, t);
    out.beltMs = mix(a.beltMs, b.beltMs, t);
    out.beltSlipMs = mix(a.beltSlipMs, b.beltSlipMs, t);
    out.clampBar = mix(a.clampBar, b.clampBar, t);
    out.beltPullN = mix(a.beltPullN, b.beltPullN, t);
    return out;
}

ChassisDrive mixChassis(const ChassisDrive& a, const ChassisDrive& b, float t) {
    // Rien ne se cumule ici : les chocs d'un vibreur naissent de la position sur le relief, qui avance continûment, et ceux du
    // gravier d'un tirage. Tout ce qui varie suit une droite ; le sol et les réglages du coin basculent.
    ChassisDrive out = b;
    out.speedMs = mix(a.speedMs, b.speedMs, t);
    for (std::size_t k = 0; k < out.wheels.size(); ++k) {
        const ChassisWheel& p = a.wheels[k];
        const ChassisWheel& q = b.wheels[k];
        ChassisWheel& w = out.wheels[k];
        w.at = {mix(p.at.x, q.at.x, t), mix(p.at.y, q.at.y, t), mix(p.at.z, q.at.z, t)};
        w.loadN = mix(p.loadN, q.loadN, t);
        w.slipLongMs = mix(p.slipLongMs, q.slipLongMs, t);
        w.slipLatMs = mix(p.slipLatMs, q.slipLatMs, t);
        w.rollMs = mix(p.rollMs, q.rollMs, t);
        w.reliefM = p.reliefM + (q.reliefM - p.reliefM) * static_cast<double>(t);
        w.bumpStopN = mix(p.bumpStopN, q.bumpStopN, t);
        w.damperN = mix(p.damperN, q.damperN, t);
        // Une part inconnue (négative) ne se mêle pas à une part connue.
        if (p.saturation >= 0.0f && q.saturation >= 0.0f) w.saturation = mix(p.saturation, q.saturation, t);
    }
    return out;
}

}  // namespace

SoundDrive blendSoundDrive(const SoundDrive& from, const SoundDrive& to, float share) {
    if (share >= 1.0f) return to;
    const float t = share <= 0.0f ? 0.0f : share;
    SoundDrive out = to;
    out.rpm = mix(from.rpm, to.rpm, t);
    out.load = mix(from.load, to.load, t);
    out.boost = mix(from.boost, to.boost, t);
    // Un accélérateur inconnu (négatif) ne se mélange pas à un connu.
    if (from.throttle >= 0.0f && to.throttle >= 0.0f) out.throttle = mix(from.throttle, to.throttle, t);
    out.turbo = mixTurbo(from.turbo, to.turbo, t);
    if (from.twinTurbo && to.twinTurbo) out.turboB = mixTurbo(from.turboB, to.turboB, t);
    out.supercharger = mixCharger(from.supercharger, to.supercharger, t);
    out.ecu = mixEcu(from.ecu, to.ecu, t);
    out.chargeFill = mix(from.chargeFill, to.chargeFill, t);
    out.starterLoad = mix(from.starterLoad, to.starterLoad, t);
    out.starterSupply = mix(from.starterSupply, to.starterSupply, t);
    out.start = mixStart(from.start, to.start, t);
    out.roadSpeedMs = mix(from.roadSpeedMs, to.roadSpeedMs, t);
    out.roadSlipMs = mix(from.roadSlipMs, to.roadSlipMs, t);
    out.gearbox = mixGearbox(from.gearbox, to.gearbox, t);
    out.knock = mixKnock(from.knock, to.knock, t);
    out.cam.phaserDeg = mix(from.cam.phaserDeg, to.cam.phaserDeg, t);
    if (from.hasChassis && to.hasChassis) out.chassis = mixChassis(from.chassis, to.chassis, t);
    return out;
}

void SoundDriveFollower::push(const SoundDrive& drive, double time) {
    if (!started_) {
        from_ = drive;
        to_ = drive;
        span_ = 0.0;
        elapsed_ = 0.0;
        lastTime_ = time;
        started_ = true;
        return;
    }
    // Depuis là où le son en est : rien ne saute, même si l'état arrive avant que le précédent soit rejoint.
    from_ = span_ <= 0.0 || elapsed_ >= span_ - 1e-9 ? to_ : blendSoundDrive(from_, to_, static_cast<float>(elapsed_ / span_));
    to_ = drive;
    span_ = time > lastTime_ ? time - lastTime_ : 0.0;
    elapsed_ = 0.0;
    lastTime_ = time;
}

SoundDrive SoundDriveFollower::advance(double seconds) {
    elapsed_ += seconds;
    // Une nanoseconde de marge : un état reçu à chaque bloc est rejoint exactement, malgré l'arrondi des différences de temps.
    if (span_ <= 0.0 || elapsed_ >= span_ - 1e-9) return to_;
    return blendSoundDrive(from_, to_, static_cast<float>(elapsed_ / span_));
}

}  // namespace revforge
