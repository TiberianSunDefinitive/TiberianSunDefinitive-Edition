add_executable(VoxelLightTest
    "${CMAKE_CURRENT_SOURCE_DIR}/voxellighttest.cpp"
)

target_compile_features(VoxelLightTest PRIVATE cxx_std_20)

target_include_directories(VoxelLightTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(VoxelLightTest PRIVATE
    OPENTS_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

set_target_properties(VoxelLightTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME voxellight COMMAND VoxelLightTest)
