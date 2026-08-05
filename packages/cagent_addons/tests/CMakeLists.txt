add_executable(test_ws_frame test_ws_frame.c)
target_link_libraries(test_ws_frame PRIVATE cagent_addons)
add_test(NAME ws_frame COMMAND test_ws_frame)

add_executable(test_node_proto test_node_proto.c)
target_link_libraries(test_node_proto PRIVATE cagent_addons)
target_compile_definitions(test_node_proto PRIVATE
    CADDONS_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/fixtures")
add_test(NAME node_proto COMMAND test_node_proto)
