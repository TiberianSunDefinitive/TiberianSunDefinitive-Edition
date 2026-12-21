add_executable(VoxelAltTest
    "${CMAKE_CURRENT_SOURCE_DIR}/voxelalttest.cpp"
)

target_compile_features(VoxelAltTest PRIVATE cxx_std_20)

target_include_directories(VoxelAltTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(VoxelAltTest PRIVATE
    OPENTS_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

set_target_properties(VoxelAltTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME voxelalt COMMAND VoxelAltTest)
