#include "revforge/tmeasy.hpp"

#include <cmath>

// TMeasy (Rill) : voir tmeasy.hpp, et docs/vehicule.md, § 2. Rien ici ne passe par la bibliothèque mathématique hors `sqrt` et
// `fabs` : des sommes, des produits et des divisions, au résultat identique partout.

namespace revforge {

namespace {

// Sous cette vitesse (roue et contact, m/s), le pneu est à l'arrêt : sa borne est celle du vecteur (supposé ; un marcheur va six fois plus vite).
constexpr double kStillMs = 0.25;

double clamp(double v, double low, double high) { return v < low ? low : (v > high ? high : v); }
double sign(double v) { return v < 0.0 ? -1.0 : 1.0; }

/** Une force rapportée à la charge, à u = F_z/F_N : la parabole de Rill (éq. 3.109) par F_N et 2·F_N, droite par newton. */
double perLoad(double atNominal, double atDouble, double u) { return 2.0 * atNominal - atDouble - u * (atNominal - atDouble); }
/** Un glissement : la droite de Rill (éq. 3.110). */
double slipAt(double atNominal, double atDouble, double u) { return atNominal + (atDouble - atNominal) * (u - 1.0); }
/** La même courbe à un autre sommet : pente et glissement franc le suivent. */
void raise(TmeasyCurve& c, double peak) {
    const double share = peak / c.peak;
    c.slope *= share;
    c.slide *= share;
    c.peak = peak;
}

}  // namespace

void setTyreShape(TmeasySpec& spec, TyreShape shape) {
    const TmeasySpec tno;
    spec.x[0] = tno.x[0];
    spec.x[1] = tno.x[1];
    spec.y[0] = tno.y[0];
    spec.y[1] = tno.y[1];
    for (int k = 0; k < 2; ++k) {
        spec.trailRatio[k] = tno.trailRatio[k];
        spec.trailZeroSlip[k] = tno.trailZeroSlip[k];
        spec.trailEndSlip[k] = tno.trailEndSlip[k];
    }
    if (shape == TyreShape::HighProfile) {
        // Les trois jeux ramenés à μ_x = 1,04 à F_N par la règle de Rill (éq. 3.111 : sommets et glissements multipliés, pentes gardées) :
        // × 1 (TNO, 1,04), × 0,895 (PAC2002, 1,162 à 5,2 kN), × 0,92 (Chrono, 1,13). Glissement franc de Chrono et de TNO, inchangé.
        spec.x[0] = {20.9, 0.126, 1.04, 0.50, 0.74};
        spec.x[1] = {24.1, 0.126, 0.95, 0.50, 0.72};
        spec.y[0] = {15.4, 0.156, 0.91, 0.97, 0.83 * 0.91};
        spec.y[1] = {10.2, 0.213, 0.80, 1.07, 0.85 * 0.80};
    } else if (shape == TyreShape::LowProfile) {
        // Au freinage (1,234 et 1,106 ; en traction, 1,356 et 1,181), × 0,843 : le banc au-dessus de la route de 10 à 16 % (SAE 2026-26-0578).
        // La chasse : 33 mm à 4,49 kN sur 0,156 m de contact ; elle s'annule au sommet.
        spec.x[0] = {29.9, 0.098, 1.04, 0.50, 0.82 * 1.04};
        spec.x[1] = {34.7, 0.063, 0.93, 0.50, 0.80 * 0.93};
        spec.y[0] = {19.6, 0.0945, 0.953, 0.97, 0.83 * 0.953};
        spec.y[1] = {13.4, 0.090, 0.746, 1.07, 0.85 * 0.746};
        spec.trailRatio[0] = spec.trailRatio[1] = 0.21;
        spec.trailZeroSlip[0] = 0.0945;
        spec.trailZeroSlip[1] = 0.090;
    } else if (shape == TyreShape::Racing) {
        // μ_x = 1,65 et μ_y = 1,85 à 3 kN, 0,05 de moins par kilonewton (TU München), lus à 5 et 10 kN et divisés par le λ d'un slick (1,60) : 1,55 et
        // 1,30 en long, 1,75 et 1,50 en travers. Les pentes suivent les sommets : mêmes glissements, mêmes courbes que `LowProfile`.
        setTyreShape(spec, TyreShape::LowProfile);
        constexpr double kSlick = 1.60;
        const double along[2] = {1.55 / kSlick, 1.30 / kSlick}, across[2] = {1.75 / kSlick, 1.50 / kSlick};
        for (int k = 0; k < 2; ++k) {
            raise(spec.x[k], along[k]);
            raise(spec.y[k], across[k]);
        }
    }
}

TmeasyPoints tmeasyPoints(const TmeasySpec& spec, bool lateral, double loadN, double lambda) {
    const TmeasyCurve* c = lateral ? spec.y : spec.x;
    const double fz = loadN > 0.0 ? loadN : 0.0;
    // Au-delà de 2·F_N, chaque valeur garde celle de 2·F_N par newton (supposé) : la parabole y redescendrait.
    const double u = clamp(fz / spec.nominalLoadN, 0.0, 2.0);
    TmeasyPoints p;
    p.slope = fz * perLoad(c[0].slope, c[1].slope, u);
    p.peak = fz * perLoad(c[0].peak, c[1].peak, u) * lambda;
    p.slide = fz * perLoad(c[0].slide, c[1].slide, u) * lambda;
    p.peakSlip = slipAt(c[0].peakSlip, c[1].peakSlip, u) * lambda;
    p.slideSlip = slipAt(c[0].slideSlip, c[1].slideSlip, u) * lambda;
    // Un plancher numérique, sans effet sur un pneu chargé : le sommet et le glissement franc restent dans l'ordre.
    if (p.peakSlip < 1e-4) p.peakSlip = 1e-4;
    if (p.slideSlip < 1.01 * p.peakSlip) p.slideSlip = 1.01 * p.peakSlip;
    return p;
}

double tmeasyGeneralized(double s, double slope, double peakSlip, double peak, double slideSlip, double slide) {
    if (peak <= 0.0 || slope <= 0.0) return 0.0;
    if (s <= peakSlip) {
        // F = dF0·s / (1 + u·(u + dF0·s_M/F_M − 2)), u = s/s_M : pente dF0 à l'origine, F_M au sommet, pente nulle au sommet.
        const double u = s / peakSlip;
        return slope * s / (1.0 + u * (u + slope * peakSlip / peak - 2.0));
    }
    if (s < slideSlip) {
        const double sigma = (s - peakSlip) / (slideSlip - peakSlip);
        return peak - (peak - slide) * sigma * sigma * (3.0 - 2.0 * sigma);
    }
    return slide;
}

TmeasySteady tmeasySteady(const TmeasySpec& spec, double loadN, double sx, double sy, double lambda) {
    TmeasySteady out;
    if (loadN <= 0.0) return out;
    const TmeasyPoints px = tmeasyPoints(spec, false, loadN, lambda);
    const TmeasyPoints py = tmeasyPoints(spec, true, loadN, lambda);
    out.peakX = px.peak;
    out.peakY = py.peak;
    // Les glissements normés (Rill, éq. 3.128 à 3.133) : un glissement généralisé, et sa direction.
    const double rx = px.peak / px.slope;
    const double ry = py.peak / py.slope;
    const double hatX = px.peakSlip / (px.peakSlip + py.peakSlip) + rx / (rx + ry);
    const double hatY = py.peakSlip / (px.peakSlip + py.peakSlip) + ry / (rx + ry);
    const double nx = sx / hatX;
    const double ny = sy / hatY;
    const double s = std::sqrt(nx * nx + ny * ny);
    out.slip = s;
    if (s < 1e-12) {
        out.perSlipX = px.slope;
        out.perSlipY = py.slope;
        out.fx = px.slope * sx;
        out.fy = py.slope * sy;
        out.peakN = px.peak;
        return out;
    }
    const double c = nx / s;
    const double si = ny / s;
    const double slope = std::sqrt((px.slope * hatX * c) * (px.slope * hatX * c) + (py.slope * hatY * si) * (py.slope * hatY * si));
    const double peakSlip = std::sqrt((px.peakSlip / hatX * c) * (px.peakSlip / hatX * c) + (py.peakSlip / hatY * si) * (py.peakSlip / hatY * si));
    const double peak = std::sqrt((px.peak * c) * (px.peak * c) + (py.peak * si) * (py.peak * si));
    const double slideSlip = std::sqrt((px.slideSlip / hatX * c) * (px.slideSlip / hatX * c) + (py.slideSlip / hatY * si) * (py.slideSlip / hatY * si));
    const double slide = std::sqrt((px.slide * c) * (px.slide * c) + (py.slide * si) * (py.slide * si));
    const double f = tmeasyGeneralized(s, slope, peakSlip, peak, slideSlip > peakSlip ? slideSlip : 1.01 * peakSlip, slide);
    out.fx = f * c;
    out.fy = f * si;
    out.perSlipX = f / s / hatX;
    out.perSlipY = f / s / hatY;
    out.peakN = peak;
    out.sliding = s > peakSlip;
    return out;
}

double tmeasyTrailM(const TmeasySpec& spec, double loadN, double sy, double lambda) {
    if (loadN <= 0.0) return 0.0;
    const double u = clamp(loadN / spec.nominalLoadN, 0.0, 2.0);
    const double ratio = slipAt(spec.trailRatio[0], spec.trailRatio[1], u);
    // Les glissements suivent λ, comme ceux du sommet (éq. 3.111 ; supposé pour la chasse).
    const double zero = slipAt(spec.trailZeroSlip[0], spec.trailZeroSlip[1], u) * lambda;
    const double end = slipAt(spec.trailEndSlip[0], spec.trailEndSlip[1], u) * lambda;
    // La longueur de contact L = 2·√(r₀·Δz) : 0,154 m à 4 kN sur 210 kN/m, d'où 27 mm de chasse avec (n/L)₀ = 0,178, les 28 mm de
    // TNO (calculé).
    const double deflection = loadN / spec.verticalNPerM;
    const double length = 2.0 * std::sqrt(spec.radiusM * deflection);
    const double a = std::fabs(sy);
    const double w = zero / end;
    double n = 0.0;
    if (a <= zero) {
        const double sigma = a / zero;
        n = ratio * ((1.0 - w) * (1.0 - sigma) + w * (1.0 - (3.0 - 2.0 * sigma) * sigma * sigma));
    } else if (a <= end) {
        const double tail = (end - a) / (end - zero);
        n = -ratio * (1.0 - w) * (a - zero) / zero * tail * tail;
    }
    return n * length;
}

double tmeasyRolling(const TmeasySpec& spec, double speedMs) {
    const double v = std::fabs(speedMs) * 3.6 / 100.0;
    const double v2 = v * v;
    return spec.rolling0 + spec.rolling1 * v + spec.rolling4 * v2 * v2;
}

TyreSubstep tyreSubstep(const TmeasySpec& spec, const TyreCarcass& carcass, const TyreContactInput& in, double dt) {
    TyreSubstep out;
    if (in.loadN <= 0.0) {
        // En l'air : plus de force, et la carcasse se détend (commitTyre la remet à zéro).
        out.limitX = 1e-9;
        return out;
    }
    const double w = in.rollingMs;
    const double vStar = std::fabs(w) + spec.referenceSpeedMs;
    const double transport = spec.standstill ? std::fabs(w) : vStar;
    // Le carrossage : un glissement latéral de plus, proportionnel au roulement, qui donne C_γ·γ en régime établi (C_γ = 0,9·F_z
    // par radian, TNO). Il s'éteint à l'arrêt, comme le glissement de carrossage de Rill, porté par la rotation de la roue.
    const TmeasyPoints py = tmeasyPoints(spec, true, in.loadN, in.lambda);
    const double camberShare = py.slope > 0.0 ? spec.camberPerLoad * in.loadN / py.slope : 0.0;
    const double vy = in.vy - camberShare * in.camber * transport;
    out.sx = (w - in.vx) / vStar;
    out.sy = -vy / vStar;
    out.steady = tmeasySteady(spec, in.loadN, out.sx, out.sy, in.lambda);
    const double fx = out.steady.perSlipX;
    const double fy = out.steady.perSlipY;
    if (!spec.carcass) {
        // Sans carcasse : la force du régime établi, sa pente sécante pour la roue, sans borne ni déformation.
        out.forceX = out.steady.fx;
        out.slopeX = fx / vStar;
        out.limitX = 1e300;
        out.forceY = out.steady.fy;
        out.trailM = tmeasyTrailM(spec, in.loadN, out.sy, in.lambda);
        out.alignNm = -out.trailM * out.forceY;
        return out;
    }

    // En long : ẋ(w) = A + B·w, F(w) = c·x + (c·h + d)·ẋ(w).
    const double cx = spec.carcassX, dx = spec.dampingX;
    const double denX = vStar * dx + fx;
    out.rateXPerW = fx / denX;
    out.rateX = (-fx * in.vx - transport * cx * carcass.x) / denX;
    out.forceX = cx * carcass.x + (cx * dt + dx) * (out.rateX + out.rateXPerW * w);
    out.slopeX = (cx * dt + dx) * out.rateXPerW;

    // En travers, face à la caisse du début du sous-pas.
    const double cy = spec.carcassY, dy = spec.dampingY;
    const double rateY = (-fy * vy - transport * cy * carcass.y) / (vStar * dy + fy);
    out.nextY = carcass.y + dt * rateY;
    out.forceY = cy * out.nextY + dy * rateY;

    // À l'arrêt ou presque (roue et contact), la vitesse du contact n'est plus un glissement : la carcasse qui se balance la donne toute,
    // le contact collé au sol. Sa direction change à chaque balancement, et borner chaque composante par celle du régime établi lâchait
    // alors la force qui retient la voiture : en travers d'une pente, freins serrés, elle se balançait sans fin et descendait de 7 mm/s.
    // La borne est celle du vecteur, dans la direction de la carcasse : l'ellipse des sommets, ou ce qu'en garde le régime établi au-delà.
    if (spec.standstill && std::fabs(w) < kStillMs && in.vx * in.vx + in.vy * in.vy < kStillMs * kStillMs) {
        double share = 1.0;
        if (out.steady.sliding && out.steady.peakN > 0.0) {
            share = std::sqrt(out.steady.fx * out.steady.fx + out.steady.fy * out.steady.fy) / out.steady.peakN;
            if (share > 1.0) share = 1.0;
        }
        const double boundX = share * out.steady.peakX + 1e-9;
        const double boundY = share * out.steady.peakY + 1e-9;
        const double ux = out.forceX / boundX;
        const double uy = out.forceY / boundY;
        const double demand = std::sqrt(ux * ux + uy * uy);
        if (demand > 1.0) {
            out.forceY /= demand;
            out.nextY = out.forceY / cy;
        }
        const double part = out.forceY / boundY;
        out.limitX = boundX * std::sqrt(part * part < 1.0 ? 1.0 - part * part : 0.0) + 1e-9;
        const double effective = fy > 0.0 ? out.forceY / fy : 0.0;
        out.trailM = tmeasyTrailM(spec, in.loadN, effective, in.lambda);
        out.alignNm = -out.trailM * out.forceY;
        return out;
    }

    // La borne de la variante d'arrêt.
    double limitY = 0.0;
    if (out.steady.sliding) {
        limitY = std::fabs(out.steady.fy);
        out.limitX = std::fabs(out.steady.fx);
    } else {
        limitY = out.steady.peakY;
    }
    if (std::fabs(out.forceY) > limitY) {
        out.forceY = sign(out.forceY) * limitY;
        out.nextY = out.forceY / cy;
    }
    if (!out.steady.sliding) {
        const double share = out.steady.peakY > 0.0 ? out.forceY / out.steady.peakY : 0.0;
        out.limitX = out.steady.peakX * std::sqrt(share * share < 1.0 ? 1.0 - share * share : 0.0);
    }
    if (out.limitX < 1e-9) out.limitX = 1e-9;

    // Le moment d'autoalignement, au glissement que dit la force de la carcasse.
    const double effective = fy > 0.0 ? out.forceY / fy : 0.0;
    out.trailM = tmeasyTrailM(spec, in.loadN, effective, in.lambda);
    out.alignNm = -out.trailM * out.forceY;
    return out;
}

void commitTyre(const TmeasySpec& spec, TyreCarcass& carcass, const TyreSubstep& step, double wNext, double appliedX, bool saturatedX, double dt) {
    if (step.steady.peakX <= 0.0 || !spec.carcass) {
        carcass = {};
        return;
    }
    if (saturatedX) carcass.x = appliedX / spec.carcassX;
    else carcass.x += dt * (step.rateX + step.rateXPerW * wNext);
    carcass.y = step.nextY;
}

}  // namespace revforge
