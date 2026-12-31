# The hand-over has no engine dependencies, so the harness compiles it alone. The harness starts
# copies of itself as the lobby, the game and the other player, and talks only over 127.0.0.1.
add_executable(SocketHandoverTest
    "${CMAKE_CURRENT_SOURCE_DIR}/sockethandovertest.cpp"
    "${CMAKE_SOURCE_DIR}/code/sockethandover.cpp"
)

target_compile_features(SocketHandoverTest PRIVATE cxx_std_20)

target_include_directories(SocketHandoverTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_link_libraries(SocketHandoverTest PRIVATE ws2_32 winmm)

set_target_properties(SocketHandoverTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME sockethandover COMMAND SocketHandoverTest)
