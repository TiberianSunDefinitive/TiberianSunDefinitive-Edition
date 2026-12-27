add_executable(TerrainAnimTest
    "${CMAKE_CURRENT_SOURCE_DIR}/terrainanimtest.cpp"
)

target_compile_features(TerrainAnimTest PRIVATE cxx_std_20)

target_include_directories(TerrainAnimTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(TerrainAnimTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME terrainanim COMMAND TerrainAnimTest)
