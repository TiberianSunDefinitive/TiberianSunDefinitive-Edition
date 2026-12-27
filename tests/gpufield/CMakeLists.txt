add_executable(GpuFieldTest
    "${CMAKE_CURRENT_SOURCE_DIR}/gpufield_test.cpp"
)

target_compile_features(GpuFieldTest PRIVATE cxx_std_20)

target_include_directories(GpuFieldTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(GpuFieldTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME gpufield COMMAND GpuFieldTest)
