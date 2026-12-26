# SPDX-License-Identifier: MIT
cmake_minimum_required(VERSION 3.16)

if(DEFINED ENV{VITASDK} AND NOT DEFINED CMAKE_TOOLCHAIN_FILE)
    set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "VitaSDK toolchain file")
endif()

project(VitaNet VERSION 1.0.0 LANGUAGES C)

if(NOT VITA)
    message(FATAL_ERROR "VitaNet requires the PS Vita (VitaSDK) toolchain")
endif()

add_library(VitaNet STATIC
    src/vnet_pkt.c
    src/vnet_vita.c
)
add_library(VitaNet::VitaNet ALIAS VitaNet)

set_target_properties(VitaNet PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF
)

target_include_directories(VitaNet
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_compile_options(VitaNet PRIVATE
    -Wall -Wextra -Wno-unused-parameter
    -ffunction-sections -fdata-sections
    -mcpu=cortex-a9 -mfpu=neon
)

target_link_libraries(VitaNet PUBLIC
    SceNet_stub
    SceNetCtl_stub
    SceHttp_stub
    SceSsl_stub
    SceSysmodule_stub
)

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

install(TARGETS VitaNet
    EXPORT VitaNetTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
)
install(DIRECTORY include/vitanet DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(EXPORT VitaNetTargets
    FILE VitaNetTargets.cmake
    NAMESPACE VitaNet::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/VitaNet
)
configure_package_config_file(
    cmake/VitaNetConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/VitaNetConfig.cmake"
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/VitaNet
)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/VitaNetConfigVersion.cmake"
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/VitaNetConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/VitaNetConfigVersion.cmake"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/VitaNet
)
configure_file(
    cmake/vitanet.pc.in
    "${CMAKE_CURRENT_BINARY_DIR}/vitanet.pc"
    @ONLY
)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/vitanet.pc"
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/pkgconfig
)
