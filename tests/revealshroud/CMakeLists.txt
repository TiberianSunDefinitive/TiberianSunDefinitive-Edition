add_executable(RevealShroudTest
    "${CMAKE_CURRENT_SOURCE_DIR}/revealshroudtest.cpp"
)

target_compile_features(RevealShroudTest PRIVATE cxx_std_20)

target_include_directories(RevealShroudTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(RevealShroudTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME revealshroud COMMAND RevealShroudTest)
