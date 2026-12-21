set(CONSOLE_SRC "${CMAKE_SOURCE_DIR}/console/src")

add_executable(test_input_routing test_input_routing.cpp "${CONSOLE_SRC}/ConsoleInputRouting.cpp")
target_include_directories(test_input_routing PRIVATE
  "${CONSOLE_SRC}"
  "${OBS_SOURCE_DIR}/libobs"
  "${OBS_CONFIG_DIR}"
  "${OBS_DEPS_DIR}/include"
)
target_link_libraries(test_input_routing PRIVATE "${LIBOBS_FRAMEWORK}")
set_target_properties(test_input_routing PROPERTIES
  AUTOMOC OFF
  BUILD_RPATH "${OBS_BUILD_DIR}/libobs/RelWithDebInfo;${OBS_DEPS_DIR}/lib"
)
add_test(NAME input_routing COMMAND test_input_routing)
