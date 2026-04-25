cmake_minimum_required(VERSION 3.20)

project(Packeteer VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(GNUInstallDirs)

if(MSVC)
  add_compile_options(/W4)
else()
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# Header-only library target
add_library(packeteer INTERFACE)
add_library(Packeteer::packeteer ALIAS packeteer)
target_include_directories(packeteer INTERFACE
  $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)
target_compile_features(packeteer INTERFACE cxx_std_20)

add_executable(packeteer_demo src/main.cpp)
target_link_libraries(packeteer_demo PRIVATE packeteer)

enable_testing()
add_executable(test_packeteer tests/test_packeteer.cpp)
target_link_libraries(test_packeteer PRIVATE packeteer)
add_test(NAME packeteer_tests COMMAND test_packeteer)

option(PACKETEER_BENCHMARKS "Build the benchmark suite" OFF)
if(PACKETEER_BENCHMARKS)
  add_subdirectory(benchmarks)
endif()

# Install rules
include(CMakePackageConfigHelpers)

install(TARGETS packeteer
  EXPORT PacketeerTargets
)

install(DIRECTORY include/
  DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

install(EXPORT PacketeerTargets
  FILE PacketeerTargets.cmake
  NAMESPACE Packeteer::
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/Packeteer
)

configure_package_config_file(
  ${PROJECT_SOURCE_DIR}/cmake/PacketeerConfig.cmake.in
  ${PROJECT_BINARY_DIR}/PacketeerConfig.cmake
  INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/Packeteer
)

write_basic_package_version_file(
  ${PROJECT_BINARY_DIR}/PacketeerConfigVersion.cmake
  VERSION ${PROJECT_VERSION}
  COMPATIBILITY SameMajorVersion
)

install(FILES
  ${PROJECT_BINARY_DIR}/PacketeerConfig.cmake
  ${PROJECT_BINARY_DIR}/PacketeerConfigVersion.cmake
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/Packeteer
)
