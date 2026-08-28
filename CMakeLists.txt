cmake_minimum_required(VERSION 3.24)
project(simple-updater VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(cmake/FetchBLAKE3.cmake)
include(cmake/FetchDeps.cmake)
include(cmake/FetchHDiffPatch.cmake)
include(cmake/FetchMonocypher.cmake)

find_package(CURL REQUIRED)

add_library(updater STATIC
  src/lib/hash.cpp
  src/lib/path_safety.cpp
  src/lib/inventory.cpp
  src/lib/manifest.cpp
  src/lib/content_roots.cpp
  src/lib/planner.cpp
  src/lib/hdiff.cpp
  src/lib/apply.cpp
  src/lib/patch_format.cpp
  src/lib/pack_ops.cpp
  src/lib/sign.cpp
  src/lib/download.cpp
  src/lib/client.cpp
  src/lib/c_api.cpp
)
add_library(updater::updater ALIAS updater)

target_include_directories(updater
  PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
  PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src/lib
)

target_link_libraries(updater
  PUBLIC nlohmann_json::nlohmann_json
  PRIVATE blake3_c hdiffpatch monocypher CURL::libcurl
)

if(WIN32)
  target_compile_definitions(updater PRIVATE UPDATER_WINDOWS=1)
endif()

add_executable(updater-pack src/pack/main.cpp)
target_include_directories(updater-pack PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src/lib)
target_link_libraries(updater-pack PRIVATE updater::updater CLI11::CLI11)

add_executable(updater-host src/host/main.cpp)
target_link_libraries(updater-host PRIVATE updater::updater CLI11::CLI11)

enable_testing()
add_subdirectory(tests)
