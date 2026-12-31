#!/usr/bin/env python3
"""Refait la table du mélange pauvre de core/src/lean_burn.cpp : un cycle air-carburant d'isooctane, à l'équilibre (cantera et numpy requis).

Compression isentropique du mélange frais et de 4 % de gaz brûlés depuis 350 K et 1 bar, combustion à volume constant, détente isentropique à l'équilibre
chimique. Ni parois, ni durée de combustion : elles sont comptées à part. Affiche le rendement à chaque λ, rapporté à celui de λ = 1, puis la
puissance du taux qui ramène chaque taux à 12:1, et l'échauffement de la flamme adiabatique qui prolonge `kFlameRise` (core/src/ecu.cpp).
"""
import math

import cantera as ct

FUEL = "C8H18,isooctane"
AIR = {"O2": 1.0, "N2": 3.76}
LAMBDAS = [1.0, 1.1, 1.2, 1.3, 1.4, 1.5, 1.6, 1.8, 2.0, 2.3, 2.6]
RATIOS = [8, 10, 12, 14, 16, 18]
LOWER_HEATING = 44.31e6

species = {s.name: s for s in ct.Species.list_from_file("nasa_gas.yaml")}
gas = ct.Solution(thermo="ideal-gas", species=[species[n] for n in [FUEL, "O2", "N2", "CO2", "H2O", "CO", "H2", "OH", "O", "H", "NO"]])


def efficiency(ratio, lam, residual=0.04, kelvin=350.0, pascal=1e5):
    gas.TP = kelvin, pascal
    gas.set_equivalence_ratio(1 / lam, FUEL, AIR)
    fresh = gas.Y.copy()
    gas.TPY = 1200, pascal, fresh
    gas.equilibrate("TP")
    gas.TPY = kelvin, pascal, (1 - residual) * fresh + residual * gas.Y
    u1, v1, s1 = gas.int_energy_mass, gas.volume_mass, gas.entropy_mass
    gas.SV = s1, v1 / ratio
    gas.equilibrate("UV")
    s3 = gas.entropy_mass
    low, high = 400.0, gas.T
    for _ in range(50):
        middle = 0.5 * (low + high)
        gas.TD = middle, 1 / v1
        gas.equilibrate("TV")
        low, high = (low, middle) if gas.entropy_mass > s3 else (middle, high)
    return (u1 - gas.int_energy_mass) / ((1 - residual) * fresh[gas.species_index(FUEL)] * LOWER_HEATING)


table = {}
for r in RATIOS:
    row = [efficiency(r, lam) for lam in LAMBDAS]
    table[r] = [e / row[0] - 1 for e in row]
    print(f"r {r:2d}  rendement a lambda 1 : {row[0]:.4f}  gains :", " ".join(f"{g:.4f}" for g in table[r]))
exponents = [math.log(table[r][5] / table[12][5]) / math.log(r / 12) for r in RATIOS if r != 12]
print("exposant du taux :", " ".join(f"{x:.3f}" for x in exponents), f"moyenne {sum(exponents) / len(exponents):.3f}")

flames = {}
for phi in (0.4, 0.5, 0.6, 0.8, 1.0):
    gas.TP = 298.15, 101325
    gas.set_equivalence_ratio(phi, FUEL, AIR)
    gas.equilibrate("HP")
    flames[phi] = gas.T - 298.15
print("echauffement de la flamme :", " ".join(f"phi {phi} {rise / flames[1.0]:.3f}" for phi, rise in flames.items()))
