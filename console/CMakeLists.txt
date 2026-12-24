add_library(obs-audio-console MODULE
  src/plugin-main.cpp
  src/ConsoleAudioDevices.cpp
  src/ConsoleAudioDevices.hpp
  src/ConsoleConfig.cpp
  src/ConsoleConfig.hpp
  src/ConsoleLabelStyle.cpp
  src/ConsoleLabelStyle.hpp
  src/ConsoleTheme.hpp
  src/ConsoleMidi.cpp
  src/ConsoleMidi.hpp
  src/ConsoleMidiFeedback.cpp
  src/ConsoleMidiFeedback.hpp
  src/ConsoleMidiInput.cpp
  src/ConsoleMidiInput.hpp
  src/ConsoleWidgets.cpp
  src/ConsoleWidgets.hpp
  src/ConsoleInputRouting.cpp
  src/ConsoleInputRouting.hpp
  src/ConsoleInputSlot.cpp
  src/ConsoleInputSlot.hpp
  src/ConsoleInputSource.cpp
  src/ConsoleInputSource.hpp
  src/ConsoleTrackLevel.cpp
  src/ConsoleTrackLevel.hpp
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
  "${OBS_CONFIG_DIR}"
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
    "-framework CoreAudio"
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

  add_custom_command(TARGET obs-audio-console POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/data"
            "$<TARGET_BUNDLE_DIR:obs-audio-console>/Contents/Resources"
    COMMAND /usr/bin/install_name_tool -change "${OBS_FRONTEND_API_LIB}" "@rpath/obs-frontend-api.dylib"
            "$<TARGET_FILE:obs-audio-console>"
    COMMAND /usr/bin/codesign --force ${CODESIGN_EXTRA_ARGS} --sign "${CODESIGN_IDENTITY}" "$<TARGET_BUNDLE_DIR:obs-audio-console>"
    VERBATIM
    COMMENT "Bundling resources, fixing rpaths, and signing obs-audio-console.plugin"
  )
endif()
