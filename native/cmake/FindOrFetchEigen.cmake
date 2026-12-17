# Provides the target Eigen3::Eigen for the example plugin and for the core tests.
#
# This file uses an installed Eigen 3 if find_package finds one. If not, it downloads
# Eigen 3.4.0 into the build folder. Eigen is a header-only library, so its own
# CMakeLists.txt does not run.

if(TARGET Eigen3::Eigen)
  return()
endif()

find_package(Eigen3 CONFIG QUIET)
if(TARGET Eigen3::Eigen)
  message(STATUS "Eigen: found version ${Eigen3_VERSION} in ${Eigen3_DIR}")
  return()
endif()

include(FetchContent)
if(POLICY CMP0135)
  # The downloaded files get the time of the extraction.
  cmake_policy(SET CMP0135 NEW)
endif()
FetchContent_Declare(eigen
  URL https://gitlab.com/libeigen/eigen/-/archive/3.4.0/eigen-3.4.0.tar.gz
  URL_HASH SHA256=8586084f71f9bde545ee7fa6d00288b264a2b7ac3607b974e54d13e7162c1c72
  # This folder does not exist. FetchContent then does not run the CMakeLists.txt of Eigen.
  SOURCE_SUBDIR gsp-no-cmake)
FetchContent_MakeAvailable(eigen)
message(STATUS "Eigen: downloaded version 3.4.0 to ${eigen_SOURCE_DIR}")

# An imported target makes the Eigen headers system headers: they give no warnings.
add_library(Eigen3::Eigen INTERFACE IMPORTED GLOBAL)
set_target_properties(Eigen3::Eigen PROPERTIES
  INTERFACE_INCLUDE_DIRECTORIES "${eigen_SOURCE_DIR}")
