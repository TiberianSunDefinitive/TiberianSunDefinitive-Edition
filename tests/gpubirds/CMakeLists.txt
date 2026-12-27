add_executable(GpuBirds
    "${CMAKE_CURRENT_SOURCE_DIR}/gpubirdstest.cpp"
)

target_compile_features(GpuBirds PRIVATE cxx_std_20)

target_include_directories(GpuBirds PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(GpuBirds PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME gpubirds COMMAND GpuBirds)
