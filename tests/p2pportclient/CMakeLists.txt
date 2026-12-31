# The router is part of the test and lives on loopback addresses; the test fails if the client
# asks for any other destination.
add_executable(P2PPortClientTest
    "${CMAKE_CURRENT_SOURCE_DIR}/p2pportclienttest.cpp"
    "${CMAKE_SOURCE_DIR}/code/p2pportclient.cpp"
    "${CMAKE_SOURCE_DIR}/code/p2pportmap.cpp"
)

target_compile_features(P2PPortClientTest PRIVATE cxx_std_20)

target_include_directories(P2PPortClientTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_link_libraries(P2PPortClientTest PRIVATE miniupnpc iphlpapi ws2_32)

set_target_properties(P2PPortClientTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME p2pportclient COMMAND P2PPortClientTest)
