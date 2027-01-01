#include "revforge/chassis.hpp"

#include "revforge/atmosphere.hpp"
#include "revforge/driveline.hpp"

#include "portable_math.hpp"

#include <cmath>

// Le châssis d'une voiture, depuis les choix de l'étude docs/vehicule.md (§ 3 à § 6, et sa synthèse). Ce qui est choisi (fréquences,
// amortissement, roulis visé, centres de roulis, débattements, masses non suspendues, pneus) l'est par carrosserie ; tout le reste
// en est calculé pour la masse, la jante et la place du moteur de la voiture. Voir « La dynamique du véhicule » dans docs/modele.md.

namespace revforge {

namespace {

constexpr double kGravity = 9.81;
constexpr double kAirDensity = 1.2;
constexpr double kDeg = portable::kPi / 180.0;

/** F_N d'un pneu : 4 kN pour le 205/60R15 de TNO, d'indice 91 (615 kg) ; une autre taille suit la charge maximale de son indice. */
constexpr double tyreLoad(double maxLoadKg) { return 4000.0 * maxLoadKg / 615.0; }

}  // namespace

void axleKinematics(AxleSpec& a, Suspension kind, bool front) {
    // Les valeurs de K&C publiées, par architecture (docs/modele.md, « La dynamique du véhicule »). Degrés par 100 N·m, par kN et
    // par degré, convertis en radians.
    constexpr double perKn = kDeg / 1000.0;
    constexpr double per100Nm = kDeg / 100.0;
    // Carrossage sous la force latérale : environ 0,2 °/kN sur les voitures de tourisme (Danielsson et González Cocaña, Chalmers 2015).
    a.lateralCamber = 0.2 * perKn;
    a.casterTrailM = 0.0;
    switch (kind) {
        case Suspension::MacPherson:
        case Suspension::DoubleWishbone:
            // Carrossage au roulis : 0,85 pour un MacPherson, 0,80 pour un double triangle (Reimpell, Stoll et Betzler, vu cité) ;
            // 0,93 mesuré sur la Hyundai X2 à MacPherson (Chen, thèse, Leeds 1997, lu).
            a.rollCamber = kind == Suspension::MacPherson ? 0.85 : 0.80;
            if (front) {
                // Élasticité de la direction volant tenu : 0,33 à 0,49 °/100 N·m par roue (Hyundai X2, K&C Michelin, Chen 1997) ; 0,40
                // à 1,6 sur des voitures de série (vu cité) ; 0,6, entre les deux (supposé). Braquage sous effort latéral : 0,02 à 0,09 °/kN sur quatre petites tractions
                // à MacPherson au banc ABD (Kawata et al. 2023 ; Ogawa et Kawata 2026). Braquage au roulis : 3,4 à 9,7 °/m de débattement en
                // ouverture sur la X2, 6,5 en moyenne, soit 0,082 °/° (4 °/m dans l'exemple du manuel MMM de Milliken). Chasse au sol : 15 à
                // 20 mm (Jacobson, Vehicle Dynamics Compendium, Chalmers 2017). Ensemble, 1,8 °/g de sous-virage : Vilela et Barbosa (2011) en
                // attribuent 1,95 à 2,24 aux élasticités de deux voitures mesurées à 3,85 et 4,03 °/g.
                a.alignSteer = 0.6 * per100Nm;
                a.lateralSteer = 0.05 * perKn;
                a.rollSteer = 0.082;
                a.casterTrailM = 0.018;
            } else {
                // Un double triangle à l'arrière : comme un multibras.
                a.alignSteer = 0.1 * per100Nm;
                a.lateralSteer = 0.105 * perKn;
                a.rollSteer = 0.023;
            }
            break;
        case Suspension::MultiLink:
            // Multibras arrière d'une berline : 0,105 °/kN et 0,023 °/° sous-vireurs (Huang et Tsai, Appl. Sci. 9, 2019) ; carrossage au
            // roulis 0,80, celui d'un double triangle (Reimpell, vu cité) ; 0,1 °/100 N·m survireur sous le moment (0 à 0,25 sur des
            // voitures de série, vu cité).
            a.rollCamber = 0.80;
            a.alignSteer = 0.1 * per100Nm;
            a.lateralSteer = 0.105 * perKn;
            a.rollSteer = 0.023;
            break;
        case Suspension::TwistBeam:
            // Essieu de torsion : carrossage au roulis 0,55 (Reimpell, vu cité) ; 0,03 °/kN sous-vireur (moyenne de K&C de série citée
            // sur un forum, source faible) ; 0,02 °/° au roulis (comme le multibras de Huang et Tsai, supposé) ; 0,1 °/100 N·m.
            a.rollCamber = 0.55;
            a.alignSteer = 0.1 * per100Nm;
            a.lateralSteer = 0.03 * perKn;
            a.rollSteer = 0.02;
            break;
        case Suspension::RigidAxle:
            // Essieu rigide : la roue reste droite par rapport au sol au roulis (Reimpell : 0) ; ni braquage ni carrossage mesurés (supposés nuls).
            a.rollCamber = 0.0;
            a.alignSteer = 0.0;
            a.lateralSteer = 0.0;
            a.rollSteer = 0.0;
            a.lateralCamber = 0.0;
            break;
    }
}

ChassisChoice chassisChoiceOf(Body body) {
    // L'amortissement hydraulique, en part du critique de la caisse, sous le coude puis au-delà. Volvo au châssis « standard dynamic »,
    // courbes fournisseur : ζ moyen 0,70 à 0,13 m/s, à l'avant comme à l'arrière, puis une pente de 0,18 à 0,20 fois celle d'avant (Albinsson
    // et Routledge, Chalmers 2013:47, fig. 12 et 14) : le coupé. Honda Civic 2007 : 0,69 à l'avant au mode de caisse, frottement compris, soit
    // 0,4 à 0,45 d'hydraulique une fois retirés ses 145 N (Bennett, Oxford Brookes 2012 ; calculé), 0,43 à l'avant et 0,5 à l'arrière sur toute
    // la bande : la compacte, 0,50. Mini Cooper, 0,55 et 0,34 (Ibicek 2012). VAZ-2110, 0,33 à 0,31 m/s (tarage d'usine, vu cité) : la
    // citadine et le fourgon, 0,45, moins cassés. Hillman Minx 1968, 0,34 d'hydraulique, sans coude franc (Watson, Aston 1970) : le coupé
    // des années 80, 0,40. Porsche 964 RS, 0,55 à 0,5 m/s, presque deux fois la Volvo (vu cité, une voiture de piste) : la supercar, 0,80
    // (supposé, entre les deux).
    // Le frottement sec, par roue : MacPherson avant 135 à 222 N (Civic, Isuzu D-Max 158, Minx 222, berlines américaines 133 à 245), essieu
    // de torsion 70 à 90 N (Civic), essieu rigide 18 à 111 N, une tige d'amortisseur seule 35 à 50 N (Stretz, TU Darmstadt 2012) ; aucun
    // chiffre de double triangle ni de fourgon (supposés).
    // Vue de côté : Acura RSX, 16 % d'anti-plongée, 59 % d'anti-soulèvement, 9 % d'anti-cabrage en traction (plans mesurés) ; voitures de
    // tourisme, 14 à 48 % et 40 à 120 % (Heißing et Ersoy, vu cité) ; Dodge Viper, 32, 23 et 30 % (vu cité).
    // Carrossage et pince : Golf −0,5°/−1,33° et 10′ par essieu, Fiesta −0,7°/−1,5°, BMW M3 E46 −1,0°/−1,75°, Porsche 991 0°/−1,5°, Corvette
    // −0,7°/−0,8° ; un essieu rigide n'en a pas ; le fourgon, supposé.
    // Les trains : MacPherson à l'avant ; à l'arrière, essieu de torsion pour la citadine, la compacte et le fourgon, multibras pour le
    // coupé et la supercar (double triangle à l'avant), essieu rigide pour le coupé des années 80 (supposé, par classe).
    // Les indices de charge des tailles supposées par l'étude sont ceux de leurs montes courantes (de mémoire, supposés) : 185/65R15
    // 88 (560 kg), 225/45R17 91 (615), 235/40R18 95 (690), 245/35R20 95 (690), 305/30R21 104 (900), 215/65R16C 109 (1030), 195/60R14
    // 86 (530).
    ChassisChoice c;
    switch (body) {
        case Body::Compact:
            c.tyreShape = TyreShape::LowProfile;
            c.trackM = 1.55;
            c.rideHzFront = 1.25;
            c.rideHzRear = 1.40;
            c.damping = 0.50;
            c.dampingHighShare = 0.25;
            c.frictionFrontN = 145.0;
            c.frictionRearN = 80.0;
            c.camberFrontDeg = -0.5;
            c.camberRearDeg = -1.33;
            c.toeRearDeg = 0.08;
            c.rollShareFront = 0.63;
            c.rollGradientDegPerG = 5.0;
            c.rollCenterFrontM = 0.08;
            c.rollCenterRearM = 0.12;
            c.bumpTravelM = 0.095;
            c.reboundTravelM = 0.105;
            c.unsprungFrontKg = 42.0;
            c.unsprungRearKg = 40.0;
            c.tyreVerticalFront = c.tyreVerticalRear = 230000.0;
            c.tyreLoadFront = c.tyreLoadRear = tyreLoad(615.0);
            c.steeringRatio = 14.5;
            c.maxRoadAngleDeg = 35.0;
            c.brakeFrontShare = 0.74;
            c.handbrakeNmAtReference = 1130.0;
            c.referenceMassKg = 1450.0;
            c.liftFront = 0.08;
            c.liftRear = 0.12;
            break;
        case Body::Coupe:
            c.tyreShape = TyreShape::LowProfile;
            c.trackM = 1.60;
            c.rideHzFront = 1.45;
            c.rideHzRear = 1.60;
            c.damping = 0.70;
            c.dampingHighShare = 0.20;
            c.frictionFrontN = 140.0;
            c.frictionRearN = 80.0;
            c.antiDive = 0.25;
            c.antiLift = 0.45;
            c.antiLiftDrive = 0.0;
            c.antiSquat = 0.30;
            c.camberFrontDeg = -1.0;
            c.camberRearDeg = -1.75;
            c.toeRearDeg = 0.10;
            c.rollShareFront = 0.57;
            c.rollGradientDegPerG = 3.5;
            c.rollCenterFrontM = 0.06;
            c.rollCenterRearM = 0.10;
            c.bumpTravelM = 0.075;
            c.reboundTravelM = 0.085;
            c.bumpStopEngageM = 0.020;
            c.unsprungFrontKg = 45.0;
            c.unsprungRearKg = 45.0;
            c.tyreVerticalFront = c.tyreVerticalRear = 250000.0;
            c.tyreLoadFront = c.tyreLoadRear = tyreLoad(690.0);
            c.grade = TyreGrade::Sport;
            c.steeringRatio = 14.0;
            c.maxRoadAngleDeg = 34.0;
            c.ackermann = 0.4;
            c.brakeFrontShare = 0.68;
            c.handbrakeNmAtReference = 1110.0;
            c.referenceMassKg = 1500.0;
            c.liftFront = 0.12;
            c.liftRear = 0.08;
            c.rearSuspension = Suspension::MultiLink;
            break;
        // Une sportive d'un litre (`motorcycleSpecOf`), de mémoire : 30 à 35 mm d'enfoncement sous le pilote, 120 mm de débattement ; une roue avant et ses
        // fourreaux font 17 kg, l'arrière et son bras 21 ; les masses non suspendues sont ici celles de la roue entière. La demi-voie est nulle.
        case Body::Motorcycle:
            c.trackM = 0.0;
            c.rideHzFront = 2.1;
            c.rideHzRear = 2.2;
            c.damping = 0.55;
            c.dampingHighShare = 0.45;
            c.frictionFrontN = 60.0;
            c.frictionRearN = 40.0;
            c.antiDive = 0.0;
            c.antiLift = 0.10;
            c.antiSquat = 1.0;
            c.bumpTravelM = 0.085;
            c.reboundTravelM = 0.040;
            c.bumpStopEngageM = 0.020;
            c.unsprungFrontKg = 17.0;
            c.unsprungRearKg = 21.0;
            c.tyreVerticalFront = 150000.0;
            c.tyreVerticalRear = 165000.0;
            c.tyreLoadFront = c.tyreLoadRear = 1500.0;
            // Les rayons de giration de la moto et de son pilote (m) : roulis, tangage, lacet (de mémoire : 19, 40 et 27 kg·m²).
            c.inertiaShares = {0.28, 0.40, 0.33};
            c.grade = TyreGrade::Sport;
            c.brakeFrontShare = 0.82;
            c.brakeGrip = 1.05;
            c.handbrakeNmAtReference = 330.0;
            c.referenceMassKg = 278.0;
            c.liftFront = 0.0;
            c.liftRear = 0.0;
            break;
        // Un scooter de 50 cm³ (`motorcycleSpecOf`) : des ressorts courts et plutôt raides, le bloc entier sur le bras oscillant, deux petits tambours qui ne
        // bloquent pas, et pas d'antiblocage. Des ordres de grandeur supposés, sauf l'empattement, la masse et les pneus (« Le scooter », docs/modele.md).
        case Body::Scooter:
            c.trackM = 0.0;
            c.rideHzFront = 2.2;
            c.rideHzRear = 2.4;
            c.damping = 0.45;
            c.dampingHighShare = 0.5;
            c.frictionFrontN = 40.0;
            c.frictionRearN = 40.0;
            c.antiDive = 0.0;
            c.antiLift = 0.10;
            c.antiSquat = 1.0;
            c.bumpTravelM = 0.045;
            c.reboundTravelM = 0.030;
            c.bumpStopEngageM = 0.015;
            c.unsprungFrontKg = 9.0;
            c.unsprungRearKg = 27.0;
            c.tyreVerticalFront = 105000.0;
            c.tyreVerticalRear = 115000.0;
            c.tyreLoadFront = c.tyreLoadRear = 850.0;
            c.inertiaShares = {0.28, 0.38, 0.32};
            c.grade = TyreGrade::Touring;
            c.brakeFrontShare = 0.62;
            c.brakeGrip = 0.70;
            c.handbrakeNmAtReference = 90.0;
            c.referenceMassKg = 149.0;
            c.abs = false;
            c.liftFront = 0.0;
            c.liftRear = 0.0;
            break;
        // Une monoplace : presque pas de débattement, des ressorts qui tiennent plusieurs fois son poids quand les ailerons appuient, des roues
        // légères, un volant court (de mémoire : 4 à 5 Hz de caisse, 25 à 30 mm de débattement ; les masses des roues de 18 pouces publiées par la FIA,
        // 9,5 et 11,5 kg, plus le moyeu et le frein, supposés). La portance est celle de `BodySpec::downforceArea`, 45 % sur l'avant (TU München).
        case Body::Formula:
            c.tyreShape = TyreShape::Racing;
            c.trackM = 1.60;
            c.rideHzFront = 4.6;
            c.rideHzRear = 4.0;
            c.damping = 0.60;
            c.dampingHighShare = 0.45;
            c.frictionFrontN = 40.0;
            c.frictionRearN = 40.0;
            c.antiDive = 0.30;
            c.antiLift = 0.20;
            c.antiLiftDrive = 0.0;
            c.antiSquat = 0.40;
            c.camberFrontDeg = -2.8;
            c.camberRearDeg = -1.5;
            c.toeFrontDeg = -0.05;
            c.toeRearDeg = 0.10;
            c.rollShareFront = 0.56;
            c.rollGradientDegPerG = 0.35;
            c.rollCenterFrontM = 0.02;
            c.rollCenterRearM = 0.05;
            c.bumpTravelM = 0.045;
            c.reboundTravelM = 0.030;
            c.bumpStopEngageM = 0.015;
            c.unsprungFrontKg = 21.0;
            c.unsprungRearKg = 26.0;
            c.tyreVerticalFront = 260000.0;
            c.tyreVerticalRear = 280000.0;
            c.inertiaShares = {0.40, 0.42, 0.44};
            // La charge où `TyreShape::Racing` est lu ; l'arrière, plus large, tient 1,18 fois plus (1,95 face à 1,65 en long, TU München).
            c.tyreLoadFront = 5000.0;
            c.tyreLoadRear = 5000.0;
            c.tyreRearGrip = 1.18;
            c.grade = TyreGrade::Slick;
            c.steeringRatio = 11.0;
            c.maxRoadAngleDeg = 22.0;
            c.ackermann = 0.0;
            c.brakeFrontShare = 0.57;
            c.brakeGrip = 3.2;
            c.handbrakeNmAtReference = 900.0;
            c.referenceMassKg = 800.0;
            c.abs = false;
            c.liftFront = -0.45 * bodySpec(Body::Formula).downforceArea;
            c.liftRear = -0.55 * bodySpec(Body::Formula).downforceArea;
            c.frontSuspension = Suspension::DoubleWishbone;
            c.rearSuspension = Suspension::DoubleWishbone;
            break;
        case Body::Supercar:
            c.tyreShape = TyreShape::LowProfile;
            c.trackM = 1.70;
            c.rideHzFront = 1.70;
            c.rideHzRear = 1.85;
            c.damping = 0.80;
            c.dampingHighShare = 0.20;
            c.frictionFrontN = 90.0;
            c.frictionRearN = 90.0;
            c.antiDive = 0.32;
            c.antiLift = 0.23;
            c.antiLiftDrive = 0.0;
            c.antiSquat = 0.30;
            c.camberFrontDeg = -0.7;
            c.camberRearDeg = -1.5;
            c.toeRearDeg = 0.08;
            c.rollShareFront = 0.48;
            c.rollGradientDegPerG = 2.0;
            c.rollCenterFrontM = 0.05;
            c.rollCenterRearM = 0.08;
            c.bumpTravelM = 0.060;
            c.reboundTravelM = 0.070;
            c.bumpStopEngageM = 0.020;
            c.unsprungFrontKg = 50.0;
            c.unsprungRearKg = 55.0;
            c.tyreVerticalFront = 280000.0;
            c.tyreVerticalRear = 300000.0;
            c.inertiaShares = {0.58, 0.88, 0.96};
            c.tyreLoadFront = tyreLoad(690.0);
            c.tyreLoadRear = tyreLoad(900.0);
            c.grade = TyreGrade::Sport;
            c.steeringRatio = 13.0;
            c.maxRoadAngleDeg = 31.0;
            c.ackermann = 0.2;
            c.brakeFrontShare = 0.58;
            c.brakeGrip = 1.2;
            c.handbrakeNmAtReference = 1200.0;
            c.referenceMassKg = 1600.0;
            c.liftFront = -0.15;
            c.liftRear = -0.25;
            c.frontSuspension = Suspension::DoubleWishbone;
            c.rearSuspension = Suspension::MultiLink;
            break;
        case Body::Van:
            c.trackM = 1.65;
            c.rideHzFront = 1.10;
            c.rideHzRear = 1.30;
            c.damping = 0.45;
            c.frictionFrontN = 200.0;
            c.frictionRearN = 120.0;
            c.camberFrontDeg = -0.5;
            c.camberRearDeg = -1.0;
            c.rollShareFront = 0.62;
            c.rollGradientDegPerG = 7.0;
            c.rollCenterFrontM = 0.10;
            c.rollCenterRearM = 0.20;
            c.bumpTravelM = 0.110;
            c.reboundTravelM = 0.120;
            c.bumpStopEngageM = 0.030;
            c.unsprungFrontKg = 60.0;
            c.unsprungRearKg = 65.0;
            c.tyreVerticalFront = c.tyreVerticalRear = 300000.0;
            c.inertiaShares = {0.759, 0.947, 0.990};
            c.tyreLoadFront = c.tyreLoadRear = tyreLoad(1030.0);
            c.steeringRatio = 17.0;
            c.maxRoadAngleDeg = 40.0;
            c.brakeFrontShare = 0.72;
            c.handbrakeNmAtReference = 2240.0;
            c.referenceMassKg = 1950.0;
            c.liftFront = 0.10;
            c.liftRear = 0.10;
            break;
        case Body::Retro:
            c.tyreShape = TyreShape::Tno;
            c.trackM = 1.40;
            c.rideHzFront = 1.10;
            c.rideHzRear = 1.25;
            c.damping = 0.40;
            c.dampingHighShare = 0.50;
            c.frictionFrontN = 180.0;
            c.frictionRearN = 100.0;
            c.antiDive = 0.15;
            c.antiLift = 0.40;
            c.antiLiftDrive = 0.0;
            c.camberFrontDeg = 0.0;
            c.camberRearDeg = 0.0;
            c.toeRearDeg = 0.0;
            c.rollShareFront = 0.58;
            c.rollGradientDegPerG = 5.5;
            c.rollCenterFrontM = 0.10;
            c.rollCenterRearM = 0.15;
            c.unsprungFrontKg = 33.0;
            c.unsprungRearKg = 32.0;
            c.tyreVerticalFront = c.tyreVerticalRear = 190000.0;
            c.tyreLoadFront = c.tyreLoadRear = tyreLoad(530.0);
            c.steeringRatio = 16.0;
            c.maxRoadAngleDeg = 35.0;
            c.brakeFrontShare = 0.70;
            c.handbrakeNmAtReference = 740.0;
            c.referenceMassKg = 1100.0;
            c.abs = false;
            c.liftFront = 0.20;
            c.liftRear = 0.10;
            c.rearSuspension = Suspension::RigidAxle;
            break;
        // Une berline familiale des années 90, réglée pour le confort : des ressorts souples et un long débattement. Les voies, l'empattement, la masse et
        // les pneus sont publiés ; le reste est supposé, entre la citadine et la compacte (« La berline des années 90 », docs/modele.md).
        case Body::Sedan:
            c.trackM = 1.485;
            c.rideHzFront = 1.05;
            c.rideHzRear = 1.15;
            c.damping = 0.42;
            c.dampingHighShare = 0.35;
            c.frictionFrontN = 110.0;
            c.frictionRearN = 70.0;
            c.antiDive = 0.25;
            c.antiLift = 0.55;
            c.rollShareFront = 0.64;
            c.rollGradientDegPerG = 5.8;
            c.rollCenterFrontM = 0.07;
            c.rollCenterRearM = 0.12;
            c.bumpTravelM = 0.100;
            c.reboundTravelM = 0.110;
            c.unsprungFrontKg = 40.0;
            c.unsprungRearKg = 36.0;
            c.tyreVerticalFront = c.tyreVerticalRear = 205000.0;
            c.tyreLoadFront = c.tyreLoadRear = tyreLoad(615.0);
            c.steeringRatio = 15.5;
            c.maxRoadAngleDeg = 37.0;
            c.brakeFrontShare = 0.75;
            c.handbrakeNmAtReference = 1030.0;
            c.referenceMassKg = 1300.0;
            c.liftFront = 0.08;
            c.liftRear = 0.11;
            break;
        case Body::City:
            c.tyreLoadFront = c.tyreLoadRear = tyreLoad(560.0);
            break;
    }
    return c;
}

ChassisSpec chassisSpecOf(const Powertrain& p) {
    // Les pneus de la voiture, s'ils sont choisis ; sinon ceux que sa carrosserie monte d'ordinaire.
    return chassisSpecOf(p, p.car.tyre != TyreGrade::Touring ? p.car.tyre : chassisChoiceOf(p.car.body).grade);
}

ChassisSpec chassisSpecOf(const Powertrain& p, TyreGrade grade) {
    ChassisChoice c = chassisChoiceOf(p.car.body);
    c.grade = grade;
    return chassisSpecOf(p, c);
}

namespace {

/**
 * Un essieu de deux-roues : sa roue entière. Le ressort et l'amortisseur sont comptés le long de l'axe où elle coulisse (`along`, le cosinus de
 * la chasse à l'avant) : c'est ce que portent les tubes d'une fourche.
 */
/** La portance d'un essieu (m²) : celle de la carrosserie, ou l'appui réglé, réparti comme ses ailerons, sinon comme le poids : l'équilibre reste le même. */
double liftAreaOf(const CarConfig& car, const ChassisChoice& c, bool front) {
    const double own = front ? c.liftFront : c.liftRear;
    if (!(car.downforceArea > 0.0f)) return own;
    const double wings = c.liftFront + c.liftRear;
    const double share = bodySpec(car.body).downforceArea > 0.0 ? c.liftFront / wings : frontShareOf(car);
    return -static_cast<double>(car.downforceArea) * (front ? share : 1.0 - share);
}

void motorcycleAxle(AxleSpec& axle, const ChassisSpec& s, const ChassisChoice& c, bool front, double along) {
    const double grip = tyreGradeGrip(c.grade == TyreGrade::Drag ? TyreGrade::SemiSlick : c.grade);
    axle.halfTrackM = 0.0;
    axle.unsprungKg = front ? c.unsprungFrontKg : c.unsprungRearKg;
    axle.staticLoadN = s.massKg * kGravity * (front ? s.frontShare : 1.0 - s.frontShare);
    axle.springPreloadN = (axle.staticLoadN - axle.unsprungKg * kGravity) * along;
    axle.rideHz = front ? c.rideHzFront : c.rideHzRear;
    const double corner = axle.springPreloadN / kGravity;
    const double omega = 2.0 * portable::kPi * axle.rideHz;
    axle.springNPerM = omega * omega * corner;
    const double base = c.damping * 2.0 * std::sqrt(axle.springNPerM * corner);
    constexpr double kReboundOverBump = 1.8;
    axle.bumpDamping = base * 2.0 / (1.0 + kReboundOverBump);
    axle.reboundDamping = base * 2.0 * kReboundOverBump / (1.0 + kReboundOverBump);
    axle.bumpDampingHigh = axle.bumpDamping * c.dampingHighShare;
    axle.reboundDampingHigh = axle.reboundDamping * c.dampingHighShare;
    axle.bumpTravelM = c.bumpTravelM;
    axle.reboundTravelM = c.reboundTravelM;
    axle.bumpStopEngageM = c.bumpStopEngageM;
    axle.frictionN = front ? c.frictionFrontN : c.frictionRearN;
    // Un pneu de moto, par newton (de mémoire, Cossalter, § 2) : en travers, une rigidité de dérive de 12 à 20 par radian et une rigidité de carrossage
    // proche de 1, d'où une moto qui tourne penchée, presque sans dérive. Son sommet, un peu au-dessus de celui d'une voiture.
    TmeasySpec& t = axle.tyre;
    t = TmeasySpec{};
    t.x[0] = {24.0, 0.11, 1.16, 0.50, 0.86};
    t.x[1] = {24.0, 0.11, 1.10, 0.50, 0.82};
    t.y[0] = {16.0, 0.13, 1.16, 0.90, 0.88};
    t.y[1] = {14.0, 0.15, 1.10, 0.95, 0.84};
    t.camberPerLoad = 0.95;
    t.carcassX = 130000.0;
    t.dampingX = 400.0;
    t.carcassY = 110000.0;
    t.dampingY = 200.0;
    t.nominalLoadN = front ? c.tyreLoadFront : c.tyreLoadRear;
    t.verticalNPerM = front ? c.tyreVerticalFront : c.tyreVerticalRear;
    t.verticalNsPerM = 250.0;
    t.grip = grip;
    t.radiusM = s.wheelRadiusM + axle.staticLoadN / t.verticalNPerM / 3.0;
    const double brakes = 1.3 * c.brakeGrip * s.massKg * kGravity * s.wheelRadiusM;
    axle.brakeMaxNm = (front ? c.brakeFrontShare : 1.0 - c.brakeFrontShare) * brakes;
    const double perG = s.cgHeightM / s.wheelbaseM;
    axle.brakeTan = front ? 0.0 : c.antiLift * perG / (1.0 - c.brakeFrontShare);
    axle.driveTan = front ? 0.0 : c.antiSquat * perG;
}

/** Une moto : deux roues dans le même plan, la fourche inclinée, le pilote dessus (motorcycle.hpp). Sa masse et son centre de gravité le comptent. */
ChassisSpec motorcycleSpecOf(const Powertrain& p, const ChassisChoice& c) {
    const CarConfig& car = p.car;
    const BodySpec& body = bodySpec(car.body);
    ChassisSpec s;
    s.body = car.body;
    s.moto = MotorcycleSpec{};
    s.moto.fitted = true;
    if (car.body == Body::Scooter) {
        // Une chasse de 26,5° et 8 cm au sol, des pneus de 80 mm, un guidon léger et sans amortisseur, un marchepied qui touche à 40°.
        s.moto.rake = 0.4625;
        s.moto.forkOffsetM = 0.018;
        s.moto.crownFrontM = s.moto.crownRearM = 0.040;
        s.moto.steerInertia = 0.12;
        s.moto.steerDamping = 2.0;
        s.moto.maxSteer = 0.70;
        s.moto.wheelInertiaFront = 0.07;
        s.moto.wheelInertiaRear = body.wheelInertia;
        s.moto.clearance = 0.70;
        // Le pilote est assis droit, les pieds devant lui : il se décale à peine. La moitié du poids d'une sportive et une chasse plus courte demandent
        // quatre fois moins au guidon : son geste est plus léger d'autant, sans quoi la roue avant répond trop tard et le scooter se couche.
        s.moto.hangM = 0.05;
        s.moto.slideM = 0.05;
        s.moto.leanRate = 4.0;
        s.moto.maxRollRate = 1.0;
        s.moto.maxRollAccel = 4.0;
        s.moto.barMaxNm = 40.0;
        s.moto.armDamping = 8.0;
        s.moto.footM = 0.30;
        s.moto.footMaxN = 900.0;
    }
    s.massKg = static_cast<double>(car.massKg);
    s.wheelbaseM = body.wheelbaseM;
    s.cgHeightM = body.cgHeightM;
    s.frontShare = frontShareOf(car);
    s.wheelRadiusM = wheelRadiusM(car);
    const double m = s.massKg, r = s.wheelRadiusM;
    const double mf = c.unsprungFrontKg, mr = c.unsprungRearKg;
    s.sprungKg = m - mf - mr;
    const double xf = s.wheelbaseM * (1.0 - s.frontShare), xr = -s.wheelbaseM * s.frontShare;
    const double xs = -(mf * xf + mr * xr) / s.sprungKg;
    s.sprungCgHeightM = (m * s.cgHeightM - (mf + mr) * r) / s.sprungKg;
    s.inertia = {s.sprungKg * c.inertiaShares.x * c.inertiaShares.x, s.sprungKg * c.inertiaShares.y * c.inertiaShares.y, s.sprungKg * c.inertiaShares.z * c.inertiaShares.z};
    s.front.xM = xf - xs;
    s.rear.xM = xr - xs;
    motorcycleAxle(s.front, s, c, true, portable::cos(s.moto.rake));
    motorcycleAxle(s.rear, s, c, false, 1.0);
    s.front.liftArea = liftAreaOf(p.car, c, true);
    s.rear.liftArea = liftAreaOf(p.car, c, false);
    // Pas de volant : la commande est une inclinaison (`Vehicle::twoWheels`), sans démultiplication.
    s.steering.ratio = 1.0;
    s.steering.maxRoadAngle = s.moto.maxSteer;
    s.steering.ackermann = 0.0;
    s.steering.assist = false;
    s.steering.frictionNm = 0.0;
    s.brakes.handbrakeNm = c.handbrakeNmAtReference * m / c.referenceMassKg;
    s.brakes.riseSeconds = 0.20;
    s.brakes.abs = c.abs;
    s.dragArea = dragAreaOf(p.car);
    s.pressureHeightM = 0.62;
    s.airDensity = kAirDensity * airDensityRatioOf(p.engine);
    // Chaque roue est deux moitiés jumelles pour la transmission.
    for (int i = 0; i < 4; ++i) s.wheelInertia[i] = 0.5 * (i < 2 ? s.moto.wheelInertiaFront : s.moto.wheelInertiaRear);
    return s;
}

}  // namespace

ChassisSpec chassisSpecOf(const Powertrain& p, const ChassisChoice& c) {
    if (bodySpec(p.car.body).open.twoWheels) return motorcycleSpecOf(p, c);
    const CarConfig& car = p.car;
    const BodySpec& body = bodySpec(car.body);
    ChassisSpec s;
    s.body = car.body;
    s.massKg = static_cast<double>(car.massKg);
    s.wheelbaseM = body.wheelbaseM;
    s.cgHeightM = body.cgHeightM;
    s.frontShare = frontShareOf(car);
    s.wheelRadiusM = wheelRadiusM(car);
    const double m = s.massKg;
    const double L = s.wheelbaseM;
    const double r = s.wheelRadiusM;
    const double half = 0.5 * c.trackM;

    // Les masses : la caisse suspendue est la voiture moins ses quatre coins, centrés au centre des roues.
    const double mf = c.unsprungFrontKg, mr = c.unsprungRearKg;
    s.sprungKg = m - 2.0 * (mf + mr);
    const double ms = s.sprungKg;
    // Depuis le centre de gravité de la voiture : l'essieu avant à L·(1 − ψ), l'arrière à −L·ψ.
    const double xf = L * (1.0 - s.frontShare);
    const double xr = -L * s.frontShare;
    const double xs = -(2.0 * mf * xf + 2.0 * mr * xr) / ms;
    s.sprungCgHeightM = (m * s.cgHeightM - 2.0 * (mf + mr) * r) / ms;
    const double zs = s.sprungCgHeightM - s.cgHeightM;

    // Les inerties de la voiture complète (NHTSA, Heydinger et al. 1999), puis celles de la caisse suspendue autour de son centre de
    // gravité : on retire les coins, puis le décalage du centre de gravité suspendu.
    const double ixx = c.inertiaShares.x * m * half * half;
    const double iyy = c.inertiaShares.y * m * 0.25 * L * L;
    const double izz = c.inertiaShares.z * m * 0.25 * L * L;
    const double zc = r - s.cgHeightM;
    const double cornerY2 = half * half;
    const double cornerZ2 = zc * zc;
    s.inertia.x = ixx - 2.0 * (mf + mr) * (cornerY2 + cornerZ2) - ms * zs * zs;
    s.inertia.y = iyy - 2.0 * mf * (xf * xf + cornerZ2) - 2.0 * mr * (xr * xr + cornerZ2) - ms * (xs * xs + zs * zs);
    s.inertia.z = izz - 2.0 * mf * (xf * xf + cornerY2) - 2.0 * mr * (xr * xr + cornerY2) - ms * xs * xs;

    // Un pneu de dragster a des flancs souples : en travers, il ne tient pas mieux qu'un semi-slick (supposé). Le reste ne vaut qu'en long.
    const double grip = c.grade == TyreGrade::Drag ? tyreGradeGrip(TyreGrade::SemiSlick) : tyreGradeGrip(c.grade);
    const double along = tyreGradeGrip(c.grade) / grip;
    const double brakeTotal = 1.3 * c.brakeGrip * m * kGravity * r;
    for (int a = 0; a < 2; ++a) {
        const bool front = a == 0;
        AxleSpec& axle = front ? s.front : s.rear;
        axle.xM = (front ? xf : xr) - xs;
        axle.halfTrackM = half;
        axle.unsprungKg = front ? mf : mr;
        axle.staticLoadN = 0.5 * m * kGravity * (front ? s.frontShare : 1.0 - s.frontShare);
        axle.springPreloadN = axle.staticLoadN - axle.unsprungKg * kGravity;
        axle.rideHz = front ? c.rideHzFront : c.rideHzRear;
        // La raideur à la roue que donne la fréquence de caisse, sans le pneu (OptimumG) : K = 4π²·f²·m_s.
        const double cornerMass = axle.springPreloadN / kGravity;
        const double omega = 2.0 * portable::kPi * axle.rideHz;
        axle.springNPerM = omega * omega * cornerMass;
        // L'amortisseur : la détente et la compression de même moyenne, dans un rapport de 1,9 à l'avant et 2,7 à l'arrière (Volvo).
        const double base = c.damping * 2.0 * std::sqrt(axle.springNPerM * cornerMass);
        const double ratio = front ? 1.9 : 2.7;
        axle.bumpDamping = base * 2.0 / (1.0 + ratio);
        axle.reboundDamping = base * 2.0 * ratio / (1.0 + ratio);
        axle.bumpDampingHigh = axle.bumpDamping * c.dampingHighShare;
        axle.reboundDampingHigh = axle.reboundDamping * c.dampingHighShare;
        axle.rollCenterM = front ? c.rollCenterFrontM : c.rollCenterRearM;
        axle.bumpTravelM = c.bumpTravelM;
        axle.reboundTravelM = c.reboundTravelM;
        axle.bumpStopEngageM = c.bumpStopEngageM;
        axle.tyre = TmeasySpec{};
        setTyreShape(axle.tyre, c.tyreShape);
        axle.tyre.nominalLoadN = front ? c.tyreLoadFront : c.tyreLoadRear;
        axle.tyre.verticalNPerM = front ? c.tyreVerticalFront : c.tyreVerticalRear;
        axle.tyre.grip = front ? grip : grip * c.tyreRearGrip;
        if (c.grade == TyreGrade::Drag) {
            for (TmeasyCurve& x : axle.tyre.x) {
                x.peakSlip *= along;
                x.peak *= along;
                x.slide *= along;
            }
        }
        // Le rayon libre : le rayon de roulement, plus le tiers de l'écrasement statique (Rill : r_D ≈ ⅔·r₀ + ⅓·r_S ; de mémoire).
        axle.tyre.radiusM = r + axle.staticLoadN / axle.tyre.verticalNPerM / 3.0;
        axle.brakeMaxNm = 0.5 * (front ? c.brakeFrontShare : 1.0 - c.brakeFrontShare) * brakeTotal;
        axle.liftArea = liftAreaOf(car, c, front);
        axle.frictionN = front ? c.frictionFrontN : c.frictionRearN;
        axle.staticCamber = (front ? c.camberFrontDeg : c.camberRearDeg) * kDeg;
        axle.staticToe = (front ? c.toeFrontDeg : c.toeRearDeg) * kDeg;
        // Les chemins vus de côté que donnent ces parts : tan θ = part·h/(L·part de l'essieu dans le freinage), et part·h/L en traction.
        const double perG = s.cgHeightM / L;
        axle.brakeTan = front ? c.antiDive * perG / c.brakeFrontShare : c.antiLift * perG / (1.0 - c.brakeFrontShare);
        axle.driveTan = front ? c.antiLiftDrive * perG : c.antiSquat * perG;
        axleKinematics(axle, front ? c.frontSuspension : c.rearSuspension, front);
    }
    // Les barres : ce qui manque aux ressorts pour le gradient de roulis et la part avant visés (OptimumG, partie 2). Le gradient visé
    // est celui d'une voiture mesurée, caisse par rapport au sol : il compte aussi les pneus, en série avec la suspension, et le
    // moment de la pesanteur sur le centre de gravité déplacé par le roulis, m_s·g·h'·φ. L'étude les néglige (ses barres de 13,3 et
    // 1,6 kN·m/rad sur la citadine donnent 7,5 °/g au lieu de 6) ; ici, la raideur totale K vérifie m_s·g·h'/(K − m_s·g·h') = gradient.
    const double frontFromCg = s.front.xM;
    const double axisHeight = s.front.rollCenterM + (s.rear.rollCenterM - s.front.rollCenterM) * frontFromCg / L;
    const double overturn = ms * kGravity * (s.sprungCgHeightM - axisHeight);
    const double total = overturn * (1.0 / (c.rollGradientDegPerG * kDeg) + 1.0);
    for (int a = 0; a < 2; ++a) {
        AxleSpec& axle = a == 0 ? s.front : s.rear;
        const double share = a == 0 ? c.rollShareFront : 1.0 - c.rollShareFront;
        const double springs = axle.springNPerM * c.trackM * c.trackM / 2.0;
        const double tyres = axle.tyre.verticalNPerM * c.trackM * c.trackM / 2.0;
        const double wanted = share * total;
        // La suspension en série avec les pneus : 1/K_essieu = 1/K_suspension + 1/K_pneus.
        const double suspension = wanted < 0.95 * tyres ? 1.0 / (1.0 / wanted - 1.0 / tyres) : 20.0 * tyres;
        axle.antiRollNmPerRad = std::fmax(suspension - springs, 0.0);
    }

    s.steering.ratio = c.steeringRatio;
    s.steering.maxRoadAngle = c.maxRoadAngleDeg * kDeg;
    s.steering.ackermann = c.ackermann;

    s.brakes.handbrakeNm = c.handbrakeNmAtReference * m / c.referenceMassKg;
    s.brakes.abs = c.abs;

    s.dragArea = dragAreaOf(p.car);
    s.pressureHeightM = 0.5 * static_cast<double>(body.heightM);
    s.airDensity = kAirDensity * airDensityRatioOf(p.engine);
    const DrivelineSpec line = drivelineSpecOf(p);
    for (int i = 0; i < 4; ++i) s.wheelInertia[i] = line.inertia[static_cast<std::size_t>(i)];
    return s;
}

double rollGradientDegPerG(const ChassisSpec& s) {
    double stiffness = 0.0;
    for (int a = 0; a < 2; ++a) {
        const AxleSpec& axle = a == 0 ? s.front : s.rear;
        const double track = 2.0 * axle.halfTrackM;
        const double suspension = axle.springNPerM * track * track / 2.0 + axle.antiRollNmPerRad;
        const double tyres = axle.tyre.verticalNPerM * track * track / 2.0;
        stiffness += 1.0 / (1.0 / suspension + 1.0 / tyres);
    }
    const double axisHeight = s.front.rollCenterM + (s.rear.rollCenterM - s.front.rollCenterM) * s.front.xM / s.wheelbaseM;
    const double overturn = s.sprungKg * kGravity * (s.sprungCgHeightM - axisHeight);
    return overturn / (stiffness - overturn) / kDeg;
}

double turningCircleM(const ChassisSpec& s) {
    // La roue intérieure au braquage maximal ; la roue extérieure, en partie d'Ackermann, trace le cercle : 2·L/sin δ_ext.
    const double L = s.wheelbaseM;
    const double half = s.front.halfTrackM;
    const double target = s.steering.maxRoadAngle;
    double low = 0.0, high = target;
    double outer = target;
    for (int i = 0; i < 60; ++i) {
        const double mid = 0.5 * (low + high);
        const double radius = L / portable::tan(mid);
        const double innerAck = portable::atan(L / (radius - half));
        const double outerAck = portable::atan(L / (radius + half));
        const double inner = mid + s.steering.ackermann * (innerAck - mid);
        outer = mid + s.steering.ackermann * (outerAck - mid);
        (inner < target ? low : high) = mid;
    }
    return 2.0 * L / portable::sin(outer);
}

}  // namespace revforge
