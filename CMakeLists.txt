cmake_minimum_required(VERSION 3.20)
project(revforge LANGUAGES CXX)
include(GNUInstallDirs)
# La version de la bibliothèque est celle de son en-tête public : une seule source.
file(STRINGS ${CMAKE_CURRENT_SOURCE_DIR}/core/include/revforge.h REVFORGE_VERSION_LINES REGEX "^#define REVFORGE_VERSION_(MAJOR|MINOR|PATCH) ")
foreach(line IN LISTS REVFORGE_VERSION_LINES)
  string(REGEX MATCH "REVFORGE_VERSION_([A-Z]+) ([0-9]+)" _ "${line}")
  set(REVFORGE_VERSION_${CMAKE_MATCH_1} ${CMAKE_MATCH_2})
endforeach()
set(REVFORGE_VERSION ${REVFORGE_VERSION_MAJOR}.${REVFORGE_VERSION_MINOR}.${REVFORGE_VERSION_PATCH})

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(PRESETS_JSON ${CMAKE_CURRENT_SOURCE_DIR}/presets/presets.json)
set(GENERATED_DIR ${CMAKE_CURRENT_BINARY_DIR}/generated)
file(MAKE_DIRECTORY ${GENERATED_DIR})
add_custom_command(
  OUTPUT ${GENERATED_DIR}/presets_data.inc
  COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/scripts/gen_presets.py ${PRESETS_JSON} ${GENERATED_DIR}/presets_data.inc
  DEPENDS ${PRESETS_JSON} ${CMAKE_CURRENT_SOURCE_DIR}/scripts/gen_presets.py
)

add_library(revforge_core STATIC
  core/src/engine_config.cpp
  core/src/air_filter.cpp
  core/src/intake_path.cpp
  core/src/engine_sound.cpp
  core/src/exhaust_line.cpp
  core/src/acoustics.cpp
  core/src/listener_path.cpp
  core/src/sound_sheet.cpp
  core/src/starter_sound.cpp
  core/src/gearbox.cpp
  core/src/cvt.cpp
  core/src/roller_variator.cpp
  core/src/gearbox_sound.cpp
  core/src/variator_sound.cpp
  core/src/chassis_sound.cpp core/src/tyre_sound.cpp
  core/src/chassis_bench.cpp
  core/src/driving_model.cpp
  core/src/driving_wheels.cpp
  core/src/driving_cvt.cpp
  core/src/driving_rollers.cpp
  core/src/driveline.cpp
  core/src/line_host.cpp
  core/src/shift_logic.cpp
  core/src/driver_scenarios.cpp
  core/src/powertrain.cpp
  core/src/valvetrain.cpp
  core/src/turbo.cpp
  core/src/turbo_pipe.cpp
  core/src/anti_lag.cpp
  core/src/supercharger.cpp
  core/src/supercharger_sound.cpp
  core/src/consumption.cpp
  core/src/twin_turbo.cpp
  core/src/presets.cpp
  core/src/carburetor.cpp
  core/src/architecture.cpp
  core/src/atmosphere.cpp
  core/src/thermal.cpp
  core/src/combustion.cpp
  core/src/knock_sound.cpp
  core/src/surge_sound.cpp
  core/src/open_gate.cpp
  core/src/exhaust_gas.cpp
  core/src/ecu.cpp
  core/src/lean_burn.cpp
  core/src/injection.cpp
  core/src/injector_sound.cpp
  core/src/particulate_filter.cpp
  core/src/cam.cpp
  core/src/valve_float.cpp
  core/src/valvetrain_sound.cpp
  core/src/boost_control.cpp
  core/src/charge_air.cpp
  core/src/two_stroke.cpp
  core/src/tyre.cpp
  core/src/tmeasy.cpp
  core/src/chassis.cpp core/src/motorcycle.cpp
  core/src/vehicle.cpp
  core/src/proving_ground.cpp
  core/src/steering_assist.cpp
  core/src/cold_start.cpp
  core/src/memo.cpp
  core/src/sound_drive.cpp
  core/src/car.cpp
  core/src/preset_reader.cpp
  core/src/revforge_c.cpp
  ${GENERATED_DIR}/presets_data.inc
)
target_include_directories(revforge_core PUBLIC $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/core/include> $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
                                         PRIVATE core/src ${GENERATED_DIR})
# Installée, la bibliothèque s'appelle librevforge, et se trouve par find_package(revforge) : la cible revforge::revforge.
set_target_properties(revforge_core PROPERTIES OUTPUT_NAME revforge EXPORT_NAME revforge)
add_library(revforge::revforge ALIAS revforge_core)
# Résultat identique d'une plateforme à l'autre : pas de contraction ni de calcul approché.
target_compile_options(revforge_core PUBLIC -ffp-contract=off -fno-fast-math)
if(NOT EMSCRIPTEN)
  target_compile_options(revforge_core PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(EMSCRIPTEN)
  add_executable(revforge_wasm wasm/exports.cpp)
  target_link_libraries(revforge_wasm PRIVATE revforge_core)
  set_target_properties(revforge_wasm PROPERTIES OUTPUT_NAME revforge SUFFIX .wasm)
  target_compile_options(revforge_core PUBLIC -fno-exceptions -fno-rtti)
  target_compile_options(revforge_wasm PRIVATE -fno-exceptions -fno-rtti)
  target_link_options(revforge_wasm PRIVATE
    --no-entry -O3 -sSTANDALONE_WASM -sFILESYSTEM=0 -sMALLOC=emmalloc
    -sALLOW_MEMORY_GROWTH=0 -sINITIAL_MEMORY=4MB -sSTACK_SIZE=128KB
    -sERROR_ON_UNDEFINED_SYMBOLS=1
    "-sEXPORTED_FUNCTIONS=_rf_init,_rf_buffer,_rf_render,_rf_set_config,_rf_set_tuning,_rf_set_electric,_rf_set_car,_rf_set_mode,_rf_set_shift_mode,_rf_set_scenario,_rf_leg_kind,_rf_leg_target,_rf_grade_pct,_rf_underpowered,_rf_scenario_seconds,_rf_set_controls,_rf_set_transmission,_rf_shift,_rf_crank,_rf_set_listener,_rf_set_manual_rpm,_rf_set_volume,_rf_rpm,_rf_speed,_rf_gear,_rf_throttle,_rf_load,_rf_boost,_rf_turbine,_rf_turbo_release,_rf_turbo_rpm,_rf_turbo_charge,_rf_turbo_plenum,_rf_turbo_outlet,_rf_turbo_inlet,_rf_turbo_exhaust,_rf_turbo_wastegate,_rf_turbo_blowoff,_rf_turbo_flow,_rf_turbo_out_c,_rf_turbo_cool_c,_rf_turbo_gas_c,_rf_intake_air_c,_rf_intake_drop_kpa,_rf_turbo_wheel_mm,_rf_turbo_inertia,_rf_torque,_rf_power,_rf_clutch,_rf_wheel_rpm,_rf_slip,_rf_pops,_rf_cut,_rf_shifting,_rf_cranking,_rf_stalled,_rf_lugging,_rf_starter_direct,_rf_starter_kw,_rf_starter_ring,_rf_starter_pinion,_rf_starter_helix,_rf_torque_at,_rf_power_at,_rf_peak_torque,_rf_peak_torque_rpm,_rf_peak_power,_rf_peak_power_rpm,_rf_idle_rpm,_rf_redline,_rf_gears,_rf_overall_ratio,_rf_zero_to_100,_rf_top_speed,_rf_clutch_input_rpm,_rf_clutch_slip_kw,_rf_clutch_torque,_rf_line_impulse,_rf_line_impulse_length,_rf_set_gearbox,_rf_set_gear_ratio,_rf_set_clutch_assist,_rf_repair_gearbox,_rf_input_rpm,_rf_output_rpm,_rf_meshed,_rf_shift_step,_rf_grinding,_rf_overload,_rf_box_wear,_rf_box_broken,_rf_reverse_ratio,_rf_box_ratio,_rf_box_driver,_rf_box_driven,_rf_box_contact,_rf_box_mesh_hz,_rf_box_final,_rf_box_final_pinion,_rf_box_final_ring,_rf_box_input_driver,_rf_box_input_driven,_rf_box_direct,_rf_box_kind,_rf_box_limit,_rf_box_module,_rf_box_helix,_rf_box_center,_rf_box_inertia,_rf_box_efficiency,_rf_box_pending,_rf_box_cone_slip,_rf_box_rattle,_rf_box_loose,_rf_cvt_ratio,_rf_cvt_step,_rf_cvt_clamp_bar,_rf_cvt_slip_ms,_rf_cvt_spec,_rf_cvt_radius,_rf_roller_travel,_rf_secondary_rpm,_rf_roller_spec,_rf_roller_radius,_rf_box_three_shafts,_rf_box_hypoid,_rf_box_face,_rf_box_dog_teeth,_rf_box_cone_radius,_rf_box_reverse_teeth,_rf_wheel_radius,_rf_buffer_right,_rf_render_stereo,_rf_set_listener_position,_rf_set_windows,_rf_set_road_noise,_rf_level_dba,_rf_listener_x,_rf_listener_y,_rf_listener_z,_rf_car_length,_rf_car_width,_rf_car_height,_rf_seat_x,_rf_seat_y,_rf_seat_z,_rf_engine_x,_rf_engine_z,_rf_source_x,_rf_source_y,_rf_source_z,_rf_placement,_rf_sheet_level,_rf_sheet_line_loss,_rf_fuel_lph,_rf_fuel_l_per_100km,_rf_fuel_trip_l,_rf_fuel_avg_l_per_100km,_rf_trip_km,_rf_co2_g_per_km,_rf_oil_gph,_rf_oil_trip_ml,_rf_oil_ml_per_1000km,_rf_energy_kwh_per_100km,_rf_energy_avg_kwh_per_100km,_rf_energy_trip_kwh,_rf_reset_trip,_rf_antilag_active,_rf_antilag_heat_kw,_rf_antilag_air_flow,_rf_antilag_lost_nm,_rf_supercharger_rpm,_rf_supercharger_kw,_rf_supercharger_spill,_rf_supercharger_ratio,_rf_supercharger_volume,_rf_supercharger_wheel_mm,_rf_carb_throats,_rf_carb_throat_mm,_rf_carb_drop_kpa,_rf_coolant_c,_rf_oil_c,_rf_metal_c,_rf_thermostat,_rf_fan,_rf_oil_viscosity,_rf_cold_friction_nm,_rf_cold_idle_rpm,_rf_cold_enrichment,_rf_warm_friction_nm,_rf_compression_ratio,_rf_compression_efficiency,_rf_knock_sensor,_rf_knock_margin_deg,_rf_knock_margin_rpm,_rf_spark_advance,_rf_knock_limit,_rf_knock_retard,_rf_knock_share,_rf_ecu_advance,_rf_ecu_lambda,_rf_ecu_fired,_rf_ecu_limiter,_rf_ecu_launch,_rf_ecu_flat,_rf_ecu_traction,_rf_ecu_full_share,_rf_ecu_spark_deg,_rf_ecu_exhaust_c,_rf_injection_figure,_rf_dpf_kpa_at,_rf_dpf_load,_rf_dpf_kpa,_rf_dpf_regen,_rf_dpf_c,_rf_egr_share,_rf_cam_spec,_rf_cam_high,_rf_cam_phaser,_rf_valve_sheet,_rf_boost_target,_rf_boost_charge,_rf_boost_duty,_rf_turbo_units,_rf_turbo2_rpm,_rf_turbo2_exhaust,_rf_turbo2_wastegate,_rf_turbo2_flow,_rf_turbo2_gas_c,_rf_turbo_vane,_rf_turbo2_vane,_rf_twin_stage,_rf_twin_valve,_rf_twin_online,_rf_charger_clutch,_rf_charger_flap,_rf_charger_interstage,_rf_charger_off_rpm,_rf_charge_c,_rf_charge_water_c,_rf_water_gps,_rf_nitrous_bar,_rf_nitrous_kg,_rf_nitrous_flow,_rf_nitrous_refill,_rf_nitrous_activation_rpm,_rf_start_thermal,_rf_soak,_rf_rest_thermal,_rf_release_key,_rf_battery_v,_rf_starter_a,_rf_start_failed,_rf_preheat,_rf_battery_state,_rf_rest_battery_v")

  # La bibliothèque en WebAssembly (packages/revforge) : l'interface de revforge.h, tirée de l'en-tête lui-même, plus l'allocation des
  # tampons. Mémoire fixe, sans croissance, sans import, sans exceptions : de quoi faire tourner plusieurs voitures (docs/integration.md).
  set(REVFORGE_LIBRARY_MEMORY_MB 24 CACHE STRING "Mémoire fixe du module de la bibliothèque (Mo)")
  file(STRINGS ${CMAKE_CURRENT_SOURCE_DIR}/core/include/revforge.h REVFORGE_API_LINES REGEX "^REVFORGE_API .*revforge_[a-z0-9_]+\\(")
  set(REVFORGE_LIBRARY_EXPORTS _revforge_wasm_alloc,_revforge_wasm_free,_revforge_wasm_heap_used)
  foreach(line IN LISTS REVFORGE_API_LINES)
    string(REGEX MATCH "revforge_[a-z0-9_]+\\(" name "${line}")
    string(REPLACE "(" "" name "${name}")
    string(APPEND REVFORGE_LIBRARY_EXPORTS ",_${name}")
  endforeach()
  # Deux fois le même module, qui rend le même son au bit près : l'un se charge partout, l'autre demande les instructions vectorielles du
  # WebAssembly (core/src/simd.hpp ; Chrome 91, Firefox 89, Safari 16.4) et coûte un tiers de moins. Le paquet choisit (`supportsSimd`).
  get_target_property(REVFORGE_CORE_SOURCES revforge_core SOURCES)
  add_library(revforge_core_simd STATIC ${REVFORGE_CORE_SOURCES})
  target_include_directories(revforge_core_simd PUBLIC core/include PRIVATE core/src ${GENERATED_DIR})
  target_compile_options(revforge_core_simd PUBLIC -msimd128 -ffp-contract=off -fno-fast-math -fno-exceptions -fno-rtti)
  foreach(variant "" "_simd")
    string(REPLACE "_" "-" suffix "${variant}")
    add_executable(revforge_lib${variant}_wasm wasm/library.cpp)
    target_link_libraries(revforge_lib${variant}_wasm PRIVATE revforge_core${variant})
    set_target_properties(revforge_lib${variant}_wasm PROPERTIES OUTPUT_NAME revforge-lib${suffix} SUFFIX .wasm)
    target_compile_options(revforge_lib${variant}_wasm PRIVATE -fno-exceptions -fno-rtti)
    target_link_options(revforge_lib${variant}_wasm PRIVATE
      --no-entry -O3 -sSTANDALONE_WASM -sFILESYSTEM=0 -sMALLOC=emmalloc
      -sALLOW_MEMORY_GROWTH=0 -sINITIAL_MEMORY=${REVFORGE_LIBRARY_MEMORY_MB}MB -sSTACK_SIZE=256KB
      -sERROR_ON_UNDEFINED_SYMBOLS=1
      "-sEXPORTED_FUNCTIONS=${REVFORGE_LIBRARY_EXPORTS}")
  endforeach()
  # La ligne de commande en WebAssembly, pour les essais seulement (tools/check_library.mjs, sous le WASI de node) : les empreintes
  # golden_vehicle_* et golden_host_* rejouées dans le WebAssembly. Elle importe le WASI : elle n'est ni livrée ni chargée par une page.
  add_executable(revforge_render_wasm cli/render.cpp)
  target_link_libraries(revforge_render_wasm PRIVATE revforge_core)
  set_target_properties(revforge_render_wasm PROPERTIES OUTPUT_NAME revforge-render SUFFIX .wasm)
  target_compile_options(revforge_render_wasm PRIVATE -fno-exceptions -fno-rtti)
  target_link_options(revforge_render_wasm PRIVATE -O3 -sSTANDALONE_WASM -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=64MB -sSTACK_SIZE=1MB -sERROR_ON_UNDEFINED_SYMBOLS=1)
else()
  add_executable(revforge-render cli/render.cpp)
  target_link_libraries(revforge-render PRIVATE revforge_core)

  enable_testing()
  add_executable(revforge_tests tests/main.cpp tests/engine_sound_test.cpp tests/engine_config_test.cpp tests/driving_model_test.cpp tests/powertrain_test.cpp tests/gearbox_test.cpp tests/cvt_test.cpp tests/acoustics_test.cpp tests/starter_test.cpp tests/shift_modes_test.cpp tests/turbo_test.cpp tests/consumption_test.cpp tests/retro_body_test.cpp tests/air_filter_test.cpp tests/turbo_pipe_test.cpp tests/anti_lag_test.cpp tests/valvetrain_test.cpp tests/supercharger_test.cpp tests/carburetor_test.cpp tests/rotary_test.cpp tests/jonctions_test.cpp tests/architecture_test.cpp tests/atmosphere_test.cpp tests/thermal_test.cpp tests/combustion_test.cpp tests/ecu_test.cpp tests/injection_test.cpp tests/cam_test.cpp tests/valve_float_test.cpp tests/boost_control_test.cpp tests/twin_turbo_test.cpp tests/charge_air_test.cpp tests/two_stroke_test.cpp tests/tyre_test.cpp tests/cold_start_test.cpp tests/depart_test.cpp tests/demarreur_test.cpp tests/roues_test.cpp tests/chassis_sound_test.cpp tests/preset_reader_test.cpp tests/library_test.cpp tests/tmeasy_test.cpp tests/vehicule_test.cpp tests/conduite_test.cpp tests/tyre_sound_test.cpp tests/boite_roues_test.cpp tests/souffle_test.cpp tests/surge_sound_test.cpp tests/open_gate_test.cpp tests/exhaust_gas_test.cpp tests/moto_test.cpp tests/moto_roule_test.cpp tests/scooter_test.cpp tests/lean_burn_test.cpp tests/detail_test.cpp tests/levier_test.cpp tests/aero_test.cpp tests/listener_path_test.cpp)
  target_include_directories(revforge_tests PRIVATE tests/vendor core/src)
  target_link_libraries(revforge_tests PRIVATE revforge_core)
  target_compile_definitions(revforge_tests PRIVATE REVFORGE_PRESETS_JSON="${CMAKE_CURRENT_SOURCE_DIR}/presets/presets.json")
  # Avertissement d'un en-tête de la bibliothèque standard inclus par doctest.
  target_compile_options(revforge_tests PRIVATE $<$<CXX_COMPILER_ID:Clang>:-Wno-\#warnings> $<$<CXX_COMPILER_ID:GNU>:-Wno-cpp>)
  add_test(NAME revforge_tests COMMAND revforge_tests)
  # Les 1 500 s d'origine de CTest laissent peu de marge à une machine de CI : chaque trajet s'y joue sur chaque préréglage.
  set_tests_properties(revforge_tests PROPERTIES TIMEOUT 3600)
  # L'exemple minimal de la bibliothèque (examples/cpp) : une voiture qui démarre et roule, dans un WAV.
  add_executable(revforge-minimal examples/cpp/minimal.cpp)
  target_link_libraries(revforge-minimal PRIVATE revforge_core)
  add_test(NAME example_minimal COMMAND revforge-minimal ${CMAKE_CURRENT_BINARY_DIR}/example_minimal.wav)
  set_tests_properties(example_minimal PROPERTIES PASS_REGULAR_EXPRESSION "km/h in gear [1-9]")
  # Les essais de parité de la bibliothèque (tools/library_trials.cpp) : le véhicule et les roues d'un hôte par l'interface C seule ;
  # tools/check_library.mjs rejoue les mêmes dans le WebAssembly. Leurs empreintes, son puis états, sont tenues ici comme les golden_*.
  # Les scènes d'écoute des pneus (tools/tyre_scenes.cpp) : des trajets conduits sur la vraie brique véhicule, pour écouter et mesurer.
  add_executable(revforge-scenes tools/tyre_scenes.cpp)
  target_link_libraries(revforge-scenes PRIVATE revforge_core)
  add_executable(revforge-trials tools/library_trials.cpp)
  target_link_libraries(revforge-trials PRIVATE revforge_core)
  function(library_trial name sound states)
    add_test(NAME library_${name} COMMAND revforge-trials ${name})
    set_tests_properties(library_${name} PROPERTIES PASS_REGULAR_EXPRESSION "^${name} ${sound} ${states} ")
  endfunction()
  # Boîte sur les roues d'un hôte : les cinq essais, dont aucun ne passe par le modèle interne, changent de son et d'états (04db9c8c 99853184,
  # 7e46aa89 64ca076d, 49d43f6c 8b4afb0d, ee6a3d90 3eec354a, 832e6f52 ce2fa92a avant).
  # Suspension au son : le son de trois d'entre eux (la force de l'amortisseur et du frottement sec), les états restent.
  # Défauts vus en jeu : les cinq. La borne du pneu à l'arrêt (véhicule seul, hôte), et l'embrayage qui s'ouvre plus tôt quand le freinage
  # bloque les roues sans ABS (`dragged`, driving_wheels.cpp : les roues d'un hôte, la supercar sans aides).
  # La bouffée calculée : le son des cinq. Les états contiennent le niveau sonore (`level_dba`), qui suffit à changer ceux de wheels_tyre_city ;
  # la physique ne bouge que là où elle le devait : l'air qui revient par le compresseur (`reverseFlowPower`, host60_hot_hatch et
  # wheels_torque_hot_hatch), la montée de rapport en bout de plage (`upshiftDue`) et la ligne à clapets ouverts du V8 (la supercar).
  # Le virage relevé : l'aide au volant lit la charge mesurée des roues avant, l'ESP le dévers. Le son et les états d'alone_city_cabin et de
  # host60_hot_hatch. La caméra d'un jeu : l'écho du lieu part de la voiture, avec sa distance et son Doppler ;
  # le son de host60_hot_hatch, seul essai à en poser une (e107bdd4 avant), ses états restent.
  library_trial(alone_city_cabin 9b2755c9 27403abd)
  library_trial(alone_supercar_noaids dacadf5b 4fc734e7)
  # Une moto et son pilote, par l'interface C : le cabré du départ, puis couchée sur le vibreur, le gravier et l'herbe.
  library_trial(alone_bike_wheelie b66ad688 13ee69c1)
  library_trial(host60_hot_hatch ff2eba97 8357573c)
  # Le même, ses places de caméra datées : le trajet de l'oreille (`ListenerPath`).
  library_trial(host60_dated 321d213c 08c46549)
  # Le détail du calcul, en roulant : au lointain à 1 s, au complet à 3 s, au réduit à 4,5 s.
  library_trial(alone_hatch_detail ab538050 caefb675)
  # Pneu de TNO : 7f5415df b28e2bb9 -> 3a98b594 33b85ecc. Les roues de l'hôte sont sur le pneu de Revforge (tyre.hpp).
  library_trial(wheels_tyre_city 16b58078 5ec27bf9)
  # Pneu de TNO : 7f5ca3b2 415ea4bd -> e9d37d72 1f354562. Les pneus sont ceux de l'hôte, mais les freins de Revforge se dimensionnent
  # sur l'adhérence de son pneu (`drivelineSpecOf`, −0,7 %).
  library_trial(wheels_torque_hot_hatch b4b032d4 283ecf12)
  # La reprise de la CLI : elle passait la troisième pendant que l'embrayage patinait encore au départ, et le moteur calait
  # (« Tip-in from 0 rpm ») avec --advance 6. Elle lit maintenant la vitesse de la voiture : le moteur tient ses 1500 tr/min.
  add_test(NAME tipin_advance COMMAND revforge-render --out none --preset hot_hatch_na --scenario tipin --rpm 1500 --advance 6)
  set_tests_properties(tipin_advance PROPERTIES PASS_REGULAR_EXPRESSION "Tip-in from 1[45][0-9][0-9] rpm")

  # Empreintes du rendu 16 bits : changer le son doit être un choix, et se voit ici.
  # L'empreinte commence une ligne, pas forcément la sortie : un avertissement sur stderr peut la précéder (sous Linux, il passe avant).
  function(golden name hash)
    add_test(NAME golden_${name} COMMAND revforge-render --out - ${ARGN})
    set_tests_properties(golden_${name} PROPERTIES PASS_REGULAR_EXPRESSION "(^|\n)${hash}")
  endfunction()
  # Finitions (régulation, thermique et air, conduite, puis leur fusion) : 62 des 76 empreintes de l'intégration
  # (`feat/integration-moteur`) changent, toutes voulues, et une s'ajoute (twin_sequential_electronic). Chaque ligne dit ce qui la
  # fait bouger, et son niveau face à l'intégration (rendu entier, au plus 0,5 dB). Les causes :
  # - thermique et air : le réseau thermique agit moteur chaud (eau tenue vers 86 à 90 °C par le calorstat, huile vers 95 à
  #   102 °C par un échangeur eau-huile, écarts à la référence de 90 et 100 °C) ; l'air-air ε-NTU est l'échangeur de série d'un
  #   turbo, d'un biturbo et d'un compresseur ; la carte du cliquetis lit l'eau réelle ;
  # - conduite : le pneu à sommet d'adhérence (Pacejka) et la roue intégrée implicitement ; le robot du départ ne serre que le
  #   couple annoncé ; la logique de passage ne monte pas, roues patinant, un rapport que la vitesse ne tient pas ;
  # - régulation : le cycle du cliquetis perd sa chaleur aux parois pas à pas (Woschni) : seules bougent les empreintes où la
  #   carte travaille près de sa limite, ou dont l'avance s'écarte de l'origine ;
  # - fusion : le banc d'étalonnage de la régulation attend l'équilibre (`identifyPlant`), et `turboSteady` ouvre la soupape
  #   quand ce sont les roues qui limitent.
  # Les rendus sans modèle de conduite (`steady`) ne bougent pas. Contrôle croisé : réseau tenu à la référence après un départ
  # chaud, ancien air-air (dimensionnement du compresseur compris) et ancien banc, 67 empreintes sur 77 retrouvent celles de
  # `feat/fin-conduite` au bit près ; les dix autres sont les deux départs à froid, les sept du cycle de Woschni et
  # twin_sequential_electronic, qui n'existe pas sur cette branche.
  # Pneus (tyre_sound.cpp) : 36 empreintes changent, toutes voulues, et les cinq essais de la bibliothèque. Les causes :
  # - 21 du modèle à une dimension (launch_v8, lap_v10, lap_diesel, lap_twin_rotor, lap_twin_rotor_stroke, drive_country_sport,
  #   drive_motorway_normal, drive_mountain_sport, drive_drag_track, drive_track_track, drive_hill_start_eco, drive_towing_normal,
  #   lap_retro, carb_single, compression_rotary, ecu_launch_control, ecu_traction, cam_two_step_launch, cam_phased_lap,
  #   charge_water_cooler, charge_nitrous) et les deux des roues d'un hôte (host_city, host_w16_torsen) : leurs roues motrices patinent
  #   au-delà de 2,5 m/s, et le cri, un bruit à 1650 Hz sur la route, passe par la synthèse des pneus, à leur place. Toutes celles où
  #   il se faisait entendre, et elles seules : sous 60 % du glissement du sommet, ou 0,8 m/s, rien ne change au bit près ;
  # - les neuf du banc du châssis et les quatre de la brique véhicule : chaque roue roule, frotte et crie pour elle-même ;
  # - les essais de la bibliothèque : le son, et l'état des deux essais des roues d'un hôte par le niveau entendu (`level_dba`), qui en
  #   fait partie ; la physique ne change nulle part.
  # Dans les lignes « Pneu de TNO : avant -> après » ci-dessous, « après » est la valeur avant la fusion avec les sons des pneus et le
  # châssis : quand un pneu crie ou que la brique roule, l'empreinte tenue est celle des deux changements réunis.
  # Pneu de TNO (tyre.hpp) : μ, K, C et E d'un seul ajustement publié (205/60R15 à 4 kN, celui de la brique véhicule), au lieu d'un jeu
  # composé : sommet à 12,2 % de glissement (11,0), 71 % de lui en glissement franc (76), force constante au-delà de |κ| = 1. 58 des 96
  # empreintes changent, toutes celles où la voiture roule sur ce pneu, et elles seules : ni les régimes tenus, les démarrages, les
  # ralentis et les coups de gaz à l'arrêt, ni la brique véhicule (TMeasy) ne bougent d'un bit. Face au rendu d'avant, le niveau entier
  # bouge de 0,11 dB au plus, sauf `drive_drag_track` (−0,23 dB) et `host_city` (−0,72 dB : plus longtemps à patiner en première).
  # Le souffle à haute vitesse (docs/modele.md) : les 96 empreintes changent, toutes voulues, et le son des cinq essais de la bibliothèque (et l'état des
  # deux des roues d'un hôte, par le niveau entendu). Les causes :
  # - la gigue du gaz, tirée à chaque échantillon jusqu'à 10 kHz, varie sous 1,5 kHz : tous les moteurs à combustion ;
  # - le souffle de l'échappement, à 0,6 fois son niveau à pleine charge : ceux qui sont en charge ;
  # - le vent, centré sur 500 Hz au lieu de 1500 : tout ce qui roule, l'électrique compris ;
  # - les fuites de la caisse, qui perdent leurs aigus au-dessus de 2 kHz : tout ce qui s'écoute dans l'habitacle.
  # Les valeurs « après » des lignes ci-dessous sont celles d'avant ce changement.
  golden(steady_city 892706ed --preset city_14 --scenario steady --rpm 5000)
  # Finitions : 078d8bf0 -> 96e24864. thermique et air : réseau thermique branché moteur chaud ; conduite : pneu à sommet : sans antipatinage, la propulsion de 7 L patine au-delà du sommet en première et en deuxième. Niveau −0,18 dB face à l'intégration.
  # Pneu de TNO : 96e24864 -> 2182ef7e. les roues motrices patinent au-delà du sommet (κ jusqu'à 13,0), où le pneu tient moins : 195 km/h à la fin au lieu de 196. Niveau −0,02 dB.
  # Boîte du site : fa893031 -> 6d401e84. la boîte ne monte plus un rapport pendant que les roues motrices patinent au-delà du sommet du pneu : elle tient la première jusqu'à ce que la voiture rattrape ses roues, au lieu de 1, 2 et 3 en quatre secondes, sous 40 km/h. Niveau +0,21 dB.
  golden(launch_v8 3ed9c37d --cylinders 8 --layout cross_plane --cc 7000 --bore 99 --redline 6000 --exhaust sport --body coupe --mass 1700 --rim 19 --drive rear --scenario launch)
  # Finitions : c25701f7 -> ad114b42. thermique et air : réseau thermique branché moteur chaud. Niveau −0,04 dB face à l'intégration.
  golden(start_v8 6f0202aa --preset v8_cross_plane --scenario start)
  # Finitions : e34a6e54 -> 2ad91c64. thermique et air : réseau thermique branché moteur chaud. Niveau +0,11 dB face à l'intégration.
  golden(blips_stock 14817097 --cylinders 4 --cc 2000 --bore 86 --redline 7200 --pops strong --exhaust stock --scenario blips)
  # Finitions : ff222b09 -> e77380a6. thermique et air : réseau thermique branché moteur chaud. Niveau −0,38 dB face à l'intégration.
  golden(blips_straight 45085ebd --cylinders 4 --cc 2000 --bore 86 --redline 7200 --pops strong --exhaust straight --scenario blips)
  # Finitions : 00779fce -> 6679c29f. thermique et air : réseau thermique branché moteur chaud ; conduite : pneu à sommet. Niveau −0,04 dB face à l'intégration.
  # Pneu de TNO : 6679c29f -> fbe0d1c2. les roues motrices patinent au-delà du sommet (κ jusqu'à 4,0), où le pneu tient moins. Niveau −0,02 dB.
  # Boîte du site : c866cd57 -> 96581a05. la boîte ne monte plus un rapport pendant que les roues motrices patinent au-delà du sommet du pneu. Niveau −0,11 dB.
  golden(lap_v10 c81e30db --preset v10_open --scenario lap)
  # Finitions : 555e6153 -> 415306c4. thermique et air : réseau thermique branché moteur chaud, air-air ε-NTU ; conduite : pneu à sommet. Niveau −0,05 dB face à l'intégration.
  # Pneu de TNO : 415306c4 -> dfbe016e. sous le sommet, le glissement qui passe la même force change à peine (κ jusqu'à 0,071, 0,066 avant). Niveau +0,01 dB.
  golden(lap_boxer_turbo 6dba912d --preset boxer_four_turbo --scenario lap)
  # Finitions : 524d49e4 -> 601e91a3. thermique et air : réseau thermique branché moteur chaud, air-air ε-NTU ; conduite : pneu à sommet. Niveau −0,24 dB face à l'intégration.
  # Pneu de TNO : 601e91a3 -> 8a772c35. les roues motrices patinent au-delà du sommet (κ jusqu'à 0,3), où le pneu tient moins. Niveau −0,03 dB.
  # Boîte du site : f76a509b -> 6bdc58ec. de même. Niveau +0,14 dB.
  golden(lap_diesel 57e39aba --preset diesel_four --scenario lap)
  # Finitions : 9542ce3b -> 5cfa8cab. conduite : pneu à sommet. Niveau +0,12 dB face à l'intégration.
  # Pneu de TNO : 5cfa8cab -> 6ddbf95e. sous le sommet, le glissement qui passe la même force change à peine (κ jusqu'à 0,043, 0,041 avant). Niveau 0,00 dB.
  golden(lap_electric 4b8b50e7 --preset electric --scenario lap)
  # `--stroke` ne fait que calculer `--cc` : mêmes empreintes que la cylindrée écrite en entier, quel que soit l'ordre.
  golden(stroke_cc db963da9 --cylinders 4 --bore 96 --cc 1999 --redline 6800 --scenario steady --seconds 1)
  golden(stroke_args db963da9 --stroke 69.05 --redline 6800 --bore 96 --cylinders 4 --cc 3000 --scenario steady --seconds 1)
  # Sur un préréglage, la course s'applique à son alésage et à ses cylindres, pas à ceux donnés en plus.
  golden(stroke_preset e9987608 --preset v10_open --stroke 95 --scenario steady --seconds 1)
  golden(stroke_preset_bore e9987608 --preset v10_open --stroke 95 --bore 70 --cylinders 4 --scenario steady --seconds 1)
  # Le rotatif : son calage, ses rangs, et le débit de deux fois sa cylindrée.
  # Finitions : 5174c427 -> 58c5aec9. thermique et air : réseau thermique branché moteur chaud ; conduite : pneu à sommet. Niveau +0,43 dB face à l'intégration.
  # Pneu de TNO : 58c5aec9 -> 964932da. les roues motrices patinent au-delà du sommet (κ jusqu'à 5,7), où le pneu tient moins. Niveau −0,01 dB.
  # Boîte du site : fe28af19 -> fba87ddc. de même. Niveau −0,39 dB.
  golden(lap_twin_rotor 31a5a495 --preset twin_rotor_13 --scenario lap --seconds 20)
  # Un rotatif n'a pas de course : l'option ne change rien, même empreinte que sans elle.
  # Finitions : 5174c427 -> 58c5aec9. thermique et air : réseau thermique branché moteur chaud ; conduite : pneu à sommet. Niveau +0,43 dB face à l'intégration.
  # Pneu de TNO : 58c5aec9 -> 964932da. les roues motrices patinent au-delà du sommet (κ jusqu'à 5,7), où le pneu tient moins. Niveau −0,01 dB.
  # Boîte du site : fe28af19 -> fba87ddc. de même. Niveau −0,39 dB.
  golden(lap_twin_rotor_stroke 31a5a495 --preset twin_rotor_13 --scenario lap --seconds 20 --stroke 95)
  golden(steady_three_rotor_turbo 08618d88 --layout rotary --cylinders 3 --cc 1962 --redline 8000 --exhaust sport --aspiration turbo --boost 0.8 --scenario steady --rpm 5000)
  # Les trajets et les modes de boîte : un moteur sans turbo, sur 40 s.
  # Finitions : 40a3403c -> 83ac0e71. thermique et air : réseau thermique branché moteur chaud ; conduite : pneu à sommet, et la logique de passage ne monte plus, roues patinant, un rapport que la vitesse de la voiture ne tient pas. Niveau −0,12 dB face à l'intégration.
  # Pneu de TNO : 83ac0e71 -> 670dab08. sous le sommet, le glissement qui passe la même force change à peine (κ jusqu'à 0,063, 0,060 avant). Niveau +0,05 dB.
  golden(drive_stop_go_eco 53f73153 --preset inline_six --scenario lap --seconds 40 --drive-scenario stop_go --shift-mode eco)
  # Finitions : 3bd2f6e2 -> c6d42df5. thermique et air : réseau thermique branché moteur chaud ; conduite : pneu à sommet, et la logique de passage ne monte plus, roues patinant, un rapport que la vitesse de la voiture ne tient pas. Niveau +0,24 dB face à l'intégration.
  # Pneu de TNO : c6d42df5 -> 52dc4afd. les roues motrices patinent au-delà du sommet (κ jusqu'à 5,3), où le pneu tient moins. Niveau +0,03 dB.
  # Boîte du site : 2ca7c130 -> 9909f54f. de même. Niveau −0,26 dB.
  golden(drive_country_sport 770fe92d --preset inline_six --scenario lap --seconds 40 --drive-scenario country --shift-mode sport)
  # Finitions : 9b590593 -> e6083cce. thermique et air : réseau thermique branché moteur chaud ; conduite : pneu à sommet, et la logique de passage ne monte plus, roues patinant, un rapport que la vitesse de la voiture ne tient pas. Niveau +0,13 dB face à l'intégration.
  # Pneu de TNO : e6083cce -> 21c5e7e7. les roues motrices patinent au-delà du sommet (κ jusqu'à 4,1), où le pneu tient moins. Niveau 0,00 dB.
  # Boîte du site : 30248900 -> c2ad6b88. de même. Niveau −0,24 dB.
  golden(drive_motorway_normal 10d9223a --preset inline_six --scenario lap --seconds 40 --drive-scenario motorway --shift-mode normal)
  # Finitions : b582784f -> 2dce7e13. thermique et air : réseau thermique branché moteur chaud ; conduite : pneu à sommet, et la logique de passage ne monte plus, roues patinant, un rapport que la vitesse de la voiture ne tient pas. Niveau +0,24 dB face à l'intégration.
  # Pneu de TNO : 2dce7e13 -> b0cbbbd8. les roues motrices patinent au-delà du sommet (κ jusqu'à 6,6), où le pneu tient moins. Niveau −0,02 dB.
  # Boîte du site : 265ad689 -> 75809032. de même. Niveau +0,09 dB.
  golden(drive_mountain_sport 7099ed8f --preset inline_six --scenario lap --seconds 40 --drive-scenario mountain --shift-mode sport)
  # Finitions : c3666b07 -> 2c73066f. thermique et air : réseau thermique branché moteur chaud ; conduite : pneu à sommet, et la logique de passage ne monte plus, roues patinant, un rapport que la vitesse de la voiture ne tient pas. Niveau −0,09 dB face à l'intégration.
  # Pneu de TNO : 2c73066f -> 9240f179. les roues motrices patinent au-delà du sommet (κ jusqu'à 12,6), où le pneu tient moins. Niveau −0,23 dB.
  # Boîte du site : e8483709 -> b4875c59. de même. Niveau +0,13 dB.
  golden(drive_drag_track 9c4bb55e --preset inline_six --scenario lap --seconds 40 --drive-scenario drag --shift-mode track)
  # Finitions : 35997d21 -> 4a1f10e1. thermique et air : réseau thermique branché moteur chaud ; conduite : pneu à sommet, et la logique de passage ne monte plus, roues patinant, un rapport que la vitesse de la voiture ne tient pas. Niveau −0,10 dB face à l'intégration.
  # Pneu de TNO : 4a1f10e1 -> 5e24b182. les roues motrices patinent au-delà du sommet (κ jusqu'à 12,6), où le pneu tient moins. Niveau −0,08 dB.
  # Boîte du site : faa31ab9 -> a7a3fa4c. de même. Niveau −0,01 dB.
  golden(drive_track_track 1bf7e860 --preset inline_six --scenario lap --seconds 40 --drive-scenario track --shift-mode track)
  # Finitions : 67cec9e3 -> e2e77d19. thermique et air : réseau thermique branché moteur chaud ; conduite : pneu à sommet, et la logique de passage ne monte plus, roues patinant, un rapport que la vitesse de la voiture ne tient pas. Niveau −0,41 dB face à l'intégration.
  # Pneu de TNO : e2e77d19 -> 5d056fb0. les roues motrices patinent au-delà du sommet (κ jusqu'à 8,4), où le pneu tient moins. Niveau +0,01 dB.
  # Boîte du site : 35824fc0 -> ba9e8fd2. de même. Niveau +0,28 dB.
  golden(drive_hill_start_eco 0c59f642 --preset inline_six --scenario lap --seconds 40 --drive-scenario hill_start --shift-mode eco)
  # Finitions : f7acef8f -> 02ed74fb. thermique et air : réseau thermique branché moteur chaud ; conduite : pneu à sommet, et la logique de passage ne monte plus, roues patinant, un rapport que la vitesse de la voiture ne tient pas. Niveau −0,05 dB face à l'intégration.
  # Pneu de TNO : 02ed74fb -> bfb0440a. les roues motrices patinent au-delà du sommet (κ jusqu'à 8,9), où le pneu tient moins. Niveau 0,00 dB.
  # Boîte du site : 345b8ad2 -> 36221135. de même. Niveau −0,06 dB.
  golden(drive_towing_normal edbcb5d3 --preset inline_six --scenario lap --seconds 40 --drive-scenario towing --shift-mode normal)
  # La carrosserie des années 80, sur un moteur aux réglages neutres : sa ligne, son plan et sa caisse.
  # Finitions : fe72a187 -> 076aa0ed. thermique et air : réseau thermique branché moteur chaud ; conduite : pneu à sommet. Niveau −0,16 dB face à l'intégration.
  # Pneu de TNO : 076aa0ed -> 26ce9267. les roues motrices patinent au-delà du sommet (κ jusqu'à 4,2), où le pneu tient moins. Niveau +0,01 dB.
  # Boîte du site : 4ca32cd6 -> 9b682528. de même. Niveau +0,12 dB.
  golden(lap_retro e702ad21 --cylinders 6 --cc 2500 --bore 84 --redline 6400 --exhaust stock --body retro --mass 1150 --rim 14 --drive rear --insulation light --scenario lap)
  # Finitions : a0889b48 -> aaef18f2. thermique et air : réseau thermique branché moteur chaud, air-air ε-NTU ; conduite : pneu à sommet. Niveau −0,22 dB face à l'intégration.
  # Pneu de TNO : aaef18f2 -> c74dfee6. sous le sommet, le glissement qui passe la même force change à peine (κ jusqu'à 0,015, 0,015 avant). Niveau −0,01 dB.
  golden(turbo_pipe_long 537349f2 --preset hot_hatch_turbo --scenario turbo --turbo-pipe 2500)
  # Finitions : 3898802e -> dbb43fb3. thermique et air : réseau thermique branché moteur chaud, air-air ε-NTU ; conduite : pneu à sommet. Niveau −0,09 dB face à l'intégration.
  # Pneu de TNO : dbb43fb3 -> c3434076. sous le sommet, le glissement qui passe la même force change à peine (κ jusqu'à 0,024, 0,024 avant). Niveau −0,01 dB.
  golden(turbo_pipe_short d5492dde --preset hot_hatch_turbo --scenario turbo --turbo-pipe 150)
  # Finitions : 463a064f -> 11d4d98e. thermique et air : réseau thermique branché moteur chaud. Niveau +0,05 dB face à l'intégration.
  golden(carb_multi fb25c17d --preset carb_twin_cam --scenario blips)
  # Finitions : 4d1f365e -> a72cb163. thermique et air : réseau thermique branché moteur chaud ; conduite : pneu à sommet. Niveau −0,10 dB face à l'intégration.
  # Pneu de TNO : a72cb163 -> 61f5c6c1. les roues motrices patinent au-delà du sommet (κ jusqu'à 7,5), où le pneu tient moins : 92 km/h à la fin au lieu de 94. Niveau −0,11 dB.
  # Boîte du site : ef0853cf -> 28a652a5. de même. Niveau −0,07 dB.
  golden(carb_single 968869cf --preset hot_hatch_na --carb single --scenario launch --seconds 10)
  # Les architectures : un VR6 (une culasse), un W16 et un V14 en deux lignes (culasses, intervalles inégaux), un W12 au démarreur.
  golden(steady_vr6 c62ed865 --preset vr6_golf --scenario steady --rpm 4000 --seconds 2)
  golden(steady_w16 6cdc04d2 --cylinders 16 --layout w --cc 7993 --bore 86 --redline 6400 --exhaust sport --routing dual --scenario steady --rpm 4000 --seconds 2)
  golden(steady_v14 f0cb058c --cylinders 14 --layout v --cc 7000 --bore 86 --redline 6000 --exhaust sport --routing dual --scenario steady --rpm 3000 --seconds 2)
  # Finitions : f62d0dc4 -> 0b08eb1b. thermique et air : réseau thermique branché moteur chaud. Niveau −0,07 dB face à l'intégration.
  golden(start_w12 6814903a --cylinders 12 --layout w --cc 5998 --bore 84 --redline 6500 --scenario start)
  # Finitions : efe03b28 -> ce5051da. thermique et air : réseau thermique branché moteur chaud. Niveau −0,05 dB face à l'intégration.
  golden(blips_w8 87297e07 --cylinders 8 --layout w --cc 3999 --bore 84 --redline 6400 --exhaust sport --routing dual --scenario blips)
  # `--layout` l'emporte sur un préréglage, sur ses cylindres : le V12 en W12, même empreinte que le W12 écrit en entier.
  golden(layout_preset ea9b63d0 --preset v12 --layout w --scenario steady --seconds 1)
  golden(layout_explicit 63dcc425 --cylinders 12 --layout w --cc 6496 --bore 94 --redline 8900 --exhaust no_muffler --routing dual --body supercar --mass 1650 --rim 21 --drive all --placement mid --insulation light --gearbox dual_clutch --scenario steady --seconds 1)
  # L'air du jour : un turbo à 3000 m, une citadine par grand froid, un carburateur qui s'enrichit en altitude, l'électrique.
  # Finitions : 31d03535 -> f55b7994. thermique et air : réseau thermique branché moteur chaud, carte du cliquetis à l'eau réelle, air-air ε-NTU ; conduite : pneu à sommet. Niveau −0,20 dB face à l'intégration.
  # Pneu de TNO : f55b7994 -> b8da3a1e. sous le sommet, le glissement qui passe la même force change à peine (κ jusqu'à 0,016, 0,016 avant). Niveau +0,02 dB.
  golden(altitude_turbo a37047cf --preset hot_hatch_turbo --scenario turbo --altitude 3000)
  # Finitions : 054e6de4 -> ef6fef51. thermique et air : réseau thermique branché moteur chaud, carte du cliquetis à l'eau réelle ; conduite : pneu à sommet. Niveau −0,14 dB face à l'intégration.
  # Pneu de TNO : ef6fef51 -> fdce33b4. sous le sommet, le glissement qui passe la même force change à peine (κ jusqu'à 0,059, 0,055 avant). Niveau 0,00 dB.
  golden(ambient_cold_lap 53a7a35a --preset city_14 --scenario lap --seconds 20 --ambient -20)
  # Finitions : d84f8e06 -> 2d6eb403. thermique et air : réseau thermique branché moteur chaud, carte du cliquetis à l'eau réelle. Niveau −0,01 dB face à l'intégration.
  golden(altitude_carb feb024e3 --preset carb_twin_cam --scenario blips --altitude 2500)
  # Finitions : d0299648 -> f923ce33. conduite : pneu à sommet. Niveau +0,09 dB face à l'intégration.
  # Pneu de TNO : f923ce33 -> 4b35c57a. sous le sommet, le glissement qui passe la même force change à peine (κ jusqu'à 0,022, 0,021 avant). Niveau 0,00 dB.
  golden(ambient_electric d3301cad --preset electric --scenario lap --seconds 20 --ambient 45 --altitude 1500)
  # Départ à froid : ralenti accéléré, frottements de l'huile froide ; et le starter d'un carburateur par -10 °C.
  # Intégration : b3a7b95a -> 25dc320d. Après un départ à froid, le film de l'injection indirecte lit l'eau du réseau thermique, et la paroi froide réchauffe moins l'air piégé.
  # Finitions : 25dc320d -> d3d404e4. thermique et air : départ à froid : l'échangeur eau-huile réchauffe l'huile par l'eau, et l'air piégé lit l'eau, non plus le métal. Niveau −0,48 dB face à l'intégration.
  # Démarreur (froid-démarreur) : d3d404e4 -> d6e113cd. Huile à 20 °C, sous 80 °C : le lancement se joue cycle par cycle. La
  # batterie est à l'air (20 °C) et non au compartiment chaud de la référence (32 °C), l'huile freine en (μ/μ₈₀)^0,86, le
  # calculateur se synchronise en tours, puis la première explosion lance le moteur : prise à 0,99 s (0,82 s avant), 283 tr/min
  # d'entraînement. Niveau +0,3 dB (LAeq sur 8 s).
  golden(start_cold_city 997b515a --preset city_14 --start cold --scenario start --seconds 8)
  # Intégration : par -10 °C, l'air est aussi plus dense (atmosphère) ; avec l'air de référence, l'empreinte redevient d3a95f44.
  # Intégration : fdd3932c -> 558e94b7. Après un départ à froid, la paroi froide réchauffe moins l'air piégé (thermique et atmosphère),
  # et le ralenti accéléré garde l'autorité du démarrage (0,8 du remplissage), et non 0,45 comme moteur chaud.
  # Finitions : 558e94b7 -> f9aa6b8e. thermique et air : départ à froid : l'échangeur eau-huile réchauffe l'huile par l'eau, et l'air piégé, comme le film des carburateurs, lit l'eau, non plus le métal, carte du cliquetis à l'eau réelle (par −10 °C, elle existe) ; conduite : départ à froid, le modèle posé au ralenti part collecteur au remplissage du ralenti, et non vide. Niveau +0,11 dB face à l'intégration.
  # Démarreur (froid-démarreur) : f9aa6b8e -> c14ff92d. Les carburateurs des années 1970 ont leur huile, une 20W-50 minérale :
  # par -10 °C (huile sous 80 °C), sa viscosité suit sa propre loi de Vogel, deux fois celle de la 5W-30 de référence ; le ralenti
  # froid frotte plus, les coups de gaz montent moins : niveau −1,3 dB. Moteur chaud, rien ne change (au-dessus de 80 °C, chaque
  # huile frotte comme la référence).
  golden(blips_cold_carb f4c66ec2 --preset carb_twin_cam --start cold --ambient -10 --scenario blips --seconds 8)
  # Démarreur : par -30 °C, la batterie froide et l'huile épaisse lancent la citadine à 153 tr/min ; synchronisation en tours,
  # explosions une à une, prise à 1,8 s. Le diesel préchauffe 5,8 s par -20 °C, puis prend. La Cadillac en SAE 30 d'été par
  # -10 °C : 103 tr/min, prise à 1,5 s. Niveaux, face au démarrage d'avant : +2,2 dB, −3,4 dB (le préchauffage, muet), +1,5 dB.
  golden(start_cold_minus30 b243a724 --preset city_14 --start cold --ambient -30 --scenario start --seconds 6)
  golden(start_cold_diesel ec3a0a73 --preset diesel_four --start cold --ambient -20 --scenario start --seconds 10)
  golden(start_cold_cadillac 5dbc5ec3 --preset v16_cadillac --start cold --ambient -10 --scenario start --seconds 6)
  # Intégration du froid (départ et démarreur) : deux heures d'arrêt par -30 °C. Le réseau moteur coupé laisse l'eau à 20,2 °C
  # et l'huile à 20,6 °C (sous 80 °C : le lancement se joue cycle par cycle) ; la batterie, nœud du même réseau, à -20,6 °C, en
  # retard de son inertie (τ ≈ 2,2 h) sur l'air du compartiment (-25 °C). 277 tr/min d'entraînement, prise à 1,0 s, 8,35 V.
  golden(start_two_hours_minus30 ff490a18 --preset city_14 --start two_hours --ambient -30 --scenario start --seconds 6)
  # La combustion : des carburateurs à 12:1 qui cliquettent sans capteur, l'E85 sur un turbo, un diesel moins comprimé au démarrage, un rotor plus creusé.
  # Intégration : cd653d6e -> 854924ae. La vaporisation prend à l'air la part d'un carburateur (0,5, injection), non plus 0,15 pour toute alimentation.
  # Finitions : 854924ae -> c9315cfc. régulation : le cycle du cliquetis perd sa chaleur aux parois pas à pas (Woschni) : ces carburateurs sans capteur cliquettent plus, et plus haut ; thermique et air : réseau thermique branché moteur chaud, carte du cliquetis à l'eau réelle ; conduite : pneu à sommet. Niveau −0,02 dB face à l'intégration.
  # Pneu de TNO : c9315cfc -> b8caef45. sous le sommet, le glissement qui passe la même force change à peine (κ jusqu'à 0,080, 0,072 avant). Niveau +0,02 dB.
  golden(knock_carb 3af1eeb3 --preset carb_twin_cam --compression 12 --scenario turbo --seconds 16)
  # Intégration : 8c6eee0c -> 98ff3f12. La vaporisation prend à l'air la part d'une injection indirecte (0,2, injection), non plus 0,15.
  # Finitions : 98ff3f12 -> 29ab8533. thermique et air : réseau thermique branché moteur chaud, carte du cliquetis à l'eau réelle, air-air ε-NTU ; conduite : pneu à sommet. Niveau 0,00 dB face à l'intégration.
  # Pneu de TNO : 29ab8533 -> 7c3c05fc. sous le sommet, le glissement qui passe la même force change à peine (κ jusqu'à 0,064, 0,060 avant). Niveau 0,00 dB.
  golden(compression_e85_turbo f3e58bc2 --preset hot_hatch_turbo --compression 10.5 --grade e85 --scenario launch --seconds 6)
  # Finitions : a48c481b -> 74995596. thermique et air : réseau thermique branché moteur chaud, air-air ε-NTU. Niveau −0,13 dB face à l'intégration.
  golden(compression_diesel_start a640ff40 --preset diesel_four --compression 15 --scenario start)
  # Finitions : f21ca74c -> 3df8973b. régulation : le cycle du cliquetis perd sa chaleur aux parois (Woschni), et la carte d'origine en est recalculée ; thermique et air : réseau thermique branché moteur chaud, carte du cliquetis à l'eau réelle ; conduite : pneu à sommet. Niveau +0,09 dB face à l'intégration.
  # Pneu de TNO : 3df8973b -> ce240b83. les roues motrices patinent au-delà du sommet (κ jusqu'à 5,5), où le pneu tient moins. Niveau −0,04 dB.
  # Boîte du site : 2136b6a5 -> 1ae05c11. de même. Niveau +0,24 dB.
  golden(compression_rotary bdec33cb --preset twin_rotor_13 --compression 11 --scenario lap --seconds 10)
  # Le calculateur, actif : la coupure d'allumage et ses détonations, le rupteur progressif avec une carte réglée, le
  # launch control au frein (le 0-100 s'écrit avant l'empreinte), le passage à fond, l'antipatinage.
  # Finitions : 2af90e2c -> d4162846. thermique et air : réseau thermique branché moteur chaud. Niveau −0,10 dB face à l'intégration.
  golden(ecu_ignition_cut 9943afbe --cylinders 4 --cc 2000 --bore 86 --redline 7200 --pops strong --exhaust sport --limiter ignition_cut --scenario blips)
  # Intégration : 99069727 -> 6b783b4b. La part de couple de l'avance passe par la carte du cliquetis, qui part de la carte d'origine réelle ; le calculateur garde carburant et chaleur.
  # Finitions : 6b783b4b -> 2d0b1ae4. régulation : le meilleur couple est le sommet du cycle aux pertes aux parois : +6° y coûtent, et les 15° du rupteur progressif 7,0 % (Ayala) ; thermique et air : réseau thermique branché moteur chaud, carte du cliquetis à l'eau réelle. Niveau −0,05 dB face à l'intégration.
  golden(ecu_soft_map 3a71860a --cylinders 4 --cc 2000 --bore 86 --redline 7200 --exhaust sport --limiter soft --advance 6 --lambda 0.95 --scenario blips)
  # Finitions : 7fd42b07 -> 4af3a60d. régulation : les 25° de retard du launch control coûtent 15,9 % de couple (Ayala) au lieu de 13,5 % ; thermique et air : réseau thermique branché moteur chaud, air-air ε-NTU ; conduite : pneu à sommet, et le robot du départ ne serre plus que le couple annoncé par le moteur. Niveau 0,00 dB face à l'intégration.
  # Pneu de TNO : 4af3a60d -> b25f376e. les roues motrices patinent au-delà du sommet (κ jusqu'à 2,9), où le pneu tient moins : 146 km/h à la fin au lieu de 148. Niveau −0,06 dB.
  # Boîte du site : adae9efe -> 3ec7a0ba. la seconde n'entre plus avant que les roues aient repris : 0 à 100 en 6,16 s depuis le lâcher, au lieu de 6,87. Niveau +0,15 dB.
  golden(ecu_launch_control ba91ace2 --preset hot_hatch_turbo --launch 4500 --scenario launch_control)
  # Finitions : 7d3dc773 -> be544e4d. thermique et air : réseau thermique branché moteur chaud, air-air ε-NTU ; conduite : pneu à sommet. Niveau +0,02 dB face à l'intégration.
  # Pneu de TNO : be544e4d -> 9dacd129. sous le sommet, le glissement qui passe la même force change à peine (κ jusqu'à 0,052, 0,049 avant). Niveau 0,00 dB.
  golden(ecu_flat_shift 1fd7a319 --preset hot_hatch_turbo --flat-shift 1 --scenario launch --seconds 12)
  # Finitions : 0bc683ee -> f87f7ea5. régulation : l'antipatinage retire son couple par l'inverse de la corrélation d'Ayala ; thermique et air : réseau thermique branché moteur chaud ; conduite : pneu à sommet, l'antipatinage vise un glissement κ (le sommet en sport) avec des gains placés sur la transmission. Niveau +0,04 dB face à l'intégration.
  # Pneu de TNO : f87f7ea5 -> ef3fa8fd. les roues motrices patinent au-delà du sommet (κ jusqu'à 5,7), où le pneu tient moins : 125 km/h à la fin au lieu de 128. Niveau −0,01 dB.
  golden(ecu_traction 4a8cc53c --cylinders 8 --layout cross_plane --cc 7000 --bore 99 --redline 6000 --exhaust sport --body coupe --mass 1700 --rim 19 --drive rear --traction sport --scenario launch --seconds 10)
  # L'injection : le tic d'une injection directe (sous le capot, au ralenti), la rampe commune, la recirculation et le filtre.
  # Intégration : 19ac1ec5 -> 038cacdf. La chaleur latente vient du carburant (350 kJ/kg, combustion), et la carte du cliquetis lit le refroidissement de l'injection directe.
  # Finitions : 038cacdf -> 808814ba. thermique et air : réseau thermique branché moteur chaud, carte du cliquetis à l'eau réelle. Niveau −0,14 dB face à l'intégration.
  golden(injection_direct_blips 92002e75 --preset hot_hatch_na --fuel-system direct --scenario blips)
  # Intégration : 29fbf825 -> be119bb8. La chaleur latente vient du carburant (350 kJ/kg, combustion), et la carte du cliquetis lit le refroidissement de l'injection directe.
  # Finitions : be119bb8 -> 92457b85. thermique et air : réseau thermique branché moteur chaud, carte du cliquetis à l'eau réelle. Niveau −0,12 dB face à l'intégration.
  golden(injection_direct_bay 43eb41b9 --preset hot_hatch_na --fuel-system direct --scenario idle --seconds 4 --listener bay)
  # Finitions : 4781fcd4 -> c9bb827d. thermique et air : réseau thermique branché moteur chaud, air-air ε-NTU ; conduite : pneu à sommet. Niveau −0,29 dB face à l'intégration.
  # Pneu de TNO : c9bb827d -> cab91619. sous le sommet, le glissement qui passe la même force change à peine (κ jusqu'à 0,041, 0,040 avant). Niveau +0,01 dB.
  golden(injection_common_rail ae5c75e8 --preset diesel_four --diesel-injection common_rail --scenario lap --seconds 20)
  # Finitions : 089dcc16 -> 38fa9b94. thermique et air : réseau thermique branché moteur chaud, air-air ε-NTU ; conduite : pneu à sommet. Niveau −0,19 dB face à l'intégration.
  # Pneu de TNO : 38fa9b94 -> 83156b59. sous le sommet, le glissement qui passe la même force change à peine (κ jusqu'à 0,038, 0,037 avant). Niveau +0,01 dB.
  golden(injection_diesel_egr_dpf d29429a1 --preset diesel_four --egr 1 --dpf 1 --scenario lap --seconds 20)
  # Finitions : db5318c3 -> bb46f745. thermique et air : réseau thermique branché moteur chaud ; conduite : pneu à sommet. Niveau −0,03 dB face à l'intégration.
  # Pneu de TNO : bb46f745 -> 214dcadc. sous le sommet, le glissement qui passe la même force change à peine (κ jusqu'à 0,048, 0,046 avant). Niveau +0,01 dB.
  golden(injection_petrol_egr 54836114 --preset city_14 --egr 1 --scenario lap --seconds 20)
  # La came : ralenti d'une came pointue, bascule de deux profils, déphaseur sur un tour.
  # Finitions : 84564533 -> 6693b901. thermique et air : réseau thermique branché moteur chaud, carte du cliquetis à l'eau réelle. Niveau +0,33 dB face à l'intégration.
  golden(cam_race_idle 667a52a0 --preset hot_hatch_na --scenario idle --seconds 6 --cam-duration 300 --cam-lift 13 --lsa 104)
  # Finitions : 8f78b11d -> 11622649. régulation : le cycle du cliquetis perd sa chaleur aux parois (Woschni) : la marge la plus faible passe de −2,8 à −2,3° ; thermique et air : réseau thermique branché moteur chaud, carte du cliquetis à l'eau réelle ; conduite : pneu à sommet. Niveau −0,19 dB face à l'intégration.
  # Pneu de TNO : 11622649 -> 2ed0b6ba. les roues motrices patinent au-delà du sommet (κ jusqu'à 7,6), où le pneu tient moins : 88 km/h à la fin au lieu de 90. Niveau −0,09 dB.
  # Boîte du site : 0c3906b2 -> 8a5938f8. la boîte ne monte plus un rapport pendant que les roues motrices patinent au-delà du sommet du pneu. Niveau +0,05 dB.
  golden(cam_two_step_launch c9c228f0 --preset hot_hatch_na --vvt two_step --scenario launch --seconds 10)
  # Finitions : 6b59c2ee -> 48d0daf2. thermique et air : réseau thermique branché moteur chaud, carte du cliquetis à l'eau réelle ; conduite : pneu à sommet. Niveau +0,01 dB face à l'intégration.
  # Pneu de TNO : 48d0daf2 -> b76667b1. les roues motrices patinent au-delà du sommet (κ jusqu'à 3,0), où le pneu tient moins. Niveau −0,06 dB.
  # Boîte du site : e00cb38a -> 575cc389. de même. Niveau −0,12 dB.
  golden(cam_phased_lap e1cce065 --preset hot_hatch_na --vvt phased --scenario lap --seconds 20)
  # Les culbuteurs : le choc des poussoirs au ralenti sous le capot, puis un tour avec des ressorts raides. L'affolement :
  # le son seul, tenu au-delà (8140 tr/min sur ce moteur), là où aucun rupteur ne l'arrête.
  golden(ohv_idle_bay 27bb244e --preset v8_cross_plane --cam ohv --scenario steady --rpm 900 --listener bay --seconds 2)
  # Finitions : bd8fba88 -> 4ebd1052. thermique et air : réseau thermique branché moteur chaud ; conduite : pneu à sommet. Niveau −0,04 dB face à l'intégration.
  # Pneu de TNO : 4ebd1052 -> 03f35edb. sous le sommet, le glissement qui passe la même force change à peine (κ jusqu'à 0,083, 0,073 avant). Niveau 0,00 dB.
  golden(ohv_lap_stiff a2999a31 --preset v8_cross_plane --cam ohv --springs stiff --scenario lap --seconds 20)
  golden(valve_float_bay 34072888 --preset hot_hatch_na --scenario steady --rpm 9000 --listener bay --seconds 2)
  # La régulation de pression : l'électrovanne et son PID sur le coup de gaz en quatrième ; selon le rapport, une traction qui part.
  # Finitions : 6b201abd -> 8de72f23. thermique et air : réseau thermique branché moteur chaud, air-air ε-NTU ; conduite : pneu à sommet ; fusion : le banc d'étalonnage attend que la pression soit établie, faisceau stabilisé (`identifyPlant`). Niveau −0,18 dB face à l'intégration.
  # Pneu de TNO : 8de72f23 -> 4fdd81a7. sous le sommet, le glissement qui passe la même force change à peine (κ jusqu'à 0,022, 0,022 avant). Niveau +0,04 dB.
  golden(boost_electronic 1532324b --preset hot_hatch_turbo --scenario turbo --boost-control electronic)
  # Finitions : 64bde81c -> 1ca1cdc0. thermique et air : réseau thermique branché moteur chaud, air-air ε-NTU ; conduite : pneu à sommet : la cible selon le rapport le tient près de son sommet ; fusion : le banc d'étalonnage attend que la pression soit établie, faisceau stabilisé (`identifyPlant`). Niveau −0,17 dB face à l'intégration.
  # Pneu de TNO : 1ca1cdc0 -> 2fb46805. sous le sommet, le glissement qui passe la même force change à peine (κ jusqu'à 0,113, 0,106 avant). Niveau +0,02 dB.
  golden(boost_by_gear 40e2393c --preset three_cyl_turbo --scenario launch --seconds 10 --boost-control by_gear)
  # Deux turbos, twincharger, aubes : twin_turbo.cpp, et le second sifflement.
  # Finitions : 4a3f8582 -> f8f28aa4. thermique et air : réseau thermique branché moteur chaud, air-air ε-NTU ; conduite : pneu à sommet. Niveau −0,06 dB face à l'intégration.
  # Pneu de TNO : f8f28aa4 -> 0edf18ca. sous le sommet, le glissement qui passe la même force change à peine (κ jusqu'à 0,064, 0,060 avant). Niveau −0,02 dB.
  golden(twin_parallel_v6 e629e801 --cylinders 6 --layout v --cc 3000 --bore 86 --redline 6800 --aspiration turbo --boost 1 --exhaust sport --body coupe --mass 1500 --rim 18 --drive rear --scenario turbo --seconds 12 --turbo-layout twin_parallel)
  # Finitions : 32336632 -> 03704d26. thermique et air : réseau thermique branché moteur chaud, air-air ε-NTU ; conduite : pneu à sommet. Niveau +0,04 dB face à l'intégration.
  # Pneu de TNO : 03704d26 -> 84e1d92b. sous le sommet, le glissement qui passe la même force change à peine (κ jusqu'à 0,043, 0,041 avant). Niveau +0,02 dB.
  golden(twin_sequential ee28403c --preset hot_hatch_turbo --turbo-layout twin_sequential --scenario turbo --seconds 12)
  # Finitions : 48a5fa18 -> 33937b13. thermique et air : réseau thermique branché moteur chaud, air-air ε-NTU, et le compresseur dimensionné avec lui ; conduite : pneu à sommet. Niveau +0,01 dB face à l'intégration.
  # Pneu de TNO : 33937b13 -> 4cf30b82. sous le sommet, le glissement qui passe la même force change à peine (κ jusqu'à 0,067, 0,062 avant). Niveau −0,01 dB.
  golden(twincharger 58e69d1b --preset hot_hatch_turbo --turbo-layout twincharger --scenario launch --seconds 10)
  # Finitions : c1df8a8e -> c3bb0c16. thermique et air : réseau thermique branché moteur chaud, air-air ε-NTU ; conduite : pneu à sommet. Niveau +0,08 dB face à l'intégration.
  # Pneu de TNO : c3bb0c16 -> 17d450ee. sous le sommet, le glissement qui passe la même force change à peine (κ jusqu'à 0,086, 0,080 avant). Niveau −0,08 dB.
  golden(vgt_diesel ebf5bd81 --preset diesel_four --vgt 1 --scenario turbo --seconds 12)
  # Finitions (régulation) : l'électrovanne pilote les deux soupapes d'un séquentiel, PID étalonné sur le banc des deux turbos. 960d1218 -> 76b61dc9 : réseau thermique branché moteur chaud et air-air ε-NTU, comme twin_sequential, pneu à sommet ; fusion : le banc d'étalonnage attend l'équilibre, et la précommande des petits turbos tient leurs roues à leur limite (`turboSteady`).
  # Pneu de TNO : 76b61dc9 -> fa880ab4. sous le sommet, le glissement qui passe la même force change à peine (κ jusqu'à 0,039, 0,038 avant). Niveau −0,02 dB.
  golden(twin_sequential_electronic df77b003 --preset hot_hatch_turbo --turbo-layout twin_sequential --boost-control electronic --scenario turbo --seconds 12)
  # L'air de charge : sans échangeur, air-eau, injection d'eau, protoxyde.
  # Intégration : 07dfbb8d -> 34de3f5e. La carte du cliquetis lit la charge sans échangeur (air de charge), plus chaude.
  # Finitions : 34de3f5e -> fa3b9772. régulation : le cycle du cliquetis perd sa chaleur aux parois (Woschni) ; thermique et air : réseau thermique branché moteur chaud, carte du cliquetis à l'eau réelle, l'air-air ε-NTU de série, sur lequel restent dimensionnés la boîte, l'embrayage et la carte d'origine du cliquetis ; conduite : pneu à sommet. Niveau −0,02 dB face à l'intégration.
  # Pneu de TNO : fa3b9772 -> 10927bad. sous le sommet, le glissement qui passe la même force change à peine (κ jusqu'à 0,021, 0,021 avant). Niveau +0,01 dB.
  golden(charge_none_turbo 39eb300c --preset hot_hatch_turbo --intercooler none --scenario turbo)
  # Finitions : efc2c12e -> fc147f6a. thermique et air : réseau thermique branché moteur chaud, carte du cliquetis à l'eau réelle, l'air-air ε-NTU de série, sur lequel restent dimensionnés la boîte, l'embrayage, la carte d'origine du cliquetis et le compresseur ; conduite : pneu à sommet. Niveau −0,52 dB face à l'intégration.
  # Pneu de TNO : fc147f6a -> 51502ed6. les roues motrices patinent au-delà du sommet (κ jusqu'à 11,8), où le pneu tient moins : 89 km/h à la fin au lieu de 94. Niveau −0,06 dB.
  # Boîte du site : 3faadf99 -> 496583c4. de même. Niveau +1,19 dB.
  golden(charge_water_cooler a57be7b4 --preset v8_supercharged --intercooler water --scenario launch --seconds 10)
  # Finitions : 59ac8a9c -> 4e855775. thermique et air : réseau thermique branché moteur chaud, carte du cliquetis à l'eau réelle, air-air ε-NTU ; conduite : pneu à sommet. Niveau +0,01 dB face à l'intégration.
  # Pneu de TNO : 4e855775 -> 080a45e9. sous le sommet, le glissement qui passe la même force change à peine (κ jusqu'à 0,062, 0,058 avant). Niveau +0,02 dB.
  golden(charge_water_injection 6718da22 --preset hot_hatch_turbo --water 1 --scenario launch --seconds 10)
  # Finitions : bedbec6d -> 965ba0ce. thermique et air : réseau thermique branché moteur chaud, carte du cliquetis à l'eau réelle ; conduite : pneu à sommet. Niveau −0,17 dB face à l'intégration.
  # Pneu de TNO : 965ba0ce -> 05bf9881. les roues motrices patinent au-delà du sommet (κ jusqu'à 11,1), où le pneu tient moins : 95 km/h à la fin au lieu de 97. Niveau +0,04 dB.
  # Boîte du site : 928f6266 -> e58beb41. de même. Niveau +0,25 dB.
  golden(charge_nitrous ac6eafbd --preset hot_hatch_na --nitrous 75 --scenario launch --seconds 10)
  # Le deux-temps : son cycle intégré, ses lumières, ses ratés (à leur propre générateur), puis sa chambre de détente.
  # Finitions : 6d847fab -> 0af7a40d. thermique et air : réseau thermique branché moteur chaud ; conduite : pneu à sommet. Niveau 0,00 dB face à l'intégration.
  # Pneu de TNO : 0af7a40d -> 7e10b8e0. sous le sommet, le glissement qui passe la même force change à peine (κ jusqu'à 0,026, 0,026 avant). Niveau −0,02 dB.
  # Scooter : 5ed4d39b -> 98698f7d. le film d'huile d'un deux-temps est sur son cylindre, à la température du métal, et son vilebrequin sur des roulements. Niveau ±0,09 dB.
  golden(lap_two_stroke 98698f7d --preset two_stroke_triple --scenario lap --seconds 20)
  # Finitions : fc2d68ae -> 3dbb4d96. thermique et air : réseau thermique branché moteur chaud. Niveau −0,16 dB face à l'intégration.
  # Scooter : 305408cf -> e9eeb19a. de même. Niveau ±0,10 dB.
  golden(idle_two_stroke e9eeb19a --preset two_stroke_triple --scenario idle --seconds 10)
  # Finitions : fde00d9e -> 0ad085b7. thermique et air : réseau thermique branché moteur chaud ; conduite : pneu à sommet. Niveau −0,06 dB face à l'intégration.
  # Pneu de TNO : 0ad085b7 -> 10f9ffe6. sous le sommet, le glissement qui passe la même force change à peine (κ jusqu'à 0,034, 0,034 avant). Niveau −0,02 dB.
  # Scooter : 1df94257 -> b80dd9b1. de même. Niveau ±0,02 dB.
  golden(lap_two_stroke_expansion b80dd9b1 --preset two_stroke_triple --exhaust expansion --scenario lap --seconds 20)
  # Un bicylindre comme la Trabant, sans modèle de conduite : la charge déduite du régime, et ses ratés.
  golden(steady_two_stroke_twin 941e217b --cylinders 2 --cc 595 --bore 72 --redline 4500 --cycle two_stroke --carb single --scenario steady --rpm 900 --seconds 3)
  # Les motos et les monoplaces : manetons croisés, équipage léger, ralenti à soi, turbo à moteur électrique, rappel pneumatique,
  # appui des ailerons, roue avant qui se lève, carrosserie ouverte. Nouvelles, sans rien changer aux autres.
  golden(lap_bike_four b8e357e9 --preset bike_four --scenario lap --seconds 20)
  golden(steady_cross_pins f9e72a2e --preset bike_four --cross-pins 1 --scenario steady --rpm 5000 --seconds 2)
  golden(idle_bike_crossplane d5b7b1b9 --preset bike_crossplane --scenario idle --seconds 6)
  golden(lap_bike_crossplane ccfa5517 --preset bike_crossplane --scenario lap --seconds 20)
  golden(launch_bike_supercharged a221610b --preset bike_supercharged --scenario launch --seconds 12)
  golden(lap_formula_v6 7cb87100 --preset formula_v6 --scenario lap --seconds 20)
  golden(lap_formula_v10 30c7188a --preset formula_v10 --scenario lap --seconds 20)
  golden(steady_formula_v10 a4ae4f73 --preset formula_v10 --scenario steady --rpm 17000 --seconds 2)
  golden(lean_lap 90a7ce28 --preset hot_hatch_na --lean 1.4 --prechamber passive --scenario lap --seconds 15)
  golden(lean_wltc_active 739527ca --preset hot_hatch_na --lean 2.2 --prechamber active --compression 13 --grade ron98 --scenario wltc --seconds 40)
  # Les roues d'un hôte (driving_wheels.cpp, driveline.cpp) : la caisse à une dimension à 60 Hz, quatre roues, leurs différentiels.
  # La traction et son différentiel libre ; l'intégrale de 16 cylindres, son central Torsen. Nouvelles, sans rien changer aux autres.
  # Les sons du châssis (chassis_sound.cpp, tyre_sound.cpp), sur leur banc (chassis_bench.cpp).
  # Cri en virage et roues bloquées, vibreur à 60 et 120 km/h, bandes rugueuses, gravier et bac, herbe, talonnement ;
  # Pneu de TNO : 4d029895 -> 1caa2df9. les roues motrices patinent au-delà du sommet (κ jusqu'à 6,7), où le pneu tient moins : 59 km/h à la fin au lieu de 65. Niveau −0,72 dB.
  # Boîte sur les roues d'un hôte : 406a62f4 -> 9e0fd87d. elle ne monte plus pendant que les roues patinent : 64 km/h à la fin au lieu de 59. Niveau +0,49 dB.
  golden(host_city b2a4fe8e --preset city_14 --scenario host --seconds 8)
  # La CVT (cvt.cpp, driving_cvt.cpp, variator_sound.cpp) : le trajet du site, ses rapports simulés en sport, et les roues d'un hôte. Nouvelles, sans rien
  # changer aux autres : rien d'elle ne s'exécute sur une autre boîte.
  golden(cvt_lap 4fb48d7a --preset hot_hatch_na --gearbox cvt --scenario lap)
  golden(cvt_country_sport 3d0963fb --preset city_14 --gearbox cvt --scenario lap --seconds 40 --drive-scenario country --shift-mode sport)
  golden(host_cvt 0a0190af --preset city_14 --gearbox cvt --scenario host --seconds 8)
  # Le scooter (roller_variator.cpp, driving_rollers.cpp) : son trajet, un départ après une nuit dehors, sans ses clapets, et les roues d'un hôte.
  golden(scooter_lap 6aabfb0f --preset scooter_50 --scenario lap --seconds 20)
  golden(scooter_cold 4198a6be --preset scooter_50 --scenario idle --start cold --seconds 6)
  golden(scooter_no_reed e9ae2386 --preset scooter_50 --reed 0 --scenario launch --seconds 8)
  golden(host_scooter 062af7df --preset scooter_50 --scenario host --seconds 12)
  # Pneu de TNO : 773e8cb6 -> b4bbba47. les roues motrices patinent au-delà du sommet (κ jusqu'à 2,4), où le pneu tient moins : 120 km/h à la fin au lieu de 125. Niveau −0,01 dB.
  # Boîte sur les roues d'un hôte : f22c9c80 -> c66b2522. de même : 0 à 100 km/h en 4,15 s au lieu de 4,36. Niveau −0,08 dB.
  golden(host_w16_torsen 049a56ce --preset w16_hypercar --scenario host --center-diff torsen --seconds 6)
  # Les sons du châssis (chassis_sound.cpp), sur leur banc (chassis_bench.cpp) : nouvelles, sans rien changer aux autres.
  # Crissement en virage et roues bloquées, vibreur à 60 et 120 km/h, bandes rugueuses, gravier et bac, herbe, talonnement ;
  # trois d'entre elles dans l'habitacle, où passe la caisse.
  # Pneu de TNO : 2004bcf4 -> 6420183d. les sons du châssis ne bougent pas ; le moteur qui suit le banc (`DrivingModel`) tourne sur ce pneu. Niveau 0,00 dB.
  # Boîte du site : fce8923b -> 402b9f61. les sons du châssis ne bougent pas ; la citadine qui rejoint le banc patine au départ, et la boîte attend. Niveau +0,01 dB.
  golden(chassis_turn 3ae7fcac --preset city_14 --scenario chassis --bench turn)
  # Pneu de TNO : 0be15b61 -> 541d12a3. les sons du châssis ne bougent pas ; le moteur qui suit le banc (`DrivingModel`) tourne sur ce pneu. Niveau 0,00 dB.
  # Boîte du site : 5ce6f9a3 -> 3b6e9920. de même. Niveau 0,00 dB.
  golden(chassis_lockup 53c08caf --preset city_14 --scenario chassis --bench lockup)
  # Pneu de TNO : 83c41c3f -> 2df5ec91. les sons du châssis ne bougent pas ; le moteur qui suit le banc (`DrivingModel`) tourne sur ce pneu. Niveau +0,01 dB.
  # Suspension au son : 629d6763 -> 95a27b6f. la force de l'amortisseur du banc, sa détente et sa compression à part, au lieu d'une pente moyenne sur la vitesse de débattement. Niveau 0,00 dB.
  # Boîte du site : 95a27b6f -> 2ed77c57. de même. Niveau 0,00 dB.
  golden(chassis_kerb_60 759a75a4 --preset city_14 --scenario chassis --bench kerb)
  # Pneu de TNO : 562b767b -> bf41915a. les sons du châssis ne bougent pas ; le moteur qui suit le banc (`DrivingModel`) tourne sur ce pneu. Niveau +0,05 dB.
  # Suspension au son : 2360f4ca -> b570126c. de même. Niveau 0,00 dB.
  # Boîte du site : b570126c -> 4414fb98. de même. Niveau −0,03 dB.
  golden(chassis_kerb_120 185c39d2 --preset city_14 --scenario chassis --bench kerb --kmh 120)
  # Pneu de TNO : 90b2e8c1 -> 74fdfbf4. les sons du châssis ne bougent pas ; le moteur qui suit le banc (`DrivingModel`) tourne sur ce pneu. Niveau 0,00 dB.
  # Suspension au son : 393531e7 -> 6078d198. de même. Niveau +0,01 dB.
  # Boîte du site : 6078d198 -> 4ef66dbf. de même. Niveau 0,00 dB.
  golden(chassis_rumble_cabin 1ca2a213 --preset city_14 --scenario chassis --bench rumble --listener cabin)
  # Pneu de TNO : 2b17e6a0 -> c16b653e. les sons du châssis ne bougent pas ; le moteur qui suit le banc (`DrivingModel`) tourne sur ce pneu. Niveau −0,02 dB.
  # Boîte du site : 6f599766 -> caed9a62. de même. Niveau −0,02 dB.
  golden(chassis_gravel_trap 5fd9af54 --preset city_14 --scenario chassis --bench gravel_trap)
  # Pneu de TNO : b9fee5c2 -> fb1dafb6. les sons du châssis ne bougent pas ; le moteur qui suit le banc (`DrivingModel`) tourne sur ce pneu. Niveau −0,01 dB.
  # Boîte du site : 63dc848f -> bf4a908a. la citadine arrive au banc (50 km/h) en seconde, et non en troisième montée en patinant. Niveau +1,10 dB.
  golden(chassis_gravel_road_cabin f99bdffb --preset city_14 --scenario chassis --bench gravel_road --listener cabin)
  # Pneu de TNO : 234c97f6 -> bcc521df. les sons du châssis ne bougent pas ; le moteur qui suit le banc (`DrivingModel`) tourne sur ce pneu. Niveau +0,03 dB.
  # Boîte du site : 68892fd7 -> 97037d79. de même. Niveau +0,02 dB.
  golden(chassis_grass 03c827ee --preset city_14 --scenario chassis --bench grass)
  # Pneu de TNO : c6e5f81e -> df3c2980. les sons du châssis ne bougent pas ; le moteur qui suit le banc (`DrivingModel`) tourne sur ce pneu. Niveau −0,01 dB.
  # Suspension au son : c68be442 -> 03d8ea1e. de même. Niveau +1,24 dB.
  # Boîte du site : 03d8ea1e -> 320c32fb. de même. Niveau +0,54 dB.
  golden(chassis_bottoming_cabin 5871ed22 --preset city_14 --scenario chassis --bench bottoming --listener cabin)
  # Le 0 à 100 de l'hôte, face au modèle interne au même départ : à comparer plus tard avec le WASM.
  add_test(NAME host_zero_to_100 COMMAND revforge-render --out none --preset hot_hatch_turbo --scenario host --center-diff locked --seconds 9)
  set_tests_properties(host_zero_to_100 PROPERTIES PASS_REGULAR_EXPRESSION "Host 0-100 km/h: 6\\.8[0-9][0-9] s \\(host step 1/60 s\\); internal model: 6\\.8[0-9][0-9] s")
  # La brique véhicule (étape 3, vehicle.hpp) : ses essais sur le châssis de référence et sous l'hôte de test, le son suivant le
  # modèle de la brique, et les sons du châssis ses roues réelles. Nouvelles empreintes, rien d'autre ne bouge ; de quoi comparer,
  # plus tard, le natif et le WASM.
  # Boîte sur les roues d'un hôte : 6003f9fe -> 302ecdfb. le rapport engagé en roulant l'est moteur accordé. Niveau −0,05 dB.
  # Suspension au son : 302ecdfb -> 6326d3e2. la caisse reçoit la force de la suspension, loi dégressive et frottement sec compris, au lieu de la pente des basses vitesses. Niveau 0,00 dB.
  golden(vehicle_skidpad_city ee95c8ca --preset city_14 --scenario skidpad --seconds 10)
  # Boîte sur les roues d'un hôte : 8f2dd00b -> 7beccfbc. de même. Niveau +0,11 dB.
  # Suspension au son : 7beccfbc -> 53825d9d. de même. Niveau −0,58 dB.
  golden(vehicle_slalom_host 5d09b7e0 --preset hot_hatch_turbo --scenario slalom --host on)
  # Boîte sur les roues d'un hôte : 267297a7 -> f86d29e0. de même. Niveau −0,15 dB.
  # Suspension au son : f86d29e0 -> f42ab8a6. de même. Niveau 0,00 dB.
  golden(vehicle_step_semislick 170de85c --preset flat_six --scenario step-steer --tyre semislick)
  # Boîte sur les roues d'un hôte : 8a44c1f2 -> 2a8a9bba. les rétrogradages du freinage accordent le moteur au lieu de le lancer plusieurs
  # centaines de tours trop haut. Niveau −1,04 dB.
  # Suspension au son : 2a8a9bba -> d8b1d6d9. de même. Niveau 0,00 dB.
  # Défauts vus en jeu : d8b1d6d9 -> 8418533a. à l'arrêt, la borne du pneu est celle du vecteur (tmeasy.cpp). Niveau 0,00 dB.
  golden(vehicle_brake_city 36787e7c --preset city_14 --scenario brake)
  add_test(NAME vehicle_brake_distance COMMAND revforge-render --out none --preset city_14 --scenario brake)
  set_tests_properties(vehicle_brake_distance PROPERTIES PASS_REGULAR_EXPRESSION "Braking from 100 km/h: 39\\.[0-9][0-9] m in 2\\.9[0-9] s")
  # `--fuel` se lit à sa valeur : petrol ou diesel, le carburant ; 0 ou 1, l'affichage de la consommation. Un diesel n'a pas d'étincelle.
  add_test(NAME cli_fuel_diesel COMMAND revforge-render --out none --cylinders 4 --cc 1900 --bore 82 --redline 4500 --fuel diesel --scenario steady --seconds 1 --knock 1)
  set_tests_properties(cli_fuel_diesel PROPERTIES PASS_REGULAR_EXPRESSION "Knock: none \\(no spark\\)")
endif()

# ── L'installation : l'en-tête public, les en-têtes C++, la bibliothèque, et de quoi la trouver par find_package(revforge) ──
if(NOT EMSCRIPTEN)
  include(CMakePackageConfigHelpers)
  install(TARGETS revforge_core EXPORT revforgeTargets ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR} LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR})
  install(DIRECTORY core/include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
  install(EXPORT revforgeTargets NAMESPACE revforge:: DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/revforge)
  configure_package_config_file(cmake/revforgeConfig.cmake.in ${CMAKE_CURRENT_BINARY_DIR}/revforgeConfig.cmake
                                INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/revforge)
  write_basic_package_version_file(${CMAKE_CURRENT_BINARY_DIR}/revforgeConfigVersion.cmake VERSION ${REVFORGE_VERSION} COMPATIBILITY SameMinorVersion)
  install(FILES ${CMAKE_CURRENT_BINARY_DIR}/revforgeConfig.cmake ${CMAKE_CURRENT_BINARY_DIR}/revforgeConfigVersion.cmake
          DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/revforge)
endif()
