add_executable(EmpFxMathTest
    "${CMAKE_CURRENT_SOURCE_DIR}/empfxmath_test.cpp"
)

target_compile_features(EmpFxMathTest PRIVATE cxx_std_20)

target_include_directories(EmpFxMathTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(EmpFxMathTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME empfxmath COMMAND EmpFxMathTest)
