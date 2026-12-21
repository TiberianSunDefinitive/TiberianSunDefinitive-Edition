add_executable(TerrainLightTest
    "${CMAKE_CURRENT_SOURCE_DIR}/terrainlighttest.cpp"
)

target_compile_features(TerrainLightTest PRIVATE cxx_std_20)

target_include_directories(TerrainLightTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(TerrainLightTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME terrainlight COMMAND TerrainLightTest)
