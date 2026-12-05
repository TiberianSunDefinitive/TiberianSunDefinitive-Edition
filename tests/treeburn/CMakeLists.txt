add_executable(TreeBurnTest
    "${CMAKE_CURRENT_SOURCE_DIR}/treeburn_test.cpp"
)

target_compile_features(TreeBurnTest PRIVATE cxx_std_20)

target_include_directories(TreeBurnTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(TreeBurnTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME treeburn COMMAND TreeBurnTest)
