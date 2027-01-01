// Les voitures lues à l'exécution : le format de presets/presets.json, sans dépendance, sans exception ni RTTI, sans locale.
#include "revforge/preset_reader.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <utility>

namespace revforge {

namespace {

/** Imbrication au plus : la descente est récursive, et la pile du WebAssembly ne fait que 128 Ko. */
constexpr int kMaxDepth = 64;

// ── Les nombres ──

/**
 * Un nombre JSON tel qu'écrit : `mantissa`·10^`exponent`, au plus 19 chiffres significatifs gardés. `truncated` : des chiffres
 * non nuls ont été laissés au-delà. Rien n'est arrondi à la lecture : la conversion se fait une fois, vers le type du champ.
 */
struct Number {
    bool negative = false;
    std::uint64_t mantissa = 0;
    int digits = 0;
    int exponent = 0;
    bool truncated = false;
};

constexpr int kKeptDigits = 19;
constexpr int kExponentCap = 100000;

bool isDigit(char c) { return c >= '0' && c <= '9'; }

/** Lit un nombre selon la grammaire JSON, à partir de `from`. Renvoie le nombre de caractères lus, 0 s'il est mal formé. */
std::size_t scanNumber(std::string_view text, std::size_t from, Number& n) {
    std::size_t at = from;
    const auto digit = [&](bool fraction) {
        const int d = text[at] - '0';
        if (n.mantissa == 0 && d == 0) {
            // Zéro de tête : il ne compte que pour la place de la virgule.
            if (fraction) --n.exponent;
        } else if (n.digits < kKeptDigits) {
            n.mantissa = n.mantissa * 10 + static_cast<std::uint64_t>(d);
            ++n.digits;
            if (fraction) --n.exponent;
        } else {
            if (!fraction) ++n.exponent;
            if (d != 0) n.truncated = true;
        }
        ++at;
    };
    if (at < text.size() && text[at] == '-') {
        n.negative = true;
        ++at;
    }
    if (at >= text.size() || !isDigit(text[at])) return 0;
    if (text[at] == '0') {
        ++at;
    } else {
        while (at < text.size() && isDigit(text[at])) digit(false);
    }
    if (at < text.size() && text[at] == '.') {
        ++at;
        if (at >= text.size() || !isDigit(text[at])) return 0;
        while (at < text.size() && isDigit(text[at])) digit(true);
    }
    if (at < text.size() && (text[at] == 'e' || text[at] == 'E')) {
        ++at;
        bool minus = false;
        if (at < text.size() && (text[at] == '+' || text[at] == '-')) {
            minus = text[at] == '-';
            ++at;
        }
        if (at >= text.size() || !isDigit(text[at])) return 0;
        int value = 0;
        while (at < text.size() && isDigit(text[at])) {
            if (value < kExponentCap) value = value * 10 + (text[at] - '0');
            ++at;
        }
        n.exponent += minus ? -value : value;
    }
    return at - from;
}

/** Les zéros de queue, retirés : moins de chiffres, même valeur. Seulement si rien n'a été laissé au-delà. */
Number normalized(Number n) {
    if (n.truncated || n.mantissa == 0) return n;
    while (n.mantissa % 10 == 0) {
        n.mantissa /= 10;
        --n.digits;
        ++n.exponent;
    }
    return n;
}

constexpr float kPow10f[] = {1e0f, 1e1f, 1e2f, 1e3f, 1e4f, 1e5f, 1e6f, 1e7f, 1e8f, 1e9f, 1e10f};
constexpr double kPow10d[] = {1e0,  1e1,  1e2,  1e3,  1e4,  1e5,  1e6,  1e7,  1e8,  1e9,  1e10, 1e11,
                              1e12, 1e13, 1e14, 1e15, 1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22};

/**
 * Le double le plus proche. Correctement arrondi (Clinger) jusqu'à 2^53 de mantisse et 10^±22 : une seule opération sur deux
 * valeurs exactes. Au-delà (plus de 15 à 16 chiffres significatifs, ou exposant plus grand), approché à quelques ulp près.
 */
double toDouble(const Number& raw) {
    const Number n = normalized(raw);
    if (n.mantissa == 0) return n.negative ? -0.0 : 0.0;
    const double m = static_cast<double>(n.mantissa);
    double d;
    if (!n.truncated && n.mantissa <= (std::uint64_t{1} << 53) && n.exponent >= -22 && n.exponent <= 22) {
        d = n.exponent < 0 ? m / kPow10d[-n.exponent] : m * kPow10d[n.exponent];
    } else {
        d = m;
        int e = n.exponent;
        while (e > 22 && d != 0.0 && !std::isinf(d)) {
            d *= 1e22;
            e -= 22;
        }
        while (e < -22 && d != 0.0) {
            d /= 1e22;
            e += 22;
        }
        if (e > 22) e = 22;
        if (e < -22) e = -22;
        d = e < 0 ? d / kPow10d[-e] : d * kPow10d[e];
    }
    return n.negative ? -d : d;
}

/**
 * Le float que le compilateur tire du littéral `1.2f` écrit par gen_presets.py. Au plus 2^24 de mantisse (7 chiffres) et 10^±10 :
 * les deux opérandes sont exacts en float, donc une seule opération correctement arrondie. Au-delà, par le double : correct sauf
 * si ce double tombe pile au milieu de deux floats sans que la valeur écrite y soit (double arrondi, rarissime, jamais pour des
 * valeurs écrites comme celles des préréglages). Faux si le nombre ne tient pas dans un float.
 */
bool toFloat(const Number& raw, float& out) {
    const Number n = normalized(raw);
    if (n.mantissa == 0) {
        out = n.negative ? -0.0f : 0.0f;
        return true;
    }
    if (!n.truncated && n.mantissa <= (std::uint64_t{1} << 24) && n.exponent >= -10 && n.exponent <= 10) {
        const float m = static_cast<float>(n.mantissa);
        const float f = n.exponent < 0 ? m / kPow10f[-n.exponent] : m * kPow10f[n.exponent];
        out = n.negative ? -f : f;
        return true;
    }
    const double d = toDouble(n);
    if (!std::isfinite(d) || std::fabs(d) > static_cast<double>(std::numeric_limits<float>::max())) return false;
    out = static_cast<float>(d);
    return true;
}

enum class IntResult { Ok, NotInteger, TooLarge };

/** L'entier exact, s'il en est un : 4.0 et 4e0 en sont, 4.5 non. */
IntResult toInt(const Number& raw, int& out) {
    const Number n = normalized(raw);
    if (n.mantissa == 0) {
        out = 0;
        return IntResult::Ok;
    }
    if (n.exponent < 0) return IntResult::NotInteger;
    if (n.exponent > 10 || n.truncated) return IntResult::TooLarge;
    std::uint64_t value = n.mantissa;
    for (int i = 0; i < n.exponent; ++i) {
        if (value > (std::uint64_t{1} << 40)) return IntResult::TooLarge;
        value *= 10;
    }
    const std::uint64_t limit = n.negative ? std::uint64_t{2147483648u} : std::uint64_t{2147483647u};
    if (value > limit) return IntResult::TooLarge;
    out = n.negative ? static_cast<int>(-static_cast<std::int64_t>(value)) : static_cast<int>(value);
    return IntResult::Ok;
}

// ── Les énumérations : les tables de gen_presets.py, dans le même ordre ──

template <typename E>
struct Choice {
    const char* name;
    E value;
};

constexpr Choice<Layout> kLayouts[] = {{"inline", Layout::Inline}, {"v", Layout::V},     {"cross_plane", Layout::CrossPlane}, {"boxer", Layout::Boxer},
                                       {"rotary", Layout::Rotary}, {"vr", Layout::Vr}, {"w", Layout::W}};
constexpr Choice<Exhaust> kExhausts[] = {{"stock", Exhaust::Stock},          {"sport", Exhaust::Sport}, {"straight", Exhaust::Straight},
                                         {"no_muffler", Exhaust::MufflerDelete}, {"no_resonator", Exhaust::ResonatorDelete}, {"quiet", Exhaust::Quiet},
                                         {"expansion", Exhaust::Expansion}, {"short", Exhaust::Short}, {"valved", Exhaust::Valved}};
constexpr Choice<ExhaustRouting> kRoutings[] = {{"single", ExhaustRouting::Single}, {"dual", ExhaustRouting::Dual}, {"h", ExhaustRouting::HPipe}, {"x", ExhaustRouting::XPipe}};
constexpr Choice<EnginePlacement> kPlacements[] = {{"front", EnginePlacement::Front}, {"mid", EnginePlacement::Mid}, {"rear", EnginePlacement::Rear}};
constexpr Choice<Insulation> kInsulations[] = {{"stripped", Insulation::Stripped}, {"light", Insulation::Light}, {"standard", Insulation::Standard},
                                               {"comfort", Insulation::Comfort},   {"luxury", Insulation::Luxury}};
constexpr Choice<Aspiration> kAspirations[] = {{"natural", Aspiration::Natural}, {"turbo", Aspiration::Turbo}, {"supercharger", Aspiration::Supercharger}};
constexpr Choice<Fuel> kFuels[] = {{"petrol", Fuel::Petrol}, {"diesel", Fuel::Diesel}};
constexpr Choice<PopLevel> kPops[] = {{"off", PopLevel::Off}, {"light", PopLevel::Light}, {"strong", PopLevel::Strong}};
constexpr Choice<TurboRelease> kReleases[] = {{"dump_valve", TurboRelease::DumpValve}, {"flutter", TurboRelease::Flutter}};
constexpr Choice<TurboSize> kTurboSizes[] = {{"small", TurboSize::Small}, {"medium", TurboSize::Medium}, {"large", TurboSize::Large}};
constexpr Choice<SuperchargerKind> kSuperchargers[] = {{"roots", SuperchargerKind::Roots}, {"twin_screw", SuperchargerKind::TwinScrew}, {"centrifugal", SuperchargerKind::Centrifugal}};
constexpr Choice<AntiLag> kAntiLags[] = {{"off", AntiLag::Off}, {"retard", AntiLag::Retard}, {"air", AntiLag::AirInjection}, {"cut", AntiLag::CylinderCut}};
constexpr Choice<Camshaft> kCamshafts[] = {{"dohc", Camshaft::Dohc}, {"sohc", Camshaft::Sohc}, {"ohv", Camshaft::Ohv}};
constexpr Choice<AirFilter> kAirFilters[] = {{"stock", AirFilter::Stock}, {"panel", AirFilter::Panel}, {"cone", AirFilter::Cone}, {"stacks", AirFilter::Stacks}};
constexpr Choice<FuelSystem> kFuelSystems[] = {{"injection", FuelSystem::Injection}, {"single", FuelSystem::Carburetor}, {"multi", FuelSystem::MultiCarb}, {"direct", FuelSystem::Direct}};
constexpr Choice<StartTemp> kStartTemps[] = {{"warm", StartTemp::Warm}, {"cold", StartTemp::Cold}, {"half_hour", StartTemp::HalfHour}, {"two_hours", StartTemp::TwoHours}};
constexpr Choice<FuelGrade> kFuelGrades[] = {{"ron95", FuelGrade::Ron95}, {"ron98", FuelGrade::Ron98}, {"race102", FuelGrade::Race102}, {"e85", FuelGrade::E85}, {"methanol", FuelGrade::Methanol}};
constexpr Choice<RevLimiter> kRevLimiters[] = {{"stock", RevLimiter::Stock}, {"soft", RevLimiter::Soft}, {"ignition_cut", RevLimiter::IgnitionCut}};
constexpr Choice<TractionControl> kTractions[] = {{"off", TractionControl::Off}, {"sport", TractionControl::Sport}, {"full", TractionControl::Full}};
constexpr Choice<DieselInjection> kDieselInjections[] = {{"mechanical", DieselInjection::Mechanical}, {"common_rail", DieselInjection::CommonRail}};
constexpr Choice<ValveTiming> kValveTimings[] = {{"fixed", ValveTiming::Fixed}, {"phased", ValveTiming::Phased}, {"two_step", ValveTiming::TwoStep}, {"phased_two_step", ValveTiming::PhasedTwoStep}};
constexpr Choice<ValveSprings> kValveSprings[] = {{"stock", ValveSprings::Stock}, {"stiff", ValveSprings::Stiff}, {"pneumatic", ValveSprings::Pneumatic}};
constexpr Choice<TurboLayout> kTurboLayouts[] = {{"single", TurboLayout::Single}, {"twin_parallel", TurboLayout::TwinParallel}, {"twin_sequential", TurboLayout::TwinSequential},
                                                 {"twincharger", TurboLayout::Twincharger}};
constexpr Choice<BoostControl> kBoostControls[] = {{"spring", BoostControl::Spring}, {"electronic", BoostControl::Electronic}, {"by_gear", BoostControl::ByGear}};
constexpr Choice<Intercooler> kIntercoolers[] = {{"air_to_air", Intercooler::AirToAir}, {"air_to_water", Intercooler::AirToWater}, {"none", Intercooler::None}};
constexpr Choice<EngineCycle> kCycles[] = {{"four_stroke", EngineCycle::FourStroke}, {"two_stroke", EngineCycle::TwoStroke}};
constexpr Choice<OilGrade> kOilGrades[] = {{"5w30", OilGrade::Sae5W30},   {"0w20", OilGrade::Sae0W20},   {"10w40", OilGrade::Sae10W40},
                                           {"15w40", OilGrade::Sae15W40}, {"20w50", OilGrade::Sae20W50}, {"sae30", OilGrade::Sae30}};
constexpr Choice<Prechamber> kPrechambers[] = {{"none", Prechamber::None}, {"passive", Prechamber::Passive}, {"active", Prechamber::Active}};
constexpr Choice<Headers> kHeaders[] = {{"stock", Headers::Stock}, {"equal", Headers::Equal}, {"long", Headers::Long}, {"cast", Headers::Cast}, {"cast_center", Headers::CastCenter}};
constexpr Choice<Body> kBodies[] = {{"city", Body::City}, {"compact", Body::Compact}, {"coupe", Body::Coupe}, {"supercar", Body::Supercar}, {"van", Body::Van}, {"retro", Body::Retro}, {"motorcycle", Body::Motorcycle}, {"formula", Body::Formula}, {"scooter", Body::Scooter}, {"sedan", Body::Sedan}};
constexpr Choice<Drive> kDrives[] = {{"front", Drive::Front}, {"rear", Drive::Rear}, {"all", Drive::All}};
// Les pneus de la brique véhicule : mêmes noms que --tyre de la CLI.
constexpr Choice<TyreGrade> kTyres[] = {{"touring", TyreGrade::Touring}, {"summer", TyreGrade::Summer}, {"sport", TyreGrade::Sport}, {"semislick", TyreGrade::SemiSlick}, {"drag", TyreGrade::Drag}, {"slick", TyreGrade::Slick}};
constexpr Choice<Differential> kDifferentials[] = {{"open", Differential::Open},   {"locked", Differential::Locked}, {"clutch", Differential::ClutchPack},
                                                 {"torsen", Differential::Torsen}, {"viscous", Differential::Viscous}};
constexpr Choice<GearboxKind> kGearboxes[] = {{"synchro", GearboxKind::Synchro},        {"dog", GearboxKind::Dog},         {"sequential", GearboxKind::Sequential},
                                              {"dual_clutch", GearboxKind::DualClutch}, {"converter", GearboxKind::Converter}, {"cvt", GearboxKind::Cvt}, {"rollers", GearboxKind::Rollers}, {"reducer", GearboxKind::Reducer}};
constexpr Choice<ToothForm> kTeeth[] = {{"helical", ToothForm::Helical}, {"spur", ToothForm::Spur}};
constexpr Choice<GearFamily> kFamilies[] = {{"matched", GearFamily::Matched}, {"short", GearFamily::Short}, {"close", GearFamily::Close}, {"long", GearFamily::Long}, {"custom", GearFamily::Custom}};
constexpr Choice<Flywheel> kFlywheels[] = {{"single", Flywheel::Single}, {"dual_mass", Flywheel::DualMass}};

/**
 * Les défauts de gen_presets.py, champ par champ, dans l'ordre d'EngineConfig : un champ absent du fichier prend celui-ci. Ce sont
 * aussi ceux d'EngineConfig en C++ (CLAUDE.md, « Valeurs par défaut d'un moteur ») ; le test les confronte à la table compilée.
 */
EngineConfig scriptEngineDefaults() {
    EngineConfig e;
    e.cylinders = 4;
    e.layout = Layout::Inline;
    e.displacementCc = 2000;
    e.boreMm = 84;
    e.redlineRpm = 6800;
    e.exhaust = Exhaust::Stock;
    e.aspiration = Aspiration::Natural;
    e.fuel = Fuel::Petrol;
    e.revMultiplier = 0.0f;  // le script l'écrit toujours à 0 : il ne se lit pas dans le fichier
    e.pops = PopLevel::Off;
    e.turboRelease = TurboRelease::DumpValve;
    e.boostBar = 1.0f;
    e.routing = ExhaustRouting::Single;
    e.turboSize = TurboSize::Medium;
    e.superchargerKind = SuperchargerKind::Roots;
    e.antiLag = AntiLag::Off;
    e.turboPipeMm = 400;
    e.camshaft = Camshaft::Dohc;
    e.airFilter = AirFilter::Stock;
    e.fuelSystem = FuelSystem::Injection;
    // Les réglages du socle (`tuning` du script).
    e.ambientC = 20.0f;
    e.altitudeM = 0;
    e.startTemp = StartTemp::Warm;
    e.compressionRatio = 0.0f;
    e.fuelGrade = FuelGrade::Ron95;
    e.ignitionOffsetDeg = 0;
    e.fullLoadLambda = 0.0f;
    e.revLimiter = RevLimiter::Stock;
    e.launchRpm = 0;
    e.flatShift = false;
    e.tractionControl = TractionControl::Off;
    e.dieselInjection = DieselInjection::Mechanical;
    e.egr = false;
    e.particulateFilter = false;
    e.camDurationDeg = 0;
    e.camLiftMm = 0.0f;
    e.lobeSeparationDeg = 0;
    e.valveTiming = ValveTiming::Fixed;
    e.valveSprings = ValveSprings::Stock;
    e.turboLayout = TurboLayout::Single;
    e.variableGeometry = false;
    e.boostControl = BoostControl::Spring;
    e.intercooler = Intercooler::AirToAir;
    e.waterInjection = false;
    e.nitrousKw = 0;
    e.cycle = EngineCycle::FourStroke;
    e.oilGrade = OilGrade::Sae5W30;
    e.openWastegate = false;
    e.sharedPins = false;
    e.headers = Headers::Stock;
    e.twinScroll = false;
    e.mufflerPercent = 100;
    e.crossPins = false;
    e.idleRpm = 0;
    e.flywheelPercent = 100;
    e.electricTurboKw = 0;
    e.intakeClosingDeg = 0;
    e.reedValves = false;
    e.prechamber = Prechamber::None;
    e.leanLambda = 0.0f;
    e.fuelFlowKgH = 0;
    e.fuelFlowRpm = 0;
    return e;
}

/** La boîte : tout est optionnel, un champ absent laisse le choix au constructeur (zéro), comme dans le script. */
GearboxConfig scriptGearboxDefaults() {
    GearboxConfig g;
    g.kind = GearboxKind::Synchro;
    g.gears = 0;
    g.family = GearFamily::Matched;
    g.ratios = {};
    g.finalDrive = 0.0f;
    g.form = ToothForm::Helical;
    g.helixDeg = 0.0f;
    g.moduleMm = 0.0f;
    g.limitNm = 0.0f;
    g.flywheel = Flywheel::Single;
    g.rollerG = 0.0f;
    g.clutchInRpm = 0.0f;
    g.contraSpring = 0.0f;
    return g;
}

// ── Le message ──

/** Un texte de taille fixe, sans printf : la position, puis ce qui ne va pas. */
struct Message {
    char* out;
    std::size_t capacity;
    std::size_t length = 0;

    Message(char* buffer, std::size_t size) : out(buffer), capacity(size) {
        if (capacity > 0) out[0] = '\0';
    }
    Message& text(std::string_view s) {
        for (char c : s) {
            if (length + 1 >= capacity) break;
            out[length++] = c;
        }
        if (capacity > 0) out[length] = '\0';
        return *this;
    }
    Message& number(long long value) {
        char digits[24];
        int count = 0;
        const bool negative = value < 0;
        unsigned long long magnitude = negative ? 0ull - static_cast<unsigned long long>(value) : static_cast<unsigned long long>(value);
        do {
            digits[count++] = static_cast<char>('0' + magnitude % 10);
            magnitude /= 10;
        } while (magnitude != 0 && count < 23);
        if (negative) text("-");
        while (count > 0) {
            const char c = digits[--count];
            text(std::string_view(&c, 1));
        }
        return *this;
    }
    /** Une valeur lue, entre guillemets, raccourcie si elle est longue. */
    Message& quoted(std::string_view s) {
        text("\"");
        text(s.size() > 40 ? s.substr(0, 40) : s);
        if (s.size() > 40) text("...");
        return text("\"");
    }
};

// ── Le lecteur ──

/** Le texte, la position du curseur (ligne et colonne en caractères, à partir de 1), et la première erreur. */
class Reader {
public:
    explicit Reader(std::string_view text) : text_(text) {}

    ReadResult result;

    bool failed() const { return result.error != ReadError::None; }

    /** Lit la racine : un objet, ou un tableau d'objets. `arrayRoot` dit lequel. */
    bool readRoot(std::vector<CarFile>& cars, bool& arrayRoot) {
        // Une marque d'ordre des octets UTF-8, que laissent certains éditeurs.
        if (text_.size() >= 3 && text_.substr(0, 3) == "\xEF\xBB\xBF") at_ = 3;
        skipSpace();
        if (atEnd()) return fail(ReadError::Empty, line_, column_, "empty input");
        arrayRoot = peek() == '[';
        if (arrayRoot) {
            advance();
            skipSpace();
            if (!atEnd() && peek() == ']') {
                advance();
            } else {
                while (true) {
                    skipSpace();
                    if (atEnd()) return unexpectedEnd();
                    if (peek() != '{') return notAnObject("expected an object for each car");
                    CarFile car;
                    if (!readCarObject(car, 2)) return false;
                    cars.push_back(std::move(car));
                    skipSpace();
                    if (atEnd()) return unexpectedEnd();
                    if (peek() == ',') {
                        advance();
                        continue;
                    }
                    if (peek() == ']') {
                        advance();
                        break;
                    }
                    return syntax("expected ',' or ']' after a car");
                }
            }
        } else if (peek() == '{') {
            CarFile car;
            if (!readCarObject(car, 1)) return false;
            cars.push_back(std::move(car));
        } else if (startsValue(peek())) {
            return notAnObject("expected an object, or an array of objects");
        } else {
            return syntax("expected a JSON value");
        }
        skipSpace();
        if (!atEnd()) return syntax("unexpected text after the JSON value");
        return true;
    }

    bool fail(ReadError error, int line, int column, std::string_view what) {
        if (failed()) return false;
        begin(error, line, column).text(what);
        return false;
    }

    /** Le début du message, à compléter : la position est déjà écrite. Seule la première erreur compte : l'appelant vérifie `failed()`. */
    Message begin(ReadError error, int line, int column) {
        result.error = error;
        result.line = line;
        result.column = column;
        Message m(result.message, sizeof result.message);
        m.text("line ").number(line).text(", column ").number(column).text(": ");
        return m;
    }

    bool notAnObject(std::string_view what) { return fail(ReadError::NotAnObject, line_, column_, what); }

private:
    std::string_view text_;
    std::size_t at_ = 0;
    int line_ = 1;
    int column_ = 1;
    std::string key_;  // le champ en cours, pour les messages

    bool atEnd() const { return at_ >= text_.size(); }
    char peek() const { return text_[at_]; }

    /** Avance d'un octet : une nouvelle ligne remet la colonne à 1 ; les octets de suite UTF-8 ne comptent pas comme colonnes. */
    void advance() {
        const char c = text_[at_++];
        if (c == '\n') {
            ++line_;
            column_ = 1;
        } else if ((static_cast<unsigned char>(c) & 0xC0) != 0x80) {
            ++column_;
        }
    }

    void skipSpace() {
        while (!atEnd()) {
            const char c = peek();
            if (c != ' ' && c != '\t' && c != '\n' && c != '\r') break;
            advance();
        }
    }

    static bool startsValue(char c) { return c == '"' || c == '-' || isDigit(c) || c == 't' || c == 'f' || c == 'n' || c == '{' || c == '['; }

    bool syntax(std::string_view what) { return fail(ReadError::Syntax, line_, column_, what); }
    bool unexpectedEnd() { return syntax("unexpected end of input"); }

    /** « for "cylinders" » : le champ en cause. */
    bool fieldError(ReadError error, int line, int column, std::string_view what, std::string_view after = {}) {
        if (failed()) return false;
        Message m = begin(error, line, column);
        m.text(what).text(" for ").quoted(key_);
        if (!after.empty()) m.text(" ").text(after);
        return false;
    }

    // ── Valeurs JSON ──

    /** Une chaîne : le curseur est sur le guillemet ouvrant. Les \uXXXX deviennent de l'UTF-8, paires de substitution comprises. */
    bool readString(std::string& out) {
        out.clear();
        advance();  // "
        while (true) {
            if (atEnd()) return unexpectedEnd();
            const char c = peek();
            if (c == '"') {
                advance();
                return true;
            }
            if (static_cast<unsigned char>(c) < 0x20) return syntax("control character in a string");
            if (c != '\\') {
                out.push_back(c);
                advance();
                continue;
            }
            advance();
            if (atEnd()) return unexpectedEnd();
            const char e = peek();
            switch (e) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u': {
                    advance();
                    std::uint32_t code = 0;
                    if (!readHex4(code)) return false;
                    if (code >= 0xD800 && code <= 0xDBFF) {
                        // La première moitié d'une paire : la seconde doit suivre.
                        if (at_ + 1 >= text_.size() || text_[at_] != '\\' || text_[at_ + 1] != 'u') return syntax("unpaired surrogate in a \\u escape");
                        advance();
                        advance();
                        std::uint32_t low = 0;
                        if (!readHex4(low)) return false;
                        if (low < 0xDC00 || low > 0xDFFF) return syntax("unpaired surrogate in a \\u escape");
                        code = 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00);
                    } else if (code >= 0xDC00 && code <= 0xDFFF) {
                        return syntax("unpaired surrogate in a \\u escape");
                    }
                    appendUtf8(out, code);
                    continue;  // readHex4 a déjà avancé
                }
                default: return syntax("invalid escape in a string");
            }
            advance();
        }
    }

    bool readHex4(std::uint32_t& code) {
        for (int i = 0; i < 4; ++i) {
            if (atEnd()) return unexpectedEnd();
            const char c = peek();
            std::uint32_t v;
            if (c >= '0' && c <= '9') v = static_cast<std::uint32_t>(c - '0');
            else if (c >= 'a' && c <= 'f') v = static_cast<std::uint32_t>(c - 'a' + 10);
            else if (c >= 'A' && c <= 'F') v = static_cast<std::uint32_t>(c - 'A' + 10);
            else return syntax("expected four hexadecimal digits after \\u");
            code = code * 16 + v;
            advance();
        }
        return true;
    }

    static void appendUtf8(std::string& out, std::uint32_t code) {
        if (code < 0x80) {
            out.push_back(static_cast<char>(code));
        } else if (code < 0x800) {
            out.push_back(static_cast<char>(0xC0 | (code >> 6)));
            out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
        } else if (code < 0x10000) {
            out.push_back(static_cast<char>(0xE0 | (code >> 12)));
            out.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (code >> 18)));
            out.push_back(static_cast<char>(0x80 | ((code >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((code >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (code & 0x3F)));
        }
    }

    bool readNumber(Number& n) {
        const std::size_t used = scanNumber(text_, at_, n);
        if (used == 0) return syntax("malformed number");
        for (std::size_t i = 0; i < used; ++i) advance();
        return true;
    }

    /** true, false ou null : le mot entier. */
    bool readWord(std::string_view word) {
        if (text_.substr(at_, word.size()) != word) return syntax("expected a JSON value");
        for (std::size_t i = 0; i < word.size(); ++i) advance();
        return true;
    }

    /** Une valeur dont on ne fait rien : elle doit tout de même être du JSON valide, et pas trop profonde. */
    bool skipValue(int depth) {
        if (atEnd()) return unexpectedEnd();
        const char c = peek();
        if (c == '{' || c == '[') {
            if (depth > kMaxDepth) return fail(ReadError::OutOfRange, line_, column_, "nesting deeper than 64 levels");
            const char close = c == '{' ? '}' : ']';
            advance();
            skipSpace();
            if (!atEnd() && peek() == close) {
                advance();
                return true;
            }
            std::string ignored;
            while (true) {
                skipSpace();
                if (atEnd()) return unexpectedEnd();
                if (c == '{') {
                    if (peek() != '"') return syntax("expected a quoted key");
                    if (!readString(ignored)) return false;
                    skipSpace();
                    if (atEnd()) return unexpectedEnd();
                    if (peek() != ':') return syntax("expected ':' after a key");
                    advance();
                    skipSpace();
                }
                if (!skipValue(depth + 1)) return false;
                skipSpace();
                if (atEnd()) return unexpectedEnd();
                if (peek() == ',') {
                    advance();
                    continue;
                }
                if (peek() == close) {
                    advance();
                    return true;
                }
                return syntax(c == '{' ? "expected ',' or '}'" : "expected ',' or ']'");
            }
        }
        if (c == '"') {
            std::string ignored;
            return readString(ignored);
        }
        if (c == '-' || isDigit(c)) {
            Number n;
            return readNumber(n);
        }
        if (c == 't') return readWord("true");
        if (c == 'f') return readWord("false");
        if (c == 'n') return readWord("null");
        return syntax("expected a JSON value");
    }

    /** Le type de la valeur, pour les messages : on ne la lit pas. */
    const char* kindAt() const {
        switch (peek()) {
            case '"': return "a string";
            case '{': return "an object";
            case '[': return "an array";
            case 't':
            case 'f': return "a boolean";
            case 'n': return "null";
            default: return "a number";
        }
    }

    bool wrongType(const char* expected) {
        const int line = line_, column = column_;
        if (!startsValue(peek())) return syntax("expected a JSON value");
        if (failed()) return false;
        Message m = begin(ReadError::WrongType, line, column);
        m.text("expected ").text(expected).text(" for ").quoted(key_).text(", found ").text(kindAt());
        return false;
    }

    // ── Les champs, selon leur type ──

    bool readInt(int& out, int min, int max) {
        if (peek() != '-' && !isDigit(peek())) return wrongType("an integer");
        const int line = line_, column = column_;
        Number n;
        if (!readNumber(n)) return false;
        int value = 0;
        const IntResult r = toInt(n, value);
        if (r == IntResult::NotInteger) return fieldError(ReadError::NotAnInteger, line, column, "expected an integer, found a fraction");
        if (r == IntResult::TooLarge || value < min || value > max) {
            if (failed()) return false;
            Message m = begin(ReadError::OutOfRange, line, column);
            m.text("value out of range for ").quoted(key_).text(" (expected ").number(min).text(" to ").number(max).text(")");
            return false;
        }
        out = value;
        return true;
    }

    bool readFloat(float& out) {
        if (peek() != '-' && !isDigit(peek())) return wrongType("a number");
        const int line = line_, column = column_;
        Number n;
        if (!readNumber(n)) return false;
        if (!toFloat(n, out)) return fieldError(ReadError::OutOfRange, line, column, "number too large");
        return true;
    }

    /** true ou false, comme le script les lit ; 0 et 1 aussi. */
    bool readBool(bool& out) {
        if (peek() == 't') {
            if (!readWord("true")) return false;
            out = true;
            return true;
        }
        if (peek() == 'f') {
            if (!readWord("false")) return false;
            out = false;
            return true;
        }
        if (peek() == '-' || isDigit(peek())) {
            const int line = line_, column = column_;
            Number n;
            if (!readNumber(n)) return false;
            int value = 0;
            if (toInt(n, value) != IntResult::Ok || (value != 0 && value != 1)) return fieldError(ReadError::WrongType, line, column, "expected true, false, 0 or 1");
            out = value == 1;
            return true;
        }
        return wrongType("a boolean");
    }

    bool readText(std::string& out) {
        if (peek() != '"') return wrongType("a string");
        return readString(out);
    }

    template <typename E, std::size_t N>
    bool readEnum(E& out, const Choice<E> (&choices)[N]) {
        if (peek() != '"') return wrongType("a string");
        const int line = line_, column = column_;
        std::string value;
        if (!readString(value)) return false;
        for (const Choice<E>& choice : choices) {
            if (value == choice.name) {
                out = choice.value;
                return true;
            }
        }
        if (failed()) return false;
        Message m = begin(ReadError::UnknownValue, line, column);
        m.text("unknown value ").quoted(value).text(" for ").quoted(key_).text(" (expected ");
        for (std::size_t i = 0; i < N; ++i) {
            if (i > 0) m.text(", ");
            m.text(choices[i].name);
        }
        m.text(")");
        return false;
    }

    /**
     * Les rapports d'une famille sur mesure : la chaîne "3.3,1.94,1.31" du script (morceaux vides ignorés, espaces tolérés autour),
     * ou un tableau de nombres. Au plus `kMaxGears`.
     */
    bool readRatios(std::array<float, kMaxGears>& out) {
        std::array<float, kMaxGears> ratios{};
        int count = 0;
        const int line = line_, column = column_;
        const auto tooMany = [&]() {
            if (failed()) return false;
            Message m = begin(ReadError::OutOfRange, line, column);
            m.text("too many ratios for ").quoted(key_).text(" (at most ").number(kMaxGears).text(")");
            return false;
        };
        if (peek() == '"') {
            std::string text;
            if (!readString(text)) return false;
            std::size_t from = 0;
            while (from <= text.size()) {
                std::size_t comma = text.find(',', from);
                if (comma == std::string::npos) comma = text.size();
                std::string_view piece(text.data() + from, comma - from);
                from = comma + 1;
                if (piece.empty()) continue;
                while (!piece.empty() && (piece.front() == ' ' || piece.front() == '\t')) piece.remove_prefix(1);
                while (!piece.empty() && (piece.back() == ' ' || piece.back() == '\t')) piece.remove_suffix(1);
                Number n;
                float value = 0.0f;
                if (piece.empty() || scanNumber(piece, 0, n) != piece.size() || !toFloat(n, value)) {
                    return fieldError(ReadError::WrongType, line, column, "expected numbers separated by commas");
                }
                if (count >= kMaxGears) return tooMany();
                ratios[static_cast<std::size_t>(count++)] = value;
            }
        } else if (peek() == '[') {
            advance();
            skipSpace();
            if (!atEnd() && peek() == ']') {
                advance();
            } else {
                while (true) {
                    skipSpace();
                    if (atEnd()) return unexpectedEnd();
                    if (peek() != '-' && !isDigit(peek())) return wrongType("a number");
                    const int itemLine = line_, itemColumn = column_;
                    Number n;
                    float value = 0.0f;
                    if (!readNumber(n)) return false;
                    if (!toFloat(n, value)) return fieldError(ReadError::OutOfRange, itemLine, itemColumn, "number too large");
                    if (count >= kMaxGears) return tooMany();
                    ratios[static_cast<std::size_t>(count++)] = value;
                    skipSpace();
                    if (atEnd()) return unexpectedEnd();
                    if (peek() == ',') {
                        advance();
                        continue;
                    }
                    if (peek() == ']') {
                        advance();
                        break;
                    }
                    return syntax("expected ',' or ']'");
                }
            }
        } else {
            return wrongType("a string of ratios or an array");
        }
        out = ratios;
        return true;
    }

    // ── Une voiture ──

    /** Les champs obligatoires, dans l'ordre où le message les cite. */
    enum Required : unsigned { kId = 1, kName = 2, kDescription = 4, kBody = 8, kMass = 16, kRim = 32, kDrive = 64, kPlacement = 128, kInsulation = 256 };

    bool readField(CarFile& car, unsigned& seen, int depth) {
        EngineConfig& e = car.powertrain.engine;
        CarConfig& c = car.powertrain.car;
        GearboxConfig& g = car.powertrain.gearbox;
        constexpr int kMax = std::numeric_limits<int>::max();
        constexpr int kMin = std::numeric_limits<int>::min();
        const std::string_view k = key_;
        const auto required = [&seen](unsigned bit) {
            seen |= bit;
            return true;
        };
        // Le texte.
        if (k == "id") return required(kId) && readText(car.id);
        if (k == "name") return required(kName) && readText(car.name);
        if (k == "description") return required(kDescription) && readText(car.description);
        // Le moteur.
        if (k == "cylinders") return readInt(e.cylinders, 1, kMaxCylinders);
        if (k == "layout") return readEnum(e.layout, kLayouts);
        if (k == "displacementCc") return readInt(e.displacementCc, 1, kMax);
        if (k == "boreMm") return readInt(e.boreMm, 1, kMax);
        if (k == "redlineRpm") return readInt(e.redlineRpm, 1, kMax);
        if (k == "exhaust") return readEnum(e.exhaust, kExhausts);
        if (k == "aspiration") return readEnum(e.aspiration, kAspirations);
        if (k == "fuel") return readEnum(e.fuel, kFuels);
        if (k == "pops") return readEnum(e.pops, kPops);
        if (k == "turboRelease") return readEnum(e.turboRelease, kReleases);
        if (k == "boostBar") return readFloat(e.boostBar);
        if (k == "routing") return readEnum(e.routing, kRoutings);
        if (k == "turboSize") return readEnum(e.turboSize, kTurboSizes);
        if (k == "superchargerKind") return readEnum(e.superchargerKind, kSuperchargers);
        if (k == "antiLag") return readEnum(e.antiLag, kAntiLags);
        if (k == "turboPipeMm") return readInt(e.turboPipeMm, 0, kMax);
        if (k == "camshaft") return readEnum(e.camshaft, kCamshafts);
        if (k == "airFilter") return readEnum(e.airFilter, kAirFilters);
        if (k == "fuelSystem") return readEnum(e.fuelSystem, kFuelSystems);
        // Les réglages du socle.
        if (k == "ambientC") return readFloat(e.ambientC);
        if (k == "altitudeM") return readInt(e.altitudeM, kMin, kMax);
        if (k == "startTemp") return readEnum(e.startTemp, kStartTemps);
        if (k == "compressionRatio") return readFloat(e.compressionRatio);
        if (k == "fuelGrade") return readEnum(e.fuelGrade, kFuelGrades);
        if (k == "ignitionOffsetDeg") return readInt(e.ignitionOffsetDeg, kMin, kMax);
        if (k == "fullLoadLambda") return readFloat(e.fullLoadLambda);
        if (k == "revLimiter") return readEnum(e.revLimiter, kRevLimiters);
        if (k == "launchRpm") return readInt(e.launchRpm, kMin, kMax);
        if (k == "flatShift") return readBool(e.flatShift);
        if (k == "tractionControl") return readEnum(e.tractionControl, kTractions);
        if (k == "dieselInjection") return readEnum(e.dieselInjection, kDieselInjections);
        if (k == "egr") return readBool(e.egr);
        if (k == "particulateFilter") return readBool(e.particulateFilter);
        if (k == "camDurationDeg") return readInt(e.camDurationDeg, kMin, kMax);
        if (k == "camLiftMm") return readFloat(e.camLiftMm);
        if (k == "lobeSeparationDeg") return readInt(e.lobeSeparationDeg, kMin, kMax);
        if (k == "valveTiming") return readEnum(e.valveTiming, kValveTimings);
        if (k == "valveSprings") return readEnum(e.valveSprings, kValveSprings);
        if (k == "turboLayout") return readEnum(e.turboLayout, kTurboLayouts);
        if (k == "variableGeometry") return readBool(e.variableGeometry);
        if (k == "boostControl") return readEnum(e.boostControl, kBoostControls);
        if (k == "intercooler") return readEnum(e.intercooler, kIntercoolers);
        if (k == "waterInjection") return readBool(e.waterInjection);
        if (k == "nitrousKw") return readInt(e.nitrousKw, kMin, kMax);
        if (k == "cycle") return readEnum(e.cycle, kCycles);
        if (k == "oilGrade") return readEnum(e.oilGrade, kOilGrades);
        if (k == "openWastegate") return readBool(e.openWastegate);
        if (k == "sharedPins") return readBool(e.sharedPins);
        if (k == "headers") return readEnum(e.headers, kHeaders);
        if (k == "twinScroll") return readBool(e.twinScroll);
        if (k == "mufflerPercent") return readInt(e.mufflerPercent, kMufflerLeastPercent, kMufflerMostPercent);
        if (k == "crossPins") return readBool(e.crossPins);
        if (k == "idleRpm") return readInt(e.idleRpm, 0, kIdleMostRpm);
        if (k == "flywheelPercent") return readInt(e.flywheelPercent, kFlywheelLeastPercent, kFlywheelMostPercent);
        if (k == "electricTurboKw") return readInt(e.electricTurboKw, 0, kMax);
        if (k == "intakeClosingDeg") return readInt(e.intakeClosingDeg, kIntakeClosingEarliestDeg, kIntakeClosingLatestDeg);
        if (k == "reedValves") return readBool(e.reedValves);
        if (k == "prechamber") return readEnum(e.prechamber, kPrechambers);
        if (k == "leanLambda") return readFloat(e.leanLambda);
        if (k == "fuelFlowKgH") return readInt(e.fuelFlowKgH, 0, kMax);
        if (k == "fuelFlowRpm") return readInt(e.fuelFlowRpm, 0, kMax);
        if (k == "electric") return readBool(car.powertrain.electric);
        // La voiture : obligatoire en entier.
        if (k == "body") return required(kBody) && readEnum(c.body, kBodies);
        if (k == "massKg") return required(kMass) && readInt(c.massKg, 1, kMax);
        if (k == "rimInch") return required(kRim) && readInt(c.rimInch, 1, kMax);
        if (k == "drive") return required(kDrive) && readEnum(c.drive, kDrives);
        if (k == "placement") return required(kPlacement) && readEnum(c.placement, kPlacements);
        if (k == "insulation") return required(kInsulation) && readEnum(c.insulation, kInsulations);
        // Ses différentiels : optionnels, libres et un central à 50:50 s'ils manquent (comme gen_presets.py).
        if (k == "frontDiff") return readEnum(c.frontDiff, kDifferentials);
        if (k == "rearDiff") return readEnum(c.rearDiff, kDifferentials);
        if (k == "centerDiff") return readEnum(c.centerDiff, kDifferentials);
        if (k == "centerSplit") return readFloat(c.centerFrontShare);
        if (k == "dragArea") return readFloat(c.dragArea);
        if (k == "downforceArea") return readFloat(c.downforceArea);
        // Ses pneus : absents, ceux de référence, et la brique véhicule prend ceux de la carrosserie.
        if (k == "tyre") {
            car.vehicle.hasTyre = true;
            if (!readEnum(car.vehicle.tyre, kTyres)) return false;
            c.tyre = car.vehicle.tyre;
            return true;
        }
        // Ce que lit seule la brique véhicule : ses aides (mêmes noms que --abs, --tcs, --esp de la CLI).
        if (k == "abs") return readBool(car.vehicle.abs);
        if (k == "tcs") return readBool(car.vehicle.tcs);
        if (k == "esp") return readBool(car.vehicle.esp);
        // La boîte.
        if (k == "boxKind") return readEnum(g.kind, kGearboxes);
        if (k == "boxGears") return readInt(g.gears, 0, kMaxGears);
        if (k == "boxFamily") return readEnum(g.family, kFamilies);
        if (k == "boxRatios") return readRatios(g.ratios);
        if (k == "boxFinal") return readFloat(g.finalDrive);
        if (k == "boxTeeth") return readEnum(g.form, kTeeth);
        if (k == "boxHelix") return readFloat(g.helixDeg);
        if (k == "boxModule") return readFloat(g.moduleMm);
        if (k == "boxLimit") return readFloat(g.limitNm);
        if (k == "boxFlywheel") return readEnum(g.flywheel, kFlywheels);
        if (k == "boxRollerG") return readFloat(g.rollerG);
        if (k == "boxClutchIn") return readFloat(g.clutchInRpm);
        if (k == "boxContraSpring") return readFloat(g.contraSpring);
        // Inconnu (revMultiplier compris, que le script écrit toujours à 0) : ignoré, comme dans le script.
        return skipValue(depth);
    }

    /** Un objet voiture : le curseur est sur l'accolade ouvrante. */
    bool readCarObject(CarFile& car, int depth) {
        const int line = line_, column = column_;
        car.powertrain.engine = scriptEngineDefaults();
        car.powertrain.electric = false;
        car.powertrain.gearbox = scriptGearboxDefaults();
        unsigned seen = 0;
        advance();  // {
        skipSpace();
        if (!atEnd() && peek() == '}') {
            advance();
        } else {
            while (true) {
                skipSpace();
                if (atEnd()) return unexpectedEnd();
                if (peek() != '"') return syntax("expected a quoted key");
                if (!readString(key_)) return false;
                skipSpace();
                if (atEnd()) return unexpectedEnd();
                if (peek() != ':') return syntax("expected ':' after a key");
                advance();
                skipSpace();
                if (atEnd()) return unexpectedEnd();
                if (!readField(car, seen, depth + 1)) return false;
                skipSpace();
                if (atEnd()) return unexpectedEnd();
                if (peek() == ',') {
                    advance();
                    continue;
                }
                if (peek() == '}') {
                    advance();
                    break;
                }
                return syntax("expected ',' or '}' after a value");
            }
        }
        static constexpr struct {
            unsigned bit;
            const char* name;
        } kRequired[] = {{kId, "id"},     {kName, "name"},   {kDescription, "description"}, {kBody, "body"},           {kMass, "massKg"},
                         {kRim, "rimInch"}, {kDrive, "drive"}, {kPlacement, "placement"},     {kInsulation, "insulation"}};
        for (const auto& field : kRequired) {
            if ((seen & field.bit) == 0) {
                Message m = begin(ReadError::MissingField, line, column);
                m.text("missing field ").quoted(field.name);
                return false;
            }
        }
        return true;
    }
};

}  // namespace

ReadResult readCars(std::string_view json, std::vector<CarFile>& out) {
    Reader reader(json);
    std::vector<CarFile> cars;
    bool arrayRoot = false;
    if (!reader.readRoot(cars, arrayRoot)) return reader.result;
    out = std::move(cars);
    return reader.result;
}

ReadResult readCar(std::string_view json, CarFile& out) {
    Reader reader(json);
    std::vector<CarFile> cars;
    bool arrayRoot = false;
    if (!reader.readRoot(cars, arrayRoot)) return reader.result;
    if (cars.size() != 1) {
        Message m = reader.begin(ReadError::NotAnObject, 1, 1);
        m.text("expected one car, found ").number(static_cast<long long>(cars.size()));
        return reader.result;
    }
    out = std::move(cars[0]);
    return reader.result;
}

const char* readErrorName(ReadError error) {
    switch (error) {
        case ReadError::None: return "none";
        case ReadError::Syntax: return "syntax";
        case ReadError::NotAnObject: return "not_an_object";
        case ReadError::MissingField: return "missing_field";
        case ReadError::WrongType: return "wrong_type";
        case ReadError::UnknownValue: return "unknown_value";
        case ReadError::NotAnInteger: return "not_an_integer";
        case ReadError::OutOfRange: return "out_of_range";
        case ReadError::Empty: return "empty";
    }
    return "unknown";
}

}  // namespace revforge
