# No game, Epic SDK or live service required.
add_executable(PrivatePlayTest
    privateplaytest.cpp
    ../../code/privateplay.cpp
    ../../code/relaycompare.cpp
    ../../code/epicpipe.cpp
    ../../code/p2pinvite.cpp
    ../../code/p2pseal.cpp
    ../../code/p2pnostr.cpp
    ../../code/p2pwebsocket.cpp
    ../../code/discordjoin.cpp
    ../../code/discordprivate.cpp
    ../../code/cncnetinvite.cpp
)
target_include_directories(PrivatePlayTest PRIVATE ../../code)
target_link_libraries(PrivatePlayTest PRIVATE monocypher secp256k1)
target_compile_features(PrivatePlayTest PRIVATE cxx_std_20)
target_compile_options(PrivatePlayTest PRIVATE /W4 /EHsc /Zc:__cplusplus)
set_target_properties(PrivatePlayTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)
add_test(NAME privateplay COMMAND PrivatePlayTest)
set_tests_properties(privateplay PROPERTIES TIMEOUT 30)
