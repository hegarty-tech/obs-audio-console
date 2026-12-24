set(CONSOLE_SRC "${CMAKE_SOURCE_DIR}/console/src")
get_filename_component(LIBOBS_DIR "${LIBOBS_FRAMEWORK}" DIRECTORY)

function(console_add_test name)
  add_executable(test_${name} test_${name}.cpp ${ARGN})
  target_include_directories(test_${name} PRIVATE
    "${CONSOLE_SRC}"
    "${OBS_SOURCE_DIR}/libobs"
    "${OBS_CONFIG_DIR}"
    "${OBS_DEPS_DIR}/include"
  )
  target_link_libraries(test_${name} PRIVATE "${LIBOBS_FRAMEWORK}")
  set_target_properties(test_${name} PROPERTIES
    AUTOMOC OFF
    BUILD_RPATH "${LIBOBS_DIR};${OBS_DEPS_DIR}/lib;${OBS_QT6_DIR}/lib"
  )
  add_test(NAME ${name} COMMAND test_${name})
endfunction()

console_add_test(input_routing "${CONSOLE_SRC}/ConsoleInputRouting.cpp")
console_add_test(input_source "${CONSOLE_SRC}/ConsoleInputRouting.cpp" "${CONSOLE_SRC}/ConsoleInputSource.cpp")
target_link_libraries(test_input_source PRIVATE Qt6::Core)

if(APPLE)
  console_add_test(input_menu
    "${CONSOLE_SRC}/ConsoleAudioDevices.cpp" "${CONSOLE_SRC}/ConsoleAudioDevices.hpp"
    "${CONSOLE_SRC}/ConsoleInputRouting.cpp"
    "${CONSOLE_SRC}/ConsoleInputSlot.cpp" "${CONSOLE_SRC}/ConsoleInputSlot.hpp"
    "${CONSOLE_SRC}/ConsoleInputSource.cpp"
  )
  set_target_properties(test_input_menu PROPERTIES AUTOMOC ON)
  target_link_libraries(test_input_menu PRIVATE Qt6::Widgets "-framework CoreAudio" "-framework CoreFoundation")

  console_add_test(label_style "${CONSOLE_SRC}/ConsoleLabelStyle.cpp")
  target_link_libraries(test_label_style PRIVATE Qt6::Widgets)

  # The whole dock, off-screen, with stand-ins for the OBS window
  file(GLOB CONSOLE_DOCK_SRC CONFIGURE_DEPENDS "${CONSOLE_SRC}/Console*.cpp" "${CONSOLE_SRC}/Console*.hpp")
  console_add_test(main_fader ${CONSOLE_DOCK_SRC})
  set_target_properties(test_main_fader PROPERTIES AUTOMOC ON)
  target_include_directories(test_main_fader PRIVATE "${OBS_SOURCE_DIR}/frontend/api")
  target_link_libraries(test_main_fader PRIVATE Qt6::Widgets
    "-framework CoreAudio" "-framework CoreFoundation" "-framework CoreMIDI")

  set_tests_properties(input_menu label_style main_fader PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORM_PLUGIN_PATH=${OBS_QT6_DIR}/plugins/platforms")
endif()

console_add_test(midi_input "${CONSOLE_SRC}/ConsoleMidiInput.cpp")
target_link_libraries(test_midi_input PRIVATE Qt6::Core)

console_add_test(midi_feedback "${CONSOLE_SRC}/ConsoleMidiFeedback.cpp")
target_link_libraries(test_midi_feedback PRIVATE Qt6::Core)
