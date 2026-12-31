add_executable(P2PSealTest
    "${CMAKE_CURRENT_SOURCE_DIR}/p2psealtest.cpp"
    "${CMAKE_SOURCE_DIR}/code/p2pseal.cpp"
    "${CMAKE_SOURCE_DIR}/code/p2pinvite.cpp"
)

target_compile_features(P2PSealTest PRIVATE cxx_std_20)

target_include_directories(P2PSealTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_link_libraries(P2PSealTest PRIVATE monocypher)

set_target_properties(P2PSealTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME p2pseal COMMAND P2PSealTest)
