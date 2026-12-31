# The connection check two friends run before they try a direct match.
add_executable(P2PCheck
    "${CMAKE_CURRENT_SOURCE_DIR}/p2pcheck.cpp"
    "${CMAKE_SOURCE_DIR}/code/discordjoin.cpp"
    "${CMAKE_SOURCE_DIR}/code/p2pinvite.cpp"
    "${CMAKE_SOURCE_DIR}/code/p2pnostr.cpp"
    "${CMAKE_SOURCE_DIR}/code/p2pportclient.cpp"
    "${CMAKE_SOURCE_DIR}/code/p2pportmap.cpp"
    "${CMAKE_SOURCE_DIR}/code/p2proute.cpp"
    "${CMAKE_SOURCE_DIR}/code/p2pseal.cpp"
    "${CMAKE_SOURCE_DIR}/code/p2pstun.cpp"
    "${CMAKE_SOURCE_DIR}/code/p2pwebsocket.cpp"
)

target_compile_features(P2PCheck PRIVATE cxx_std_20)
target_compile_options(P2PCheck PRIVATE /W4)
target_include_directories(P2PCheck PRIVATE "${CMAKE_SOURCE_DIR}/code")
target_link_libraries(P2PCheck PRIVATE miniupnpc monocypher secp256k1)

set_target_properties(P2PCheck PROPERTIES
    OUTPUT_NAME p2pcheck
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)
