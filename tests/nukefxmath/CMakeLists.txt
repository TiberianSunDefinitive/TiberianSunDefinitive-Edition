add_executable(NukeFxMathTest
    "${CMAKE_CURRENT_SOURCE_DIR}/nukefxmath_test.cpp"
)

target_compile_features(NukeFxMathTest PRIVATE cxx_std_20)

target_include_directories(NukeFxMathTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(NukeFxMathTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME nukefxmath COMMAND NukeFxMathTest)
