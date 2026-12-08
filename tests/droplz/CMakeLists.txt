
add_executable(DropLZ
    "${CMAKE_CURRENT_SOURCE_DIR}/droplztest.cpp"
)

target_compile_features(DropLZ PRIVATE cxx_std_20)

target_include_directories(DropLZ PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(DropLZ PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME droplz COMMAND DropLZ)
