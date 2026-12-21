cmake_minimum_required(VERSION 3.24)
project(obs-audio-console VERSION 1.0.0 LANGUAGES C CXX OBJCXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

# Paths to OBS source/build & Qt6 (override with -D when building against a different OBS checkout)
set(OBS_SOURCE_DIR "/Users/wmhegarty/work/personal/obs-studio" CACHE PATH "Path to obs-studio source tree")
set(OBS_BUILD_DIR "${OBS_SOURCE_DIR}/build_macos" CACHE PATH "Path to obs-studio build tree")
set(OBS_DEPS_DIR "${OBS_SOURCE_DIR}/.deps/obs-deps-2026-10-23-universal" CACHE PATH "Path to OBS deps prefix")
set(OBS_QT6_DIR "${OBS_SOURCE_DIR}/.deps/obs-deps-qt6-2026-10-23-universal" CACHE PATH "Path to OBS Qt6 prefix")
set(CODESIGN_IDENTITY "-" CACHE STRING "macOS codesign identity ('-' for ad-hoc)")

list(APPEND CMAKE_PREFIX_PATH "${OBS_QT6_DIR}")
find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)

set(LIBOBS_FRAMEWORK "${OBS_BUILD_DIR}/libobs/RelWithDebInfo/libobs.framework" CACHE PATH "Path to libobs.framework")
set(OBS_FRONTEND_API_LIB "${OBS_BUILD_DIR}/frontend/api/RelWithDebInfo/obs-frontend-api.dylib" CACHE PATH "Path to obs-frontend-api.dylib")
set(OBS_CONFIG_DIR "${OBS_BUILD_DIR}/config" CACHE PATH "Path to directory containing obsconfig.h")

if(CODESIGN_IDENTITY STREQUAL "-")
  set(CODESIGN_EXTRA_ARGS "")
else()
  set(CODESIGN_EXTRA_ARGS --options runtime --timestamp)
endif()

add_subdirectory(console)

enable_testing()
add_subdirectory(tests)

if(APPLE)
  add_subdirectory(audiounit)

  # Convenience target to install both plugins into the user's OBS Studio plugins folder
  add_custom_target(install-local
    DEPENDS obs-audio-console mac-audiounit
    COMMAND ${CMAKE_COMMAND} -E make_directory "$ENV{HOME}/Library/Application Support/obs-studio/plugins"
    COMMAND ${CMAKE_COMMAND} -E rm -rf
            "$ENV{HOME}/Library/Application Support/obs-studio/plugins/obs-audio-console.plugin"
            "$ENV{HOME}/Library/Application Support/obs-studio/plugins/mac-audiounit.plugin"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            "$<TARGET_BUNDLE_DIR:obs-audio-console>"
            "$ENV{HOME}/Library/Application Support/obs-studio/plugins/obs-audio-console.plugin"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            "$<TARGET_BUNDLE_DIR:mac-audiounit>"
            "$ENV{HOME}/Library/Application Support/obs-studio/plugins/mac-audiounit.plugin"
    COMMENT "Installing obs-audio-console.plugin and mac-audiounit.plugin to OBS plugins folder"
  )
endif()
