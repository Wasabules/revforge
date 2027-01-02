// Les essais de parité de la bibliothèque : des scénarios du véhicule et des roues d'un hôte, joués par l'interface C seule (revforge.h),
// tels qu'un jeu les jouerait. Chaque ligne donne l'empreinte du son et celle des états, pas après pas. tools/check_library.mjs rejoue
// les mêmes scénarios dans le WebAssembly, par JavaScript, et compare : le même son et les mêmes états, au bit près.
//
// Tout ce qui est calculé ici (commandes, hôte, caméra) n'emploie que des sommes, des produits, des divisions et `sqrt` : JavaScript
// rend les mêmes bits. L'ordre des opérations est celui de check_library.mjs : changer l'un, c'est changer l'autre.
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>

#include "revforge.h"

namespace {

/** La sortie d'une voiture, sans le pilote d'une moto qui la suit : les empreintes et check_library.mjs n'en lisent pas plus. */
constexpr std::uint32_t kCarOutputBytes = static_cast<std::uint32_t>(offsetof(revforge_vehicle_output, rider));

constexpr int kRate = 48000;

/** FNV-1a sur 32 bits. */
struct Hash {
    std::uint32_t value = 2166136261u;
    void bytes(const void* data, std::size_t size) {
        const auto* p = static_cast<const unsigned char*>(data);
        for (std::size_t i = 0; i < size; ++i) value = (value ^ p[i]) * 16777619u;
    }
    /** Le son, comme les empreintes du natif : 16 bits entrelacés. */
    void sound(const float* left, const float* right, int frames) {
        for (int i = 0; i < frames; ++i) {
            for (const float s : {left[i], right[i]}) {
                const float scaled = s * 32767.0f;
                int v = static_cast<int>(scaled);
                v = v < -32768 ? -32768 : (v > 32767 ? 32767 : v);
                value = (value ^ (static_cast<std::uint32_t>(v) & 0xffffu)) * 16777619u;
            }
        }
    }
};

// Les commandes, des droites par morceaux du temps.
double ramp(double t, double t0, double t1, double v0, double v1) {
    if (t <= t0) return v0;
    if (t >= t1) return v1;
    return v0 + (v1 - v0) * (t - t0) / (t1 - t0);
}

/** Le volant d'un aller-retour : 0, puis +a, −a, 0, en droites. */
double weave(double t, double start, double amplitude) {
    if (t < start) return 0.0;
    if (t < start + 1.0) return ramp(t, start, start + 1.0, 0.0, amplitude);
    if (t < start + 2.0) return ramp(t, start + 1.0, start + 2.0, amplitude, -amplitude);
    return ramp(t, start + 2.0, start + 3.0, -amplitude, 0.0);
}

/** La piste des essais : une bosse lisse sur une carte de hauteurs, un vibreur, du gravier, de l'herbe, des bandes rugueuses. */
revforge_terrain* trialTerrain() {
    const int nx = 40, ny = 80;
    revforge_terrain* t = revforge_terrain_create_heights(nx, ny, 0.1, 58.0, -4.0, REVFORGE_GROUND_ASPHALT, nullptr);
    static double heights[nx * ny];
    for (int iy = 0; iy < ny; ++iy) {
        for (int ix = 0; ix < nx; ++ix) {
            // Une bosse de 9 cm sur 1,2 m, en travers de la voie : h = 0,09·(1 − u²)², u de −1 à 1.
            const double x = 58.0 + 0.1 * ix;
            const double u = (x - 60.0) / 0.6;
            const double w = 1.0 - u * u;
            heights[iy * nx + ix] = u > -1.0 && u < 1.0 ? 0.09 * w * w : 0.0;
        }
    }
    revforge_terrain_set_heights(t, heights, nx * ny);
    revforge_terrain_add_patch(t, 5.0, 15.0, -3.0, -0.2, REVFORGE_GROUND_KERB);
    revforge_terrain_add_patch(t, 22.0, 34.0, -4.0, 4.0, REVFORGE_GROUND_GRAVEL);
    revforge_terrain_add_patch(t, 38.0, 48.0, 0.3, 4.0, REVFORGE_GROUND_GRASS);
    revforge_terrain_add_patch(t, 70.0, 80.0, -4.0, 4.0, REVFORGE_GROUND_RUMBLE_STRIP);
    return t;
}

// Le repère de la caisse : les mêmes formules que vec3.hpp.
struct V {
    double x, y, z;
};
V cross(V a, V b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
V rotate(const double q[4], V v) {
    const V u{q[1], q[2], q[3]};
    const V c = cross(u, v);
    const V t{c.x + v.x * q[0], c.y + v.y * q[0], c.z + v.z * q[0]};
    const V d = cross(u, t);
    return {v.x + d.x * 2.0, v.y + d.y * 2.0, v.z + d.z * 2.0};
}
V unrotate(const double q[4], V v) {
    const double c[4] = {q[0], -q[1], -q[2], -q[3]};
    return rotate(c, v);
}

/** Le véhicule seul, sur la piste des essais : le châssis de référence, son son à part, écouté de l'habitacle ou de derrière. `detail` : son son passe au
 *  lointain, revient au complet, puis passe au réduit, en roulant. */
void alone(const char* name, const char* preset, int32_t body, int32_t tyre, uint32_t aids, int listener, double seconds, double steer = 1.2, double shift = 0.0, bool detail = false) {
    // Une moto rend aussi son pilote, à la fin de la structure ; une voiture garde les octets d'avant.
    const std::size_t bytes = shift != 0.0 ? sizeof(revforge_vehicle_output) : kCarOutputBytes;
    revforge_vehicle* v = revforge_vehicle_create(preset, body, tyre, nullptr);
    revforge_terrain* terrain = trialTerrain();
    revforge_sound* sound = revforge_sound_create(nullptr, kRate, nullptr);
    revforge_sound_set_listener(sound, listener);
    revforge_vehicle_set_aids(v, aids);
    revforge_vehicle_mount mount{};
    mount.size = sizeof mount;
    revforge_vehicle_get_mount(v, &mount);
    revforge_body_state start{};
    start.position[0] = -20.0;
    start.position[2] = mount.ride_height_m;
    start.orientation[0] = 1.0;
    revforge_vehicle_place(v, &start);

    const int hz = 120;
    const int frames = kRate / hz;
    static float left[kRate], right[kRate];
    Hash heard, states;
    revforge_vehicle_output out{};
    revforge_car_state car{};
    const long steps = static_cast<long>(seconds * hz);
    for (long i = 0; i < steps; ++i) {
        const double t = static_cast<double>(i) / hz;
        revforge_vehicle_controls c{};
        c.throttle = t < 7.0 ? ramp(t, 0.5, 1.0, 0.0, 1.0) : 0.0;
        c.brake = t >= 7.5 ? 0.9 : 0.0;
        c.steering_wheel_rad = weave(t, 3.0, steer);
        if (shift != 0.0) revforge_vehicle_set_rider_shift(v, t < 2.5 ? shift : 0.0);
        revforge_vehicle_step_alone(v, 1.0 / hz, &c, terrain);
        revforge_sound_push_vehicle(sound, v);
        if (detail && i == 120) revforge_sound_set_detail(sound, REVFORGE_DETAIL_DISTANT);
        if (detail && i == 360) revforge_sound_set_detail(sound, REVFORGE_DETAIL_FULL);
        if (detail && i == 540) revforge_sound_set_detail(sound, REVFORGE_DETAIL_REDUCED);
        revforge_sound_render(sound, left, right, frames);
        heard.sound(left, right, frames);
        out.size = static_cast<uint32_t>(bytes);
        revforge_vehicle_get_output(v, &out);
        car.size = sizeof car;
        revforge_vehicle_get_car_state(v, &car);
        states.bytes(&out, bytes);
        states.bytes(&car, 116);
    }
    std::printf("%s %08x %08x x=%.3f v=%.3f rpm=%.0f gear=%d\n", name, heard.value, states.value, out.body.position[0], out.body.velocity[0], car.rpm, car.gear);
    revforge_sound_destroy(sound);
    revforge_terrain_destroy(terrain);
    revforge_vehicle_destroy(v);
}

/**
 * Le véhicule sous un hôte : un solide intégré par Euler semi-implicite à `hz`, comme un moteur de jeu, ses rayons lancés sur le sol des
 * essais, la force et le couple rendus appliqués avec sa gravité. Une caméra au bord de la piste écoute le passage, Doppler compris.
 */
void hosted(const char* name, const char* preset, int hz, double seconds, bool dated = false) {
    revforge_vehicle* v = revforge_vehicle_create(preset, REVFORGE_BODY_CAR, REVFORGE_TYRE_BODY, nullptr);
    revforge_terrain* terrain = trialTerrain();
    revforge_sound* sound = revforge_sound_create(nullptr, kRate, nullptr);
    revforge_vehicle_mount mount{};
    mount.size = sizeof mount;
    revforge_vehicle_get_mount(v, &mount);
    revforge_body_state body{};
    body.position[0] = -20.0;
    body.position[2] = mount.ride_height_m;
    body.orientation[0] = 1.0;
    revforge_vehicle_place(v, &body);

    const int frames = kRate / hz;
    static float left[kRate], right[kRate];
    Hash heard, states;
    revforge_vehicle_input in{};
    revforge_vehicle_output out{};
    revforge_car_state car{};
    const long steps = static_cast<long>(seconds * hz);
    const double dt = 1.0 / hz;
    for (long i = 0; i < steps; ++i) {
        const double t = static_cast<double>(i) / hz;
        in.size = sizeof in;
        in.dt = dt;
        in.body = body;
        in.controls.throttle = t < 6.0 ? ramp(t, 0.3, 0.8, 0.0, 1.0) : 0.0;
        in.controls.brake = t >= 6.5 ? 0.7 : 0.0;
        in.controls.steering_wheel_rad = weave(t, 2.5, 0.9);
        // Les rayons : depuis chaque attache, le long de l'axe de suspension.
        const V axis = rotate(body.orientation, {mount.suspension_axis[0], mount.suspension_axis[1], mount.suspension_axis[2]});
        for (int w = 0; w < REVFORGE_WHEELS; ++w) {
            const V a = rotate(body.orientation, {mount.attachment[w][0], mount.attachment[w][1], mount.attachment[w][2]});
            const double origin[3] = {body.position[0] + a.x, body.position[1] + a.y, body.position[2] + a.z};
            const double direction[3] = {axis.x, axis.y, axis.z};
            revforge_terrain_probe(terrain, origin, direction, mount.ray_length_m, &in.ground[w]);
        }
        revforge_vehicle_step(v, &in);
        out.size = kCarOutputBytes;
        revforge_vehicle_get_output(v, &out);
        // Le pas de l'hôte : les vitesses d'abord, puis la position et l'orientation (Euler semi-implicite).
        const double m = mount.sprung_mass_kg;
        for (int k = 0; k < 3; ++k) body.velocity[k] += (out.force[k] / m + (k == 2 ? -9.81 : 0.0)) * dt;
        const V tb = unrotate(body.orientation, {out.torque[0], out.torque[1], out.torque[2]});
        V wb = unrotate(body.orientation, {body.angular_velocity[0], body.angular_velocity[1], body.angular_velocity[2]});
        const V iw{mount.inertia[0] * wb.x, mount.inertia[1] * wb.y, mount.inertia[2] * wb.z};
        const V gyro = cross(wb, iw);
        wb = {wb.x + dt * (tb.x - gyro.x) / mount.inertia[0], wb.y + dt * (tb.y - gyro.y) / mount.inertia[1], wb.z + dt * (tb.z - gyro.z) / mount.inertia[2]};
        const V w = rotate(body.orientation, wb);
        body.angular_velocity[0] = w.x;
        body.angular_velocity[1] = w.y;
        body.angular_velocity[2] = w.z;
        for (int k = 0; k < 3; ++k) body.position[k] += body.velocity[k] * dt;
        double* q = body.orientation;
        const double h = 0.5 * dt;
        const double dq[4] = {h * (-w.x * q[1] - w.y * q[2] - w.z * q[3]), h * (w.x * q[0] + w.y * q[3] - w.z * q[2]), h * (-w.x * q[3] + w.y * q[0] + w.z * q[1]),
                              h * (w.x * q[2] - w.y * q[1] + w.z * q[0])};
        for (int k = 0; k < 4; ++k) q[k] += dq[k];
        const double norm = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
        for (int k = 0; k < 4; ++k) q[k] /= norm;

        // La caméra du bord de la piste, en (60, −9, 1,5), dans le repère du son de la voiture.
        const V rel = unrotate(body.orientation, {60.0 - body.position[0], -9.0 - body.position[1], 1.5 - body.position[2]});
        const V look = unrotate(body.orientation, {0.0, 1.0, 0.0});
        revforge_listener_pose pose{};
        pose.size = sizeof pose;
        pose.position[0] = static_cast<float>(rel.x + mount.acoustic_offset[0]);
        pose.position[1] = static_cast<float>(rel.y + mount.acoustic_offset[1]);
        pose.position[2] = static_cast<float>(rel.z + mount.acoustic_offset[2]);
        pose.forward[0] = static_cast<float>(look.x);
        pose.forward[1] = static_cast<float>(look.y);
        pose.forward[2] = static_cast<float>(look.z);
        pose.up[2] = 1.0f;
        pose.seconds = i == 0 ? 0.0f : static_cast<float>(dt);
        if (dated) pose.time = 1.0 + t;
        revforge_sound_set_listener_pose(sound, &pose);
        revforge_sound_push_vehicle(sound, v);
        revforge_sound_render(sound, left, right, frames);
        heard.sound(left, right, frames);
        car.size = sizeof car;
        revforge_vehicle_get_car_state(v, &car);
        states.bytes(&out, kCarOutputBytes);
        states.bytes(&body, sizeof body);
        states.bytes(&car, 116);
    }
    std::printf("%s %08x %08x x=%.3f y=%.3f v=%.3f rpm=%.0f gear=%d\n", name, heard.value, states.value, body.position[0], body.position[1], body.velocity[0], car.rpm, car.gear);
    revforge_sound_destroy(sound);
    revforge_terrain_destroy(terrain);
    revforge_vehicle_destroy(v);
}

/**
 * Les roues d'un hôte (étape 2) : une caisse à une dimension à `hz`, la charge répartie avec le report de charge, et les pneus de Revforge
 * (`tyre`) ou ceux de l'hôte, une loi rationnelle du glissement (`torque`). La voiture a son son, qui suit ses pas.
 */
void wheels(const char* name, const char* preset, int link, double massKg, double frontShare, int hz, double seconds) {
    revforge_car* car = revforge_car_create(preset, kRate, nullptr);
    revforge_car_set_wheels(car, link);
    revforge_car_crank(car);
    revforge_car_release_key(car);
    const int frames = kRate / hz;
    static float left[kRate], right[kRate];
    Hash heard, states;
    revforge_wheels_step step{};
    revforge_wheel_torques out{};
    revforge_car_state s{};
    double speed = 0.0, accel = 0.0;
    const double dt = 1.0 / hz, g = 9.81, radius = 0.31, mu = 1.0;
    const long steps = static_cast<long>(seconds * hz);
    for (long i = 0; i < steps; ++i) {
        const double t = static_cast<double>(i) / hz;
        step.size = sizeof step;
        step.dt = dt;
        step.body_mass_kg = massKg;
        step.body_speed_ms = speed;
        step.throttle = static_cast<float>(t < 7.0 ? ramp(t, 1.0, 1.5, 0.0, 1.0) : 0.0);
        step.brake = static_cast<float>(t >= 7.5 ? 1.0 : 0.0);
        const double transfer = massKg * 0.55 / 2.6 * accel;
        for (int w = 0; w < REVFORGE_WHEELS; ++w) {
            revforge_host_wheel& h = step.wheels[w];
            const double load = w < 2 ? 0.5 * (massKg * g * frontShare - transfer) : 0.5 * (massKg * g * (1.0 - frontShare) + transfer);
            h.load_n = load;
            h.contact_ms = speed;
            h.surface_grip = 1.0;
            if (link == REVFORGE_WHEEL_LINK_TORQUE) {
                // Le pneu de l'hôte : F = μ·N·s/(|s| + 0,08), s = (ω·r − v)/max(|v|, 1), à la vitesse de roue rendue au pas précédent.
                const double omega = i == 0 ? speed / radius : out.wheels[w].omega;
                const double ref = speed > 1.0 ? speed : (speed < -1.0 ? -speed : 1.0);
                const double slip = (omega * radius - speed) / ref;
                const double a = slip < 0.0 ? -slip : slip;
                const double force = mu * load * slip / (a + 0.08);
                h.reaction_nm = force * radius;
                h.reaction_nm_per_rad = mu * load * 0.08 / ((a + 0.08) * (a + 0.08)) * radius * radius / ref;
                h.reaction_max_nm = mu * load * radius;
            }
        }
        revforge_car_step_wheels(car, &step);
        out.size = sizeof out;
        revforge_car_wheel_torques(car, &out);
        // La caisse de l'hôte : la force rendue, et une traînée simple.
        const double drag = 0.4 * speed * (speed < 0.0 ? -speed : speed);
        accel = (out.body_force_n - drag) / massKg;
        speed += accel * dt;
        revforge_car_render(car, left, right, frames);
        heard.sound(left, right, frames);
        s.size = sizeof s;
        revforge_car_get_state(car, &s);
        states.bytes(&out, sizeof out);
        states.bytes(&s, 116);  // sans les 4 octets d'alignement de la fin
    }
    std::printf("%s %08x %08x v=%.3f rpm=%.0f gear=%d\n", name, heard.value, states.value, speed, s.rpm, s.gear);
    revforge_car_destroy(car);
}

}  // namespace

/** Sans argument, tous les essais ; sinon, celui qui porte ce nom (ctest en tient un par ligne). */
int main(int argc, char** argv) {
    const char* only = argc > 1 ? argv[1] : nullptr;
    const auto wanted = [only](const char* name) { return only == nullptr || std::strcmp(only, name) == 0; };
    if (wanted("alone_city_cabin")) alone("alone_city_cabin", "city_14", REVFORGE_BODY_CAR, REVFORGE_TYRE_BODY, REVFORGE_AIDS_ALL, REVFORGE_LISTENER_CABIN, 10.0);
    if (wanted("alone_supercar_noaids")) alone("alone_supercar_noaids", "v8_cross_plane", REVFORGE_BODY_SUPERCAR, REVFORGE_TYRE_SPORT, 0u, REVFORGE_LISTENER_OUTSIDE, 9.0);
    // Une moto, son pilote en arrière au départ (elle cabre), puis couchée d'un bord et de l'autre sur les revêtements de la piste.
    if (wanted("alone_bike_wheelie")) alone("alone_bike_wheelie", "bike_four", REVFORGE_BODY_CAR, REVFORGE_TYRE_BODY, REVFORGE_AIDS_ALL, REVFORGE_LISTENER_OUTSIDE, 9.0, 0.5, 1.0);
    if (wanted("alone_hatch_detail")) alone("alone_hatch_detail", "hot_hatch_turbo", REVFORGE_BODY_CAR, REVFORGE_TYRE_BODY, REVFORGE_AIDS_ALL, REVFORGE_LISTENER_OUTSIDE, 6.5, 1.2, 0.0, true);
    if (wanted("host60_hot_hatch")) hosted("host60_hot_hatch", "hot_hatch_turbo", 60, 9.0);
    if (wanted("host60_dated")) hosted("host60_dated", "hot_hatch_turbo", 60, 5.0, true);
    if (wanted("wheels_tyre_city")) wheels("wheels_tyre_city", "city_14", REVFORGE_WHEEL_LINK_TYRE, 1100.0, 0.61, 60, 10.0);
    if (wanted("wheels_torque_hot_hatch")) wheels("wheels_torque_hot_hatch", "hot_hatch_turbo", REVFORGE_WHEEL_LINK_TORQUE, 1400.0, 0.6, 120, 10.0);
    return 0;
}
