#pragma once

#include "revforge.h"
#include "revforge/car.hpp"

namespace revforge {

/** La voiture C++ derrière une poignée de l'interface C : pour le site (wasm/exports.cpp), les tests, et qui veut aller plus loin. */
Car& carOf(revforge_car* car);

}  // namespace revforge
