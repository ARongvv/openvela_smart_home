cmake_minimum_required(VERSION 3.13)

project(sensor_node_tests LANGUAGES C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CADDONS_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(CADDONS_GATEWAY OFF CACHE BOOL "" FORCE)

add_subdirectory(
  "${CMAKE_CURRENT_LIST_DIR}/../../../packages/cagent_addons"
  "${CMAKE_CURRENT_BINARY_DIR}/cagent_addons"
)

add_library(sensor_node_components STATIC
  ../src/sensor_node_app.c
  ../src/sensor_node_config.c
  ../src/sensor_node_device.c
  ../src/sensor_node_tools.c
)
target_include_directories(sensor_node_components
  PUBLIC ../src
  PRIVATE "${CADDONS_CJSON_DIR}"
)
target_link_libraries(sensor_node_components PUBLIC cagent_addons)
target_compile_options(sensor_node_components PRIVATE -Wall -Wextra -Werror)

add_executable(test_sensor_node_config test_sensor_node_config.c)
target_link_libraries(test_sensor_node_config PRIVATE sensor_node_components)
target_compile_options(test_sensor_node_config PRIVATE -Wall -Wextra -Werror)

add_executable(test_sensor_node_tools test_sensor_node_tools.c)
target_link_libraries(test_sensor_node_tools PRIVATE sensor_node_components)
target_compile_options(test_sensor_node_tools PRIVATE -Wall -Wextra -Werror)

enable_testing()
add_test(NAME sensor_node_config COMMAND test_sensor_node_config)
add_test(NAME sensor_node_tools COMMAND test_sensor_node_tools)
