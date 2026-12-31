# Finding a route between two players, over a simulated network. No socket is opened.
add_executable(P2PSim
    "${CMAKE_CURRENT_SOURCE_DIR}/p2psim.cpp"
    "${CMAKE_SOURCE_DIR}/code/p2pportmap.cpp"
    "${CMAKE_SOURCE_DIR}/code/p2proute.cpp"
    "${CMAKE_SOURCE_DIR}/code/p2pseal.cpp"
    "${CMAKE_SOURCE_DIR}/code/p2pstun.cpp"
)

target_compile_features(P2PSim PRIVATE cxx_std_20)

target_include_directories(P2PSim PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_link_libraries(P2PSim PRIVATE monocypher)

target_compile_options(P2PSim PRIVATE
    /W4
    /EHsc
    /Zc:__cplusplus
)

set_target_properties(P2PSim PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME p2psim COMMAND P2PSim)
