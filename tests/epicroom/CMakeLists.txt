# Rooms over an Epic relay for more than two, against a relay in memory.
add_executable(EpicRoomTest
    epicroomtest.cpp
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
target_include_directories(EpicRoomTest PRIVATE ../../code)
target_link_libraries(EpicRoomTest PRIVATE monocypher secp256k1)
target_compile_features(EpicRoomTest PRIVATE cxx_std_20)
target_compile_options(EpicRoomTest PRIVATE /W4 /EHsc /Zc:__cplusplus)
target_compile_definitions(EpicRoomTest PRIVATE NOMINMAX)
set_target_properties(EpicRoomTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)
add_test(NAME epicroom COMMAND EpicRoomTest)
