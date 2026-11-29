add_executable(ReverseMove
    "${CMAKE_CURRENT_SOURCE_DIR}/reversemovetest.cpp"
)

target_compile_features(ReverseMove PRIVATE cxx_std_20)

target_include_directories(ReverseMove PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(ReverseMove PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME reversemove COMMAND ReverseMove)
