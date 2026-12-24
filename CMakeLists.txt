cmake_minimum_required(VERSION 3.24)
project(obs-audio-console VERSION 1.2.0 LANGUAGES C CXX OBJCXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

# Where to find OBS and Qt. scripts/fetch-obs-sdk.sh downloads everything into OBS_SDK_DIR;
# set OBS_BUILD_DIR to use your own OBS build instead.
set(OBS_SDK_DIR "${CMAKE_SOURCE_DIR}/.obs-sdk" CACHE PATH "Folder created by scripts/fetch-obs-sdk.sh")
set(OBS_BUILD_DIR "" CACHE PATH "Optional: OBS build tree (e.g. obs-studio/build_macos) to use instead of the SDK's OBS")

if(OBS_BUILD_DIR)
  get_filename_component(_obs_source "${OBS_BUILD_DIR}" DIRECTORY)
  set(_libobs "${OBS_BUILD_DIR}/libobs/RelWithDebInfo/libobs.framework")
  set(_frontend_api "${OBS_BUILD_DIR}/frontend/api/RelWithDebInfo/obs-frontend-api.dylib")
  set(_obs_config "${OBS_BUILD_DIR}/config")
else()
  set(_obs_source "${OBS_SDK_DIR}/obs-studio")
  set(_libobs "${OBS_SDK_DIR}/frameworks/libobs.framework")
  set(_frontend_api "${OBS_SDK_DIR}/frameworks/obs-frontend-api.dylib")
  set(_obs_config "${OBS_SDK_DIR}/config")
endif()

set(OBS_SOURCE_DIR "${_obs_source}" CACHE PATH "Path to obs-studio source tree")
set(OBS_DEPS_DIR "${OBS_SDK_DIR}/deps" CACHE PATH "Path to OBS deps prefix")
set(OBS_QT6_DIR "${OBS_SDK_DIR}/qt6" CACHE PATH "Path to OBS Qt6 prefix")
set(LIBOBS_FRAMEWORK "${_libobs}" CACHE PATH "Path to libobs.framework")
set(OBS_FRONTEND_API_LIB "${_frontend_api}" CACHE FILEPATH "Path to obs-frontend-api.dylib")
set(OBS_CONFIG_DIR "${_obs_config}" CACHE PATH "Path to directory containing obsconfig.h")

foreach(_path OBS_SOURCE_DIR OBS_DEPS_DIR OBS_QT6_DIR LIBOBS_FRAMEWORK OBS_FRONTEND_API_LIB OBS_CONFIG_DIR)
  if(NOT EXISTS "${${_path}}")
    message(FATAL_ERROR "${_path} not found: ${${_path}}\n"
                        "Run scripts/fetch-obs-sdk.sh, delete the build folder, and configure again.")
  endif()
endforeach()

set(CODESIGN_IDENTITY "-" CACHE STRING "macOS codesign identity ('-' for ad-hoc)")

list(APPEND CMAKE_PREFIX_PATH "${OBS_QT6_DIR}")
find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)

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
