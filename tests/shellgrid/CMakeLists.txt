add_executable(ShellGridTest
    "${CMAKE_CURRENT_SOURCE_DIR}/shellgridtest.cpp"
)

target_compile_features(ShellGridTest PRIVATE cxx_std_20)

target_include_directories(ShellGridTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(ShellGridTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME shellgrid COMMAND ShellGridTest)
