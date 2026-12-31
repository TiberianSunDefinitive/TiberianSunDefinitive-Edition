add_executable(GpuMeshTest
    "${CMAKE_CURRENT_SOURCE_DIR}/gpumesh_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/vehicle_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/walkfeet_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/building_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/infantry3d_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/tiberium3d_test.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/tibfield_test.cpp"
    "${CMAKE_SOURCE_DIR}/code/zstdfile.cpp"
    "${CMAKE_SOURCE_DIR}/code/tsmfile.cpp"
)

target_compile_features(GpuMeshTest PRIVATE cxx_std_20)

target_include_directories(GpuMeshTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_link_libraries(GpuMeshTest PRIVATE zstd)

set_target_properties(GpuMeshTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME gpumesh COMMAND GpuMeshTest)
