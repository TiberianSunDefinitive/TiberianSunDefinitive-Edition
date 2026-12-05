add_executable(ScreenBlocksTest
    "${CMAKE_CURRENT_SOURCE_DIR}/screenblocks_test.cpp"
)

target_compile_features(ScreenBlocksTest PRIVATE cxx_std_20)

target_include_directories(ScreenBlocksTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(ScreenBlocksTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME screenblocks COMMAND ScreenBlocksTest)
