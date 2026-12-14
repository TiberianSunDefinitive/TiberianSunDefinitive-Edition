add_executable(ShockMathTest
    "${CMAKE_CURRENT_SOURCE_DIR}/shockmath_test.cpp"
)

target_compile_features(ShockMathTest PRIVATE cxx_std_20)

target_include_directories(ShockMathTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(ShockMathTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME shockmath COMMAND ShockMathTest)
