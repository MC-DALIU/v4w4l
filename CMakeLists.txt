cmake_minimum_required(VERSION 3.20)
project(v4w4l VERSION 1.0.0 LANGUAGES CXX)
# Release tag used by packaging metadata (pre-release until a real-hardware pass).
# Release tag shown in the About page and used for the package versions below.
# A plain guard (not CACHE) so bumping it here always wins over a stale cache.
if(NOT DEFINED V4W_RELEASE_TAG)
    set(V4W_RELEASE_TAG "1.0.0-rc10")
endif()
# Ecosystem-specific spellings of the same pre-release version.
string(REPLACE "-" "" V4W_PKG_VERSION_ALNUM "${V4W_RELEASE_TAG}")   # 1.0.0rc10 (pacman/rpm)
string(REPLACE "-" "~" V4W_PKG_VERSION_DEB "${V4W_RELEASE_TAG}")    # 1.0.0~rc10 (deb)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(GNUInstallDirs)
find_package(PkgConfig REQUIRED)
pkg_check_modules(PIPEWIRE REQUIRED IMPORTED_TARGET libpipewire-0.3)
pkg_check_modules(FFTW3F REQUIRED IMPORTED_TARGET fftw3f)
pkg_check_modules(SNDFILE REQUIRED IMPORTED_TARGET sndfile)
find_package(Qt6 REQUIRED COMPONENTS Widgets Network)
find_path(NLOHMANN_JSON_INCLUDE_DIR nlohmann/json.hpp REQUIRED)

add_library(v4w_core INTERFACE)
target_include_directories(v4w_core INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${NLOHMANN_JSON_INCLUDE_DIR})
target_compile_features(v4w_core INTERFACE cxx_std_20)

add_executable(v4wd src/daemon/main.cpp)
target_link_libraries(v4wd PRIVATE
    v4w_core
    PkgConfig::PIPEWIRE
    PkgConfig::FFTW3F
    PkgConfig::SNDFILE)

file(GLOB V4W_GUI_SOURCES CONFIGURE_DEPENDS src/gui/*.cpp)
list(REMOVE_ITEM V4W_GUI_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/src/gui/main.cpp)
add_library(v4w_gui STATIC ${V4W_GUI_SOURCES})
set_target_properties(v4w_gui PROPERTIES AUTOMOC ON)
target_include_directories(v4w_gui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src ${NLOHMANN_JSON_INCLUDE_DIR})
# Surfaced on the About page; keep in sync with packaging metadata.
target_compile_definitions(v4w_gui PRIVATE
    V4W_VERSION="${PROJECT_VERSION}"
    V4W_RELEASE_TAG="${V4W_RELEASE_TAG}")
target_link_libraries(v4w_gui PUBLIC Qt6::Widgets Qt6::Network)

add_executable(v4w-gui src/gui/main.cpp)
target_link_libraries(v4w-gui PRIVATE v4w_gui)

include(CTest)
if(BUILD_TESTING)
find_package(Qt6 REQUIRED COMPONENTS Test)

add_executable(ui_dsp_regression_test tests/ui_dsp_regression_test.cpp)
target_link_libraries(ui_dsp_regression_test PRIVATE v4w_core PkgConfig::FFTW3F PkgConfig::SNDFILE)
add_test(NAME ui_dsp_regression COMMAND ui_dsp_regression_test)

add_executable(effects_test tests/effects_test.cpp)
target_link_libraries(effects_test PRIVATE v4w_core PkgConfig::FFTW3F PkgConfig::SNDFILE)
add_test(NAME effects COMMAND effects_test)

add_executable(limiter_test tests/limiter_test.cpp)
target_link_libraries(limiter_test PRIVATE v4w_core PkgConfig::FFTW3F PkgConfig::SNDFILE)
add_test(NAME output_limiter COMMAND limiter_test)

add_executable(meter_history_test tests/meter_history_test.cpp)
target_link_libraries(meter_history_test PRIVATE v4w_core)
add_test(NAME meter_history COMMAND meter_history_test)

add_executable(meter_protocol_test tests/meter_history_test.cpp)
target_compile_definitions(meter_protocol_test PRIVATE V4W_METER_DAEMON_TEST)
target_link_libraries(meter_protocol_test PRIVATE v4w_core PkgConfig::PIPEWIRE PkgConfig::FFTW3F PkgConfig::SNDFILE)
add_test(NAME meter_protocol COMMAND meter_protocol_test)
set_tests_properties(meter_protocol PROPERTIES TIMEOUT 30)

add_executable(control_policy_test tests/control_policy_test.cpp)
target_link_libraries(control_policy_test PRIVATE v4w_core)
add_test(NAME control_policy COMMAND control_policy_test)

add_executable(daemon_protocol_test tests/daemon_protocol_test.cpp)
target_link_libraries(daemon_protocol_test PRIVATE v4w_core PkgConfig::PIPEWIRE PkgConfig::FFTW3F PkgConfig::SNDFILE)
add_test(NAME daemon_protocol COMMAND daemon_protocol_test)
set_tests_properties(daemon_protocol PROPERTIES TIMEOUT 30)

add_executable(route_recovery_test tests/route_recovery_test.cpp)
target_link_libraries(route_recovery_test PRIVATE v4w_core PkgConfig::PIPEWIRE PkgConfig::FFTW3F PkgConfig::SNDFILE)
add_test(NAME route_recovery COMMAND route_recovery_test)

add_executable(gui_ui_test tests/gui_ui_test.cpp)
set_target_properties(gui_ui_test PROPERTIES AUTOMOC ON)
target_link_libraries(gui_ui_test PRIVATE v4w_gui Qt6::Test)
add_test(NAME gui_ui COMMAND gui_ui_test)
set_tests_properties(gui_ui PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 60)

add_executable(dsp_test tests/dsp_test.cpp)
target_link_libraries(dsp_test PRIVATE v4w_core PkgConfig::FFTW3F PkgConfig::SNDFILE)
add_test(NAME dsp COMMAND dsp_test)

add_executable(conv_test tests/conv_test.cpp)
target_link_libraries(conv_test PRIVATE v4w_core PkgConfig::FFTW3F PkgConfig::SNDFILE)
add_test(NAME convolver COMMAND conv_test)

add_executable(conv_stereo_test tests/conv_stereo_test.cpp)
target_link_libraries(conv_stereo_test PRIVATE v4w_core PkgConfig::FFTW3F PkgConfig::SNDFILE)
add_test(NAME convolver_true_stereo COMMAND conv_stereo_test)

add_executable(vpf_test tests/vpf_test.cpp)
target_link_libraries(vpf_test PRIVATE v4w_core)

add_executable(vpf_sanitise_test tests/vpf_sanitise_test.cpp)
target_link_libraries(vpf_sanitise_test PRIVATE v4w_core)
add_test(NAME vpf_sanitise COMMAND vpf_sanitise_test)

add_executable(vpf_export_test tests/vpf_export_test.cpp)
target_link_libraries(vpf_export_test PRIVATE v4w_core)
add_test(NAME vpf_export COMMAND vpf_export_test)

add_executable(vpf_sweep tests/vpf_sweep.cpp)
target_link_libraries(vpf_sweep PRIVATE v4w_core)
add_test(NAME preset_sweep COMMAND vpf_sweep ${CMAKE_CURRENT_SOURCE_DIR}/tests/data/presets)
endif()

configure_file(packaging/v4w.service.in ${CMAKE_CURRENT_BINARY_DIR}/v4w.service @ONLY)

install(TARGETS v4wd v4w-gui RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
# systemd only searches <prefix>/lib/systemd/user, so do not use the
# distro libdir here (Fedora would produce lib64/systemd/user).
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/v4w.service DESTINATION lib/systemd/user)
install(FILES packaging/io.github.v4w4l.V4W4L.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES packaging/v4w4l.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps RENAME io.github.v4w4l.V4W4L.svg)
install(FILES packaging/io.github.v4w4l.V4W4L.metainfo.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
install(DIRECTORY schema DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/v4w4l)
install(FILES README.md LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/v4w4l)

# ---------------------------------------------------------------------------
# Native packages (optional): `cpack -G DEB`, `-G RPM`, `-G TGZ`
# Arch users get a pacman package from packaging/aur/ instead.
# ---------------------------------------------------------------------------
set(CPACK_PACKAGE_NAME "v4w4l")
set(CPACK_PACKAGE_VENDOR "V4W4L contributors")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "ViPER4Windows-style playback DSP for PipeWire")
set(CPACK_PACKAGE_DESCRIPTION "Native Linux/PipeWire playback DSP with a Qt6 control panel: 18-band EQ, bass, clarity, Cure+, tube, compressor, Smart Volume, reverb, 3D, VHE, convolution and a true-peak safety limiter.")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_DEBIAN_PACKAGE_VERSION "${V4W_PKG_VERSION_DEB}")
set(CPACK_RPM_PACKAGE_VERSION "${V4W_PKG_VERSION_ALNUM}")
set(CPACK_PACKAGE_CONTACT "MC-DALIU <2263157943@qq.com>")
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE")
set(CPACK_RESOURCE_FILE_README "${CMAKE_CURRENT_SOURCE_DIR}/README.md")
set(CPACK_PACKAGE_HOMEPAGE_URL "https://github.com/MC-DALIU/v4w4l")

# Debian / Ubuntu
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "MC-DALIU <2263157943@qq.com>")
set(CPACK_DEBIAN_PACKAGE_SECTION "sound")
set(CPACK_DEBIAN_PACKAGE_PRIORITY "optional")
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_PACKAGE_RECOMMENDS "wireplumber")
set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)

# Fedora / RHEL
set(CPACK_RPM_PACKAGE_LICENSE "GPL-3.0-only")
set(CPACK_RPM_PACKAGE_GROUP "Applications/Multimedia")
set(CPACK_RPM_PACKAGE_REQUIRES "pipewire, qt6-qtbase, fftw-libs-single, libsndfile")
set(CPACK_RPM_PACKAGE_SUGGESTS "wireplumber")
set(CPACK_RPM_FILE_NAME RPM-DEFAULT)
set(CPACK_RPM_EXCLUDE_FROM_AUTO_FILELIST_ADDITION "/usr/lib/systemd/user")

include(CPack)
