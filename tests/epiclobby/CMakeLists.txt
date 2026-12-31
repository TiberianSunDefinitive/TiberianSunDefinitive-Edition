# The list of games at Epic and a game on it, against a helper in memory.
add_executable(EpicLobbyTest
    epiclobbytest.cpp
    ../../code/epiclobby.cpp
    ../../code/epicroom.cpp
    ../../code/epicpipe.cpp
    ../../code/lankeys.cpp
    ../../code/privateplay.cpp
    ../../code/p2pinvite.cpp
    ../../code/p2pseal.cpp
    ../../code/p2pnostr.cpp
    ../../code/p2pwebsocket.cpp
    ../../code/discordjoin.cpp
)
target_include_directories(EpicLobbyTest PRIVATE ../../code)
target_link_libraries(EpicLobbyTest PRIVATE monocypher secp256k1)
target_compile_features(EpicLobbyTest PRIVATE cxx_std_20)
target_compile_options(EpicLobbyTest PRIVATE /W4 /EHsc /Zc:__cplusplus)
target_compile_definitions(EpicLobbyTest PRIVATE NOMINMAX)
set_target_properties(EpicLobbyTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)
add_test(NAME epiclobby COMMAND EpicLobbyTest)
