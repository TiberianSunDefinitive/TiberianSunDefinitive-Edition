add_executable(TreeLiftTest
    "${CMAKE_CURRENT_SOURCE_DIR}/treelifttest.cpp"
)

target_compile_features(TreeLiftTest PRIVATE cxx_std_20)

target_include_directories(TreeLiftTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(TreeLiftTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME treelift COMMAND TreeLiftTest)
