# L'exemple minimal, construit contre une bibliothèque installée :
#   cmake -S . -B build && cmake --build build && cmake --install build --prefix /chemin/vers/revforge   (à la racine)
#   cmake -S examples/cpp -B build-example -DCMAKE_PREFIX_PATH=/chemin/vers/revforge && cmake --build build-example
#   ./build-example/minimal voiture.wav hot_hatch_na
cmake_minimum_required(VERSION 3.20)
project(revforge_minimal LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(revforge 0.1 REQUIRED)

add_executable(minimal minimal.cpp)
target_link_libraries(minimal PRIVATE revforge::revforge)
