add_executable(GpuCrowdsTest
    "${CMAKE_CURRENT_SOURCE_DIR}/gpucrowdstest.cpp"
)

target_compile_features(GpuCrowdsTest PRIVATE cxx_std_20)

target_include_directories(GpuCrowdsTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(GpuCrowdsTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME gpucrowds COMMAND GpuCrowdsTest)
