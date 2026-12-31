#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace revforge {

struct EngineProfile;

/**
 * Une soupape de décharge à l'air libre : le gaz qui contourne la turbine sort par son propre bout de tube, sans revenir dans la ligne ni
 * passer par un silencieux. Voir « La soupape de décharge à l'air libre » dans docs/modele.md.
 *
 * Il reçoit les bouffées du collecteur, avant la turbine. Le tube les fait résonner, son embouchure rayonne leur débit, et le jet souffle, d'autant plus
 * fort qu'il approche la vitesse du son. Rien ne tourne, et rien n'est tiré, tant que la soupape est fermée.
 */
class OpenGate {
public:
    explicit OpenGate(float sampleRate);

    /** Le tube de ce moteur : à la taille du débit qu'il décharge au régime nominal. */
    void setProfile(const EngineProfile& p);
    /** Tube vide. */
    void clear();
    /** Un échantillon : ce qui passe la soupape (m³/s de gaz chaud, à la pression de l'air). Rend la pression à 1 m (Pa). */
    float sample(float flow);
    /** Le diamètre du tube (m). */
    float pipeM() const { return pipeM_; }

private:
    static constexpr std::size_t kSlots = 256;

    float random();
    float read(const std::array<float, kSlots>& line) const;

    float sr_;
    std::uint32_t rng_ = 0x2C9277B5u;
    float pipeM_ = 0.045f, area_ = 0.0016f, impedance_ = 1.0f;
    float delay_ = 30.0f;
    std::array<float, kSlots> ahead_{}, back_{};
    std::size_t at_ = 0;
    int quiet_ = 0;             // échantillons depuis la dernière bouffée
    float mouthCoef_ = 0.5f, mouth_ = 0.0f, gone_ = 0.0f;
    float low_ = 0.0f, lower_ = 0.0f;
};

}  // namespace revforge
