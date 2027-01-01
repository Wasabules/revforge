#pragma once

#include <memory>
#include <vector>

#include "dsp.hpp"
#include "revforge/engine_config.hpp"

namespace revforge {

/** Un tronçon de la ligne, pour la réponse : voir exhaust_line.cpp. */
struct ExhaustSection;

/**
 * Le diamètre du tube d'une ligne (m), pour `lines` lignes qui se partagent le gaz : 50 mm pour deux litres atmosphériques à 6 500 tr/min, en
 * racine du débit du régime nominal, suralimentation comprise. Au-delà de 75 mm, la place manque sous la voiture : il grossit moins vite. Un
 * rotatif et un deux-temps gardent la loi de la cylindrée seule.
 */
double exhaustPipeM(const EngineProfile& p, int lines = 1);
/** Le rayon de chaque bouche (m) : son tube, et ce que cette ligne a de plus large au bout. */
double exhaustOutletRadiusM(const EngineProfile& p);
/** La plus longue portion de tube nu de cette ligne (m), sans silencieux ni catalyseur : là où un front d'onde se raidit. */
double plainRunM(Exhaust exhaust, float scale);

/** Un tronçon de ligne vu par une onde qui la parcourt dans le temps : longueur (m), section (m²), pertes (néper/m, vers 300 Hz). */
struct LineStretch {
    double lengthM = 0.0;
    double areaM2 = 0.0;
    double lossPerM = 0.0;
};

/**
 * La même ligne que la réponse de `ExhaustLine::compute`, tronçon par tronçon, de l'entrée à la bouche : pour le cycle du deux-temps,
 * qui suit l'onde dans le temps. Les résonateurs greffés sur le côté n'y sont pas. `chambers` chambres de détente en parallèle. `mufflerSize` :
 * voir `ExhaustLine::compute`.
 * Renvoie le nombre de tronçons écrits.
 */
int lineStretches(Exhaust exhaust, float scale, double displacementM3, const ExpansionChamber& chamber, int chambers, double mufflerSize, LineStretch* out, int capacity);

/**
 * La ligne d'échappement vue comme un filtre : calculée depuis sa géométrie, par matrices de transfert
 * acoustiques (tubes, catalyseur, résonateur, silencieux, sortie à l'air libre). Tout ce qui sort du
 * collecteur la traverse, raies comme souffle : c'est elle qui donne ses résonances et ses creux au son.
 * Le calcul est long, mais n'alloue rien : à faire pendant un silence.
 */
class ExhaustLine {
public:
    static constexpr int kImpulseLength = 4096;

    explicit ExhaustLine(float sampleRate);
    ~ExhaustLine();

    /**
     * Calcule la réponse de cette ligne, pour ce diamètre de tube (m, voir `exhaustPipeM`) et cette longueur de voiture : de ce qui entre
     * (un débit en m³/s) à la dérivée du débit qui sort (m³/s²). La ligne garde ainsi son vrai niveau : une ligne
     * directe laisse tout passer, un silencieux retient 30 dB. La pression à 1 m en découle (rayonnement d'un monopôle).
     */
    /**
     * `filterResistance` : un filtre à particules après le catalyseur, de cette résistance rapportée à ρc/S du tube (voir
     * `filterLineResistance`). 0 : pas de filtre, et rien ne change. `mufflerSize` : le volume du silencieux arrière, en part de celui de
     * cette ligne ; une ligne qui n'en a pas l'ignore.
     */
    const std::vector<float>& compute(Exhaust exhaust, float scale, double pipeM, int cylinders = 4, double filterResistance = 0.0, double mufflerSize = 1.0);
    /** De même, pour la ligne d'une rangée de ce moteur : celle que le son applique, et que le site dessine. */
    const std::vector<float>& compute(const EngineProfile& p);
    /** La même, d'avance et par étapes : `begin`, puis `prepare` tant qu'il rend faux, `bins` fréquences à la fois ; `compute` finit ce qui reste. */
    void begin(const EngineProfile& p);
    bool prepare(int bins);
    /**
     * La chambre de détente : diffuseur, ventre et cône de retour par marches, puis la pointe, un petit silencieux garni et la sortie.
     * `chambers` chambres en parallèle ne font qu'un tube de `chambers` fois leur section : mêmes longueurs, donc même accord.
     */
    const std::vector<float>& computeExpansion(const ExpansionChamber& chamber, int chambers, float scale, double displacementM3);

    /** Énergie de la dernière réponse (racine de la somme des carrés) : sert à ce qui doit suivre son niveau. */
    float gain() const { return gain_; }
    /** Le prochain calcul part du même instant que celui de `o`, à une autre cadence : chacune trouverait le premier front un peu ailleurs. */
    void startWith(const ExhaustLine& o) { startS_ = o.skippedS_; }
    /** Atténuation (dB) par rapport au tube seul, moyennée dans cette bande : ce que la ligne retire. */
    double lossDb(double fromHz, double toHz) const;

    /**
     * Perte par transmission (dB) d'une chambre d'expansion seule, sans pertes : le contrôle du calcul
     * face à la formule TL = 10·log10(1 + ¼(m - 1/m)²·sin²(kL)).
     */
    static double chamberLossDb(double hz, double length, double areaRatio);
    /** La bouche du tube : module de la réflexion et correction de bout (l/a), pour ce ka. */
    static double outletReflectionMagnitude(double ka);
    static double outletEndCorrection(double ka);

private:
    /** Les tronçons d'une ligne, et où en est sa réponse. */
    struct Work;
    void beginLine(Exhaust exhaust, float scale, double pipeM, int cylinders, double filterResistance, double mufflerSize);
    void beginExpansion(const ExpansionChamber& chamber, int chambers, float scale, double displacementM3);
    const std::vector<float>& finish();
    /** Ses étapes : les chambres qui étalent l'aigu, en trois fois, puis la matrice de chaque fréquence, puis la réponse. */
    void scatterRooms();
    void flattenRooms();
    void gatherRooms();
    void transfer(int bins);
    void toTime();
    static constexpr int kFftSize = kImpulseLength * 2;
    float sr_;
    std::unique_ptr<Work> work_;
    dsp::Fft fft_;
    std::vector<float> re_, im_, impulse_;
    std::vector<float> outlet_;  // |débit de sortie / débit d'entrée| de la dernière ligne, par case de FFT
    std::vector<float> roomRe_, roomIm_;  // ce que ses chambres font de l'aigu, de même : elles l'étalent
    float gain_ = 1.0f;
    float skippedS_ = 0.0f;  // ce que la réponse laisse de côté avant son premier front (s)
    float startS_ = -1.0f;   // ce qu'on lui demande de laisser, une fois ; négatif : à elle de trouver
};

}  // namespace revforge
