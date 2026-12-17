# The native library of the example plugin.
#
# Build and test:
#   cmake --preset macos && cmake --build --preset macos && ctest --preset macos
# On Windows, use the preset "windows".
cmake_minimum_required(VERSION 3.21)

# Include the helper before project(). It sets the macOS defaults.
include(${CMAKE_CURRENT_LIST_DIR}/../core/cpp/cmake/GspNative.cmake)

project(GspExampleNative LANGUAGES CXX)
enable_testing()

# The example functions use Eigen. The core does not need it.
include(${CMAKE_CURRENT_LIST_DIR}/cmake/FindOrFetchEigen.cmake)

# Add each new source file to this list.
gsp_add_native(GspExampleNative
  SOURCES
    src/example_mesh.cpp
    src/example_points.cpp)
target_link_libraries(GspExampleNative PRIVATE Eigen3::Eigen)
