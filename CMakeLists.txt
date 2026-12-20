cmake_minimum_required(VERSION 3.24)
project(obs-audio-console VERSION 1.0.0 LANGUAGES C CXX OBJCXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

# Paths to local OBS source/build & Qt6 (override via -D if building elsewhere)
set(OBS_SOURCE_DIR "/Users/wmhegarty/work/personal/obs-studio" CACHE PATH "Path to obs-studio source tree")
set(OBS_BUILD_DIR "${OBS_SOURCE_DIR}/build_macos" CACHE PATH "Path to obs-studio build tree")
set(OBS_DEPS_DIR "${OBS_SOURCE_DIR}/.deps/obs-deps-2026-10-23-universal" CACHE PATH "Path to OBS deps prefix")
set(OBS_QT6_DIR "${OBS_SOURCE_DIR}/.deps/obs-deps-qt6-2026-10-23-universal" CACHE PATH "Path to OBS Qt6 prefix")

list(APPEND CMAKE_PREFIX_PATH "${OBS_QT6_DIR}")
find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)

set(LIBOBS_FRAMEWORK "${OBS_BUILD_DIR}/libobs/RelWithDebInfo/libobs.framework")
set(OBS_FRONTEND_API_LIB "${OBS_BUILD_DIR}/frontend/api/RelWithDebInfo/obs-frontend-api.dylib")

add_library(obs-audio-console MODULE
  src/plugin-main.cpp
  src/ConsoleConfig.cpp
  src/ConsoleConfig.hpp
  src/ConsoleTheme.hpp
  src/ConsoleMidi.cpp
  src/ConsoleMidi.hpp
  src/ConsoleWidgets.cpp
  src/ConsoleWidgets.hpp
  src/ConsoleInserts.cpp
  src/ConsoleInserts.hpp
  src/ConsoleChannelStrip.cpp
  src/ConsoleChannelStrip.hpp
  src/ConsoleDock.cpp
  src/ConsoleDock.hpp
)

if(APPLE)
  target_sources(obs-audio-console PRIVATE src/macos-window-level.mm)
  set_source_files_properties(src/macos-window-level.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
endif()

target_include_directories(obs-audio-console PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/src"
  "${OBS_SOURCE_DIR}/libobs"
  "${OBS_BUILD_DIR}/config"
  "${OBS_SOURCE_DIR}/frontend/api"
  "${OBS_DEPS_DIR}/include"
)

target_link_libraries(obs-audio-console PRIVATE
  Qt6::Core
  Qt6::Gui
  Qt6::Widgets
  "${LIBOBS_FRAMEWORK}"
  "${OBS_FRONTEND_API_LIB}"
)

if(APPLE)
  target_link_libraries(obs-audio-console PRIVATE
    "-framework AppKit"
    "-framework CoreFoundation"
    "-framework CoreMIDI"
  )

  set_target_properties(obs-audio-console PROPERTIES
    BUNDLE TRUE
    BUNDLE_EXTENSION "plugin"
    MACOSX_BUNDLE_BUNDLE_NAME "obs-audio-console"
    MACOSX_BUNDLE_GUI_IDENTIFIER "com.hegarty-tech.obs-audio-console"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
    MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
    PREFIX ""
    BUILD_RPATH "@executable_path/../Frameworks;@loader_path/.."
    INSTALL_RPATH "@executable_path/../Frameworks"
  )

  # Match OBS's @rpath linkage for libobs and obs-frontend-api
  add_custom_command(TARGET obs-audio-console POST_BUILD
    COMMAND /usr/bin/install_name_tool -change "${OBS_FRONTEND_API_LIB}" "@rpath/obs-frontend-api.dylib"
            "$<TARGET_FILE:obs-audio-console>" || true
    COMMAND /usr/bin/codesign --force --sign - "$<TARGET_BUNDLE_DIR:obs-audio-console>"
    COMMENT "Fixing plugin rpaths and ad-hoc signing obs-audio-console.plugin"
  )
endif()
