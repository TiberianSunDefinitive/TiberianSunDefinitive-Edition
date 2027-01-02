add_executable(D3D12TiledTest
    "${CMAKE_CURRENT_SOURCE_DIR}/d3d12tiled_test.cpp"
)

target_compile_features(D3D12TiledTest PRIVATE cxx_std_20)

target_include_directories(D3D12TiledTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(D3D12TiledTest PRIVATE
    OPENTS_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

set_target_properties(D3D12TiledTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME d3d12tiled COMMAND D3D12TiledTest)
