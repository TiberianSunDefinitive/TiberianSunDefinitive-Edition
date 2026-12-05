add_executable(LaserFenceTest
    "${CMAKE_CURRENT_SOURCE_DIR}/laserfencetest.cpp"
)

target_compile_features(LaserFenceTest PRIVATE cxx_std_20)

target_include_directories(LaserFenceTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(LaserFenceTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME laserfence COMMAND LaserFenceTest)
