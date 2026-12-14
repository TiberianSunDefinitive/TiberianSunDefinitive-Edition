add_executable(VeinTreeTest
    "${CMAKE_CURRENT_SOURCE_DIR}/veintree_test.cpp"
)

target_compile_features(VeinTreeTest PRIVATE cxx_std_20)

target_include_directories(VeinTreeTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(VeinTreeTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME veintree COMMAND VeinTreeTest)
