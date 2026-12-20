add_library(mac-audiounit MODULE
  src/AUPlugin.h
  src/AUPlugin.mm
  src/audio-unit-filter.mm
)

set_source_files_properties(src/AUPlugin.mm src/audio-unit-filter.mm
  PROPERTIES COMPILE_OPTIONS "-fobjc-arc"
)

target_include_directories(mac-audiounit PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/src"
  "${OBS_SOURCE_DIR}/libobs"
  "${OBS_CONFIG_DIR}"
  "${OBS_DEPS_DIR}/include"
)

target_link_libraries(mac-audiounit PRIVATE
  "${LIBOBS_FRAMEWORK}"
  "-framework AppKit"
  "-framework AudioToolbox"
  "-framework AVFoundation"
  "-framework AVFAudio"
  "-framework CoreAudioKit"
  "-framework CoreFoundation"
  "-framework Foundation"
)

set_target_properties(mac-audiounit PROPERTIES
  BUNDLE TRUE
  BUNDLE_EXTENSION "plugin"
  MACOSX_BUNDLE_BUNDLE_NAME "mac-audiounit"
  MACOSX_BUNDLE_GUI_IDENTIFIER "com.hegarty-tech.mac-audiounit"
  MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
  MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
  PREFIX ""
  BUILD_RPATH "@executable_path/../Frameworks;@loader_path/.."
  INSTALL_RPATH "@executable_path/../Frameworks"
)

add_custom_command(TARGET mac-audiounit POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory
          "${CMAKE_CURRENT_SOURCE_DIR}/data"
          "$<TARGET_BUNDLE_DIR:mac-audiounit>/Contents/Resources"
  COMMAND /usr/bin/codesign --force ${CODESIGN_EXTRA_ARGS} --sign "${CODESIGN_IDENTITY}" "$<TARGET_BUNDLE_DIR:mac-audiounit>"
  VERBATIM
  COMMENT "Bundling resources and signing mac-audiounit.plugin"
)
