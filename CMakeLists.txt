cmake_minimum_required(VERSION 3.22)
project(Spectrolith VERSION 0.1.0 LANGUAGES C CXX)

# Motore e CLI di render non dipendono da JUCE. Il plugin si attiva con
# SPECTROLITH_PLUGIN=ON e scarica JUCE alla configurazione.
option(SPECTROLITH_PLUGIN "Compila il plugin VST3/AU con JUCE" OFF)
option(SPECTROLITH_TEST "Compila i test C++" ON)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()
if(APPLE AND NOT CMAKE_OSX_ARCHITECTURES)
  set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "" FORCE)
endif()
if(APPLE AND NOT CMAKE_OSX_DEPLOYMENT_TARGET)
  set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "" FORCE)
endif()
if(MSVC)
  add_compile_options(/utf-8)
endif()

include(FetchContent)
FetchContent_Declare(nlohmann_json
  URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
  URL_HASH SHA256=42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa)
FetchContent_MakeAvailable(nlohmann_json)

add_subdirectory(motore)
add_subdirectory(render)

if(SPECTROLITH_TEST)
  enable_testing()
  # Clone git a un tag fisso (commit 1da23a3e): più robusto degli archivi .tar.gz
  # dietro proxy che filtrano i download di GitHub.
  FetchContent_Declare(doctest
    GIT_REPOSITORY https://github.com/doctest/doctest.git
    GIT_TAG v2.4.12
    GIT_SHALLOW TRUE)
  set(DOCTEST_NO_INSTALL ON CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(doctest)
  add_subdirectory(test)
endif()

if(SPECTROLITH_PLUGIN)
  # JUCE 8.0.15: licenza AGPLv3 o commerciale, vedi README. Da 8.0.10 include l'SDK ASIO (GPLv3).
  FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.15
    GIT_SHALLOW TRUE)
  FetchContent_MakeAvailable(JUCE)
  add_subdirectory(plugin)
endif()
