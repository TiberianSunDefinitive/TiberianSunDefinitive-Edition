add_executable(NarrowBridgeTest
    "${CMAKE_CURRENT_SOURCE_DIR}/narrowbridge_test.cpp"
)

target_compile_features(NarrowBridgeTest PRIVATE cxx_std_20)

target_compile_definitions(NarrowBridgeTest PRIVATE
    OPENTS_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
    NARROWBRIDGE_GAME_DIR="${CMAKE_SOURCE_DIR}/.."
)

target_include_directories(NarrowBridgeTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(NarrowBridgeTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME narrowbridge COMMAND NarrowBridgeTest)
