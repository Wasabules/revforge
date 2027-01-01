# Plusieurs voitures qui sonnent en même temps, un fil par voiture, et ce que cela coûte : le moteur audio et le banc (engine/), la ligne de
# commande qui les essaie sans téléphone (cli/), et la bibliothèque native de l'application Android (app/cpp). Voir README.fr.md.
#
#   cmake -S android -B android/build/host -G Ninja && cmake --build android/build/host
#   ./android/build/host/revforge-voices bench
cmake_minimum_required(VERSION 3.20)
project(revforge_voices LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
# `thread` ou `address,undefined` : le cœur de Revforge est instrumenté avec le reste.
set(REVFORGE_SANITIZE "" CACHE STRING "Options de -fsanitize= (essais)")
if(REVFORGE_SANITIZE)
  add_compile_options(-fsanitize=${REVFORGE_SANITIZE} -fno-omit-frame-pointer -g)
  add_link_options(-fsanitize=${REVFORGE_SANITIZE})
endif()

# Seule la bibliothèque sert ici : les essais et la ligne de commande du dépôt ne se construisent pas.
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/.. ${CMAKE_CURRENT_BINARY_DIR}/revforge EXCLUDE_FROM_ALL)

find_package(Threads REQUIRED)
add_library(revforge_voices STATIC engine/platform.cpp engine/limiter.cpp engine/voice.cpp engine/engine.cpp engine/paced_output.cpp engine/bench.cpp engine/report.cpp)
target_include_directories(revforge_voices PUBLIC engine)
target_link_libraries(revforge_voices PUBLIC revforge_core Threads::Threads)
target_compile_options(revforge_voices PRIVATE -Wall -Wextra -Wpedantic)

if(ANDROID)
  add_library(revforge_phone SHARED app/cpp/aaudio_output.cpp app/cpp/jni.cpp)
  target_link_libraries(revforge_phone PRIVATE revforge_voices aaudio log)
  target_compile_options(revforge_phone PRIVATE -Wall -Wextra -fvisibility=hidden)
  # Rien d'autre n'en sort que ce que Java appelle, et des pages de 16 Ko (Android 15 et plus).
  target_link_options(revforge_phone PRIVATE -Wl,--exclude-libs,ALL -Wl,--gc-sections -Wl,-z,max-page-size=16384)
else()
  add_executable(revforge-voices cli/main.cpp)
  target_link_libraries(revforge-voices PRIVATE revforge_voices)
  target_compile_options(revforge-voices PRIVATE -Wall -Wextra -Wpedantic)
  add_executable(revforge-voices-tests tests/engine_test.cpp)
  target_include_directories(revforge-voices-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../tests/vendor)
  target_link_libraries(revforge-voices-tests PRIVATE revforge_voices)
endif()
