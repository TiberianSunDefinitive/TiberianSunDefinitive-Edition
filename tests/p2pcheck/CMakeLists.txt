# Runs the finished p2pcheck.exe for both players, through an emulated internet on loopback.
add_executable(P2PCheckTest
    "${CMAKE_CURRENT_SOURCE_DIR}/p2pchecktest.cpp"
    "${CMAKE_SOURCE_DIR}/code/discordjoin.cpp"
    "${CMAKE_SOURCE_DIR}/code/p2pinvite.cpp"
    "${CMAKE_SOURCE_DIR}/code/p2pnostr.cpp"
    "${CMAKE_SOURCE_DIR}/code/p2pseal.cpp"
    "${CMAKE_SOURCE_DIR}/code/p2pwebsocket.cpp"
)

target_compile_features(P2PCheckTest PRIVATE cxx_std_20)
target_compile_options(P2PCheckTest PRIVATE /W4)
target_include_directories(P2PCheckTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
    "${CMAKE_SOURCE_DIR}/tests/p2psim"
)
target_link_libraries(P2PCheckTest PRIVATE monocypher secp256k1)
add_dependencies(P2PCheckTest P2PCheck)

set_target_properties(P2PCheckTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

# The note server is the script of tests/p2pnostr; it passes its port to the test it starts.
find_program(OPENTS_NODE node)
if(OPENTS_NODE)
    add_test(NAME p2pcheck COMMAND "${OPENTS_NODE}" "${CMAKE_SOURCE_DIR}/tests/p2pnostr/noteserver.mjs" "$<TARGET_FILE:P2PCheckTest>")
    set_tests_properties(p2pcheck PROPERTIES TIMEOUT 120)
endif()
