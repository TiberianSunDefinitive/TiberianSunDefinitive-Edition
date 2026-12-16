add_executable(CliffJumpTest
    "${CMAKE_CURRENT_SOURCE_DIR}/cliffjumptest.cpp"
)

target_compile_features(CliffJumpTest PRIVATE cxx_std_20)

target_include_directories(CliffJumpTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(CliffJumpTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME cliffjump COMMAND CliffJumpTest)
