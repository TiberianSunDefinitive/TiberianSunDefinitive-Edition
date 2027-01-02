add_executable(VoxMetaTest
    "${CMAKE_CURRENT_SOURCE_DIR}/voxmetatest.cpp"
)

target_compile_features(VoxMetaTest PRIVATE cxx_std_20)

target_include_directories(VoxMetaTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

target_compile_definitions(VoxMetaTest PRIVATE
    OPENTS_SOURCE_DIR="${CMAKE_SOURCE_DIR}"
)

set_target_properties(VoxMetaTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME voxmeta COMMAND VoxMetaTest)
