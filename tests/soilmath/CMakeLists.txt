add_executable(SoilMathTest
    "${CMAKE_CURRENT_SOURCE_DIR}/soilmath_test.cpp"
)

target_compile_features(SoilMathTest PRIVATE cxx_std_20)

target_include_directories(SoilMathTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(SoilMathTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME soilmath COMMAND SoilMathTest)
