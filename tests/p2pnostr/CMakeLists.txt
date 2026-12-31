add_executable(P2PNostrTest
    "${CMAKE_CURRENT_SOURCE_DIR}/p2pnostrtest.cpp"
    "${CMAKE_SOURCE_DIR}/code/p2pnostr.cpp"
    "${CMAKE_SOURCE_DIR}/code/discordjoin.cpp"
)

add_executable(P2PWebSocketTest
    "${CMAKE_CURRENT_SOURCE_DIR}/websockettest.cpp"
    "${CMAKE_SOURCE_DIR}/code/p2pwebsocket.cpp"
    "${CMAKE_SOURCE_DIR}/code/p2pnostr.cpp"
    "${CMAKE_SOURCE_DIR}/code/discordjoin.cpp"
)

foreach(target P2PNostrTest P2PWebSocketTest)
    target_compile_features(${target} PRIVATE cxx_std_20)
    target_include_directories(${target} PRIVATE "${CMAKE_SOURCE_DIR}/code")
    target_link_libraries(${target} PRIVATE secp256k1)
    set_target_properties(${target} PROPERTIES
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    )
endforeach()

add_test(NAME p2pnostr COMMAND P2PNostrTest)

# The server this one talks to is a script; it stays on loopback.
find_program(OPENTS_NODE node)
if(OPENTS_NODE)
    add_test(NAME p2pwebsocket COMMAND "${OPENTS_NODE}" "${CMAKE_CURRENT_SOURCE_DIR}/noteserver.mjs" "$<TARGET_FILE:P2PWebSocketTest>")
endif()
