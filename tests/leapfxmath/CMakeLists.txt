add_executable(LeapFXMathTest
    "${CMAKE_CURRENT_SOURCE_DIR}/leapfxmathtest.cpp"
)

target_compile_features(LeapFXMathTest PRIVATE cxx_std_20)

target_include_directories(LeapFXMathTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(LeapFXMathTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME leapfxmath COMMAND LeapFXMathTest)
