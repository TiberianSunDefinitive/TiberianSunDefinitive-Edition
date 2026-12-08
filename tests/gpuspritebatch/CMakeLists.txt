add_executable(GpuSpriteBatchTest
    "${CMAKE_CURRENT_SOURCE_DIR}/gpuspritebatch_test.cpp"
)

target_compile_features(GpuSpriteBatchTest PRIVATE cxx_std_20)

target_include_directories(GpuSpriteBatchTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(GpuSpriteBatchTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME gpuspritebatch COMMAND GpuSpriteBatchTest)
