add_executable(StructFxMathTest
    "${CMAKE_CURRENT_SOURCE_DIR}/structfxmathtest.cpp"
)

target_compile_features(StructFxMathTest PRIVATE cxx_std_20)

target_include_directories(StructFxMathTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(StructFxMathTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME structfxmath COMMAND StructFxMathTest)
