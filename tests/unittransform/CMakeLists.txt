add_executable(UnitTransformTest
    "${CMAKE_CURRENT_SOURCE_DIR}/unittransformtest.cpp"
)

target_compile_features(UnitTransformTest PRIVATE cxx_std_20)

target_include_directories(UnitTransformTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(UnitTransformTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME unittransform COMMAND UnitTransformTest)
