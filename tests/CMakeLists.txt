set(CONSOLE_SRC "${CMAKE_SOURCE_DIR}/console/src")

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
    BUILD_RPATH "${OBS_BUILD_DIR}/libobs/RelWithDebInfo;${OBS_DEPS_DIR}/lib;${OBS_QT6_DIR}/lib"
  )
  add_test(NAME ${name} COMMAND test_${name})
endfunction()

console_add_test(input_routing "${CONSOLE_SRC}/ConsoleInputRouting.cpp")
console_add_test(input_source "${CONSOLE_SRC}/ConsoleInputRouting.cpp" "${CONSOLE_SRC}/ConsoleInputSource.cpp")
target_link_libraries(test_input_source PRIVATE Qt6::Core)
