#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <vector>

#include "kotlin_math.hpp"
#include "revforge/engine_config.hpp"

namespace revforge {

// Le calage des lumières d'un birotor, en degrés d'arbre depuis le point mort haut d'explosion, sur le cycle de 1080° d'une chambre. Il tient dans le cycle
// de 720° d'une explosion du son une fois l'origine reculée de 180° : voir « Le moteur rotatif » dans docs/modele.md.
constexpr float kRotaryOrigin = 180.0f;
constexpr float kPortEvo = (195.0f - kRotaryOrigin) / 720.0f;
constexpr float kPortEvc = (588.0f - kRotaryOrigin) / 720.0f;
constexpr float kPortIvo = (572.0f - kRotaryOrigin) / 720.0f;
constexpr float kPortIvc = (850.0f - kRotaryOrigin) / 720.0f;

/**
 * Le gaz d'échappement, du cylindre à l'entrée de la ligne, à chaque échantillon. Voir « La bouffée » dans docs/modele.md. Les pressions sont en
 * bars absolus, les débits en m³/s ramenés à la pression de l'entrée de la ligne.
 *
 * Une chambre se vide par un orifice et un tube en série : une décharge au col sonique, puis ce que le piston pousse, ou un retour quand sa pression
 * passe sous celle du tube. L'orifice est une pièce du moteur : des soupapes que lève une came, la lumière qu'un rotor découvre de son sommet, ou celle
 * que découvre le piston d'un deux-temps, dont les transferts remplissent le cylindre pendant ce temps. Seules changent la section, sa loi d'ouverture,
 * et la course qui vide la chambre. L'onde descend le tube du collecteur, son front s'y raidit, et elle rencontre les autres à la jonction : l'entrée
 * de la ligne, ou le petit volume d'un collecteur de turbo, qui se vide par la turbine. Ce que la jonction renvoie remonte à l'orifice, d'où les
 * résonances propres à chaque collecteur. Tout est résolu de façon implicite : rien n'oscille, même soupape grande ouverte.
 */
class ExhaustGas {
public:
    explicit ExhaustGas(float sampleRate);

    /** Les pièces de ce moteur. Les ondes en cours continuent, sauf après `clear`. */
    void setProfile(const EngineProfile& p);
    /**
     * Le calage de sa came (part du cycle, à 1 mm de levée), et la section qu'elle découvre dans les 60 premiers degrés, face à celle d'origine. Des
     * lumières ont le leur, que donne `setProfile`.
     */
    void setTiming(float evo, float evc, float opening = 1.0f);
    /** Ce que les transferts d'un deux-temps font entrer à chaque tour, en part de la cylindrée. */
    void setDelivery(float share) { delivery_ = share; }
    /** Ce que la turbine et sa wastegate laissent passer, en part de ce qu'il faut au régime nominal : fermée, la turbine seule étrangle les bouffées. */
    void setPassage(float share) { throat_ = turbine_ * km::max(share, 0.1f); }
    /** Moteur neuf : tubes vides, à la pression de l'air. */
    void clear();

    /** Les instants du cycle où la soupape quitte son siège, et où elle y revient ; où la lumière se découvre, et se recouvre. */
    float opens() const { return opens_; }
    float closes() const { return closes_; }

    /** La soupape de ce cylindre se lève sur cette pression, et sur un gaz dont le son va `warmth` fois celui de la pleine charge (√(T/1 440 K)). */
    void open(int c, float pressureBar, float warmth = 1.0f) {
        cylinder_[static_cast<std::size_t>(c)] = pressureBar;
        warmth_[static_cast<std::size_t>(c)] = warmth;
        moving_[static_cast<std::size_t>(c)] = 0.0f;
    }

    /**
     * Un échantillon d'une chambre : son orifice, puis son tube. L'onde qui atteint la jonction rejoint celles de sa rangée. Deux chambres d'un même rotor,
     * ou deux tours d'un même cylindre de deux-temps, partagent un tube : il avance une fois, après la dernière.
     */
    void step(int c, int bank, bool open, float theta, float phaseStep) {
        const std::size_t chamber = static_cast<std::size_t>(c), at = static_cast<std::size_t>(c < tubes_ ? c : c - tubes_), meets = static_cast<std::size_t>(meets_[at]);
        Tube& t = tube_[at];
        float* ahead = ahead_.data() + at * static_cast<std::size_t>(size_);
        const float* back = back_.data() + at * static_cast<std::size_t>(size_);
        const float mean = mean_[meets];
        // Le tube prend la chaleur du gaz qu'on y pousse, que ses parois tempèrent : froid, il oppose plus au débit, et l'onde y va moins vite.
        if (open) {
            const float warmth = warmth_[chamber];
            t.warmth += (km::sqrt(kWallHeat + (1.0f - kWallHeat) * warmth * warmth) - t.warmth) * warming_;
        }
        const float delay = km::min(t.delay / t.warmth, longest_);
        const float echo = read(back, delay);
        t.echo += (echo - t.echo) * merging_;
        const float returned = turbo_ ? kRunnerKeep * echo : kMergeKeep * echo + (kRunnerKeep - kMergeKeep) * t.echo;
        // Soupape fermée, un fond de tube, qui renvoie tout ; une soupape à peine décollée aussi : rien ne saute de l'une à l'autre. Une chambre qui se
        // referme voit la bouffée de celle qui s'ouvre sur la même lumière.
        if (open) {
            const float other = t.pushed - wave_[chamber];
            wave_[chamber] = blowdown(chamber, theta, phaseStep, mean, returned + 0.5f * other, t.warmth);
            t.pushing += wave_[chamber];
            hiss_[static_cast<std::size_t>(bank)] += jet_;
        } else {
            wave_[chamber] = 0.0f;
        }
        if (c < chambers_ - tubes_) return;
        t.pushed = t.pushing;
        t.pushing = 0.0f;
        const float sent = returned + t.pushed;
        ahead[at_] = km::abs(sent) < kTiny ? 0.0f : sent;
        // Là où la pression est forte, l'onde va plus vite, et rattrape ce qui la précède : un front, jamais un repli.
        const float speed = km::coerceIn(1.0f + kSteepening * t.arriving / mean, 0.5f, 3.0f);
        t.lag = km::max(km::min(delay / speed, t.lag + 1.0f), 1.0f);
        t.arriving = read(ahead, t.lag);
        t.damped += (t.arriving - t.damped) * damping_;
        if (km::abs(t.damped) < kTiny) t.damped = 0.0f;
        incident_[meets] += t.damped * t.warmth;
        welcome_[meets] += t.warmth;
    }

    /** Fin de l'échantillon : la pression des jonctions, ce qui en repart vers les soupapes, et ce qui entre dans chaque ligne. */
    void join() {
        flow_ = {};
        for (int i = 0; i < junctions_; ++i) {
            const std::size_t at = static_cast<std::size_t>(i);
            float out = 0.0f;
            junction_[at] = turbo_ ? intoTurbine(at, out) : intoPipe(at, out);
            // Un seul turbo devant deux lignes : son tube se partage après la turbine.
            if (shared_) {
                flow_[0] += 0.5f * out;
                flow_[1] += 0.5f * out;
            } else {
                flow_[static_cast<std::size_t>(line_[at])] += out;
            }
            incident_[at] = 0.0f;
            welcome_[at] = 0.0f;
        }
        filling_ = filled_;
        filled_ = {};
        for (int i = 0; i < tubes_; ++i) {
            const std::size_t at = static_cast<std::size_t>(i);
            back_[at * static_cast<std::size_t>(size_) + at_] = apart_ ? 0.0f : junction_[static_cast<std::size_t>(meets_[at])] - tube_[at].damped;
        }
        at_ = (at_ + 1) & (static_cast<std::size_t>(size_) - 1);
    }
    /** Ce qui entre dans la ligne d'une rangée (m³/s) : la source qu'attend la réponse d'`ExhaustLine`. */
    float flow(int bank) const { return flow_[static_cast<std::size_t>(bank)]; }
    /** La puissance du bruit des jets aux orifices d'une rangée, depuis la dernière lecture (m³/s·bar, voir `seatJet`). */
    float takeHiss(int bank) {
        float& hiss = hiss_[static_cast<std::size_t>(bank)];
        const float now = hiss;
        hiss = 0.0f;
        return now;
    }

    /** La pression dans la ligne (bar) pour ce débit : c'est elle qui raidit encore les fronts jusqu'au premier silencieux. */
    float linePressure(float flow) const { return flow * lineBar_; }
    /** La pression d'un cylindre, à sa soupape, et devant la turbine (bar) : pour les tests. */
    float cylinderBar(int c) const { return cylinder_[static_cast<std::size_t>(c)]; }
    float portBar(int c) const { return port_[static_cast<std::size_t>(c)]; }
    float turbineBar(int entry) const { return plenum_[static_cast<std::size_t>(entry)]; }
    /** L'entrée de ligne ou de turbine où débouche le tube de ce cylindre, et combien il y en a. */
    int meetsAt(int c) const { return meets_[static_cast<std::size_t>(c)]; }
    int junctions() const { return junctions_; }

    /** (γ + 1)/2γ : l'avance d'un front, par unité de pression relative et de longueur parcourue. */
    static constexpr float kSteepening = 0.87f;
    /** L'entrée de la ligne : l'air libre, et ce que la ligne lui oppose. */
    static constexpr float kLineBar = 1.05f;

private:
    struct Tube {
        float delay = 40.0f;     // échantillons d'un bout à l'autre, à la vitesse du son
        float lag = 40.0f;       // ceux que met l'onde qui arrive
        float arriving = 0.0f;
        float damped = 0.0f;
        float echo = 0.0f;       // les graves de ce qui remonte de la jonction
        float warmth = 1.0f;     // vitesse du son dans son gaz, face à celle de la pleine charge
        float pushed = 0.0f;     // ce que ses chambres y ont poussé à l'échantillon d'avant, et ce qu'elles y poussent
        float pushing = 0.0f;
    };

    // Assez de pas pour que rien ne s'entende d'une table reliée par des droites : à 256, au ralenti, ses cassures sifflaient à 3,9 kHz.
    static constexpr int kSteps = 1024;
    // Deux turbines, à deux entrées chacune.
    static constexpr std::size_t kJunctions = 4;
    static constexpr float kGamma = 1.35f;
    // Un aller et retour dans un tube coûte 15 % à l'onde : le frottement d'un gaz turbulent et les coudes. Au confluent d'un atmosphérique, les tubes
    // n'ont pas tous la même longueur et le collecteur s'évase : les graves de l'écho reviennent entiers, le reste en morceaux étalés, dont un cinquième
    // ensemble.
    static constexpr float kRunnerKeep = 0.85f;
    static constexpr float kMergeKeep = 0.2f;
    // Le débit au col sonique, par unité d'aire : 0,676·√(RT), pour un gaz à 1 300 K qui sort, à 900 K qui revient.
    static constexpr float kThroatMs = 413.0f;
    static constexpr float kBackThroatMs = 343.0f;
    // Une onde forte : la vitesse du gaz croît moins vite que la pression ((γ + 1)/4γ), et il part plus dense. Une bouffée porte donc plus de gaz que
    // l'acoustique ne le dit, une aspiration moins.
    static constexpr float kStrongWave = 0.435f;
    // Pied levé, l'air sort froid des cylindres, dans des tubes que la pleine charge a laissés vers 900 K et qui mettent une minute à refroidir : à 6 g/s par
    // tube, il y prend presque tout l'écart et en ressort vers 800 K, soit 45 % de la chaleur de la pleine charge. Laissé vers 540 K, un gaz plus dense portait
    // des ondes assez fortes pour se raidir en chocs dans le collecteur : une retombée était de 4 à 5 dB trop aiguë à haut régime, face à quinze vraies.
    static constexpr float kWallHeat = 0.45f;
    // La détente dans la turbine refroidit le gaz, à 70 % de rendement : T₂/T₁ = 1 − 0,7·(1 − r^−0,26), soit 5 % à un rapport de pressions de 1,3, 12 % à 2,
    // 17 % à 3. La fraction ci-dessous la suit à 0,2 % près jusqu'à 4.
    static constexpr float kExpansionCooling = 0.182f;
    static constexpr float kExpansionBend = 0.546f;
    // La réponse de la ligne compte une source d'impédance 2 ρc/S en parallèle : la source qui y fait entrer ce débit est 1 + 1/2 fois plus forte.
    static constexpr float kSourceShare = 1.5f;
    // Un jet sous-détendu ne gagne plus de vitesse au-delà : M² = 2.
    static constexpr float kJetTop = 2.0f;
    static constexpr float kTiny = 1e-12f;
    // Sous un dixième de millimètre carré, un orifice est fermé.
    static constexpr float kLeastArea = 1e-7f;

    void openValves(const EngineProfile& p, float bore);
    void openRotorPort(float displaced);
    void openCylinderPort(const EngineProfile& p, float displaced);
    void openBetween(float from, float to);

    float read(const float* line, float lag) const {
        const float exact = static_cast<float>(at_) - lag + static_cast<float>(size_);
        const int whole = static_cast<int>(exact);
        const float part = exact - static_cast<float>(whole);
        const int mask = size_ - 1;
        const float older = line[whole & mask];
        return older + (line[(whole + 1) & mask] - older) * part;
    }

    /** Une table, à une position entre 0 et `kSteps`. */
    static float between(const std::array<float, kSteps + 1>& table, float position) {
        const int i = std::clamp(static_cast<int>(position), 0, kSteps - 1);
        const std::size_t at = static_cast<std::size_t>(i);
        return table[at] + (table[at + 1] - table[at]) * (position - static_cast<float>(i));
    }

    /**
     * Le vidage : orifice et tube en série, résolus ensemble. L'orifice suit Saint-Venant, Ψ ≈ 2√(r(1 − r)) sous le col sonique ; le tube oppose
     * P = P̄ + 2p⁻ + z·q. Quand les pressions s'équilibrent, le débit suit (p − P)/z, sans jamais vibrer ; et la masse du gaz pris dans l'orifice le
     * retourne sans à-coup quand elles se croisent. Rend l'onde qui part dans le tube : celle
     * dont le débit, à la pression du tube, emporte autant de gaz.
     */
    float blowdown(std::size_t c, float theta, float phaseStep, float mean, float returned, float warmth) {
        const float opening = (theta - opens_) * liftScale_;
        const float area = between(area_, opening) * lift_;
        // La course qui vide la chambre : celle du piston, à chaque demi-cycle ; celle d'une face de rotor, en 540° d'arbre.
        float stroke = (theta + strokeFrom_) * strokes_;
        if (stroke >= 1.0f) stroke -= 1.0f;
        const float crank = stroke * static_cast<float>(kSteps);
        const float volume = between(volume_, crank);
        const float swept = between(sweep_, crank) * phaseStep;
        // Un deux-temps : l'air que poussent les transferts prend la place d'autant de gaz brûlé.
        const float fed = scavenged_ ? between(feed_, opening) * phaseStep * delivery_ : 0.0f;

        float& p = cylinder_[c];
        float& port = port_[c];
        const float weak = impedance_ * mean / warmth;
        const float still = km::max(mean + 2.0f * returned, 0.15f);
        const float z = weak / km::coerceIn(1.0f - kStrongWave * (port - still) / mean, 0.4f, 1.6f);
        // La masse du gaz pris dans l'orifice s'ajoute au tube, et ce qu'il avait d'élan à la pression.
        const float heavy = mouth_ * port / km::max(area, kLeastArea), stiff = z + heavy, push = p - still + heavy * moving_[c];
        float q = 0.0f;
        if (push > 0.0f) {
            const float a = area * kThroatMs * warmth_[c];
            q = 2.0f * a * (km::sqrt(a * a * stiff * stiff + port * push) - a * stiff) / port;
            if (still + z * q < 0.5f * p) q = (km::sqrt(still * still + 4.0f * z * a * p) - still) / (2.0f * z);
        } else {
            const float a = area * kBackThroatMs * warmth;
            const float square = port * port, linear = 4.0f * a * a * p * stiff, constant = -4.0f * a * a * p * push;
            q = -(km::sqrt(linear * linear + 4.0f * square * constant) - linear) / (2.0f * square);
        }
        moving_[c] = q;
        port = km::max(still + z * q, 0.2f);
        jet_ = q > 0.0f ? seatJet(q * port, p, port, warmth_[c]) : seatJet(-q * port, port, p, warmth);
        p = km::max(p - kGamma / volume * (q * port / sr_ + p * swept - fed), 0.05f);
        return weak * q * port / mean;
    }

    /**
     * Le bruit du jet au siège, dans un sens ou dans l'autre (`mass` : le débit fois la pression où il est compté) : ½·débit·vitesse², à un rendement en M³, celui d'un jet qui frappe des parois (un dipôle),
     * qui plafonne au col sonique. M² du jet détendu : 5,7·(r^0,26 − 1), à 5 % près jusqu'à un rapport de pressions de 4. Il ne dure que la décharge.
     */
    static float seatJet(float mass, float from, float into, float warmth) {
        const float drop = km::max(from - into, 0.0f);
        const float mach2 = km::min(1.48f * drop / (0.7f * into + 0.3f * from), kJetTop);
        const float subsonic = km::min(mach2, 1.0f);
        return mass * warmth * warmth * mach2 * subsonic * km::sqrt(subsonic);
    }

    /** Des tubes qui se rejoignent à l'entrée d'une ligne, qui n'en renvoie rien ici : sa réponse compte déjà ses échos. */
    float intoPipe(std::size_t side, float& flow) {
        // Une chambre de détente par cylindre : chaque tube entre dans la sienne, sans rencontrer les autres.
        if (apart_) {
            flow = kSourceShare * incident_[side] / (impedance_ * kLineBar);
            return 0.0f;
        }
        const float pressure = 2.0f * incident_[side] * runnerShare_ / (welcome_[side] * runnerShare_ + 1.0f);
        flow = kSourceShare * pressure / (impedance_ * kLineBar * runnerShare_);
        return pressure;
    }

    /**
     * Une entrée de turbine : un volume que ses tubes remplissent et que la turbine vide, dans un sens ou dans l'autre. Ce qui en sort entre dans la ligne
     * comme le débit d'un atmosphérique, refroidi par sa détente : c'est lui qui porte les fronts des bouffées jusqu'à la sortie.
     */
    float intoTurbine(std::size_t side, float& flow) {
        float& plenum = plenum_[side];
        float& mean = mean_[side];
        const float k = plenumRate_, y = k / impedance_, n = welcome_[side], warmth = n / count_[side];
        const float a = 1.0f + y * n, asked = plenum + y * (2.0f * incident_[side] + n * mean);
        // Le tube qu'elle remplit s'oppose à elle comme aux tubes d'un atmosphérique : à faible charge, il lui résiste autant qu'elle. Les autres turbines
        // de cette ligne y sont comptées à l'échantillon d'avant.
        const std::size_t line = static_cast<std::size_t>(line_[side]);
        const float behind = km::max(kLineBar + load_ * (filling_[line] - through_[side]), 0.5f), free = asked / a;
        // Le débit suit 2√(P(p − P)) sous le col sonique, P la pression derrière, p au-delà : une équation du second degré en √(p − P), puis une du premier.
        const float heavy = volute_ / throat_, held = heavy * rushing_[side], push = free - behind + held;
        const float g = throat_ * warmth * 2.0f * km::sqrt(behind), against = 0.5f * g * (k / a + load_ + heavy), root = km::sqrt(against * against + km::abs(push)) - against;
        float passed = push < 0.0f ? -g * root : g * root;
        float next = free - k / a * passed;
        if (next + held - heavy * passed > 2.0f * (behind + load_ * passed)) {
            const float throat = throat_ * warmth;
            passed = throat * (free + held) / (1.0f + throat * (k / a + heavy));
            next = free - k / a * passed;
        }
        next = km::max(next, 0.3f);
        // L'élan est celui du gaz devant la roue, avant qu'il ne s'y refroidisse : relu après, il freinait sans fin un débit constant.
        rushing_[side] = passed;
        const float over = km::max(next / kLineBar - 1.0f, 0.0f);
        passed *= 1.0f - kExpansionCooling * over / (1.0f + kExpansionBend * over);
        flow = kSourceShare * passed / kLineBar;
        filled_[line] += passed;
        through_[side] = passed;
        plenum = next;
        const float junction = next - mean;
        // La pression moyenne que voient les tubes suit celle du collecteur ; les ondes gardent l'écart.
        mean += junction * settling_;
        return junction;
    }

    float sr_;
    int size_ = 256;                 // par tube et par sens, puissance de deux
    std::vector<float> ahead_, back_;
    std::size_t at_ = 0;

    int chambers_ = 0, tubes_ = 0;   // une ou deux chambres par tube
    int junctions_ = 1;                        // là où des tubes se rejoignent : l'entrée d'une ligne, ou une entrée de turbine
    std::array<int, kMaxCylinders> meets_{};   // celle de chaque tube
    std::array<int, kJunctions> line_{};       // et la ligne où elle débouche
    bool shared_ = false;                      // une seule turbine pour deux lignes
    std::array<Tube, kMaxCylinders> tube_{};
    std::array<float, kMaxCylinders> cylinder_{}, port_{}, warmth_{}, wave_{}, moving_{};   // `moving_` : le débit de l'orifice à l'échantillon d'avant
    float mouth_ = 0.0f;                       // la masse du gaz dans l'orifice, par échantillon (bar·s·m⁻³·m²)
    std::array<float, kJunctions> count_{4.0f, 4.0f, 4.0f, 4.0f};
    float jet_ = 0.0f;               // le bruit du dernier jet calculé, et leur somme par rangée
    std::array<float, 2> hiss_{};
    std::array<float, 2> flow_{};
    std::array<float, kJunctions> incident_{}, welcome_{}, junction_{}, plenum_{}, mean_{};

    std::array<float, kSteps + 1> area_{}, volume_{}, sweep_{}, feed_{};
    float opens_ = 0.0f, closes_ = 1.0f, liftScale_ = 1.0f, lift_ = 1.0f;
    float strokeFrom_ = 0.0f, strokes_ = 2.0f;   // où commence la course dans le cycle, et combien il en compte
    float delivery_ = 0.0f;
    bool scavenged_ = false;
    bool apart_ = false;
    float impedance_ = 1.0f;         // ρc/S d'un tube, en bar·s/m³ par bar de pression moyenne
    float runnerShare_ = 0.3f;       // section d'un tube, rapportée à celle de la ligne
    float lineBar_ = 1.0f;
    float damping_ = 0.5f, settling_ = 0.001f, warming_ = 0.001f, merging_ = 0.0f;
    float longest_ = 100.0f;         // le plus long retard que garde un tube
    bool turbo_ = false;
    float plenumRate_ = 1.0f;        // γ/(V·fe) du collecteur (1/m³)
    float turbine_ = 1.0f;           // ce que la turbine et sa wastegate laissent passer au régime nominal, par bar devant elles, une fois soniques (m³/s)
    float throat_ = 1.0f;            // et à cet instant
    float volute_ = 0.0f;            // la masse du gaz qui la traverse, à diviser par elle : bar par m³/s à un bar, d'un échantillon à l'autre
    float load_ = 0.1f;              // ce que la ligne oppose à ce qui sort d'une turbine : bar par m³/s à un bar
    std::array<float, kJunctions> through_{}, rushing_{};   // ce qui sort de chaque entrée de turbine, le même gaz avant la roue, et ce qui remplit chaque ligne
    std::array<float, 2> filling_{}, filled_{};
};

}  // namespace revforge
