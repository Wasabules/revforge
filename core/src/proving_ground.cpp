#include "revforge/proving_ground.hpp"

#include "portable_math.hpp"

#include <cmath>

// Le châssis de référence : voir proving_ground.hpp. Comme la brique, rien n'y passe par la bibliothèque mathématique hors `sqrt`,
// `fabs` et `floor` : les trajectoires sont les mêmes partout.

namespace revforge {

namespace {

constexpr double kPi = portable::kPi;
double clamp(double v, double low, double high) { return v < low ? low : (v > high ? high : v); }

}  // namespace

// ── Le sol plan ──

FlatGround::FlatGround(double gradePercent, Surface surface) : slope_(gradePercent / 100.0), surface_(surface) {
    normal_ = normalized(Vec3{-slope_, 0.0, 1.0});
}

void FlatGround::addPatch(double x0, double x1, double y0, double y1, Surface surface) {
    if (patchCount_ >= kMaxPatches) return;
    patches_[static_cast<std::size_t>(patchCount_++)] = Patch{x0, x1, y0, y1, surface};
}

GroundContact FlatGround::probe(const Vec3& origin, const Vec3& direction, double reach) const {
    GroundContact g;
    // Le plan z = pente·x passe par l'origine : n·(o + t·d) = 0.
    const double towards = dot(normal_, direction);
    if (towards >= -1e-12) return g;
    const double t = -dot(normal_, origin) / towards;
    if (t < 0.0 || t > reach) return g;
    g.hit = true;
    g.distanceM = t;
    g.point = origin + direction * t;
    g.normal = normal_;
    g.surface = surface_;
    for (int i = 0; i < patchCount_; ++i) {
        const Patch& p = patches_[static_cast<std::size_t>(i)];
        if (g.point.x >= p.x0 && g.point.x <= p.x1 && g.point.y >= p.y0 && g.point.y <= p.y1) g.surface = p.surface;
    }
    return g;
}

// ── La carte de hauteurs ──

HeightGround::HeightGround(int nx, int ny, double cellM, double originX, double originY, Surface surface)
    : nx_(nx), ny_(ny), cell_(cellM), ox_(originX), oy_(originY), surface_(surface), heights_(static_cast<std::size_t>(nx * ny), 0.0) {}

double HeightGround::cellAt(int ix, int iy) const {
    if (ix < 0 || iy < 0 || ix >= nx_ || iy >= ny_) return 0.0;
    return heights_[static_cast<std::size_t>(iy * nx_ + ix)];
}

double HeightGround::heightAt(double x, double y) const {
    const double u = (x - ox_) / cell_;
    const double v = (y - oy_) / cell_;
    const double fu = std::floor(u), fv = std::floor(v);
    const int ix = static_cast<int>(fu), iy = static_cast<int>(fv);
    const double a = u - fu, b = v - fv;
    return (1.0 - a) * (1.0 - b) * cellAt(ix, iy) + a * (1.0 - b) * cellAt(ix + 1, iy) + (1.0 - a) * b * cellAt(ix, iy + 1) + a * b * cellAt(ix + 1, iy + 1);
}

Vec3 HeightGround::normalAt(double x, double y) const {
    const double u = (x - ox_) / cell_;
    const double v = (y - oy_) / cell_;
    const double fu = std::floor(u), fv = std::floor(v);
    const int ix = static_cast<int>(fu), iy = static_cast<int>(fv);
    const double a = u - fu, b = v - fv;
    const double h00 = cellAt(ix, iy), h10 = cellAt(ix + 1, iy), h01 = cellAt(ix, iy + 1), h11 = cellAt(ix + 1, iy + 1);
    const double dx = ((1.0 - b) * (h10 - h00) + b * (h11 - h01)) / cell_;
    const double dy = ((1.0 - a) * (h01 - h00) + a * (h11 - h10)) / cell_;
    return normalized(Vec3{-dx, -dy, 1.0});
}

GroundContact HeightGround::probe(const Vec3& origin, const Vec3& direction, double reach) const {
    GroundContact g;
    // Une marche le long du rayon jusqu'au premier passage sous le sol, puis une dichotomie.
    auto above = [&](double t) {
        const Vec3 p = origin + direction * t;
        return p.z - heightAt(p.x, p.y);
    };
    double prev = 0.0;
    double fPrev = above(0.0);
    if (fPrev < 0.0) return g;
    const double step = 0.02;
    for (double t = step; t <= reach + 1e-12; t += step) {
        const double f = above(t);
        if (f <= 0.0) {
            double lo = prev, hi = t;
            for (int i = 0; i < 40; ++i) {
                const double mid = 0.5 * (lo + hi);
                (above(mid) > 0.0 ? lo : hi) = mid;
            }
            const double hit = 0.5 * (lo + hi);
            g.hit = true;
            g.distanceM = hit;
            g.point = origin + direction * hit;
            g.normal = normalAt(g.point.x, g.point.y);
            g.surface = surface_;
            return g;
        }
        prev = t;
        fPrev = f;
    }
    return g;
}

// ── L'hôte de test ──

RigidHost::RigidHost(Vehicle& vehicle, const Ground& ground, double hz) : vehicle_(vehicle), ground_(ground), dt_(1.0 / hz) {}

void RigidHost::place(const RigidState& state) {
    state_ = state;
    vehicle_.place(state);
    time_ = 0.0;
}

void RigidHost::step(const VehicleControls& controls) {
    VehicleInput in;
    in.dt = dt_;
    in.body = state_;
    in.controls = controls;
    const Quat& q = state_.orientation;
    const Vec3 down = rotate(q, vehicle_.suspensionAxis());
    for (int i = 0; i < kWheels; ++i) {
        const Vec3 origin = state_.position + rotate(q, vehicle_.attachment(i));
        in.ground[static_cast<std::size_t>(i)] = ground_.probe(origin, down, vehicle_.rayLength());
    }
    // L'ordre d'un jeu : Revforge d'abord, puis le pas physique de l'hôte, qui applique les forces rendues dans ce même pas.
    vehicle_.step(in);
    const VehicleOutput& out = vehicle_.output();
    const double m = vehicle_.sprungMassKg();
    const Vec3 inertia = vehicle_.sprungInertia();
    const Vec3 vBefore = state_.velocity;
    state_.velocity += (out.forceN * (1.0 / m) + in.gravity) * dt_;
    const Vec3 w = unrotate(q, state_.angularVelocity);
    const Vec3 tau = unrotate(q, out.torqueNm);
    const Vec3 iw{inertia.x * w.x, inertia.y * w.y, inertia.z * w.z};
    const Vec3 gyro = cross(w, iw);
    const Vec3 alpha{(tau.x - gyro.x) / inertia.x, (tau.y - gyro.y) / inertia.y, (tau.z - gyro.z) / inertia.z};
    const Vec3 wNext = w + alpha * dt_;
    state_.position += (midpoint_ ? (vBefore + state_.velocity) * 0.5 : state_.velocity) * dt_;
    const Vec3 wTurn = midpoint_ ? (w + wNext) * 0.5 : wNext;
    const Quat spin{0.0, wTurn.x, wTurn.y, wTurn.z};
    const Quat dq = q * spin;
    state_.orientation = normalized(Quat{q.w + 0.5 * dt_ * dq.w, q.x + 0.5 * dt_ * dq.x, q.y + 0.5 * dt_ * dq.y, q.z + 0.5 * dt_ * dq.z});
    state_.angularVelocity = rotate(state_.orientation, wNext);
    time_ += dt_;
}

// ── Les chemins ──

Path Path::straight(double lengthM, double y) {
    Path p;
    for (double x = -20.0; x <= lengthM + 1e-9; x += 1.0) p.points.push_back({x, y, 0.0});
    return p;
}

Path Path::circle(double radiusM, bool left) {
    Path p;
    const int n = static_cast<int>(std::floor(2.0 * kPi * radiusM / 0.25)) + 1;
    const double side = left ? 1.0 : -1.0;
    for (int k = 0; k < n; ++k) {
        const double phi = 2.0 * kPi * k / n;
        p.points.push_back({radiusM * portable::sin(phi), side * radiusM * (1.0 - portable::cos(phi)), 0.0});
    }
    p.closed = true;
    return p;
}

Path Path::slalom(double x0, double pitchM, int cones, double offsetM) {
    Path p;
    for (double x = x0 - 60.0; x < x0 - pitchM; x += 0.5) p.points.push_back({x, 0.0, 0.0});
    // L'entrée : une demi-onde vers le premier plot, contourné par la gauche ; puis une sinusoïde qui passe d'un côté à l'autre.
    for (double x = x0 - pitchM; x < x0; x += 0.25) p.points.push_back({x, offsetM * 0.5 * (1.0 - portable::cos(kPi * (x - x0 + pitchM) / pitchM)), 0.0});
    const double end = x0 + pitchM * (cones - 1);
    for (double x = x0; x <= end + 1e-9; x += 0.25) p.points.push_back({x, offsetM * portable::cos(kPi * (x - x0) / pitchM), 0.0});
    const double last = offsetM * portable::cos(kPi * (cones - 1));
    for (double x = end + 0.25; x <= end + pitchM; x += 0.25) p.points.push_back({x, last * 0.5 * (1.0 + portable::cos(kPi * (x - end) / pitchM)), 0.0});
    for (double x = end + pitchM + 0.5; x <= end + pitchM + 80.0; x += 0.5) p.points.push_back({x, 0.0, 0.0});
    return p;
}

// ── Le pilote ──

VehicleControls PathDriver::drive(const Vehicle& vehicle, const RigidState& state, double dt) {
    VehicleControls c;
    const std::vector<Vec3>& pts = path_->points;
    const std::size_t n = pts.size();
    if (n < 2) return c;
    const ChassisSpec& spec = vehicle.spec();
    const Quat& q = state.orientation;
    const Vec3 forward = rotate(q, {1.0, 0.0, 0.0});
    const double heading = portable::atan2(forward.y, forward.x);
    const Vec3 local = unrotate(q, state.velocity);
    const double v = local.x;
    // Le point de référence : l'essieu arrière, comme le veut le suiveur à point visé.
    const Vec3 rear = state.position + rotate(q, {spec.rear.xM, 0.0, 0.0});
    auto at = [&](std::size_t i) -> const Vec3& { return pts[path_->closed ? i % n : (i < n ? i : n - 1)]; };
    // Le segment le plus proche, cherché vers l'avant depuis le dernier.
    double best = 1e300;
    std::size_t bestIndex = index_;
    double bestT = 0.0;
    const std::size_t span = path_->closed ? n : n - 1;
    for (std::size_t k = 0; k < 200 && (path_->closed || index_ + k < n - 1); ++k) {
        const std::size_t i = index_ + k;
        if (!path_->closed && i >= span) break;
        const Vec3& a = at(i);
        const Vec3& b = at(i + 1);
        const double dx = b.x - a.x, dy = b.y - a.y;
        const double len2 = dx * dx + dy * dy;
        const double t = len2 > 0.0 ? clamp(((rear.x - a.x) * dx + (rear.y - a.y) * dy) / len2, 0.0, 1.0) : 0.0;
        const double px = a.x + t * dx - rear.x, py = a.y + t * dy - rear.y;
        const double d2 = px * px + py * py;
        if (d2 < best) {
            best = d2;
            bestIndex = i;
            bestT = t;
        }
    }
    if (path_->closed && bestIndex >= n) bestIndex -= n;
    const std::size_t advanced = bestIndex >= index_ ? bestIndex - index_ : bestIndex + n - index_;
    for (std::size_t k = 0; k < advanced; ++k) {
        const Vec3& a = at(index_ + k);
        const Vec3& b = at(index_ + k + 1);
        progress_ += std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y));
    }
    index_ = bestIndex;
    {
        const Vec3& a = at(index_);
        const Vec3& b = at(index_ + 1);
        const double dx = b.x - a.x, dy = b.y - a.y;
        const double len = std::sqrt(dx * dx + dy * dy);
        const double px = a.x + bestT * dx, py = a.y + bestT * dy;
        error_ = len > 0.0 ? (dx * (rear.y - py) - dy * (rear.x - px)) / len : 0.0;
    }
    // Le point visé, à max(4 m, v·t) le long du chemin.
    const double ahead = std::fmax(4.0, std::fabs(v) * lookahead_);
    double remaining = ahead;
    Vec3 target = at(index_ + 1);
    {
        const Vec3& a = at(index_);
        const Vec3& b = at(index_ + 1);
        const double seg = std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y));
        remaining -= seg * (1.0 - bestT);
    }
    for (std::size_t k = 1; k < 4000 && remaining > 0.0; ++k) {
        const Vec3& a = at(index_ + k);
        const Vec3& b = at(index_ + k + 1);
        const double seg = std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y));
        if (seg >= remaining) {
            const double t = seg > 0.0 ? remaining / seg : 0.0;
            target = {a.x + t * (b.x - a.x), a.y + t * (b.y - a.y), 0.0};
            remaining = 0.0;
        } else {
            remaining -= seg;
            target = b;
        }
        if (!path_->closed && index_ + k + 1 >= n - 1) break;
    }
    const double tx = target.x - rear.x, ty = target.y - rear.y;
    const double distance = std::sqrt(tx * tx + ty * ty);
    const double alpha = portable::atan2(ty, tx) - heading;
    const double curvature = distance > 0.1 ? 2.0 * portable::sin(alpha) / distance : 0.0;
    integral_ = clamp(integral_ + error_ * dt, -20.0, 20.0);
    double road = portable::atan(spec.wheelbaseM * curvature) - integralGain_ * integral_;
    if (front_) {
        // L'essieu avant : le segment le plus proche, cherché devant celui de l'essieu arrière.
        const Vec3 axle = state.position + rotate(q, {spec.front.xM, 0.0, 0.0});
        double bestFront = 1e300;
        std::size_t k0 = index_;
        double t0 = 0.0;
        for (std::size_t k = 0; k < 200; ++k) {
            const std::size_t i = index_ + k;
            if (!path_->closed && i + 1 >= n) break;
            const Vec3& a = at(i);
            const Vec3& b = at(i + 1);
            const double dx = b.x - a.x, dy = b.y - a.y;
            const double len2 = dx * dx + dy * dy;
            const double t = len2 > 0.0 ? clamp(((axle.x - a.x) * dx + (axle.y - a.y) * dy) / len2, 0.0, 1.0) : 0.0;
            const double px = a.x + t * dx - axle.x, py = a.y + t * dy - axle.y;
            if (px * px + py * py < bestFront) {
                bestFront = px * px + py * py;
                k0 = i;
                t0 = t;
            }
        }
        const Vec3& a = at(k0);
        const Vec3& b = at(k0 + 1);
        const double dx = b.x - a.x, dy = b.y - a.y;
        const double len = std::sqrt(dx * dx + dy * dy);
        const double e = len > 0.0 ? (dx * (axle.y - (a.y + t0 * dy)) - dy * (axle.x - (a.x + t0 * dx))) / len : 0.0;
        double headingError = portable::atan2(dy, dx) - heading;
        while (headingError > portable::kPi) headingError -= 2.0 * portable::kPi;
        while (headingError < -portable::kPi) headingError += 2.0 * portable::kPi;
        // La courbure du chemin sous l'essieu avant (le cercle par trois points, à ±2 points), en anticipation.
        const Vec3& p0 = at(k0 >= 2 ? k0 - 2 : k0);
        const Vec3& p2 = at(k0 + 2);
        const double ax = b.x - p0.x, ay = b.y - p0.y, bx = p2.x - b.x, by = p2.y - b.y;
        const double cross2 = ax * by - ay * bx;
        const double la = std::sqrt(ax * ax + ay * ay), lb = std::sqrt(bx * bx + by * by), lc = std::sqrt((p2.x - p0.x) * (p2.x - p0.x) + (p2.y - p0.y) * (p2.y - p0.y));
        const double pathCurvature = la * lb * lc > 0.0 ? 2.0 * cross2 / (la * lb * lc) : 0.0;
        road = portable::atan(spec.wheelbaseM * pathCurvature) + headingError - portable::atan(frontGain_ * e / (std::fabs(v) + 1.0)) - integralGain_ * integral_;
    }
    c.steeringWheelRad = road * spec.steering.ratio;

    // La vitesse : un correcteur proportionnel et intégral, l'accélérateur au-dessus, le frein en dessous.
    if (!coast_) {
        const double e = speed_ - v;
        speedIntegral_ = clamp(speedIntegral_ + e * dt, -5.0, 5.0);
        const double u = 0.4 * e + 0.15 * speedIntegral_;
        c.throttle = clamp(u, 0.0, 1.0);
        c.brake = e < -1.0 ? clamp(-0.1 * (e + 1.0), 0.0, 1.0) : 0.0;
    }
    return c;
}

}  // namespace revforge
