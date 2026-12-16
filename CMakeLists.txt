cmake_minimum_required(VERSION 3.16)
project(vic-engine-lite CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
add_executable(vic-lite
  src/main.cpp
  engine/core.cpp
  engine/renderer.cpp
  engine/captions.cpp
  engine/animation.cpp
  engine/logic.cpp
  engine/audio.cpp
  engine/engine.cpp
  engine/avatars.cpp
  engine/viccpp.cpp
  engine/r6.cpp
  engine/accessories.cpp
  engine/templates.cpp
  vicfet/vicfet.cpp
  vicbots/vicbots.cpp)
target_compile_options(vic-lite PRIVATE -O3 -Wall)
find_package(Threads REQUIRED)
find_package(PNG REQUIRED)
target_link_libraries(vic-lite PRIVATE Threads::Threads PNG::PNG)
