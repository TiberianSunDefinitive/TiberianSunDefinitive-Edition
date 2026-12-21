add_executable(VoxelAnimSoundTest
    "${CMAKE_CURRENT_SOURCE_DIR}/vanimsoundtest.cpp"
)

target_compile_features(VoxelAnimSoundTest PRIVATE cxx_std_20)

target_include_directories(VoxelAnimSoundTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(VoxelAnimSoundTest PRIVATE
    OPENTS_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

set_target_properties(VoxelAnimSoundTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME vanimsound COMMAND VoxelAnimSoundTest)
