#include "revforge/car.hpp"

#include <new>

namespace revforge {

namespace {

/** `render` découpe le bloc : le son reçoit un état rejoint au moins tous les 128 échantillons, comme le site. */
constexpr int kRenderSlice = 128;

}  // namespace

Car::Car(int sampleRate) : sampleRate_(static_cast<float>(sampleRate)) {
    // Comme `rf_init` : la voiture par défaut, sans profil donné au son tant qu'on ne l'a pas configurée.
    if (sampleRate > 0) {
        sound_ = std::make_unique<EngineSound>(sampleRate);
        sound_->setVolume(0.7f);
    }
    powertrain_.engine.memo.memo = memo_.get();
    model_ = std::make_unique<DrivingModel>(powertrain_, memo_.get());
    model_->halt();
}

Car::Car(const Powertrain& powertrain, int sampleRate) : Car(sampleRate) { setPowertrain(powertrain); }

Car::~Car() = default;

void Car::applyPowertrain() {
    powertrain_.engine.memo.memo = memo_.get();
    profile_ = powertrain_.profile();
    if (sound_) sound_->setProfile(profile_);
    model_->setPowertrain(powertrain_);
    ++generation_;
}

void Car::setPowertrain(const Powertrain& powertrain) {
    powertrain_ = powertrain;
    applyPowertrain();
}

void Car::rebuildModel() {
    // La même voiture repart à l'arrêt, mais son moteur garde ses températures : il ne redevient pas froid pour autant.
    const ThermalNetwork kept = model_->thermal();
    const BatteryState battery = model_->start().battery();
    model_->~DrivingModel();
    new (model_.get()) DrivingModel(powertrain_, memo_.get());
    model_->carryThermal(kept);
    model_->carryBattery(battery);
    // Le pilote automatique ne sait conduire qu'une automatique : le choix de la manuelle attend qu'on reprenne le volant.
    model_->setManual(manualGearbox_ && driver_ != Driver::Autopilot);
    model_->setClutchAssist(clutchAssist_);
    model_->setClutchFoot(clutchFoot_);
    model_->setShiftMode(shiftMode_);
    model_->setDriveScenario(scenario_);
}

void Car::setDriver(Driver driver) {
    if (driver == driver_) return;
    const bool rebuild = driver == Driver::Autopilot || driver_ == Driver::Autopilot;
    // Les roues d'un hôte : branchées en y entrant, rendues au modèle interne en en sortant, à la vitesse de l'hôte.
    if (driver_ == Driver::ExternalWheels) model_->detachWheels();
    driver_ = driver;
    if (rebuild) rebuildModel();
    if (driver_ == Driver::ExternalWheels) model_->attachWheels(wheelLink_);
}

void Car::setWheelLink(WheelLink link) {
    wheelLink_ = link;
    if (driver_ == Driver::ExternalWheels) model_->attachWheels(link);
}

void Car::stepWheels(double dt, const WheelControls& controls, const HostBody& body, const std::array<WheelInput, kWheels>& wheels) {
    if (driver_ != Driver::ExternalWheels || dt <= 0.0) return;
    model_->stepWheels(dt, controls, body, wheels);
    time_ += dt;
    if (sound_) follower_.push(soundDrive(), time_);
}

void Car::setControls(double pedal, double brake, double clutch) {
    pedal_ = pedal;
    brake_ = brake;
    model_->setClutchPedal(clutch);
}

void Car::setManual(bool manual) {
    manualGearbox_ = manual;
    model_->setManual(manualGearbox_ && driver_ != Driver::Autopilot);
}

void Car::shift(int direction) { model_->requestShift(direction); }

void Car::selectGear(int gear) { model_->requestGear(gear); }

void Car::setShiftMode(ShiftMode mode) {
    shiftMode_ = mode;
    model_->setShiftMode(mode);
}

void Car::setScenario(DriveScenario scenario) {
    scenario_ = scenario;
    model_->setDriveScenario(scenario);
}

void Car::setClutchFoot(bool foot) {
    clutchFoot_ = foot;
    model_->setClutchFoot(foot);
}

void Car::setClutchAssist(bool assisted) {
    clutchAssist_ = assisted;
    model_->setClutchAssist(assisted);
}

void Car::repairGearbox() { model_->repairGearbox(); }

void Car::crank() { model_->crank(); }

void Car::releaseKey() { model_->releaseKey(); }

void Car::advance(double dt) {
    // Les roues d'un hôte n'avancent qu'à ses pas (`stepWheels`).
    if (driver_ == Driver::ExternalWheels) return;
    switch (driver_) {
        case Driver::Neutral: model_->stepNeutral(dt, pedal_); break;
        case Driver::Pedals: model_->stepPedal(dt, pedal_, brake_); break;
        case Driver::Autopilot: model_->step(dt); break;
        case Driver::ExternalRpm: break;
        case Driver::ExternalWheels: break;
        case Driver::Off: model_->stepOff(dt); break;
    }
    time_ += dt;
}

SoundDrive Car::soundDrive() const {
    if (driver_ == Driver::ExternalRpm) {
        // Régime imposé de l'extérieur : plus de voiture, donc plus de boîte qui tourne.
        SoundDrive d;
        d.rpm = externalRpm_;
        d.hasGearbox = true;
        return d;
    }
    SoundDrive d = model_->soundDrive();
    if (driver_ == Driver::Off && powertrain_.electric) d.rpm = 0.0f;
    return d;
}

void Car::step(double dt) {
    advance(dt);
    if (sound_) follower_.push(soundDrive(), time_);
}

void Car::process(float* left, float* right, int frames) {
    advance(static_cast<double>(frames) / static_cast<double>(sampleRate_));
    if (!sound_) return;
    sound_->apply(soundDrive(), &model_->box());
    if (right != nullptr) sound_->renderStereo(left, right, frames);
    else sound_->render(left, frames);
}

void Car::follow(int frames) {
    if (follower_.empty()) follower_.push(soundDrive(), time_);
    sound_->apply(follower_.advance(static_cast<double>(frames) / static_cast<double>(sampleRate_)), &model_->box());
}

void Car::render(float* left, float* right, int frames, float* around) {
    if (!sound_) return;
    for (int done = 0; done < frames;) {
        const int n = frames - done < kRenderSlice ? frames - done : kRenderSlice;
        follow(n);
        if (right != nullptr) sound_->renderStereo(left + done, right + done, n, around != nullptr ? around + done : nullptr);
        else sound_->render(left + done, n);
        done += n;
    }
}

void Car::renderSources(float* const* out, int frames) {
    if (!sound_) return;
    for (int done = 0; done < frames;) {
        const int n = frames - done < kRenderSlice ? frames - done : kRenderSlice;
        follow(n);
        float* slice[kSources];
        for (int k = 0; k < kSources; ++k) slice[k] = out[k] != nullptr ? out[k] + done : nullptr;
        sound_->renderSources(slice, n);
        done += n;
    }
}

}  // namespace revforge
