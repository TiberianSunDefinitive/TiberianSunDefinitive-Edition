add_executable(SoftTerrainTest
    "${CMAKE_CURRENT_SOURCE_DIR}/softterrain_test.cpp"
)

target_compile_features(SoftTerrainTest PRIVATE cxx_std_20)

target_include_directories(SoftTerrainTest PRIVATE
    "${CMAKE_SOURCE_DIR}/code"
)

set_target_properties(SoftTerrainTest PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
)

add_test(NAME softterrain COMMAND SoftTerrainTest)
